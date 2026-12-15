// MIT License - see LICENSE
//
// Linux traffic control over rtnetlink: the root taprio (or mqprio) qdisc with its schedule, queues, frame preemption
// and max SDU, etf and cbs qdiscs on the queues of the traffic classes that ask for them, and flower filters with gate
// and police actions on the clsact qdisc for per-stream filtering and policing, as tc(8) would set them. The MAC merge
// layer of frame preemption is set over ethtool's generic netlink family, as ethtool(8) would.
#include "qtsnnetlink_linux_p.h"
#include "qtsntc_linux_p.h"

#include <QtTsn/qtsnconfiguration.h>

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <string.h>
#include <ctime>
#include <arpa/inet.h>
#include <linux/genetlink.h>
#include <linux/if_ether.h>
#include <linux/netlink.h>
#include <linux/pkt_sched.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <unistd.h>

namespace QtTsnPrivate {

using namespace Tc;

namespace {

// The handle of the root qdisc, "100:" in tc's notation; its classes are 100:1, 100:2, ... one for each queue.
constexpr quint32 RootHandle = 0x01000000U;
constexpr std::size_t AttributeHeader = sizeof(nlattr); // NLA_HDRLEN, without its signed arithmetic
constexpr std::size_t MessageHeader = sizeof(nlmsghdr); // NLMSG_HDRLEN

constexpr std::size_t align4(std::size_t n) { return (n + 3U) & ~std::size_t(3U); }

const nlmsgerr *errorOf(const char *message) { return reinterpret_cast<const nlmsgerr *>(message + MessageHeader); }

class RouteMessage {
public:
    // A generic netlink message of family `family`, command `command`.
    RouteMessage(quint16 family, quint8 command, quint16 flags) {
        nlmsghdr header{};
        header.nlmsg_type = family;
        header.nlmsg_flags = static_cast<quint16>(NLM_F_REQUEST | flags);
        append(&header, sizeof header);
        genlmsghdr g{};
        g.cmd = command;
        g.version = 1;
        append(&g, sizeof g);
    }

    RouteMessage(quint16 type, quint16 flags, int ifindex, quint32 parent, quint32 handle, quint32 info = 0) {
        nlmsghdr header{};
        header.nlmsg_type = type;
        header.nlmsg_flags = static_cast<quint16>(NLM_F_REQUEST | NLM_F_ACK | flags);
        append(&header, sizeof header);
        tcmsg tc{};
        tc.tcm_family = AF_UNSPEC;
        tc.tcm_ifindex = ifindex;
        tc.tcm_parent = parent;
        tc.tcm_handle = handle;
        tc.tcm_info = info;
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
    void flag(quint16 type) { attribute(type, nullptr, 0); }
    // Data that is not an attribute, such as the structure that starts mqprio's options.
    void raw(const void *data, std::size_t size) { append(data, size); }

    // An attribute that holds others; `nested` marks it as such, which older attributes such as mqprio's options and
    // the action list of a filter do not.
    qsizetype begin(quint16 type, bool nested = true) {
        const qsizetype at = m_data.size();
        nlattr a{};
        a.nla_type = static_cast<quint16>(nested ? (type | NLA_F_NESTED) : type);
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
        if (size)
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
        if (!c.framePreemption().preemptibleClasses) {
            m.attribute(TCA_OPTIONS, &prio, sizeof prio);
            return m.finish();
        }
        // Frame preemption follows the structure as attributes, one entry for each class.
        const qsizetype options = m.begin(TCA_OPTIONS, false);
        m.raw(&prio, sizeof prio);
        for (int tc = 0; tc < c.trafficClassCount(); ++tc) {
            const qsizetype entry = m.begin(Netlink::MqprioAttrTcEntry);
            m.value<quint32>(Netlink::MqprioTcEntryIndex, static_cast<quint32>(tc));
            m.value<quint32>(Netlink::MqprioTcEntryFp,
                             c.isPreemptible(tc) ? Netlink::FpPreemptible : Netlink::FpExpress);
            m.end(entry);
        }
        m.end(options);
        return m.finish();
    }
    m.string(TCA_KIND, "taprio");
    const qsizetype options = m.begin(TCA_OPTIONS);
    m.attribute(TCA_TAPRIO_ATTR_PRIOMAP, &prio, sizeof prio);
    if (c.offload() != QTsnConfiguration::FullOffload)
        m.value<qint32>(TCA_TAPRIO_ATTR_SCHED_CLOCKID, CLOCK_TAI);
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
    const bool preemption = c.framePreemption().preemptibleClasses != 0;
    if (preemption || !c.maxSdu().isEmpty()) {
        for (int tc = 0; tc < c.trafficClassCount(); ++tc) {
            const qsizetype entry = m.begin(Netlink::TaprioAttrTcEntry);
            m.value<quint32>(Netlink::TaprioTcEntryIndex, static_cast<quint32>(tc));
            if (!c.maxSdu().isEmpty())
                m.value<quint32>(Netlink::TaprioTcEntryMaxSdu, static_cast<quint32>(c.maxSdu(tc)));
            if (preemption)
                m.value<quint32>(Netlink::TaprioTcEntryFp,
                                 c.isPreemptible(tc) ? Netlink::FpPreemptible : Netlink::FpExpress);
            m.end(entry);
        }
    }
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
    o.clockid = CLOCK_TAI;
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

// The ingress hook of the clsact qdisc, as TC_H_MAKE(TC_H_CLSACT, TC_H_MIN_INGRESS) gives it.
constexpr quint32 IngressParent = 0xfffffff2U;
constexpr quint32 ClsactParent = 0xfffffff1U; // TC_H_CLSACT
constexpr quint32 ClsactHandle = 0xffff0000U;
constexpr qint64 PschedTick = 64; // nanoseconds: the kernel's PSCHED_TICKS2NS() shifts by 6

quint32 ticksFor(qint64 bytes, qint64 bytesPerSecond) {
    if (bytesPerSecond <= 0)
        return 0;
    const long double ns = static_cast<long double>(bytes) * 1e9L / static_cast<long double>(bytesPerSecond);
    const long double ticks = ns / PschedTick;
    return ticks >= 4294967295.0L ? 0xffffffffU : static_cast<quint32>(ticks);
}

quint16 protocolOf(const QTsnStreamFilter &f) {
    if (f.vlanId() != -1)
        return ETH_P_8021Q;
    return f.destination().protocol() == QAbstractSocket::IPv6Protocol ? ETH_P_IPV6 : ETH_P_IP;
}

quint16 ipProtocolOf(const QTsnStreamFilter &f) {
    return f.destination().protocol() == QAbstractSocket::IPv6Protocol ? ETH_P_IPV6 : ETH_P_IP;
}

void gateAction(RouteMessage &m, const QTsnStreamFilter &f) {
    m.string(TCA_ACT_KIND, "gate");
    const qsizetype options = m.begin(TCA_ACT_OPTIONS);
    tc_gate parms{};
    parms.action = TC_ACT_PIPE;
    m.attribute(TCA_GATE_PARMS, &parms, sizeof parms);
    m.value<qint32>(TCA_GATE_PRIORITY, -1);
    m.value<quint64>(TCA_GATE_BASE_TIME, static_cast<quint64>(f.gateBaseTime()));
    if (f.gateCycleTime() > 0)
        m.value<quint64>(TCA_GATE_CYCLE_TIME, static_cast<quint64>(f.gateCycleTime()));
    if (f.gateCycleTimeExtension() > 0)
        m.value<quint64>(TCA_GATE_CYCLE_TIME_EXT, static_cast<quint64>(f.gateCycleTimeExtension()));
    m.value<qint32>(TCA_GATE_CLOCKID, CLOCK_TAI);
    const qsizetype list = m.begin(TCA_GATE_ENTRY_LIST);
    const QList<QTsnStreamFilter::GateEntry> entries = f.gateEntries();
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const QTsnStreamFilter::GateEntry &e = entries.at(i);
        const qsizetype entry = m.begin(TCA_GATE_ONE_ENTRY);
        m.value<quint32>(TCA_GATE_ENTRY_INDEX, static_cast<quint32>(i));
        if (e.open)
            m.flag(TCA_GATE_ENTRY_GATE);
        m.value<quint32>(TCA_GATE_ENTRY_INTERVAL, static_cast<quint32>(e.interval));
        m.value<qint32>(TCA_GATE_ENTRY_IPV, e.internalPriority);
        m.value<qint32>(TCA_GATE_ENTRY_MAX_OCTETS, static_cast<qint32>(e.maxOctets));
        m.end(entry);
    }
    m.end(list);
    m.end(options);
}

// The size, as the kernel counts it at ingress, of a frame that carries `sdu` bytes: with its Ethernet header and
// VLAN tag.
quint32 frameSize(const QTsnStreamFilter &f) {
    return f.maxSdu() > 0 ? static_cast<quint32>(f.maxSdu() + 14 + (f.vlanId() != -1 ? 4 : 0)) : 0U;
}

void policeAction(RouteMessage &m, const QTsnStreamFilter &f) {
    m.string(TCA_ACT_KIND, "police");
    const qsizetype options = m.begin(TCA_ACT_OPTIONS);
    tc_police p{};
    p.action = TC_ACT_SHOT; // what exceeds the meter or the size is dropped
    p.mtu = frameSize(f);
    const qint64 bytesPerSecond = f.rate() * 1000 / 8;
    if (bytesPerSecond > 0) {
        p.rate.rate = bytesPerSecond >= 0xffffffffLL ? 0xffffffffU : static_cast<quint32>(bytesPerSecond);
        p.rate.linklayer = TC_LINKLAYER_ETHERNET;
        p.burst = ticksFor(f.burst(), bytesPerSecond);
        // The rate table, which the kernel still asks for and no longer reads, as tc(8) computes it.
        const quint32 mtu = p.mtu ? p.mtu : 2047U;
        quint8 cellLog = 0;
        while ((mtu >> cellLog) > 255U)
            ++cellLog;
        p.rate.cell_log = cellLog;
        quint32 table[256];
        for (int i = 0; i < 256; ++i)
            table[i] = ticksFor(static_cast<qint64>(i + 1) << cellLog, bytesPerSecond);
        m.attribute(TCA_POLICE_TBF, &p, sizeof p);
        m.attribute(TCA_POLICE_RATE, table, sizeof table);
        if (bytesPerSecond >= 0xffffffffLL)
            m.value<quint64>(TCA_POLICE_RATE64, static_cast<quint64>(bytesPerSecond));
    } else {
        m.attribute(TCA_POLICE_TBF, &p, sizeof p);
    }
    m.value<qint32>(TCA_POLICE_RESULT, TC_ACT_OK);
    m.end(options);
}

} // namespace

QByteArray deleteRootQdiscMessage(int ifindex) {
    RouteMessage m(RTM_DELQDISC, 0, ifindex, TC_H_ROOT, 0);
    return m.finish();
}

QByteArray clsactMessage(int ifindex) {
    RouteMessage m(RTM_NEWQDISC, NLM_F_CREATE | NLM_F_EXCL, ifindex, ClsactParent, ClsactHandle);
    m.string(TCA_KIND, "clsact");
    return m.finish();
}

QByteArray deleteIngressFiltersMessage(int ifindex, int chain) {
    RouteMessage m(RTM_DELTFILTER, 0, ifindex, IngressParent, 0);
    m.value<quint32>(TCA_CHAIN, static_cast<quint32>(chain));
    return m.finish();
}

QByteArray streamFilterMessage(const QTsnStreamFilter &f, int ifindex, int index) {
    const quint32 preference = static_cast<quint32>(index + 1);
    const quint16 protocol = protocolOf(f);
    RouteMessage m(RTM_NEWTFILTER, NLM_F_CREATE | NLM_F_EXCL, ifindex, IngressParent, preference,
                   (preference << 16) | htons(protocol));
    m.string(TCA_KIND, "flower");
    if (f.chain())
        m.value<quint32>(TCA_CHAIN, static_cast<quint32>(f.chain()));
    const qsizetype options = m.begin(TCA_OPTIONS);
    m.value<quint32>(TCA_FLOWER_FLAGS, f.isHardwareOnly() ? TCA_CLS_FLAGS_SKIP_SW : 0U);
    m.value<quint16>(TCA_FLOWER_KEY_ETH_TYPE, htons(protocol));
    if (f.vlanId() != -1) {
        m.value<quint16>(TCA_FLOWER_KEY_VLAN_ID, static_cast<quint16>(f.vlanId()));
        if (f.priority() != -1)
            m.value<quint8>(TCA_FLOWER_KEY_VLAN_PRIO, static_cast<quint8>(f.priority()));
        if (!f.destination().isNull())
            m.value<quint16>(TCA_FLOWER_KEY_VLAN_ETH_TYPE, htons(ipProtocolOf(f)));
    }
    if (!f.destination().isNull()) {
        if (f.port())
            m.value<quint8>(TCA_FLOWER_KEY_IP_PROTO, IPPROTO_UDP);
        if (f.destination().protocol() == QAbstractSocket::IPv6Protocol) {
            const Q_IPV6ADDR a = f.destination().toIPv6Address();
            m.attribute(TCA_FLOWER_KEY_IPV6_DST, a.c, sizeof a.c);
            quint8 mask[16];
            std::memset(mask, 0xff, sizeof mask);
            m.attribute(TCA_FLOWER_KEY_IPV6_DST_MASK, mask, sizeof mask);
        } else {
            m.value<quint32>(TCA_FLOWER_KEY_IPV4_DST, htonl(f.destination().toIPv4Address()));
            m.value<quint32>(TCA_FLOWER_KEY_IPV4_DST_MASK, 0xffffffffU);
        }
        if (f.port()) {
            m.value<quint16>(TCA_FLOWER_KEY_UDP_DST, htons(f.port()));
            m.value<quint16>(TCA_FLOWER_KEY_UDP_DST_MASK, 0xffffU);
        }
    }
    // The actions, in order: the gate passes what arrives in an open window on to the meter.
    const qsizetype actions = m.begin(TCA_FLOWER_ACT);
    quint16 order = 1;
    if (f.hasGate()) {
        const qsizetype action = m.begin(order++);
        gateAction(m, f);
        m.end(action);
    }
    if (f.hasFlowMeter()) {
        const qsizetype action = m.begin(order++);
        policeAction(m, f);
        m.end(action);
    }
    m.end(actions);
    m.end(options);
    return m.finish();
}

QList<RouteRequest> streamFilterRequests(const QTsnConfiguration &configuration, int ifindex) {
    QList<RouteRequest> requests;
    const QList<QTsnStreamFilter> filters = configuration.streamFilters();
    if (filters.isEmpty())
        return requests;
    requests.append(RouteRequest{clsactMessage(ifindex), {EEXIST}});
    QList<int> chains;
    for (const QTsnStreamFilter &f : filters) {
        if (!chains.contains(f.chain()))
            chains.append(f.chain());
    }
    for (int chain : chains)
        requests.append(RouteRequest{deleteIngressFiltersMessage(ifindex, chain), {ENOENT, EINVAL}});
    for (qsizetype i = 0; i < filters.size(); ++i)
        requests.append(RouteRequest{streamFilterMessage(filters.at(i), ifindex, static_cast<int>(i)), {}});
    return requests;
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

QList<RouteRequest> configurationRequests(const QTsnConfiguration &configuration, int ifindex) {
    QList<RouteRequest> requests;
    const QList<QByteArray> qdiscs = qdiscMessages(configuration, ifindex);
    for (qsizetype i = 0; i < qdiscs.size(); ++i)
        requests.append(RouteRequest{qdiscs.at(i), i == 0 ? QList<int>{ENOENT, EINVAL} : QList<int>{}});
    requests.append(streamFilterRequests(configuration, ifindex));
    return requests;
}

namespace {

class NetlinkSocket {
public:
    explicit NetlinkSocket(int protocol) : fd(::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, protocol)) {
        if (fd < 0)
            return;
        const int one = 1;
        (void)::setsockopt(fd, SOL_NETLINK, NETLINK_EXT_ACK, &one, sizeof one);
        sockaddr_nl local{};
        local.nl_family = AF_NETLINK;
        if (::bind(fd, reinterpret_cast<sockaddr *>(&local), sizeof local) != 0) {
            const int saved = errno;
            ::close(fd);
            fd = -1;
            errno = saved;
        }
    }
    ~NetlinkSocket() {
        if (fd >= 0)
            ::close(fd);
    }
    NetlinkSocket(const NetlinkSocket &) = delete;
    NetlinkSocket &operator=(const NetlinkSocket &) = delete;

    // Sends `message` and waits for the answer to it: the acknowledgement (returns 0), an error (returns its errno
    // value and sets `error` to the kernel's message), or a reply, which goes to `reply` (returns 0). Returns -1 if
    // the socket failed.
    int transact(QByteArray message, QByteArray *reply, QString *error) {
        ++seq;
        std::memcpy(message.data() + offsetof(nlmsghdr, nlmsg_seq), &seq, sizeof seq);
        sockaddr_nl kernel{};
        kernel.nl_family = AF_NETLINK;
        if (::sendto(fd, message.constData(), static_cast<std::size_t>(message.size()), 0,
                     reinterpret_cast<sockaddr *>(&kernel), sizeof kernel) < 0) {
            *error = QString::fromLocal8Bit(std::strerror(errno));
            return -1;
        }
        for (;;) {
            char buffer[16384];
            const ssize_t n = ::recv(fd, buffer, sizeof buffer, 0);
            if (n < 0 && errno == EINTR)
                continue;
            if (n < static_cast<ssize_t>(MessageHeader)) {
                *error = QStringLiteral("no acknowledgement");
                return -1;
            }
            nlmsghdr h{};
            std::memcpy(&h, buffer, sizeof h);
            if (h.nlmsg_seq != seq)
                continue;
            if (h.nlmsg_type == NLMSG_ERROR) {
                if (n < static_cast<ssize_t>(MessageHeader + sizeof(nlmsgerr))) {
                    *error = QStringLiteral("a short acknowledgement");
                    return -1;
                }
                const nlmsgerr *err = errorOf(buffer);
                if (err->error == 0)
                    return 0;
                const int code = -err->error;
                *error = netlinkError(buffer, static_cast<qsizetype>(n), code);
                return code;
            }
            if (reply)
                *reply = QByteArray(
                    buffer, static_cast<qsizetype>(qMin<std::size_t>(h.nlmsg_len, static_cast<std::size_t>(n))));
            return 0;
        }
    }

    int fd;
    quint32 seq = static_cast<quint32>(::time(nullptr));
};

// The attributes of a generic netlink message, after its headers.
QList<std::pair<quint16, QByteArray>> attributesOf(const QByteArray &data, qsizetype from) {
    QList<std::pair<quint16, QByteArray>> list;
    qsizetype at = from;
    while (at + static_cast<qsizetype>(AttributeHeader) <= data.size()) {
        nlattr a{};
        std::memcpy(&a, data.constData() + at, sizeof a);
        if (a.nla_len < AttributeHeader || at + a.nla_len > data.size())
            break;
        list.append({static_cast<quint16>(a.nla_type & NLA_TYPE_MASK),
                     data.mid(at + static_cast<qsizetype>(AttributeHeader),
                              static_cast<qsizetype>(a.nla_len - AttributeHeader))});
        at += static_cast<qsizetype>(align4(a.nla_len));
    }
    return list;
}

// Where a generic netlink reply's attributes start: after the netlink and the generic netlink headers.
constexpr qsizetype GenericPayload = static_cast<qsizetype>(MessageHeader) + static_cast<qsizetype>(GENL_HDRLEN);

template <typename T> T valueOf(const QByteArray &data) {
    T v{};
    std::memcpy(&v, data.constData(), qMin(sizeof v, static_cast<std::size_t>(data.size())));
    return v;
}

void ethtoolHeader(RouteMessage &m, const QString &name) {
    const qsizetype header = m.begin(Netlink::EthtoolMmHeader);
    m.string(Netlink::EthtoolHeaderDevName, name.toLocal8Bit().constData());
    m.end(header);
}

int ethtoolFamily(NetlinkSocket &socket, QString *error) {
    QByteArray reply;
    const int rc = socket.transact(familyQueryMessage("ethtool"), &reply, error);
    if (rc != 0)
        return -(rc < 0 ? EIO : rc);
    for (const auto &a : attributesOf(reply, GenericPayload)) {
        if (a.first == CTRL_ATTR_FAMILY_ID)
            return valueOf<quint16>(a.second);
    }
    *error = QStringLiteral("the kernel has no ethtool netlink family");
    return -ENOENT;
}

} // namespace

bool sendRouteRequests(const QList<RouteRequest> &requests, QString *error) {
    NetlinkSocket socket(NETLINK_ROUTE);
    if (socket.fd < 0) {
        *error = QStringLiteral("rtnetlink: %1").arg(QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    for (const RouteRequest &r : requests) {
        QString message;
        const int rc = socket.transact(r.message, nullptr, &message);
        if (rc == 0 || (rc > 0 && r.tolerated.contains(rc)))
            continue;
        *error = rc < 0 ? QStringLiteral("rtnetlink: %1").arg(message) : message;
        return false;
    }
    return true;
}

bool sendRouteMessages(const QList<QByteArray> &messages, bool firstMayFail, QString *error) {
    QList<RouteRequest> requests;
    for (qsizetype i = 0; i < messages.size(); ++i)
        requests.append(
            RouteRequest{messages.at(i), i == 0 && firstMayFail ? QList<int>{ENOENT, EINVAL} : QList<int>{}});
    return sendRouteRequests(requests, error);
}

QByteArray familyQueryMessage(const char *name) {
    RouteMessage m(GENL_ID_CTRL, CTRL_CMD_GETFAMILY, 0);
    m.string(CTRL_ATTR_FAMILY_NAME, name);
    return m.finish();
}

QByteArray macMergeSetMessage(quint16 family, const QString &name, const QTsnConfiguration::FramePreemption &p,
                              bool enable) {
    RouteMessage m(family, Netlink::EthtoolMmSet, NLM_F_ACK);
    ethtoolHeader(m, name);
    if (enable) {
        m.value<quint8>(Netlink::EthtoolMmVerify, p.verify ? 1 : 0);
        m.value<quint32>(Netlink::EthtoolMmVerifyTime, static_cast<quint32>(p.verifyTime));
        m.value<quint32>(Netlink::EthtoolMmTxMinFrag, static_cast<quint32>(p.minFragmentSize));
        m.value<quint8>(Netlink::EthtoolMmPmacEnabled, 1);
        m.value<quint8>(Netlink::EthtoolMmTxEnabled, 1);
    } else {
        m.value<quint8>(Netlink::EthtoolMmTxEnabled, 0);
        m.value<quint8>(Netlink::EthtoolMmVerify, 0);
    }
    return m.finish();
}

QByteArray macMergeGetMessage(quint16 family, const QString &name) {
    RouteMessage m(family, Netlink::EthtoolMmGet, 0);
    ethtoolHeader(m, name);
    return m.finish();
}

bool parseMacMergeReply(const QByteArray &reply, MacMergeState *state) {
    if (reply.size() < GenericPayload)
        return false;
    *state = MacMergeState();
    for (const auto &a : attributesOf(reply, GenericPayload)) {
        switch (a.first) {
        case Netlink::EthtoolMmPmacEnabled:
            state->pmacEnabled = valueOf<quint8>(a.second) != 0;
            break;
        case Netlink::EthtoolMmTxEnabled:
            state->transmitEnabled = valueOf<quint8>(a.second) != 0;
            break;
        case Netlink::EthtoolMmTxActive:
            state->transmitActive = valueOf<quint8>(a.second) != 0;
            break;
        case Netlink::EthtoolMmVerify:
            state->verifyEnabled = valueOf<quint8>(a.second) != 0;
            break;
        case Netlink::EthtoolMmVerifyStatus:
            state->verifyStatus = valueOf<quint8>(a.second);
            break;
        case Netlink::EthtoolMmTxMinFrag:
            state->transmitMinFragmentSize = static_cast<int>(valueOf<quint32>(a.second));
            break;
        case Netlink::EthtoolMmRxMinFrag:
            state->receiveMinFragmentSize = static_cast<int>(valueOf<quint32>(a.second));
            break;
        case Netlink::EthtoolMmVerifyTime:
            state->verifyTime = static_cast<int>(valueOf<quint32>(a.second));
            break;
        default:
            break;
        }
    }
    return true;
}

bool setMacMerge(const QString &name, const QTsnConfiguration::FramePreemption &preemption, bool enable, QString *error,
                 int *code) {
    NetlinkSocket socket(NETLINK_GENERIC);
    auto fail = [&](int rc, const QString &message) {
        if (code)
            *code = rc;
        *error = QStringLiteral("%1: MAC merge: %2").arg(name, message);
        return false;
    };
    if (socket.fd < 0)
        return fail(errno, QString::fromLocal8Bit(std::strerror(errno)));
    QString message;
    const int family = ethtoolFamily(socket, &message);
    if (family < 0)
        return fail(-family, message);
    const int rc =
        socket.transact(macMergeSetMessage(static_cast<quint16>(family), name, preemption, enable), nullptr, &message);
    if (rc != 0)
        return fail(rc < 0 ? EIO : rc, message);
    return true;
}

bool queryMacMerge(const QString &name, MacMergeState *state, QString *error, int *code) {
    NetlinkSocket socket(NETLINK_GENERIC);
    auto fail = [&](int rc, const QString &message) {
        if (code)
            *code = rc;
        *error = QStringLiteral("%1: MAC merge: %2").arg(name, message);
        return false;
    };
    if (socket.fd < 0)
        return fail(errno, QString::fromLocal8Bit(std::strerror(errno)));
    QString message;
    const int family = ethtoolFamily(socket, &message);
    if (family < 0)
        return fail(-family, message);
    QByteArray reply;
    const int rc = socket.transact(macMergeGetMessage(static_cast<quint16>(family), name), &reply, &message);
    if (rc != 0)
        return fail(rc < 0 ? EIO : rc, message);
    if (!parseMacMergeReply(reply, state))
        return fail(EIO, QStringLiteral("a short reply"));
    return true;
}

} // namespace QtTsnPrivate
