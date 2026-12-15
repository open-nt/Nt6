// MIT License - see LICENSE
//
// Linux traffic control over rtnetlink: the root taprio (or mqprio) qdisc with its schedule and queues, and etf and
// cbs qdiscs on the queues of the traffic classes that ask for them, as tc(8) would set them. And the MAC merge layer
// of frame preemption over ethtool's generic netlink family, as ethtool --set-mm and --show-mm do (Linux 6.3).
#include "qtsnnetlink_linux_p.h"

#include <QtTsn/qtsnconfiguration.h>

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <string.h>
#include <ctime>
#include <linux/genetlink.h>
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
// Where the attributes of a generic netlink message start: after its netlink and generic headers.
constexpr qsizetype GenericHeaders = static_cast<qsizetype>(MessageHeader) + static_cast<qsizetype>(GENL_HDRLEN);

// The numbers of the kernel's interfaces that are newer than the oldest headers Nt builds with (Linux 5.15 has none
// of them): ethtool's netlink messages and attributes of the MAC merge layer (Linux 6.3), and the per-class entries of
// taprio and mqprio that make a class preemptible (Linux 6.4). They are part of the kernel's ABI and do not change.
constexpr quint8 EthtoolMacMergeGet = 42;       // ETHTOOL_MSG_MM_GET, and ETHTOOL_MSG_MM_GET_REPLY
constexpr quint8 EthtoolMacMergeSet = 43;       // ETHTOOL_MSG_MM_SET
constexpr quint8 EthtoolGenericVersion = 1;     // ETHTOOL_GENL_VERSION
constexpr quint16 EthtoolHeaderIndex = 1;       // ETHTOOL_A_HEADER_DEV_INDEX
constexpr quint16 MacMergeHeader = 1;           // ETHTOOL_A_MM_HEADER
constexpr quint16 MacMergePmacEnabled = 2;      // ETHTOOL_A_MM_PMAC_ENABLED
constexpr quint16 MacMergeTxEnabled = 3;        // ETHTOOL_A_MM_TX_ENABLED
constexpr quint16 MacMergeTxActive = 4;         // ETHTOOL_A_MM_TX_ACTIVE
constexpr quint16 MacMergeTxMinFragSize = 5;    // ETHTOOL_A_MM_TX_MIN_FRAG_SIZE
constexpr quint16 MacMergeVerifyEnabled = 7;    // ETHTOOL_A_MM_VERIFY_ENABLED
constexpr quint16 MacMergeVerifyStatus = 8;     // ETHTOOL_A_MM_VERIFY_STATUS
constexpr quint16 MacMergeVerifyTime = 9;       // ETHTOOL_A_MM_VERIFY_TIME
constexpr quint16 TaprioTrafficClassEntry = 12; // TCA_TAPRIO_ATTR_TC_ENTRY
constexpr quint16 TaprioEntryIndex = 1;         // TCA_TAPRIO_TC_ENTRY_INDEX
constexpr quint16 TaprioEntryPreemption = 3;    // TCA_TAPRIO_TC_ENTRY_FP
constexpr quint16 MqprioTrafficClassEntry = 5;  // TCA_MQPRIO_TC_ENTRY
constexpr quint16 MqprioEntryIndex = 1;         // TCA_MQPRIO_TC_ENTRY_INDEX
constexpr quint16 MqprioEntryPreemption = 2;    // TCA_MQPRIO_TC_ENTRY_FP
constexpr quint32 Express = 1;                  // TC_FP_EXPRESS
constexpr quint32 Preemptible = 2;              // TC_FP_PREEMPTIBLE

const nlmsgerr *errorOf(const char *message) { return reinterpret_cast<const nlmsgerr *>(message + MessageHeader); }

// A netlink message: its header, then what the protocol puts before the attributes, then the attributes.
class Message {
public:
    Message(quint16 type, quint16 flags) {
        nlmsghdr header{};
        header.nlmsg_type = type;
        header.nlmsg_flags = static_cast<quint16>(NLM_F_REQUEST | NLM_F_ACK | flags);
        append(&header, sizeof header);
    }

    void raw(const void *data, std::size_t size) { append(data, size); }

    void attribute(quint16 type, const void *data, std::size_t size) {
        nlattr a{};
        a.nla_len = static_cast<quint16>(AttributeHeader + size);
        a.nla_type = type;
        append(&a, sizeof a);
        append(data, size);
    }
    template <typename T> void value(quint16 type, T v) { attribute(type, &v, sizeof v); }
    void string(quint16 type, const char *s) { attribute(type, s, std::strlen(s) + 1); }

    // Starts an attribute that holds others; `nested` marks it so, as the kernel's strict checks want, except for an
    // attribute such as mqprio's options, which is a structure followed by attributes.
    qsizetype begin(quint16 type, bool nested = true) {
        const qsizetype at = m_data.size();
        nlattr a{};
        a.nla_type = static_cast<quint16>(nested ? type | NLA_F_NESTED : type);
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

// A traffic control message of rtnetlink: a tcmsg before the attributes.
class RouteMessage : public Message {
public:
    RouteMessage(quint16 type, quint16 flags, int ifindex, quint32 parent, quint32 handle) : Message(type, flags) {
        tcmsg tc{};
        tc.tcm_family = AF_UNSPEC;
        tc.tcm_ifindex = ifindex;
        tc.tcm_parent = parent;
        tc.tcm_handle = handle;
        raw(&tc, sizeof tc);
    }
};

// A generic netlink message: a genlmsghdr before the attributes.
class GenericMessage : public Message {
public:
    GenericMessage(quint16 family, quint8 command, quint8 version, quint16 flags = 0) : Message(family, flags) {
        genlmsghdr g{};
        g.cmd = command;
        g.version = version;
        raw(&g, sizeof g);
    }
};

// The attributes in `data`, by type, each the payload without its header; nested ones are left to the caller.
QList<std::pair<quint16, QByteArray>> attributesOf(const QByteArray &data) {
    QList<std::pair<quint16, QByteArray>> list;
    std::size_t at = 0;
    const auto total = static_cast<std::size_t>(data.size());
    while (at + AttributeHeader <= total) {
        nlattr a{};
        std::memcpy(&a, data.constData() + at, sizeof a);
        if (a.nla_len < AttributeHeader || at + a.nla_len > total)
            break;
        list.append({static_cast<quint16>(a.nla_type & NLA_TYPE_MASK),
                     data.mid(static_cast<qsizetype>(at) + static_cast<qsizetype>(AttributeHeader),
                              static_cast<qsizetype>(a.nla_len) - static_cast<qsizetype>(AttributeHeader))});
        at += align4(a.nla_len);
    }
    return list;
}

template <typename T> T valueOf(const QByteArray &data) {
    T v{};
    std::memcpy(&v, data.constData(), qMin(sizeof v, static_cast<std::size_t>(data.size())));
    return v;
}

// One entry for each traffic class, express or preemptible, as taprio and mqprio take them.
void preemptionEntries(Message *m, const QTsnConfiguration &c, quint16 entry, quint16 index, quint16 fp) {
    if (!c.framePreemption().enabled)
        return;
    for (int tc = 0; tc < c.trafficClassCount(); ++tc) {
        const qsizetype nest = m->begin(entry);
        m->value<quint32>(index, static_cast<quint32>(tc));
        m->value<quint32>(fp, c.isPreemptible(tc) ? Preemptible : Express);
        m->end(nest);
    }
}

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
        // mqprio takes its options as the bare structure, with any attributes after it rather than nested in it.
        m.string(TCA_KIND, "mqprio");
        const qsizetype options = m.begin(TCA_OPTIONS, false);
        m.raw(&prio, sizeof prio);
        preemptionEntries(&m, c, MqprioTrafficClassEntry, MqprioEntryIndex, MqprioEntryPreemption);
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
    if (c.offload() == QTsnConfiguration::TxTimeAssist) {
        m.value<quint32>(TCA_TAPRIO_ATTR_FLAGS, static_cast<quint32>(TCA_TAPRIO_ATTR_FLAG_TXTIME_ASSIST));
        m.value<quint32>(TCA_TAPRIO_ATTR_TXTIME_DELAY, static_cast<quint32>(c.txTimeDelay()));
    } else if (c.offload() == QTsnConfiguration::FullOffload) {
        m.value<quint32>(TCA_TAPRIO_ATTR_FLAGS, static_cast<quint32>(TCA_TAPRIO_ATTR_FLAG_FULL_OFFLOAD));
    }
    preemptionEntries(&m, c, TaprioTrafficClassEntry, TaprioEntryIndex, TaprioEntryPreemption);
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

// A netlink socket of one protocol, which sends a request and reads what comes back for it.
class NetlinkSocket {
public:
    explicit NetlinkSocket(int protocol, const char *name) : m_name(name) {
        m_fd = ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, protocol);
        if (m_fd < 0) {
            m_error = describe(errno);
            return;
        }
        const int one = 1;
        (void)::setsockopt(m_fd, SOL_NETLINK, NETLINK_EXT_ACK, &one, sizeof one);
        sockaddr_nl local{};
        local.nl_family = AF_NETLINK;
        if (::bind(m_fd, reinterpret_cast<sockaddr *>(&local), sizeof local) != 0) {
            m_error = describe(errno);
            ::close(m_fd);
            m_fd = -1;
        }
        m_seq = static_cast<quint32>(::time(nullptr));
    }
    ~NetlinkSocket() {
        if (m_fd >= 0)
            ::close(m_fd);
    }
    NetlinkSocket(const NetlinkSocket &) = delete;
    NetlinkSocket &operator=(const NetlinkSocket &) = delete;

    bool isValid() const { return m_fd >= 0; }
    QString error() const { return m_error; }
    // The errno value of the kernel's refusal of the last request, or 0.
    int code() const { return m_code; }

    // Sends `message` and waits for its acknowledgement; a reply that comes before it is stored in `reply`. Returns
    // false if the kernel refused the request, with its message in error() and its errno value in code().
    bool request(QByteArray message, QByteArray *reply = nullptr) {
        m_code = 0;
        const quint32 seq = ++m_seq;
        std::memcpy(message.data() + offsetof(nlmsghdr, nlmsg_seq), &seq, sizeof seq);
        sockaddr_nl kernel{};
        kernel.nl_family = AF_NETLINK;
        if (::sendto(m_fd, message.constData(), static_cast<std::size_t>(message.size()), 0,
                     reinterpret_cast<sockaddr *>(&kernel), sizeof kernel) < 0) {
            m_error = describe(errno);
            return false;
        }
        for (;;) {
            char buffer[8192];
            const ssize_t n = ::recv(m_fd, buffer, sizeof buffer, 0);
            if (n < 0 && errno == EINTR)
                continue;
            if (n < static_cast<ssize_t>(MessageHeader)) {
                m_error = QStringLiteral("%1: no acknowledgement").arg(QLatin1String(m_name));
                return false;
            }
            // A datagram may hold several messages: the reply and the acknowledgement after it.
            std::size_t at = 0;
            while (at + MessageHeader <= static_cast<std::size_t>(n)) {
                nlmsghdr h{};
                std::memcpy(&h, buffer + at, sizeof h);
                if (h.nlmsg_len < MessageHeader || at + h.nlmsg_len > static_cast<std::size_t>(n))
                    break;
                if (h.nlmsg_seq == seq) {
                    if (h.nlmsg_type == NLMSG_ERROR && h.nlmsg_len >= MessageHeader + sizeof(nlmsgerr)) {
                        const nlmsgerr *err = errorOf(buffer + at);
                        if (err->error == 0)
                            return true;
                        m_code = -err->error;
                        m_error = netlinkError(buffer + at, static_cast<qsizetype>(h.nlmsg_len), m_code);
                        return false;
                    }
                    if (h.nlmsg_type != NLMSG_DONE && reply)
                        *reply = QByteArray(buffer + at, static_cast<qsizetype>(h.nlmsg_len));
                }
                at += align4(h.nlmsg_len);
            }
        }
    }

private:
    QString describe(int code) const {
        return QStringLiteral("%1: %2").arg(QLatin1String(m_name), QString::fromLocal8Bit(std::strerror(code)));
    }

    const char *m_name;
    QString m_error;
    int m_fd = -1;
    int m_code = 0;
    quint32 m_seq = 0;
};

// The number of ethtool's generic netlink family, which the kernel gives out when it registers it; 0 on error.
quint16 ethtoolFamily(NetlinkSocket *socket) {
    GenericMessage m(GENL_ID_CTRL, CTRL_CMD_GETFAMILY, 1);
    m.string(CTRL_ATTR_FAMILY_NAME, "ethtool");
    QByteArray reply;
    if (!socket->request(m.finish(), &reply) || reply.size() < GenericHeaders)
        return 0;
    for (const auto &[type, data] : attributesOf(reply.mid(GenericHeaders))) {
        if (type == CTRL_ATTR_FAMILY_ID)
            return valueOf<quint16>(data);
    }
    return 0;
}

void interfaceHeader(Message *m, int ifindex) {
    const qsizetype header = m->begin(MacMergeHeader);
    m->value<quint32>(EthtoolHeaderIndex, static_cast<quint32>(ifindex));
    m->end(header);
}

} // namespace

QByteArray macMergeSetMessage(quint16 family, int ifindex, const QTsnConfiguration::FramePreemption &preemption) {
    GenericMessage m(family, EthtoolMacMergeSet, EthtoolGenericVersion);
    interfaceHeader(&m, ifindex);
    const quint8 on = preemption.enabled ? 1 : 0;
    m.value<quint8>(MacMergePmacEnabled, on);
    m.value<quint8>(MacMergeTxEnabled, on);
    if (preemption.enabled) {
        m.value<quint8>(MacMergeVerifyEnabled, preemption.verify ? 1 : 0);
        m.value<quint32>(MacMergeVerifyTime, static_cast<quint32>(preemption.verifyTime));
        m.value<quint32>(MacMergeTxMinFragSize, static_cast<quint32>(preemption.minimumFragmentSize));
    } else {
        m.value<quint8>(MacMergeVerifyEnabled, 0);
    }
    return m.finish();
}

QByteArray macMergeGetMessage(quint16 family, int ifindex) {
    GenericMessage m(family, EthtoolMacMergeGet, EthtoolGenericVersion);
    interfaceHeader(&m, ifindex);
    return m.finish();
}

QTsnInterface::PreemptionStatus macMergeStatusFromReply(const QByteArray &reply) {
    QTsnInterface::PreemptionStatus status;
    if (reply.size() < GenericHeaders)
        return status;
    status.supported = true;
    bool pmac = false;
    bool tx = false;
    for (const auto &[type, data] : attributesOf(reply.mid(GenericHeaders))) {
        switch (type) {
        case MacMergePmacEnabled:
            pmac = valueOf<quint8>(data) != 0;
            break;
        case MacMergeTxEnabled:
            tx = valueOf<quint8>(data) != 0;
            break;
        case MacMergeTxActive:
            status.active = valueOf<quint8>(data) != 0;
            break;
        case MacMergeTxMinFragSize:
            status.minimumFragmentSize = static_cast<int>(valueOf<quint32>(data));
            break;
        case MacMergeVerifyStatus: {
            const quint8 v = valueOf<quint8>(data);
            status.verification = v <= QTsnInterface::VerificationDisabled ? static_cast<QTsnInterface::Verification>(v)
                                                                           : QTsnInterface::VerificationUnknown;
            break;
        }
        default:
            break;
        }
    }
    status.enabled = pmac && tx;
    return status;
}

bool setMacMerge(int ifindex, const QTsnConfiguration::FramePreemption &preemption, QString *error) {
    NetlinkSocket socket(NETLINK_GENERIC, "ethtool");
    if (!socket.isValid()) {
        *error = socket.error();
        return false;
    }
    const quint16 family = ethtoolFamily(&socket);
    if (family == 0) {
        *error = QStringLiteral("ethtool: the kernel has no ethtool netlink interface");
        return false;
    }
    if (!socket.request(macMergeSetMessage(family, ifindex, preemption))) {
        *error = socket.code() == EOPNOTSUPP
                     ? QStringLiteral("the interface has no MAC merge layer, so its frames cannot be preempted")
                     : socket.error();
        return false;
    }
    return true;
}

bool macMergeStatus(int ifindex, QTsnInterface::PreemptionStatus *status, QString *error) {
    *status = QTsnInterface::PreemptionStatus();
    NetlinkSocket socket(NETLINK_GENERIC, "ethtool");
    if (!socket.isValid()) {
        *error = socket.error();
        return false;
    }
    const quint16 family = ethtoolFamily(&socket);
    if (family == 0) {
        *error = QStringLiteral("ethtool: the kernel has no ethtool netlink interface");
        return false;
    }
    QByteArray reply;
    if (!socket.request(macMergeGetMessage(family, ifindex), &reply)) {
        *error = socket.error();
        return false;
    }
    *status = macMergeStatusFromReply(reply);
    return true;
}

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
    NetlinkSocket socket(NETLINK_ROUTE, "rtnetlink");
    if (!socket.isValid()) {
        *error = socket.error();
        return false;
    }
    for (qsizetype i = 0; i < messages.size(); ++i) {
        if (socket.request(messages.at(i)))
            continue;
        const int code = socket.code();
        if (i == 0 && firstMayFail && (code == ENOENT || code == EINVAL))
            continue;
        *error = socket.error();
        return false;
    }
    return true;
}

} // namespace QtTsnPrivate
