// MIT License - see LICENSE
#include "qlowenergycontroller.h"

#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qpointer.h>
#include <QtCore/qsharedpointer.h>
#include <QtCore/qtimer.h>

#include "qlowenergyservice_p.h"

class QLowEnergyControllerPrivate : public QtBluetoothPrivate::CentralBackend::Listener,
                                    public QtBluetoothPrivate::PeripheralBackend::Listener {
public:
    QLowEnergyControllerPrivate(QLowEnergyController *owner, QLowEnergyController::Role r,
                                const QBluetoothDeviceInfo &info, const QBluetoothAddress &local)
        : q(owner), role(r), device(info), localAddress(local) {}

    ~QLowEnergyControllerPrivate() override {
        for (const auto &s : liveServices()) {
            s->backend = nullptr;
            s->state = QLowEnergyService::InvalidService;
        }
        for (const auto &s : std::as_const(localServices))
            s->peripheral = nullptr;
    }

    QList<QSharedPointer<QLowEnergyServicePrivate>> liveServices() {
        QList<QSharedPointer<QLowEnergyServicePrivate>> list;
        for (qsizetype i = 0; i < services.size();) {
            if (auto s = services.at(i).toStrongRef()) {
                list.append(s);
                ++i;
            } else {
                services.removeAt(i);
            }
        }
        return list;
    }

    void setState(QLowEnergyController::ControllerState s) {
        if (state == s)
            return;
        state = s;
        emit q->stateChanged(s);
    }

    // Leaves the connection: the services become invalid and the backend goes once its call has returned.
    void closeDown() {
        for (const auto &s : liveServices()) {
            s->backend = nullptr;
            s->quietWrites.clear();
            s->setState(QLowEnergyService::InvalidService);
        }
        services.clear();
        discovered.clear();
        if (backend) {
            auto *old = backend.release();
            QTimer::singleShot(0, q, [old] { delete old; });
        }
        setState(QLowEnergyController::UnconnectedState);
    }

    void centralConnected() override {
        setState(QLowEnergyController::ConnectedState);
        emit q->connected();
    }
    void centralDisconnected() override {
        if (state == QLowEnergyController::UnconnectedState)
            return;
        closeDown();
        emit q->disconnected();
    }
    void centralFailed(QLowEnergyController::Error e, const QString &text) override {
        const bool wasConnected =
            state != QLowEnergyController::UnconnectedState && state != QLowEnergyController::ConnectingState;
        error = e;
        errorString = text;
        closeDown();
        emit q->errorOccurred(e);
        if (wasConnected)
            emit q->disconnected();
    }
    void centralServices(const QList<QtBluetoothPrivate::GattService> &list) override {
        discovered = list;
        for (const auto &s : list)
            emit q->serviceDiscovered(s.uuid);
        setState(QLowEnergyController::DiscoveredState);
        emit q->discoveryFinished();
    }
    void centralDetails(const QtBluetoothPrivate::GattService &details) override {
        for (const auto &s : liveServices()) {
            if (s->data.id != details.id || s->state != QLowEnergyService::RemoteServiceDiscovering)
                continue;
            s->setDetails(details);
            s->setState(QLowEnergyService::RemoteServiceDiscovered);
        }
    }
    void centralDetailsFailed(const QString &serviceId) override {
        for (const auto &s : liveServices()) {
            if (s->data.id != serviceId || s->state != QLowEnergyService::RemoteServiceDiscovering)
                continue;
            s->setState(QLowEnergyService::RemoteService);
            s->setError(QLowEnergyService::UnknownError);
        }
    }
    void centralWritten(const QString &id, const QByteArray &value, bool ok) override {
        for (const auto &s : liveServices()) {
            const qsizetype c = s->characteristicIndex(id);
            if (c < 0)
                continue;
            const bool quiet = s->quietWrites.removeOne(id);
            if (!ok) {
                s->setError(QLowEnergyService::CharacteristicWriteError);
                continue;
            }
            s->data.characteristics[c].value = value;
            if (!quiet && s->q)
                emit s->q->characteristicWritten(QLowEnergyServicePrivate::characteristicHandle(s, c), value);
        }
    }
    void centralRead(const QString &id, const QByteArray &value, bool ok) override {
        for (const auto &s : liveServices()) {
            const qsizetype c = s->characteristicIndex(id);
            if (c < 0)
                continue;
            if (!ok) {
                s->setError(QLowEnergyService::CharacteristicReadError);
                continue;
            }
            s->data.characteristics[c].value = value;
            if (s->q)
                emit s->q->characteristicRead(QLowEnergyServicePrivate::characteristicHandle(s, c), value);
        }
    }
    void centralChanged(const QString &id, const QByteArray &value) override {
        for (const auto &s : liveServices()) {
            const qsizetype c = s->characteristicIndex(id);
            if (c < 0)
                continue;
            s->data.characteristics[c].value = value;
            if (s->q)
                emit s->q->characteristicChanged(QLowEnergyServicePrivate::characteristicHandle(s, c), value);
        }
    }
    void centralNotifySet(const QString &id, const QByteArray &cccd, bool ok) override {
        for (const auto &s : liveServices()) {
            const qsizetype c = s->characteristicIndex(id);
            const qsizetype j = c < 0 ? -1 : s->cccdIndex(c);
            if (j < 0)
                continue;
            descriptorDone(s, c, j, cccd, ok, true);
        }
    }
    void centralDescriptorWritten(const QString &id, const QByteArray &value, bool ok) override {
        for (const auto &s : liveServices()) {
            qsizetype c = -1;
            qsizetype j = -1;
            if (s->descriptorIndex(id, &c, &j))
                descriptorDone(s, c, j, value, ok, true);
        }
    }
    void centralDescriptorRead(const QString &id, const QByteArray &value, bool ok) override {
        for (const auto &s : liveServices()) {
            qsizetype c = -1;
            qsizetype j = -1;
            if (s->descriptorIndex(id, &c, &j))
                descriptorDone(s, c, j, value, ok, false);
        }
    }
    void centralMtu(int value) override {
        if (mtu == value)
            return;
        mtu = value;
        emit q->mtuChanged(value);
    }

    static void descriptorDone(const QSharedPointer<QLowEnergyServicePrivate> &s, qsizetype c, qsizetype j,
                               const QByteArray &value, bool ok, bool written) {
        if (!ok) {
            s->setError(written ? QLowEnergyService::DescriptorWriteError : QLowEnergyService::DescriptorReadError);
            return;
        }
        s->data.characteristics[c].descriptors[j].value = value;
        if (!s->q)
            return;
        if (written)
            emit s->q->descriptorWritten(QLowEnergyServicePrivate::descriptorHandle(s, c, j), value);
        else
            emit s->q->descriptorRead(QLowEnergyServicePrivate::descriptorHandle(s, c, j), value);
    }

    // ---- the peripheral role ----

    void setError(QLowEnergyController::Error e, const QString &text) {
        error = e;
        errorString = text;
        emit q->errorOccurred(e);
    }

    bool ensurePeripheral() {
        if (!peripheral)
            peripheral = QtBluetoothPrivate::createPeripheralBackend(localAddress, this);
        return peripheral != nullptr;
    }

    QSharedPointer<QLowEnergyServicePrivate> localServiceOf(const QString &id, qsizetype *c, qsizetype *j) const {
        for (const auto &s : localServices) {
            *c = s->characteristicIndex(id);
            if (*c >= 0) {
                *j = -1;
                return s;
            }
            if (s->descriptorIndex(id, c, j))
                return s;
        }
        return {};
    }

    void peripheralAdvertising() override {
        if (state == QLowEnergyController::UnconnectedState)
            setState(QLowEnergyController::AdvertisingState);
    }
    void peripheralAdvertisingStopped() override {
        if (state == QLowEnergyController::AdvertisingState)
            setState(QLowEnergyController::UnconnectedState);
    }
    void peripheralFailed(QLowEnergyController::Error e, const QString &text) override {
        if (state == QLowEnergyController::AdvertisingState)
            setState(QLowEnergyController::UnconnectedState);
        setError(e, text);
    }
    void peripheralConnected(const QBluetoothDeviceInfo &central) override {
        device = central;
        setState(QLowEnergyController::ConnectedState);
        emit q->connected();
    }
    void peripheralDisconnected() override {
        if (state != QLowEnergyController::ConnectedState && state != QLowEnergyController::ClosingState)
            return;
        device = QBluetoothDeviceInfo();
        setState(QLowEnergyController::UnconnectedState);
        emit q->disconnected();
    }
    void peripheralWritten(const QString &id, const QByteArray &value) override {
        qsizetype c = -1;
        qsizetype j = -1;
        const auto s = localServiceOf(id, &c, &j);
        if (!s || j >= 0)
            return;
        s->data.characteristics[c].value = value;
        if (s->q)
            emit s->q->characteristicChanged(QLowEnergyServicePrivate::characteristicHandle(s, c), value);
    }
    void peripheralDescriptorWritten(const QString &id, const QByteArray &value) override {
        qsizetype c = -1;
        qsizetype j = -1;
        const auto s = localServiceOf(id, &c, &j);
        if (!s || j < 0)
            return;
        s->data.characteristics[c].descriptors[j].value = value;
        if (s->q)
            emit s->q->descriptorWritten(QLowEnergyServicePrivate::descriptorHandle(s, c, j), value);
    }

    QLowEnergyController *q;
    QLowEnergyController::Role role;
    QBluetoothDeviceInfo device;
    QBluetoothAddress localAddress;
    std::unique_ptr<QtBluetoothPrivate::CentralBackend> backend;
    std::unique_ptr<QtBluetoothPrivate::PeripheralBackend> peripheral;
    QList<QSharedPointer<QLowEnergyServicePrivate>> localServices;
    int serviceCount = 0;
    QList<QtBluetoothPrivate::GattService> discovered;
    QList<QWeakPointer<QLowEnergyServicePrivate>> services;
    QLowEnergyController::ControllerState state = QLowEnergyController::UnconnectedState;
    QLowEnergyController::Error error = QLowEnergyController::NoError;
    QLowEnergyController::RemoteAddressType addressType = QLowEnergyController::PublicAddress;
    QString errorString;
    int mtu = 23;
};

/*!
    \class QLowEnergyController
    \inmodule NtBluetooth
    \since 6.5
    \brief The QLowEnergyController class connects to a Bluetooth Low Energy device and finds its GATT services, or
    offers GATT services of its own.

    createCentral() makes a controller for a device found by QBluetoothDeviceDiscoveryAgent. connectToDevice()
    connects; discoverServices() lists the device's services, and createServiceObject() makes a
    QLowEnergyService for one of them:

    \code
    QLowEnergyController *controller = QLowEnergyController::createCentral(info, this);
    connect(controller, &QLowEnergyController::connected, controller, &QLowEnergyController::discoverServices);
    connect(controller, &QLowEnergyController::discoveryFinished, this, [controller] {
        for (const QBluetoothUuid &uuid : controller->services())
            qDebug() << uuid;
    });
    controller->connectToDevice();
    \endcode

    In the peripheral role, createPeripheral() makes a controller; addService() adds services made from
    QLowEnergyServiceData, and startAdvertising() lets centrals find the device. connected() follows when a central
    connects, and the local services report what the central writes:

    \code
    QLowEnergyController *peripheral = QLowEnergyController::createPeripheral(this);
    QLowEnergyService *battery = peripheral->addService(serviceData, this);
    QLowEnergyAdvertisingData data;
    data.setLocalName(QStringLiteral("Nt sensor"));
    data.setServices({QBluetoothUuid::ServiceClassUuid::BatteryService});
    peripheral->startAdvertising(QLowEnergyAdvertisingParameters(), data);
    \endcode

    The controller never turns Bluetooth on or pairs; a device that needs pairing must be paired in the system's
    settings first.

    \differences
    The peripheral role is on Linux only (BlueZ's GATT server and advertising manager); elsewhere
    startAdvertising() fails with AdvertisingError. localAddress() is the address given to createCentral() or
    createPeripheral(), null when none was given, and remoteAddressType() is not used: the platform finds the
    device by its address. requestConnectionUpdate() does nothing, and readRssi() reports the signal strength last
    seen by discovery. On Android the device is identified by its address; QBluetoothPermission must be granted
    first.
    \enddifferences
*/

/*!
    \enum QLowEnergyController::Error
    Why the controller failed.
    \value NoError No error.
    \value UnknownError Another error.
    \value UnknownRemoteDeviceError The device is not known to the system (scan for it first).
    \value NetworkError The connection failed.
    \value InvalidBluetoothAdapterError There is no Bluetooth adapter, Bluetooth is off, or there is no Bluetooth Low Energy here.
    \value ConnectionError The connection could not be made.
    \value AdvertisingError Advertising failed, or this platform cannot advertise.
    \value RemoteHostClosedError The device closed the connection.
    \value AuthorizationError The device needs pairing or authorization.
    \value MissingPermissionsError The application may not use Bluetooth.
    \value RssiReadError The signal strength could not be read.
*/

/*!
    \enum QLowEnergyController::ControllerState
    Where the connection is.
    \value UnconnectedState Not connected.
    \value ConnectingState connectToDevice() is running.
    \value ConnectedState Connected.
    \value DiscoveringState discoverServices() is running.
    \value DiscoveredState The services are known.
    \value ClosingState disconnectFromDevice() is running.
    \value AdvertisingState Advertising, in the peripheral role.
*/

/*!
    \enum QLowEnergyController::RemoteAddressType
    The kind of device address.
    \value PublicAddress A public address.
    \value RandomAddress A random address.
*/

/*!
    \enum QLowEnergyController::Role
    The controller's role.
    \value CentralRole It connects to a device.
    \value PeripheralRole It offers services and advertises them.
*/

QLowEnergyController::QLowEnergyController(Role role, const QBluetoothDeviceInfo &remoteDevice,
                                           const QBluetoothAddress &localDevice, QObject *parent)
    : QObject(parent), d(std::make_unique<QLowEnergyControllerPrivate>(this, role, remoteDevice, localDevice)) {}

/*!
    Destroys the controller, closing its connection without signals; its services become invalid.
*/
QLowEnergyController::~QLowEnergyController() = default;

/*!
    Returns a controller with \a parent for connecting to \a remoteDevice.
*/
QLowEnergyController *QLowEnergyController::createCentral(const QBluetoothDeviceInfo &remoteDevice, QObject *parent) {
    return new QLowEnergyController(CentralRole, remoteDevice, QBluetoothAddress(), parent);
}

/*!
    Returns a controller with \a parent for connecting to \a remoteDevice through the adapter whose address is
    \a localDevice. The platform picks the adapter, so \a localDevice only shows in localAddress().
*/
QLowEnergyController *QLowEnergyController::createCentral(const QBluetoothDeviceInfo &remoteDevice,
                                                          const QBluetoothAddress &localDevice, QObject *parent) {
    return new QLowEnergyController(CentralRole, remoteDevice, localDevice, parent);
}

/*!
    Returns a controller in the peripheral role, with \a parent, on the first adapter that can advertise.
*/
QLowEnergyController *QLowEnergyController::createPeripheral(QObject *parent) {
    return new QLowEnergyController(PeripheralRole, QBluetoothDeviceInfo(), QBluetoothAddress(), parent);
}

/*!
    Returns a controller in the peripheral role, with \a parent, on the adapter whose address is \a localDevice.
*/
QLowEnergyController *QLowEnergyController::createPeripheral(const QBluetoothAddress &localDevice, QObject *parent) {
    return new QLowEnergyController(PeripheralRole, QBluetoothDeviceInfo(), localDevice, parent);
}

/*!
    Returns the adapter address given to createCentral() or createPeripheral(), or a null address.
*/
QBluetoothAddress QLowEnergyController::localAddress() const { return d->localAddress; }

/*!
    Returns the remote device's address: in the central role the device to connect to, in the peripheral role
    the central that is connected, or a null address.
*/
QBluetoothAddress QLowEnergyController::remoteAddress() const { return d->device.address(); }

/*!
    Returns the remote device's name.
*/
QString QLowEnergyController::remoteName() const { return d->device.name(); }

/*!
    Returns the remote device's UUID, on platforms that hide addresses; a null UUID on Linux and Android.
*/
QBluetoothUuid QLowEnergyController::remoteDeviceUuid() const { return d->device.deviceUuid(); }

/*!
    Returns the address type set with setRemoteAddressType().
*/
QLowEnergyController::RemoteAddressType QLowEnergyController::remoteAddressType() const { return d->addressType; }

/*!
    Sets the address type to \a type; the platform finds the type itself, so it is not used.
*/
void QLowEnergyController::setRemoteAddressType(RemoteAddressType type) { d->addressType = type; }

/*!
    Returns the controller's role.
*/
QLowEnergyController::Role QLowEnergyController::role() const { return d->role; }

/*!
    Returns the connection's state.
*/
QLowEnergyController::ControllerState QLowEnergyController::state() const { return d->state; }

/*!
    Returns the last error.
*/
QLowEnergyController::Error QLowEnergyController::error() const { return d->error; }

/*!
    Returns the last error as text for people.
*/
QString QLowEnergyController::errorString() const { return d->errorString; }

/*!
    Returns the connection's ATT MTU: a write without response can carry mtu() - 3 bytes. It is 23 until the
    platform reports a larger one.
*/
int QLowEnergyController::mtu() const { return d->mtu; }

/*!
    Connects to the device; connected() follows, or errorOccurred().
*/
void QLowEnergyController::connectToDevice() {
    if (d->role == PeripheralRole) {
        qWarning("QLowEnergyController::connectToDevice: not in the central role");
        return;
    }
    if (d->state != UnconnectedState)
        return;
    d->error = NoError;
    d->errorString.clear();
    d->backend = QtBluetoothPrivate::createCentralBackend(d->device, d.get());
    if (!d->backend) {
        d->error = InvalidBluetoothAdapterError;
        d->errorString = tr("This platform has no Bluetooth Low Energy.");
        emit errorOccurred(d->error);
        return;
    }
    d->setState(ConnectingState);
    d->backend->connectToDevice();
}

/*!
    Disconnects; disconnected() follows. In the peripheral role it closes the connection of the central.
*/
void QLowEnergyController::disconnectFromDevice() {
    if (d->state == UnconnectedState || d->state == ClosingState || d->state == AdvertisingState)
        return;
    if (d->role == PeripheralRole) {
        d->setState(ClosingState);
        if (d->peripheral)
            d->peripheral->disconnectFromDevice();
        return;
    }
    if (d->state == ConnectingState) {
        d->backend->disconnectFromDevice();
        d->closeDown();
        emit disconnected();
        return;
    }
    d->setState(ClosingState);
    d->backend->disconnectFromDevice();
}

/*!
    Lists the device's services: serviceDiscovered() for each, then discoveryFinished().
*/
void QLowEnergyController::discoverServices() {
    if (d->role != CentralRole || d->state != ConnectedState)
        return;
    d->setState(DiscoveringState);
    d->backend->discoverServices();
}

/*!
    Returns the UUIDs of the services found by discoverServices(), or in the peripheral role of the services
    added with addService().
*/
QList<QBluetoothUuid> QLowEnergyController::services() const {
    QList<QBluetoothUuid> list;
    if (d->role == PeripheralRole) {
        for (const auto &s : std::as_const(d->localServices))
            list.append(s->data.uuid);
        return list;
    }
    for (const auto &s : d->discovered)
        list.append(s.uuid);
    return list;
}

/*!
    Returns a new QLowEnergyService with \a parent for the service \a service, or \c nullptr if
    discoverServices() did not find it.
*/
QLowEnergyService *QLowEnergyController::createServiceObject(const QBluetoothUuid &service, QObject *parent) {
    if (d->state != DiscoveredState)
        return nullptr;
    for (const auto &s : d->discovered) {
        if (s.uuid != service)
            continue;
        auto p = QSharedPointer<QLowEnergyServicePrivate>::create();
        p->data.uuid = s.uuid;
        p->data.id = s.id;
        p->data.primary = s.primary;
        p->backend = d->backend.get();
        d->services.append(p);
        return new QLowEnergyService(p, parent);
    }
    return nullptr;
}

/*!
    Starts advertising, in the peripheral role, with \a parameters, \a advertisingData and \a scanResponseData:
    the state becomes AdvertisingState, or errorOccurred() reports AdvertisingError. The services added with
    addService() are offered to centrals. When a central connects, advertising stops and connected() follows.

    On Linux BlueZ builds the advertisement from the services, manufacturer data, local name and power level in
    the data; raw data is not used.
*/
void QLowEnergyController::startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                                            const QLowEnergyAdvertisingData &advertisingData,
                                            const QLowEnergyAdvertisingData &scanResponseData) {
    if (d->role != PeripheralRole) {
        qWarning("QLowEnergyController::startAdvertising: not in the peripheral role");
        return;
    }
    if (d->state == ConnectedState || d->state == ClosingState)
        return;
    d->error = NoError;
    d->errorString.clear();
    if (!d->ensurePeripheral()) {
        d->setError(AdvertisingError, tr("This platform cannot advertise."));
        return;
    }
    d->peripheral->startAdvertising(parameters, advertisingData, scanResponseData);
}

/*!
    \overload
    Starts advertising with \a parameters and \a advertisingData, and no scan response.
*/
void QLowEnergyController::startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                                            const QLowEnergyAdvertisingData &advertisingData) {
    startAdvertising(parameters, advertisingData, QLowEnergyAdvertisingData());
}

/*!
    Stops advertising; the state goes back to UnconnectedState.
*/
void QLowEnergyController::stopAdvertising() {
    if (d->role != PeripheralRole)
        return;
    if (d->peripheral)
        d->peripheral->stopAdvertising();
    if (d->state == AdvertisingState)
        d->setState(UnconnectedState);
}

/*!
    Adds a service made from \a service, in the peripheral role, and returns it with \a parent; \c nullptr if
    the data is not valid or the controller is in the central role. The service is in the LocalService state and
    is offered to centrals from the next startAdvertising(), or at once while advertising.
*/
QLowEnergyService *QLowEnergyController::addService(const QLowEnergyServiceData &service, QObject *parent) {
    if (d->role != PeripheralRole) {
        qWarning("QLowEnergyController::addService: not in the peripheral role");
        return nullptr;
    }
    if (!service.isValid()) {
        qWarning("QLowEnergyController::addService: the service data is not valid");
        return nullptr;
    }
    auto p = QSharedPointer<QLowEnergyServicePrivate>::create();
    p->state = QLowEnergyService::LocalService;
    p->data = QLowEnergyServicePrivate::fromData(service, QStringLiteral("local/s%1").arg(d->serviceCount++));
    const QList<QLowEnergyService *> included = service.includedServices();
    for (QLowEnergyService *other : included) {
        for (const auto &s : std::as_const(d->localServices))
            if (other && s->q == other) {
                p->data.includes.append(s->data.id);
                p->includedUuids.append(s->data.uuid);
            }
    }
    if (d->ensurePeripheral()) {
        p->peripheral = d->peripheral.get();
        d->peripheral->addService(p->data);
    }
    d->localServices.append(p);
    return new QLowEnergyService(p, parent);
}

/*!
    Asks for new connection \a parameters. Neither BlueZ nor Android offer it here, so it does nothing.
*/
void QLowEnergyController::requestConnectionUpdate(const QLowEnergyConnectionParameters &parameters) {
    Q_UNUSED(parameters)
}

/*!
    Reports the remote device's signal strength with rssiRead(), or errorOccurred() with RssiReadError. Nt knows
    the strength that discovery last saw, which is what it reports.
*/
void QLowEnergyController::readRssi() {
    const QPointer<QLowEnergyController> alive(this);
    QTimer::singleShot(0, this, [this, alive] {
        if (!alive)
            return;
        const bool connectedNow =
            d->state == ConnectedState || d->state == DiscoveringState || d->state == DiscoveredState;
        if (!connectedNow || d->device.rssi() == 0)
            d->setError(RssiReadError, tr("The signal strength is not known."));
        else
            emit rssiRead(d->device.rssi());
    });
}

/*!
    \fn void QLowEnergyController::connected()
    Emitted when the connection is made: in the central role to the device, in the peripheral role when a central
    has connected.
*/

/*!
    \fn void QLowEnergyController::disconnected()
    Emitted when the connection ends.
*/

/*!
    \fn void QLowEnergyController::stateChanged(QLowEnergyController::ControllerState state)
    Emitted when the connection moves to \a state.
*/

/*!
    \fn void QLowEnergyController::errorOccurred(QLowEnergyController::Error newError)
    Emitted when the controller fails with \a newError.
*/

/*!
    \fn void QLowEnergyController::serviceDiscovered(const QBluetoothUuid &newService)
    Emitted for each service, \a newService, that discoverServices() finds.
*/

/*!
    \fn void QLowEnergyController::discoveryFinished()
    Emitted when discoverServices() has listed every service.
*/

/*!
    \fn void QLowEnergyController::mtuChanged(int mtu)
    Emitted when the connection's ATT MTU changes to \a mtu.
*/

/*!
    \fn void QLowEnergyController::rssiRead(qint16 rssi)
    Emitted when readRssi() has the signal strength, \a rssi.
*/

/*!
    \fn void QLowEnergyController::connectionUpdated(const QLowEnergyConnectionParameters &parameters)
    Emitted when the connection's \a parameters change; Nt does not emit it.
*/

#include "moc_qlowenergycontroller.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
