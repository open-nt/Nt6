// MIT License - see LICENSE
//
// Linux traffic control over rtnetlink: the root taprio (or mqprio) qdisc with its schedule and queues, and etf and
// cbs qdiscs on the queues of the traffic classes that ask for them, as tc(8) would set them.
#include "qtsnplatform_p.h"

#include <QtTsn/qtsnconfiguration.h>

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <string.h>
#include <ctime>
#include <linux/netlink.h>
#include <linux/pkt_sched.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <unistd.h>

namespace QtTsnPrivate {

namespace {

// The handle of the root qdisc, "100:" in tc's notation; its classes are 100:1, 100:2, ... one for each queue.
constexpr quint32 RootHandle = 0x01000000U;
constexpr std::size_t AttributeHeader = sizeof(nlattr); // NLA_HDRLEN, without its signed arithmetic
constexpr std::size_t MessageHeader = sizeof(nlmsghdr); // NLMSG_HDRLEN

constexpr std::size_t align4(std::size_t n) { return (n + 3U) & ~std::size_t(3U); }

const nlmsgerr *errorOf(const char *message) { return reinterpret_cast<const nlmsgerr *>(message + MessageHeader); }

class RouteMessage {
public:
    RouteMessage(quint16 type, quint16 flags, int ifindex, quint32 parent, quint32 handle) {
        nlmsghdr header{};
        header.nlmsg_type = type;
        header.nlmsg_flags = static_cast<quint16>(NLM_F_REQUEST | NLM_F_ACK | flags);
        append(&header, sizeof header);
        tcmsg tc{};
        tc.tcm_family = AF_UNSPEC;
        tc.tcm_ifindex = ifindex;
        tc.tcm_parent = parent;
        tc.tcm_handle = handle;
        append(&tc, sizeof tc);
    }

    void attribute(quint16 type, const void *data, std::size_t size) {
        nlattr a{};
        a.nla_len = static_cast<quint16>(AttributeHeader + size);
        a.nla_type = type;
        append(&a, sizeof a);
        append(data, size);
    }
    template <typename T> void value(quint16 type, T v) { attribute(type, &v, sizeof v); }
    void string(quint16 type, const char *s) { attribute(type, s, std::strlen(s) + 1); }

    qsizetype begin(quint16 type) {
        const qsizetype at = m_data.size();
        nlattr a{};
        a.nla_type = static_cast<quint16>(type | NLA_F_NESTED);
        append(&a, sizeof a);
        return at;
    }
    void end(qsizetype at) {
        const auto len = static_cast<quint16>(m_data.size() - at);
        std::memcpy(m_data.data() + at, &len, sizeof len);
    }

    QByteArray finish() {
        const auto len = static_cast<quint32>(m_data.size());
        std::memcpy(m_data.data(), &len, sizeof len);
        return m_data;
    }

private:
    void append(const void *data, std::size_t size) {
        m_data.append(static_cast<const char *>(data), static_cast<qsizetype>(size));
        const auto padded = static_cast<qsizetype>(align4(static_cast<std::size_t>(m_data.size())));
        m_data.append(QByteArray(padded - m_data.size(), '\0'));
    }

    QByteArray m_data;
};

tc_mqprio_qopt priorityOptions(const QTsnConfiguration &c) {
    tc_mqprio_qopt o{};
    o.num_tc = static_cast<quint8>(c.trafficClassCount());
    const QList<int> map = c.priorityMap();
    for (int i = 0; i < TC_QOPT_BITMASK + 1 && i < map.size(); ++i)
        o.prio_tc_map[i] = static_cast<quint8>(map.at(i));
    o.hw = c.offload() == QTsnConfiguration::FullOffload ? 1 : 0;
    const QList<QTsnConfiguration::QueueRange> queues = c.queues();
    for (int i = 0; i < TC_QOPT_MAX_QUEUE && i < queues.size(); ++i) {
        o.count[i] = static_cast<quint16>(queues.at(i).count);
        o.offset[i] = static_cast<quint16>(queues.at(i).offset);
    }
    return o;
}

QByteArray rootMessage(const QTsnConfiguration &c, int ifindex) {
    RouteMessage m(RTM_NEWQDISC, NLM_F_CREATE | NLM_F_EXCL, ifindex, TC_H_ROOT, RootHandle);
    const tc_mqprio_qopt prio = priorityOptions(c);
    const QTsnSchedule schedule = c.schedule();
    if (schedule.isEmpty()) {
        // mqprio takes its options as the bare structure, not as nested attributes.
        m.string(TCA_KIND, "mqprio");
        m.attribute(TCA_OPTIONS, &prio, sizeof prio);
        return m.finish();
    }
    m.string(TCA_KIND, "taprio");
    const qsizetype options = m.begin(TCA_OPTIONS);
    m.attribute(TCA_TAPRIO_ATTR_PRIOMAP, &prio, sizeof prio);
    if (c.offload() != QTsnConfiguration::FullOffload)
        m.value<qint32>(TCA_TAPRIO_ATTR_SCHED_CLOCKID, systemClockId());
    m.value<qint64>(TCA_TAPRIO_ATTR_SCHED_BASE_TIME, schedule.baseTime());
    if (schedule.cycleTime() > 0)
        m.value<qint64>(TCA_TAPRIO_ATTR_SCHED_CYCLE_TIME, schedule.cycleTime());
    if (schedule.cycleTimeExtension() > 0)
        m.value<qint64>(TCA_TAPRIO_ATTR_SCHED_CYCLE_TIME_EXTENSION, schedule.cycleTimeExtension());
    const qsizetype list = m.begin(TCA_TAPRIO_ATTR_SCHED_ENTRY_LIST);
    for (const QTsnSchedule::Entry &e : schedule.entries()) {
        const qsizetype entry = m.begin(TCA_TAPRIO_SCHED_ENTRY);
        m.value<quint8>(TCA_TAPRIO_SCHED_ENTRY_CMD, static_cast<quint8>(e.command));
        m.value<quint32>(TCA_TAPRIO_SCHED_ENTRY_GATE_MASK, e.gateMask);
        m.value<quint32>(TCA_TAPRIO_SCHED_ENTRY_INTERVAL, static_cast<quint32>(e.interval));
        m.end(entry);
    }
    m.end(list);
    if (c.offload() == QTsnConfiguration::TxTimeAssist) {
        m.value<quint32>(TCA_TAPRIO_ATTR_FLAGS, static_cast<quint32>(TCA_TAPRIO_ATTR_FLAG_TXTIME_ASSIST));
        m.value<quint32>(TCA_TAPRIO_ATTR_TXTIME_DELAY, static_cast<quint32>(c.txTimeDelay()));
    } else if (c.offload() == QTsnConfiguration::FullOffload) {
        m.value<quint32>(TCA_TAPRIO_ATTR_FLAGS, static_cast<quint32>(TCA_TAPRIO_ATTR_FLAG_FULL_OFFLOAD));
    }
    m.end(options);
    return m.finish();
}

QByteArray etfMessage(const QTsnConfiguration::LaunchTime &l, int ifindex, int queue) {
    RouteMessage m(RTM_NEWQDISC, NLM_F_CREATE | NLM_F_EXCL, ifindex, RootHandle | static_cast<quint32>(queue + 1), 0);
    m.string(TCA_KIND, "etf");
    const qsizetype options = m.begin(TCA_OPTIONS);
    tc_etf_qopt o{};
    o.delta = static_cast<qint32>(l.delta);
    o.clockid = systemClockId();
    o.flags =
        static_cast<quint32>((l.deadlineMode ? TC_ETF_DEADLINE_MODE_ON : 0) | (l.offload ? TC_ETF_OFFLOAD_ON : 0));
    m.attribute(TCA_ETF_PARMS, &o, sizeof o);
    m.end(options);
    return m.finish();
}

QByteArray cbsMessage(const QTsnCreditShaper &s, int ifindex, int queue) {
    RouteMessage m(RTM_NEWQDISC, NLM_F_CREATE | NLM_F_EXCL, ifindex, RootHandle | static_cast<quint32>(queue + 1), 0);
    m.string(TCA_KIND, "cbs");
    const qsizetype options = m.begin(TCA_OPTIONS);
    tc_cbs_qopt o{};
    o.offload = s.isOffloaded() ? 1 : 0;
    o.hicredit = static_cast<qint32>(s.hiCredit());
    o.locredit = static_cast<qint32>(s.loCredit());
    o.idleslope = static_cast<qint32>(s.idleSlope());
    o.sendslope = static_cast<qint32>(s.sendSlope());
    m.attribute(TCA_CBS_PARMS, &o, sizeof o);
    m.end(options);
    return m.finish();
}

QString netlinkError(const char *buffer, qsizetype size, int code) {
    // With NETLINK_EXT_ACK the kernel appends a message such as "Specified qdisc kind is unknown".
    nlmsghdr h{};
    std::memcpy(&h, buffer, sizeof h);
    const nlmsgerr *err = errorOf(buffer);
    std::size_t at = MessageHeader + sizeof(nlmsgerr);
    if (!(h.nlmsg_flags & NLM_F_CAPPED))
        at += err->msg.nlmsg_len - MessageHeader;
    const std::size_t total = qMin(static_cast<std::size_t>(size), static_cast<std::size_t>(h.nlmsg_len));
    QString text = QString::fromLocal8Bit(std::strerror(code));
    if (h.nlmsg_flags & NLM_F_ACK_TLVS) {
        while (at + AttributeHeader <= total) {
            nlattr a{};
            std::memcpy(&a, buffer + at, sizeof a);
            if (a.nla_len < AttributeHeader || at + a.nla_len > total)
                break;
            if ((a.nla_type & NLA_TYPE_MASK) == NLMSGERR_ATTR_MSG && a.nla_len > AttributeHeader) {
                const char *s = buffer + at + AttributeHeader;
                text = QString::fromUtf8(s, static_cast<qsizetype>(::strnlen(s, a.nla_len - AttributeHeader)));
            }
            at += align4(a.nla_len);
        }
    }
    return text;
}

QString tcHandle(int queue) { return QStringLiteral("100:%1").arg(QString::number(queue + 1, 16)); }

} // namespace

QByteArray deleteRootQdiscMessage(int ifindex) {
    RouteMessage m(RTM_DELQDISC, 0, ifindex, TC_H_ROOT, 0);
    return m.finish();
}

QList<QByteArray> qdiscMessages(const QTsnConfiguration &configuration, int ifindex) {
    QList<QByteArray> messages{deleteRootQdiscMessage(ifindex), rootMessage(configuration, ifindex)};
    const QList<QTsnConfiguration::QueueRange> queues = configuration.queues();
    for (const QTsnConfiguration::LaunchTime &l : configuration.launchTimes()) {
        const QTsnConfiguration::QueueRange r = queues.value(l.trafficClass);
        for (int q = r.offset; q < r.offset + r.count; ++q)
            messages.append(etfMessage(l, ifindex, q));
    }
    const QMap<int, QTsnCreditShaper> shapers = configuration.creditShapers();
    for (auto it = shapers.cbegin(); it != shapers.cend(); ++it) {
        const QTsnConfiguration::QueueRange r = queues.value(it.key());
        for (int q = r.offset; q < r.offset + r.count; ++q)
            messages.append(cbsMessage(it.value(), ifindex, q));
    }
    return messages;
}

bool sendRouteMessages(const QList<QByteArray> &messages, bool firstMayFail, QString *error) {
    const int fd = ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
    if (fd < 0) {
        *error = QStringLiteral("rtnetlink: %1").arg(QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    const int one = 1;
    (void)::setsockopt(fd, SOL_NETLINK, NETLINK_EXT_ACK, &one, sizeof one);
    sockaddr_nl local{};
    local.nl_family = AF_NETLINK;
    if (::bind(fd, reinterpret_cast<sockaddr *>(&local), sizeof local) != 0) {
        *error = QStringLiteral("rtnetlink: %1").arg(QString::fromLocal8Bit(std::strerror(errno)));
        ::close(fd);
        return false;
    }
    bool ok = true;
    quint32 seq = static_cast<quint32>(::time(nullptr));
    for (qsizetype i = 0; ok && i < messages.size(); ++i) {
        QByteArray m = messages.at(i);
        ++seq;
        std::memcpy(m.data() + offsetof(nlmsghdr, nlmsg_seq), &seq, sizeof seq);
        sockaddr_nl kernel{};
        kernel.nl_family = AF_NETLINK;
        if (::sendto(fd, m.constData(), static_cast<std::size_t>(m.size()), 0, reinterpret_cast<sockaddr *>(&kernel),
                     sizeof kernel) < 0) {
            *error = QStringLiteral("rtnetlink: %1").arg(QString::fromLocal8Bit(std::strerror(errno)));
            ok = false;
            break;
        }
        for (;;) {
            char buffer[8192];
            const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
            if (n < 0 && errno == EINTR)
                continue;
            if (n < static_cast<ssize_t>(MessageHeader + sizeof(nlmsgerr))) {
                *error = QStringLiteral("rtnetlink: no acknowledgement");
                ok = false;
                break;
            }
            nlmsghdr h{};
            std::memcpy(&h, buffer, sizeof h);
            if (h.nlmsg_seq != seq || h.nlmsg_type != NLMSG_ERROR)
                continue;
            const nlmsgerr *err = errorOf(buffer);
            if (err->error != 0) {
                const int code = -err->error;
                if (!(i == 0 && firstMayFail && (code == ENOENT || code == EINVAL))) {
                    *error = netlinkError(buffer, static_cast<qsizetype>(n), code);
                    ok = false;
                }
            }
            break;
        }
    }
    ::close(fd);
    return ok;
}

QStringList trafficControlCommands(const QTsnConfiguration &c) {
    const QString dev = QStringLiteral("tc qdisc replace dev ") + c.interfaceName();
    QString root = dev + QStringLiteral(" parent root handle 100 ");
    const QTsnSchedule schedule = c.schedule();
    root += schedule.isEmpty() ? QStringLiteral("mqprio") : QStringLiteral("taprio");
    root += QStringLiteral(" num_tc %1 map").arg(c.trafficClassCount());
    for (int tc : c.priorityMap())
        root += QLatin1Char(' ') + QString::number(tc);
    root += QStringLiteral(" queues");
    for (const QTsnConfiguration::QueueRange &q : c.queues())
        root += QStringLiteral(" %1@%2").arg(q.count).arg(q.offset);
    if (schedule.isEmpty()) {
        root += QStringLiteral(" hw %1").arg(c.offload() == QTsnConfiguration::FullOffload ? 1 : 0);
    } else {
        root += QStringLiteral(" base-time %1").arg(schedule.baseTime());
        for (const QTsnSchedule::Entry &e : schedule.entries()) {
            static const char commands[] = {'S', 'H', 'R'};
            root += QStringLiteral(" sched-entry %1 %2 %3")
                        .arg(QLatin1Char(commands[static_cast<int>(e.command)]))
                        .arg(e.gateMask, 2, 16, QLatin1Char('0'))
                        .arg(e.interval);
        }
        if (schedule.cycleTime() > 0)
            root += QStringLiteral(" cycle-time %1").arg(schedule.cycleTime());
        if (schedule.cycleTimeExtension() > 0)
            root += QStringLiteral(" cycle-time-extension %1").arg(schedule.cycleTimeExtension());
        if (c.offload() == QTsnConfiguration::TxTimeAssist)
            root += QStringLiteral(" flags 0x1 txtime-delay %1").arg(c.txTimeDelay());
        else if (c.offload() == QTsnConfiguration::FullOffload)
            root += QStringLiteral(" flags 0x2");
        if (c.offload() != QTsnConfiguration::FullOffload)
            root += QStringLiteral(" clockid CLOCK_TAI");
    }
    QStringList commands{root};
    const QList<QTsnConfiguration::QueueRange> queues = c.queues();
    for (const QTsnConfiguration::LaunchTime &l : c.launchTimes()) {
        const QTsnConfiguration::QueueRange r = queues.value(l.trafficClass);
        for (int q = r.offset; q < r.offset + r.count; ++q) {
            QString etf =
                dev + QStringLiteral(" parent %1 etf clockid CLOCK_TAI delta %2").arg(tcHandle(q)).arg(l.delta);
            if (l.deadlineMode)
                etf += QStringLiteral(" deadline_mode");
            if (l.offload)
                etf += QStringLiteral(" offload");
            commands.append(etf);
        }
    }
    const QMap<int, QTsnCreditShaper> shapers = c.creditShapers();
    for (auto it = shapers.cbegin(); it != shapers.cend(); ++it) {
        const QTsnConfiguration::QueueRange r = queues.value(it.key());
        for (int q = r.offset; q < r.offset + r.count; ++q)
            commands.append(
                dev + QStringLiteral(" parent %1 cbs idleslope %2 sendslope %3 hicredit %4 locredit %5 offload %6")
                          .arg(tcHandle(q))
                          .arg(it.value().idleSlope())
                          .arg(it.value().sendSlope())
                          .arg(it.value().hiCredit())
                          .arg(it.value().loCredit())
                          .arg(it.value().isOffloaded() ? 1 : 0));
    }
    return commands;
}

} // namespace QtTsnPrivate
