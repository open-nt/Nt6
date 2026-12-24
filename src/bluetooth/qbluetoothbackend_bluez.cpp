// MIT License - see LICENSE
#include <QtCore/qhash.h>
#include <QtCore/qset.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbuspendingcall.h>

#include <algorithm>

#include "qbluetoothbackend_p.h"
#include "qbluetoothrelay_p.h"
#include "qbluez_p.h"

// BlueZ over D-Bus on the system bus (org.bluez): adapters are org.bluez.Adapter1, devices org.bluez.Device1
// under their adapter, and GATT attributes GattService1, GattCharacteristic1 and GattDescriptor1 under their
// device. The backend never powers an adapter on and never pairs.

namespace QtBluetoothPrivate {
namespace {

const QString kBluez = QStringLiteral("org.bluez");
const QString kAdapter = QStringLiteral("org.bluez.Adapter1");
const QString kDevice = QStringLiteral("org.bluez.Device1");
const QString kService = QStringLiteral("org.bluez.GattService1");
const QString kCharacteristic = QStringLiteral("org.bluez.GattCharacteristic1");
const QString kDescriptor = QStringLiteral("org.bluez.GattDescriptor1");
const QString kObjectManager = QStringLiteral("org.freedesktop.DBus.ObjectManager");
const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");

using Interfaces = QMap<QString, QVariantMap>;
using Objects = QMap<QDBusObjectPath, Interfaces>;

QDBusConnection bus() { return QDBusConnection::systemBus(); }

QDBusMessage method(const QString &path, const QString &interface, const QString &name) {
    return QDBusMessage::createMethodCall(kBluez, path, interface, name);
}

// Calls message and hands its reply (or error) to done, unless context goes first.
void callAsync(QObject *context, const QDBusMessage &message, std::function<void(const QDBusMessage &)> done,
               int timeout = -1) {
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message, timeout), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, done = std::move(done)] {
        const QDBusMessage reply = watcher->reply();
        watcher->deleteLater();
        done(reply);
    });
}

bool failed(const QDBusMessage &reply) { return reply.type() != QDBusMessage::ReplyMessage; }

QByteArray toBytes(const QVariant &v) {
    if (v.metaType() == QMetaType::fromType<QDBusArgument>()) {
        QByteArray bytes;
        v.value<QDBusArgument>() >> bytes;
        return bytes;
    }
    return v.toByteArray();
}

QStringList toStrings(const QVariant &v) {
    if (v.metaType() == QMetaType::fromType<QDBusArgument>()) {
        QStringList list;
        v.value<QDBusArgument>() >> list;
        return list;
    }
    return v.toStringList();
}

QVariantMap toMap(const QVariant &v) {
    if (v.metaType() == QMetaType::fromType<QDBusArgument>())
        return qdbus_cast<QVariantMap>(v.value<QDBusArgument>());
    return v.toMap();
}

Objects toObjects(const QDBusMessage &reply) {
    Objects objects;
    const QVariant first = reply.arguments().value(0);
    if (first.metaType() == QMetaType::fromType<QDBusArgument>())
        first.value<QDBusArgument>() >> objects;
    return objects;
}

QBluetoothUuid toUuid(const QVariant &v) { return QBluetoothUuid(v.toString()); }

// Picks the adapter to use: the first one that is on. Sets *error when there is none.
QString adapterPath(const Objects &objects, bool *anyOff) {
    *anyOff = false;
    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const auto adapter = it.value().constFind(kAdapter);
        if (adapter == it.value().constEnd())
            continue;
        if (adapter->value(QStringLiteral("Powered")).toBool())
            return it.key().path();
        *anyOff = true;
    }
    return {};
}

QBluetoothDeviceInfo toDeviceInfo(const QVariantMap &p) {
    QVariantMap properties;
    for (auto it = p.constBegin(); it != p.constEnd(); ++it)
        properties.insert(it.key(), NtBluez::normalize(it.value()));
    return NtBluez::deviceInfo(properties);
}

QLowEnergyCharacteristic::PropertyTypes toProperties(const QStringList &flags) {
    QLowEnergyCharacteristic::PropertyTypes p;
    for (const QString &f : flags) {
        if (f == QLatin1StringView("broadcast"))
            p |= QLowEnergyCharacteristic::Broadcasting;
        else if (f == QLatin1StringView("read"))
            p |= QLowEnergyCharacteristic::Read;
        else if (f == QLatin1StringView("write-without-response"))
            p |= QLowEnergyCharacteristic::WriteNoResponse;
        else if (f == QLatin1StringView("write"))
            p |= QLowEnergyCharacteristic::Write;
        else if (f == QLatin1StringView("notify"))
            p |= QLowEnergyCharacteristic::Notify;
        else if (f == QLatin1StringView("indicate"))
            p |= QLowEnergyCharacteristic::Indicate;
        else if (f == QLatin1StringView("authenticated-signed-writes"))
            p |= QLowEnergyCharacteristic::WriteSigned;
        else if (f == QLatin1StringView("extended-properties"))
            p |= QLowEnergyCharacteristic::ExtendedProperty;
    }
    return p;
}

QString errorText(const QDBusMessage &reply) {
    const QString text = reply.errorMessage();
    return text.isEmpty() ? reply.errorName() : text;
}

bool noBluez(const QDBusMessage &reply) {
    return reply.errorName() == QLatin1StringView("org.freedesktop.DBus.Error.ServiceUnknown") ||
           reply.errorName() == QLatin1StringView("org.freedesktop.DBus.Error.NameHasNoOwner");
}

bool denied(const QDBusMessage &reply) {
    return reply.errorName() == QLatin1StringView("org.freedesktop.DBus.Error.AccessDenied") ||
           reply.errorName() == QLatin1StringView("org.bluez.Error.NotPermitted");
}

class BluezScan final : public ScanBackend {
public:
    explicit BluezScan(Listener *listener) : ScanBackend(listener) {
        m_timer.setSingleShot(true);
        QObject::connect(&m_timer, &QTimer::timeout, &m_context, [this] {
            stop();
            this->listener()->scanFinished();
        });
    }
    ~BluezScan() override { stop(); }

    void start(int timeoutMs, QBluetoothDeviceDiscoveryAgent::DiscoveryMethods methods) override {
        m_timeout = timeoutMs;
        m_methods = methods;
        callAsync(&m_context,
                  QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), kObjectManager,
                                                 QStringLiteral("GetManagedObjects")),
                  [this](const QDBusMessage &reply) { gotObjects(reply); });
    }

    void stop() override {
        m_timer.stop();
        // A StartDiscovery still on its way is stopped too: BlueZ takes the calls of a connection in order.
        if (!m_discovering && !m_starting)
            return;
        m_discovering = false;
        m_starting = false;
        unwatch();
        bus().send(method(m_adapter, kAdapter, QStringLiteral("StopDiscovery")));
    }

private:
    void fail(QBluetoothDeviceDiscoveryAgent::Error error, const QString &text) {
        stop();
        listener()->scanFailed(error, text);
    }

    void gotObjects(const QDBusMessage &reply) {
        if (failed(reply)) {
            if (noBluez(reply))
                fail(QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError,
                     QObject::tr("The Bluetooth service (BlueZ) is not running."));
            else
                fail(QBluetoothDeviceDiscoveryAgent::InputOutputError, errorText(reply));
            return;
        }
        const Objects objects = toObjects(reply);
        bool anyOff = false;
        m_adapter = adapterPath(objects, &anyOff);
        if (m_adapter.isEmpty()) {
            if (anyOff)
                fail(QBluetoothDeviceDiscoveryAgent::PoweredOffError, QObject::tr("Bluetooth is off."));
            else
                fail(QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError,
                     QObject::tr("There is no Bluetooth adapter."));
            return;
        }
        for (auto it = objects.constBegin(); it != objects.constEnd(); ++it)
            if (it.value().contains(kDevice) && mine(it.key().path()))
                m_devices.insert(it.key().path(), it.value().value(kDevice));
        watch();
        QDBusMessage filter = method(m_adapter, kAdapter, QStringLiteral("SetDiscoveryFilter"));
        QVariantMap options;
        const bool classic = m_methods & QBluetoothDeviceDiscoveryAgent::ClassicMethod;
        const bool lowEnergy = m_methods & QBluetoothDeviceDiscoveryAgent::LowEnergyMethod;
        options.insert(QStringLiteral("Transport"), classic && lowEnergy ? QStringLiteral("auto")
                                                    : classic            ? QStringLiteral("bredr")
                                                                         : QStringLiteral("le"));
        filter << options;
        callAsync(&m_context, filter, [this](const QDBusMessage &) {
            // A BlueZ too old for filters scans for everything: carry on either way.
            m_starting = true;
            callAsync(&m_context, method(m_adapter, kAdapter, QStringLiteral("StartDiscovery")),
                      [this](const QDBusMessage &started) { gotStarted(started); });
        });
    }

    void gotStarted(const QDBusMessage &reply) {
        m_starting = false;
        if (failed(reply) && reply.errorName() != QLatin1StringView("org.bluez.Error.InProgress")) {
            unwatch();
            if (denied(reply))
                listener()->scanFailed(QBluetoothDeviceDiscoveryAgent::MissingPermissionsError, errorText(reply));
            else if (reply.errorName() == QLatin1StringView("org.bluez.Error.NotReady"))
                listener()->scanFailed(QBluetoothDeviceDiscoveryAgent::PoweredOffError, errorText(reply));
            else
                listener()->scanFailed(QBluetoothDeviceDiscoveryAgent::InputOutputError, errorText(reply));
            return;
        }
        m_discovering = true;
        // Devices BlueZ saw lately (they still have a signal strength) count as found.
        for (auto it = m_devices.constBegin(); it != m_devices.constEnd(); ++it)
            if (it.value().contains(QStringLiteral("RSSI")))
                listener()->scanFound(toDeviceInfo(it.value()));
        if (m_timeout > 0)
            m_timer.start(m_timeout);
    }

    bool mine(const QString &path) const { return path.startsWith(m_adapter + QLatin1Char('/')); }

    void watch() {
        bus().connect(kBluez, QString(), kObjectManager, QStringLiteral("InterfacesAdded"), &m_added,
                      SLOT(relay(QDBusMessage)));
        bus().connect(kBluez, QString(), kProperties, QStringLiteral("PropertiesChanged"), &m_changed,
                      SLOT(relay(QDBusMessage)));
    }
    void unwatch() {
        bus().disconnect(kBluez, QString(), kObjectManager, QStringLiteral("InterfacesAdded"), &m_added,
                         SLOT(relay(QDBusMessage)));
        bus().disconnect(kBluez, QString(), kProperties, QStringLiteral("PropertiesChanged"), &m_changed,
                         SLOT(relay(QDBusMessage)));
    }

    void onAdded(const QDBusMessage &message) {
        const QList<QVariant> args = message.arguments();
        const QString path = args.value(0).value<QDBusObjectPath>().path();
        if (!m_discovering || !mine(path))
            return;
        Interfaces interfaces;
        if (args.value(1).metaType() == QMetaType::fromType<QDBusArgument>())
            args.value(1).value<QDBusArgument>() >> interfaces;
        if (!interfaces.contains(kDevice))
            return;
        m_devices.insert(path, interfaces.value(kDevice));
        listener()->scanFound(toDeviceInfo(interfaces.value(kDevice)));
    }

    void onChanged(const QDBusMessage &message) {
        const QList<QVariant> args = message.arguments();
        if (!m_discovering || args.value(0).toString() != kDevice || !mine(message.path()))
            return;
        const QVariantMap changed = toMap(args.value(1));
        QVariantMap &props = m_devices[message.path()];
        for (auto it = changed.constBegin(); it != changed.constEnd(); ++it)
            props.insert(it.key(), it.value());
        if (changed.contains(QStringLiteral("RSSI")) || changed.contains(QStringLiteral("Name")) ||
            changed.contains(QStringLiteral("UUIDs")))
            if (props.contains(QStringLiteral("Address")))
                listener()->scanFound(toDeviceInfo(props));
    }

    QObject m_context;
    QTimer m_timer;
    QBluetoothDBusRelay m_added{[this](const QDBusMessage &m) { onAdded(m); }};
    QBluetoothDBusRelay m_changed{[this](const QDBusMessage &m) { onChanged(m); }};
    QHash<QString, QVariantMap> m_devices;
    QString m_adapter;
    int m_timeout = 0;
    QBluetoothDeviceDiscoveryAgent::DiscoveryMethods m_methods;
    bool m_starting = false; // StartDiscovery is on its way
    bool m_discovering = false;
};

class BluezCentral final : public CentralBackend {
public:
    BluezCentral(const QBluetoothDeviceInfo &device, Listener *listener)
        : CentralBackend(listener), m_address(device.address()) {
        m_resolveTimer.setSingleShot(true);
        QObject::connect(&m_resolveTimer, &QTimer::timeout, &m_context, [this] {
            m_waitingForServices = false;
            fail(QLowEnergyController::UnknownError, QObject::tr("The device did not list its services."));
        });
    }
    ~BluezCentral() override { unwatch(); }

    void connectToDevice() override {
        callAsync(&m_context,
                  QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), kObjectManager,
                                                 QStringLiteral("GetManagedObjects")),
                  [this](const QDBusMessage &reply) { gotDevice(reply); });
    }

    void disconnectFromDevice() override {
        if (m_path.isEmpty())
            return;
        callAsync(&m_context, method(m_path, kDevice, QStringLiteral("Disconnect")), [this](const QDBusMessage &) {
            if (m_connected) {
                m_connected = false;
                unwatch();
                listener()->centralDisconnected();
            }
        });
    }

    void discoverServices() override {
        if (m_servicesResolved) {
            listServices();
            return;
        }
        m_waitingForServices = true;
        m_resolveTimer.start(30000);
    }

    void discoverDetails(const QString &serviceId) override {
        callAsync(&m_context,
                  QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), kObjectManager,
                                                 QStringLiteral("GetManagedObjects")),
                  [this, serviceId](const QDBusMessage &reply) {
                      if (failed(reply)) {
                          listener()->centralDetailsFailed(serviceId);
                          return;
                      }
                      gotDetails(serviceId, toObjects(reply));
                  });
    }

    void write(const QString &id, const QByteArray &value, bool withResponse) override {
        QDBusMessage message = method(id, kCharacteristic, QStringLiteral("WriteValue"));
        QVariantMap options;
        options.insert(QStringLiteral("type"), withResponse ? QStringLiteral("request") : QStringLiteral("command"));
        message << value << options;
        callAsync(&m_context, message, [this, id, value](const QDBusMessage &reply) {
            listener()->centralWritten(id, value, !failed(reply));
        });
    }

    void read(const QString &id) override {
        QDBusMessage message = method(id, kCharacteristic, QStringLiteral("ReadValue"));
        message << QVariantMap();
        callAsync(&m_context, message, [this, id](const QDBusMessage &reply) {
            listener()->centralRead(id, failed(reply) ? QByteArray() : toBytes(reply.arguments().value(0)),
                                    !failed(reply));
        });
    }

    void setNotify(const QString &id, const QByteArray &cccd) override {
        const bool on = cccd.size() >= 1 && (cccd.at(0) & 0x03) != 0;
        const QString name = on ? QStringLiteral("StartNotify") : QStringLiteral("StopNotify");
        callAsync(&m_context, method(id, kCharacteristic, name), [this, id, cccd, on](const QDBusMessage &reply) {
            const bool ok = !failed(reply) || reply.errorName() == QLatin1StringView("org.bluez.Error.InProgress");
            if (ok) {
                if (on)
                    m_notifying.insert(id);
                else
                    m_notifying.remove(id);
            }
            listener()->centralNotifySet(id, cccd, ok);
        });
    }

    void writeDescriptor(const QString &id, const QByteArray &value) override {
        QDBusMessage message = method(id, kDescriptor, QStringLiteral("WriteValue"));
        message << value << QVariantMap();
        callAsync(&m_context, message, [this, id, value](const QDBusMessage &reply) {
            listener()->centralDescriptorWritten(id, value, !failed(reply));
        });
    }

    void readDescriptor(const QString &id) override {
        QDBusMessage message = method(id, kDescriptor, QStringLiteral("ReadValue"));
        message << QVariantMap();
        callAsync(&m_context, message, [this, id](const QDBusMessage &reply) {
            listener()->centralDescriptorRead(id, failed(reply) ? QByteArray() : toBytes(reply.arguments().value(0)),
                                              !failed(reply));
        });
    }

private:
    void fail(QLowEnergyController::Error error, const QString &text) {
        m_connected = false;
        unwatch();
        listener()->centralFailed(error, text);
    }

    void gotDevice(const QDBusMessage &reply) {
        if (failed(reply)) {
            fail(noBluez(reply) ? QLowEnergyController::InvalidBluetoothAdapterError
                                : QLowEnergyController::UnknownError,
                 noBluez(reply) ? QObject::tr("The Bluetooth service (BlueZ) is not running.") : errorText(reply));
            return;
        }
        const Objects objects = toObjects(reply);
        bool anyOff = false;
        const QString adapter = adapterPath(objects, &anyOff);
        if (adapter.isEmpty()) {
            fail(QLowEnergyController::InvalidBluetoothAdapterError,
                 anyOff ? QObject::tr("Bluetooth is off.") : QObject::tr("There is no Bluetooth adapter."));
            return;
        }
        for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
            const QString path = it.key().path();
            const auto device = it.value().constFind(kDevice);
            if (device == it.value().constEnd() || !path.startsWith(adapter + QLatin1Char('/')))
                continue;
            if (QBluetoothAddress(device->value(QStringLiteral("Address")).toString()) == m_address) {
                m_path = path;
                m_servicesResolved = device->value(QStringLiteral("ServicesResolved")).toBool();
                break;
            }
        }
        if (m_path.isEmpty()) {
            fail(QLowEnergyController::UnknownRemoteDeviceError,
                 QObject::tr("The device is not known: scan for it first."));
            return;
        }
        watch();
        callAsync(
            &m_context, method(m_path, kDevice, QStringLiteral("Connect")),
            [this](const QDBusMessage &connected) {
                if (failed(connected) &&
                    connected.errorName() != QLatin1StringView("org.bluez.Error.AlreadyConnected")) {
                    const QString name = connected.errorName();
                    if (name == QLatin1StringView("org.bluez.Error.AuthenticationFailed") ||
                        name == QLatin1StringView("org.bluez.Error.AuthenticationRejected"))
                        fail(QLowEnergyController::AuthorizationError, errorText(connected));
                    else if (denied(connected))
                        fail(QLowEnergyController::MissingPermissionsError, errorText(connected));
                    else
                        fail(QLowEnergyController::ConnectionError, errorText(connected));
                    return;
                }
                m_connected = true;
                listener()->centralConnected();
            },
            60000);
    }

    void listServices() {
        callAsync(&m_context,
                  QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), kObjectManager,
                                                 QStringLiteral("GetManagedObjects")),
                  [this](const QDBusMessage &reply) {
                      if (failed(reply)) {
                          fail(QLowEnergyController::UnknownError, errorText(reply));
                          return;
                      }
                      const Objects objects = toObjects(reply);
                      QList<GattService> services;
                      for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
                          const auto service = it.value().constFind(kService);
                          if (service == it.value().constEnd() || !under(it.key().path()))
                              continue;
                          GattService s;
                          s.uuid = toUuid(service->value(QStringLiteral("UUID")));
                          s.id = it.key().path();
                          s.primary = service->value(QStringLiteral("Primary"), true).toBool();
                          services.append(s);
                      }
                      listener()->centralServices(services);
                  });
    }

    void gotDetails(const QString &serviceId, const Objects &objects) {
        GattService service;
        service.id = serviceId;
        int mtu = 0;
        // Object paths sort in handle order (charNNNN, descNNNN).
        for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
            const auto c = it.value().constFind(kCharacteristic);
            if (c == it.value().constEnd())
                continue;
            if (c->value(QStringLiteral("Service")).value<QDBusObjectPath>().path() != serviceId)
                continue;
            GattCharacteristic characteristic;
            characteristic.id = it.key().path();
            characteristic.uuid = toUuid(c->value(QStringLiteral("UUID")));
            characteristic.properties = toProperties(toStrings(c->value(QStringLiteral("Flags"))));
            characteristic.value = toBytes(c->value(QStringLiteral("Value")));
            mtu = std::max(mtu, c->value(QStringLiteral("MTU")).toInt());
            if (c->value(QStringLiteral("Notifying")).toBool())
                m_notifying.insert(characteristic.id);
            for (auto jt = objects.constBegin(); jt != objects.constEnd(); ++jt) {
                const auto d = jt.value().constFind(kDescriptor);
                if (d == jt.value().constEnd() ||
                    d->value(QStringLiteral("Characteristic")).value<QDBusObjectPath>().path() != characteristic.id)
                    continue;
                characteristic.descriptors.append({toUuid(d->value(QStringLiteral("UUID"))),
                                                   toBytes(d->value(QStringLiteral("Value"))), jt.key().path()});
            }
            service.characteristics.append(characteristic);
        }
        if (mtu > 0)
            listener()->centralMtu(mtu);
        listener()->centralDetails(service);
    }

    bool under(const QString &path) const { return path.startsWith(m_path + QLatin1Char('/')); }

    void watch() {
        if (m_watching)
            return;
        m_watching = true;
        bus().connect(kBluez, QString(), kProperties, QStringLiteral("PropertiesChanged"), &m_changed,
                      SLOT(relay(QDBusMessage)));
    }
    void unwatch() {
        if (!m_watching)
            return;
        m_watching = false;
        bus().disconnect(kBluez, QString(), kProperties, QStringLiteral("PropertiesChanged"), &m_changed,
                         SLOT(relay(QDBusMessage)));
    }

    void onChanged(const QDBusMessage &message) {
        const QList<QVariant> args = message.arguments();
        const QString interface = args.value(0).toString();
        const QVariantMap changed = toMap(args.value(1));
        if (message.path() == m_path && interface == kDevice) {
            if (changed.contains(QStringLiteral("ServicesResolved"))) {
                m_servicesResolved = changed.value(QStringLiteral("ServicesResolved")).toBool();
                if (m_servicesResolved && m_waitingForServices) {
                    m_waitingForServices = false;
                    m_resolveTimer.stop();
                    listServices();
                }
            }
            if (changed.contains(QStringLiteral("Connected")) && !changed.value(QStringLiteral("Connected")).toBool() &&
                m_connected) {
                m_connected = false;
                unwatch();
                listener()->centralDisconnected();
            }
            return;
        }
        if (interface == kCharacteristic && under(message.path()) && changed.contains(QStringLiteral("Value")) &&
            m_notifying.contains(message.path()))
            listener()->centralChanged(message.path(), toBytes(changed.value(QStringLiteral("Value"))));
    }

    QObject m_context;
    QTimer m_resolveTimer;
    QBluetoothDBusRelay m_changed{[this](const QDBusMessage &m) { onChanged(m); }};
    QBluetoothAddress m_address;
    QString m_path;
    QSet<QString> m_notifying;
    bool m_connected = false;
    bool m_servicesResolved = false;
    bool m_waitingForServices = false;
    bool m_watching = false;
};

} // namespace

std::unique_ptr<ScanBackend> createScanBackend(ScanBackend::Listener *listener) {
    return std::make_unique<BluezScan>(listener);
}

std::unique_ptr<CentralBackend> createCentralBackend(const QBluetoothDeviceInfo &device,
                                                     CentralBackend::Listener *listener) {
    return std::make_unique<BluezCentral>(device, listener);
}

QBluetoothDeviceDiscoveryAgent::DiscoveryMethods supportedDiscoveryMethods() {
    return QBluetoothDeviceDiscoveryAgent::LowEnergyMethod | QBluetoothDeviceDiscoveryAgent::ClassicMethod;
}

} // namespace QtBluetoothPrivate

#include "moc_qbluetoothrelay_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
