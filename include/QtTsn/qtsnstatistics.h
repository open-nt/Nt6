// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

#include <atomic>

class QTsnStatistics {
public:
    struct Snapshot {
        quint64 cycles = 0;
        quint64 missedCycles = 0;
        quint64 framesSent = 0;
        quint64 framesReceived = 0;
        quint64 launchTimeErrors = 0;
        qint64 lastWakeLatency = 0;
        qint64 maxWakeLatency = 0;
        qint64 maxReceiveLatency = 0;
    };

    QTsnStatistics() = default;
    QTsnStatistics(const QTsnStatistics &) = delete;
    QTsnStatistics &operator=(const QTsnStatistics &) = delete;

    void recordCycle(qint64 wakeLatency, quint64 missedCycles = 0) noexcept;
    void recordSent(quint64 frames = 1) noexcept;
    void recordReceived(qint64 latency = -1) noexcept;
    void recordLaunchTimeErrors(quint64 errors) noexcept;

    Snapshot snapshot() const noexcept;
    void reset() noexcept;

private:
    // Where 64-bit atomics need a lock or a library call, as on Cortex-M, the counters are 32 bits wide.
#if ATOMIC_LLONG_LOCK_FREE == 2
    using Count = quint64;
    using Time = qint64;
#else
    using Count = quint32;
    using Time = qint32;
#endif
    static void raise(std::atomic<Time> &maximum, qint64 value) noexcept;
    static Time clamp(qint64 value) noexcept;

    std::atomic<Count> m_cycles{0};
    std::atomic<Count> m_missedCycles{0};
    std::atomic<Count> m_framesSent{0};
    std::atomic<Count> m_framesReceived{0};
    std::atomic<Count> m_launchTimeErrors{0};
    std::atomic<Time> m_lastWakeLatency{0};
    std::atomic<Time> m_maxWakeLatency{0};
    std::atomic<Time> m_maxReceiveLatency{0};
};
