// MIT License - see LICENSE
#include <QtTsn/qtsncycletimer.h>

#include "qtsnplatform_p.h"

#include <QtTsn/qtsnstatistics.h>

using namespace QtTsnPrivate;

/*!
    \class QTsnCycleTimer
    \brief The QTsnCycleTimer class wakes a real-time thread at the start of each cycle of a TSN schedule.
    \since 6.3

    A time-aware schedule repeats every cycle, from a base time that every device on the network
    shares. QTsnCycleTimer sleeps until the next start of a cycle by a QTsnClock, so that a talker
    hands its frame to the kernel just before its gate opens, and a listener runs just after its
    frames arrive. It belongs in a thread of its own, not in an event loop: QTimer is late by however
    long the loop is busy, which is far more than a TSN cycle allows.

    \code
    QTsnCycleTimer timer;                      // CLOCK_TAI
    timer.setCycleTime(1000000);               // 1 ms, the cycle of the taprio schedule
    timer.setBaseTime(schedule.baseTime());
    timer.setPhaseOffset(-150000);             // wake 150 us before the cycle starts
    for (;;) {
        const qint64 cycle = timer.waitForNextCycle();
        socket.writeDatagram(frame, size, group, port, cycle + 20000);   // launch 20 us into the cycle
    }
    \endcode

    A timer that wakes after the next cycle has already begun skips the cycles it missed and counts
    them in missedCycles(); the thread then works on the cycle that is current. The timer records how
    late each wake-up was, and with setStatistics() it also writes everything to a QTsnStatistics that
    a QTsnMonitor reads from the event loop.

    The thread should run with a real-time policy (\c SCHED_FIFO), on a CPU of its own, with its
    memory locked, or the wake-up latency will be that of an ordinary thread.

    On Zephyr, give the thread a cooperative priority above the Ethernet driver's receive thread
    (for the main thread, \c CONFIG_MAIN_THREAD_PRIORITY; \c -15 is above the NXP ENET driver's
    \c K_PRIO_COOP(2)). A cooperative thread that is running still delays the wake-up until it
    yields, so frames that the board has to receive cost latency: on an i.MX RT1170 at a 1 ms cycle,
    the 99.9th percentile was about 5 us on a direct link, 25 us with gPTP running, and about
    1 ms on a busy office LAN. Keep the port on the TSN network, not on a general LAN.

    \differences
    This class is part of Nt only; Qt has no TSN support. On Linux a hardware clock cannot be slept
    on directly, so the timer sleeps on the system's TAI clock for the matching time; phc2sys must
    keep the two in step, and the first sleep on a thread lowers that thread's timer slack
    (\c PR_SET_TIMERSLACK) to 1 ns, as one that is not real-time would otherwise wake up to 50 us
    late. On Zephyr the timer sleeps in kernel ticks until shortly before the cycle
    (\c CONFIG_NT_TSN_SPIN_US) and then polls the PTP clock, so a finer \c
    CONFIG_SYS_CLOCK_TICKS_PER_SEC costs less CPU.
    \enddifferences

    \sa QTsnClock, QTsnSchedule, QTsnStatistics
*/

/*!
    Constructs a timer on \a clock, with a cycle of 1 ms that starts at the TAI epoch.
*/
QTsnCycleTimer::QTsnCycleTimer(const QTsnClock &clock) : m_clock(clock) {}

/*!
    Sets the clock the cycles are counted by to \a clock, and restarts the timer.
*/
void QTsnCycleTimer::setClock(const QTsnClock &clock) {
    m_clock = clock;
    restart();
}

/*!
    Returns the clock the cycles are counted by.
*/
QTsnClock QTsnCycleTimer::clock() const { return m_clock; }

/*!
    Sets the length of a cycle to \a nanoseconds, and restarts the timer. It is usually the cycle time
    of the interface's schedule, or a whole multiple of it.
*/
void QTsnCycleTimer::setCycleTime(qint64 nanoseconds) {
    m_cycleTime = nanoseconds;
    restart();
}

/*!
    Returns the length of a cycle in nanoseconds.
*/
qint64 QTsnCycleTimer::cycleTime() const { return m_cycleTime; }

/*!
    Sets the time at which the first cycle starts to \a nanoseconds since the TAI epoch, and restarts
    the timer. Cycles also start every cycleTime() before it. The default is 0.
*/
void QTsnCycleTimer::setBaseTime(qint64 nanoseconds) {
    m_baseTime = nanoseconds;
    restart();
}

/*!
    Returns the base time in nanoseconds.
*/
qint64 QTsnCycleTimer::baseTime() const { return m_baseTime; }

/*!
    Sets how far from the start of each cycle the thread wakes to \a nanoseconds: negative to wake
    before the cycle starts, as a talker does to have its frame queued in time. waitForNextCycle()
    still returns the start of the cycle.
*/
void QTsnCycleTimer::setPhaseOffset(qint64 nanoseconds) { m_phaseOffset = nanoseconds; }

/*!
    Returns the phase offset in nanoseconds.
*/
qint64 QTsnCycleTimer::phaseOffset() const { return m_phaseOffset; }

/*!
    Makes the timer record each cycle in \a statistics as well, or stop doing so if it is null. The
    statistics must outlive the timer.
*/
void QTsnCycleTimer::setStatistics(QTsnStatistics *statistics) { m_statistics = statistics; }

/*!
    Returns the statistics the timer records cycles in, or null.
*/
QTsnStatistics *QTsnCycleTimer::statistics() const { return m_statistics; }

/*!
    Returns the first start of a cycle strictly after \a time, where cycles of \a cycleTime
    nanoseconds start at \a baseTime. Returns -1 if \a cycleTime is not positive.
*/
qint64 QTsnCycleTimer::nextCycleStart(qint64 time, qint64 baseTime, qint64 cycleTime) {
    if (cycleTime <= 0)
        return -1;
    const qint64 since = time - baseTime;
    qint64 cycles = since / cycleTime; // rounded down, also before the base time
    if (since < 0 && since % cycleTime != 0)
        --cycles;
    return baseTime + (cycles + 1) * cycleTime;
}

/*!
    Sleeps until the next cycle, plus the phase offset, and returns the time at which that cycle
    starts. The first call after a restart waits for the first cycle that starts after it is called.
    Returns -1 if the clock cannot be read or slept on, or the cycle time is not positive.
*/
qint64 QTsnCycleTimer::waitForNextCycle() {
    const qint64 now = m_clock.now();
    if (now < 0 || m_cycleTime <= 0)
        return -1;
    quint64 missed = 0;
    if (m_next < 0) {
        m_next = nextCycleStart(now - m_phaseOffset, m_baseTime, m_cycleTime);
    } else if (m_next + m_phaseOffset < now - m_cycleTime) {
        // Woke more than a whole cycle late: skip to the next cycle and count every one passed over.
        const qint64 next = nextCycleStart(now - m_phaseOffset, m_baseTime, m_cycleTime);
        missed = static_cast<quint64>((next - m_next) / m_cycleTime);
        m_next = next;
    }
    // A thread late for this cycle, but by less than a whole cycle, works on it at once.
    const qint64 target = m_next + m_phaseOffset;
    if (target > now && !QtTsnPrivate::sleepUntil(*m_clock.d, target))
        return -1;
    const qint64 woke = m_clock.now();
    const qint64 latency = qMax<qint64>(0, woke - target);
    const qint64 cycle = m_next;
    m_next += m_cycleTime;
    ++m_cycles;
    m_missed += missed;
    m_lastLatency = latency;
    m_maxLatency = qMax(m_maxLatency, latency);
    if (m_statistics)
        m_statistics->recordCycle(latency, missed);
    return cycle;
}

/*!
    Forgets the cycle the timer is in, so that the next waitForNextCycle() waits for the first cycle
    that starts after it is called. Statistics are kept.
*/
void QTsnCycleTimer::restart() { m_next = -1; }

/*!
    Returns the number of cycles waitForNextCycle() has returned.
*/
quint64 QTsnCycleTimer::cycleCount() const { return m_cycles; }

/*!
    Returns the number of cycles that were skipped because the thread woke too late for them.
*/
quint64 QTsnCycleTimer::missedCycles() const { return m_missed; }

/*!
    Returns how late, in nanoseconds, the thread woke the last time.
*/
qint64 QTsnCycleTimer::lastWakeLatency() const { return m_lastLatency; }

/*!
    Returns the largest wake-up latency since the timer was made or its statistics were reset, in nanoseconds.
*/
qint64 QTsnCycleTimer::maxWakeLatency() const { return m_maxLatency; }

/*!
    Sets the cycle count, missed cycles and latencies back to zero.
*/
void QTsnCycleTimer::resetStatistics() {
    m_cycles = 0;
    m_missed = 0;
    m_lastLatency = 0;
    m_maxLatency = 0;
}
