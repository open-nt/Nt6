// MIT License - see LICENSE
#include <QtTsn/qtsnschedule.h>

#include <limits>

/*!
    \class QTsnSchedule
    \brief The QTsnSchedule class is the gate control list of a time-aware shaper (IEEE 802.1Qbv).
    \since 6.3

    Each traffic class of an interface has a gate, and a frame of a class leaves only while its gate
    is open. The schedule is a list of entries, each opening some gates (bit \e n of the gate mask is
    traffic class \e n) for an interval; the list repeats every cycle from a base time that all
    devices share. A window for the time-critical class only, with the other gates closed, means its
    frames never wait behind others:

    \code
    QTsnSchedule schedule;
    schedule.setBaseTime(0);
    schedule.appendEntry(0x1, 100000);    // 100 us: traffic class 0 only (control loop)
    schedule.appendEntry(0x2, 300000);    // 300 us: traffic class 1 (video)
    schedule.appendEntry(0xc, 600000);    // 600 us: classes 2 and 3 (everything else)
    // a cycle of 1 ms
    qint64 next = schedule.nextGateOpen(0, clock.now());
    \endcode

    QTsnInterface::apply() installs it as the schedule of a Linux \c taprio qdisc.

    \differences
    This class is part of Nt only; Qt has no TSN support. Intervals are limited to 32 bits of
    nanoseconds, as taprio takes them.
    \enddifferences

    \sa QTsnConfiguration, QTsnCycleTimer
*/

/*!
    \enum QTsnSchedule::Command

    What an entry does, as IEEE 802.1Q and taprio name it.

    \value SetGates Sets the gates to the entry's mask.
    \value SetAndHold Sets the gates and holds preemptible frames (IEEE 802.1Qbu).
    \value SetAndRelease Sets the gates and releases preemptible frames.
*/

/*!
    \class QTsnSchedule::Entry
    \inmodule NtTsn
    \brief One entry of a gate control list: a command, the gates it opens and how long it lasts.

    \c gateMask has bit \e n set for each traffic class \e n whose gate is open, and \c interval
    is in nanoseconds.
*/

/*!
    \variable QTsnSchedule::Entry::command
    What the entry does; \c SetGates by default.
*/

/*!
    \variable QTsnSchedule::Entry::gateMask
    The gates that are open: bit \e n for traffic class \e n.
*/

/*!
    \variable QTsnSchedule::Entry::interval
    How long the entry lasts, in nanoseconds.
*/

/*!
    \fn QTsnSchedule::QTsnSchedule()

    Constructs an empty schedule.
*/

/*!
    Returns the time at which the schedule starts, in nanoseconds since the TAI epoch. A base time in
    the past starts the schedule at the next whole cycle after it.
*/
qint64 QTsnSchedule::baseTime() const { return m_baseTime; }

/*!
    Sets the base time to \a nanoseconds.
*/
void QTsnSchedule::setBaseTime(qint64 nanoseconds) { m_baseTime = nanoseconds; }

/*!
    Returns the cycle time that was set, or 0 if the cycle is the sum of the intervals.

    \sa effectiveCycleTime()
*/
qint64 QTsnSchedule::cycleTime() const { return m_cycleTime; }

/*!
    Sets the cycle time to \a nanoseconds; 0 makes it the sum of the intervals. A longer cycle leaves
    the gates of the last entry open until it ends; a shorter one cuts the list.
*/
void QTsnSchedule::setCycleTime(qint64 nanoseconds) { m_cycleTime = nanoseconds; }

/*!
    Returns the time by which a cycle may be stretched when a new schedule takes over, in nanoseconds.
*/
qint64 QTsnSchedule::cycleTimeExtension() const { return m_cycleTimeExtension; }

/*!
    Sets the cycle time extension to \a nanoseconds.
*/
void QTsnSchedule::setCycleTimeExtension(qint64 nanoseconds) { m_cycleTimeExtension = nanoseconds; }

/*!
    Returns the entries of the schedule, in order.
*/
QList<QTsnSchedule::Entry> QTsnSchedule::entries() const { return m_entries; }

/*!
    Sets the entries of the schedule to \a entries.
*/
void QTsnSchedule::setEntries(const QList<Entry> &entries) { m_entries = entries; }

/*!
    Appends an entry that applies \a command with the gates of \a gateMask open for \a interval nanoseconds.
*/
void QTsnSchedule::appendEntry(quint32 gateMask, qint64 interval, Command command) {
    m_entries.append(Entry{command, gateMask, interval});
}

/*!
    Removes all entries; the times are kept.
*/
void QTsnSchedule::clear() { m_entries.clear(); }

/*!
    Returns \c true if the schedule has no entries.
*/
bool QTsnSchedule::isEmpty() const { return m_entries.isEmpty(); }

/*!
    Returns \c true if the schedule has entries, each interval is positive and fits in 32 bits, the
    base time and extension are not negative, and the cycle time is 0 or at least the sum of the intervals.
*/
bool QTsnSchedule::isValid() const {
    if (m_entries.isEmpty() || m_baseTime < 0 || m_cycleTime < 0 || m_cycleTimeExtension < 0)
        return false;
    qint64 sum = 0;
    for (const Entry &e : m_entries) {
        if (e.interval <= 0 || e.interval > static_cast<qint64>(std::numeric_limits<quint32>::max()))
            return false;
        sum += e.interval;
    }
    return m_cycleTime == 0 || m_cycleTime >= sum;
}

/*!
    Returns the length of a cycle: cycleTime() if it was set, otherwise the sum of the intervals.
*/
qint64 QTsnSchedule::effectiveCycleTime() const {
    if (m_cycleTime > 0)
        return m_cycleTime;
    qint64 sum = 0;
    for (const Entry &e : m_entries)
        sum += e.interval;
    return sum;
}

/*!
    Returns how long the gate of \a trafficClass is open in each cycle, in nanoseconds. Time after the
    last entry, up to a longer cycle time, counts with the gates of the last entry.
*/
qint64 QTsnSchedule::gateOpenTime(int trafficClass) const {
    if (trafficClass < 0 || trafficClass > 31)
        return 0;
    const quint32 bit = 1U << trafficClass;
    const qint64 cycle = effectiveCycleTime();
    qint64 open = 0;
    qint64 at = 0;
    for (qsizetype i = 0; i < m_entries.size() && at < cycle; ++i) {
        const Entry &e = m_entries.at(i);
        const bool last = i == m_entries.size() - 1;
        const qint64 length = last ? cycle - at : qMin(e.interval, cycle - at);
        if (e.gateMask & bit)
            open += length;
        at += length;
    }
    return open;
}

/*!
    Returns the share of each cycle, from 0 to 1, in which the gate of \a trafficClass is open.
*/
double QTsnSchedule::utilization(int trafficClass) const {
    const qint64 cycle = effectiveCycleTime();
    return cycle > 0 ? static_cast<double>(gateOpenTime(trafficClass)) / static_cast<double>(cycle) : 0.0;
}

/*!
    Returns the earliest time at or after \a time at which the gate of \a trafficClass is open, in
    nanoseconds since the TAI epoch, and stores the end of that window in \a windowEnd when it is not
    null. A talker that sets this as the launch time of a frame has it sent at the start of its window.
    Returns -1 if the gate never opens or the schedule is not valid.
*/
qint64 QTsnSchedule::nextGateOpen(int trafficClass, qint64 time, qint64 *windowEnd) const {
    const qint64 cycle = effectiveCycleTime();
    if (!isValid() || cycle <= 0 || gateOpenTime(trafficClass) == 0)
        return -1;
    const quint32 bit = 1U << trafficClass;
    const qint64 since = time - m_baseTime;
    qint64 cycles = since / cycle;
    if (since < 0 && since % cycle != 0)
        --cycles;
    // Look through this cycle and the next one, for a window that ends after `time`.
    for (int pass = 0; pass < 2; ++pass) {
        const qint64 start = m_baseTime + (cycles + pass) * cycle;
        qint64 at = start;
        qint64 openAt = -1;
        for (qsizetype i = 0; i < m_entries.size() && at < start + cycle; ++i) {
            const Entry &e = m_entries.at(i);
            const bool last = i == m_entries.size() - 1;
            const qint64 end = last ? start + cycle : qMin(at + e.interval, start + cycle);
            if (e.gateMask & bit) {
                if (openAt < 0)
                    openAt = at;
                // A window runs on through entries that keep the gate open.
                const bool continues = !last && (m_entries.at(i + 1).gateMask & bit);
                if (!continues && end > time) {
                    if (windowEnd)
                        *windowEnd = end;
                    return qMax(openAt, time);
                }
                if (!continues)
                    openAt = -1;
            }
            at = end;
        }
    }
    return -1;
}
