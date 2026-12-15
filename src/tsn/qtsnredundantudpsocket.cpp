// MIT License - see LICENSE
//
// Frame replication and elimination over UDP: each datagram is sent on every path behind a six-byte header laid out
// like the R-TAG of IEEE 802.1CB (its EtherType 0xF1C1, 16 reserved bits, the 16-bit sequence number), and the
// receiver passes the first copy of each number.
#include <QtTsn/qtsnredundantudpsocket.h>

#include <cerrno>
#include <cstring>
#include <poll.h>

namespace {

constexpr quint8 TagHigh = 0xF1;
constexpr quint8 TagLow = 0xC1;

} // namespace

/*!
    \class QTsnRedundantUdpSocket
    \brief The QTsnRedundantUdpSocket class sends each datagram over several paths and receives the first copy (IEEE 802.1CB).
    \since 6.3

    A stream that must survive the loss of a link or a switch is sent twice, over paths that share
    no hardware, and the receiver keeps whichever copy comes first. QTsnRedundantUdpSocket does both
    halves of this frame replication and elimination (FRER) at the end stations: each path is a
    QTsnUdpSocket, usually bound to its own interface, writeDatagram() numbers the datagram and
    sends it on every path, and readDatagram() hands on each number once, with a
    QTsnSequenceRecovery deciding.

    \code
    // Talker: the same stream on eth0 and eth1, towards the two addresses of the listener.
    QTsnRedundantUdpSocket talker;
    const int a = talker.addPath(QHostAddress::AnyIPv4, 0, QStringLiteral("eth0"));
    const int b = talker.addPath(QHostAddress::AnyIPv4, 0, QStringLiteral("eth1"));
    talker.setDestination(a, QHostAddress(QStringLiteral("10.0.1.2")), 7000);
    talker.setDestination(b, QHostAddress(QStringLiteral("10.0.2.2")), 7000);
    talker.path(a)->setPriority(3);
    talker.path(b)->setPriority(3);
    talker.writeDatagram(frame, sizeof frame, cycleStart + 20000);

    // Listener: one socket on each network, the duplicates removed.
    QTsnRedundantUdpSocket listener;
    listener.addPath(QHostAddress(QStringLiteral("10.0.1.2")), 7000, QStringLiteral("eth0"));
    listener.addPath(QHostAddress(QStringLiteral("10.0.2.2")), 7000, QStringLiteral("eth1"));
    while (listener.waitForReadyRead(-1)) {
        const qint64 n = listener.readDatagram(buffer, sizeof buffer);
        if (n >= 0)
            handle(buffer, n);
    }
    \endcode

    Each datagram starts with a six-byte header laid out like the R-TAG of IEEE 802.1CB: the bytes
    \c 0xF1 \c 0xC1, two reserved zero bytes and the sequence number, most significant byte first.
    Datagrams without it are counted by malformedDatagrams() and dropped. A path whose write fails
    is counted by failedPathWrites(); writeDatagram() succeeds while any path sends.

    Like QTsnUdpSocket it is not a QObject, does not block unless waitForReadyRead() is called, and
    allocates nothing after the first datagram of the largest size. Use it from one thread.

    \differences
    This class is part of Nt only; Qt has no TSN support. The tag rides in the UDP payload, as
    Linux bridges have no FRER: frames are replicated and eliminated by the end stations, not by
    the network, which needs disjoint IP paths (two interfaces on two networks, or VLANs routed
    apart). Switches that do FRER in hardware, such as the NXP NETC and the Microchip LAN969x, are
    configured through their own tools.
    \enddifferences

    \sa QTsnSequenceRecovery, QTsnUdpSocket
*/

/*!
    \variable QTsnRedundantUdpSocket::HeaderSize
    The size in bytes of the header in front of each datagram.
*/

/*!
    \variable QTsnRedundantUdpSocket::MaximumPaths
    The most paths a socket can have.
*/

/*!
    Constructs a socket with no paths, whose first datagram is numbered 0.
*/
QTsnRedundantUdpSocket::QTsnRedundantUdpSocket() = default;

/*!
    Destroys the socket and the sockets of its paths.
*/
QTsnRedundantUdpSocket::~QTsnRedundantUdpSocket() = default;

/*!
    Adds a path: a socket bound to \a bindAddress and \a localPort and, if \a interfaceName is not
    empty, to that interface. Returns the index of the path, or -1 with errorString() set; a socket
    has at most MaximumPaths paths.
*/
int QTsnRedundantUdpSocket::addPath(const QHostAddress &bindAddress, quint16 localPort, const QString &interfaceName) {
    m_errorString.clear();
    if (pathCount() >= MaximumPaths) {
        m_errorString = QStringLiteral("a redundant socket has at most %1 paths").arg(MaximumPaths);
        return -1;
    }
    auto socket = std::make_unique<QTsnUdpSocket>();
    if (!socket->bind(bindAddress, localPort) ||
        (!interfaceName.isEmpty() && !socket->bindToInterface(interfaceName))) {
        m_errorString = socket->errorString();
        return -1;
    }
    Path p;
    p.socket = std::move(socket);
    m_paths.push_back(std::move(p));
    return static_cast<int>(m_paths.size() - 1);
}

/*!
    Sends the datagrams of path \a path to \a address and \a port. A path without a destination only
    receives.
*/
void QTsnRedundantUdpSocket::setDestination(int path, const QHostAddress &address, quint16 port) {
    if (path < 0 || path >= pathCount())
        return;
    m_paths[static_cast<std::size_t>(path)].destination = address;
    m_paths[static_cast<std::size_t>(path)].port = port;
}

/*!
    Returns the number of paths.
*/
int QTsnRedundantUdpSocket::pathCount() const { return static_cast<int>(m_paths.size()); }

/*!
    Returns the socket of path \a index, to set its priority, launch time or timestamps, or
    \c nullptr if there is no such path. The redundant socket keeps it.
*/
QTsnUdpSocket *QTsnRedundantUdpSocket::path(int index) const {
    return index >= 0 && index < pathCount() ? m_paths[static_cast<std::size_t>(index)].socket.get() : nullptr;
}

/*!
    Closes and removes every path. The sequence numbers and the recovery function stay.
*/
void QTsnRedundantUdpSocket::close() {
    m_paths.clear();
    m_nextRead = 0;
}

/*!
    Returns the sequence number of the next datagram sent.
*/
quint16 QTsnRedundantUdpSocket::nextSequenceNumber() const { return m_sequence; }

/*!
    Numbers the next datagram sent \a sequenceNumber.
*/
void QTsnRedundantUdpSocket::setNextSequenceNumber(quint16 sequenceNumber) { m_sequence = sequenceNumber; }

/*!
    Returns the sequence recovery function of received datagrams, to set its algorithm, history and
    reset timeout or read its counters.
*/
QTsnSequenceRecovery &QTsnRedundantUdpSocket::recovery() { return m_recovery; }

/*!
    \overload
*/
const QTsnSequenceRecovery &QTsnRedundantUdpSocket::recovery() const { return m_recovery; }

/*!
    Numbers \a size bytes of \a data and sends them on every path that has a destination, at
    \a launchTime as QTsnUdpSocket::writeDatagram() takes it. Returns \a size if at least one path
    sent the datagram, or -1 with errorString() set to the last path's error if none did.
*/
qint64 QTsnRedundantUdpSocket::writeDatagram(const char *data, qint64 size, qint64 launchTime) {
    m_errorString.clear();
    if (size < 0)
        return -1;
    const qint64 total = size + HeaderSize;
    if (m_buffer.size() < total)
        m_buffer.resize(total);
    char *out = m_buffer.data();
    out[0] = static_cast<char>(TagHigh);
    out[1] = static_cast<char>(TagLow);
    out[2] = 0;
    out[3] = 0;
    out[4] = static_cast<char>(m_sequence >> 8);
    out[5] = static_cast<char>(m_sequence & 0xff);
    if (size)
        std::memcpy(out + HeaderSize, data, static_cast<std::size_t>(size));
    ++m_sequence;
    bool sent = false;
    bool tried = false;
    for (const Path &p : m_paths) {
        if (p.destination.isNull())
            continue;
        tried = true;
        if (p.socket->writeDatagram(out, total, p.destination, p.port, launchTime) == total) {
            sent = true;
        } else {
            ++m_failedWrites;
            m_errorString = p.socket->errorString();
        }
    }
    if (!tried)
        m_errorString = QStringLiteral("no path has a destination");
    return sent ? size : -1;
}

/*!
    Reads the next datagram that the recovery function passes, from any path, into \a data (at most
    \a maxSize bytes, without the header), and stores the path it came on in \a path, its arrival
    time in \a timestamp and its number in \a sequenceNumber, for each that is not null. Duplicates
    and malformed datagrams waiting on the paths are read and dropped on the way. Returns the size
    of the datagram, or -1 if none is waiting.
*/
qint64 QTsnRedundantUdpSocket::readDatagram(char *data, qint64 maxSize, int *path, qint64 *timestamp,
                                            quint16 *sequenceNumber) {
    const qint64 capacity = qMax<qint64>(maxSize, 0) + HeaderSize;
    if (m_buffer.size() < capacity)
        m_buffer.resize(capacity);
    const int count = static_cast<int>(m_paths.size());
    int idle = 0;
    // Take the paths in turn, so that a busy path does not hide the others.
    while (count > 0 && idle < count) {
        const int index = m_nextRead % count;
        QTsnUdpSocket *socket = m_paths[static_cast<std::size_t>(index)].socket.get();
        qint64 arrived = -1;
        const qint64 n = socket->readDatagram(m_buffer.data(), capacity, nullptr, nullptr, &arrived);
        if (n < 0) {
            ++idle;
            m_nextRead = (index + 1) % count;
            continue;
        }
        idle = 0;
        const auto *in = reinterpret_cast<const quint8 *>(m_buffer.constData());
        if (n < HeaderSize || in[0] != TagHigh || in[1] != TagLow) {
            ++m_malformed;
            continue;
        }
        const auto number = static_cast<quint16>((in[4] << 8) | in[5]);
        if (!m_recovery.accept(number, arrived))
            continue;
        m_nextRead = (index + 1) % count;
        const qint64 payload = qMin(n, capacity) - HeaderSize;
        if (payload)
            std::memcpy(data, m_buffer.constData() + HeaderSize, static_cast<std::size_t>(payload));
        if (path)
            *path = index;
        if (timestamp)
            *timestamp = arrived;
        if (sequenceNumber)
            *sequenceNumber = number;
        return payload;
    }
    return -1;
}

/*!
    Waits for up to \a msecs milliseconds, or for ever if it is negative, for a datagram to arrive
    on any path. Returns \c true if one is waiting; it may still be a duplicate.
*/
bool QTsnRedundantUdpSocket::waitForReadyRead(int msecs) {
    pollfd fds[MaximumPaths];
    const int count = pathCount();
    if (count == 0)
        return false;
    for (int i = 0; i < count; ++i)
        fds[i] = pollfd{m_paths[static_cast<std::size_t>(i)].socket->socketDescriptor(), POLLIN, 0};
    int rc = 0;
    do {
        rc = ::poll(fds, static_cast<nfds_t>(count), msecs);
    } while (rc < 0 && errno == EINTR);
    return rc > 0;
}

/*!
    Returns how many times a path failed to send a datagram.
*/
quint64 QTsnRedundantUdpSocket::failedPathWrites() const { return m_failedWrites; }

/*!
    Returns how many received datagrams were dropped for lacking the header.
*/
quint64 QTsnRedundantUdpSocket::malformedDatagrams() const { return m_malformed; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString QTsnRedundantUdpSocket::errorString() const { return m_errorString; }
