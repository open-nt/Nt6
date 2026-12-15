// MIT License - see LICENSE
#include <QtTsn/qtsnstreamfilter.h>

#include <QtCore/qstringlist.h>

/*!
    \class QTsnStreamFilter
    \brief The QTsnStreamFilter class filters and polices one stream as it arrives (IEEE 802.1Qci).
    \since 6.3

    Per-stream filtering and policing (PSFP) protects a network from a talker that sends too much,
    too big or at the wrong time. A filter picks out the frames of one stream as they arrive on a
    port, by destination address and UDP port, or by VLAN and priority, and then:

    \list
    \li passes them only while its \e{stream gate} is open, on a schedule of its own that repeats
        every cycle, like the gates of a QTsnSchedule but for arriving frames. An open entry can give
        the frames an internal priority, and a limit to the bytes that pass in it;
    \li measures them with a \e{flow meter}, a token bucket of rate() and burst(), and drops what
        exceeds it;
    \li drops frames longer than maxSdu().
    \endlist

    forStream() makes a filter that lets a QTsnStream through at the rate it promised:

    \code
    QTsnStream control(QStringLiteral("control"), QHostAddress(QStringLiteral("239.0.0.1")), 7000, 3,
                       1000000, 128);                         // a 128-byte frame every millisecond
    QTsnStreamFilter filter = QTsnStreamFilter::forStream(control);
    filter.setGateCycleTime(1000000);                         // open for the first 100 us of each ms
    filter.appendGateEntry(true, 100000);
    filter.appendGateEntry(false, 900000);
    config.setStreamFilters({filter});
    \endcode

    On Linux, QTsnInterface::apply() installs each filter as a \c flower filter on the ingress of
    the \c clsact qdisc, with a \c gate action for the stream gate and a \c police action for the
    flow meter and the size limit. Drivers that implement PSFP in hardware, such as those of the
    Microchip LAN966x and LAN969x switches and the NXP ENETC and NETC, take them over; with
    setHardwareOnly() the kernel refuses a filter the hardware cannot run instead of running it in
    software. Some of these drivers want the filters in a chain of their own: see chain().

    \differences
    This class is part of Nt only; Qt has no TSN support. Streams are identified by destination
    address, UDP port, VLAN and priority (the \e{IP stream identification} and \e{active destination
    MAC and VLAN stream identification} of IEEE 802.1CB); stream handles are not exposed. On
    Zephyr, whose drivers offer no PSFP, a configuration with stream filters is refused.
    \enddifferences

    \sa QTsnConfiguration::setStreamFilters(), QTsnStream
*/

/*!
    \class QTsnStreamFilter::GateEntry
    \inmodule NtTsn
    \brief One entry of a stream gate's schedule: open or closed for \c interval nanoseconds.
*/

/*!
    \variable QTsnStreamFilter::GateEntry::open
    Whether the gate lets frames through during the entry.
*/

/*!
    \variable QTsnStreamFilter::GateEntry::interval
    How long the entry lasts, in nanoseconds.
*/

/*!
    \variable QTsnStreamFilter::GateEntry::internalPriority
    The priority that frames passing during the entry are given inside the bridge, 0 to 7, or -1 to
    keep their own.
*/

/*!
    \variable QTsnStreamFilter::GateEntry::maxOctets
    How many bytes may pass during the entry, or -1 for no limit.
*/

/*!
    \fn QTsnStreamFilter::QTsnStreamFilter()

    Constructs an empty filter, which matches nothing and is not valid.
*/

/*!
    Returns a filter for the frames of \a stream: it matches the stream's destination, port and
    VLAN (and the stream's priority when it has a VLAN), its flow meter lets through the stream's
    bandwidth with a burst of one period's frames, and it drops frames longer than the stream's
    largest datagram with its IP and UDP headers. It has no stream gate.
*/
QTsnStreamFilter QTsnStreamFilter::forStream(const QTsnStream &stream) {
    QTsnStreamFilter f;
    f.m_name = stream.name();
    f.m_destination = stream.destination();
    f.m_port = stream.port();
    f.m_vlanId = stream.vlanId();
    if (f.m_vlanId != -1)
        f.m_priority = stream.priority() & 7;
    f.m_rate = (stream.bandwidth() + 999) / 1000;
    f.m_burst = static_cast<qint64>(stream.framesPerPeriod()) * (stream.maxFrameSize() + QTsnStream::EthernetOverhead);
    const int headers = stream.destination().protocol() == QAbstractSocket::IPv6Protocol ? 48 : 28;
    f.m_maxSdu = stream.maxFrameSize() > 0 ? stream.maxFrameSize() + headers : 0;
    return f;
}

/*!
    Returns the name of the filter, for messages; usually the name of its stream.
*/
QString QTsnStreamFilter::name() const { return m_name; }

/*!
    Sets the name of the filter to \a name.
*/
void QTsnStreamFilter::setName(const QString &name) { m_name = name; }

/*!
    Returns the destination address that the filter matches, or a null address to match any.
*/
QHostAddress QTsnStreamFilter::destination() const { return m_destination; }

/*!
    Matches frames to \a address, or to any address if it is null.
*/
void QTsnStreamFilter::setDestination(const QHostAddress &address) { m_destination = address; }

/*!
    Returns the UDP destination port that the filter matches, or 0 to match any.
*/
quint16 QTsnStreamFilter::port() const { return m_port; }

/*!
    Matches UDP datagrams to \a port, or any datagram if it is 0. A port needs a destination address.
*/
void QTsnStreamFilter::setPort(quint16 port) { m_port = port; }

/*!
    Returns the VLAN id that the filter matches, or -1 to match frames without regard to VLAN.
*/
int QTsnStreamFilter::vlanId() const { return m_vlanId; }

/*!
    Matches frames tagged with VLAN \a id, 1 to 4094, or any frame if it is -1.
*/
void QTsnStreamFilter::setVlanId(int id) { m_vlanId = id; }

/*!
    Returns the priority (the PCP of the VLAN tag) that the filter matches, or -1 to match any.
*/
int QTsnStreamFilter::priority() const { return m_priority; }

/*!
    Matches frames whose VLAN tag has priority \a priority, 0 to 7, or any priority if it is -1. A
    priority needs a VLAN id.
*/
void QTsnStreamFilter::setPriority(int priority) { m_priority = priority; }

/*!
    Returns when the stream gate's first cycle starts, in nanoseconds of TAI.
*/
qint64 QTsnStreamFilter::gateBaseTime() const { return m_baseTime; }

/*!
    Sets the start of the stream gate's first cycle to \a nanoseconds of TAI. A time in the past
    starts the schedule at the next whole cycle.
*/
void QTsnStreamFilter::setGateBaseTime(qint64 nanoseconds) { m_baseTime = nanoseconds; }

/*!
    Returns the stream gate's cycle time, or 0 if it is the sum of the entries' intervals.
*/
qint64 QTsnStreamFilter::gateCycleTime() const { return m_cycleTime; }

/*!
    Sets the stream gate's cycle time to \a nanoseconds; 0 makes it the sum of the intervals.
*/
void QTsnStreamFilter::setGateCycleTime(qint64 nanoseconds) { m_cycleTime = nanoseconds; }

/*!
    Returns how long the last entry of a cycle may be extended when a new schedule starts.
*/
qint64 QTsnStreamFilter::gateCycleTimeExtension() const { return m_cycleTimeExtension; }

/*!
    Sets the cycle time extension of the stream gate to \a nanoseconds.
*/
void QTsnStreamFilter::setGateCycleTimeExtension(qint64 nanoseconds) { m_cycleTimeExtension = nanoseconds; }

/*!
    Returns the entries of the stream gate's schedule. Without entries the filter has no gate and
    lets the stream through at any time.
*/
QList<QTsnStreamFilter::GateEntry> QTsnStreamFilter::gateEntries() const { return m_entries; }

/*!
    Sets the entries of the stream gate's schedule to \a entries.
*/
void QTsnStreamFilter::setGateEntries(const QList<GateEntry> &entries) { m_entries = entries; }

/*!
    Appends an entry that keeps the gate \a open, or closed, for \a interval nanoseconds, gives the
    frames that pass the internal priority \a internalPriority (-1 keeps theirs) and lets at most
    \a maxOctets bytes through (-1 for no limit).
*/
void QTsnStreamFilter::appendGateEntry(bool open, qint64 interval, int internalPriority, qint64 maxOctets) {
    m_entries.append(GateEntry{open, interval, internalPriority, maxOctets});
}

/*!
    Returns \c true if the filter has a stream gate, that is, gate entries.
*/
bool QTsnStreamFilter::hasGate() const { return !m_entries.isEmpty(); }

/*!
    Returns the cycle time of the stream gate: gateCycleTime(), or the sum of the intervals if it is 0.
*/
qint64 QTsnStreamFilter::effectiveGateCycleTime() const {
    if (m_cycleTime > 0)
        return m_cycleTime;
    qint64 sum = 0;
    for (const GateEntry &e : m_entries)
        sum += e.interval;
    return sum;
}

/*!
    Returns the rate of the flow meter, in kbit/s, or 0 if the filter has no flow meter.
*/
qint64 QTsnStreamFilter::rate() const { return m_rate; }

/*!
    Sets the rate of the flow meter to \a kbitsPerSecond; frames beyond it, after the burst, are
    dropped. 0 removes the flow meter.
*/
void QTsnStreamFilter::setRate(qint64 kbitsPerSecond) { m_rate = kbitsPerSecond; }

/*!
    Returns how many bytes the flow meter lets through at once, beyond its rate.
*/
qint64 QTsnStreamFilter::burst() const { return m_burst; }

/*!
    Sets the burst of the flow meter to \a bytes: the size of its token bucket.
*/
void QTsnStreamFilter::setBurst(qint64 bytes) { m_burst = bytes; }

/*!
    Returns the largest service data unit that the filter lets through, in bytes, or 0 for no
    limit. The service data unit is what the Ethernet frame carries: the IP packet of a datagram.
*/
int QTsnStreamFilter::maxSdu() const { return m_maxSdu; }

/*!
    Drops frames that carry more than \a bytes, or none if it is 0.
*/
void QTsnStreamFilter::setMaxSdu(int bytes) { m_maxSdu = bytes; }

/*!
    Returns \c true if the filter has a flow meter or a size limit.
*/
bool QTsnStreamFilter::hasFlowMeter() const { return m_rate > 0 || m_maxSdu > 0; }

/*!
    Returns the tc chain that the filter is installed in; 0 by default.
*/
int QTsnStreamFilter::chain() const { return m_chain; }

/*!
    Installs the filter in tc chain \a chain. Drivers that run PSFP in hardware may take filters with
    a gate and a meter only in a chain of their own, as their documentation says (for the Microchip
    LAN966x the chain of its ingress stream filtering stage); the filters of chain 0 run on every
    driver in software.
*/
void QTsnStreamFilter::setChain(int chain) { m_chain = chain; }

/*!
    Returns \c true if the filter must run in hardware.
*/
bool QTsnStreamFilter::isHardwareOnly() const { return m_hardwareOnly; }

/*!
    Sets whether the filter must run in hardware to \a hardwareOnly. If it must, apply() fails when
    the driver cannot offload it (tc's \c skip_sw); otherwise the kernel runs it in software when
    the driver does not.
*/
void QTsnStreamFilter::setHardwareOnly(bool hardwareOnly) { m_hardwareOnly = hardwareOnly; }

/*!
    Returns a list of what is wrong with the filter, or an empty list.
*/
QStringList QTsnStreamFilter::validate() const {
    QStringList problems;
    const QString who =
        m_name.isEmpty() ? QStringLiteral("a stream filter") : QStringLiteral("stream filter \"%1\"").arg(m_name);
    if (m_destination.isNull() && m_vlanId == -1)
        problems << QStringLiteral("%1 matches no destination and no VLAN").arg(who);
    if (!m_destination.isNull() && m_destination.protocol() != QAbstractSocket::IPv4Protocol &&
        m_destination.protocol() != QAbstractSocket::IPv6Protocol)
        problems << QStringLiteral("%1 has a destination that is not an IP address").arg(who);
    if (m_port != 0 && m_destination.isNull())
        problems << QStringLiteral("%1 matches a port but no destination").arg(who);
    if (m_vlanId != -1 && (m_vlanId < 1 || m_vlanId > 4094))
        problems << QStringLiteral("%1 has VLAN %2; it must be 1 to 4094").arg(who).arg(m_vlanId);
    if (m_priority != -1 && (m_priority < 0 || m_priority > 7))
        problems << QStringLiteral("%1 has priority %2; it must be 0 to 7").arg(who).arg(m_priority);
    if (m_priority != -1 && m_vlanId == -1)
        problems << QStringLiteral("%1 matches a priority but no VLAN").arg(who);
    qint64 sum = 0;
    for (const GateEntry &e : m_entries) {
        if (e.interval <= 0 || e.interval > 0xffffffffLL)
            problems << QStringLiteral("%1 has a gate entry of %2 ns").arg(who).arg(e.interval);
        if (e.internalPriority < -1 || e.internalPriority > 7)
            problems
                << QStringLiteral("%1 has a gate entry with internal priority %2").arg(who).arg(e.internalPriority);
        if (e.maxOctets < -1 || e.maxOctets > 0x7fffffff)
            problems << QStringLiteral("%1 has a gate entry with a byte limit of %2").arg(who).arg(e.maxOctets);
        sum += e.interval;
    }
    if (!m_entries.isEmpty()) {
        if (m_cycleTime < 0 || (m_cycleTime > 0 && m_cycleTime < sum))
            problems
                << QStringLiteral("%1 has a gate cycle of %2 ns, shorter than its entries").arg(who).arg(m_cycleTime);
        if (m_baseTime < 0 || m_cycleTimeExtension < 0)
            problems << QStringLiteral("%1 has a negative gate time").arg(who);
    } else if (m_cycleTime || m_cycleTimeExtension) {
        problems << QStringLiteral("%1 has a gate cycle but no gate entries").arg(who);
    }
    if (m_rate < 0 || m_burst < 0 || m_maxSdu < 0)
        problems << QStringLiteral("%1 has a negative rate, burst or size").arg(who);
    if (m_rate > 0 && m_burst <= 0)
        problems << QStringLiteral("%1 has a rate but no burst").arg(who);
    if (m_burst > 0x7fffffff)
        problems << QStringLiteral("%1 has a burst over 2 GB").arg(who);
    if (m_chain < 0)
        problems << QStringLiteral("%1 has chain %2").arg(who).arg(m_chain);
    if (m_entries.isEmpty() && !hasFlowMeter())
        problems << QStringLiteral("%1 has no gate, no flow meter and no size limit").arg(who);
    return problems;
}

/*!
    Returns \c true if validate() finds nothing wrong.
*/
bool QTsnStreamFilter::isValid() const { return validate().isEmpty(); }
