// MIT License - see LICENSE
//
// QBluetoothSocket on Android: RFCOMM client connections through android.bluetooth, by the NtRfcomm class of
// org.nt.NtActivity (the SocketBackend in qbluetoothbackend_android.cpp). A connection by UUID uses the service
// record (createRfcommSocketToServiceRecord()); one by channel the hidden createRfcommSocket() of BluetoothDevice,
// which some phones refuse. The application needs the "Nearby devices" permission (QBluetoothPermission). Read data
// is kept here and the socket is unbuffered in QIODevice. The class is documented in the Linux sources.
#include <QtBluetooth/qbluetoothsocket.h>

#include <QtCore/qtimer.h>

#include <algorithm>
#include <vector>

#include "qbluetoothbackend_p.h"

class QBluetoothSocketPrivate : public QtBluetoothPrivate::SocketBackend::Listener {
public:
    QBluetoothSocketPrivate(QBluetoothSocket *owner, QBluetoothServiceInfo::Protocol protocol)
        : q(owner), type(protocol) {}

    void setState(QBluetoothSocket::SocketState s) {
        if (state == s)
            return;
        state = s;
        emit q->stateChanged(s);
    }

    // Lets the backend go once its call has returned.
    void retire() {
        if (!backend)
            return;
        backend->close();
        retired.push_back(std::move(backend));
        QTimer::singleShot(0, q, [this] { retired.clear(); });
    }

    // Back to UnconnectedState; disconnected() when the socket was connected.
    void finish() {
        const bool wasConnected = state == QBluetoothSocket::SocketState::ConnectedState ||
                                  state == QBluetoothSocket::SocketState::ClosingState;
        retire();
        rbuf.clear();
        rpos = 0;
        peerPort = 0;
        if (q->openMode() != QIODevice::NotOpen)
            q->QIODevice::close();
        setState(QBluetoothSocket::SocketState::UnconnectedState);
        if (wasConnected)
            emit q->disconnected();
    }

    bool begin(const QBluetoothAddress &address, QIODevice::OpenMode mode) {
        if (state != QBluetoothSocket::SocketState::UnconnectedState) {
            fail(QBluetoothSocket::SocketError::OperationError,
                 QBluetoothSocket::tr("The socket is already connected or connecting."), false);
            return false;
        }
        if (type != QBluetoothServiceInfo::RfcommProtocol) {
            fail(QBluetoothSocket::SocketError::UnsupportedProtocolError,
                 QBluetoothSocket::tr("Only RFCOMM sockets are supported."), false);
            return false;
        }
        if (address.isNull()) {
            fail(QBluetoothSocket::SocketError::HostNotFoundError, QBluetoothSocket::tr("No device address."), false);
            return false;
        }
        retired.clear();
        backend = QtBluetoothPrivate::createSocketBackend(this);
        if (!backend) {
            fail(QBluetoothSocket::SocketError::UnsupportedProtocolError,
                 QBluetoothSocket::tr("This platform has no Bluetooth sockets."), false);
            return false;
        }
        error = QBluetoothSocket::SocketError::NoSocketError;
        peer = address;
        openMode = mode;
        return true;
    }

    void fail(QBluetoothSocket::SocketError e, const QString &text, bool tearDown = true) {
        error = e;
        q->setErrorString(text);
        if (tearDown) {
            const bool wasConnected = state == QBluetoothSocket::SocketState::ConnectedState;
            retire();
            rbuf.clear();
            rpos = 0;
            if (q->openMode() != QIODevice::NotOpen)
                q->QIODevice::close();
            setState(QBluetoothSocket::SocketState::UnconnectedState);
            emit q->errorOccurred(e);
            if (wasConnected)
                emit q->disconnected();
            return;
        }
        emit q->errorOccurred(e);
    }

    void socketConnected(quint16 channel) override {
        peerPort = channel;
        q->setOpenMode(openMode | QIODevice::Unbuffered);
        setState(QBluetoothSocket::SocketState::ConnectedState);
        emit q->connected();
    }
    void socketData(const QByteArray &data) override {
        if (rpos > 0 && rpos == rbuf.size()) {
            rbuf.clear();
            rpos = 0;
        }
        rbuf.append(data);
        emit q->readyRead();
    }
    void socketWritten(qint64 bytes) override { emit q->bytesWritten(bytes); }
    void socketClosed() override {
        error = QBluetoothSocket::SocketError::RemoteHostClosedError;
        q->setErrorString(QBluetoothSocket::tr("The remote device closed the connection."));
        emit q->errorOccurred(error);
        finish();
    }
    void socketFailed(QBluetoothSocket::SocketError e, const QString &text) override { fail(e, text); }

    QBluetoothSocket *q;
    QBluetoothServiceInfo::Protocol type;
    std::unique_ptr<QtBluetoothPrivate::SocketBackend> backend;
    std::vector<std::unique_ptr<QtBluetoothPrivate::SocketBackend>> retired;
    QBluetoothSocket::SocketState state = QBluetoothSocket::SocketState::UnconnectedState;
    QBluetoothSocket::SocketError error = QBluetoothSocket::SocketError::NoSocketError;
    QBluetoothAddress peer;
    QIODevice::OpenMode openMode = QIODevice::ReadWrite;
    QBluetooth::SecurityFlags security = QBluetooth::Security::Authorization;
    quint16 peerPort = 0;
    QByteArray rbuf;
    qsizetype rpos = 0;
};

QBluetoothSocket::QBluetoothSocket(QBluetoothServiceInfo::Protocol socketType, QObject *parent)
    : QIODevice(parent), d(std::make_unique<QBluetoothSocketPrivate>(this, socketType)) {}

QBluetoothSocket::QBluetoothSocket(QObject *parent) : QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, parent) {}

QBluetoothSocket::~QBluetoothSocket() {
    if (d->backend)
        d->backend->close();
}

void QBluetoothSocket::connectToService(const QBluetoothServiceInfo &service, OpenMode openMode) {
    if (service.serviceUuid().isNull()) {
        d->fail(SocketError::ServiceNotFoundError, tr("No service UUID."), false);
        return;
    }
    connectToService(service.device().address(), service.serviceUuid(), openMode);
}

void QBluetoothSocket::connectToService(const QBluetoothAddress &address, const QBluetoothUuid &uuid,
                                        OpenMode openMode) {
    if (!d->begin(address, openMode))
        return;
    d->setState(SocketState::ServiceLookupState);
    d->backend->connectToUuid(address, uuid);
}

void QBluetoothSocket::connectToService(const QBluetoothAddress &address, quint16 port, OpenMode openMode) {
    if (port < 1 || port > 30) {
        d->fail(SocketError::OperationError, tr("An RFCOMM channel is a number from 1 to 30."), false);
        return;
    }
    if (!d->begin(address, openMode))
        return;
    d->setState(SocketState::ConnectingState);
    d->backend->connectToPort(address, port);
}

void QBluetoothSocket::disconnectFromService() { close(); }

void QBluetoothSocket::close() {
    if (d->state == SocketState::UnconnectedState) {
        if (openMode() != NotOpen)
            QIODevice::close();
        return;
    }
    if (d->state == SocketState::ConnectedState)
        d->setState(SocketState::ClosingState);
    d->finish();
}

void QBluetoothSocket::abort() { close(); }

qint64 QBluetoothSocket::bytesAvailable() const { return QIODevice::bytesAvailable() + (d->rbuf.size() - d->rpos); }

qint64 QBluetoothSocket::bytesToWrite() const { return d->backend ? d->backend->bytesToWrite() : 0; }

bool QBluetoothSocket::canReadLine() const { return QIODevice::canReadLine() || d->rbuf.indexOf('\n', d->rpos) != -1; }

QString QBluetoothSocket::localName() const { return {}; }

QBluetoothAddress QBluetoothSocket::localAddress() const { return {}; }

quint16 QBluetoothSocket::localPort() const { return 0; }

QString QBluetoothSocket::peerName() const { return {}; }

QBluetoothAddress QBluetoothSocket::peerAddress() const { return d->peer; }

quint16 QBluetoothSocket::peerPort() const { return d->peerPort; }

QBluetoothServiceInfo::Protocol QBluetoothSocket::socketType() const { return d->type; }

QBluetoothSocket::SocketState QBluetoothSocket::state() const { return d->state; }

QBluetoothSocket::SocketError QBluetoothSocket::error() const { return d->error; }

qint64 QBluetoothSocket::readData(char *data, qint64 maxSize) {
    const qint64 available = d->rbuf.size() - d->rpos;
    if (available <= 0)
        return d->state == SocketState::ConnectedState ? 0 : -1;
    const qint64 n = std::min(available, maxSize);
    std::copy(d->rbuf.constData() + d->rpos, d->rbuf.constData() + d->rpos + n, data);
    d->rpos += qsizetype(n);
    if (d->rpos == d->rbuf.size()) {
        d->rbuf.clear();
        d->rpos = 0;
    }
    return n;
}

qint64 QBluetoothSocket::writeData(const char *data, qint64 maxSize) {
    if (d->state != SocketState::ConnectedState || !d->backend) {
        setErrorString(tr("The socket is not connected."));
        return -1;
    }
    d->backend->write(QByteArray(data, qsizetype(maxSize)));
    return maxSize;
}

bool QBluetoothSocket::isSequential() const { return true; }

QString QBluetoothSocket::errorString() const { return QIODevice::errorString(); }

bool QBluetoothSocket::setSocketDescriptor(int socketDescriptor, QBluetoothServiceInfo::Protocol socketType,
                                           SocketState socketState, OpenMode openMode) {
    Q_UNUSED(socketDescriptor)
    Q_UNUSED(socketType)
    Q_UNUSED(socketState)
    Q_UNUSED(openMode)
    return false; // Android sockets have no descriptor
}

int QBluetoothSocket::socketDescriptor() const { return -1; }

void QBluetoothSocket::setPreferredSecurityFlags(QBluetooth::SecurityFlags flags) { d->security = flags; }

QBluetooth::SecurityFlags QBluetoothSocket::preferredSecurityFlags() const { return d->security; }

void QBluetoothSocket::setSocketState(SocketState state) { d->setState(state); }

void QBluetoothSocket::setSocketError(SocketError error) {
    d->error = error;
    emit errorOccurred(error);
}

void QBluetoothSocket::doDeviceDiscovery(const QBluetoothServiceInfo &service, OpenMode openMode) {
    connectToService(service, openMode);
}

#include "moc_qbluetoothsocket.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
