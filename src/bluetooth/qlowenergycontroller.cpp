// MIT License - see LICENSE
#include "qlowenergycontroller.h"

#include <QtCore/qtimer.h>
#include <QtCore/qsharedpointer.h>

#include "qlowenergyservice_p.h"

/*!
    \module NtBluetooth
    \title Nt Bluetooth C++ Classes
    \brief Classes for Bluetooth Low Energy: finding devices and using their GATT services.
    \cmaketarget Nt::Bluetooth

    Nt Bluetooth finds Bluetooth Low Energy devices nearby, connects to them and reads, writes and watches the
    characteristics of their services, in the central role. It talks to BlueZ over D-Bus on Linux and uses
    android.bluetooth on Android.

    See \l{Using Nt Bluetooth} for a walk through.
*/

class QLowEnergyControllerPrivate : public QtBluetoothPrivate::CentralBackend::Listener {
public:
    QLowEnergyControllerPrivate(QLowEnergyController *owner, const QBluetoothDeviceInfo &info)
        : q(owner), device(info) {}

    ~QLowEnergyControllerPrivate() override {
        for (const auto &s : liveServices()) {
            s->backend = nullptr;
            s->state = QLowEnergyService::InvalidService;
        }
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

    QLowEnergyController *q;
    QBluetoothDeviceInfo device;
    std::unique_ptr<QtBluetoothPrivate::CentralBackend> backend;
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
    \brief The QLowEnergyController class connects to a Bluetooth Low Energy device and finds its GATT services.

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

    The controller never turns Bluetooth on or pairs; a device that needs pairing must be paired in the system's
    settings first.

    \differences
    Only the central role is supported. localAddress() is always null and remoteAddressType() is not used: the
    platform finds the device by its address. On Android the device is identified by its address; QBluetoothPermission
    must be granted first.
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
    \value AdvertisingError Advertising failed (not supported).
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
    \value AdvertisingState Advertising (not supported).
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
    \value PeripheralRole It advertises services (not supported).
*/

QLowEnergyController::QLowEnergyController(const QBluetoothDeviceInfo &remoteDevice, QObject *parent)
    : QObject(parent), d(std::make_unique<QLowEnergyControllerPrivate>(this, remoteDevice)) {}

/*!
    Destroys the controller, closing its connection without signals; its services become invalid.
*/
QLowEnergyController::~QLowEnergyController() = default;

/*!
    Returns a controller with \a parent for connecting to \a remoteDevice.
*/
QLowEnergyController *QLowEnergyController::createCentral(const QBluetoothDeviceInfo &remoteDevice, QObject *parent) {
    return new QLowEnergyController(remoteDevice, parent);
}

/*!
    Returns a null address.
*/
QBluetoothAddress QLowEnergyController::localAddress() const { return {}; }

/*!
    Returns the device's address.
*/
QBluetoothAddress QLowEnergyController::remoteAddress() const { return d->device.address(); }

/*!
    Returns the device's name.
*/
QString QLowEnergyController::remoteName() const { return d->device.name(); }

/*!
    Returns the address type set with setRemoteAddressType().
*/
QLowEnergyController::RemoteAddressType QLowEnergyController::remoteAddressType() const { return d->addressType; }

/*!
    Sets the address type to \a type; the platform finds the type itself, so it is not used.
*/
void QLowEnergyController::setRemoteAddressType(RemoteAddressType type) { d->addressType = type; }

/*!
    Returns CentralRole.
*/
QLowEnergyController::Role QLowEnergyController::role() const { return CentralRole; }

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
    Disconnects; disconnected() follows.
*/
void QLowEnergyController::disconnectFromDevice() {
    if (d->state == UnconnectedState || d->state == ClosingState)
        return;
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
    if (d->state != ConnectedState)
        return;
    d->setState(DiscoveringState);
    d->backend->discoverServices();
}

/*!
    Returns the UUIDs of the services found by discoverServices().
*/
QList<QBluetoothUuid> QLowEnergyController::services() const {
    QList<QBluetoothUuid> list;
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
    \fn void QLowEnergyController::connected()
    Emitted when the connection is made.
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

#include "moc_qlowenergycontroller.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
