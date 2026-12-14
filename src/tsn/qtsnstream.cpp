// MIT License - see LICENSE
#include <QtTsn/qtsnstream.h>

#include "qtsnplatform_p.h"

using namespace QtTsnPrivate;

/*!
    \class QTsnStream
    \brief The QTsnStream class describes a stream of time-sensitive traffic: where it goes, how often and how big.
    \since 6.3

    A stream is what a talker promises the network: at most framesPerPeriod() frames of at most
    maxFrameSize() bytes every period(), with the priority (the PCP of its VLAN tag, and the socket
    priority that the interface's priority map sends to a traffic class), delivered within
    maxLatency(). From that, bandwidth() is what it reserves on a link, and a QTsnCreditShaper or a
    gate window of a QTsnSchedule is sized to carry it.

    \code
    QTsnStream video(QStringLiteral("turret camera"), QHostAddress(QStringLiteral("239.0.0.10")), 5004,
                     4, 125000, 1400);           // priority 4, a frame every 125 us, 1400 bytes
    video.setFramesPerPeriod(2);
    video.setMaxLatency(2000000);                // 2 ms
    qint64 bitsPerSecond = video.bandwidth();
    \endcode

    \differences
    This class is part of Nt only; Qt has no TSN support. A stream is identified by its destination
    address and port; the stream ids and MAC addresses of IEEE 802.1Qat reservations are not used.
    \enddifferences

    \sa QTsnConfiguration, QTsnCreditShaper
*/

/*!
    \enum QTsnStream::Role

    Which end of the stream a device is.

    \value Talker The device sends the stream.
    \value Listener The device receives the stream.
*/

/*!
    \variable QTsnStream::EthernetOverhead

    The bytes that Ethernet adds to each frame on the wire, beyond maxFrameSize(): the preamble and
    start delimiter (8), the header (14), the VLAN tag (4), the frame check sequence (4) and the gap
    between frames (12).
*/

/*!
    \fn QTsnStream::QTsnStream()

    Constructs an empty stream, which is not valid.
*/

/*!
    Constructs a talker stream called \a name to \a destination and \a port, with the socket priority
    \a priority, a frame of at most \a maxFrameSize bytes every \a period nanoseconds.
*/
QTsnStream::QTsnStream(const QString &name, const QHostAddress &destination, quint16 port, int priority, qint64 period,
                       int maxFrameSize)
    : m_name(name), m_destination(destination), m_port(port), m_priority(priority), m_period(period),
      m_maxFrameSize(maxFrameSize) {}

/*!
    Returns the name of the stream.
*/
QString QTsnStream::name() const { return m_name; }

/*!
    Sets the name of the stream to \a name.
*/
void QTsnStream::setName(const QString &name) { m_name = name; }

/*!
    Returns whether this device sends or receives the stream. The default is \c Talker.
*/
QTsnStream::Role QTsnStream::role() const { return m_role; }

/*!
    Sets whether this device sends or receives the stream to \a role.
*/
void QTsnStream::setRole(Role role) { m_role = role; }

/*!
    Returns the address the stream is sent to, often a multicast group.
*/
QHostAddress QTsnStream::destination() const { return m_destination; }

/*!
    Sets the address the stream is sent to to \a address.
*/
void QTsnStream::setDestination(const QHostAddress &address) { m_destination = address; }

/*!
    Returns the UDP port the stream is sent to.
*/
quint16 QTsnStream::port() const { return m_port; }

/*!
    Sets the UDP port the stream is sent to to \a port.
*/
void QTsnStream::setPort(quint16 port) { m_port = port; }

/*!
    Returns the VLAN of the stream, or -1 if it is sent untagged or on the interface's own VLAN.
*/
int QTsnStream::vlanId() const { return m_vlanId; }

/*!
    Sets the VLAN of the stream to \a id, 1 to 4094, or -1 for none.
*/
void QTsnStream::setVlanId(int id) { m_vlanId = id; }

/*!
    Returns the priority of the stream, 0 to 15: the socket priority, which the interface's priority
    map turns into a traffic class, and the PCP of its VLAN tag when it is 7 or less.
*/
int QTsnStream::priority() const { return m_priority; }

/*!
    Sets the priority of the stream to \a priority.
*/
void QTsnStream::setPriority(int priority) { m_priority = priority; }

/*!
    Returns the interval between bursts of the stream, in nanoseconds.
*/
qint64 QTsnStream::period() const { return m_period; }

/*!
    Sets the interval between bursts of the stream to \a nanoseconds.
*/
void QTsnStream::setPeriod(qint64 nanoseconds) { m_period = nanoseconds; }

/*!
    Returns the largest frame of the stream: the bytes of the Ethernet payload, with its IP and UDP headers.
*/
int QTsnStream::maxFrameSize() const { return m_maxFrameSize; }

/*!
    Sets the largest frame of the stream to \a bytes.
*/
void QTsnStream::setMaxFrameSize(int bytes) { m_maxFrameSize = bytes; }

/*!
    Returns how many frames the stream sends each period. The default is 1.
*/
int QTsnStream::framesPerPeriod() const { return m_framesPerPeriod; }

/*!
    Sets how many frames the stream sends each period to \a frames.
*/
void QTsnStream::setFramesPerPeriod(int frames) { m_framesPerPeriod = frames; }

/*!
    Returns the latency the stream must be delivered within, in nanoseconds, or 0 if none was set.
*/
qint64 QTsnStream::maxLatency() const { return m_maxLatency; }

/*!
    Sets the latency the stream must be delivered within to \a nanoseconds.
*/
void QTsnStream::setMaxLatency(qint64 nanoseconds) { m_maxLatency = nanoseconds; }

/*!
    Returns \c true if the stream has a period, a frame size and a number of frames, and a priority
    from 0 to 15, and a VLAN, if it has one, from 1 to 4094.
*/
bool QTsnStream::isValid() const {
    return m_period > 0 && m_maxFrameSize > 0 && m_framesPerPeriod > 0 && m_priority >= 0 && m_priority <= 15 &&
           (m_vlanId == -1 || (m_vlanId >= 1 && m_vlanId <= 4094)) && m_maxLatency >= 0;
}

/*!
    Returns the bandwidth that the stream takes on a link, in bits per second, with the Ethernet
    overhead of each frame. Returns 0 if the stream is not valid.

    \sa EthernetOverhead
*/
qint64 QTsnStream::bandwidth() const {
    if (!isValid())
        return 0;
    const qint64 bits = static_cast<qint64>(m_maxFrameSize + EthernetOverhead) * 8 * m_framesPerPeriod;
    return (bits * NanosecondsPerSecond + m_period - 1) / m_period;
}

/*!
    Returns how long the frames of one period take on a link of \a linkSpeed megabits per second, in
    nanoseconds, with the Ethernet overhead: the shortest gate window that carries the stream.
    Returns 0 if the stream is not valid or \a linkSpeed is not positive.
*/
qint64 QTsnStream::transmissionTime(qint64 linkSpeed) const {
    if (!isValid() || linkSpeed <= 0)
        return 0;
    const qint64 bits = static_cast<qint64>(m_maxFrameSize + EthernetOverhead) * 8 * m_framesPerPeriod;
    return (bits * 1000 + linkSpeed - 1) / linkSpeed;
}
