// MIT License - see LICENSE
//
// The Bluetooth Low Energy peripheral role on BlueZ. The local services are exported on the system bus as a GATT
// application (an object manager with GattService1, GattCharacteristic1 and GattDescriptor1 objects below it) and
// registered with GattManager1.RegisterApplication; the advertisement is an LEAdvertisement1 object registered with
// LEAdvertisingManager1.RegisterAdvertisement. BlueZ calls the objects back when a central reads or writes.
#include <QtCore/qatomic.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusvirtualobject.h>

#include <algorithm>

#include "qbluetoothbackend_p.h"
#include "qbluez_p.h"

namespace QtBluetoothPrivate {

namespace {

constexpr char unknownMethod[] = "org.freedesktop.DBus.Error.UnknownMethod";
constexpr char notPermitted[] = "org.bluez.Error.NotPermitted";
constexpr char invalidOffset[] = "org.bluez.Error.InvalidOffset";
constexpr char invalidLength[] = "org.bluez.Error.InvalidValueLength";

QString uuidText(const QBluetoothUuid &uuid) { return uuid.toString(QUuid::WithoutBraces); }

bool isCccd(const QBluetoothUuid &uuid) {
    return uuid == QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
}

// BlueZ's flags for reading or writing under the given constraints.
void addAccessFlags(QStringList *flags, const char *access, QBluetooth::AttAccessConstraints constraints) {
    const QString name = QString::fromLatin1(access);
    if (constraints & QBluetooth::AttAccessConstraint::AttAuthenticationRequired)
        flags->append(QStringLiteral("encrypt-authenticated-") + name);
    else if (constraints & QBluetooth::AttAccessConstraint::AttEncryptionRequired)
        flags->append(QStringLiteral("encrypt-") + name);
    else
        flags->append(name);
    if ((constraints & QBluetooth::AttAccessConstraint::AttAuthorizationRequired) &&
        !flags->contains(QStringLiteral("authorize")))
        flags->append(QStringLiteral("authorize"));
}

QStringList characteristicFlags(const GattCharacteristic &c) {
    QStringList flags;
    const auto p = c.properties;
    if (p & QLowEnergyCharacteristic::Broadcasting)
        flags.append(QStringLiteral("broadcast"));
    if (p & QLowEnergyCharacteristic::Read)
        addAccessFlags(&flags, "read", c.readConstraints);
    if (p & QLowEnergyCharacteristic::WriteNoResponse)
        flags.append(QStringLiteral("write-without-response"));
    if (p & QLowEnergyCharacteristic::Write)
        addAccessFlags(&flags, "write", c.writeConstraints);
    if (p & QLowEnergyCharacteristic::Notify)
        flags.append(QStringLiteral("notify"));
    if (p & QLowEnergyCharacteristic::Indicate)
        flags.append(QStringLiteral("indicate"));
    if (p & QLowEnergyCharacteristic::WriteSigned)
        flags.append(QStringLiteral("authenticated-signed-writes"));
    if (p & QLowEnergyCharacteristic::ExtendedProperty)
        flags.append(QStringLiteral("extended-properties"));
    return flags;
}

QStringList descriptorFlags(const GattDescriptor &d) {
    QStringList flags;
    if (d.readable)
        addAccessFlags(&flags, "read", d.readConstraints);
    if (d.writable)
        addAccessFlags(&flags, "write", d.writeConstraints);
    return flags;
}

QAtomicInt applicationCount;

} // namespace

class BluezPeripheral;

// The exported objects: the GATT application and the advertisement.
class BluezGattApplication final : public QDBusVirtualObject {
public:
    explicit BluezGattApplication(BluezPeripheral *owner) : m_owner(owner) {}
    QString introspect(const QString &) const override { return QString(); }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

private:
    BluezPeripheral *m_owner;
};

class BluezPeripheral final : public QObject, public PeripheralBackend {
public:
    BluezPeripheral(const QBluetoothAddress &localDevice, Listener *listener)
        : PeripheralBackend(listener), m_local(localDevice), m_application(this),
          m_root(QStringLiteral("/org/qtproject/nt/bluetooth/gatt%1").arg(applicationCount.fetchAndAddRelaxed(1) + 1)) {
        NtBluez::Manager *manager = NtBluez::Manager::instance();
        connect(manager, &NtBluez::Manager::propertiesChanged, this,
                [this](const QString &path, const QString &interface, const QVariantMap &changed, const QStringList &) {
                    if (interface == QLatin1String(NtBluez::deviceInterface))
                        deviceChanged(path, changed);
                });
        connect(manager, &NtBluez::Manager::daemonLost, this, [this] {
            m_registered = false;
            const bool wasAdvertising = m_advertising;
            m_advertising = false;
            if (wasAdvertising)
                this->listener()->peripheralAdvertisingStopped();
            if (!m_device.isEmpty()) {
                m_device.clear();
                this->listener()->peripheralDisconnected();
            }
        });
    }

    ~BluezPeripheral() override {
        NtBluez::Manager *manager = NtBluez::Manager::instance();
        if (m_advertising)
            manager->call(m_adapter, NtBluez::advertisingManagerInterface, "UnregisterAdvertisement",
                          {QVariant::fromValue(QDBusObjectPath(advertisementPath()))}, nullptr);
        if (m_registered)
            manager->call(m_adapter, NtBluez::gattManagerInterface, "UnregisterApplication",
                          {QVariant::fromValue(QDBusObjectPath(m_root))}, nullptr);
        if (m_exported)
            manager->bus().unregisterObject(m_root, QDBusConnection::UnregisterTree);
    }

    // ---- PeripheralBackend ----

    void addService(const GattService &service) override {
        Service s;
        s.data = service;
        s.path = m_root + QStringLiteral("/service%1").arg(m_services.size());
        for (qsizetype i = 0; i < service.characteristics.size(); ++i) {
            const GattCharacteristic &c = service.characteristics.at(i);
            const QString path = s.path + QStringLiteral("/char%1").arg(i);
            s.characteristicPaths.append(path);
            s.notifying.append(false);
            QStringList descriptorPaths;
            for (qsizetype j = 0; j < c.descriptors.size(); ++j)
                // BlueZ keeps the client configuration descriptor itself: it is not exported, and StartNotify and
                // StopNotify stand for its writes.
                descriptorPaths.append(isCccd(c.descriptors.at(j).uuid) ? QString()
                                                                        : path + QStringLiteral("/desc%1").arg(j));
            s.descriptorPaths.append(descriptorPaths);
        }
        m_services.append(s);
        if (!m_registered)
            return;
        m_stale = true;
        if (!m_advertising)
            return;
        // Offer the new service at once: BlueZ reads an application only when it is registered.
        NtBluez::Manager *manager = NtBluez::Manager::instance();
        const QPointer<BluezPeripheral> alive(this);
        manager->call(m_adapter, NtBluez::gattManagerInterface, "UnregisterApplication",
                      {QVariant::fromValue(QDBusObjectPath(m_root))}, [this, alive, manager](const QDBusMessage &) {
                          if (!alive)
                              return;
                          m_registered = false;
                          manager->call(m_adapter, NtBluez::gattManagerInterface, "RegisterApplication",
                                        {QVariant::fromValue(QDBusObjectPath(m_root)), QVariantMap()},
                                        [this, alive](const QDBusMessage &reply) {
                                            if (!alive)
                                                return;
                                            m_registered = reply.type() == QDBusMessage::ReplyMessage;
                                            m_stale = !m_registered;
                                        });
                      });
    }

    void startAdvertising(const QLowEnergyAdvertisingParameters &parameters, const QLowEnergyAdvertisingData &data,
                          const QLowEnergyAdvertisingData &scanResponse) override;

    void stopAdvertising() override {
        ++m_round;
        if (m_advertising)
            NtBluez::Manager::instance()->call(
                m_adapter, NtBluez::advertisingManagerInterface, "UnregisterAdvertisement",
                {QVariant::fromValue(QDBusObjectPath(advertisementPath()))}, [](const QDBusMessage &) {});
        m_advertising = false;
    }

    void setValue(const QString &characteristicId, const QByteArray &value) override {
        qsizetype s = -1;
        qsizetype c = -1;
        if (!findCharacteristic(characteristicId, &s, &c))
            return;
        m_services[s].data.characteristics[c].value = value;
        if (!m_services.at(s).notifying.at(c) || !m_exported)
            return;
        QDBusMessage signal = QDBusMessage::createSignal(m_services.at(s).characteristicPaths.at(c),
                                                         QLatin1String(NtBluez::propertiesInterface),
                                                         QStringLiteral("PropertiesChanged"));
        QVariantMap changed;
        changed.insert(QStringLiteral("Value"), value);
        signal.setArguments({QLatin1String(NtBluez::gattCharacteristicInterface), changed, QStringList()});
        NtBluez::Manager::instance()->bus().send(signal);
    }

    void setDescriptorValue(const QString &descriptorId, const QByteArray &value) override {
        for (Service &s : m_services)
            for (GattCharacteristic &c : s.data.characteristics)
                for (GattDescriptor &d : c.descriptors)
                    if (d.id == descriptorId)
                        d.value = value;
    }

    void disconnectFromDevice() override {
        if (m_device.isEmpty())
            return;
        NtBluez::Manager::instance()->call(m_device, NtBluez::deviceInterface, "Disconnect", {},
                                           [](const QDBusMessage &) {});
    }

    // ---- the exported objects ----

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus);

private:
    friend class BluezGattApplication;

    struct Service {
        GattService data;
        QString path;
        QStringList characteristicPaths;
        QList<QStringList> descriptorPaths; // empty for a client configuration descriptor
        QList<bool> notifying;
    };

    // Where an object path points: a service (c < 0), a characteristic (d < 0) or a descriptor.
    struct Target {
        qsizetype s = -1;
        qsizetype c = -1;
        qsizetype d = -1;
    };

    QString advertisementPath() const { return m_root + QStringLiteral("/advertisement0"); }

    bool exportObjects() {
        if (!m_exported)
            m_exported = NtBluez::Manager::instance()->bus().registerVirtualObject(m_root, &m_application,
                                                                                   QDBusConnection::SubPath);
        return m_exported;
    }

    bool findCharacteristic(const QString &id, qsizetype *s, qsizetype *c) const {
        for (qsizetype i = 0; i < m_services.size(); ++i)
            for (qsizetype j = 0; j < m_services.at(i).data.characteristics.size(); ++j)
                if (m_services.at(i).data.characteristics.at(j).id == id) {
                    *s = i;
                    *c = j;
                    return true;
                }
        return false;
    }

    Target find(const QString &path) const {
        for (qsizetype i = 0; i < m_services.size(); ++i) {
            const Service &s = m_services.at(i);
            if (s.path == path)
                return {i, -1, -1};
            for (qsizetype j = 0; j < s.characteristicPaths.size(); ++j) {
                if (s.characteristicPaths.at(j) == path)
                    return {i, j, -1};
                const QStringList &descriptors = s.descriptorPaths.at(j);
                for (qsizetype k = 0; k < descriptors.size(); ++k)
                    if (!descriptors.at(k).isEmpty() && descriptors.at(k) == path)
                        return {i, j, k};
            }
        }
        return {};
    }

    NtBluez::Interfaces interfacesOf(const QString &path) const;
    NtBluez::ManagedObjects managedObjects() const;

    void deviceChanged(const QString &path, const QVariantMap &changed) {
        if (!changed.contains(QStringLiteral("Connected")) || m_adapter.isEmpty() ||
            !path.startsWith(m_adapter + QLatin1Char('/')))
            return;
        const bool connectedNow = changed.value(QStringLiteral("Connected")).toBool();
        if (connectedNow && m_device.isEmpty() && m_advertising) {
            m_device = path;
            stopAdvertising(); // as Qt does: a connected peripheral stops advertising
            NtBluez::Manager *manager = NtBluez::Manager::instance();
            listener()->peripheralConnected(NtBluez::deviceInfo(manager->properties(path, NtBluez::deviceInterface)));
        } else if (!connectedNow && path == m_device) {
            m_device.clear();
            for (Service &s : m_services)
                std::fill(s.notifying.begin(), s.notifying.end(), false);
            listener()->peripheralDisconnected();
        }
    }

    QBluetoothAddress m_local;
    BluezGattApplication m_application;
    QString m_root;
    QString m_adapter;
    QString m_device; // the central connected to us
    QList<Service> m_services;
    QVariantMap m_advertisement; // the properties of the LEAdvertisement1 object
    quint64 m_round = 0;
    bool m_exported = false;
    bool m_registered = false; // the application, with BlueZ
    bool m_stale = false;      // services were added since it was registered
    bool m_advertising = false;
};

bool BluezGattApplication::handleMessage(const QDBusMessage &message, const QDBusConnection &connection) {
    return m_owner->handleMessage(message, connection);
}

NtBluez::Interfaces BluezPeripheral::interfacesOf(const QString &path) const {
    NtBluez::Interfaces interfaces;
    if (path == advertisementPath()) {
        interfaces.insert(QLatin1String(NtBluez::advertisementInterface), m_advertisement);
        return interfaces;
    }
    const Target target = find(path);
    if (target.s < 0)
        return interfaces;
    const Service &s = m_services.at(target.s);
    QVariantMap properties;
    if (target.c < 0) {
        properties.insert(QStringLiteral("UUID"), uuidText(s.data.uuid));
        properties.insert(QStringLiteral("Primary"), s.data.primary);
        QList<QDBusObjectPath> includes;
        for (const QString &id : s.data.includes)
            for (const Service &other : m_services)
                if (other.data.id == id)
                    includes.append(QDBusObjectPath(other.path));
        properties.insert(QStringLiteral("Includes"), QVariant::fromValue(includes));
        interfaces.insert(QLatin1String(NtBluez::gattServiceInterface), properties);
        return interfaces;
    }
    const GattCharacteristic &c = s.data.characteristics.at(target.c);
    const QString &characteristicPath = s.characteristicPaths.at(target.c);
    if (target.d < 0) {
        properties.insert(QStringLiteral("UUID"), uuidText(c.uuid));
        properties.insert(QStringLiteral("Service"), QVariant::fromValue(QDBusObjectPath(s.path)));
        properties.insert(QStringLiteral("Flags"), characteristicFlags(c));
        properties.insert(QStringLiteral("Value"), c.value);
        if (c.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate))
            properties.insert(QStringLiteral("Notifying"), s.notifying.at(target.c));
        interfaces.insert(QLatin1String(NtBluez::gattCharacteristicInterface), properties);
        return interfaces;
    }
    const GattDescriptor &d = c.descriptors.at(target.d);
    properties.insert(QStringLiteral("UUID"), uuidText(d.uuid));
    properties.insert(QStringLiteral("Characteristic"), QVariant::fromValue(QDBusObjectPath(characteristicPath)));
    properties.insert(QStringLiteral("Flags"), descriptorFlags(d));
    interfaces.insert(QLatin1String(NtBluez::gattDescriptorInterface), properties);
    return interfaces;
}

NtBluez::ManagedObjects BluezPeripheral::managedObjects() const {
    NtBluez::ManagedObjects objects;
    for (const Service &s : m_services) {
        objects.insert(QDBusObjectPath(s.path), interfacesOf(s.path));
        for (qsizetype j = 0; j < s.characteristicPaths.size(); ++j) {
            objects.insert(QDBusObjectPath(s.characteristicPaths.at(j)), interfacesOf(s.characteristicPaths.at(j)));
            for (const QString &path : s.descriptorPaths.at(j))
                if (!path.isEmpty())
                    objects.insert(QDBusObjectPath(path), interfacesOf(path));
        }
    }
    return objects;
}

bool BluezPeripheral::handleMessage(const QDBusMessage &message, const QDBusConnection &bus) {
    const QString path = message.path();
    const QString interface = message.interface();
    const QString member = message.member();
    const QVariantList arguments = message.arguments();

    if (member == QLatin1String("GetManagedObjects")) {
        if (path != m_root)
            return bus.send(message.createErrorReply(QLatin1String(unknownMethod), QStringLiteral("No such object")));
        return bus.send(message.createReply(QVariant::fromValue(managedObjects())));
    }
    if (interface == QLatin1String(NtBluez::propertiesInterface)) {
        const NtBluez::Interfaces interfaces = interfacesOf(path);
        const QVariantMap properties = interfaces.value(arguments.value(0).toString());
        if (member == QLatin1String("GetAll"))
            return bus.send(message.createReply(QVariant::fromValue(properties)));
        if (member == QLatin1String("Get") && properties.contains(arguments.value(1).toString()))
            return bus.send(message.createReply(
                QVariant::fromValue(QDBusVariant(properties.value(arguments.value(1).toString())))));
        return bus.send(message.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.InvalidArgs"),
                                                 QStringLiteral("No such property")));
    }
    if (path == advertisementPath()) {
        if (member == QLatin1String("Release")) {
            // BlueZ stopped the advertisement, as it does when the adapter goes away.
            const QPointer<BluezPeripheral> alive(this);
            QTimer::singleShot(0, this, [this, alive] {
                if (!alive || !m_advertising)
                    return;
                m_advertising = false;
                listener()->peripheralAdvertisingStopped();
            });
            return bus.send(message.createReply());
        }
        return bus.send(message.createErrorReply(QLatin1String(unknownMethod), member));
    }

    const Target target = find(path);
    if (target.s < 0 || target.c < 0)
        return bus.send(message.createErrorReply(QLatin1String(unknownMethod), QStringLiteral("No such object")));
    Service &s = m_services[target.s];
    GattCharacteristic &c = s.data.characteristics[target.c];
    const QPointer<BluezPeripheral> alive(this);

    if (member == QLatin1String("ReadValue") || member == QLatin1String("WriteValue")) {
        const bool write = member == QLatin1String("WriteValue");
        const QVariantMap options = NtBluez::normalize(arguments.value(write ? 1 : 0)).toMap();
        const qsizetype offset = options.value(QStringLiteral("offset")).toInt();
        if (target.d >= 0) {
            GattDescriptor &d = c.descriptors[target.d];
            if (!(write ? d.writable : d.readable))
                return bus.send(message.createErrorReply(QLatin1String(notPermitted), QStringLiteral("Not permitted")));
            if (offset < 0 || offset > d.value.size())
                return bus.send(message.createErrorReply(QLatin1String(invalidOffset), QStringLiteral("Bad offset")));
            if (!write)
                return bus.send(message.createReply(d.value.mid(offset)));
            const QByteArray value = d.value.left(offset) + NtBluez::normalize(arguments.value(0)).toByteArray();
            d.value = value;
            bus.send(message.createReply());
            const QString id = d.id;
            QTimer::singleShot(0, this, [this, alive, id, value] {
                if (alive)
                    listener()->peripheralDescriptorWritten(id, value);
            });
            return true;
        }
        const bool allowed =
            write ? bool(c.properties & (QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse |
                                         QLowEnergyCharacteristic::WriteSigned))
                  : bool(c.properties & QLowEnergyCharacteristic::Read);
        if (!allowed)
            return bus.send(message.createErrorReply(QLatin1String(notPermitted), QStringLiteral("Not permitted")));
        if (offset < 0 || offset > c.value.size())
            return bus.send(message.createErrorReply(QLatin1String(invalidOffset), QStringLiteral("Bad offset")));
        if (!write)
            return bus.send(message.createReply(c.value.mid(offset)));
        const QByteArray value = c.value.left(offset) + NtBluez::normalize(arguments.value(0)).toByteArray();
        if (value.size() > c.maximumLength || value.size() < c.minimumLength)
            return bus.send(message.createErrorReply(QLatin1String(invalidLength), QStringLiteral("Bad length")));
        c.value = value;
        bus.send(message.createReply());
        const QString id = c.id;
        QTimer::singleShot(0, this, [this, alive, id, value] {
            if (alive)
                listener()->peripheralWritten(id, value);
        });
        return true;
    }
    if (member == QLatin1String("StartNotify") || member == QLatin1String("StopNotify")) {
        if (target.d >= 0 || !(c.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate)))
            return bus.send(message.createErrorReply(QLatin1String(notPermitted), QStringLiteral("Not permitted")));
        const bool on = member == QLatin1String("StartNotify");
        s.notifying[target.c] = on;
        QString cccd;
        QByteArray value;
        for (GattDescriptor &d : c.descriptors) {
            if (!isCccd(d.uuid))
                continue;
            d.value = !on ? QLowEnergyCharacteristic::CCCDDisable
                      : (c.properties & QLowEnergyCharacteristic::Notify)
                          ? QLowEnergyCharacteristic::CCCDEnableNotification
                          : QLowEnergyCharacteristic::CCCDEnableIndication;
            cccd = d.id;
            value = d.value;
        }
        bus.send(message.createReply());
        if (!cccd.isEmpty())
            QTimer::singleShot(0, this, [this, alive, cccd, value] {
                if (alive)
                    listener()->peripheralDescriptorWritten(cccd, value);
            });
        return true;
    }
    if (member == QLatin1String("Confirm"))
        return bus.send(message.createReply());
    return bus.send(message.createErrorReply(QLatin1String(unknownMethod), member));
}

void BluezPeripheral::startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                                       const QLowEnergyAdvertisingData &data,
                                       const QLowEnergyAdvertisingData &scanResponse) {
    if (m_advertising)
        stopAdvertising();
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    m_adapter = manager->adapterPath(m_local);
    if (m_adapter.isEmpty() || !manager->hasInterface(m_adapter, NtBluez::advertisingManagerInterface)) {
        listener()->peripheralFailed(QLowEnergyController::AdvertisingError,
                                     QObject::tr("There is no Bluetooth adapter that can advertise, or BlueZ is not "
                                                 "running."));
        return;
    }
    if (!exportObjects()) {
        listener()->peripheralFailed(QLowEnergyController::AdvertisingError,
                                     QObject::tr("The GATT application cannot be put on the bus."));
        return;
    }

    QVariantMap properties;
    const bool connectable = parameters.mode() == QLowEnergyAdvertisingParameters::AdvInd;
    properties.insert(QStringLiteral("Type"), connectable ? QStringLiteral("peripheral") : QStringLiteral("broadcast"));
    QStringList uuids;
    for (const QBluetoothUuid &uuid : data.services() + scanResponse.services())
        if (!uuids.contains(uuidText(uuid)))
            uuids.append(uuidText(uuid));
    if (!uuids.isEmpty())
        properties.insert(QStringLiteral("ServiceUUIDs"), uuids);
    NtBluez::ManufacturerData manufacturer;
    for (const QLowEnergyAdvertisingData *source : {&data, &scanResponse})
        if (source->manufacturerId() != QLowEnergyAdvertisingData::invalidManufacturerId())
            manufacturer.insert(source->manufacturerId(), QDBusVariant(source->manufacturerData()));
    if (!manufacturer.isEmpty())
        properties.insert(QStringLiteral("ManufacturerData"), QVariant::fromValue(manufacturer));
    const QString name = data.localName().isEmpty() ? scanResponse.localName() : data.localName();
    if (!name.isEmpty())
        properties.insert(QStringLiteral("LocalName"), name);
    if (data.includePowerLevel() || scanResponse.includePowerLevel())
        properties.insert(QStringLiteral("Includes"), QStringList{QStringLiteral("tx-power")});
    if (connectable)
        properties.insert(QStringLiteral("Discoverable"),
                          data.discoverability() != QLowEnergyAdvertisingData::DiscoverabilityNone);
    properties.insert(QStringLiteral("MinInterval"), static_cast<uint>(parameters.minimumInterval()));
    properties.insert(QStringLiteral("MaxInterval"), static_cast<uint>(parameters.maximumInterval()));
    m_advertisement = properties;

    const quint64 mine = ++m_round;
    const QPointer<BluezPeripheral> alive(this);
    const auto failed = [this](const QDBusMessage &reply) {
        listener()->peripheralFailed(QLowEnergyController::AdvertisingError, reply.errorMessage());
    };
    const auto advertise = [this, alive, mine, manager, failed] {
        manager->call(m_adapter, NtBluez::advertisingManagerInterface, "RegisterAdvertisement",
                      {QVariant::fromValue(QDBusObjectPath(advertisementPath())), QVariantMap()},
                      [this, alive, mine, failed](const QDBusMessage &reply) {
                          if (!alive || mine != m_round)
                              return;
                          if (reply.type() != QDBusMessage::ReplyMessage) {
                              failed(reply);
                              return;
                          }
                          m_advertising = true;
                          listener()->peripheralAdvertising();
                      });
    };
    if (m_services.isEmpty() || (m_registered && !m_stale)) {
        advertise();
        return;
    }
    const auto registerApplication = [this, alive, mine, manager, advertise, failed] {
        manager->call(m_adapter, NtBluez::gattManagerInterface, "RegisterApplication",
                      {QVariant::fromValue(QDBusObjectPath(m_root)), QVariantMap()},
                      [this, alive, mine, advertise, failed](const QDBusMessage &reply) {
                          if (!alive || mine != m_round)
                              return;
                          if (reply.type() != QDBusMessage::ReplyMessage) {
                              failed(reply);
                              return;
                          }
                          m_registered = true;
                          m_stale = false;
                          advertise();
                      });
    };
    if (m_registered) {
        manager->call(m_adapter, NtBluez::gattManagerInterface, "UnregisterApplication",
                      {QVariant::fromValue(QDBusObjectPath(m_root))},
                      [this, alive, mine, registerApplication](const QDBusMessage &) {
                          if (!alive || mine != m_round)
                              return;
                          m_registered = false;
                          registerApplication();
                      });
        return;
    }
    registerApplication();
}

std::unique_ptr<PeripheralBackend> createPeripheralBackend(const QBluetoothAddress &localDevice,
                                                           PeripheralBackend::Listener *listener) {
    return std::make_unique<BluezPeripheral>(localDevice, listener);
}

} // namespace QtBluetoothPrivate
