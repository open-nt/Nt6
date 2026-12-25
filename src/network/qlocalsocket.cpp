// MIT License - see LICENSE
#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qpointer.h>
#include <QtCore/qsocketnotifier.h>
#include <QtNetwork/qlocalsocket.h>

#include "sockaddr_p.h"

#ifdef _WIN32
#include <afunix.h>

#include <QtCore/qfileinfo.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

#include <cerrno>
#include <cstring>
#include <vector>

/*!
    \class QLocalSocket
    \brief The QLocalSocket class provides a local stream socket for talking to
    another process on the same machine.

    Connect to a QLocalServer by name, then read and write as with any
    QIODevice:

    \code
    QLocalSocket socket;
    socket.connectToServer("my-service");
    socket.write("hello");
    \endcode

    A relative name is placed in QDir::tempPath(); a name starting with \c /
    is used as the socket path.

    \differences
    Connecting either succeeds or fails before connectToServer() returns, so
    the socket never stays in ConnectingState. Linux and other POSIX systems
    only, using Unix domain sockets.

    The class is not built for Zephyr, where \c QT_NO_LOCALSOCKET is defined
    instead. See \l{Nt on Zephyr}.
    \enddifferences

    \sa QLocalServer
*/

/*!
    \enum QLocalSocket::LocalSocketError

    Describes an error on a local socket.

    \value ConnectionRefusedError The server refused the connection.
    \value PeerClosedError The other end closed the connection.
    \value ServerNotFoundError No server has that name.
    \value SocketAccessError The process may not use that socket.
    \value SocketResourceError The system ran out of resources.
    \value SocketTimeoutError The operation timed out.
    \value DatagramTooLargeError The data was too large to send.
    \value ConnectionError A connection error occurred.
    \value UnsupportedSocketOperationError The operation is not supported.
    \value OperationError The operation is not valid in the current state.
    \value UnknownSocketError An unidentified error occurred.
*/

/*!
    \enum QLocalSocket::LocalSocketState

    Describes the state of a local socket.

    \value UnconnectedState The socket is not connected.
    \value ConnectingState The socket is connecting.
    \value ConnectedState The socket is connected.
    \value ClosingState The socket is closing and flushing pending writes.
*/

/*!
    Constructs a local socket with the given \a parent.
*/
QLocalSocket::QLocalSocket(QObject *parent) : QIODevice(parent) {}

/*!
    Destroys the socket, closing the connection if necessary.
*/
QLocalSocket::~QLocalSocket() { closeDescriptor(); }

void QLocalSocket::setState(LocalSocketState state) {
    if (m_state == state)
        return;
    m_state = state;
    stateChanged(state);
}

void QLocalSocket::setError(LocalSocketError error, const QString &text) {
    m_error = error;
    setErrorString(text);
    errorOccurred(error);
}

void QLocalSocket::adopt(int fd) {
    m_fd = fd;
    m_rn = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    m_wn = new QSocketNotifier(fd, QSocketNotifier::Write, this);
    m_wn->setEnabled(false);
    QObject::connect(m_rn, &QSocketNotifier::activated, this, [this] { receive(); });
    QObject::connect(m_wn, &QSocketNotifier::activated, this, [this] { send(); });
}

void QLocalSocket::closeDescriptor() {
    for (QSocketNotifier *n : {m_rn, m_wn}) {
        if (n) {
            n->setEnabled(false);
            n->deleteLater();
        }
    }
    m_rn = m_wn = nullptr;
    if (m_fd >= 0)
        NtSocket::close(m_fd);
    m_fd = -1;
    m_wbuf.clear();
}

void QLocalSocket::updateNotifiers() {
    if (m_wn)
        m_wn->setEnabled(!m_wbuf.isEmpty());
    if (m_rn)
        m_rn->setEnabled(m_readLimit <= 0 || m_rbuf.size() - m_rpos < m_readLimit);
}

void QLocalSocket::receive() {
    if (m_fd < 0)
        return;
    bool got = false, peerClosed = false;
    // On the heap: a 64 KiB frame would overrun the stacks of small systems without touching their guard.
    std::vector<char> chunk(65536);
    for (;;) {
        qint64 room = 65536;
        if (m_readLimit > 0) {
            room = qMin(room, m_readLimit - (m_rbuf.size() - m_rpos));
            if (room <= 0)
                break;
        }
        const ssize_t n = NtSocket::recv(m_fd, chunk.data(), static_cast<std::size_t>(room), 0);
        if (n > 0) {
            m_rbuf.append(chunk.data(), n);
            m_received += n;
            got = true;
        } else if (n == 0) {
            peerClosed = true;
            break;
        } else {
            if (errno == EINTR)
                continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                peerClosed = true;
            break;
        }
    }
    updateNotifiers();
    QPointer<QLocalSocket> guard(this); // a slot may delete the socket
    if (got) {
        readyRead();
        if (guard)
            channelReadyRead(0);
    }
    if (peerClosed && guard && m_fd >= 0) {
        setError(PeerClosedError, QString("The remote socket closed the connection"));
        if (guard)
            finishClosing();
    }
}

qint64 QLocalSocket::send() {
    if (m_fd < 0 || m_wbuf.isEmpty()) {
        updateNotifiers();
        return 0;
    }
    qint64 sent = 0;
    while (sent < m_wbuf.size()) {
        const ssize_t n = NtSocket::send(m_fd, m_wbuf.constData() + sent,
                                         static_cast<std::size_t>(m_wbuf.size() - sent), MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            m_wbuf.clear();
            setError(PeerClosedError, QString::fromUtf8(NtSocket::errorString(errno)));
            finishClosing();
            return -1;
        }
        sent += n;
    }
    m_wbuf = m_wbuf.mid(sent);
    updateNotifiers();
    QPointer<QLocalSocket> guard(this);
    if (sent > 0) {
        bytesWritten(sent);
        if (guard)
            channelBytesWritten(0, sent);
    }
    if (guard && m_state == ClosingState && m_wbuf.isEmpty())
        finishClosing();
    return sent;
}

void QLocalSocket::finishClosing() {
    closeDescriptor();
    QPointer<QLocalSocket> guard(this);
    readChannelFinished();
    if (!guard)
        return;
    setState(UnconnectedState);
    if (guard)
        disconnected();
}

/*!
    Connects to the server set with setServerName(), opening the socket with
    \a openMode.

    \sa setServerName(), connected()
*/
void QLocalSocket::connectToServer(OpenMode openMode) {
    if (m_state != UnconnectedState) {
        setError(OperationError, QString("Trying to connect while connection is in progress"));
        return;
    }
    m_error = UnknownSocketError;
    m_rbuf.clear();
    m_rpos = 0;
    if (m_name.isEmpty()) {
        setError(ServerNotFoundError, QString("Invalid name"));
        return;
    }
    m_fullName = QDir::isAbsolutePath(m_name) ? m_name : QDir::tempPath() + QChar(u'/') + m_name;
    sockaddr_un addr = {};
    addr.sun_family = AF_UNIX;
    const QByteArray path = m_fullName.toUtf8();
    if (path.size() >= static_cast<qsizetype>(sizeof addr.sun_path)) {
        setError(ServerNotFoundError, QString("Socket path is too long"));
        return;
    }
    std::memcpy(addr.sun_path, path.constData(), static_cast<std::size_t>(path.size()));

    setState(ConnectingState);
#ifdef _WIN32
    // Made non-blocking once it is connected: Winsock would answer the connection later, not at once.
    const int fd = NtSocket::socket(AF_UNIX, SOCK_STREAM, 0);
#else
    const int fd = QtPrivate::nonBlockingSocket(AF_UNIX, SOCK_STREAM);
#endif
    if (fd < 0) {
        setError(SocketResourceError, QString::fromUtf8(NtSocket::errorString(errno)));
        setState(UnconnectedState);
        return;
    }
    int rc;
    do {
        rc = NtSocket::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof addr);
    } while (rc != 0 && errno == EINTR);
    if (rc != 0) {
#ifdef _WIN32
        // Winsock refuses the connection whether the server is gone or was never there.
        const int err = QFileInfo::exists(m_fullName) ? errno : ENOENT;
#else
        const int err = errno;
#endif
        NtSocket::close(fd);
        const LocalSocketError e = err == ENOENT                          ? ServerNotFoundError
                                   : err == EACCES || err == EPERM        ? SocketAccessError
                                   : err == EAGAIN || err == ECONNREFUSED ? ConnectionRefusedError
                                                                          : ConnectionError;
        setError(e, QString::fromUtf8(NtSocket::errorString(err)));
        setState(UnconnectedState);
        return;
    }
#ifdef _WIN32
    NtSocket::setNonBlocking(fd);
#endif
    adopt(fd);
    QIODevice::open(openMode);
    setState(ConnectedState);
    connected();
}

/*!
    \overload

    Sets the server name to \a name and connects, opening the socket with
    \a openMode.
*/
void QLocalSocket::connectToServer(const QString &name, OpenMode openMode) {
    setServerName(name);
    connectToServer(openMode);
}

/*!
    Sets the name of the server to connect to, to \a name.

    \sa serverName()
*/
void QLocalSocket::setServerName(const QString &name) {
    if (m_state == UnconnectedState)
        m_name = name;
}

/*!
    Returns the server name given to connectToServer().

    \sa fullServerName()
*/
QString QLocalSocket::serverName() const { return m_name; }

/*!
    Returns the path of the socket connected to.

    \sa serverName()
*/
QString QLocalSocket::fullServerName() const { return m_fullName; }

/*!
    Disconnects after pending data has been written.

    \sa abort(), disconnected()
*/
void QLocalSocket::disconnectFromServer() {
    if (m_state != ConnectedState)
        return;
    if (m_wbuf.isEmpty()) {
        finishClosing();
    } else {
        setState(ClosingState);
        send();
    }
}

/*!
    Closes the connection at once, discarding pending writes.

    \sa disconnectFromServer()
*/
void QLocalSocket::abort() {
    if (m_state == UnconnectedState) {
        QIODevice::close();
        return;
    }
    m_wbuf.clear();
    close();
}

/*!
    Writes as much pending data as possible without blocking. Returns \c true
    if any data was written.

    \sa waitForBytesWritten()
*/
bool QLocalSocket::flush() { return send() > 0; }

/*!
    Returns \c true if the socket is connected.

    \sa state()
*/
bool QLocalSocket::isValid() const { return m_state == ConnectedState; }

/*!
    \reimp
*/
bool QLocalSocket::isSequential() const { return true; }

/*!
    \reimp
*/
qint64 QLocalSocket::bytesAvailable() const { return QIODevice::bytesAvailable() + (m_rbuf.size() - m_rpos); }

/*!
    \reimp
*/
qint64 QLocalSocket::bytesToWrite() const { return m_wbuf.size(); }

/*!
    \reimp
*/
bool QLocalSocket::canReadLine() const { return QIODevice::canReadLine() || m_rbuf.indexOf('\n', m_rpos) != -1; }

/*!
    \reimp
*/
void QLocalSocket::close() {
    QIODevice::close();
    m_rbuf.clear();
    m_rpos = 0;
    if (m_state != UnconnectedState) {
        m_wbuf.clear();
        finishClosing();
    }
}

/*!
    Returns the last error.

    \sa errorOccurred()
*/
QLocalSocket::LocalSocketError QLocalSocket::error() const { return m_error; }

/*!
    Returns the socket's state.

    \sa stateChanged()
*/
QLocalSocket::LocalSocketState QLocalSocket::state() const { return m_state; }

/*!
    Returns the read buffer limit in bytes; \c 0 means unlimited.

    \sa setReadBufferSize()
*/
qint64 QLocalSocket::readBufferSize() const { return m_readLimit; }

/*!
    Limits the read buffer to \a size bytes; \c 0 means unlimited. When it is
    full, the sender is held back until data is read.

    \sa readBufferSize()
*/
void QLocalSocket::setReadBufferSize(qint64 size) {
    m_readLimit = size;
    updateNotifiers();
}

/*!
    Adopts the connected descriptor \a socketDescriptor, with the state
    \a socketState and open mode \a openMode. Returns \c false if the descriptor
    is invalid.

    \sa socketDescriptor()
*/
bool QLocalSocket::setSocketDescriptor(qintptr socketDescriptor, LocalSocketState socketState, OpenMode openMode) {
    if (socketDescriptor < 0)
        return false;
    closeDescriptor();
    const int fd = static_cast<int>(socketDescriptor);
#ifdef _WIN32
    NtSocket::setNonBlocking(fd);
#else
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
#endif
    adopt(fd);
    QIODevice::open(openMode);
    setState(socketState);
    return true;
}

/*!
    Returns the native descriptor, or \c -1 if there is none.

    \sa setSocketDescriptor()
*/
qintptr QLocalSocket::socketDescriptor() const { return m_fd; }

/*!
    Returns \c true if the socket is connected. Connecting finishes inside
    connectToServer(), so this never waits; \a msecs is ignored.

    \sa connectToServer()
*/
bool QLocalSocket::waitForConnected(int msecs) {
    Q_UNUSED(msecs)
    return m_state == ConnectedState;
}

/*!
    Waits up to \a msecs milliseconds for the socket to disconnect. A negative
    value waits forever. Returns \c true if it disconnected.

    \sa disconnectFromServer()
*/
bool QLocalSocket::waitForDisconnected(int msecs) {
    QElapsedTimer t;
    t.start();
    while (m_state != UnconnectedState) {
        const qint64 left = msecs < 0 ? -1 : msecs - t.elapsed();
        if (msecs >= 0 && left <= 0)
            return false;
        pollfd p = NtSocket::pollEntry(m_fd, static_cast<short>(POLLIN | (m_wbuf.isEmpty() ? 0 : POLLOUT)));
        if (NtSocket::poll(&p, 1, static_cast<int>(left)) < 0 && errno != EINTR)
            return false;
        if (p.revents & POLLOUT)
            send();
        if (m_fd >= 0 && (p.revents & (POLLIN | POLLHUP | POLLERR)))
            receive();
    }
    return true;
}

/*!
    Waits up to \a msecs milliseconds for new data to read, handling it as the
    event loop would (readyRead() is emitted). Data written and not yet sent
    is sent meanwhile, so a request written just before can be answered. Data
    that was already in the buffer does not count. A negative value waits
    forever. Returns \c true if new data arrived.

    \sa readyRead()
*/
bool QLocalSocket::waitForReadyRead(int msecs) {
    QElapsedTimer t;
    t.start();
    QPointer<QLocalSocket> guard(this); // a slot of readyRead() may delete the socket
    while (guard && m_fd >= 0) {
        if (m_readLimit > 0 && m_rbuf.size() - m_rpos >= m_readLimit)
            return false; // the buffer is full: nothing more can be read
        const qint64 left = msecs < 0 ? -1 : msecs - t.elapsed();
        if (msecs >= 0 && left <= 0) {
            setError(SocketTimeoutError, QString("Socket operation timed out"));
            return false;
        }
        const short events = static_cast<short>(m_wbuf.isEmpty() ? POLLIN : POLLIN | POLLOUT);
        pollfd p = NtSocket::pollEntry(m_fd, events);
        const int rc = NtSocket::poll(&p, 1, static_cast<int>(left));
        if (rc < 0 && errno != EINTR)
            return false;
        if (rc <= 0)
            continue;
        if (p.revents & POLLOUT)
            send();
        if (guard && m_fd >= 0 && (p.revents & (POLLIN | POLLHUP | POLLERR))) {
            const qint64 before = m_received;
            receive();
            if (!guard || m_received > before)
                return true;
            if (p.revents & (POLLHUP | POLLERR))
                return false; // closed without new data
        }
    }
    return false;
}

/*!
    Waits up to \a msecs milliseconds until pending data has been written. A
    negative value waits forever. Returns \c true if all of it was written.

    \sa flush()
*/
bool QLocalSocket::waitForBytesWritten(int msecs) {
    QElapsedTimer t;
    t.start();
    while (!m_wbuf.isEmpty() && m_fd >= 0) {
        const qint64 left = msecs < 0 ? -1 : msecs - t.elapsed();
        if (msecs >= 0 && left <= 0) {
            setError(SocketTimeoutError, QString("Socket operation timed out"));
            return false;
        }
        pollfd p = NtSocket::pollEntry(m_fd, POLLOUT);
        if (NtSocket::poll(&p, 1, static_cast<int>(left)) < 0 && errno != EINTR)
            return false;
        if (p.revents & POLLOUT)
            send();
    }
    return m_wbuf.isEmpty() && m_fd >= 0;
}

/*!
    \reimp
*/
qint64 QLocalSocket::readData(char *data, qint64 maxSize) {
    const qint64 n = qMin(maxSize, m_rbuf.size() - m_rpos);
    if (n > 0) {
        std::memcpy(data, m_rbuf.constData() + m_rpos, static_cast<std::size_t>(n));
        m_rpos += n;
        if (m_rpos == m_rbuf.size()) {
            m_rbuf.clear();
            m_rpos = 0;
        }
        updateNotifiers();
        return n;
    }
    return m_state == UnconnectedState ? -1 : 0;
}

/*!
    \reimp
*/
qint64 QLocalSocket::writeData(const char *data, qint64 maxSize) {
    if (m_state != ConnectedState || m_fd < 0)
        return -1;
    m_wbuf.append(data, maxSize);
    updateNotifiers();
    return maxSize;
}

#include "moc_qlocalsocket.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
