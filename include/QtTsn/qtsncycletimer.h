// MIT License - see LICENSE
#pragma once

#include <QtTsn/qtsnclock.h>

class QTsnStatistics;

class QTsnCycleTimer {
public:
    explicit QTsnCycleTimer(const QTsnClock &clock = QTsnClock());

    void setClock(const QTsnClock &clock);
    QTsnClock clock() const;
    void setCycleTime(qint64 nanoseconds);
    qint64 cycleTime() const;
    void setBaseTime(qint64 nanoseconds);
    qint64 baseTime() const;
    void setPhaseOffset(qint64 nanoseconds);
    qint64 phaseOffset() const;
    void setStatistics(QTsnStatistics *statistics);
    QTsnStatistics *statistics() const;

    static qint64 nextCycleStart(qint64 time, qint64 baseTime, qint64 cycleTime);

    qint64 waitForNextCycle();
    void restart();

    quint64 cycleCount() const;
    quint64 missedCycles() const;
    qint64 lastWakeLatency() const;
    qint64 maxWakeLatency() const;
    void resetStatistics();

private:
    QTsnClock m_clock;
    QTsnStatistics *m_statistics = nullptr;
    qint64 m_cycleTime = 1000000;
    qint64 m_baseTime = 0;
    qint64 m_phaseOffset = 0;
    qint64 m_next = -1;
    quint64 m_cycles = 0;
    quint64 m_missed = 0;
    qint64 m_lastLatency = 0;
    qint64 m_maxLatency = 0;
};
