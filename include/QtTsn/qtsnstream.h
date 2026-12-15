// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>

class QTsnStream {
public:
    enum Role { Talker, Listener };

    static constexpr int EthernetOverhead = 42;

    QTsnStream() = default;
    QTsnStream(const QString &name, const QHostAddress &destination, quint16 port, int priority, qint64 period,
               int maxFrameSize);

    QString name() const;
    void setName(const QString &name);
    Role role() const;
    void setRole(Role role);
    QHostAddress destination() const;
    void setDestination(const QHostAddress &address);
    quint16 port() const;
    void setPort(quint16 port);
    int vlanId() const;
    void setVlanId(int id);
    int priority() const;
    void setPriority(int priority);
    qint64 period() const;
    void setPeriod(qint64 nanoseconds);
    int maxFrameSize() const;
    void setMaxFrameSize(int bytes);
    int framesPerPeriod() const;
    void setFramesPerPeriod(int frames);
    qint64 maxLatency() const;
    void setMaxLatency(qint64 nanoseconds);

    bool isValid() const;
    qint64 bandwidth() const;
    qint64 transmissionTime(qint64 linkSpeed) const;

    friend bool operator==(const QTsnStream &a, const QTsnStream &b) noexcept {
        return a.m_name == b.m_name && a.m_role == b.m_role && a.m_destination == b.m_destination &&
               a.m_port == b.m_port && a.m_vlanId == b.m_vlanId && a.m_priority == b.m_priority &&
               a.m_period == b.m_period && a.m_maxFrameSize == b.m_maxFrameSize &&
               a.m_framesPerPeriod == b.m_framesPerPeriod && a.m_maxLatency == b.m_maxLatency;
    }
    friend bool operator!=(const QTsnStream &a, const QTsnStream &b) noexcept { return !(a == b); }

private:
    QString m_name;
    QHostAddress m_destination;
    Role m_role = Talker;
    quint16 m_port = 0;
    int m_vlanId = -1;
    int m_priority = 0;
    qint64 m_period = 0;
    int m_maxFrameSize = 0;
    int m_framesPerPeriod = 1;
    qint64 m_maxLatency = 0;
};
