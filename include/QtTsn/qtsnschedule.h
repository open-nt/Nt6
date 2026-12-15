// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>

class QTsnSchedule {
public:
    enum Command { SetGates, SetAndHold, SetAndRelease };

    struct Entry {
        Command command = SetGates;
        quint32 gateMask = 0;
        qint64 interval = 0;

        friend bool operator==(const Entry &a, const Entry &b) noexcept {
            return a.command == b.command && a.gateMask == b.gateMask && a.interval == b.interval;
        }
        friend bool operator!=(const Entry &a, const Entry &b) noexcept { return !(a == b); }
    };

    QTsnSchedule() = default;

    qint64 baseTime() const;
    void setBaseTime(qint64 nanoseconds);
    qint64 cycleTime() const;
    void setCycleTime(qint64 nanoseconds);
    qint64 cycleTimeExtension() const;
    void setCycleTimeExtension(qint64 nanoseconds);

    QList<Entry> entries() const;
    void setEntries(const QList<Entry> &entries);
    void appendEntry(quint32 gateMask, qint64 interval, Command command = SetGates);
    void clear();
    bool isEmpty() const;

    bool isValid() const;
    qint64 effectiveCycleTime() const;
    qint64 gateOpenTime(int trafficClass) const;
    double utilization(int trafficClass) const;
    qint64 nextGateOpen(int trafficClass, qint64 time, qint64 *windowEnd = nullptr) const;

    friend bool operator==(const QTsnSchedule &a, const QTsnSchedule &b) noexcept {
        return a.m_baseTime == b.m_baseTime && a.m_cycleTime == b.m_cycleTime &&
               a.m_cycleTimeExtension == b.m_cycleTimeExtension && a.m_entries == b.m_entries;
    }
    friend bool operator!=(const QTsnSchedule &a, const QTsnSchedule &b) noexcept { return !(a == b); }

private:
    QList<Entry> m_entries;
    qint64 m_baseTime = 0;
    qint64 m_cycleTime = 0;
    qint64 m_cycleTimeExtension = 0;
};
