// MIT License - see LICENSE
//
// QLowEnergyController on BlueZ; see qlowenergycontroller_p.h. The peripheral role is in qlowenergygattserver.cpp.
#include <QtBluetooth/qlowenergycontroller.h>

#include "qbluez_p.h"
#include "qlowenergycontroller_p.h"
#include "qlowenergyservice_p.h"

#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qdebug.h>
#include <QtCore/qtimer.h>

namespace {

// BlueZ times out a connection attempt itself after about 30 seconds; this only guards against a lost reply.
constexpr int connectTimeout = 40000;
// How long discoverServices() waits for BlueZ to resolve the services of a device that has just connected.
constexpr int resolveTimeout = 30000;
// The ATT MTU of a link that has not negotiated another.
constexpr int defaultMtu = 23;

} // namespace

QLowEnergyControllerPrivate::QLowEnergyControllerPrivate(QLowEnergyController *owner,
                                                         QLowEnergyController::Role controllerRole,
                                                         const QBluetoothDeviceInfo &remoteDevice,
                                                         const QBluetoothAddress &localDevice)
    : q(owner), role(controllerRole), remote(remoteDevice), localAddress(localDevice) {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    adapter = manager->adapterPath(localAddress);
    QObject::connect(manager, &NtBluez::Manager::propertiesChanged, this,
                     [this](const QString &path, const QString &interface, const QVariantMap &changed,
                            const QStringList &) { propertiesChanged(path, interface, changed); });
    QObject::connect(manager, &NtBluez::Manager::interfacesRemoved, this,
                     [this](const QString &path, const QStringList &interfaces) {
                         if (!device.isEmpty() && path == device &&
                             interfaces.contains(QLatin1String(NtBluez::deviceInterface)))
                             connectionLost();
                     });
    QObject::connect(manager, &NtBluez::Manager::daemonLost, this, [this] {
        if (state != QLowEnergyController::UnconnectedState)
            connectionLost();
    });
}

void QLowEnergyControllerPrivate::setState(QLowEnergyController::ControllerState newState) {
    if (state == newState)
        return;
    state = newState;
    emit q->stateChanged(newState);
}

void QLowEnergyControllerPrivate::setError(QLowEnergyController::Error newError, const QString &text) {
    error = newError;
    errorText = text;
    emit q->errorOccurred(newError);
}

void QLowEnergyControllerPrivate::connectToDevice() {
    if (role != QLowEnergyController::CentralRole) {
        qWarning("QLowEnergyController::connectToDevice: not in the central role");
        return;
    }
    if (state != QLowEnergyController::UnconnectedState)
        return;
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    adapter = manager->adapterPath(localAddress);
    if (adapter.isEmpty()) {
        setError(QLowEnergyController::InvalidBluetoothAdapterError,
                 QStringLiteral("There is no Bluetooth adapter, or BlueZ is not running"));
        return;
    }
    device = manager->devicePath(adapter, remote.address());
    if (device.isEmpty()) {
        setError(QLowEnergyController::UnknownRemoteDeviceError,
                 QStringLiteral("The device is not known; discover it first"));
        return;
    }
    error = QLowEnergyController::NoError;
    errorText.clear();
    setState(QLowEnergyController::ConnectingState);
    const quint64 mine = ++round;
    const QPointer<QLowEnergyControllerPrivate> alive(this);
    manager->call(
        device, NtBluez::deviceInterface, "Connect", {},
        [this, alive, mine](const QDBusMessage &reply) {
            if (!alive || mine != round || state != QLowEnergyController::ConnectingState)
                return;
            if (reply.type() == QDBusMessage::ErrorMessage &&
                reply.errorName() != QLatin1String("org.bluez.Error.AlreadyConnected")) {
                const QString name = reply.errorName();
                setState(QLowEnergyController::UnconnectedState);
                setError(name == QLatin1String("org.bluez.Error.NotAuthorized") ||
                                 name == QLatin1String("org.bluez.Error.AuthenticationFailed")
                             ? QLowEnergyController::AuthorizationError
                             : QLowEnergyController::ConnectionError,
                         reply.errorMessage());
                return;
            }
            setState(QLowEnergyController::ConnectedState);
            updateMtu();
            emit q->connected();
        },
        connectTimeout);
}

void QLowEnergyControllerPrivate::disconnectFromDevice() {
    if (role == QLowEnergyController::PeripheralRole) {
        if (!device.isEmpty() && state == QLowEnergyController::ConnectedState) {
            setState(QLowEnergyController::ClosingState);
            NtBluez::Manager::instance()->call(device, NtBluez::deviceInterface, "Disconnect", {}, nullptr);
        }
        return;
    }
    if (state == QLowEnergyController::UnconnectedState || state == QLowEnergyController::ClosingState)
        return;
    const bool wasConnecting = state == QLowEnergyController::ConnectingState;
    ++round;
    setState(QLowEnergyController::ClosingState);
    const QPointer<QLowEnergyControllerPrivate> alive(this);
    NtBluez::Manager::instance()->call(
        device, NtBluez::deviceInterface, "Disconnect", {}, [this, alive, wasConnecting](const QDBusMessage &) {
            // Connected going false finishes it; a device that was never connected
            // does not change, so finish here.
            if (!alive || state != QLowEnergyController::ClosingState)
                return;
            if (wasConnecting ||
                !NtBluez::Manager::instance()->property(device, NtBluez::deviceInterface, "Connected").toBool())
                connectionLost();
        });
}

// The link is gone, by request or not: the services become invalid.
void QLowEnergyControllerPrivate::connectionLost() {
    if (state == QLowEnergyController::UnconnectedState || state == QLowEnergyController::AdvertisingState)
        return;
    const bool requested = state == QLowEnergyController::ClosingState;
    const bool wasConnected = state != QLowEnergyController::ConnectingState;
    ++round;
    waitingForServices = false;
    currentMtu = -1;
    if (role == QLowEnergyController::CentralRole) {
        for (const QPointer<QLowEnergyService> &service : std::as_const(serviceObjects))
            if (service)
                QLowEnergyServicePrivate::of(service)->setState(QLowEnergyService::InvalidService);
        serviceObjects.clear();
        servicePaths.clear();
    }
    if (role == QLowEnergyController::PeripheralRole)
        device.clear();
    setState(QLowEnergyController::UnconnectedState);
    if (!requested && wasConnected)
        setError(QLowEnergyController::RemoteHostClosedError, QStringLiteral("The remote device disconnected"));
    if (wasConnected)
        emit q->disconnected();
}

void QLowEnergyControllerPrivate::discoverServices() {
    if (role != QLowEnergyController::CentralRole || state != QLowEnergyController::ConnectedState)
        return;
    setState(QLowEnergyController::DiscoveringState);
    if (NtBluez::Manager::instance()->property(device, NtBluez::deviceInterface, "ServicesResolved").toBool()) {
        const QPointer<QLowEnergyControllerPrivate> alive(this);
        const quint64 mine = round;
        QTimer::singleShot(0, this, [this, alive, mine] {
            if (alive && mine == round && state == QLowEnergyController::DiscoveringState)
                collectServices();
        });
        return;
    }
    waitingForServices = true;
    const quint64 mine = round;
    QTimer::singleShot(resolveTimeout, this, [this, mine] {
        if (mine == round && waitingForServices)
            collectServices(); // what is there, which is all that the device will tell
    });
}

void QLowEnergyControllerPrivate::collectServices() {
    waitingForServices = false;
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    servicePaths.clear();
    const QStringList paths = manager->objectsBelow(device, NtBluez::gattServiceInterface);
    for (const QString &path : paths) {
        const QVariantMap properties = manager->properties(path, NtBluez::gattServiceInterface);
        if (properties.value(QStringLiteral("Device")).toString() != device)
            continue;
        const QBluetoothUuid uuid(properties.value(QStringLiteral("UUID")).toString());
        if (!uuid.isNull() && !servicePaths.contains(uuid))
            servicePaths.insert(uuid, path);
    }
    updateMtu();
    setState(QLowEnergyController::DiscoveredState);
    const QPointer<QLowEnergyControllerPrivate> alive(this);
    const quint64 mine = round;
    const QList<QBluetoothUuid> uuids = servicePaths.keys();
    for (const QBluetoothUuid &uuid : uuids) {
        emit q->serviceDiscovered(uuid);
        if (!alive || mine != round)
            return;
    }
    emit q->discoveryFinished();
}

void QLowEnergyControllerPrivate::updateMtu() {
    // BlueZ shows the MTU of the link on each characteristic (from 5.62); without one, the default.
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    int mtu = defaultMtu;
    const QStringList characteristics = manager->objectsBelow(device, NtBluez::gattCharacteristicInterface);
    for (const QString &path : characteristics) {
        const QVariant value = manager->property(path, NtBluez::gattCharacteristicInterface, "MTU");
        if (value.isValid() && value.toInt() > 0) {
            mtu = value.toInt();
            break;
        }
    }
    if (mtu != currentMtu) {
        const bool announce = currentMtu != -1 || mtu != defaultMtu;
        currentMtu = mtu;
        if (announce)
            emit q->mtuChanged(mtu);
    }
}

void QLowEnergyControllerPrivate::propertiesChanged(const QString &path, const QString &interface,
                                                    const QVariantMap &changed) {
    if (role == QLowEnergyController::PeripheralRole) {
        if (interface == QLatin1String(NtBluez::deviceInterface) && NtBluez::isBelow(path, adapter))
            peripheralDeviceChanged(path, changed);
        return;
    }
    if (device.isEmpty() || !NtBluez::isBelow(path, device))
        return;
    if (path == device && interface == QLatin1String(NtBluez::deviceInterface)) {
        if (changed.contains(QStringLiteral("Connected")) && !changed.value(QStringLiteral("Connected")).toBool()) {
            connectionLost();
            return;
        }
        if (changed.value(QStringLiteral("ServicesResolved")).toBool() && waitingForServices &&
            state == QLowEnergyController::DiscoveringState)
            collectServices();
        return;
    }
    if (interface == QLatin1String(NtBluez::gattCharacteristicInterface) && changed.contains(QStringLiteral("MTU")) &&
        state >= QLowEnergyController::ConnectedState)
        updateMtu();
    for (const QPointer<QLowEnergyService> &service : std::as_const(serviceObjects))
        if (service && NtBluez::isBelow(path, QLowEnergyServicePrivate::of(service)->path))
            QLowEnergyServicePrivate::of(service)->remotePropertiesChanged(path, interface, changed);
}

/*!
    \class QLowEnergyController
    \inmodule NtBluetooth
    \brief The QLowEnergyController class connects to a Bluetooth Low Energy device, or makes this one a device that
    others connect to.
    \since Nt 6.5

    In the central role, createCentral() makes a controller for a device that a QBluetoothDeviceDiscoveryAgent found.
    connectToDevice() connects, discoverServices() lists its GATT services, and createServiceObject() gives a
    QLowEnergyService for one of them:

    \code
    QLowEnergyController *controller = QLowEnergyController::createCentral(info, this);
    connect(controller, &QLowEnergyController::connected, controller, &QLowEnergyController::discoverServices);
    connect(controller, &QLowEnergyController::discoveryFinished, this, [controller, this] {
        QLowEnergyService *battery = controller->createServiceObject(
            QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::BatteryService), this);
        if (battery)
            battery->discoverDetails();
    });
    controller->connectToDevice();
    \endcode

    In the peripheral role, createPeripheral() makes a controller for this device: addService() adds the services that
    it offers, and startAdvertising() makes it visible, so that a central connects to it.

    On Linux the controller uses the BlueZ daemon over Nt D-Bus: Device1.Connect in the central role, and in the
    peripheral role a GATT application and an advertisement that it registers with the daemon. The device to connect
    to must be known to BlueZ, which it is once a discovery has seen it.

    \differences
    requestConnectionUpdate() is not supported by BlueZ and does nothing. readRssi() reports the signal strength that
    BlueZ last saw during a discovery. In the peripheral role createServiceObject() returns \c nullptr; use the objects
    that addService() returns. The raw data of QLowEnergyAdvertisingData, the white list and the advertising mode
    AdvScanInd are not supported by BlueZ's advertising API: AdvScanInd and AdvNonConnInd both advertise as a broadcaster.
    Only Linux with BlueZ is supported.
    \enddifferences

    \sa QLowEnergyService, QBluetoothDeviceDiscoveryAgent
*/

/*!
    \enum QLowEnergyController::Error

    The errors that error() reports.

    \value NoError Nothing went wrong.
    \value UnknownError Something else went wrong.
    \value UnknownRemoteDeviceError The remote device is not known to BlueZ; discover it first.
    \value NetworkError Reading from or writing to the device failed.
    \value InvalidBluetoothAdapterError There is no such adapter, no adapter at all, or BlueZ is not running.
    \value ConnectionError The connection attempt failed.
    \value AdvertisingError Advertising could not start.
    \value RemoteHostClosedError The remote device closed the connection.
    \value AuthorizationError The connection needs a pairing or permissions that are missing.
    \value MissingPermissionsError The application may not use Bluetooth.
    \value RssiReadError The signal strength is not known.
*/

/*!
    \enum QLowEnergyController::ControllerState

    Where the controller stands.

    \value UnconnectedState Not connected.
    \value ConnectingState Connecting to the device.
    \value ConnectedState Connected.
    \value DiscoveringState Discovering the services of the device.
    \value DiscoveredState The services are known.
    \value ClosingState Disconnecting.
    \value AdvertisingState Advertising, in the peripheral role.
*/

/*!
    \enum QLowEnergyController::RemoteAddressType

    The kind of address of the remote device.

    \value PublicAddress A public address, registered with the IEEE.
    \value RandomAddress A random address. BlueZ knows which a device has, so the setting is not needed on Linux.
*/

/*!
    \enum QLowEnergyController::Role

    What the controller is.

    \value CentralRole It connects to a remote device.
    \value PeripheralRole It offers services of this device, which remote devices connect to.
*/

QLowEnergyController::QLowEnergyController(Role role, const QBluetoothDeviceInfo &remoteDevice,
                                           const QBluetoothAddress &localDevice, QObject *parent)
    : QObject(parent), d(std::make_unique<QLowEnergyControllerPrivate>(this, role, remoteDevice, localDevice)) {}

/*!
    Destroys the controller. It disconnects, or stops advertising and withdraws its services; the services made from
    it become invalid.
*/
QLowEnergyController::~QLowEnergyController() {
    if (d->role == CentralRole && d->state != UnconnectedState && !d->device.isEmpty())
        NtBluez::Manager::instance()->call(d->device, NtBluez::deviceInterface, "Disconnect", {}, nullptr);
    for (const QPointer<QLowEnergyService> &service : std::as_const(d->serviceObjects))
        if (service)
            QLowEnergyServicePrivate::of(service)->setState(QLowEnergyService::InvalidService);
}

/*!
    Returns a controller in the central role for \a remoteDevice, which uses the default adapter, with the given
    \a parent.
*/
QLowEnergyController *QLowEnergyController::createCentral(const QBluetoothDeviceInfo &remoteDevice, QObject *parent) {
    return new QLowEnergyController(CentralRole, remoteDevice, QBluetoothAddress(), parent);
}

/*!
    Returns a controller in the central role for \a remoteDevice, which uses the adapter whose address is
    \a localDevice, with the given \a parent.
*/
QLowEnergyController *QLowEnergyController::createCentral(const QBluetoothDeviceInfo &remoteDevice,
                                                          const QBluetoothAddress &localDevice, QObject *parent) {
    return new QLowEnergyController(CentralRole, remoteDevice, localDevice, parent);
}

/*!
    Returns a controller in the peripheral role on the default adapter, with the given \a parent.
*/
QLowEnergyController *QLowEnergyController::createPeripheral(QObject *parent) {
    return new QLowEnergyController(PeripheralRole, QBluetoothDeviceInfo(), QBluetoothAddress(), parent);
}

/*!
    Returns a controller in the peripheral role on the adapter whose address is \a localDevice, with the given
    \a parent.
*/
QLowEnergyController *QLowEnergyController::createPeripheral(const QBluetoothAddress &localDevice, QObject *parent) {
    return new QLowEnergyController(PeripheralRole, QBluetoothDeviceInfo(), localDevice, parent);
}

/*!
    Returns the address of the adapter that the controller uses.
*/
QBluetoothAddress QLowEnergyController::localAddress() const {
    if (!d->localAddress.isNull())
        return d->localAddress;
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    return QBluetoothAddress(
        manager->property(manager->adapterPath(QBluetoothAddress()), NtBluez::adapterInterface, "Address").toString());
}

/*!
    Returns the address of the remote device: in the central role the device to connect to, in the peripheral role
    the central that is connected, or a null address.
*/
QBluetoothAddress QLowEnergyController::remoteAddress() const {
    if (d->role == CentralRole)
        return d->remote.address();
    return QBluetoothAddress(
        NtBluez::Manager::instance()->property(d->device, NtBluez::deviceInterface, "Address").toString());
}

/*!
    Returns the UUID of the remote device, on platforms that hide addresses; a null UUID on Linux.
*/
QBluetoothUuid QLowEnergyController::remoteDeviceUuid() const { return d->remote.deviceUuid(); }

/*!
    Returns the name of the remote device.
*/
QString QLowEnergyController::remoteName() const {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    QString path = d->device;
    if (path.isEmpty() && d->role == CentralRole)
        path = manager->devicePath(manager->adapterPath(d->localAddress), d->remote.address());
    QString alias = manager->property(path, NtBluez::deviceInterface, "Alias").toString();
    if (alias.isEmpty() && d->role == CentralRole)
        alias = d->remote.name();
    return alias;
}

/*!
    Returns where the controller stands.
*/
QLowEnergyController::ControllerState QLowEnergyController::state() const { return d->state; }

/*!
    Returns the kind of address of the remote device.

    \sa setRemoteAddressType()
*/
QLowEnergyController::RemoteAddressType QLowEnergyController::remoteAddressType() const { return d->addressType; }

/*!
    Sets the kind of address of the remote device to \a type. BlueZ knows it, so it changes nothing on Linux.

    \sa remoteAddressType()
*/
void QLowEnergyController::setRemoteAddressType(RemoteAddressType type) { d->addressType = type; }

/*!
    Connects to the remote device, in the central role. connected() comes when it is connected, or errorOccurred()
    when it fails. Does nothing unless the controller is unconnected.
*/
void QLowEnergyController::connectToDevice() { d->connectToDevice(); }

/*!
    Disconnects from the remote device; disconnected() follows. In the peripheral role it disconnects the central that
    is connected.
*/
void QLowEnergyController::disconnectFromDevice() { d->disconnectFromDevice(); }

/*!
    Discovers the services of the connected device: serviceDiscovered() for each, then discoveryFinished(). Only in the
    ConnectedState.
*/
void QLowEnergyController::discoverServices() { d->discoverServices(); }

/*!
    Returns the UUIDs of the services discovered, or in the peripheral role of the services added.
*/
QList<QBluetoothUuid> QLowEnergyController::services() const {
    if (d->role == CentralRole)
        return d->servicePaths.keys();
    QList<QBluetoothUuid> uuids;
    for (const QPointer<QLowEnergyService> &service : std::as_const(d->serviceObjects))
        if (service)
            uuids.append(service->serviceUuid());
    return uuids;
}

/*!
    Returns a new object for the discovered service whose UUID is \a service, with the given \a parent, in the
    RemoteService state; \c nullptr if there is no such service, the services have not been discovered, or the
    controller is in the peripheral role. The caller owns the object.
*/
QLowEnergyService *QLowEnergyController::createServiceObject(const QBluetoothUuid &service, QObject *parent) {
    if (d->role != CentralRole || d->state != DiscoveredState)
        return nullptr;
    const auto it = d->servicePaths.constFind(service);
    if (it == d->servicePaths.cend())
        return nullptr;
    auto *data = new QLowEnergyServicePrivate;
    data->controller = d.get();
    data->uuid = service;
    data->path = *it;
    const QVariantMap properties = NtBluez::Manager::instance()->properties(*it, NtBluez::gattServiceInterface);
    data->type = properties.value(QStringLiteral("Primary"), true).toBool() ? QLowEnergyService::PrimaryService
                                                                            : QLowEnergyService::IncludedService;
    const QVariantList includes = properties.value(QStringLiteral("Includes")).toList();
    for (const QVariant &include : includes) {
        const QString includedPath = include.toString();
        for (auto s = d->servicePaths.cbegin(); s != d->servicePaths.cend(); ++s)
            if (s.value() == includedPath)
                data->includedUuids.append(s.key());
    }
    data->state = QLowEnergyService::RemoteService;
    auto *object = QLowEnergyServicePrivate::create(data, parent);
    d->serviceObjects.append(object);
    return object;
}

/*!
    Starts advertising, in the peripheral role, with \a parameters, \a advertisingData and \a scanResponseData, and
    registers the services added with addService(). The state goes to AdvertisingState, or errorOccurred() reports
    AdvertisingError. When a central connects, advertising stops and connected() is emitted.
*/
void QLowEnergyController::startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                                            const QLowEnergyAdvertisingData &advertisingData,
                                            const QLowEnergyAdvertisingData &scanResponseData) {
    d->startAdvertising(parameters, advertisingData, scanResponseData);
}

/*!
    \overload

    Starts advertising with \a parameters and \a advertisingData, and no scan response data.
*/
void QLowEnergyController::startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                                            const QLowEnergyAdvertisingData &advertisingData) {
    d->startAdvertising(parameters, advertisingData, QLowEnergyAdvertisingData());
}

/*!
    Stops advertising. The services stay registered, for a central that is connected.
*/
void QLowEnergyController::stopAdvertising() { d->stopAdvertising(); }

/*!
    Adds a service made from \a service to this device, in the peripheral role, and returns it, with the given
    \a parent; \c nullptr if the data is not valid, or the controller is in the central role. The service is offered
    to centrals from the next startAdvertising(), or at once while advertising.
*/
QLowEnergyService *QLowEnergyController::addService(const QLowEnergyServiceData &service, QObject *parent) {
    return d->addService(service, parent);
}

/*!
    Asks for new connection \a parameters. BlueZ has no API for it, so it does nothing on Linux.
*/
void QLowEnergyController::requestConnectionUpdate(const QLowEnergyConnectionParameters &parameters) {
    Q_UNUSED(parameters)
    qWarning("QLowEnergyController::requestConnectionUpdate: not supported by BlueZ");
}

/*!
    Returns the last error.
*/
QLowEnergyController::Error QLowEnergyController::error() const { return d->error; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString QLowEnergyController::errorString() const { return d->errorText; }

/*!
    Returns the role of the controller.
*/
QLowEnergyController::Role QLowEnergyController::role() const { return d->role; }

/*!
    Returns the ATT MTU of the connection, or -1 when there is none.
*/
int QLowEnergyController::mtu() const { return d->currentMtu; }

/*!
    Reports the signal strength of the remote device with rssiRead(), or errorOccurred() with RssiReadError. BlueZ
    knows it from discovery only.
*/
void QLowEnergyController::readRssi() {
    const QVariant rssi = NtBluez::Manager::instance()->property(d->device, NtBluez::deviceInterface, "RSSI");
    const QPointer<QLowEnergyController> alive(this);
    QTimer::singleShot(0, this, [this, alive, rssi] {
        if (!alive)
            return;
        if (d->state < ConnectedState || d->state == ClosingState || d->state == AdvertisingState || !rssi.isValid())
            d->setError(RssiReadError, QStringLiteral("The signal strength is not known"));
        else
            emit rssiRead(static_cast<qint16>(rssi.toInt()));
    });
}

/*!
    \fn void QLowEnergyController::connected()

    Emitted when the controller is connected: in the central role to the device, in the peripheral role when a central
    has connected.
*/

/*!
    \fn void QLowEnergyController::disconnected()

    Emitted when the connection is gone.
*/

/*!
    \fn void QLowEnergyController::stateChanged(QLowEnergyController::ControllerState state)

    Emitted when the controller goes to \a state.
*/

/*!
    \fn void QLowEnergyController::errorOccurred(QLowEnergyController::Error newError)

    Emitted when \a newError occurs.
*/

/*!
    \fn void QLowEnergyController::mtuChanged(int mtu)

    Emitted when the ATT MTU of the connection becomes \a mtu.
*/

/*!
    \fn void QLowEnergyController::rssiRead(qint16 rssi)

    Emitted with the signal strength \a rssi that readRssi() asked for, in dBm.
*/

/*!
    \fn void QLowEnergyController::serviceDiscovered(const QBluetoothUuid &newService)

    Emitted for each service, \a newService, that discoverServices() finds.
*/

/*!
    \fn void QLowEnergyController::discoveryFinished()

    Emitted when discoverServices() is done.
*/

/*!
    \fn void QLowEnergyController::connectionUpdated(const QLowEnergyConnectionParameters &parameters)

    Emitted when the connection takes new \a parameters. Not emitted on Linux.
*/

#include "moc_qlowenergycontroller.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
