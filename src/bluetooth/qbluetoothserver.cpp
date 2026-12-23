// MIT License - see LICENSE
#include <QtBluetooth/qbluetoothserver.h>
#include <QtBluetooth/qbluetoothsocket.h>

#include "qbluetoothnative_p.h"
#include "qbluez_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qpointer.h>
#include <QtCore/qsocketnotifier.h>

#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>

/*!
    \class QBluetoothServer
    \inmodule NtBluetooth
    \brief The QBluetoothServer class takes connections from other Bluetooth devices, over RFCOMM or L2CAP.
    \since Nt 6.5

    A server listens on an RFCOMM channel or an L2CAP PSM of a local adapter. Each connection that a remote device
    makes is a QBluetoothSocket, which nextPendingConnection() hands over after newConnection():

    \code
    auto *server = new QBluetoothServer(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(server, &QBluetoothServer::newConnection, server, [server] {
        while (QBluetoothSocket *socket = server->nextPendingConnection())
            socket->write("hello\n");
    });
    const QBluetoothUuid uuid(QStringLiteral("e8e10f95-1a70-4b27-9ccf-02010264e9c8"));
    QBluetoothServiceInfo service = server->listen(uuid, QStringLiteral("Chat"));
    \endcode

    Other devices find the server by its service record. listen() with a UUID makes and registers the record of a
    serial port service; with an address and a port, the record is yours to make and register with
    QBluetoothServiceInfo::registerService().

    \differences
    Linux only, on the kernel's sockets. The sockets of the pending connections have no parent: delete those that
    you take with nextPendingConnection(); the server deletes the others when it is closed or destroyed. Once
    maxPendingConnections() connections wait, the server stops taking more until one is taken, and further devices
    wait in the kernel's backlog. listen() with a UUID registers the record with BlueZ for every adapter.
    \enddifferences

    \sa QBluetoothSocket, QBluetoothServiceInfo
*/

/*!
    \enum QBluetoothServer::Error

    What went wrong, as error() reports it.

    \value NoError Nothing.
    \value UnknownError Something that none of the other values describes.
    \value PoweredOffError The Bluetooth adapter is powered off.
    \value InputOutputError The socket cannot be bound or cannot listen, as when the channel or PSM is taken, or a
           connection cannot be accepted.
    \value ServiceAlreadyRegisteredError The service is registered already.
    \value UnsupportedProtocolError The server has no protocol (UnknownProtocol), or the system has no sockets for it,
           as when the kernel has no Bluetooth.
    \value MissingPermissionsError The process may not use Bluetooth sockets.
*/

class QBluetoothServerPrivate {
public:
    QBluetoothServerPrivate(QBluetoothServer *server, QBluetoothServiceInfo::Protocol protocol)
        : q(server), type(protocol) {}

    QBluetoothServer *q;
    QBluetoothServiceInfo::Protocol type;
    QBluetoothServer::Error error = QBluetoothServer::NoError;
    QBluetooth::SecurityFlags security = QBluetooth::Security::Authorization;
    int maxPending = 1;
    int fd = -1;
    QSocketNotifier *notifier = nullptr;
    QList<QBluetoothSocket *> pending;

    void raise(QBluetoothServer::Error e) {
        error = e;
        Q_EMIT q->errorOccurred(e);
    }

    static QBluetoothServer::Error errorFor(int code) {
        switch (code) {
        case EACCES:
        case EPERM:
            return QBluetoothServer::MissingPermissionsError;
        case EAFNOSUPPORT:
        case EPROTONOSUPPORT:
        case ESOCKTNOSUPPORT:
            return QBluetoothServer::UnsupportedProtocolError;
        default:
            return QBluetoothServer::InputOutputError;
        }
    }

    void updateNotifier() {
        if (notifier)
            notifier->setEnabled(pending.size() < maxPending);
    }

    void acceptPending() {
        QPointer<QBluetoothServer> guard(q); // a slot may delete the server
        while (guard && fd >= 0 && pending.size() < maxPending) {
#if defined(SOCK_NONBLOCK) && defined(SOCK_CLOEXEC)
            const int client = ::accept4(fd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
#else
            const int client = ::accept(fd, nullptr, nullptr);
#endif
            if (client < 0) {
                if (errno == EINTR)
                    continue;
                if (errno != EAGAIN && errno != EWOULDBLOCK && errno != ECONNABORTED)
                    raise(QBluetoothServer::InputOutputError);
                break;
            }
            auto *socket = new QBluetoothSocket(type);
            if (!socket->setSocketDescriptor(client, type)) {
                ::close(client);
                delete socket;
                continue;
            }
            pending.append(socket);
            Q_EMIT q->newConnection();
        }
        if (guard)
            updateNotifier();
    }

    void closeSocket() {
        if (notifier) {
            notifier->setEnabled(false);
            notifier->disconnect(q);
            notifier->setParent(nullptr); // not deleted with the server while it may be emitting
            notifier->deleteLater();
            notifier = nullptr;
        }
        if (fd >= 0)
            ::close(fd);
        fd = -1;
    }
};

/*!
    Constructs a server for the protocol \a serverType, with the given \a parent. It does not listen yet.
*/
QBluetoothServer::QBluetoothServer(QBluetoothServiceInfo::Protocol serverType, QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothServerPrivate>(this, serverType)) {}

/*!
    Destroys the server. It stops listening, and the pending connections that were not taken are closed.
*/
QBluetoothServer::~QBluetoothServer() {
    d->closeSocket();
    qDeleteAll(d->pending);
    d->pending.clear();
}

/*!
    Stops listening, and closes the pending connections that were not taken. A service record that was registered
    stays registered until QBluetoothServiceInfo::unregisterService().

    \sa listen()
*/
void QBluetoothServer::close() {
    d->closeSocket();
    qDeleteAll(d->pending);
    d->pending.clear();
}

/*!
    Listens for connections on \a port of the local adapter \a address, or of every adapter for a null address.
    Returns \c true if the server listens; otherwise reports the error with errorOccurred() and returns \c false.

    \a port is an RFCOMM channel, from 1 to 30, or an L2CAP PSM. For port 0 a free one is taken: the first free RFCOMM
    channel, or a dynamic PSM that the kernel chooses. serverPort() tells which.

    A server that listens already is not changed, and \c false is returned.

    \sa serverPort(), close(), isListening()
*/
bool QBluetoothServer::listen(const QBluetoothAddress &address, quint16 port) {
    if (d->fd >= 0) {
        qWarning("QBluetoothServer::listen: the server listens already");
        return false;
    }
    if (d->type == QBluetoothServiceInfo::UnknownProtocol) {
        d->raise(UnsupportedProtocolError);
        return false;
    }
    const int fd = NtBluetoothNative::makeSocket(d->type);
    if (fd < 0) {
        d->raise(QBluetoothServerPrivate::errorFor(errno));
        return false;
    }
    // An adapter that BlueZ knows and that is powered off takes no connections.
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    if (manager->isAvailable()) {
        const QString adapter = manager->adapterPath(address);
        if (!adapter.isEmpty() && !manager->property(adapter, NtBluez::adapterInterface, "Powered").toBool()) {
            ::close(fd);
            d->raise(PoweredOffError);
            return false;
        }
    }
    int code = NtBluetoothNative::setSecurity(fd, d->security);
    if (code == 0) {
        if (d->type == QBluetoothServiceInfo::RfcommProtocol && port == 0) {
            code = EADDRINUSE;
            for (quint16 channel = 1; channel <= NtBluetoothNative::rfcommChannelMax && code == EADDRINUSE; ++channel)
                code = NtBluetoothNative::bindTo(fd, d->type, address, channel);
        } else {
            code = NtBluetoothNative::bindTo(fd, d->type, address, port);
        }
    }
    if (code == 0 && ::listen(fd, qMax(d->maxPending, 1)) != 0)
        code = errno;
    if (code != 0) {
        ::close(fd);
        d->raise(QBluetoothServerPrivate::errorFor(code));
        return false;
    }
    d->fd = fd;
    d->error = NoError;
    d->notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(d->notifier, &QSocketNotifier::activated, this, [this] { d->acceptPending(); });
    d->updateNotifier();
    return true;
}

/*!
    \overload

    Listens on a free channel or PSM of the default adapter and registers a service record for it, with the service
    UUID \a uuid and the name \a serviceName: a serial port service for RFCOMM (its service classes are \a uuid and
    SerialPort), and a service of the class \a uuid for L2CAP. Returns the registered record; it can no longer be
    changed, and the server stops being found once QBluetoothServiceInfo::unregisterService() is called on it.

    Returns an invalid QBluetoothServiceInfo if the server cannot listen or the record cannot be registered; the
    server does not listen then.

    \sa QBluetoothServiceInfo::registerService()
*/
QBluetoothServiceInfo QBluetoothServer::listen(const QBluetoothUuid &uuid, const QString &serviceName) {
    if (!listen(QBluetoothAddress(), 0))
        return QBluetoothServiceInfo();
    const bool rfcomm = d->type == QBluetoothServiceInfo::RfcommProtocol;
    QBluetoothServiceInfo service;

    QBluetoothServiceInfo::Sequence classes;
    classes << QVariant::fromValue(uuid);
    if (rfcomm)
        classes << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    service.setAttribute(QBluetoothServiceInfo::ServiceClassIds, classes);

    if (rfcomm) {
        QBluetoothServiceInfo::Sequence profile;
        profile << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort))
                << QVariant::fromValue(quint16(0x0100));
        QBluetoothServiceInfo::Sequence profiles;
        profiles << QVariant::fromValue(profile);
        service.setAttribute(QBluetoothServiceInfo::BluetoothProfileDescriptorList, profiles);
    }

    QBluetoothServiceInfo::Sequence protocols;
    QBluetoothServiceInfo::Sequence l2cap;
    l2cap << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ProtocolUuid::L2cap));
    if (!rfcomm)
        l2cap << QVariant::fromValue(serverPort());
    protocols << QVariant::fromValue(l2cap);
    if (rfcomm) {
        QBluetoothServiceInfo::Sequence channel;
        channel << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ProtocolUuid::Rfcomm))
                << QVariant::fromValue(static_cast<quint8>(serverPort()));
        protocols << QVariant::fromValue(channel);
    }
    service.setAttribute(QBluetoothServiceInfo::ProtocolDescriptorList, protocols);

    QBluetoothServiceInfo::Sequence groups;
    groups << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::PublicBrowseGroup));
    service.setAttribute(QBluetoothServiceInfo::BrowseGroupList, groups);

    service.setServiceUuid(uuid);
    if (!serviceName.isEmpty())
        service.setServiceName(serviceName);

    if (!service.registerService()) {
        close();
        d->raise(UnknownError);
        return QBluetoothServiceInfo();
    }
    return service;
}

/*!
    Returns \c true if the server listens; otherwise returns \c false.

    \sa listen()
*/
bool QBluetoothServer::isListening() const { return d->fd >= 0; }

/*!
    Sets the number of connections that may wait to be taken with nextPendingConnection() to \a numConnections; the
    default is 1. More devices wait in the kernel's backlog meanwhile. It is given to the kernel as the backlog at the
    next listen().

    \sa maxPendingConnections()
*/
void QBluetoothServer::setMaxPendingConnections(int numConnections) {
    d->maxPending = qMax(numConnections, 1);
    if (d->fd >= 0)
        d->acceptPending();
}

/*!
    Returns the number of connections that may wait to be taken.

    \sa setMaxPendingConnections()
*/
int QBluetoothServer::maxPendingConnections() const { return d->maxPending; }

/*!
    Returns \c true if a connection waits to be taken with nextPendingConnection(); otherwise returns \c false.
*/
bool QBluetoothServer::hasPendingConnections() const { return !d->pending.isEmpty(); }

/*!
    Returns the socket of the next connection that waits, connected and open for reading and writing, or \c nullptr
    if there is none. The caller owns the socket and deletes it.

    \sa newConnection(), hasPendingConnections()
*/
QBluetoothSocket *QBluetoothServer::nextPendingConnection() {
    if (d->pending.isEmpty())
        return nullptr;
    QBluetoothSocket *socket = d->pending.takeFirst();
    if (d->fd >= 0)
        d->acceptPending();
    return socket;
}

/*!
    Returns the address of the local adapter that the server listens on, or a null address if it listens on every
    adapter or does not listen.

    \sa serverPort()
*/
QBluetoothAddress QBluetoothServer::serverAddress() const {
    QBluetoothAddress address;
    quint16 port = 0;
    if (d->fd >= 0)
        NtBluetoothNative::socketAddress(d->fd, false, &address, &port);
    return address;
}

/*!
    Returns the RFCOMM channel or L2CAP PSM that the server listens on, or 0 if it does not listen.

    \sa serverAddress()
*/
quint16 QBluetoothServer::serverPort() const {
    QBluetoothAddress address;
    quint16 port = 0;
    if (d->fd >= 0)
        NtBluetoothNative::socketAddress(d->fd, false, &address, &port);
    return port;
}

/*!
    Sets the security that connections to the server need to \a security, as for
    QBluetoothSocket::setPreferredSecurityFlags(). It takes effect at the next listen(). The default is
    QBluetooth::Security::Authorization.

    \sa securityFlags()
*/
void QBluetoothServer::setSecurityFlags(QBluetooth::SecurityFlags security) { d->security = security; }

/*!
    Returns the security that connections to the server need.

    \sa setSecurityFlags()
*/
QBluetooth::SecurityFlags QBluetoothServer::securityFlags() const { return d->security; }

/*!
    Returns the protocol of the server.
*/
QBluetoothServiceInfo::Protocol QBluetoothServer::serverType() const { return d->type; }

/*!
    Returns the last error.

    \sa errorOccurred()
*/
QBluetoothServer::Error QBluetoothServer::error() const { return d->error; }

/*!
    \fn void QBluetoothServer::newConnection()

    This signal is emitted when a remote device has connected; nextPendingConnection() returns its socket.
*/

/*!
    \fn void QBluetoothServer::errorOccurred(QBluetoothServer::Error error)

    This signal is emitted when an error occurred, \a error, which error() returns too.
*/

#include "moc_qbluetoothserver.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
