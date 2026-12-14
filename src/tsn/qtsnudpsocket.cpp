// MIT License - see LICENSE
//
// Linux: SO_PRIORITY, SO_TXTIME with an SCM_TXTIME launch time on each datagram, SO_TIMESTAMPING and the error queue.
#include <QtTsn/qtsnudpsocket.h>

#include "qtsnplatform_p.h"
#include "sockaddr_p.h"

#include <cerrno>
#include <cstring>
#include <ctime>
#include <linux/errqueue.h>
#include <linux/net_tstamp.h>
#include <net/if.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef SO_TXTIME
#define SO_TXTIME 61
#define SCM_TXTIME SO_TXTIME
#endif

using namespace QtTsnPrivate;

/*!
    \class QTsnUdpSocket
    \brief The QTsnUdpSocket class sends and receives UDP datagrams with launch times, priorities and timestamps.
    \since 6.3

    QTsnUdpSocket is the socket of the real-time thread. Each datagram it sends can carry a launch
    time: the kernel's \c etf qdisc, or the NIC itself, holds the frame until then, so it leaves at
    the planned moment however early the thread queued it. Its priority picks the traffic class,
    and so the gate, through the interface's priority map. Received datagrams come with the time
    they arrived, from the NIC's clock where it timestamps in hardware.

    \code
    QTsnUdpSocket socket;
    socket.bind(QHostAddress::AnyIPv4, 0);
    socket.bindToInterface(QStringLiteral("eth0"));
    socket.setPriority(3);                                      // traffic class 0 in the priority map
    socket.setLaunchTime(QTsnClock(), QTsnUdpSocket::ReportErrors);
    // In the real-time loop:
    socket.writeDatagram(frame, sizeof frame, group, 7000, cycleStart + 20000);
    statistics.recordLaunchTimeErrors(static_cast<quint64>(socket.takeLaunchTimeErrors()));
    \endcode

    It is not a QObject and has no signals: its functions return at once (the socket is
    non-blocking), allocate nothing when sending, and can be called from a thread without an event
    loop. waitForReadyRead() blocks for a listener that has nothing else to do. Use one socket from
    one thread at a time.

    A launch time needs \c CAP_NET_ADMIN, as \c SO_TXTIME takes a clock other than
    \c CLOCK_MONOTONIC only from a privileged process; without an \c etf qdisc on its queue the
    datagram is sent at once.

    \differences
    This class is part of Nt only; Qt has no TSN support, and QUdpSocket has no launch time. It needs
    Linux. Transmit timestamps are not read; software timestamps are converted from the system's
    real-time clock to TAI.
    \enddifferences

    \sa QTsnClock, QTsnConfiguration, QTsnStatistics
*/

/*!
    \enum QTsnUdpSocket::SocketError

    The errors of a socket.

    \value NoError No error occurred.
    \value AddressInUseError The address and port are in use.
    \value PermissionError The process may not do this; launch times and binding to an interface need \c CAP_NET_ADMIN.
    \value UnsupportedError The kernel or the interface does not support the option.
    \value NotBoundError The socket must be bound first.
    \value WouldBlockError Nothing could be sent or received without waiting.
    \value MessageTooLargeError The datagram is larger than the interface can send.
    \value NetworkError The network refused the datagram.
    \value UnknownError Another error occurred.
*/

/*!
    \enum QTsnUdpSocket::LaunchTimeOption

    How the kernel treats launch times.

    \value NoLaunchTimeOption The defaults: frames are sent at their launch time.
    \value DeadlineMode A launch time is a deadline, and the frame is sent as soon as its queue allows.
    \value ReportErrors Frames dropped because their launch time passed or was not valid are reported,
           for takeLaunchTimeErrors() to count.
*/

/*!
    \enum QTsnUdpSocket::TimestampOption

    Which receive timestamps the socket asks for.

    \value NoTimestamps No timestamps.
    \value SoftwareReceiveTimestamps The kernel's time of arrival.
    \value HardwareReceiveTimestamps The NIC's time of arrival, by its PTP clock; the interface must have
           hardware timestamping turned on with QTsnInterface::setHardwareTimestamping().
*/

/*!
    Constructs a socket that is not bound.
*/
QTsnUdpSocket::QTsnUdpSocket() = default;

/*!
    Destroys the socket, closing it.
*/
QTsnUdpSocket::~QTsnUdpSocket() { close(); }

bool QTsnUdpSocket::fail(SocketError error, int code, const char *what) {
    m_error = error;
    m_errorString = QStringLiteral("%1: %2").arg(QLatin1String(what), QString::fromLocal8Bit(std::strerror(code)));
    return false;
}

/*!
    Opens the socket and binds it to \a address and \a port; a port of 0 picks a free one. The
    address decides between IPv4 and IPv6. The priority set before is applied. Returns \c false and
    sets error() on failure.
*/
bool QTsnUdpSocket::bind(const QHostAddress &address, quint16 port) {
    close();
    m_family = address.protocol() == QAbstractSocket::IPv6Protocol ? AF_INET6 : AF_INET;
    m_fd = QtPrivate::nonBlockingSocket(m_family, SOCK_DGRAM);
    if (m_fd < 0)
        return fail(UnknownError, errno, "socket");
    sockaddr_storage ss{};
    const socklen_t len = QtPrivate::toSockaddr(address, port, m_family, &ss);
    if (::bind(m_fd, reinterpret_cast<sockaddr *>(&ss), len) != 0) {
        const int code = errno;
        close();
        return fail(code == EADDRINUSE ? AddressInUseError
                    : code == EACCES   ? PermissionError
                                       : UnknownError,
                    code, "bind");
    }
    m_error = NoError;
    m_errorString.clear();
    if (m_priority)
        return setPriority(m_priority);
    return true;
}

/*!
    Closes the socket. Options set on it are forgotten, except the priority.
*/
void QTsnUdpSocket::close() {
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    m_clockId = -1;
    m_timestamping = NoTimestamps;
}

/*!
    Returns \c true if the socket is open.
*/
bool QTsnUdpSocket::isValid() const { return m_fd >= 0; }

/*!
    Returns the socket's descriptor, or -1 if it is not open.
*/
int QTsnUdpSocket::socketDescriptor() const { return m_fd; }

/*!
    Returns the port the socket is bound to, or 0.
*/
quint16 QTsnUdpSocket::localPort() const {
    if (m_fd < 0)
        return 0;
    sockaddr_storage ss{};
    socklen_t len = sizeof ss;
    if (::getsockname(m_fd, reinterpret_cast<sockaddr *>(&ss), &len) != 0)
        return 0;
    quint16 port = 0;
    QtPrivate::fromSockaddr(ss, &port);
    return port;
}

/*!
    Makes the socket send and receive only through the interface \a interfaceName, so that its frames
    use that interface's queues and schedule. Needs \c CAP_NET_RAW on older kernels.
*/
bool QTsnUdpSocket::bindToInterface(const QString &interfaceName) {
    if (m_fd < 0)
        return fail(NotBoundError, ENOTCONN, "bindToInterface");
    const QByteArray name = interfaceName.toLocal8Bit();
    if (::setsockopt(m_fd, SOL_SOCKET, SO_BINDTODEVICE, name.constData(), static_cast<socklen_t>(name.size())) != 0)
        return fail(errno == EPERM ? PermissionError : UnknownError, errno, "SO_BINDTODEVICE");
    return true;
}

/*!
    Sets the priority of the datagrams the socket sends to \a priority, 0 to 15 without privileges.
    The interface's priority map turns it into a traffic class. A priority set before bind() is
    applied when the socket is bound.
*/
bool QTsnUdpSocket::setPriority(int priority) {
    m_priority = priority;
    if (m_fd < 0)
        return true;
    if (::setsockopt(m_fd, SOL_SOCKET, SO_PRIORITY, &priority, sizeof priority) != 0)
        return fail(errno == EPERM ? PermissionError : UnknownError, errno, "SO_PRIORITY");
    return true;
}

/*!
    Returns the priority of the socket's datagrams.
*/
int QTsnUdpSocket::priority() const { return m_priority; }

/*!
    Lets the socket give each datagram a launch time by \a clock, with \a options. The clock must be a
    system clock (usually the TAI clock), as the \c etf qdisc uses; a hardware clock is refused.
    Returns \c false and sets error() if the kernel refuses.

    \sa writeDatagram(), takeLaunchTimeErrors()
*/
bool QTsnUdpSocket::setLaunchTime(const QTsnClock &clock, LaunchTimeOptions options) {
    if (m_fd < 0)
        return fail(NotBoundError, ENOTCONN, "setLaunchTime");
    if (!clock.isValid() || clock.isHardwareClock())
        return fail(UnsupportedError, EINVAL, "setLaunchTime");
    sock_txtime txtime{};
    txtime.clockid = clock.nativeClockId();
    txtime.flags = (options.testFlag(DeadlineMode) ? static_cast<unsigned>(SOF_TXTIME_DEADLINE_MODE) : 0U) |
                   (options.testFlag(ReportErrors) ? static_cast<unsigned>(SOF_TXTIME_REPORT_ERRORS) : 0U);
    if (::setsockopt(m_fd, SOL_SOCKET, SO_TXTIME, &txtime, sizeof txtime) != 0) {
        const int code = errno;
        return fail(code == EPERM         ? PermissionError
                    : code == ENOPROTOOPT ? UnsupportedError
                                          : UnknownError,
                    code, "SO_TXTIME");
    }
    m_clockId = txtime.clockid;
    return true;
}

/*!
    Returns \c true if the socket's datagrams can carry a launch time.
*/
bool QTsnUdpSocket::isLaunchTimeEnabled() const { return m_clockId != -1; }

/*!
    Asks for the receive timestamps of \a options with each datagram, as readDatagram() returns them.
*/
bool QTsnUdpSocket::setTimestamping(TimestampOptions options) {
    if (m_fd < 0)
        return fail(NotBoundError, ENOTCONN, "setTimestamping");
    unsigned flags = 0;
    if (options.testFlag(SoftwareReceiveTimestamps))
        flags |= SOF_TIMESTAMPING_RX_SOFTWARE | SOF_TIMESTAMPING_SOFTWARE;
    if (options.testFlag(HardwareReceiveTimestamps))
        flags |= SOF_TIMESTAMPING_RX_HARDWARE | SOF_TIMESTAMPING_RAW_HARDWARE;
    const int value = static_cast<int>(flags);
    if (::setsockopt(m_fd, SOL_SOCKET, SO_TIMESTAMPING, &value, sizeof value) != 0)
        return fail(UnsupportedError, errno, "SO_TIMESTAMPING");
    m_timestamping = options;
    return true;
}

/*!
    Returns the receive timestamps the socket asks for.
*/
QTsnUdpSocket::TimestampOptions QTsnUdpSocket::timestamping() const { return m_timestamping; }

/*!
    Sends the \a size bytes of \a data to \a address and \a port, to leave at \a launchTime
    nanoseconds by the launch-time clock, or as soon as possible if \a launchTime is negative or no
    launch-time clock was set. Returns the number of bytes sent, or -1 with error() set; nothing is
    allocated.
*/
qint64 QTsnUdpSocket::writeDatagram(const char *data, qint64 size, const QHostAddress &address, quint16 port,
                                    qint64 launchTime) {
    if (m_fd < 0) {
        fail(NotBoundError, ENOTCONN, "writeDatagram");
        return -1;
    }
    sockaddr_storage ss{};
    const socklen_t len = QtPrivate::toSockaddr(address, port, m_family, &ss);
    iovec iov{const_cast<char *>(data), static_cast<std::size_t>(size)};
    msghdr msg{};
    msg.msg_name = &ss;
    msg.msg_namelen = len;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(quint64))] = {};
    if (launchTime >= 0 && m_clockId != -1) {
        msg.msg_control = control;
        msg.msg_controllen = sizeof control;
        cmsghdr *c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_TXTIME;
        c->cmsg_len = CMSG_LEN(sizeof(quint64));
        const auto t = static_cast<quint64>(launchTime);
        std::memcpy(CMSG_DATA(c), &t, sizeof t);
    }
    const ssize_t n = ::sendmsg(m_fd, &msg, MSG_NOSIGNAL);
    if (n < 0) {
        const int code = errno;
        fail(code == EAGAIN || code == EWOULDBLOCK ? WouldBlockError
             : code == EMSGSIZE                    ? MessageTooLargeError
             : code == EPERM || code == EACCES     ? PermissionError
                                                   : NetworkError,
             code, "sendmsg");
        return -1;
    }
    return static_cast<qint64>(n);
}

/*!
    Receives a datagram of at most \a maxSize bytes into \a data, and stores where it came from in
    \a address and \a port and when it arrived in \a timestamp (nanoseconds since the TAI epoch, or -1
    if it has no timestamp), for each that is not null. A hardware timestamp is preferred to a
    software one. Returns the size of the datagram, or -1 with \c WouldBlockError if none is waiting.
*/
qint64 QTsnUdpSocket::readDatagram(char *data, qint64 maxSize, QHostAddress *address, quint16 *port,
                                   qint64 *timestamp) {
    if (timestamp)
        *timestamp = -1;
    if (m_fd < 0) {
        fail(NotBoundError, ENOTCONN, "readDatagram");
        return -1;
    }
    sockaddr_storage ss{};
    iovec iov{data, static_cast<std::size_t>(qMax<qint64>(0, maxSize))};
    alignas(cmsghdr) char control[256];
    msghdr msg{};
    msg.msg_name = &ss;
    msg.msg_namelen = sizeof ss;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = control;
    msg.msg_controllen = sizeof control;
    const ssize_t n = ::recvmsg(m_fd, &msg, 0);
    if (n < 0) {
        const int code = errno;
        fail(code == EAGAIN || code == EWOULDBLOCK ? WouldBlockError : NetworkError, code, "recvmsg");
        return -1;
    }
    if (address || port) {
        const QHostAddress from = QtPrivate::fromSockaddr(ss, port);
        if (address)
            *address = from;
    }
    if (timestamp) {
        for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SO_TIMESTAMPING)
                continue;
            scm_timestamping ts{};
            std::memcpy(&ts, CMSG_DATA(c), sizeof ts);
            if (ts.ts[2].tv_sec || ts.ts[2].tv_nsec) {
                *timestamp = static_cast<qint64>(ts.ts[2].tv_sec) * NanosecondsPerSecond + ts.ts[2].tv_nsec;
            } else if (ts.ts[0].tv_sec || ts.ts[0].tv_nsec) {
                // Software timestamps are by CLOCK_REALTIME; TAI is ahead of it by whole seconds.
                const qint64 tai = readClock(systemClockId()) - readClock(CLOCK_REALTIME);
                const qint64 seconds = (tai + NanosecondsPerSecond / 2) / NanosecondsPerSecond;
                *timestamp = (static_cast<qint64>(ts.ts[0].tv_sec) + seconds) * NanosecondsPerSecond + ts.ts[0].tv_nsec;
            }
        }
    }
    return static_cast<qint64>(n);
}

/*!
    Waits for up to \a msecs milliseconds, or for ever if it is negative, for a datagram to arrive.
    Returns \c true if one is waiting.
*/
bool QTsnUdpSocket::waitForReadyRead(int msecs) {
    if (m_fd < 0)
        return fail(NotBoundError, ENOTCONN, "waitForReadyRead");
    pollfd p{m_fd, POLLIN, 0};
    int rc = 0;
    do {
        rc = ::poll(&p, 1, msecs);
    } while (rc < 0 && errno == EINTR);
    return rc > 0 && (p.revents & POLLIN);
}

/*!
    Returns how many datagrams the kernel dropped since the last call because their launch time had
    passed or was not valid, and clears them from the socket's error queue. The socket must have
    launch times with \c ReportErrors. Call it from the real-time loop, so the queue does not fill.
*/
int QTsnUdpSocket::takeLaunchTimeErrors() {
    if (m_fd < 0)
        return 0;
    int errors = 0;
    for (;;) {
        char data[64];
        iovec iov{data, sizeof data};
        alignas(cmsghdr) char control[256];
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof control;
        if (::recvmsg(m_fd, &msg, MSG_ERRQUEUE | MSG_DONTWAIT) < 0)
            break;
        for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            const bool v4 = c->cmsg_level == SOL_IP && c->cmsg_type == IP_RECVERR;
            const bool v6 = c->cmsg_level == SOL_IPV6 && c->cmsg_type == IPV6_RECVERR;
            if (!v4 && !v6)
                continue;
            sock_extended_err ee{};
            std::memcpy(&ee, CMSG_DATA(c), sizeof ee);
            if (ee.ee_origin == SO_EE_ORIGIN_TXTIME)
                ++errors;
        }
    }
    return errors;
}

/*!
    Returns the last error.
*/
QTsnUdpSocket::SocketError QTsnUdpSocket::error() const { return m_error; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString QTsnUdpSocket::errorString() const { return m_errorString; }
