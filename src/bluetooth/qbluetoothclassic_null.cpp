// MIT License - see LICENSE
//
// Bluetooth Classic and the local adapter where Nt has them not (everywhere but Linux): QBluetoothServer,
// QBluetoothLocalDevice, QBluetoothServiceDiscoveryAgent and the registration of service records. QBluetoothSocket is
// in qbluetoothsocket_android.cpp on Android and qbluetoothsocket_null.cpp elsewhere.
// The classes exist, so that code written for Qt builds, and report that the platform is not supported. They are
// documented in the Linux sources.
#include <QtBluetooth/qbluetoothlocaldevice.h>
#include <QtBluetooth/qbluetoothserver.h>
#include <QtBluetooth/qbluetoothservicediscoveryagent.h>
#include <QtBluetooth/qbluetoothserviceinfo.h>
#include <QtBluetooth/qbluetoothsocket.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

// ---- QBluetoothServiceInfo ------------------------------------------------------------------

bool QBluetoothServiceInfo::isRegistered() const { return false; }

bool QBluetoothServiceInfo::registerService(const QBluetoothAddress &localAdapter) {
    Q_UNUSED(localAdapter)
    return false;
}

bool QBluetoothServiceInfo::unregisterService() { return false; }

// ---- QBluetoothServer -----------------------------------------------------------------------

class QBluetoothServerPrivate {
public:
    QBluetoothServiceInfo::Protocol type = QBluetoothServiceInfo::UnknownProtocol;
    QBluetoothServer::Error error = QBluetoothServer::NoError;
    QBluetooth::SecurityFlags security = QBluetooth::Security::Authorization;
    int maxPending = 1;
};

QBluetoothServer::QBluetoothServer(QBluetoothServiceInfo::Protocol serverType, QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothServerPrivate>()) {
    d->type = serverType;
}

QBluetoothServer::~QBluetoothServer() = default;

void QBluetoothServer::close() {}

bool QBluetoothServer::listen(const QBluetoothAddress &address, quint16 port) {
    Q_UNUSED(address)
    Q_UNUSED(port)
    d->error = UnsupportedProtocolError;
    emit errorOccurred(d->error);
    return false;
}

QBluetoothServiceInfo QBluetoothServer::listen(const QBluetoothUuid &uuid, const QString &serviceName) {
    Q_UNUSED(uuid)
    Q_UNUSED(serviceName)
    listen(QBluetoothAddress(), 0);
    return QBluetoothServiceInfo();
}

bool QBluetoothServer::isListening() const { return false; }

void QBluetoothServer::setMaxPendingConnections(int numConnections) { d->maxPending = numConnections; }

int QBluetoothServer::maxPendingConnections() const { return d->maxPending; }

bool QBluetoothServer::hasPendingConnections() const { return false; }

QBluetoothSocket *QBluetoothServer::nextPendingConnection() { return nullptr; }

QBluetoothAddress QBluetoothServer::serverAddress() const { return QBluetoothAddress(); }

quint16 QBluetoothServer::serverPort() const { return 0; }

void QBluetoothServer::setSecurityFlags(QBluetooth::SecurityFlags security) { d->security = security; }

QBluetooth::SecurityFlags QBluetoothServer::securityFlags() const { return d->security; }

QBluetoothServiceInfo::Protocol QBluetoothServer::serverType() const { return d->type; }

QBluetoothServer::Error QBluetoothServer::error() const { return d->error; }

// ---- QBluetoothLocalDevice ------------------------------------------------------------------

class QBluetoothLocalDevicePrivate {};

QBluetoothLocalDevice::QBluetoothLocalDevice(QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothLocalDevicePrivate>()) {}

QBluetoothLocalDevice::QBluetoothLocalDevice(const QBluetoothAddress &address, QObject *parent)
    : QBluetoothLocalDevice(parent) {
    Q_UNUSED(address)
}

QBluetoothLocalDevice::~QBluetoothLocalDevice() = default;

bool QBluetoothLocalDevice::isValid() const { return false; }

void QBluetoothLocalDevice::requestPairing(const QBluetoothAddress &address, Pairing pairing) {
    Q_UNUSED(address)
    Q_UNUSED(pairing)
    const QPointer<QBluetoothLocalDevice> alive(this);
    QTimer::singleShot(0, this, [this, alive] {
        if (alive)
            emit errorOccurred(PairingError);
    });
}

QBluetoothLocalDevice::Pairing QBluetoothLocalDevice::pairingStatus(const QBluetoothAddress &address) const {
    Q_UNUSED(address)
    return Unpaired;
}

void QBluetoothLocalDevice::setHostMode(HostMode mode) { Q_UNUSED(mode) }

QBluetoothLocalDevice::HostMode QBluetoothLocalDevice::hostMode() const { return HostPoweredOff; }

QList<QBluetoothAddress> QBluetoothLocalDevice::connectedDevices() const { return {}; }

void QBluetoothLocalDevice::powerOn() {}

QString QBluetoothLocalDevice::name() const { return QString(); }

QBluetoothAddress QBluetoothLocalDevice::address() const { return QBluetoothAddress(); }

QList<QBluetoothHostInfo> QBluetoothLocalDevice::allDevices() { return {}; }

// ---- QBluetoothServiceDiscoveryAgent --------------------------------------------------------

class QBluetoothServiceDiscoveryAgentPrivate {
public:
    QList<QBluetoothUuid> filter;
    QBluetoothAddress remote;
    QBluetoothServiceDiscoveryAgent::Error error = QBluetoothServiceDiscoveryAgent::NoError;
    QString errorString;
};

QBluetoothServiceDiscoveryAgent::QBluetoothServiceDiscoveryAgent(QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothServiceDiscoveryAgentPrivate>()) {}

QBluetoothServiceDiscoveryAgent::QBluetoothServiceDiscoveryAgent(const QBluetoothAddress &deviceAdapter,
                                                                 QObject *parent)
    : QBluetoothServiceDiscoveryAgent(parent) {
    Q_UNUSED(deviceAdapter)
}

QBluetoothServiceDiscoveryAgent::~QBluetoothServiceDiscoveryAgent() = default;

bool QBluetoothServiceDiscoveryAgent::isActive() const { return false; }

QBluetoothServiceDiscoveryAgent::Error QBluetoothServiceDiscoveryAgent::error() const { return d->error; }

QString QBluetoothServiceDiscoveryAgent::errorString() const { return d->errorString; }

QList<QBluetoothServiceInfo> QBluetoothServiceDiscoveryAgent::discoveredServices() const { return {}; }

void QBluetoothServiceDiscoveryAgent::setUuidFilter(const QList<QBluetoothUuid> &uuids) { d->filter = uuids; }

void QBluetoothServiceDiscoveryAgent::setUuidFilter(const QBluetoothUuid &uuid) { d->filter = {uuid}; }

QList<QBluetoothUuid> QBluetoothServiceDiscoveryAgent::uuidFilter() const { return d->filter; }

bool QBluetoothServiceDiscoveryAgent::setRemoteAddress(const QBluetoothAddress &address) {
    d->remote = address;
    return true;
}

QBluetoothAddress QBluetoothServiceDiscoveryAgent::remoteAddress() const { return d->remote; }

void QBluetoothServiceDiscoveryAgent::start(DiscoveryMode mode) {
    Q_UNUSED(mode)
    d->error = InvalidBluetoothAdapterError;
    d->errorString = tr("This platform has no Bluetooth Classic.");
    emit errorOccurred(d->error);
}

void QBluetoothServiceDiscoveryAgent::stop() {}

void QBluetoothServiceDiscoveryAgent::clear() {}

#include "moc_qbluetoothlocaldevice.cpp"           // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qbluetoothserver.cpp"                // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qbluetoothservicediscoveryagent.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
