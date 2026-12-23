// MIT License - see LICENSE
#include <QtBluetooth/qlowenergyservice.h>

#include "qbluez_p.h"
#include "qlowenergycontroller_p.h"
#include "qlowenergyservice_p.h"

#include <QtCore/qtimer.h>

#include <algorithm>

namespace {

QLowEnergyCharacteristic::PropertyTypes propertiesOf(const QStringList &flags) {
    QLowEnergyCharacteristic::PropertyTypes properties;
    for (const QString &flag : flags) {
        if (flag == QLatin1String("broadcast"))
            properties |= QLowEnergyCharacteristic::Broadcasting;
        else if (flag == QLatin1String("read"))
            properties |= QLowEnergyCharacteristic::Read;
        else if (flag == QLatin1String("write-without-response"))
            properties |= QLowEnergyCharacteristic::WriteNoResponse;
        else if (flag == QLatin1String("write"))
            properties |= QLowEnergyCharacteristic::Write;
        else if (flag == QLatin1String("notify"))
            properties |= QLowEnergyCharacteristic::Notify;
        else if (flag == QLatin1String("indicate"))
            properties |= QLowEnergyCharacteristic::Indicate;
        else if (flag == QLatin1String("authenticated-signed-writes"))
            properties |= QLowEnergyCharacteristic::WriteSigned;
        else if (flag == QLatin1String("extended-properties"))
            properties |= QLowEnergyCharacteristic::ExtendedProperty;
    }
    return properties;
}

// BlueZ names its objects after the attribute handles ("char000b", "desc000d").
QLowEnergyHandle handleOf(const QString &path) {
    const QString name = path.mid(path.lastIndexOf(QLatin1Char('/')) + 1);
    for (const char *prefix : {"char", "desc"}) {
        if (name.startsWith(QLatin1String(prefix))) {
            bool ok = false;
            const uint value = name.mid(4).toUInt(&ok, 16);
            return ok && value > 0 && value < 0xe000 ? static_cast<QLowEnergyHandle>(value) : 0;
        }
    }
    return 0;
}

QByteArray cccdValue(bool notifying, QLowEnergyCharacteristic::PropertyTypes properties) {
    if (!notifying)
        return QLowEnergyCharacteristic::CCCDDisable;
    return (properties & QLowEnergyCharacteristic::Notify) ? QLowEnergyCharacteristic::CCCDEnableNotification
                                                           : QLowEnergyCharacteristic::CCCDEnableIndication;
}

QVariantMap writeOptions(const char *type) {
    QVariantMap options;
    options.insert(QStringLiteral("type"), QString::fromLatin1(type));
    return options;
}

} // namespace

// ---- QLowEnergyServicePrivate --------------------------------------------------------------

void QLowEnergyServicePrivate::setState(QLowEnergyService::ServiceState newState) {
    if (state == newState)
        return;
    state = newState;
    if (q)
        emit q->stateChanged(newState);
}

void QLowEnergyServicePrivate::setError(QLowEnergyService::ServiceError newError) {
    error = newError;
    if (q)
        emit q->errorOccurred(newError);
}

QLowEnergyHandle QLowEnergyServicePrivate::characteristicByPath(const QString &objectPath) const {
    for (auto it = characteristics.cbegin(); it != characteristics.cend(); ++it)
        if (it->path == objectPath)
            return it.key();
    return 0;
}

void QLowEnergyServicePrivate::loadRemote() {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    characteristics.clear();
    QLowEnergyHandle fallback = 0xe000;
    const QStringList paths = manager->objectsBelow(path, NtBluez::gattCharacteristicInterface);
    for (const QString &characteristicPath : paths) {
        const QVariantMap properties = manager->properties(characteristicPath, NtBluez::gattCharacteristicInterface);
        if (properties.value(QStringLiteral("Service")).toString() != path)
            continue;
        Characteristic characteristic;
        characteristic.path = characteristicPath;
        characteristic.uuid = QBluetoothUuid(properties.value(QStringLiteral("UUID")).toString());
        characteristic.value = properties.value(QStringLiteral("Value")).toByteArray();
        characteristic.properties = propertiesOf(properties.value(QStringLiteral("Flags")).toStringList());
        characteristic.notifying = properties.value(QStringLiteral("Notifying")).toBool();
        const QStringList descriptorPaths = manager->objectsBelow(characteristicPath, NtBluez::gattDescriptorInterface);
        for (const QString &descriptorPath : descriptorPaths) {
            const QVariantMap values = manager->properties(descriptorPath, NtBluez::gattDescriptorInterface);
            Descriptor descriptor;
            descriptor.path = descriptorPath;
            descriptor.uuid = QBluetoothUuid(values.value(QStringLiteral("UUID")).toString());
            descriptor.value = values.value(QStringLiteral("Value")).toByteArray();
            descriptor.flags = values.value(QStringLiteral("Flags")).toStringList();
            if (descriptor.uuid == cccdUuid())
                descriptor.value = cccdValue(characteristic.notifying, characteristic.properties);
            QLowEnergyHandle handle = handleOf(descriptorPath);
            if (handle == 0 || characteristic.descriptors.contains(handle))
                handle = ++fallback;
            characteristic.descriptors.insert(handle, descriptor);
        }
        const bool hasCccd = std::any_of(characteristic.descriptors.cbegin(), characteristic.descriptors.cend(),
                                         [](const Descriptor &descriptor) { return descriptor.uuid == cccdUuid(); });
        if (!hasCccd &&
            (characteristic.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate))) {
            Descriptor descriptor;
            descriptor.uuid = cccdUuid();
            descriptor.value = cccdValue(characteristic.notifying, characteristic.properties);
            characteristic.descriptors.insert(++syntheticHandle, descriptor);
        }
        QLowEnergyHandle handle = handleOf(characteristicPath);
        if (handle == 0 || characteristics.contains(handle))
            handle = ++fallback;
        characteristics.insert(handle, characteristic);
    }
}

void QLowEnergyServicePrivate::readRemoteValues(QList<QPair<QLowEnergyHandle, QLowEnergyHandle>> pending,
                                                quint64 mine) {
    if (mine != round)
        return;
    if (pending.isEmpty()) {
        setState(QLowEnergyService::RemoteServiceDiscovered);
        return;
    }
    const auto [characteristicHandle, descriptorHandle] = pending.takeFirst();
    const auto it = characteristics.constFind(characteristicHandle);
    if (it == characteristics.cend()) {
        readRemoteValues(pending, mine);
        return;
    }
    const QString objectPath = descriptorHandle ? it->descriptors.value(descriptorHandle).path : it->path;
    const char *interface = descriptorHandle ? NtBluez::gattDescriptorInterface : NtBluez::gattCharacteristicInterface;
    const QPointer<QLowEnergyServicePrivate> alive(this);
    NtBluez::Manager::instance()->call(
        objectPath, interface, "ReadValue", {QVariantMap()},
        [this, alive, pending, characteristicHandle, descriptorHandle, mine](const QDBusMessage &reply) {
            if (!alive || mine != round)
                return;
            if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                const QByteArray value = NtBluez::normalize(reply.arguments().at(0)).toByteArray();
                auto c = characteristics.find(characteristicHandle);
                if (c != characteristics.end()) {
                    if (descriptorHandle) {
                        auto descriptor = c->descriptors.find(descriptorHandle);
                        if (descriptor != c->descriptors.end())
                            descriptor->value = value;
                    } else {
                        c->value = value;
                    }
                }
            }
            readRemoteValues(pending, mine); // a value that cannot be read stays empty, as in Qt
        });
}

void QLowEnergyServicePrivate::remotePropertiesChanged(const QString &objectPath, const QString &interface,
                                                       const QVariantMap &changed) {
    if (interface != QLatin1String(NtBluez::gattCharacteristicInterface))
        return;
    const QLowEnergyHandle handle = characteristicByPath(objectPath);
    if (handle == 0)
        return;
    Characteristic &characteristic = characteristics[handle];
    if (changed.contains(QStringLiteral("Notifying"))) {
        characteristic.notifying = changed.value(QStringLiteral("Notifying")).toBool();
        for (Descriptor &descriptor : characteristic.descriptors)
            if (descriptor.uuid == cccdUuid())
                descriptor.value = cccdValue(characteristic.notifying, characteristic.properties);
    }
    if (changed.contains(QStringLiteral("Value")) && characteristic.notifying) {
        // BlueZ also updates Value after a ReadValue; only a characteristic with notifications on reports changes.
        characteristic.value = changed.value(QStringLiteral("Value")).toByteArray();
        if (q && state == QLowEnergyService::RemoteServiceDiscovered)
            emit q->characteristicChanged(QLowEnergyCharacteristic(this, handle), characteristic.value);
    }
}

// ---- QLowEnergyService ---------------------------------------------------------------------

/*!
    \class QLowEnergyService
    \inmodule NtBluetooth
    \brief The QLowEnergyService class is a GATT service of a Bluetooth Low Energy device, or of this one.
    \since Nt 6.5

    In the central role, QLowEnergyController::createServiceObject() makes one for a service of the connected device.
    It starts in the RemoteService state, with no characteristics; discoverDetails() finds them and their
    descriptors, and with FullDiscovery reads their values too. Then the characteristics can be read and written, and
    a characteristic notifies its changes once its client characteristic configuration descriptor is written:

    \code
    QLowEnergyService *service = controller->createServiceObject(
        QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HeartRate), this);
    connect(service, &QLowEnergyService::stateChanged, this, [service](QLowEnergyService::ServiceState state) {
        if (state != QLowEnergyService::RemoteServiceDiscovered)
            return;
        const QLowEnergyCharacteristic measurement =
            service->characteristic(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateMeasurement));
        service->writeDescriptor(measurement.clientCharacteristicConfiguration(),
                                 QLowEnergyCharacteristic::CCCDEnableNotification);
    });
    connect(service, &QLowEnergyService::characteristicChanged, this,
            [](const QLowEnergyCharacteristic &, const QByteArray &value) { qDebug() << value.toHex(); });
    service->discoverDetails();
    \endcode

    In the peripheral role, QLowEnergyController::addService() makes one, in the LocalService state, for a service that
    this device offers. Writing one of its characteristics changes its value, and notifies the connected central if it
    has asked for notifications; characteristicChanged() reports what a central writes.

    On Linux the GATT client and server are BlueZ's, over Nt D-Bus. BlueZ switches notifications with StartNotify and
    StopNotify, so a write to the client characteristic configuration descriptor does that.

    \differences
    In the central role characteristicWritten() is not emitted for WriteWithoutResponse. Handles are BlueZ's where it
    shows them; a client characteristic configuration descriptor that BlueZ does not show as an object gets a handle
    of its own above 0xf000. A characteristic's value changes are reported with characteristicChanged() only while
    its notifications or indications are on. WriteSigned is not supported in the central role. Only Linux with BlueZ is
    supported.
    \enddifferences

    \sa QLowEnergyController, QLowEnergyCharacteristic, QLowEnergyDescriptor
*/

/*!
    \enum QLowEnergyService::ServiceType

    The kind of service.

    \value PrimaryService A primary service, which a device lists.
    \value IncludedService A service that another service includes.
*/

/*!
    \enum QLowEnergyService::ServiceError

    The errors that error() reports.

    \value NoError Nothing went wrong.
    \value OperationError The operation is not possible in this state, or the characteristic or descriptor does not
           belong to the service.
    \value CharacteristicWriteError Writing a characteristic failed.
    \value DescriptorWriteError Writing a descriptor failed.
    \value UnknownError Something else went wrong.
    \value CharacteristicReadError Reading a characteristic failed.
    \value DescriptorReadError Reading a descriptor failed.
*/

/*!
    \enum QLowEnergyService::ServiceState

    Where a service stands.

    \value InvalidService The service is gone: its device disconnected, or its controller was deleted.
    \value RemoteService A service of the remote device whose details have not been discovered.
    \value RemoteServiceDiscovering discoverDetails() is running.
    \value RemoteServiceDiscovered Its characteristics and descriptors are known.
    \value LocalService A service of this device, in the peripheral role.
    \value DiscoveryRequired The same as RemoteService.
    \value DiscoveringService The same as RemoteServiceDiscovering.
    \value ServiceDiscovered The same as RemoteServiceDiscovered.
*/

/*!
    \enum QLowEnergyService::DiscoveryMode

    How much discoverDetails() finds out.

    \value FullDiscovery The characteristics and descriptors, and the values of those that can be read.
    \value SkipValueDiscovery The characteristics and descriptors only; their values stay as BlueZ last saw them.
*/

/*!
    \enum QLowEnergyService::WriteMode

    How a characteristic is written.

    \value WriteWithResponse The device confirms the write; characteristicWritten() follows.
    \value WriteWithoutResponse The device does not confirm the write.
    \value WriteSigned A signed write without response. Not supported in the central role on Linux.
*/

QLowEnergyService::QLowEnergyService(QLowEnergyServicePrivate *service, QObject *parent) : QObject(parent), d(service) {
    d->q = this;
}

/*!
    Destroys the service object. Characteristics and descriptors taken from it become invalid.
*/
QLowEnergyService::~QLowEnergyService() {
    d->q = nullptr;
    delete d;
}

/*!
    Returns the UUIDs of the services that this one includes.
*/
QList<QBluetoothUuid> QLowEnergyService::includedServices() const { return d->includedUuids; }

/*!
    Returns the kind of service.
*/
QLowEnergyService::ServiceTypes QLowEnergyService::type() const { return d->type; }

/*!
    Returns where the service stands.
*/
QLowEnergyService::ServiceState QLowEnergyService::state() const { return d->state; }

/*!
    Returns the characteristic whose UUID is \a uuid, or an invalid one. If there are several, the first.
*/
QLowEnergyCharacteristic QLowEnergyService::characteristic(const QBluetoothUuid &uuid) const {
    for (auto it = d->characteristics.cbegin(); it != d->characteristics.cend(); ++it)
        if (it->uuid == uuid)
            return QLowEnergyCharacteristic(d, it.key());
    return QLowEnergyCharacteristic();
}

/*!
    Returns the characteristics, in the order of their handles. Empty until the details are discovered.
*/
QList<QLowEnergyCharacteristic> QLowEnergyService::characteristics() const {
    QList<QLowEnergyCharacteristic> list;
    for (auto it = d->characteristics.cbegin(); it != d->characteristics.cend(); ++it)
        list.append(QLowEnergyCharacteristic(d, it.key()));
    return list;
}

/*!
    Returns the UUID of the service.
*/
QBluetoothUuid QLowEnergyService::serviceUuid() const { return d->uuid; }

/*!
    Returns the name of the service, for the services that the Bluetooth SIG assigned; otherwise "Unknown Service".
*/
QString QLowEnergyService::serviceName() const {
    bool ok = false;
    const quint16 value = d->uuid.toUInt16(&ok);
    if (ok) {
        const QString name = QBluetoothUuid::serviceClassToString(static_cast<QBluetoothUuid::ServiceClassUuid>(value));
        if (!name.isEmpty())
            return name;
    }
    return QStringLiteral("Unknown Service");
}

/*!
    Discovers the characteristics and descriptors of a remote service, and with \a mode FullDiscovery reads the
    values of those that can be read. The state goes to RemoteServiceDiscovering and then to RemoteServiceDiscovered.
    Only a service in the RemoteService state can be discovered; otherwise OperationError is reported.
*/
void QLowEnergyService::discoverDetails(DiscoveryMode mode) {
    if (d->local || d->state != RemoteService) {
        if (d->state != RemoteServiceDiscovering && d->state != RemoteServiceDiscovered)
            d->setError(OperationError);
        return;
    }
    d->setState(RemoteServiceDiscovering);
    d->loadRemote();
    const quint64 mine = ++d->round;
    QList<QPair<QLowEnergyHandle, QLowEnergyHandle>> pending;
    if (mode == DiscoveryMode::FullDiscovery) {
        for (auto it = d->characteristics.cbegin(); it != d->characteristics.cend(); ++it) {
            if (it->properties & QLowEnergyCharacteristic::Read)
                pending.append({it.key(), QLowEnergyHandle(0)});
            for (auto desc = it->descriptors.cbegin(); desc != it->descriptors.cend(); ++desc) {
                const bool readable = desc->flags.isEmpty() || desc->flags.contains(QLatin1String("read"));
                if (!desc->path.isEmpty() && desc->uuid != cccdUuid() && readable)
                    pending.append({it.key(), desc.key()});
            }
        }
    }
    // Asynchronously, as the discovery of a real device would be.
    const QPointer<QLowEnergyServicePrivate> alive(d);
    QTimer::singleShot(0, d, [this, alive, pending, mine] {
        if (alive)
            d->readRemoteValues(pending, mine);
    });
}

/*!
    Returns the last error.
*/
QLowEnergyService::ServiceError QLowEnergyService::error() const { return d->error; }

/*!
    Returns \c true if \a characteristic belongs to this service.
*/
bool QLowEnergyService::contains(const QLowEnergyCharacteristic &characteristic) const {
    return characteristic.service() == d && d->characteristics.contains(characteristic.m_handle);
}

/*!
    Reads the value of \a characteristic from the device. characteristicRead() comes with the value, or errorOccurred()
    with CharacteristicReadError. In the peripheral role the local value is reported.
*/
void QLowEnergyService::readCharacteristic(const QLowEnergyCharacteristic &characteristic) {
    if (!contains(characteristic) || (!d->local && d->state != RemoteServiceDiscovered)) {
        d->setError(OperationError);
        return;
    }
    const QLowEnergyHandle handle = characteristic.m_handle;
    if (d->local) {
        const QByteArray value = d->characteristics.value(handle).value;
        emit characteristicRead(characteristic, value);
        return;
    }
    const QPointer<QLowEnergyServicePrivate> alive(d);
    NtBluez::Manager::instance()->call(
        d->characteristics.value(handle).path, NtBluez::gattCharacteristicInterface, "ReadValue", {QVariantMap()},
        [this, alive, handle](const QDBusMessage &reply) {
            if (!alive)
                return;
            if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
                d->setError(CharacteristicReadError);
                return;
            }
            const QByteArray value = NtBluez::normalize(reply.arguments().at(0)).toByteArray();
            auto it = d->characteristics.find(handle);
            if (it == d->characteristics.end())
                return;
            it->value = value;
            emit characteristicRead(QLowEnergyCharacteristic(d, handle), value);
        });
}

/*!
    Writes \a newValue to \a characteristic, in \a mode. In the central role the value goes to the device, and
    characteristicWritten() follows once it has confirmed a WriteWithResponse. In the peripheral role the local value
    changes, the connected central is notified if it asked to be, and characteristicWritten() follows.
*/
void QLowEnergyService::writeCharacteristic(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue,
                                            WriteMode mode) {
    if (!contains(characteristic) || (!d->local && d->state != RemoteServiceDiscovered)) {
        d->setError(OperationError);
        return;
    }
    const QLowEnergyHandle handle = characteristic.m_handle;
    if (d->local) {
        auto *controller = static_cast<QLowEnergyControllerPrivate *>(d->controller.data());
        const QLowEnergyServicePrivate::Characteristic &data = d->characteristics.value(handle);
        if (newValue.size() > data.maximumLength) {
            d->setError(CharacteristicWriteError);
            return;
        }
        if (controller)
            controller->writeLocalCharacteristic(d, handle, newValue);
        else
            d->characteristics[handle].value = newValue;
        emit characteristicWritten(characteristic, newValue);
        return;
    }
    if (mode == WriteSigned) {
        d->setError(CharacteristicWriteError);
        return;
    }
    const bool response = mode == WriteWithResponse;
    const QPointer<QLowEnergyServicePrivate> alive(d);
    NtBluez::Manager::instance()->call(d->characteristics.value(handle).path, NtBluez::gattCharacteristicInterface,
                                       "WriteValue", {newValue, writeOptions(response ? "request" : "command")},
                                       [this, alive, handle, newValue, response](const QDBusMessage &reply) {
                                           if (!alive)
                                               return;
                                           if (reply.type() != QDBusMessage::ReplyMessage) {
                                               d->setError(CharacteristicWriteError);
                                               return;
                                           }
                                           auto it = d->characteristics.find(handle);
                                           if (it == d->characteristics.end())
                                               return;
                                           it->value = newValue;
                                           if (response)
                                               emit characteristicWritten(QLowEnergyCharacteristic(d, handle),
                                                                          newValue);
                                       });
}

/*!
    Returns \c true if \a descriptor belongs to a characteristic of this service.
*/
bool QLowEnergyService::contains(const QLowEnergyDescriptor &descriptor) const {
    if (descriptor.service() != d)
        return false;
    const auto it = d->characteristics.constFind(descriptor.m_characteristic);
    return it != d->characteristics.cend() && it->descriptors.contains(descriptor.m_handle);
}

/*!
    Reads the value of \a descriptor from the device. descriptorRead() comes with the value, or errorOccurred() with
    DescriptorReadError.
*/
void QLowEnergyService::readDescriptor(const QLowEnergyDescriptor &descriptor) {
    if (!contains(descriptor) || (!d->local && d->state != RemoteServiceDiscovered)) {
        d->setError(OperationError);
        return;
    }
    const QLowEnergyHandle characteristicHandle = descriptor.m_characteristic;
    const QLowEnergyHandle handle = descriptor.m_handle;
    const QLowEnergyServicePrivate::Descriptor data =
        d->characteristics.value(characteristicHandle).descriptors.value(handle);
    if (d->local || data.path.isEmpty() || data.uuid == cccdUuid()) {
        emit descriptorRead(descriptor, data.value);
        return;
    }
    const QPointer<QLowEnergyServicePrivate> alive(d);
    NtBluez::Manager::instance()->call(
        data.path, NtBluez::gattDescriptorInterface, "ReadValue", {QVariantMap()},
        [this, alive, characteristicHandle, handle](const QDBusMessage &reply) {
            if (!alive)
                return;
            if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
                d->setError(DescriptorReadError);
                return;
            }
            const QByteArray value = NtBluez::normalize(reply.arguments().at(0)).toByteArray();
            auto it = d->characteristics.find(characteristicHandle);
            if (it == d->characteristics.end() || !it->descriptors.contains(handle))
                return;
            it->descriptors[handle].value = value;
            emit descriptorRead(QLowEnergyDescriptor(d, characteristicHandle, handle), value);
        });
}

/*!
    Writes \a newValue to \a descriptor. descriptorWritten() comes when the device has taken it, or errorOccurred()
    with DescriptorWriteError. Writing the client characteristic configuration descriptor switches the notifications
    or indications of its characteristic: QLowEnergyCharacteristic::CCCDEnableNotification or CCCDEnableIndication on,
    CCCDDisable off.
*/
void QLowEnergyService::writeDescriptor(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    if (!contains(descriptor) || (!d->local && d->state != RemoteServiceDiscovered)) {
        d->setError(OperationError);
        return;
    }
    const QLowEnergyHandle characteristicHandle = descriptor.m_characteristic;
    const QLowEnergyHandle handle = descriptor.m_handle;
    const QLowEnergyServicePrivate::Characteristic &characteristic = d->characteristics.value(characteristicHandle);
    const QLowEnergyServicePrivate::Descriptor data = characteristic.descriptors.value(handle);
    if (d->local) {
        d->characteristics[characteristicHandle].descriptors[handle].value = newValue;
        emit descriptorWritten(descriptor, newValue);
        return;
    }
    const QPointer<QLowEnergyServicePrivate> alive(d);
    const auto done = [this, alive, characteristicHandle, handle, newValue](const QDBusMessage &reply) {
        if (!alive)
            return;
        if (reply.type() != QDBusMessage::ReplyMessage) {
            d->setError(DescriptorWriteError);
            return;
        }
        auto it = d->characteristics.find(characteristicHandle);
        if (it == d->characteristics.end() || !it->descriptors.contains(handle))
            return;
        it->descriptors[handle].value = newValue;
        emit descriptorWritten(QLowEnergyDescriptor(d, characteristicHandle, handle), newValue);
    };
    if (data.uuid == cccdUuid()) {
        const bool enable = newValue.size() >= 1 && (static_cast<quint8>(newValue.at(0)) & 0x03) != 0;
        NtBluez::Manager::instance()->call(characteristic.path, NtBluez::gattCharacteristicInterface,
                                           enable ? "StartNotify" : "StopNotify", {}, done);
        return;
    }
    NtBluez::Manager::instance()->call(data.path, NtBluez::gattDescriptorInterface, "WriteValue",
                                       {newValue, QVariantMap()}, done);
}

/*!
    \fn void QLowEnergyService::stateChanged(QLowEnergyService::ServiceState newState)

    Emitted when the service goes to \a newState.
*/

/*!
    \fn void QLowEnergyService::characteristicChanged(const QLowEnergyCharacteristic &info, const QByteArray &value)

    Emitted when the characteristic \a info changes to \a value: in the central role when the device notifies or
    indicates it, in the peripheral role when the central writes it.
*/

/*!
    \fn void QLowEnergyService::characteristicRead(const QLowEnergyCharacteristic &info, const QByteArray &value)

    Emitted when readCharacteristic() has read \a value from \a info.
*/

/*!
    \fn void QLowEnergyService::characteristicWritten(const QLowEnergyCharacteristic &info, const QByteArray &value)

    Emitted when writeCharacteristic() has written \a value to \a info.
*/

/*!
    \fn void QLowEnergyService::descriptorRead(const QLowEnergyDescriptor &info, const QByteArray &value)

    Emitted when readDescriptor() has read \a value from \a info.
*/

/*!
    \fn void QLowEnergyService::descriptorWritten(const QLowEnergyDescriptor &info, const QByteArray &value)

    Emitted when writeDescriptor() has written \a value to \a info, and in the peripheral role when the central
    switches the notifications of a characteristic, with its new client characteristic configuration.
*/

/*!
    \fn void QLowEnergyService::errorOccurred(QLowEnergyService::ServiceError error)

    Emitted when an operation fails with \a error.
*/

#include "moc_qlowenergyservice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
