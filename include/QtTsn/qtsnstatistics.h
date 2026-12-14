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
    static void raise(std::atomic<qint64> &maximum, qint64 value) noexcept;

    std::atomic<quint64> m_cycles{0};
    std::atomic<quint64> m_missedCycles{0};
    std::atomic<quint64> m_framesSent{0};
    std::atomic<quint64> m_framesReceived{0};
    std::atomic<quint64> m_launchTimeErrors{0};
    std::atomic<qint64> m_lastWakeLatency{0};
    std::atomic<qint64> m_maxWakeLatency{0};
    std::atomic<qint64> m_maxReceiveLatency{0};
};
