// MIT License - see LICENSE
#include "qbluetoothsocket.h"

#include <QtCore/qtimer.h>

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
    quint16 peerPort = 0;
    QByteArray rbuf;
    qsizetype rpos = 0;
};

/*!
    \class QBluetoothSocket
    \inmodule NtBluetooth
    \since 6.5
    \brief The QBluetoothSocket class is a stream to a Bluetooth Classic RFCOMM service.

    connectToService() connects to a service on a paired device, by its UUID (the channel is looked up) or by
    its RFCOMM channel. Once connected() is emitted the socket is a sequential QIODevice: write() sends, and
    readyRead() says that read() has data:

    \code
    auto *socket = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(socket, &QBluetoothSocket::connected, socket, [socket] { socket->write("ATZ\r"); });
    connect(socket, &QBluetoothSocket::readyRead, socket, [socket] { qDebug() << socket->readAll(); });
    connect(socket, &QBluetoothSocket::errorOccurred, socket,
            [socket](QBluetoothSocket::SocketError) { qWarning() << socket->errorString(); });
    socket->connectToService(address, QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    \endcode

    The device must be paired in the system's Bluetooth settings first; Nt never turns Bluetooth on or pairs.

    \differences
    Only RFCOMM in the client role. On Linux a connection by UUID asks BlueZ to look up the channel and connect
    (an external profile through ProfileManager1, so BlueZ must run and allow it); a connection by channel opens
    an RFCOMM socket directly. On Android, android.bluetooth through org.nt.NtActivity, which needs the
    "Nearby devices" permission (QBluetoothPermission); a connection by channel uses the hidden
    createRfcommSocket() of BluetoothDevice and may fail on some phones. localName(), localAddress() and
    localPort() are not known, and peerName() is empty. setPreferredSecurityFlags() and setSocketDescriptor()
    are missing.
    \enddifferences
*/

/*!
    \enum QBluetoothSocket::SocketState
    Where the socket is.
    \value UnconnectedState Not connected.
    \value ServiceLookupState The channel of the service is being looked up.
    \value ConnectingState Connecting.
    \value ConnectedState Connected.
    \value BoundState Bound (not used).
    \value ClosingState Closing.
    \value ListeningState Listening (not used).
*/

/*!
    \enum QBluetoothSocket::SocketError
    Why the socket failed.
    \value NoSocketError No error.
    \value UnknownSocketError Another error.
    \value RemoteHostClosedError The remote device closed the connection.
    \value HostNotFoundError The device could not be reached.
    \value ServiceNotFoundError The device does not offer the service.
    \value NetworkError The connection failed or was lost.
    \value UnsupportedProtocolError The protocol is not supported, or there is no Bluetooth here.
    \value OperationError The operation is not possible in this state.
    \value MissingPermissionsError The application may not use Bluetooth.
*/

/*!
    Constructs a socket of \a socketType with \a parent. Only RfcommProtocol can connect.
*/
QBluetoothSocket::QBluetoothSocket(QBluetoothServiceInfo::Protocol socketType, QObject *parent)
    : QIODevice(parent), d(std::make_unique<QBluetoothSocketPrivate>(this, socketType)) {}

/*!
    Constructs an RFCOMM socket with \a parent.
*/
QBluetoothSocket::QBluetoothSocket(QObject *parent) : QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, parent) {}

/*!
    Destroys the socket, closing its connection without signals.
*/
QBluetoothSocket::~QBluetoothSocket() {
    if (d->backend)
        d->backend->close();
}

/*!
    Connects to \a service with \a openMode: its device, by the UUID of the service.
*/
void QBluetoothSocket::connectToService(const QBluetoothServiceInfo &service, OpenMode openMode) {
    if (service.serviceUuid().isNull()) {
        d->fail(SocketError::ServiceNotFoundError, tr("No service UUID."), false);
        return;
    }
    connectToService(service.device().address(), service.serviceUuid(), openMode);
}

/*!
    Connects with \a openMode to the service with \a uuid on the device at \a address, looking up its channel.
*/
void QBluetoothSocket::connectToService(const QBluetoothAddress &address, const QBluetoothUuid &uuid,
                                        OpenMode openMode) {
    if (!d->begin(address, openMode))
        return;
    d->setState(SocketState::ServiceLookupState);
    d->backend->connectToUuid(address, uuid);
}

/*!
    Connects with \a openMode to RFCOMM channel \a port (1 to 30) of the device at \a address.
*/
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

/*!
    Closes the connection; disconnected() follows if it was connected.
*/
void QBluetoothSocket::disconnectFromService() { close(); }

/*!
    Closes the connection; disconnected() follows if it was connected.
*/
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

/*!
    Closes the connection at once, dropping data that was not sent.
*/
void QBluetoothSocket::abort() { close(); }

/*!
    \reimp
*/
qint64 QBluetoothSocket::bytesAvailable() const { return QIODevice::bytesAvailable() + (d->rbuf.size() - d->rpos); }

/*!
    \reimp
*/
qint64 QBluetoothSocket::bytesToWrite() const { return d->backend ? d->backend->bytesToWrite() : 0; }

/*!
    \reimp
*/
bool QBluetoothSocket::canReadLine() const { return QIODevice::canReadLine() || d->rbuf.indexOf('\n', d->rpos) != -1; }

/*!
    Returns an empty string: the local adapter's name is not known.
*/
QString QBluetoothSocket::localName() const { return {}; }

/*!
    Returns a null address: the local adapter's address is not known.
*/
QBluetoothAddress QBluetoothSocket::localAddress() const { return {}; }

/*!
    Returns 0.
*/
quint16 QBluetoothSocket::localPort() const { return 0; }

/*!
    Returns an empty string.
*/
QString QBluetoothSocket::peerName() const { return {}; }

/*!
    Returns the address of the device connected to, or being connected to.
*/
QBluetoothAddress QBluetoothSocket::peerAddress() const { return d->peer; }

/*!
    Returns the RFCOMM channel of the connection, or 0 when it is not known.
*/
quint16 QBluetoothSocket::peerPort() const { return d->peerPort; }

/*!
    Returns the protocol of the socket.
*/
QBluetoothServiceInfo::Protocol QBluetoothSocket::socketType() const { return d->type; }

/*!
    Returns the state of the socket.
*/
QBluetoothSocket::SocketState QBluetoothSocket::state() const { return d->state; }

/*!
    Returns the last error.
*/
QBluetoothSocket::SocketError QBluetoothSocket::error() const { return d->error; }

/*!
    \reimp
*/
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

/*!
    \reimp
*/
qint64 QBluetoothSocket::writeData(const char *data, qint64 maxSize) {
    if (d->state != SocketState::ConnectedState || !d->backend) {
        setErrorString(tr("The socket is not connected."));
        return -1;
    }
    d->backend->write(QByteArray(data, qsizetype(maxSize)));
    return maxSize;
}

/*!
    \fn void QBluetoothSocket::connected()
    Emitted when the connection is made.
*/

/*!
    \fn void QBluetoothSocket::disconnected()
    Emitted when a connection ends.
*/

/*!
    \fn void QBluetoothSocket::errorOccurred(QBluetoothSocket::SocketError error)
    Emitted when the socket fails with \a error; errorString() says more.
*/

/*!
    \fn void QBluetoothSocket::stateChanged(QBluetoothSocket::SocketState state)
    Emitted when the socket moves to \a state.
*/

#include "moc_qbluetoothsocket.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
