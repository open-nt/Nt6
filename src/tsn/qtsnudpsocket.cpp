// MIT License - see LICENSE
//
// An SCM_TXTIME launch time on each datagram, which Linux and Zephyr share; the socket options, whose arguments
// differ (SO_PRIORITY, SO_BINDTODEVICE, SO_TXTIME, SO_TIMESTAMPING, the error queue), are in the platform layer.
#include <QtTsn/qtsnudpsocket.h>

#include "qtsnplatform_p.h"
#include "sockaddr_p.h"

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef SCM_TXTIME
#define SCM_TXTIME 61 // SO_TXTIME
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

    On Linux a launch time needs \c CAP_NET_ADMIN, as \c SO_TXTIME takes a clock other than
    \c CLOCK_MONOTONIC only from a privileged process; without an \c etf qdisc on its queue the
    datagram is sent at once.

    \differences
    This class is part of Nt only; Qt has no TSN support, and QUdpSocket has no launch time.
    On Linux, software timestamps are converted from the system's real-time clock to TAI. On Zephyr
    (\c CONFIG_NT_TSN), setLaunchTime() fails with \c UnsupportedError unless the clock is the PTP
    clock of an interface whose driver offloads launch times (\c ETHERNET_TXTIME), as any other driver
    would send the datagram at once; timestamps come from
    the Ethernet driver's PTP clock (software and hardware receive timestamps are the same there),
    transmit timestamps are refused with \c UnsupportedError, and takeLaunchTimeErrors() always
    returns 0, as Zephyr does not report dropped frames.
    \enddifferences

    \section1 Transmit timestamps

    With \c SoftwareTransmitTimestamps or \c HardwareTransmitTimestamps, the kernel reports when
    each datagram left: the time the driver handed it to the NIC, or the time the NIC put it on the
    wire by its PTP clock. Use them to check that frames left inside their gate, or to measure how
    late a launch time was met. The datagrams are numbered from 0 when the option is set;
    lastTransmitId() gives the number of the last one sent, and takeTransmitTimestamps() returns the
    times that have arrived, without allocating.

    \code
    socket.setTimestamping(QTsnUdpSocket::HardwareTransmitTimestamps);
    socket.writeDatagram(frame, sizeof frame, group, 7000, launch);
    const quint32 id = socket.lastTransmitId();
    // Later in the loop:
    QTsnUdpSocket::TransmitTimestamp stamps[8];
    const qsizetype n = socket.takeTransmitTimestamps(stamps, 8);
    for (qsizetype i = 0; i < n; ++i)
        if (stamps[i].id == id)
            lateness = stamps[i].time - launch;
    \endcode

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
    \value SoftwareTransmitTimestamps The time the driver handed each datagram to the NIC, for
           takeTransmitTimestamps(). Not on Zephyr.
    \value HardwareTransmitTimestamps The time the NIC sent each datagram, by its PTP clock, for
           takeTransmitTimestamps(); the interface must have hardware timestamping turned on. Not on
           Zephyr.
*/

/*!
    \class QTsnUdpSocket::TransmitTimestamp
    \inmodule NtTsn
    \brief The time a datagram left, as takeTransmitTimestamps() returns it.
*/

/*!
    \variable QTsnUdpSocket::TransmitTimestamp::id
    The datagram's number, counted from 0 when transmit timestamps were turned on; see lastTransmitId().
*/

/*!
    \variable QTsnUdpSocket::TransmitTimestamp::time
    When the datagram left, in nanoseconds since the TAI epoch, or -1 if the kernel gave no time.
*/

/*!
    \variable QTsnUdpSocket::TransmitTimestamp::hardware
    \c true if the time is the NIC's, by its PTP clock.
*/

/*!
    \variable QTsnUdpSocket::MaximumPendingTimestamps
    How many transmit timestamps the socket keeps until takeTransmitTimestamps() takes them;
    later ones are counted by lostTransmitTimestamps().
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
    m_transmitCount = 0;
    m_pendingLaunchTimeErrors = 0;
    m_pendingCount = 0;
    m_lostTimestamps = 0;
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
    const int code = QtTsnPrivate::bindToInterfaceOption(m_fd, interfaceName);
    if (code != 0)
        return fail(code == EPERM ? PermissionError : UnknownError, code, "SO_BINDTODEVICE");
    return true;
}

/*!
    Sets the priority of the datagrams the socket sends to \a priority: 0 to 15 without privileges
    on Linux, 0 to 7 on Zephyr. The interface's priority map turns it into a traffic class. A
    priority set before bind() is applied when the socket is bound.
*/
bool QTsnUdpSocket::setPriority(int priority) {
    m_priority = priority;
    if (m_fd < 0)
        return true;
    const int code = QtTsnPrivate::setPriorityOption(m_fd, priority);
    if (code != 0)
        return fail(code == EPERM ? PermissionError : UnknownError, code, "SO_PRIORITY");
    return true;
}

/*!
    Returns the priority of the socket's datagrams.
*/
int QTsnUdpSocket::priority() const { return m_priority; }

/*!
    Lets the socket give each datagram a launch time by \a clock, with \a options. On Linux the clock
    must be a system clock (usually the TAI clock), as the \c etf qdisc uses; a hardware clock is
    refused. On Zephyr launch times are by the interface's PTP clock, so pass QTsnClock(); the
    options do not apply there. Returns \c false and sets error() if the kernel refuses.

    \sa writeDatagram(), takeLaunchTimeErrors()
*/
bool QTsnUdpSocket::setLaunchTime(const QTsnClock &clock, LaunchTimeOptions options) {
    if (m_fd < 0)
        return fail(NotBoundError, ENOTCONN, "setLaunchTime");
    if (!clock.isValid())
        return fail(UnsupportedError, EINVAL, "setLaunchTime");
    const int code = QtTsnPrivate::setLaunchTimeOption(m_fd, *clock.d, options.testFlag(DeadlineMode),
                                                       options.testFlag(ReportErrors));
    if (code != 0)
        return fail(code == EPERM                            ? PermissionError
                    : code == ENOPROTOOPT || code == ENOTSUP ? UnsupportedError
                                                             : UnknownError,
                    code, "SO_TXTIME");
    m_clockId = clock.nativeClockId();
    return true;
}

/*!
    Returns \c true if the socket's datagrams can carry a launch time.
*/
bool QTsnUdpSocket::isLaunchTimeEnabled() const { return m_clockId != -1; }

/*!
    Asks for the timestamps of \a options: receive timestamps come with each datagram, as
    readDatagram() returns them, and transmit timestamps from takeTransmitTimestamps(). Setting
    transmit timestamps numbers the datagrams sent from 0 again, and drops the timestamps not yet
    taken.
*/
bool QTsnUdpSocket::setTimestamping(TimestampOptions options) {
    if (m_fd < 0)
        return fail(NotBoundError, ENOTCONN, "setTimestamping");
    // The kernel numbers the datagrams from 0 only when it turns the numbering on, so turn it off first.
    if (m_timestamping & (SoftwareTransmitTimestamps | HardwareTransmitTimestamps))
        QtTsnPrivate::setTimestampingOption(m_fd, false, false, false, false);
    m_timestamping = NoTimestamps;
    const int code = QtTsnPrivate::setTimestampingOption(
        m_fd, options.testFlag(SoftwareReceiveTimestamps), options.testFlag(HardwareReceiveTimestamps),
        options.testFlag(SoftwareTransmitTimestamps), options.testFlag(HardwareTransmitTimestamps));
    if (code != 0)
        return fail(UnsupportedError, code, "SO_TIMESTAMPING");
    drainErrorQueue();
    m_timestamping = options;
    m_transmitCount = 0;
    m_pendingCount = 0;
    m_lostTimestamps = 0;
    return true;
}

/*!
    Returns the timestamps the socket asks for.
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
    if (m_timestamping & (SoftwareTransmitTimestamps | HardwareTransmitTimestamps))
        ++m_transmitCount;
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
            const qint64 t = QtTsnPrivate::receiveTimestamp(c);
            if (t >= 0)
                *timestamp = t;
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
    drainErrorQueue();
    const int errors = m_pendingLaunchTimeErrors;
    m_pendingLaunchTimeErrors = 0;
    return errors;
}

// Reads the socket's error queue, keeping the launch-time errors and transmit timestamps for the functions that take
// them, as both arrive on the one queue.
void QTsnUdpSocket::drainErrorQueue() {
    if (m_fd < 0)
        return;
    QtTsnPrivate::ErrorQueueEntry entry;
    while (QtTsnPrivate::readErrorQueue(m_fd, &entry)) {
        if (entry.kind == QtTsnPrivate::ErrorQueueEntry::LaunchTimeError) {
            ++m_pendingLaunchTimeErrors;
        } else if (entry.kind == QtTsnPrivate::ErrorQueueEntry::TransmitTimestamp) {
            if (m_pendingCount == MaximumPendingTimestamps) {
                ++m_lostTimestamps;
                continue;
            }
            m_pending[m_pendingCount++] = {entry.id, entry.time, entry.hardware};
        }
    }
}

/*!
    Returns the number of the last datagram sent since transmit timestamps were turned on, as the
    id of its TransmitTimestamp will be. The first datagram is 0; the numbers wrap after
    4294967295. Without transmit timestamps, or before a datagram was sent, the
    result is meaningless.

    \sa takeTransmitTimestamps()
*/
quint32 QTsnUdpSocket::lastTransmitId() const { return m_transmitCount - 1; }

/*!
    Copies up to \a maxCount transmit timestamps that have arrived into \a timestamps, oldest
    first, and forgets them. Returns how many were copied. Nothing is allocated, so it can be called
    from the real-time loop; call it often enough that the socket's
    store of MaximumPendingTimestamps does not fill. A datagram's timestamp can come after the
    next datagram is sent, or, if the driver timestamps nothing, never.

    \sa lastTransmitId(), lostTransmitTimestamps(), setTimestamping()
*/
qsizetype QTsnUdpSocket::takeTransmitTimestamps(TransmitTimestamp *timestamps, qsizetype maxCount) {
    drainErrorQueue();
    const int count = static_cast<int>(qBound<qsizetype>(0, maxCount, m_pendingCount));
    for (int i = 0; i < count; ++i)
        timestamps[i] = m_pending[i];
    for (int i = count; i < m_pendingCount; ++i)
        m_pending[i - count] = m_pending[i];
    m_pendingCount -= count;
    return count;
}

/*!
    Returns how many transmit timestamps were dropped because the socket's store was full, since
    transmit timestamps were turned on.
*/
quint64 QTsnUdpSocket::lostTransmitTimestamps() const { return m_lostTimestamps; }

/*!
    Returns the last error.
*/
QTsnUdpSocket::SocketError QTsnUdpSocket::error() const { return m_error; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString QTsnUdpSocket::errorString() const { return m_errorString; }
