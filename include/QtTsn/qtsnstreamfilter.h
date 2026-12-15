// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>
#include <QtTsn/qtsnstream.h>

class QTsnStreamFilter {
public:
    struct GateEntry {
        bool open = true;
        qint64 interval = 0;
        int internalPriority = -1;
        qint64 maxOctets = -1;

        friend bool operator==(const GateEntry &a, const GateEntry &b) noexcept {
            return a.open == b.open && a.interval == b.interval && a.internalPriority == b.internalPriority &&
                   a.maxOctets == b.maxOctets;
        }
        friend bool operator!=(const GateEntry &a, const GateEntry &b) noexcept { return !(a == b); }
    };

    QTsnStreamFilter() = default;
    static QTsnStreamFilter forStream(const QTsnStream &stream);

    QString name() const;
    void setName(const QString &name);

    QHostAddress destination() const;
    void setDestination(const QHostAddress &address);
    quint16 port() const;
    void setPort(quint16 port);
    int vlanId() const;
    void setVlanId(int id);
    int priority() const;
    void setPriority(int priority);

    qint64 gateBaseTime() const;
    void setGateBaseTime(qint64 nanoseconds);
    qint64 gateCycleTime() const;
    void setGateCycleTime(qint64 nanoseconds);
    qint64 gateCycleTimeExtension() const;
    void setGateCycleTimeExtension(qint64 nanoseconds);
    QList<GateEntry> gateEntries() const;
    void setGateEntries(const QList<GateEntry> &entries);
    void appendGateEntry(bool open, qint64 interval, int internalPriority = -1, qint64 maxOctets = -1);
    bool hasGate() const;
    qint64 effectiveGateCycleTime() const;

    qint64 rate() const;
    void setRate(qint64 kbitsPerSecond);
    qint64 burst() const;
    void setBurst(qint64 bytes);
    int maxSdu() const;
    void setMaxSdu(int bytes);
    bool hasFlowMeter() const;

    int chain() const;
    void setChain(int chain);
    bool isHardwareOnly() const;
    void setHardwareOnly(bool hardwareOnly);

    QStringList validate() const;
    bool isValid() const;

    friend bool operator==(const QTsnStreamFilter &a, const QTsnStreamFilter &b) noexcept {
        return a.m_name == b.m_name && a.m_destination == b.m_destination && a.m_port == b.m_port &&
               a.m_vlanId == b.m_vlanId && a.m_priority == b.m_priority && a.m_baseTime == b.m_baseTime &&
               a.m_cycleTime == b.m_cycleTime && a.m_cycleTimeExtension == b.m_cycleTimeExtension &&
               a.m_entries == b.m_entries && a.m_rate == b.m_rate && a.m_burst == b.m_burst &&
               a.m_maxSdu == b.m_maxSdu && a.m_chain == b.m_chain && a.m_hardwareOnly == b.m_hardwareOnly;
    }
    friend bool operator!=(const QTsnStreamFilter &a, const QTsnStreamFilter &b) noexcept { return !(a == b); }

private:
    QString m_name;
    QHostAddress m_destination;
    QList<GateEntry> m_entries;
    qint64 m_baseTime = 0;
    qint64 m_cycleTime = 0;
    qint64 m_cycleTimeExtension = 0;
    qint64 m_rate = 0;
    qint64 m_burst = 0;
    int m_vlanId = -1;
    int m_priority = -1;
    int m_maxSdu = 0;
    int m_chain = 0;
    quint16 m_port = 0;
    bool m_hardwareOnly = false;
};
