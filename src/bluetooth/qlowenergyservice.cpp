// MIT License - see LICENSE
#include "qlowenergyservice.h"

#include "qlowenergyservice_p.h"

/*!
    \class QLowEnergyService
    \inmodule NtBluetooth
    \since 6.5
    \brief The QLowEnergyService class reads, writes and watches the characteristics of a GATT service.

    Services come from QLowEnergyController::createServiceObject(). A new one is in the RemoteService state;
    discoverDetails() finds its characteristics and descriptors and moves it to RemoteServiceDiscovered:

    \code
    QLowEnergyService *service = controller->createServiceObject(QBluetoothUuid(quint16(0xFFF0)), this);
    connect(service, &QLowEnergyService::stateChanged, this, [service](QLowEnergyService::ServiceState s) {
        if (s != QLowEnergyService::RemoteServiceDiscovered)
            return;
        const QLowEnergyCharacteristic rx = service->characteristic(QBluetoothUuid(quint16(0xFFF1)));
        service->writeDescriptor(rx.clientCharacteristicConfiguration(),
                                 QLowEnergyCharacteristic::CCCDEnableNotification);
    });
    connect(service, &QLowEnergyService::characteristicChanged, this,
            [](const QLowEnergyCharacteristic &, const QByteArray &value) { qDebug() << value; });
    service->discoverDetails();
    \endcode

    Requests are asynchronous: the results come as characteristicRead(), characteristicWritten(),
    descriptorRead(), descriptorWritten() or errorOccurred(). When the controller disconnects, the service
    becomes InvalidService.

    A service from QLowEnergyController::addService() is a local service, in the peripheral role: its state is
    LocalService, and its characteristics are there at once. writeCharacteristic() sets a value, which a central
    that asked for notifications or indications gets; characteristicChanged() reports a value a central wrote,
    and descriptorWritten() a descriptor it wrote (the client configuration descriptor, when it switches
    notifications).

    \differences
    Included services of remote services are not listed. A discovery with SkipValueDiscovery is the same as
    FullDiscovery: values are not read during discovery on either platform, so value() is empty until a read,
    write or notification. Local services are on Linux only.
    \enddifferences
*/

/*!
    \enum QLowEnergyService::ServiceType
    The kind of service.
    \value PrimaryService A primary service.
    \value IncludedService A service included by another.
*/

/*!
    \typedef QLowEnergyService::ServiceTypes
    A combination of ServiceType values.
*/

/*!
    \enum QLowEnergyService::ServiceError
    Why a request failed.
    \value NoError No error.
    \value OperationError The request is not possible in this state.
    \value CharacteristicWriteError A characteristic could not be written.
    \value DescriptorWriteError A descriptor could not be written.
    \value UnknownError Another error.
    \value CharacteristicReadError A characteristic could not be read.
    \value DescriptorReadError A descriptor could not be read.
*/

/*!
    \enum QLowEnergyService::ServiceState
    Where the service is in its life.
    \value InvalidService The controller disconnected; the service can no longer be used.
    \value RemoteService The service is known; its details are not.
    \value RemoteServiceDiscovering discoverDetails() is running.
    \value RemoteServiceDiscovered The characteristics and descriptors are known.
    \value LocalService A local service, in the peripheral role.
    \value DiscoveryRequired Another name for RemoteService.
    \value DiscoveringService Another name for RemoteServiceDiscovering.
    \value ServiceDiscovered Another name for RemoteServiceDiscovered.
*/

/*!
    \enum QLowEnergyService::DiscoveryMode
    How much discoverDetails() does.
    \value FullDiscovery Find the characteristics and descriptors.
    \value SkipValueDiscovery The same as FullDiscovery in Nt.
*/

/*!
    \enum QLowEnergyService::WriteMode
    How a characteristic is written.
    \value WriteWithResponse The device acknowledges the write; characteristicWritten() follows.
    \value WriteWithoutResponse No acknowledgement and no characteristicWritten(); faster, for streams.
    \value WriteSigned A signed write without response (written as WriteWithoutResponse).
*/

QLowEnergyService::QLowEnergyService(const QSharedPointer<QLowEnergyServicePrivate> &service, QObject *parent)
    : QObject(parent), d(service) {
    d->q = this;
}

/*!
    Destroys the service object.
*/
QLowEnergyService::~QLowEnergyService() = default;

/*!
    Returns the service's UUID.
*/
QBluetoothUuid QLowEnergyService::serviceUuid() const { return d->data.uuid; }

/*!
    Returns the service's name if its UUID is a standard one, else an empty string.
*/
QString QLowEnergyService::serviceName() const {
    bool ok = false;
    const quint16 id = d->data.uuid.toUInt16(&ok);
    return ok ? QBluetoothUuid::serviceClassToString(QBluetoothUuid::ServiceClassUuid(id)) : QString();
}

/*!
    Returns the UUIDs of the services this one includes; for a remote service an empty list.
*/
QList<QBluetoothUuid> QLowEnergyService::includedServices() const { return d->includedUuids; }

/*!
    Returns PrimaryService, or IncludedService for a secondary service.
*/
QLowEnergyService::ServiceTypes QLowEnergyService::type() const {
    return d->data.primary ? ServiceTypes(PrimaryService) : ServiceTypes(IncludedService);
}

/*!
    Returns the service's state.
*/
QLowEnergyService::ServiceState QLowEnergyService::state() const { return d->state; }

/*!
    Returns the last error.
*/
QLowEnergyService::ServiceError QLowEnergyService::error() const { return d->error; }

/*!
    Returns the service's characteristics; empty until it is discovered.
*/
QList<QLowEnergyCharacteristic> QLowEnergyService::characteristics() const {
    QList<QLowEnergyCharacteristic> list;
    if (!d->hasDetails())
        return list;
    for (qsizetype i = 0; i < d->data.characteristics.size(); ++i)
        list.append(QLowEnergyCharacteristic(d, i));
    return list;
}

/*!
    Returns the first characteristic with \a uuid, or an invalid one.
*/
QLowEnergyCharacteristic QLowEnergyService::characteristic(const QBluetoothUuid &uuid) const {
    if (!d->hasDetails())
        return {};
    for (qsizetype i = 0; i < d->data.characteristics.size(); ++i)
        if (d->data.characteristics.at(i).uuid == uuid)
            return QLowEnergyCharacteristic(d, i);
    return {};
}

/*!
    Returns \c true if \a characteristic belongs to this service.
*/
bool QLowEnergyService::contains(const QLowEnergyCharacteristic &characteristic) const {
    return characteristic.d == d && characteristic.isValid();
}

/*!
    Returns \c true if \a descriptor belongs to this service.
*/
bool QLowEnergyService::contains(const QLowEnergyDescriptor &descriptor) const {
    return descriptor.d == d && descriptor.isValid();
}

/*!
    Finds the service's characteristics and descriptors; stateChanged() reports RemoteServiceDiscovered, or
    errorOccurred() a failure. \a mode is ignored.
*/
void QLowEnergyService::discoverDetails(DiscoveryMode mode) {
    Q_UNUSED(mode);
    if (d->state != RemoteService || !d->backend) {
        if (d->state != RemoteServiceDiscovering && d->state != RemoteServiceDiscovered)
            d->setError(OperationError);
        return;
    }
    d->setState(RemoteServiceDiscovering);
    d->backend->discoverDetails(d->data.id);
}

/*!
    Reads \a characteristic; characteristicRead() follows. For a local service it reports the local value.
*/
void QLowEnergyService::readCharacteristic(const QLowEnergyCharacteristic &characteristic) {
    if (contains(characteristic) && d->isLocal()) {
        const QByteArray value = d->data.characteristics.at(characteristic.m_index).value;
        emit characteristicRead(characteristic, value);
        return;
    }
    if (!contains(characteristic) || !d->backend) {
        d->setError(OperationError);
        return;
    }
    d->backend->read(d->data.characteristics.at(characteristic.m_index).id);
}

/*!
    Writes \a newValue to \a characteristic with \a mode. With WriteWithResponse, characteristicWritten()
    follows. A value longer than the connection allows (see QLowEnergyController::mtu()) may fail.

    For a local service the value changes, a connected central that asked for notifications or indications gets
    it, and characteristicWritten() follows; \a mode is ignored. A value longer than the characteristic's
    maximum length fails with CharacteristicWriteError.
*/
void QLowEnergyService::writeCharacteristic(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue,
                                            WriteMode mode) {
    if (contains(characteristic) && d->isLocal()) {
        auto &c = d->data.characteristics[characteristic.m_index];
        if (newValue.size() > c.maximumLength) {
            d->setError(CharacteristicWriteError);
            return;
        }
        c.value = newValue;
        if (d->peripheral)
            d->peripheral->setValue(c.id, newValue);
        emit characteristicWritten(characteristic, newValue);
        return;
    }
    if (!contains(characteristic) || !d->backend) {
        d->setError(OperationError);
        return;
    }
    const QString id = d->data.characteristics.at(characteristic.m_index).id;
    const bool withResponse = mode == WriteWithResponse;
    if (!withResponse)
        d->quietWrites.append(id);
    d->backend->write(id, newValue, withResponse);
}

/*!
    Reads \a descriptor; descriptorRead() follows.
*/
void QLowEnergyService::readDescriptor(const QLowEnergyDescriptor &descriptor) {
    if (contains(descriptor) && d->isLocal()) {
        const QByteArray value =
            d->data.characteristics.at(descriptor.m_characteristic).descriptors.at(descriptor.m_descriptor).value;
        emit descriptorRead(descriptor, value);
        return;
    }
    if (!contains(descriptor) || !d->backend) {
        d->setError(OperationError);
        return;
    }
    const auto &c = d->data.characteristics.at(descriptor.m_characteristic);
    const auto &item = c.descriptors.at(descriptor.m_descriptor);
    if (item.id.endsWith(QLowEnergyServicePrivate::cccdSuffix())) {
        const QByteArray value = item.value;
        emit descriptorRead(descriptor, value);
        return;
    }
    d->backend->readDescriptor(item.id);
}

/*!
    Writes \a newValue to \a descriptor; descriptorWritten() follows. Writing the client configuration
    descriptor turns notifications or indications on or off. For a local service the local value changes.
*/
void QLowEnergyService::writeDescriptor(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue) {
    if (contains(descriptor) && d->isLocal()) {
        auto &item = d->data.characteristics[descriptor.m_characteristic].descriptors[descriptor.m_descriptor];
        item.value = newValue;
        if (d->peripheral)
            d->peripheral->setDescriptorValue(item.id, newValue);
        emit descriptorWritten(descriptor, newValue);
        return;
    }
    if (!contains(descriptor) || !d->backend) {
        d->setError(OperationError);
        return;
    }
    const auto &c = d->data.characteristics.at(descriptor.m_characteristic);
    const auto &item = c.descriptors.at(descriptor.m_descriptor);
    if (item.uuid == QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration))
        d->backend->setNotify(c.id, newValue);
    else
        d->backend->writeDescriptor(item.id, newValue);
}

/*!
    \fn void QLowEnergyService::stateChanged(QLowEnergyService::ServiceState newState)
    Emitted when the service moves to \a newState.
*/

/*!
    \fn void QLowEnergyService::characteristicChanged(const QLowEnergyCharacteristic &info, const QByteArray &value)
    Emitted when the device notifies or indicates \a value for the characteristic \a info.
*/

/*!
    \fn void QLowEnergyService::characteristicRead(const QLowEnergyCharacteristic &info, const QByteArray &value)
    Emitted when the characteristic \a info was read as \a value.
*/

/*!
    \fn void QLowEnergyService::characteristicWritten(const QLowEnergyCharacteristic &info, const QByteArray &value)
    Emitted when the device acknowledged writing \a value to the characteristic \a info.
*/

/*!
    \fn void QLowEnergyService::descriptorRead(const QLowEnergyDescriptor &info, const QByteArray &value)
    Emitted when the descriptor \a info was read as \a value.
*/

/*!
    \fn void QLowEnergyService::descriptorWritten(const QLowEnergyDescriptor &info, const QByteArray &value)
    Emitted when \a value was written to the descriptor \a info.
*/

/*!
    \fn void QLowEnergyService::errorOccurred(QLowEnergyService::ServiceError error)
    Emitted when a request fails with \a error.
*/

#include "moc_qlowenergyservice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
