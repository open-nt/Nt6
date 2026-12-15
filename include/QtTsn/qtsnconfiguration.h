// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtTsn/qtsncreditshaper.h>
#include <QtTsn/qtsnschedule.h>
#include <QtTsn/qtsnstream.h>
#include <QtTsn/qtsnstreamfilter.h>

class QTsnConfiguration {
public:
    enum Offload { SoftwareScheduling, TxTimeAssist, FullOffload };

    struct QueueRange {
        int count = 1;
        int offset = 0;

        friend bool operator==(const QueueRange &a, const QueueRange &b) noexcept {
            return a.count == b.count && a.offset == b.offset;
        }
        friend bool operator!=(const QueueRange &a, const QueueRange &b) noexcept { return !(a == b); }
    };

    struct LaunchTime {
        int trafficClass = 0;
        qint64 delta = 0;
        bool deadlineMode = false;
        bool offload = false;

        friend bool operator==(const LaunchTime &a, const LaunchTime &b) noexcept {
            return a.trafficClass == b.trafficClass && a.delta == b.delta && a.deadlineMode == b.deadlineMode &&
                   a.offload == b.offload;
        }
        friend bool operator!=(const LaunchTime &a, const LaunchTime &b) noexcept { return !(a == b); }
    };

    struct FramePreemption {
        quint32 preemptibleClasses = 0;
        bool verify = true;
        int minFragmentSize = 60;
        int verifyTime = 10;

        friend bool operator==(const FramePreemption &a, const FramePreemption &b) noexcept {
            return a.preemptibleClasses == b.preemptibleClasses && a.verify == b.verify &&
                   a.minFragmentSize == b.minFragmentSize && a.verifyTime == b.verifyTime;
        }
        friend bool operator!=(const FramePreemption &a, const FramePreemption &b) noexcept { return !(a == b); }
    };

    QTsnConfiguration();

    static QTsnConfiguration fromJson(const QByteArray &json, QString *errorString = nullptr);
    QByteArray toJson() const;
    static QTsnConfiguration fromYang(const QByteArray &json, const QString &interfaceName = QString(),
                                      QString *errorString = nullptr);
    QByteArray toYang() const;

    QString interfaceName() const;
    void setInterfaceName(const QString &name);
    int trafficClassCount() const;
    void setTrafficClassCount(int count);
    QList<int> priorityMap() const;
    void setPriorityMap(const QList<int> &map);
    int trafficClassForPriority(int priority) const;
    QList<QueueRange> queues() const;
    void setQueues(const QList<QueueRange> &queues);
    Offload offload() const;
    void setOffload(Offload offload);
    qint64 txTimeDelay() const;
    void setTxTimeDelay(qint64 nanoseconds);
    QTsnSchedule schedule() const;
    void setSchedule(const QTsnSchedule &schedule);
    QList<LaunchTime> launchTimes() const;
    void setLaunchTimes(const QList<LaunchTime> &launchTimes);
    QMap<int, QTsnCreditShaper> creditShapers() const;
    void setCreditShaper(int trafficClass, const QTsnCreditShaper &shaper);
    void removeCreditShaper(int trafficClass);
    FramePreemption framePreemption() const;
    void setFramePreemption(const FramePreemption &preemption);
    bool isPreemptible(int trafficClass) const;

    QList<int> maxSdu() const;
    void setMaxSdu(const QList<int> &bytes);
    int maxSdu(int trafficClass) const;

    QList<QTsnStreamFilter> streamFilters() const;
    void setStreamFilters(const QList<QTsnStreamFilter> &filters);

    QList<QTsnStream> streams() const;
    void setStreams(const QList<QTsnStream> &streams);

    QStringList validate() const;
    bool isValid() const;

    friend bool operator==(const QTsnConfiguration &a, const QTsnConfiguration &b) noexcept;
    friend bool operator!=(const QTsnConfiguration &a, const QTsnConfiguration &b) noexcept { return !(a == b); }

private:
    QString m_interface;
    QList<int> m_priorityMap;
    QList<QueueRange> m_queues;
    QTsnSchedule m_schedule;
    QList<LaunchTime> m_launchTimes;
    QMap<int, QTsnCreditShaper> m_shapers;
    QList<QTsnStream> m_streams;
    QList<int> m_maxSdu;
    QList<QTsnStreamFilter> m_filters;
    FramePreemption m_preemption;
    qint64 m_txTimeDelay = 0;
    int m_trafficClasses = 1;
    Offload m_offload = SoftwareScheduling;
};
