// MIT License - see LICENSE
//
// The peripheral role of QLowEnergyController on BlueZ. The local services are exported on the system bus as a GATT
// application (an object manager with GattService1, GattCharacteristic1 and GattDescriptor1 objects below it) and
// registered with GattManager1.RegisterApplication; the advertisement is an LEAdvertisement1 object registered with
// LEAdvertisingManager1.RegisterAdvertisement. BlueZ calls the objects back when a central reads or writes.
#include "qbluez_p.h"
#include "qlowenergycontroller_p.h"
#include "qlowenergyservice_p.h"

#include <QtBluetooth/qlowenergyservice.h>
#include <QtCore/qatomic.h>
#include <QtCore/qdebug.h>
#include <QtCore/qtimer.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusvirtualobject.h>

namespace {

constexpr char unknownMethod[] = "org.freedesktop.DBus.Error.UnknownMethod";
constexpr char notPermitted[] = "org.bluez.Error.NotPermitted";
constexpr char invalidOffset[] = "org.bluez.Error.InvalidOffset";
constexpr char invalidLength[] = "org.bluez.Error.InvalidValueLength";

QString uuidText(const QBluetoothUuid &uuid) { return uuid.toString(QUuid::WithoutBraces); }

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

QStringList characteristicFlags(const QLowEnergyServicePrivate::Characteristic &c) {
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

QStringList descriptorFlags(const QLowEnergyServicePrivate::Descriptor &d) {
    QStringList flags;
    if (d.readable)
        addAccessFlags(&flags, "read", d.readConstraints);
    if (d.writable)
        addAccessFlags(&flags, "write", d.writeConstraints);
    return flags;
}

QAtomicInt applicationCount;

} // namespace

// The exported objects of one peripheral controller.
class NtGattApplication : public QDBusVirtualObject {
public:
    explicit NtGattApplication(QLowEnergyControllerPrivate *owner)
        : controller(owner),
          root(QStringLiteral("/org/qtproject/nt/bluetooth/gatt%1").arg(applicationCount.fetchAndAddRelaxed(1) + 1)) {}

    QString introspect(const QString &) const override { return QString(); }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    QString advertisementPath() const { return root + QStringLiteral("/advertisement0"); }
    bool exportObjects() {
        if (!exported)
            exported = NtBluez::Manager::instance()->bus().registerVirtualObject(root, this, QDBusConnection::SubPath);
        return exported;
    }
    void unexportObjects() {
        if (exported)
            NtBluez::Manager::instance()->bus().unregisterObject(root, QDBusConnection::UnregisterTree);
        exported = false;
    }

    QList<QLowEnergyServicePrivate *> services() const {
        QList<QLowEnergyServicePrivate *> list;
        for (const QPointer<QLowEnergyService> &service : std::as_const(controller->serviceObjects))
            if (service && QLowEnergyServicePrivate::of(service)->local)
                list.append(QLowEnergyServicePrivate::of(service));
        return list;
    }

    struct Target {
        QLowEnergyServicePrivate *service = nullptr;
        QLowEnergyHandle characteristic = 0;
        QLowEnergyHandle descriptor = 0;
    };
    Target find(const QString &path) const {
        const QList<QLowEnergyServicePrivate *> list = services();
        for (QLowEnergyServicePrivate *service : list) {
            if (service->path == path)
                return {service, 0, 0};
            for (auto c = service->characteristics.cbegin(); c != service->characteristics.cend(); ++c) {
                if (c->path == path)
                    return {service, c.key(), 0};
                for (auto d = c->descriptors.cbegin(); d != c->descriptors.cend(); ++d)
                    if (!d->path.isEmpty() && d->path == path)
                        return {service, c.key(), d.key()};
            }
        }
        return {};
    }

    NtBluez::Interfaces interfacesOf(const QString &path) const;
    NtBluez::ManagedObjects managedObjects() const;

    QLowEnergyControllerPrivate *controller;
    QString root;
    QVariantMap advertisement; // the properties of the LEAdvertisement1 object
    QLowEnergyHandle nextHandle = 0;
    int serviceCount = 0;
    bool exported = false;
    bool registered = false; // the application, with BlueZ
    bool stale = false;      // services were added since it was registered
};

NtBluez::Interfaces NtGattApplication::interfacesOf(const QString &path) const {
    NtBluez::Interfaces interfaces;
    if (path == advertisementPath()) {
        interfaces.insert(QLatin1String(NtBluez::advertisementInterface), advertisement);
        return interfaces;
    }
    const Target target = find(path);
    if (!target.service)
        return interfaces;
    QVariantMap properties;
    if (!target.characteristic) {
        properties.insert(QStringLiteral("UUID"), uuidText(target.service->uuid));
        properties.insert(QStringLiteral("Primary"), target.service->type.testFlag(QLowEnergyService::PrimaryService));
        QList<QDBusObjectPath> includes;
        const QList<QLowEnergyServicePrivate *> list = services();
        for (const QBluetoothUuid &uuid : std::as_const(target.service->includedUuids))
            for (QLowEnergyServicePrivate *other : list)
                if (other->uuid == uuid)
                    includes.append(QDBusObjectPath(other->path));
        properties.insert(QStringLiteral("Includes"), QVariant::fromValue(includes));
        interfaces.insert(QLatin1String(NtBluez::gattServiceInterface), properties);
        return interfaces;
    }
    const QLowEnergyServicePrivate::Characteristic &c = target.service->characteristics[target.characteristic];
    if (!target.descriptor) {
        properties.insert(QStringLiteral("UUID"), uuidText(c.uuid));
        properties.insert(QStringLiteral("Service"), QVariant::fromValue(QDBusObjectPath(target.service->path)));
        properties.insert(QStringLiteral("Flags"), characteristicFlags(c));
        properties.insert(QStringLiteral("Value"), c.value);
        if (c.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate))
            properties.insert(QStringLiteral("Notifying"), c.notifying);
        interfaces.insert(QLatin1String(NtBluez::gattCharacteristicInterface), properties);
        return interfaces;
    }
    const QLowEnergyServicePrivate::Descriptor &d = c.descriptors[target.descriptor];
    properties.insert(QStringLiteral("UUID"), uuidText(d.uuid));
    properties.insert(QStringLiteral("Characteristic"), QVariant::fromValue(QDBusObjectPath(c.path)));
    properties.insert(QStringLiteral("Flags"), descriptorFlags(d));
    interfaces.insert(QLatin1String(NtBluez::gattDescriptorInterface), properties);
    return interfaces;
}

NtBluez::ManagedObjects NtGattApplication::managedObjects() const {
    NtBluez::ManagedObjects objects;
    const QList<QLowEnergyServicePrivate *> list = services();
    for (QLowEnergyServicePrivate *service : list) {
        objects.insert(QDBusObjectPath(service->path), interfacesOf(service->path));
        for (const QLowEnergyServicePrivate::Characteristic &c : std::as_const(service->characteristics)) {
            objects.insert(QDBusObjectPath(c.path), interfacesOf(c.path));
            for (const QLowEnergyServicePrivate::Descriptor &d : c.descriptors)
                if (!d.path.isEmpty())
                    objects.insert(QDBusObjectPath(d.path), interfacesOf(d.path));
        }
    }
    return objects;
}

bool NtGattApplication::handleMessage(const QDBusMessage &message, const QDBusConnection &bus) {
    const QString path = message.path();
    const QString interface = message.interface();
    const QString member = message.member();
    const QVariantList arguments = message.arguments();

    if (member == QLatin1String("GetManagedObjects")) {
        if (path != root)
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
            QLowEnergyControllerPrivate *owner = controller;
            QTimer::singleShot(0, owner, [owner] {
                owner->advertising = false;
                if (owner->state == QLowEnergyController::AdvertisingState)
                    owner->setState(QLowEnergyController::UnconnectedState);
            });
            return bus.send(message.createReply());
        }
        return bus.send(message.createErrorReply(QLatin1String(unknownMethod), member));
    }

    const Target target = find(path);
    if (!target.service || !target.characteristic)
        return bus.send(message.createErrorReply(QLatin1String(unknownMethod), QStringLiteral("No such object")));
    QLowEnergyServicePrivate *service = target.service;
    const QLowEnergyHandle characteristicHandle = target.characteristic;
    const QLowEnergyHandle descriptorHandle = target.descriptor;
    QLowEnergyServicePrivate::Characteristic &c = service->characteristics[characteristicHandle];
    const QPointer<QLowEnergyServicePrivate> alive(service);

    if (member == QLatin1String("ReadValue") || member == QLatin1String("WriteValue")) {
        const bool write = member == QLatin1String("WriteValue");
        const QVariantMap options = NtBluez::normalize(arguments.value(write ? 1 : 0)).toMap();
        const qsizetype offset = options.value(QStringLiteral("offset")).toInt();
        if (descriptorHandle) {
            QLowEnergyServicePrivate::Descriptor &d = c.descriptors[descriptorHandle];
            if (!(write ? d.writable : d.readable))
                return bus.send(message.createErrorReply(QLatin1String(notPermitted), QStringLiteral("Not permitted")));
            if (offset < 0 || offset > d.value.size())
                return bus.send(message.createErrorReply(QLatin1String(invalidOffset), QStringLiteral("Bad offset")));
            if (!write)
                return bus.send(message.createReply(d.value.mid(offset)));
            const QByteArray value = d.value.left(offset) + NtBluez::normalize(arguments.value(0)).toByteArray();
            d.value = value;
            bus.send(message.createReply());
            QTimer::singleShot(0, service, [alive, characteristicHandle, descriptorHandle, value] {
                if (alive && alive->q)
                    emit alive->q->descriptorWritten(alive->descriptorObject(characteristicHandle, descriptorHandle),
                                                     value);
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
        QTimer::singleShot(0, service, [alive, characteristicHandle, value] {
            if (alive && alive->q)
                emit alive->q->characteristicChanged(alive->characteristicObject(characteristicHandle), value);
        });
        return true;
    }
    if (member == QLatin1String("StartNotify") || member == QLatin1String("StopNotify")) {
        if (descriptorHandle ||
            !(c.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate)))
            return bus.send(message.createErrorReply(QLatin1String(notPermitted), QStringLiteral("Not permitted")));
        const bool on = member == QLatin1String("StartNotify");
        c.notifying = on;
        QLowEnergyHandle cccd = 0;
        for (auto d = c.descriptors.begin(); d != c.descriptors.end(); ++d) {
            if (d->uuid == cccdUuid()) {
                d->value = !on ? QLowEnergyCharacteristic::CCCDDisable
                           : (c.properties & QLowEnergyCharacteristic::Notify)
                               ? QLowEnergyCharacteristic::CCCDEnableNotification
                               : QLowEnergyCharacteristic::CCCDEnableIndication;
                cccd = d.key();
            }
        }
        bus.send(message.createReply());
        if (cccd) {
            const QByteArray value = c.descriptors.value(cccd).value;
            QTimer::singleShot(0, service, [alive, characteristicHandle, cccd, value] {
                if (alive && alive->q)
                    emit alive->q->descriptorWritten(alive->descriptorObject(characteristicHandle, cccd), value);
            });
        }
        return true;
    }
    if (member == QLatin1String("Confirm"))
        return bus.send(message.createReply());
    return bus.send(message.createErrorReply(QLatin1String(unknownMethod), member));
}

// ---- the controller's peripheral role ------------------------------------------------------------

QLowEnergyControllerPrivate::~QLowEnergyControllerPrivate() {
    if (!application)
        return;
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    if (advertising)
        manager->call(adapter, NtBluez::advertisingManagerInterface, "UnregisterAdvertisement",
                      {QVariant::fromValue(QDBusObjectPath(application->advertisementPath()))}, nullptr);
    if (application->registered)
        manager->call(adapter, NtBluez::gattManagerInterface, "UnregisterApplication",
                      {QVariant::fromValue(QDBusObjectPath(application->root))}, nullptr);
    application->unexportObjects();
    delete application;
}

QLowEnergyService *QLowEnergyControllerPrivate::addService(const QLowEnergyServiceData &data, QObject *parent) {
    if (role != QLowEnergyController::PeripheralRole) {
        qWarning("QLowEnergyController::addService: not in the peripheral role");
        return nullptr;
    }
    if (!data.isValid()) {
        qWarning("QLowEnergyController::addService: the service data is not valid");
        return nullptr;
    }
    if (!application)
        application = new NtGattApplication(this);
    auto *service = new QLowEnergyServicePrivate;
    service->local = true;
    service->controller = this;
    service->uuid = data.uuid();
    service->type = data.type() == QLowEnergyServiceData::ServiceTypePrimary ? QLowEnergyService::PrimaryService
                                                                             : QLowEnergyService::IncludedService;
    service->state = QLowEnergyService::LocalService;
    service->path = application->root + QStringLiteral("/service%1").arg(application->serviceCount++);
    const QList<QLowEnergyService *> included = data.includedServices();
    for (QLowEnergyService *other : included)
        if (other)
            service->includedUuids.append(other->serviceUuid());
    ++application->nextHandle; // the service declaration
    const QList<QLowEnergyCharacteristicData> characteristics = data.characteristics();
    for (const QLowEnergyCharacteristicData &cd : characteristics) {
        QLowEnergyServicePrivate::Characteristic c;
        const QLowEnergyHandle handle = ++application->nextHandle;
        c.uuid = cd.uuid();
        c.value = cd.value();
        c.properties = cd.properties();
        c.readConstraints = cd.readConstraints();
        c.writeConstraints = cd.writeConstraints();
        c.minimumLength = cd.minimumValueLength();
        c.maximumLength = cd.maximumValueLength();
        c.path = service->path + QStringLiteral("/char%1").arg(handle, 4, 16, QLatin1Char('0'));
        const QList<QLowEnergyDescriptorData> descriptors = cd.descriptors();
        for (const QLowEnergyDescriptorData &dd : descriptors) {
            QLowEnergyServicePrivate::Descriptor d;
            const QLowEnergyHandle descriptorHandle = ++application->nextHandle;
            d.uuid = dd.uuid();
            d.value = dd.value();
            d.readable = dd.isReadable();
            d.writable = dd.isWritable();
            d.readConstraints = dd.readConstraints();
            d.writeConstraints = dd.writeConstraints();
            // BlueZ keeps the CCCD itself: it is not exported, and StartNotify and StopNotify stand for its writes.
            if (d.uuid != cccdUuid())
                d.path = c.path + QStringLiteral("/desc%1").arg(descriptorHandle, 4, 16, QLatin1Char('0'));
            c.descriptors.insert(descriptorHandle, d);
        }
        const bool notifies = c.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate);
        const bool hasCccd =
            std::any_of(c.descriptors.cbegin(), c.descriptors.cend(),
                        [](const QLowEnergyServicePrivate::Descriptor &d) { return d.uuid == cccdUuid(); });
        if (notifies && !hasCccd) {
            QLowEnergyServicePrivate::Descriptor d;
            d.uuid = cccdUuid();
            d.value = QLowEnergyCharacteristic::CCCDDisable;
            d.writable = true;
            c.descriptors.insert(++application->nextHandle, d);
        }
        service->characteristics.insert(handle, c);
    }
    auto *object = QLowEnergyServicePrivate::create(service, parent);
    serviceObjects.append(object);
    if (application->registered) {
        application->stale = true;
        if (advertising) {
            // Offer the new service at once: BlueZ reads an application only when it is registered.
            NtBluez::Manager *manager = NtBluez::Manager::instance();
            const QString root = application->root;
            const QPointer<QLowEnergyControllerPrivate> alive(this);
            manager->call(adapter, NtBluez::gattManagerInterface, "UnregisterApplication",
                          {QVariant::fromValue(QDBusObjectPath(root))},
                          [this, alive, manager, root](const QDBusMessage &) {
                              if (!alive || !application)
                                  return;
                              application->registered = false;
                              manager->call(adapter, NtBluez::gattManagerInterface, "RegisterApplication",
                                            {QVariant::fromValue(QDBusObjectPath(root)), QVariantMap()},
                                            [this, alive](const QDBusMessage &reply) {
                                                if (!alive || !application)
                                                    return;
                                                application->registered = reply.type() == QDBusMessage::ReplyMessage;
                                                application->stale = !application->registered;
                                            });
                          });
        }
    }
    return object;
}

void QLowEnergyControllerPrivate::startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                                                   const QLowEnergyAdvertisingData &data,
                                                   const QLowEnergyAdvertisingData &scanResponse) {
    if (role != QLowEnergyController::PeripheralRole) {
        qWarning("QLowEnergyController::startAdvertising: not in the peripheral role");
        return;
    }
    if (state == QLowEnergyController::AdvertisingState || advertising)
        stopAdvertising();
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    adapter = manager->adapterPath(localAddress);
    if (adapter.isEmpty() || !manager->hasInterface(adapter, NtBluez::advertisingManagerInterface)) {
        setError(QLowEnergyController::AdvertisingError,
                 QStringLiteral("There is no Bluetooth adapter that can advertise, or BlueZ is not running"));
        return;
    }
    if (!application)
        application = new NtGattApplication(this);
    if (!application->exportObjects()) {
        setError(QLowEnergyController::AdvertisingError, QStringLiteral("Cannot export the GATT application"));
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
    application->advertisement = properties;
    if (!data.rawData().isEmpty() || !scanResponse.rawData().isEmpty())
        qWarning("QLowEnergyController::startAdvertising: raw advertising data is not supported by BlueZ");

    error = QLowEnergyController::NoError;
    errorText.clear();
    const quint64 mine = ++round;
    const QPointer<QLowEnergyControllerPrivate> alive(this);
    const auto failed = [this](const QDBusMessage &reply) {
        setError(QLowEnergyController::AdvertisingError, reply.errorMessage());
    };
    const auto advertise = [this, alive, mine, manager, failed] {
        manager->call(adapter, NtBluez::advertisingManagerInterface, "RegisterAdvertisement",
                      {QVariant::fromValue(QDBusObjectPath(application->advertisementPath())), QVariantMap()},
                      [this, alive, mine, failed](const QDBusMessage &reply) {
                          if (!alive || mine != round)
                              return;
                          if (reply.type() != QDBusMessage::ReplyMessage) {
                              failed(reply);
                              return;
                          }
                          advertising = true;
                          if (state == QLowEnergyController::UnconnectedState)
                              setState(QLowEnergyController::AdvertisingState);
                      });
    };
    const bool hasServices =
        std::any_of(serviceObjects.cbegin(), serviceObjects.cend(),
                    [](const QPointer<QLowEnergyService> &s) { return s && QLowEnergyServicePrivate::of(s)->local; });
    if (!hasServices || (application->registered && !application->stale)) {
        advertise();
        return;
    }
    const auto registerApplication = [this, alive, mine, manager, advertise, failed] {
        manager->call(adapter, NtBluez::gattManagerInterface, "RegisterApplication",
                      {QVariant::fromValue(QDBusObjectPath(application->root)), QVariantMap()},
                      [this, alive, mine, advertise, failed](const QDBusMessage &reply) {
                          if (!alive || mine != round)
                              return;
                          if (reply.type() != QDBusMessage::ReplyMessage) {
                              failed(reply);
                              return;
                          }
                          application->registered = true;
                          application->stale = false;
                          advertise();
                      });
    };
    if (application->registered) {
        manager->call(adapter, NtBluez::gattManagerInterface, "UnregisterApplication",
                      {QVariant::fromValue(QDBusObjectPath(application->root))},
                      [this, alive, mine, registerApplication](const QDBusMessage &) {
                          if (!alive || mine != round)
                              return;
                          application->registered = false;
                          registerApplication();
                      });
        return;
    }
    registerApplication();
}

void QLowEnergyControllerPrivate::stopAdvertising() {
    if (role != QLowEnergyController::PeripheralRole)
        return;
    ++round;
    if (advertising && application)
        NtBluez::Manager::instance()->call(adapter, NtBluez::advertisingManagerInterface, "UnregisterAdvertisement",
                                           {QVariant::fromValue(QDBusObjectPath(application->advertisementPath()))},
                                           [](const QDBusMessage &) {});
    advertising = false;
    if (state == QLowEnergyController::AdvertisingState)
        setState(QLowEnergyController::UnconnectedState);
}

void QLowEnergyControllerPrivate::peripheralDeviceChanged(const QString &objectPath, const QVariantMap &changed) {
    if (!changed.contains(QStringLiteral("Connected")))
        return;
    const bool connectedNow = changed.value(QStringLiteral("Connected")).toBool();
    if (connectedNow && device.isEmpty() && state == QLowEnergyController::AdvertisingState) {
        device = objectPath;
        stopAdvertising(); // as Qt does: a connected peripheral stops advertising
        setState(QLowEnergyController::ConnectedState);
        emit q->connected();
    } else if (!connectedNow && objectPath == device) {
        connectionLost();
    }
}

void QLowEnergyControllerPrivate::writeLocalCharacteristic(QLowEnergyServicePrivate *service, QLowEnergyHandle handle,
                                                           const QByteArray &value) {
    QLowEnergyServicePrivate::Characteristic &c = service->characteristics[handle];
    c.value = value;
    if (!c.notifying || !application || !application->exported)
        return;
    QDBusMessage signal = QDBusMessage::createSignal(c.path, QLatin1String(NtBluez::propertiesInterface),
                                                     QStringLiteral("PropertiesChanged"));
    QVariantMap changed;
    changed.insert(QStringLiteral("Value"), value);
    signal.setArguments({QLatin1String(NtBluez::gattCharacteristicInterface), changed, QStringList()});
    NtBluez::Manager::instance()->bus().send(signal);
}
