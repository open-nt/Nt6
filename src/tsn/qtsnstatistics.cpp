// MIT License - see LICENSE
#include <QtTsn/qtsnstatistics.h>

#include <limits>

/*!
    \class QTsnStatistics
    \brief The QTsnStatistics class counts what a real-time thread did, for the event loop to read.
    \since 6.3

    The real-time thread of a TSN application must not lock, allocate or emit signals, yet the
    application wants to show how it is doing. QTsnStatistics is a set of atomic counters that the
    real-time thread writes with the record functions, and that a QTsnMonitor, or any other thread,
    reads with snapshot(). Writing takes a few atomic operations and never blocks.

    \code
    QTsnStatistics statistics;               // outlives both threads
    timer.setStatistics(&statistics);        // QTsnCycleTimer records each cycle
    monitor.setStatistics(&statistics);      // QTsnMonitor reads it from the event loop

    // Real-time thread, after each frame
    statistics.recordSent();
    statistics.recordLaunchTimeErrors(static_cast<quint64>(socket.takeLaunchTimeErrors()));
    \endcode

    A snapshot is not taken atomically as a whole: a counter that changes while it is read may be
    one cycle ahead of another.

    On a processor without lock-free 64-bit atomics, such as the Cortex-M7 of the i.MX RT1170, the
    counters are 32 bits wide: they wrap after about 4.3 billion events, and latencies are capped
    at about 2.1 seconds.

    \differences
    This class is part of Nt only; Qt has no TSN support.
    \enddifferences

    \sa QTsnMonitor, QTsnCycleTimer
*/

/*!
    \class QTsnStatistics::Snapshot
    \inmodule NtTsn
    \brief The counters of a QTsnStatistics at one moment.

    \c cycles, \c missedCycles, \c framesSent, \c framesReceived and \c launchTimeErrors count
    since the statistics were made or reset. \c lastWakeLatency, \c maxWakeLatency and
    \c maxReceiveLatency are in nanoseconds.
*/

/*!
    \variable QTsnStatistics::Snapshot::cycles
    The cycles that the cycle timer returned.
*/

/*!
    \variable QTsnStatistics::Snapshot::missedCycles
    The cycles that were skipped because the thread woke too late.
*/

/*!
    \variable QTsnStatistics::Snapshot::framesSent
    The frames that were sent.
*/

/*!
    \variable QTsnStatistics::Snapshot::framesReceived
    The frames that were received.
*/

/*!
    \variable QTsnStatistics::Snapshot::launchTimeErrors
    The frames that the kernel dropped because their launch time had passed or was not valid.
*/

/*!
    \variable QTsnStatistics::Snapshot::lastWakeLatency
    How late the thread woke the last time, in nanoseconds.
*/

/*!
    \variable QTsnStatistics::Snapshot::maxWakeLatency
    The latest the thread woke, in nanoseconds.
*/

/*!
    \variable QTsnStatistics::Snapshot::maxReceiveLatency
    The longest a received frame took to arrive, in nanoseconds.
*/

/*!
    \fn QTsnStatistics::QTsnStatistics()

    Constructs statistics with every counter at zero.
*/

/*!
    Records a cycle whose thread woke \a wakeLatency nanoseconds late, after skipping \a missedCycles cycles.
*/
void QTsnStatistics::recordCycle(qint64 wakeLatency, quint64 missedCycles) noexcept {
    m_cycles.fetch_add(1, std::memory_order_relaxed);
    if (missedCycles)
        m_missedCycles.fetch_add(static_cast<Count>(missedCycles), std::memory_order_relaxed);
    m_lastWakeLatency.store(clamp(wakeLatency), std::memory_order_relaxed);
    raise(m_maxWakeLatency, wakeLatency);
}

/*!
    Records that \a frames frames were sent.
*/
void QTsnStatistics::recordSent(quint64 frames) noexcept {
    m_framesSent.fetch_add(static_cast<Count>(frames), std::memory_order_relaxed);
}

/*!
    Records a frame that was received, \a latency nanoseconds after it was sent, or with a \a latency
    of -1 if that is not known.
*/
void QTsnStatistics::recordReceived(qint64 latency) noexcept {
    m_framesReceived.fetch_add(1, std::memory_order_relaxed);
    if (latency >= 0)
        raise(m_maxReceiveLatency, latency);
}

/*!
    Records \a errors frames that the kernel dropped because their launch time had passed or was not
    valid, as QTsnUdpSocket::takeLaunchTimeErrors() reports them.
*/
void QTsnStatistics::recordLaunchTimeErrors(quint64 errors) noexcept {
    if (errors)
        m_launchTimeErrors.fetch_add(static_cast<Count>(errors), std::memory_order_relaxed);
}

/*!
    Returns the counters as they are now.
*/
QTsnStatistics::Snapshot QTsnStatistics::snapshot() const noexcept {
    Snapshot s;
    s.cycles = m_cycles.load(std::memory_order_relaxed);
    s.missedCycles = m_missedCycles.load(std::memory_order_relaxed);
    s.framesSent = m_framesSent.load(std::memory_order_relaxed);
    s.framesReceived = m_framesReceived.load(std::memory_order_relaxed);
    s.launchTimeErrors = m_launchTimeErrors.load(std::memory_order_relaxed);
    s.lastWakeLatency = m_lastWakeLatency.load(std::memory_order_relaxed);
    s.maxWakeLatency = m_maxWakeLatency.load(std::memory_order_relaxed);
    s.maxReceiveLatency = m_maxReceiveLatency.load(std::memory_order_relaxed);
    return s;
}

/*!
    Sets every counter back to zero.
*/
void QTsnStatistics::reset() noexcept {
    m_cycles.store(0, std::memory_order_relaxed);
    m_missedCycles.store(0, std::memory_order_relaxed);
    m_framesSent.store(0, std::memory_order_relaxed);
    m_framesReceived.store(0, std::memory_order_relaxed);
    m_launchTimeErrors.store(0, std::memory_order_relaxed);
    m_lastWakeLatency.store(0, std::memory_order_relaxed);
    m_maxWakeLatency.store(0, std::memory_order_relaxed);
    m_maxReceiveLatency.store(0, std::memory_order_relaxed);
}

QTsnStatistics::Time QTsnStatistics::clamp(qint64 value) noexcept {
    return static_cast<Time>(qBound<qint64>(std::numeric_limits<Time>::min(), value, std::numeric_limits<Time>::max()));
}

void QTsnStatistics::raise(std::atomic<Time> &maximum, qint64 value) noexcept {
    const Time v = clamp(value);
    Time current = maximum.load(std::memory_order_relaxed);
    while (v > current && !maximum.compare_exchange_weak(current, v, std::memory_order_relaxed)) {
    }
}
