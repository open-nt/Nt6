// MIT License - see LICENSE
#include <QtBluetooth/qbluetoothsocket.h>

#include "qbluetoothnative_p.h"
#include "qbluetoothsdp_p.h"
#include "qbluez_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtimer.h>

#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <vector>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

/*!
    \class QBluetoothSocket
    \inmodule NtBluetooth
    \brief The QBluetoothSocket class is a connection to a classic Bluetooth service, over RFCOMM or L2CAP.
    \since Nt 6.5

    A QBluetoothSocket is a QIODevice: once connected, write() sends bytes to the remote service and readyRead()
    tells when there are bytes to read. RFCOMM sockets carry a stream of bytes, like a serial line; L2CAP sockets
    carry packets, each write() being one packet.

    Connect to a service that service discovery found, or to a channel of a device that you know:

    \code
    auto *socket = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(socket, &QBluetoothSocket::connected, socket, [socket] { socket->write("AT\r"); });
    connect(socket, &QBluetoothSocket::readyRead, socket, [socket] { qDebug() << socket->readAll(); });
    connect(socket, &QBluetoothSocket::errorOccurred, socket, [socket] { qDebug() << socket->errorString(); });
    socket->connectToService(QBluetoothAddress("00:11:22:33:44:55"),
                             QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    \endcode

    Given a service UUID instead of a channel, the socket first asks the remote device for its service records
    (ServiceLookupState) and connects to the channel of the first record that has the UUID. Nothing blocks: the
    socket moves through its states as the event loop of its thread runs, and reports each change with
    stateChanged(), connected(), disconnected() and errorOccurred().

    On Linux the socket is one of the kernel's Bluetooth sockets (\c AF_BLUETOOTH), and the names of the devices come
    from the BlueZ daemon.

    \differences
    On Linux on the kernel's sockets; on Android, RFCOMM in the client role only, through \c android.bluetooth, where
    a failed connection by UUID reports ServiceNotFoundError, data that arrived before the remote device closed the
    connection is dropped, and socketDescriptor() is -1. There is no \c waitFor...() function, as in Qt. preferredSecurityFlags()
    returns what setPreferredSecurityFlags() was given rather than what the kernel reports, and a change takes effect
    at the next connection. A service lookup asks the remote device directly over SDP, without
    QBluetoothServiceDiscoveryAgent and without the device being known to BlueZ; when the lookup itself fails (the
    device cannot be reached, or there is no Bluetooth), the error is NetworkError, and ServiceNotFoundError when the
    device has no matching record. Data that arrived before the remote device closed the connection stays readable
    until close() or the next connection. close() and disconnectFromService() are the same function. A socket whose
    connection attempt is given up while connecting or looking up a service does not emit disconnected(), as it was
    never connected.
    \enddifferences

    \sa QBluetoothServer, QBluetoothServiceInfo, QBluetoothServiceDiscoveryAgent
*/

/*!
    \enum QBluetoothSocket::SocketState

    The state of a socket.

    \value UnconnectedState The socket is not connected.
    \value ServiceLookupState The socket is asking the remote device for the channel of the service to connect to.
    \value ConnectingState The socket is connecting to the remote service.
    \value ConnectedState The socket is connected, and data can be read and written.
    \value BoundState The socket is bound to a local address and port; not used by Nt.
    \value ClosingState The socket is sending the data that is left before it closes.
    \value ListeningState The socket listens for connections; not used by Nt, where QBluetoothServer listens.
*/

/*!
    \enum QBluetoothSocket::SocketError

    What went wrong, as error() reports it.

    \value NoSocketError Nothing.
    \value UnknownSocketError Something that none of the other values describes.
    \value RemoteHostClosedError The remote device closed the connection.
    \value HostNotFoundError The remote device cannot be reached.
    \value ServiceNotFoundError The remote device does not offer the service, or nothing listens on the channel.
    \value NetworkError The connection or the Bluetooth system failed, or there is no Bluetooth at all, as when the
           kernel has no Bluetooth sockets.
    \value UnsupportedProtocolError The socket has no protocol (UnknownProtocol), or the service needs another one.
    \value OperationError The call is not possible in the state that the socket is in, such as writing to a socket
           that is not connected.
    \value MissingPermissionsError The process may not use Bluetooth sockets.
*/

class QBluetoothSocketPrivate {
public:
    QBluetoothSocketPrivate(QBluetoothSocket *socket, QBluetoothServiceInfo::Protocol protocol)
        : q(socket), type(protocol) {}

    QBluetoothSocket *q;
    QBluetoothServiceInfo::Protocol type;
    QBluetoothSocket::SocketState state = QBluetoothSocket::SocketState::UnconnectedState;
    QBluetoothSocket::SocketError error = QBluetoothSocket::SocketError::NoSocketError;
    QBluetooth::SecurityFlags security = QBluetooth::Security::Authorization;
    int fd = -1;
    QSocketNotifier *readNotifier = nullptr;
    QSocketNotifier *writeNotifier = nullptr;
    QByteArray readBuffer;
    qsizetype readPos = 0;
    QList<QByteArray> writeQueue;
    qint64 pendingBytes = 0;
    bool connecting = false; // a non-blocking connect() is on its way
    NtSdp::Client *lookup = nullptr;
    quint64 generation = 0; // of connection attempts, so that a failure reported late does not end a newer one

    void raise(QBluetoothSocket::SocketError e, const QString &text) {
        error = e;
        q->setErrorString(text);
        Q_EMIT q->errorOccurred(e);
    }

    void adopt(int descriptor, bool waitForConnect) {
        fd = descriptor;
        connecting = waitForConnect;
        readNotifier = new QSocketNotifier(fd, QSocketNotifier::Read, q);
        writeNotifier = new QSocketNotifier(fd, QSocketNotifier::Write, q);
        readNotifier->setEnabled(!waitForConnect);
        writeNotifier->setEnabled(waitForConnect);
        QObject::connect(readNotifier, &QSocketNotifier::activated, q, [this] { receive(); });
        QObject::connect(writeNotifier, &QSocketNotifier::activated, q, [this] {
            if (connecting)
                connectFinished();
            else
                send();
        });
    }

    void stopLookup() {
        if (lookup) {
            lookup->disconnect(q);
            lookup->deleteLater();
            lookup = nullptr;
        }
    }

    // Lets go of the descriptor and the data still to be written, without a signal.
    void closeDescriptor() {
        stopLookup();
        for (QSocketNotifier *notifier : {readNotifier, writeNotifier}) {
            if (notifier) {
                notifier->setEnabled(false);
                notifier->disconnect(q);
                notifier->setParent(nullptr); // not deleted with the socket while it may be emitting
                notifier->deleteLater();
            }
        }
        readNotifier = writeNotifier = nullptr;
        if (fd >= 0)
            ::close(fd);
        fd = -1;
        connecting = false;
        writeQueue.clear();
        pendingBytes = 0;
        ++generation;
    }

    // The connection has ended: the descriptor is closed and the socket is unconnected.
    void finishClosing() {
        const bool hadDescriptor = fd >= 0;
        closeDescriptor();
        QPointer<QBluetoothSocket> guard(q);
        if (hadDescriptor)
            Q_EMIT q->readChannelFinished();
        if (guard)
            q->setSocketState(QBluetoothSocket::SocketState::UnconnectedState);
    }

    // A connection attempt failed: reports `e` and goes back to UnconnectedState.
    void fail(QBluetoothSocket::SocketError e, const QString &text) {
        closeDescriptor();
        q->QIODevice::close();
        QPointer<QBluetoothSocket> guard(q);
        raise(e, text);
        if (guard)
            q->setSocketState(QBluetoothSocket::SocketState::UnconnectedState);
    }

    // The same, from the event loop, so that the caller of connectToService() hears about it after the call returns.
    void failLater(QBluetoothSocket::SocketError e, const QString &text) {
        const quint64 attempt = generation;
        QTimer::singleShot(0, q, [this, attempt, e, text] {
            if (attempt == generation)
                fail(e, text);
        });
    }

    static QBluetoothSocket::SocketError errorFor(int code) {
        switch (code) {
        case EACCES:
        case EPERM:
            return QBluetoothSocket::SocketError::MissingPermissionsError;
        case ECONNREFUSED:
            return QBluetoothSocket::SocketError::ServiceNotFoundError;
        case EHOSTDOWN:
        case EHOSTUNREACH:
        case ETIMEDOUT:
            return QBluetoothSocket::SocketError::HostNotFoundError;
        case ECONNRESET:
        case ECONNABORTED:
        case EPIPE:
        case ENOTCONN:
            return QBluetoothSocket::SocketError::RemoteHostClosedError;
        default:
            return QBluetoothSocket::SocketError::NetworkError;
        }
    }

    void startConnect(const QBluetoothAddress &address, quint16 port, QIODevice::OpenMode openMode) {
        closeDescriptor();
        readBuffer.clear();
        readPos = 0;
        error = QBluetoothSocket::SocketError::NoSocketError;
        q->QIODevice::open(openMode);
        q->setSocketState(QBluetoothSocket::SocketState::ConnectingState);
        const int descriptor = NtBluetoothNative::makeSocket(type);
        if (descriptor < 0) {
            const int code = errno;
            failLater(code == EACCES || code == EPERM ? QBluetoothSocket::SocketError::MissingPermissionsError
                                                      : QBluetoothSocket::SocketError::NetworkError,
                      QString::fromUtf8(std::strerror(code)));
            return;
        }
        int code = NtBluetoothNative::setSecurity(descriptor, security);
        if (code == 0)
            code = NtBluetoothNative::connectTo(descriptor, type, address, port);
        if (code != 0 && code != EINPROGRESS) {
            ::close(descriptor);
            failLater(errorFor(code), QString::fromUtf8(std::strerror(code)));
            return;
        }
        // Connected at once or not: the write notifier tells, from the event loop.
        adopt(descriptor, true);
    }

    void connectFinished() {
        writeNotifier->setEnabled(false);
        connecting = false;
        const int code = NtBluetoothNative::connectResult(fd);
        if (code != 0) {
            fail(errorFor(code), QString::fromUtf8(std::strerror(code)));
            return;
        }
        readNotifier->setEnabled(true);
        q->setSocketState(QBluetoothSocket::SocketState::ConnectedState);
        if (fd >= 0 && !writeQueue.isEmpty())
            writeNotifier->setEnabled(true);
    }

    void lookupFinished(const QList<QBluetoothServiceInfo> &services, const QBluetoothUuid &uuid,
                        QIODevice::OpenMode openMode) {
        stopLookup();
        const QBluetoothServiceInfo *chosen = nullptr;
        for (const QBluetoothServiceInfo &service : services) {
            const QBluetoothServiceInfo::Protocol protocol = service.socketProtocol();
            if (protocol == QBluetoothServiceInfo::UnknownProtocol ||
                (type != QBluetoothServiceInfo::UnknownProtocol && protocol != type))
                continue;
            const int port = protocol == QBluetoothServiceInfo::RfcommProtocol ? service.serverChannel()
                                                                               : service.protocolServiceMultiplexer();
            if (port <= 0)
                continue;
            const bool exact = service.serviceUuid() == uuid || service.serviceClassUuids().contains(uuid);
            if (!chosen || exact)
                chosen = &service;
            if (exact)
                break;
        }
        if (!chosen) {
            fail(QBluetoothSocket::SocketError::ServiceNotFoundError,
                 QStringLiteral("The remote device does not offer the service"));
            return;
        }
        type = chosen->socketProtocol();
        const int port = type == QBluetoothServiceInfo::RfcommProtocol ? chosen->serverChannel()
                                                                       : chosen->protocolServiceMultiplexer();
        startConnect(chosen->device().address(), static_cast<quint16>(port), openMode);
    }

    void receive() {
        if (fd < 0)
            return;
        bool got = false;
        int closedBy = -1; // 0 for an orderly close, else the errno
        std::vector<char> chunk(65536);
        for (;;) {
            const ssize_t n = ::recv(fd, chunk.data(), chunk.size(), 0);
            if (n > 0) {
                readBuffer.append(chunk.data(), n);
                got = true;
                continue;
            }
            if (n == 0) {
                closedBy = 0;
                break;
            }
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                closedBy = errno;
            break;
        }
        QPointer<QBluetoothSocket> guard(q); // a slot may delete the socket
        if (got) {
            Q_EMIT q->readyRead();
            if (guard)
                Q_EMIT q->channelReadyRead(0);
        }
        if (closedBy < 0 || !guard || fd < 0)
            return;
        if (closedBy == 0)
            raise(QBluetoothSocket::SocketError::RemoteHostClosedError,
                  QStringLiteral("The remote device closed the connection"));
        else
            raise(errorFor(closedBy), QString::fromUtf8(std::strerror(closedBy)));
        if (guard)
            finishClosing();
    }

    void send() {
        if (fd < 0)
            return;
        qint64 sent = 0;
        while (!writeQueue.isEmpty()) {
            QByteArray &head = writeQueue.first();
            const ssize_t n = ::send(fd, head.constData(), static_cast<std::size_t>(head.size()), MSG_NOSIGNAL);
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    break;
                const int code = errno;
                QPointer<QBluetoothSocket> guard(q);
                raise(errorFor(code), QString::fromUtf8(std::strerror(code)));
                if (guard)
                    finishClosing();
                return;
            }
            sent += n;
            if (n < head.size()) { // a stream that is full: the rest goes when there is room
                head.remove(0, n);
                break;
            }
            writeQueue.removeFirst();
        }
        pendingBytes -= sent;
        if (writeNotifier)
            writeNotifier->setEnabled(!writeQueue.isEmpty());
        QPointer<QBluetoothSocket> guard(q);
        if (sent > 0) {
            Q_EMIT q->bytesWritten(sent);
            if (guard)
                Q_EMIT q->channelBytesWritten(0, sent);
        }
        if (guard && state == QBluetoothSocket::SocketState::ClosingState && writeQueue.isEmpty())
            finishClosing();
    }

    QBluetoothAddress endAddress(bool peer, quint16 *port) const {
        QBluetoothAddress address;
        quint16 number = 0;
        if (fd >= 0 && !connecting)
            NtBluetoothNative::socketAddress(fd, peer, &address, &number);
        if (port)
            *port = number;
        return address;
    }
};

/*!
    Constructs a socket for the protocol \a socketType, with the given \a parent.
*/
QBluetoothSocket::QBluetoothSocket(QBluetoothServiceInfo::Protocol socketType, QObject *parent)
    : QIODevice(parent), d(std::make_unique<QBluetoothSocketPrivate>(this, socketType)) {}

/*!
    Constructs a socket with the given \a parent, without a protocol: socketType() is
    QBluetoothServiceInfo::UnknownProtocol until connectToService() takes the protocol of a service.
*/
QBluetoothSocket::QBluetoothSocket(QObject *parent)
    : QIODevice(parent), d(std::make_unique<QBluetoothSocketPrivate>(this, QBluetoothServiceInfo::UnknownProtocol)) {}

/*!
    Destroys the socket. The connection is closed at once, without signals; data not yet sent is lost.
*/
QBluetoothSocket::~QBluetoothSocket() { d->closeDescriptor(); }

/*!
    Closes the connection at once and resets the socket. Unlike close(), data that is still to be written is
    discarded.

    \sa close(), disconnectFromService()
*/
void QBluetoothSocket::abort() {
    d->writeQueue.clear();
    d->pendingBytes = 0;
    close();
}

/*!
    \reimp

    Closes the socket. Data that is still to be written is sent first, in ClosingState; then the socket is
    UnconnectedState and disconnected() is emitted. The device is closed for reading and writing at once, and data
    that was not read is discarded. A lookup or connection attempt that is on its way is given up.

    \sa abort(), disconnectFromService()
*/
void QBluetoothSocket::close() {
    QIODevice::close();
    d->readBuffer.clear();
    d->readPos = 0;
    switch (d->state) {
    case SocketState::UnconnectedState:
        return;
    case SocketState::ConnectedState:
        if (!d->writeQueue.isEmpty()) {
            setSocketState(SocketState::ClosingState);
            d->writeNotifier->setEnabled(true);
            return;
        }
        d->finishClosing();
        return;
    case SocketState::ClosingState:
        return; // finishing already
    default:
        d->closeDescriptor();
        setSocketState(SocketState::UnconnectedState);
        return;
    }
}

/*!
    \reimp

    Returns \c true: a socket is a stream of bytes, not a file that can be sought in.
*/
bool QBluetoothSocket::isSequential() const { return true; }

/*!
    \reimp

    Returns the number of bytes that have arrived and can be read.
*/
qint64 QBluetoothSocket::bytesAvailable() const {
    return QIODevice::bytesAvailable() + (d->readBuffer.size() - d->readPos);
}

/*!
    \reimp

    Returns the number of bytes that are written and not yet sent.
*/
qint64 QBluetoothSocket::bytesToWrite() const { return d->pendingBytes; }

/*!
    \reimp

    Returns \c true if a whole line, up to a newline, can be read.
*/
bool QBluetoothSocket::canReadLine() const {
    return QIODevice::canReadLine() || d->readBuffer.indexOf('\n', d->readPos) != -1;
}

/*!
    Connects to the service \a service and opens the socket with \a openMode.

    The service says how to connect: socketProtocol() gives the protocol, serverChannel() or
    protocolServiceMultiplexer() the RFCOMM channel or the L2CAP PSM, and device() the remote device. A socket made
    without a protocol takes that of the service. If the record has no channel or PSM but has a service UUID (or
    service class UUIDs), the socket looks the service up on the remote device first, as connectToService() with a
    UUID does.

    The socket goes to ConnectingState (or ServiceLookupState), and to ConnectedState with connected() once the
    remote service has taken the connection; errorOccurred() reports a failure, and the socket is then
    UnconnectedState. Most devices must be paired before they take a connection.

    If the socket is not UnconnectedState, OperationError is reported and nothing changes. If its protocol is not
    that of the service, UnsupportedProtocolError is reported.

    \sa disconnectFromService(), state()
*/
void QBluetoothSocket::connectToService(const QBluetoothServiceInfo &service, OpenMode openMode) {
    if (d->state != SocketState::UnconnectedState) {
        d->raise(SocketError::OperationError, QStringLiteral("Trying to connect while a connection is in progress"));
        return;
    }
    const QBluetoothServiceInfo::Protocol protocol = service.socketProtocol();
    if (d->type != QBluetoothServiceInfo::UnknownProtocol && protocol != QBluetoothServiceInfo::UnknownProtocol &&
        protocol != d->type) {
        d->raise(SocketError::UnsupportedProtocolError,
                 QStringLiteral("The protocol of the socket is not that of the service"));
        return;
    }
    int port = -1;
    if (protocol == QBluetoothServiceInfo::RfcommProtocol)
        port = service.serverChannel();
    else if (protocol == QBluetoothServiceInfo::L2capProtocol)
        port = service.protocolServiceMultiplexer();
    if (protocol != QBluetoothServiceInfo::UnknownProtocol)
        d->type = protocol;
    if (port > 0) {
        d->startConnect(service.device().address(), static_cast<quint16>(port), openMode);
        return;
    }
    if (service.serviceUuid().isNull() && service.serviceClassUuids().isEmpty()) {
        d->raise(SocketError::ServiceNotFoundError,
                 QStringLiteral("The service has neither a channel nor a UUID to look it up with"));
        return;
    }
    doDeviceDiscovery(service, openMode);
}

/*!
    \overload

    Connects to the service with the UUID \a uuid on the device \a address, and opens the socket with \a openMode.
    The socket asks the device for its service records first (ServiceLookupState) and connects to the channel of the
    first record that has the UUID and the protocol of the socket (any protocol, for a socket made without one).
    ServiceNotFoundError is reported if the device has no such record.
*/
void QBluetoothSocket::connectToService(const QBluetoothAddress &address, const QBluetoothUuid &uuid,
                                        OpenMode openMode) {
    if (d->state != SocketState::UnconnectedState) {
        d->raise(SocketError::OperationError, QStringLiteral("Trying to connect while a connection is in progress"));
        return;
    }
    QBluetoothServiceInfo service;
    service.setDevice(QBluetoothDeviceInfo(address, QString(), 0));
    service.setServiceUuid(uuid);
    doDeviceDiscovery(service, openMode);
}

/*!
    \overload

    Connects to \a port of the device \a address, and opens the socket with \a openMode: an RFCOMM channel, from 1
    to 30, or an L2CAP PSM. The socket must have a protocol; UnsupportedProtocolError is reported for one made
    without.
*/
void QBluetoothSocket::connectToService(const QBluetoothAddress &address, quint16 port, OpenMode openMode) {
    if (d->state != SocketState::UnconnectedState) {
        d->raise(SocketError::OperationError, QStringLiteral("Trying to connect while a connection is in progress"));
        return;
    }
    if (d->type == QBluetoothServiceInfo::UnknownProtocol) {
        d->raise(SocketError::UnsupportedProtocolError, QStringLiteral("The socket has no protocol"));
        return;
    }
    d->startConnect(address, port, openMode);
}

/*!
    Closes the socket, as close() does: data that is still to be written is sent first (ClosingState), then the
    socket is UnconnectedState and disconnected() is emitted.

    \sa abort(), close()
*/
void QBluetoothSocket::disconnectFromService() { close(); }

/*!
    Returns the name of the local Bluetooth adapter that the socket is connected through, its alias in BlueZ, or an
    empty string if the socket is not a connected Bluetooth socket or BlueZ does not know the adapter.

    \sa localAddress(), peerName()
*/
QString QBluetoothSocket::localName() const {
    const QBluetoothAddress local = localAddress();
    if (local.isNull())
        return QString();
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QString adapter = manager->adapterPath(local);
    if (adapter.isEmpty())
        return QString();
    return manager->property(adapter, NtBluez::adapterInterface, "Alias").toString();
}

/*!
    Returns the address of the local Bluetooth adapter that the socket is connected through, or a null address if it
    is not a connected Bluetooth socket.

    \sa localPort(), peerAddress()
*/
QBluetoothAddress QBluetoothSocket::localAddress() const { return d->endAddress(false, nullptr); }

/*!
    Returns the local RFCOMM channel or L2CAP PSM of the connection, or 0 if the socket is not a connected Bluetooth
    socket.

    \sa localAddress(), peerPort()
*/
quint16 QBluetoothSocket::localPort() const {
    quint16 port = 0;
    d->endAddress(false, &port);
    return port;
}

/*!
    Returns the name of the remote device, its alias in BlueZ (the name it gives itself, unless the user renamed
    it), or an empty string if the socket is not connected or BlueZ does not know the device.

    \sa peerAddress(), localName()
*/
QString QBluetoothSocket::peerName() const {
    const QBluetoothAddress peer = peerAddress();
    if (peer.isNull())
        return QString();
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QString adapter = manager->adapterPath(localAddress());
    if (adapter.isEmpty())
        return QString();
    const QString device = manager->devicePath(adapter, peer);
    if (device.isEmpty())
        return QString();
    const QString alias = manager->property(device, NtBluez::deviceInterface, "Alias").toString();
    return alias.isEmpty() ? manager->property(device, NtBluez::deviceInterface, "Name").toString() : alias;
}

/*!
    Returns the address of the remote device, or a null address if the socket is not a connected Bluetooth socket.

    \sa peerPort(), localAddress()
*/
QBluetoothAddress QBluetoothSocket::peerAddress() const { return d->endAddress(true, nullptr); }

/*!
    Returns the RFCOMM channel or L2CAP PSM of the remote service, or 0 if the socket is not a connected Bluetooth
    socket.

    \sa peerAddress(), localPort()
*/
quint16 QBluetoothSocket::peerPort() const {
    quint16 port = 0;
    d->endAddress(true, &port);
    return port;
}

/*!
    Makes the socket use the native socket \a socketDescriptor, a connected stream (RFCOMM) or sequential packet
    (L2CAP) socket, with the protocol \a socketType, in the state \a socketState, opened with \a openMode. The
    socket owns the descriptor from then on, and makes it non-blocking. A descriptor that the socket had before is
    closed, without signals.

    Returns \c false, and changes nothing, if the descriptor is not a stream or sequential packet socket or
    \a socketType is UnknownProtocol.

    QBluetoothServer uses it for the connections that it accepts.

    \sa socketDescriptor()
*/
bool QBluetoothSocket::setSocketDescriptor(int socketDescriptor, QBluetoothServiceInfo::Protocol socketType,
                                           SocketState socketState, OpenMode openMode) {
    if (socketDescriptor < 0 || socketType == QBluetoothServiceInfo::UnknownProtocol)
        return false;
    int kind = 0;
    socklen_t length = sizeof kind;
    if (::getsockopt(socketDescriptor, SOL_SOCKET, SO_TYPE, &kind, &length) != 0 ||
        (kind != SOCK_STREAM && kind != SOCK_SEQPACKET))
        return false;
    if (!NtBluetoothNative::makeNonBlocking(socketDescriptor))
        return false;
    d->closeDescriptor();
    d->readBuffer.clear();
    d->readPos = 0;
    d->type = socketType;
    d->error = SocketError::NoSocketError;
    d->adopt(socketDescriptor, socketState == SocketState::ConnectingState);
    QIODevice::open(openMode);
    setSocketState(socketState);
    return true;
}

/*!
    Returns the native socket descriptor, or -1 if the socket has none.

    \sa setSocketDescriptor()
*/
int QBluetoothSocket::socketDescriptor() const { return d->fd; }

/*!
    Returns the protocol of the socket.
*/
QBluetoothServiceInfo::Protocol QBluetoothSocket::socketType() const { return d->type; }

/*!
    Returns the state of the socket.

    \sa stateChanged()
*/
QBluetoothSocket::SocketState QBluetoothSocket::state() const { return d->state; }

/*!
    Returns the last error.

    \sa errorString(), errorOccurred()
*/
QBluetoothSocket::SocketError QBluetoothSocket::error() const { return d->error; }

/*!
    Returns a description of the last error for people to read.

    \sa error()
*/
QString QBluetoothSocket::errorString() const { return QIODevice::errorString(); }

/*!
    Sets the security that the next connection asks for to \a flags. The kernel knows levels rather than flags:
    \c Secure asks for the high level (an encrypted link with keys that are protected against a man in the middle),
    \c Authentication and \c Encryption for the medium level (an encrypted link), and \c Authorization and
    \c NoSecurity for the low level, which is the default; authorization is a matter of the BlueZ agent, not of the
    link.

    The default is QBluetooth::Security::Authorization. A connection that is made already keeps its level.

    \sa preferredSecurityFlags()
*/
void QBluetoothSocket::setPreferredSecurityFlags(QBluetooth::SecurityFlags flags) { d->security = flags; }

/*!
    Returns the security that the socket asks for, as setPreferredSecurityFlags() set it.

    \sa setPreferredSecurityFlags()
*/
QBluetooth::SecurityFlags QBluetoothSocket::preferredSecurityFlags() const { return d->security; }

/*!
    \fn void QBluetoothSocket::connected()

    This signal is emitted when the socket is connected, in ConnectedState.

    \sa connectToService(), disconnected()
*/

/*!
    \fn void QBluetoothSocket::disconnected()

    This signal is emitted when a connection has ended, by close(), abort() or the remote device, and the socket is
    UnconnectedState.

    \sa connected()
*/

/*!
    \fn void QBluetoothSocket::errorOccurred(QBluetoothSocket::SocketError error)

    This signal is emitted when an error occurred, \a error, which error() returns too.

    \sa errorString()
*/

/*!
    \fn void QBluetoothSocket::stateChanged(QBluetoothSocket::SocketState state)

    This signal is emitted when the socket changes to the state \a state.

    \sa state()
*/

/*!
    \reimp

    Reads up to \a maxSize bytes of what has arrived into \a data, and returns their number: 0 if nothing is there,
    -1 once the socket is unconnected and everything has been read.
*/
qint64 QBluetoothSocket::readData(char *data, qint64 maxSize) {
    const qint64 n = qMin(maxSize, static_cast<qint64>(d->readBuffer.size() - d->readPos));
    if (n > 0) {
        std::memcpy(data, d->readBuffer.constData() + d->readPos, static_cast<std::size_t>(n));
        d->readPos += n;
        if (d->readPos == d->readBuffer.size()) {
            d->readBuffer.clear();
            d->readPos = 0;
        }
        return n;
    }
    return d->state == SocketState::UnconnectedState ? -1 : 0;
}

/*!
    \reimp

    Queues the \a maxSize bytes at \a data to be sent and returns their number; they go out as the event loop runs,
    and bytesWritten() tells when. On an L2CAP socket each call is one packet. Returns -1, and reports
    OperationError, if the socket is not connected.
*/
qint64 QBluetoothSocket::writeData(const char *data, qint64 maxSize) {
    if (d->state != SocketState::ConnectedState || d->fd < 0) {
        d->raise(SocketError::OperationError, QStringLiteral("Cannot write while not connected"));
        return -1;
    }
    if (maxSize <= 0)
        return 0;
    d->writeQueue.append(QByteArray(data, maxSize));
    d->pendingBytes += maxSize;
    if (!d->connecting)
        d->writeNotifier->setEnabled(true);
    return maxSize;
}

/*!
    Sets the state of the socket to \a state, and emits stateChanged() if it changed. Entering ConnectedState emits
    connected() too, and going from ConnectedState or ClosingState to UnconnectedState emits disconnected().

    \sa state()
*/
void QBluetoothSocket::setSocketState(SocketState state) {
    const SocketState old = d->state;
    if (old == state)
        return;
    d->state = state;
    QPointer<QBluetoothSocket> guard(this);
    Q_EMIT stateChanged(state);
    if (!guard)
        return;
    if (state == SocketState::ConnectedState)
        Q_EMIT connected();
    else if (state == SocketState::UnconnectedState &&
             (old == SocketState::ConnectedState || old == SocketState::ClosingState))
        Q_EMIT disconnected();
}

/*!
    Sets the error of the socket to \a error, with a description of it in errorString(), and emits errorOccurred().

    \sa error()
*/
void QBluetoothSocket::setSocketError(SocketError error) {
    QString text;
    switch (error) {
    case SocketError::NoSocketError:
        text = QString();
        break;
    case SocketError::RemoteHostClosedError:
        text = QStringLiteral("The remote device closed the connection");
        break;
    case SocketError::HostNotFoundError:
        text = QStringLiteral("The remote device cannot be reached");
        break;
    case SocketError::ServiceNotFoundError:
        text = QStringLiteral("The service cannot be found");
        break;
    case SocketError::NetworkError:
        text = QStringLiteral("Bluetooth network error");
        break;
    case SocketError::UnsupportedProtocolError:
        text = QStringLiteral("The protocol is not supported");
        break;
    case SocketError::OperationError:
        text = QStringLiteral("The operation is not possible in this state");
        break;
    case SocketError::MissingPermissionsError:
        text = QStringLiteral("Missing permissions for Bluetooth");
        break;
    default:
        text = QStringLiteral("Unknown error");
        break;
    }
    d->raise(error, text);
}

/*!
    Looks the service \a service up on its device, by its service UUID (or, without one, its first service class
    UUID), and connects to the channel of the record found, opening the socket with \a openMode. The socket is
    ServiceLookupState meanwhile. connectToService() calls it for a service without a channel or PSM.

    \sa connectToService()
*/
void QBluetoothSocket::doDeviceDiscovery(const QBluetoothServiceInfo &service, OpenMode openMode) {
    QBluetoothUuid uuid = service.serviceUuid();
    if (uuid.isNull() && !service.serviceClassUuids().isEmpty())
        uuid = service.serviceClassUuids().constFirst();
    d->closeDescriptor();
    d->readBuffer.clear();
    d->readPos = 0;
    d->error = SocketError::NoSocketError;
    setSocketState(SocketState::ServiceLookupState);
    if (uuid.isNull()) {
        d->failLater(SocketError::ServiceNotFoundError, QStringLiteral("The service has no UUID to look it up with"));
        return;
    }
    d->lookup = new NtSdp::Client(QBluetoothAddress(), service.device(), this);
    connect(d->lookup, &NtSdp::Client::finished, this,
            [this, uuid, openMode](const QList<QBluetoothServiceInfo> &services) {
                d->lookupFinished(services, uuid, openMode);
            });
    connect(d->lookup, &NtSdp::Client::failed, this, [this](const QString &text) {
        d->stopLookup();
        d->fail(SocketError::NetworkError, QStringLiteral("Cannot look the service up: %1").arg(text));
    });
    d->lookup->start({uuid});
}

#include "moc_qbluetoothsocket.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
