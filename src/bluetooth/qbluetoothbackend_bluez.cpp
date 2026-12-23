// MIT License - see LICENSE
#include <QtCore/qhash.h>
#include <QtCore/qset.h>
#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtDBus/qdbusunixfiledescriptor.h>
#include <QtDBus/qdbusvirtualobject.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "qbluetoothbackend_p.h"
#include "qbluetoothrelay_p.h"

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
    const QString name = p.contains(QStringLiteral("Name")) ? p.value(QStringLiteral("Name")).toString()
                                                            : p.value(QStringLiteral("Alias")).toString();
    QBluetoothDeviceInfo info(QBluetoothAddress(p.value(QStringLiteral("Address")).toString()), name,
                              p.value(QStringLiteral("Class")).toUInt());
    info.setCoreConfigurations(QBluetoothDeviceInfo::LowEnergyCoreConfiguration);
    if (p.contains(QStringLiteral("RSSI")))
        info.setRssi(qint16(p.value(QStringLiteral("RSSI")).toInt()));
    QList<QBluetoothUuid> uuids;
    for (const QString &u : toStrings(p.value(QStringLiteral("UUIDs"))))
        uuids.append(QBluetoothUuid(u));
    info.setServiceUuids(uuids);
    info.setCached(!p.contains(QStringLiteral("RSSI")));
    return info;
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

    void start(int timeoutMs) override {
        m_timeout = timeoutMs;
        callAsync(&m_context,
                  QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), kObjectManager,
                                                 QStringLiteral("GetManagedObjects")),
                  [this](const QDBusMessage &reply) { gotObjects(reply); });
    }

    void stop() override {
        m_timer.stop();
        if (!m_discovering)
            return;
        m_discovering = false;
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
        options.insert(QStringLiteral("Transport"), QStringLiteral("le"));
        filter << options;
        callAsync(&m_context, filter, [this](const QDBusMessage &) {
            // A BlueZ too old for filters scans for everything: carry on either way.
            callAsync(&m_context, method(m_adapter, kAdapter, QStringLiteral("StartDiscovery")),
                      [this](const QDBusMessage &started) { gotStarted(started); });
        });
    }

    void gotStarted(const QDBusMessage &reply) {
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

// ---- RFCOMM sockets ---------------------------------------------------------------------------------

// From the Linux kernel's Bluetooth socket ABI (include/net/bluetooth/bluetooth.h and rfcomm.h); no libbluetooth.
constexpr int kAfBluetooth = 31; // AF_BLUETOOTH
constexpr int kBtProtoRfcomm = 3;

struct BdAddr {
    std::uint8_t b[6]; // least significant byte first
} __attribute__((packed));

struct SockAddrRc {
    sa_family_t family;
    BdAddr address;
    std::uint8_t channel;
};

QBluetoothSocket::SocketError errorFor(int error) {
    switch (error) {
    case EHOSTDOWN:
    case EHOSTUNREACH:
    case ETIMEDOUT:
        return QBluetoothSocket::SocketError::HostNotFoundError;
    case ECONNREFUSED:
        return QBluetoothSocket::SocketError::ServiceNotFoundError;
    case EAFNOSUPPORT:
    case EPROTONOSUPPORT:
        return QBluetoothSocket::SocketError::UnsupportedProtocolError;
    case EACCES:
    case EPERM:
        return QBluetoothSocket::SocketError::MissingPermissionsError;
    default:
        return QBluetoothSocket::SocketError::NetworkError;
    }
}

QString textFor(int error) {
    switch (error) {
    case EHOSTDOWN:
    case EHOSTUNREACH:
    case ETIMEDOUT:
        return QObject::tr("The device did not answer: is it on and in range, and is Bluetooth on?");
    case ECONNREFUSED:
        return QObject::tr("The device refused the connection on this channel.");
    case ENODEV:
    case ENETDOWN:
    case EADDRNOTAVAIL:
        return QObject::tr("Bluetooth is off, or there is no Bluetooth adapter.");
    case EAFNOSUPPORT:
    case EPROTONOSUPPORT:
        return QObject::tr("This system has no Bluetooth RFCOMM sockets.");
    default:
        return QString::fromLocal8Bit(std::strerror(error));
    }
}

class BluezSocket;

// The Profile1 object that BlueZ hands the connected socket to.
class ProfileObject final : public QDBusVirtualObject {
public:
    explicit ProfileObject(BluezSocket *socket) : m_socket(socket) {}
    QString introspect(const QString &) const override {
        return QStringLiteral("<interface name=\"org.bluez.Profile1\">"
                              "<method name=\"Release\"/>"
                              "<method name=\"NewConnection\"><arg type=\"o\" direction=\"in\"/>"
                              "<arg type=\"h\" direction=\"in\"/><arg type=\"a{sv}\" direction=\"in\"/></method>"
                              "<method name=\"RequestDisconnection\"><arg type=\"o\" direction=\"in\"/></method>"
                              "</interface>");
    }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

private:
    BluezSocket *m_socket;
};

class BluezSocket final : public SocketBackend {
public:
    explicit BluezSocket(Listener *listener) : SocketBackend(listener) {
        m_timer.setSingleShot(true);
        QObject::connect(&m_timer, &QTimer::timeout, &m_context,
                         [this] { fail(QBluetoothSocket::SocketError::HostNotFoundError, textFor(ETIMEDOUT)); });
    }
    ~BluezSocket() override { close(); }

    void connectToPort(const QBluetoothAddress &address, quint16 channel) override {
        m_channel = channel;
        SockAddrRc addr{};
        addr.family = kAfBluetooth;
        addr.channel = std::uint8_t(channel);
        const quint64 value = address.toUInt64();
        for (int i = 0; i < 6; ++i)
            addr.address.b[i] = std::uint8_t((value >> (8 * i)) & 0xff);
        m_fd = ::socket(kAfBluetooth, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, kBtProtoRfcomm);
        if (m_fd < 0) {
            failLater(errno);
            return;
        }
        if (::connect(m_fd, reinterpret_cast<const sockaddr *>(&addr), sizeof addr) == 0) {
            QTimer::singleShot(0, &m_context, [this] { opened(); });
            return;
        }
        if (errno != EINPROGRESS) {
            failLater(errno);
            return;
        }
        // Writable means the connection finished, one way or the other: SO_ERROR says which.
        m_write = std::make_unique<QSocketNotifier>(m_fd, QSocketNotifier::Write);
        QObject::connect(m_write.get(), &QSocketNotifier::activated, &m_context, [this] {
            if (m_open) {
                flush();
                return;
            }
            int error = 0;
            socklen_t length = sizeof error;
            if (::getsockopt(m_fd, SOL_SOCKET, SO_ERROR, &error, &length) < 0)
                error = errno;
            if (error != 0)
                fail(errorFor(error), textFor(error));
            else
                opened();
        });
        m_timer.start(20000);
    }

    void connectToUuid(const QBluetoothAddress &address, const QBluetoothUuid &uuid) override {
        static int next = 0;
        m_uuid = uuid.toString(QUuid::WithoutBraces).toLower();
        m_profilePath = QStringLiteral("/org/nt/bluetooth/rfcomm%1_%2").arg(::getpid()).arg(++next);
        m_profile = std::make_unique<ProfileObject>(this);
        if (!bus().registerVirtualObject(m_profilePath, m_profile.get())) {
            m_profile.reset();
            QTimer::singleShot(0, &m_context, [this] {
                fail(QBluetoothSocket::SocketError::UnsupportedProtocolError,
                     QObject::tr("The system bus cannot be used for Bluetooth."));
            });
            return;
        }
        m_timer.start(45000);
        callAsync(&m_context,
                  QDBusMessage::createMethodCall(kBluez, QStringLiteral("/"), kObjectManager,
                                                 QStringLiteral("GetManagedObjects")),
                  [this, address](const QDBusMessage &reply) { gotObjects(reply, address); });
    }

    void write(const QByteArray &data) override {
        if (!m_open)
            return;
        m_pending.append(data);
        flush();
    }
    qint64 bytesToWrite() const override { return m_pending.size(); }

    void close() override {
        m_timer.stop();
        m_read.reset();
        m_write.reset();
        m_pending.clear();
        m_open = false;
        if (m_fd >= 0) {
            ::close(m_fd);
            m_fd = -1;
        }
        if (m_registered) {
            m_registered = false;
            QDBusMessage unregister = QDBusMessage::createMethodCall(kBluez, QStringLiteral("/org/bluez"),
                                                                     QStringLiteral("org.bluez.ProfileManager1"),
                                                                     QStringLiteral("UnregisterProfile"));
            unregister << QVariant::fromValue(QDBusObjectPath(m_profilePath));
            bus().send(unregister);
        }
        if (m_profile) {
            bus().unregisterObject(m_profilePath);
            m_profile.reset();
        }
        m_closed = true;
    }

    // From Profile1.NewConnection: BlueZ connected and found the channel.
    void newConnection(int fd) {
        if (m_closed || m_open || m_fd >= 0) {
            return;
        }
        m_fd = ::fcntl(fd, F_DUPFD_CLOEXEC, 3);
        if (m_fd < 0) {
            fail(QBluetoothSocket::SocketError::NetworkError, textFor(errno));
            return;
        }
        ::fcntl(m_fd, F_SETFL, ::fcntl(m_fd, F_GETFL) | O_NONBLOCK);
        QTimer::singleShot(0, &m_context, [this] { opened(); });
    }
    void requestDisconnection() {
        if (m_open)
            QTimer::singleShot(0, &m_context, [this] { remoteClosed(); });
    }

private:
    void gotObjects(const QDBusMessage &reply, const QBluetoothAddress &address) {
        if (failed(reply)) {
            fail(QBluetoothSocket::SocketError::UnsupportedProtocolError,
                 noBluez(reply) ? QObject::tr("The Bluetooth service (BlueZ) is not running.") : errorText(reply));
            return;
        }
        const Objects objects = toObjects(reply);
        bool anyOff = false;
        const QString adapter = adapterPath(objects, &anyOff);
        if (adapter.isEmpty()) {
            fail(QBluetoothSocket::SocketError::NetworkError,
                 anyOff ? QObject::tr("Bluetooth is off.") : QObject::tr("There is no Bluetooth adapter."));
            return;
        }
        for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
            const auto device = it.value().constFind(kDevice);
            if (device != it.value().constEnd() && it.key().path().startsWith(adapter + QLatin1Char('/')) &&
                QBluetoothAddress(device->value(QStringLiteral("Address")).toString()) == address) {
                m_devicePath = it.key().path();
                break;
            }
        }
        if (m_devicePath.isEmpty()) {
            fail(QBluetoothSocket::SocketError::HostNotFoundError,
                 QObject::tr("The device is not known to this computer: pair it first."));
            return;
        }
        QDBusMessage registration = QDBusMessage::createMethodCall(kBluez, QStringLiteral("/org/bluez"),
                                                                   QStringLiteral("org.bluez.ProfileManager1"),
                                                                   QStringLiteral("RegisterProfile"));
        QVariantMap options;
        options.insert(QStringLiteral("Role"), QStringLiteral("client"));
        options.insert(QStringLiteral("AutoConnect"), false);
        registration << QVariant::fromValue(QDBusObjectPath(m_profilePath)) << m_uuid << options;
        callAsync(&m_context, registration, [this](const QDBusMessage &registered) {
            if (failed(registered)) {
                fail(denied(registered) ? QBluetoothSocket::SocketError::MissingPermissionsError
                                        : QBluetoothSocket::SocketError::UnknownSocketError,
                     errorText(registered));
                return;
            }
            m_registered = true;
            QDBusMessage connect = method(m_devicePath, kDevice, QStringLiteral("ConnectProfile"));
            connect << m_uuid;
            callAsync(
                &m_context, connect,
                [this](const QDBusMessage &done) {
                    if (!failed(done) || m_open || m_fd >= 0)
                        return; // NewConnection brings the socket
                    fail(connectError(done), errorText(done));
                },
                40000);
        });
    }

    static QBluetoothSocket::SocketError connectError(const QDBusMessage &reply) {
        const QString name = reply.errorName();
        const QString text = reply.errorMessage().toLower();
        if (name == QLatin1StringView("org.bluez.Error.NotAvailable") ||
            name == QLatin1StringView("org.bluez.Error.DoesNotExist") ||
            text.contains(QLatin1StringView("unavailable")) || text.contains(QLatin1StringView("not found")))
            return QBluetoothSocket::SocketError::ServiceNotFoundError;
        if (text.contains(QLatin1StringView("host is down")) || text.contains(QLatin1StringView("timeout")) ||
            text.contains(QLatin1StringView("page")))
            return QBluetoothSocket::SocketError::HostNotFoundError;
        if (denied(reply))
            return QBluetoothSocket::SocketError::MissingPermissionsError;
        return QBluetoothSocket::SocketError::NetworkError;
    }

    void opened() {
        if (m_closed || m_fd < 0)
            return;
        m_timer.stop();
        m_open = true;
        if (m_write)
            m_write->setEnabled(false);
        else {
            m_write = std::make_unique<QSocketNotifier>(m_fd, QSocketNotifier::Write);
            m_write->setEnabled(false);
            QObject::connect(m_write.get(), &QSocketNotifier::activated, &m_context, [this] { flush(); });
        }
        m_read = std::make_unique<QSocketNotifier>(m_fd, QSocketNotifier::Read);
        QObject::connect(m_read.get(), &QSocketNotifier::activated, &m_context, [this] { readable(); });
        listener()->socketConnected(m_channel);
    }

    void readable() {
        QByteArray data;
        char buffer[1024];
        for (;;) {
            const ssize_t n = ::read(m_fd, buffer, sizeof buffer);
            if (n > 0) {
                data.append(buffer, qsizetype(n));
                continue;
            }
            const int error = errno;
            if (n < 0 && error == EINTR)
                continue;
            if (!data.isEmpty())
                listener()->socketData(data);
            if (m_closed)
                return;
            if (n == 0) {
                remoteClosed();
                return;
            }
            if (error == EAGAIN || error == EWOULDBLOCK)
                return;
            if (error == ECONNRESET || error == ENOTCONN)
                remoteClosed();
            else
                fail(errorFor(error), textFor(error));
            return;
        }
    }

    void flush() {
        qint64 written = 0;
        while (!m_pending.isEmpty()) {
            const ssize_t n = ::write(m_fd, m_pending.constData(), size_t(m_pending.size()));
            if (n > 0) {
                m_pending.remove(0, qsizetype(n));
                written += n;
                continue;
            }
            if (n < 0 && errno == EINTR)
                continue;
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                m_write->setEnabled(true);
                break;
            }
            const int error = errno;
            if (written > 0)
                listener()->socketWritten(written);
            fail(errorFor(error), textFor(error));
            return;
        }
        if (m_pending.isEmpty() && m_write)
            m_write->setEnabled(false);
        if (written > 0)
            listener()->socketWritten(written);
    }

    void remoteClosed() {
        close();
        listener()->socketClosed();
    }

    void fail(QBluetoothSocket::SocketError error, const QString &text) {
        if (m_closed)
            return;
        close();
        listener()->socketFailed(error, text);
    }

    void failLater(int error) {
        QTimer::singleShot(0, &m_context, [this, error] { fail(errorFor(error), textFor(error)); });
    }

    QObject m_context;
    QTimer m_timer;
    std::unique_ptr<QSocketNotifier> m_read;
    std::unique_ptr<QSocketNotifier> m_write;
    std::unique_ptr<ProfileObject> m_profile;
    QByteArray m_pending;
    QString m_uuid;
    QString m_profilePath;
    QString m_devicePath;
    int m_fd = -1;
    quint16 m_channel = 0;
    bool m_open = false;
    bool m_closed = false;
    bool m_registered = false;
};

bool ProfileObject::handleMessage(const QDBusMessage &message, const QDBusConnection &connection) {
    const QString member = message.member();
    if (member == QLatin1StringView("NewConnection")) {
        const QDBusUnixFileDescriptor fd = message.arguments().value(1).value<QDBusUnixFileDescriptor>();
        connection.send(message.createReply());
        if (fd.isValid())
            m_socket->newConnection(fd.fileDescriptor());
        return true;
    }
    if (member == QLatin1StringView("RequestDisconnection")) {
        connection.send(message.createReply());
        m_socket->requestDisconnection();
        return true;
    }
    if (member == QLatin1StringView("Release")) {
        connection.send(message.createReply());
        return true;
    }
    return false;
}

} // namespace

std::unique_ptr<SocketBackend> createSocketBackend(SocketBackend::Listener *listener) {
    return std::make_unique<BluezSocket>(listener);
}

std::unique_ptr<ScanBackend> createScanBackend(ScanBackend::Listener *listener) {
    return std::make_unique<BluezScan>(listener);
}

std::unique_ptr<CentralBackend> createCentralBackend(const QBluetoothDeviceInfo &device,
                                                     CentralBackend::Listener *listener) {
    return std::make_unique<BluezCentral>(device, listener);
}

QBluetoothDeviceDiscoveryAgent::DiscoveryMethods supportedDiscoveryMethods() {
    return QBluetoothDeviceDiscoveryAgent::LowEnergyMethod;
}

} // namespace QtBluetoothPrivate

#include "moc_qbluetoothrelay_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
