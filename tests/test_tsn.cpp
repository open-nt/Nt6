// MIT License - see LICENSE
//
// Nt Tsn: the arithmetic of schedules, streams and credit-based shapers, the JSON configuration and its checks, the
// rtnetlink messages and tc commands for taprio, mqprio, etf and cbs, the clocks and the cycle timer, statistics and
// the ring buffer across two threads, the monitor's signals, and launch-time datagrams on the loopback interface. Frame
// preemption: its settings and checks, the per-class entries of taprio and mqprio, and ethtool's MAC merge messages,
// with the kernel's answer for an interface that has none. No qdisc is installed: that needs a multi-queue interface
// and CAP_NET_ADMIN.
#include <QtCore>
#include <QtTsn>

#include "qtsnnetlink_linux_p.h"
#include "qtsnptpmanagement_p.h"

#include <linux/genetlink.h>
#include <linux/netlink.h>
#include <linux/pkt_sched.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <thread>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

QTsnSchedule threeWindows() {
    QTsnSchedule s;
    s.appendEntry(0x1, 100000);
    s.appendEntry(0x2, 300000);
    s.appendEntry(0x4, 600000);
    return s;
}

void testSchedule() {
    QTsnSchedule s = threeWindows();
    CHECK(s.isValid());
    CHECK(s.effectiveCycleTime() == 1000000);
    CHECK(s.gateOpenTime(0) == 100000);
    CHECK(s.gateOpenTime(1) == 300000);
    CHECK(s.gateOpenTime(2) == 600000);
    CHECK(s.gateOpenTime(3) == 0);
    CHECK(qAbs(s.utilization(1) - 0.3) < 1e-9);

    qint64 end = 0;
    CHECK(s.nextGateOpen(0, 0, &end) == 0 && end == 100000);
    CHECK(s.nextGateOpen(0, 50000, &end) == 50000 && end == 100000);
    CHECK(s.nextGateOpen(0, 100000, &end) == 1000000 && end == 1100000);
    CHECK(s.nextGateOpen(1, 0, &end) == 100000 && end == 400000);
    CHECK(s.nextGateOpen(2, 2999999, &end) == 2999999 && end == 3000000);
    CHECK(s.nextGateOpen(3, 0) == -1);

    // A window runs on across entries that keep the gate open.
    QTsnSchedule joined;
    joined.appendEntry(0x3, 100);
    joined.appendEntry(0x1, 100);
    joined.appendEntry(0x2, 800);
    CHECK(joined.nextGateOpen(0, 50, &end) == 50 && end == 200);

    // Cycles also repeat before the base time.
    QTsnSchedule based = threeWindows();
    based.setBaseTime(10000000);
    CHECK(based.nextGateOpen(1, 9000000, &end) == 9100000 && end == 9400000);

    // A longer cycle leaves the last gates open; a shorter one is not valid.
    QTsnSchedule longer = threeWindows();
    longer.setCycleTime(2000000);
    CHECK(longer.isValid());
    CHECK(longer.gateOpenTime(2) == 1600000);
    longer.setCycleTime(500000);
    CHECK(!longer.isValid());

    QTsnSchedule bad;
    CHECK(!bad.isValid());
    bad.appendEntry(0x1, 0);
    CHECK(!bad.isValid());
    bad.clear();
    bad.appendEntry(0x1, qint64(1) << 33);
    CHECK(!bad.isValid());
}

void testStreamAndShaper() {
    QTsnStream video(QStringLiteral("video"), QHostAddress(QStringLiteral("239.0.0.10")), 5004, 4, 125000, 1400);
    CHECK(video.isValid());
    CHECK(video.bandwidth() == 92288000);         // (1400 + 42) * 8 bits every 125 us
    CHECK(video.transmissionTime(1000) == 11536); // at 1 Gbit/s
    video.setFramesPerPeriod(2);
    CHECK(video.bandwidth() == 184576000);
    video.setFramesPerPeriod(1);

    QTsnStream invalid;
    CHECK(!invalid.isValid());
    CHECK(invalid.bandwidth() == 0);
    QTsnStream badVlan = video;
    badVlan.setVlanId(4095);
    CHECK(!badVlan.isValid());

    const QTsnCreditShaper shaper = QTsnCreditShaper::forStreams({video}, 1000);
    CHECK(shaper.isValid());
    CHECK(shaper.idleSlope() == 92288);
    CHECK(shaper.sendSlope() == -907712);
    CHECK(shaper.hiCredit() == 141);
    CHECK(shaper.loCredit() == -1309);

    QTsnStream greedy = video;
    greedy.setPeriod(10000); // 1.15 Gbit/s: more than the link
    CHECK(!QTsnCreditShaper::forStreams({greedy}, 1000).isValid());
}

QTsnConfiguration sampleConfiguration() {
    QTsnConfiguration c;
    c.setInterfaceName(QStringLiteral("eth0"));
    c.setTrafficClassCount(3);
    QList<int> map(16, 2);
    map[3] = 0;
    map[4] = 1;
    c.setPriorityMap(map);
    c.setQueues({{1, 0}, {1, 1}, {2, 2}});
    QTsnSchedule s = threeWindows();
    s.setBaseTime(Q_INT64_C(1765750000000000123));
    c.setSchedule(s);
    c.setOffload(QTsnConfiguration::TxTimeAssist);
    c.setTxTimeDelay(200000);
    c.setLaunchTimes({{0, 150000, false, true}});
    QTsnStream control(QStringLiteral("control"), QHostAddress(QStringLiteral("239.0.0.1")), 7000, 3, 1000000, 128);
    QTsnStream video(QStringLiteral("video"), QHostAddress(QStringLiteral("239.0.0.10")), 5004, 4, 125000, 1400);
    c.setStreams({control, video});
    c.setCreditShaper(1, QTsnCreditShaper::forStreams({video}, 1000));
    return c;
}

void testConfiguration() {
    const QTsnConfiguration c = sampleConfiguration();
    CHECK(c.validate().isEmpty());
    CHECK(c.trafficClassForPriority(3) == 0);
    CHECK(c.trafficClassForPriority(16) == -1);

    QString error;
    const QTsnConfiguration back = QTsnConfiguration::fromJson(c.toJson(), &error);
    CHECK(error.isEmpty());
    CHECK(back == c);
    CHECK(back.schedule().baseTime() == Q_INT64_C(1765750000000000123)); // kept exactly, as a string

    const QByteArray json = R"({
        "interface": "eth1", "trafficClasses": 2,
        "priorityMap": [1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1],
        "queues": [{"count": 1, "offset": 0}, {"count": 1, "offset": 1}],
        "offload": "full",
        "schedule": {"baseTime": 0, "cycleTime": 500000,
                     "entries": [{"gates": "0x1", "interval": 100000, "command": "hold"},
                                 {"gates": 2, "interval": 400000, "command": "release"}]}
    })";
    const QTsnConfiguration parsed = QTsnConfiguration::fromJson(json, &error);
    CHECK(error.isEmpty());
    CHECK(parsed.interfaceName() == QStringLiteral("eth1"));
    CHECK(parsed.offload() == QTsnConfiguration::FullOffload);
    CHECK(parsed.schedule().entries().size() == 2);
    CHECK(parsed.schedule().entries().at(0).command == QTsnSchedule::SetAndHold);
    CHECK(parsed.schedule().entries().at(1).gateMask == 2);
    CHECK(parsed.schedule().cycleTime() == 500000);
    CHECK(parsed.isValid());

    QTsnConfiguration::fromJson("[1, 2]", &error);
    CHECK(!error.isEmpty());
    QTsnConfiguration::fromJson(R"({"offload": "magic"})", &error);
    CHECK(error.contains(QStringLiteral("magic")));

    QTsnConfiguration broken = c;
    broken.setTrafficClassCount(2);
    const QStringList problems = broken.validate();
    CHECK(problems.size() >= 3); // the map, the queues and a gate mask name class 2
    QTsnConfiguration gaps = c;
    gaps.setQueues({{1, 0}, {1, 2}, {1, 3}});
    CHECK(!gaps.isValid());
    QTsnConfiguration both = c;
    both.setCreditShaper(0, QTsnCreditShaper::forStreams({c.streams().at(0)}, 1000));
    CHECK(!both.isValid());
    QTsnConfiguration tight = c;
    QTsnSchedule small;
    small.appendEntry(0x1, 1000); // 1 us for the control stream's 1.36 us frame
    small.appendEntry(0x6, 999000);
    tight.setSchedule(small);
    CHECK(tight.validate().join(QLatin1Char('\n')).contains(QStringLiteral("control")));
}

struct Attribute {
    quint16 type = 0;
    QByteArray data;
};

QList<Attribute> attributes(const QByteArray &data) {
    QList<Attribute> list;
    qsizetype at = 0;
    while (at + 4 <= data.size()) {
        nlattr a{};
        std::memcpy(&a, data.constData() + at, sizeof a);
        if (a.nla_len < 4 || at + a.nla_len > data.size())
            break;
        list.append({static_cast<quint16>(a.nla_type & NLA_TYPE_MASK), data.mid(at + 4, a.nla_len - 4)});
        at += (a.nla_len + 3) & ~3;
    }
    return list;
}

Attribute find(const QList<Attribute> &list, quint16 type) {
    for (const Attribute &a : list)
        if (a.type == type)
            return a;
    return {};
}

template <typename T> T as(const QByteArray &data) {
    T v{};
    std::memcpy(&v, data.constData(), qMin(sizeof v, static_cast<std::size_t>(data.size())));
    return v;
}

void testNetlink() {
    const QTsnConfiguration c = sampleConfiguration();
    const QList<QByteArray> messages = QtTsnPrivate::qdiscMessages(c, 7);
    // Remove the root, taprio, etf on the queue of class 0, cbs on the queue of class 1.
    CHECK(messages.size() == 4);
    const auto header = as<nlmsghdr>(messages.at(0));
    CHECK(header.nlmsg_type == RTM_DELQDISC);
    CHECK(header.nlmsg_len == static_cast<quint32>(messages.at(0).size()));

    const QByteArray root = messages.at(1);
    CHECK(as<nlmsghdr>(root).nlmsg_type == RTM_NEWQDISC);
    const auto tc = as<tcmsg>(root.mid(sizeof(nlmsghdr)));
    CHECK(tc.tcm_ifindex == 7 && tc.tcm_parent == TC_H_ROOT && tc.tcm_handle == 0x01000000U);
    const QList<Attribute> top = attributes(root.mid(sizeof(nlmsghdr) + sizeof(tcmsg)));
    CHECK(find(top, TCA_KIND).data == QByteArray("taprio", 7));
    const QList<Attribute> options = attributes(find(top, TCA_OPTIONS).data);
    const auto prio = as<tc_mqprio_qopt>(find(options, TCA_TAPRIO_ATTR_PRIOMAP).data);
    CHECK(prio.num_tc == 3 && prio.prio_tc_map[3] == 0 && prio.prio_tc_map[4] == 1 && prio.prio_tc_map[0] == 2);
    CHECK(prio.count[2] == 2 && prio.offset[2] == 2);
    CHECK(as<qint64>(find(options, TCA_TAPRIO_ATTR_SCHED_BASE_TIME).data) == Q_INT64_C(1765750000000000123));
    CHECK(as<qint32>(find(options, TCA_TAPRIO_ATTR_SCHED_CLOCKID).data) == CLOCK_TAI);
    CHECK(as<quint32>(find(options, TCA_TAPRIO_ATTR_FLAGS).data) == TCA_TAPRIO_ATTR_FLAG_TXTIME_ASSIST);
    CHECK(as<quint32>(find(options, TCA_TAPRIO_ATTR_TXTIME_DELAY).data) == 200000);
    const QList<Attribute> entries = attributes(find(options, TCA_TAPRIO_ATTR_SCHED_ENTRY_LIST).data);
    CHECK(entries.size() == 3);
    if (entries.size() == 3) {
        const QList<Attribute> second = attributes(entries.at(1).data);
        CHECK(as<quint32>(find(second, TCA_TAPRIO_SCHED_ENTRY_GATE_MASK).data) == 0x2);
        CHECK(as<quint32>(find(second, TCA_TAPRIO_SCHED_ENTRY_INTERVAL).data) == 300000);
        CHECK(as<quint8>(find(second, TCA_TAPRIO_SCHED_ENTRY_CMD).data) == TC_TAPRIO_CMD_SET_GATES);
    }

    const QByteArray etf = messages.at(2);
    CHECK(as<tcmsg>(etf.mid(sizeof(nlmsghdr))).tcm_parent == 0x01000001U);
    const QList<Attribute> etfTop = attributes(etf.mid(sizeof(nlmsghdr) + sizeof(tcmsg)));
    CHECK(find(etfTop, TCA_KIND).data == QByteArray("etf", 4));
    const auto etfOptions = as<tc_etf_qopt>(find(attributes(find(etfTop, TCA_OPTIONS).data), TCA_ETF_PARMS).data);
    CHECK(etfOptions.delta == 150000 && etfOptions.clockid == CLOCK_TAI && etfOptions.flags == TC_ETF_OFFLOAD_ON);

    const QByteArray cbs = messages.at(3);
    CHECK(as<tcmsg>(cbs.mid(sizeof(nlmsghdr))).tcm_parent == 0x01000002U);
    const QList<Attribute> cbsTop = attributes(cbs.mid(sizeof(nlmsghdr) + sizeof(tcmsg)));
    const auto cbsOptions = as<tc_cbs_qopt>(find(attributes(find(cbsTop, TCA_OPTIONS).data), TCA_CBS_PARMS).data);
    CHECK(cbsOptions.idleslope == 92288 && cbsOptions.sendslope == -907712);
    CHECK(cbsOptions.hicredit == 141 && cbsOptions.locredit == -1309);

    // Without a schedule the root is mqprio, its options the bare structure; full offload sets hw.
    QTsnConfiguration plain = c;
    plain.setSchedule(QTsnSchedule());
    plain.setOffload(QTsnConfiguration::FullOffload);
    plain.setLaunchTimes({});
    const QList<QByteArray> m2 = QtTsnPrivate::qdiscMessages(plain, 3);
    const QList<Attribute> top2 = attributes(m2.at(1).mid(sizeof(nlmsghdr) + sizeof(tcmsg)));
    CHECK(find(top2, TCA_KIND).data == QByteArray("mqprio", 7));
    CHECK(as<tc_mqprio_qopt>(find(top2, TCA_OPTIONS).data).hw == 1);

    // Full offload with a schedule names no clock.
    QTsnConfiguration full = c;
    full.setOffload(QTsnConfiguration::FullOffload);
    const QList<Attribute> fullOptions = attributes(
        find(attributes(QtTsnPrivate::qdiscMessages(full, 3).at(1).mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_OPTIONS)
            .data);
    CHECK(find(fullOptions, TCA_TAPRIO_ATTR_SCHED_CLOCKID).data.isEmpty());
    CHECK(as<quint32>(find(fullOptions, TCA_TAPRIO_ATTR_FLAGS).data) == TCA_TAPRIO_ATTR_FLAG_FULL_OFFLOAD);

    const QStringList commands = QTsnInterface::trafficControlCommands(c);
    CHECK(commands.size() == 3);
    CHECK(commands.value(0) ==
          QStringLiteral(
              "tc qdisc replace dev eth0 parent root handle 100 taprio num_tc 3 map 2 2 2 0 1 2 2 2 2 2 2 2 2 2 2 2 "
              "queues 1@0 1@1 2@2 base-time 1765750000000000123 sched-entry S 01 100000 sched-entry S 02 "
              "300000 sched-entry S 04 600000 flags 0x1 txtime-delay 200000 clockid CLOCK_TAI"));
    CHECK(commands.value(1) ==
          QStringLiteral("tc qdisc replace dev eth0 parent 100:1 etf clockid CLOCK_TAI delta 150000 offload"));
    CHECK(commands.value(2) == QStringLiteral("tc qdisc replace dev eth0 parent 100:2 cbs idleslope 92288 sendslope "
                                              "-907712 hicredit 141 locredit -1309 offload 0"));
}

QTsnConfiguration preemptingConfiguration() {
    QTsnConfiguration c = sampleConfiguration();
    c.setOffload(QTsnConfiguration::FullOffload);
    QTsnConfiguration::FramePreemption fp;
    fp.enabled = true;
    fp.minimumFragmentSize = 124;
    fp.preemptibleClasses = {2};
    c.setFramePreemption(fp);
    return c;
}

// A generic netlink message's command and attributes.
std::pair<quint8, QList<Attribute>> genericMessage(const QByteArray &m) {
    const auto g = as<genlmsghdr>(m.mid(sizeof(nlmsghdr)));
    return {g.cmd, attributes(m.mid(sizeof(nlmsghdr) + sizeof(genlmsghdr)))};
}

void testPreemption() {
    // Off by default, and then not written to the JSON.
    QTsnConfiguration plain = sampleConfiguration();
    CHECK(!plain.framePreemption().enabled && plain.framePreemption().preemptibleClasses.isEmpty());
    CHECK(!plain.toJson().contains("framePreemption"));
    CHECK(!plain.isPreemptible(2));

    const QTsnConfiguration c = preemptingConfiguration();
    CHECK(c.isValid());
    CHECK(c.isPreemptible(2) && !c.isPreemptible(0) && !c.isPreemptible(1));
    const QByteArray json = c.toJson();
    CHECK(json.contains("\"framePreemption\""));
    QString error;
    const QTsnConfiguration back = QTsnConfiguration::fromJson(json, &error);
    CHECK(error.isEmpty());
    CHECK(back == c);
    CHECK(back.framePreemption().minimumFragmentSize == 124);
    QTsnConfiguration differs = c;
    QTsnConfiguration::FramePreemption other = c.framePreemption();
    other.verify = false;
    differs.setFramePreemption(other);
    CHECK(differs != c);

    // What validate() says.
    auto problemsWith = [](void (*change)(QTsnConfiguration::FramePreemption *, QTsnConfiguration *)) {
        QTsnConfiguration t = preemptingConfiguration();
        QTsnConfiguration::FramePreemption fp = t.framePreemption();
        change(&fp, &t);
        t.setFramePreemption(fp);
        return t.validate().join(QLatin1Char('\n'));
    };
    CHECK(problemsWith([](QTsnConfiguration::FramePreemption *, QTsnConfiguration *t) {
              t->setOffload(QTsnConfiguration::TxTimeAssist);
          }).contains(QStringLiteral("full offload")));
    CHECK(problemsWith([](QTsnConfiguration::FramePreemption *fp, QTsnConfiguration *) {
              fp->preemptibleClasses.clear();
          }).contains(QStringLiteral("no traffic class is preemptible")));
    CHECK(problemsWith([](QTsnConfiguration::FramePreemption *fp, QTsnConfiguration *) {
              fp->preemptibleClasses = {0, 1, 2};
          }).contains(QStringLiteral("at least one must be express")));
    CHECK(problemsWith([](QTsnConfiguration::FramePreemption *fp, QTsnConfiguration *) {
              fp->minimumFragmentSize = 100;
          }).contains(QStringLiteral("60, 124, 188 or 252")));
    CHECK(problemsWith([](QTsnConfiguration::FramePreemption *fp, QTsnConfiguration *) {
              fp->verifyTime = 0;
          }).contains(QStringLiteral("1 to 128")));
    CHECK(problemsWith([](QTsnConfiguration::FramePreemption *fp, QTsnConfiguration *) {
              fp->preemptibleClasses = {2, 5};
          }).contains(QStringLiteral("traffic class 5 is preemptible, but it does not exist")));

    // taprio: one entry for each class, express (1) or preemptible (2). TCA_TAPRIO_ATTR_TC_ENTRY is 12, its index 1
    // and its fp 3.
    const QList<Attribute> options = attributes(
        find(attributes(QtTsnPrivate::qdiscMessages(c, 7).at(1).mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_OPTIONS)
            .data);
    QList<quint32> fpOfClass;
    for (const Attribute &a : options) {
        if (a.type != 12)
            continue;
        const QList<Attribute> entry = attributes(a.data);
        CHECK(as<quint32>(find(entry, 1).data) == static_cast<quint32>(fpOfClass.size()));
        fpOfClass.append(as<quint32>(find(entry, 3).data));
    }
    CHECK(fpOfClass == QList<quint32>({1, 1, 2}));
    // Without preemption there are none.
    bool any = false;
    for (const Attribute &a :
         attributes(find(attributes(QtTsnPrivate::qdiscMessages(plain, 7).at(1).mid(sizeof(nlmsghdr) + sizeof(tcmsg))),
                         TCA_OPTIONS)
                        .data))
        any = any || a.type == 12;
    CHECK(!any);

    // mqprio: the structure, then the entries (TCA_MQPRIO_TC_ENTRY is 5, its index 1 and its fp 2).
    QTsnConfiguration mq = c;
    mq.setSchedule(QTsnSchedule());
    mq.setLaunchTimes({});
    const QByteArray mqOptions =
        find(attributes(QtTsnPrivate::qdiscMessages(mq, 7).at(1).mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_OPTIONS)
            .data;
    CHECK(as<tc_mqprio_qopt>(mqOptions).num_tc == 3 && as<tc_mqprio_qopt>(mqOptions).hw == 1);
    const QList<Attribute> mqEntries =
        attributes(mqOptions.mid(static_cast<qsizetype>((sizeof(tc_mqprio_qopt) + 3) & ~std::size_t(3))));
    CHECK(mqEntries.size() == 3);
    if (mqEntries.size() == 3) {
        CHECK(mqEntries.at(2).type == 5);
        CHECK(as<quint32>(find(attributes(mqEntries.at(2).data), 1).data) == 2);
        CHECK(as<quint32>(find(attributes(mqEntries.at(2).data), 2).data) == 2);
        CHECK(as<quint32>(find(attributes(mqEntries.at(0).data), 2).data) == 1);
    }

    // ethtool's MAC merge request (ETHTOOL_MSG_MM_SET is 43): the interface in the header, then pmac-enabled (2),
    // tx-enabled (3), verify-enabled (7), verify-time (9) and tx-min-frag-size (5).
    const QByteArray set = QtTsnPrivate::macMergeSetMessage(0x1d, 7, c.framePreemption());
    CHECK(as<nlmsghdr>(set).nlmsg_type == 0x1d);
    CHECK(as<nlmsghdr>(set).nlmsg_len == static_cast<quint32>(set.size()));
    const auto [setCommand, setAttributes] = genericMessage(set);
    CHECK(setCommand == 43);
    CHECK(as<quint32>(find(attributes(find(setAttributes, 1).data), 1).data) == 7);
    CHECK(as<quint8>(find(setAttributes, 2).data) == 1 && as<quint8>(find(setAttributes, 3).data) == 1);
    CHECK(as<quint8>(find(setAttributes, 7).data) == 1);
    CHECK(as<quint32>(find(setAttributes, 9).data) == 10);
    CHECK(as<quint32>(find(setAttributes, 5).data) == 124);
    const auto [offCommand, offAttributes] = genericMessage(QtTsnPrivate::macMergeSetMessage(0x1d, 7, {}));
    CHECK(offCommand == 43);
    CHECK(as<quint8>(find(offAttributes, 2).data) == 0 && as<quint8>(find(offAttributes, 3).data) == 0);
    CHECK(genericMessage(QtTsnPrivate::macMergeGetMessage(0x1d, 7)).first == 42);

    // The kernel's reply: pmac and tx on, tx active (4), 60-byte fragments, verification succeeded (8 = 3).
    QByteArray reply(static_cast<qsizetype>(sizeof(nlmsghdr) + sizeof(genlmsghdr)), '\0');
    auto attribute = [&reply](quint16 type, const QByteArray &value) {
        nlattr a{};
        a.nla_len = static_cast<quint16>(sizeof a + static_cast<std::size_t>(value.size()));
        a.nla_type = type;
        reply.append(reinterpret_cast<const char *>(&a), sizeof a);
        reply.append(value);
        while (reply.size() % 4)
            reply.append('\0');
    };
    attribute(2, QByteArray(1, '\1'));
    attribute(3, QByteArray(1, '\1'));
    attribute(4, QByteArray(1, '\1'));
    const quint32 sixty = 60;
    attribute(5, QByteArray(reinterpret_cast<const char *>(&sixty), sizeof sixty));
    attribute(8, QByteArray(1, '\3'));
    const QTsnInterface::PreemptionStatus status = QtTsnPrivate::macMergeStatusFromReply(reply);
    CHECK(status.supported && status.enabled && status.active);
    CHECK(status.verification == QTsnInterface::VerificationSucceeded);
    CHECK(status.minimumFragmentSize == 60);
    CHECK(!QtTsnPrivate::macMergeStatusFromReply(QByteArray()).supported);

    // The commands: ethtool first, then taprio with fp.
    const QStringList commands = QTsnInterface::trafficControlCommands(c);
    CHECK(commands.value(0) == QStringLiteral("ethtool --set-mm eth0 pmac-enabled on tx-enabled on verify-enabled on "
                                              "verify-time 10 tx-min-frag-size 124"));
    CHECK(commands.value(1).contains(QStringLiteral(" queues 1@0 1@1 2@2 fp E E P base-time ")));
    CHECK(commands.value(1).endsWith(QStringLiteral(" flags 0x2")));
    CHECK(!QTsnInterface::trafficControlCommands(plain).join(QLatin1Char(' ')).contains(QStringLiteral("ethtool")));

    // The loopback interface has no MAC merge layer: the kernel says so (or refuses a request without
    // CAP_NET_ADMIN), and the interface reports no preemption.
    QTsnInterface lo(QStringLiteral("lo"));
    CHECK(!lo.preemptionStatus().supported);
    CHECK(!(lo.capabilities() & QTsnInterface::FramePreemption));
    QTsnInterface::PreemptionStatus loStatus;
    QString loError;
    CHECK(!QtTsnPrivate::macMergeStatus(lo.index(), &loStatus, &loError));
    CHECK(!loError.isEmpty());
    CHECK(!QtTsnPrivate::setMacMerge(lo.index(), c.framePreemption(), &loError));
    CHECK(!loError.isEmpty());
    CHECK(!QTsnInterface(QStringLiteral("nt-no-such0")).preemptionStatus().supported);
}

void testInterface() {
    QTsnInterface lo(QStringLiteral("lo"));
    CHECK(lo.exists());
    CHECK(lo.index() > 0);
    CHECK(!(lo.capabilities() & QTsnInterface::HardwareClock));
    // Linux does not report offloads; a driver shows them when apply() asks.
    CHECK(!(lo.capabilities() & (QTsnInterface::HardwareScheduling | QTsnInterface::HardwareCreditShaping |
                                 QTsnInterface::HardwareLaunchTime)));
    CHECK(lo.clockIndex() == -1);
    CHECK(!lo.clock().isValid());
    CHECK(QTsnInterface::interfaceNames().contains(QStringLiteral("lo")));

    QTsnInterface missing(QStringLiteral("nt-no-such0"));
    CHECK(!missing.exists());
    CHECK(!missing.reset());
    CHECK(missing.errorString().contains(QStringLiteral("no such interface")));

    // A configuration with problems is refused before anything is sent.
    QTsnConfiguration broken = sampleConfiguration();
    broken.setTrafficClassCount(0);
    CHECK(!lo.apply(broken));
    CHECK(!lo.errorString().isEmpty());
    // So is one that needs more queues than the interface has (lo has one).
    CHECK(!lo.apply(sampleConfiguration()));
    CHECK(lo.errorString().contains(QStringLiteral("transmit queues")));
}

void testClock() {
    const QTsnClock tai;
    CHECK(tai.isValid());
    CHECK(!tai.isHardwareClock());
    CHECK(tai == QTsnClock::systemClock());
    const qint64 a = tai.now();
    const qint64 b = tai.now();
    CHECK(a > 0 && b >= a);
    qint64 uncertainty = -1;
    CHECK(tai.offsetFromSystemClock(&uncertainty) == 0 && uncertainty == 0);

    const QTsnClock missing = QTsnClock::fromDevice(QStringLiteral("/dev/nt-no-such-ptp"));
    CHECK(!missing.isValid());
    CHECK(missing.now() == -1);
    CHECK(!missing.errorString().isEmpty());
    CHECK(missing != tai);
    missing.offsetFromSystemClock(&uncertainty);
    CHECK(uncertainty == -1);
    const QTsnClock none = QTsnClock::fromInterface(QStringLiteral("lo"));
    CHECK(!none.isValid());
    CHECK(none.errorString().contains(QStringLiteral("no PTP hardware clock")));
}

void testCycleTimer() {
    CHECK(QTsnCycleTimer::nextCycleStart(1500, 0, 1000) == 2000);
    CHECK(QTsnCycleTimer::nextCycleStart(2000, 0, 1000) == 3000);
    CHECK(QTsnCycleTimer::nextCycleStart(-500, 0, 1000) == 0);
    CHECK(QTsnCycleTimer::nextCycleStart(-1000, 0, 1000) == 0);
    CHECK(QTsnCycleTimer::nextCycleStart(-1001, 0, 1000) == -1000);
    CHECK(QTsnCycleTimer::nextCycleStart(5, 3, 0) == -1);

    QTsnStatistics statistics;
    QTsnCycleTimer timer;
    timer.setCycleTime(2000000); // 2 ms
    timer.setBaseTime(500000);
    timer.setStatistics(&statistics);
    qint64 previous = -1;
    quint64 missedBefore = 0;
    bool regular = true;
    for (int i = 0; i < 5; ++i) {
        const qint64 cycle = timer.waitForNextCycle();
        const qint64 now = QTsnClock().now();
        // On a loaded machine the thread can wake late and skip cycles; it must count each one it skips.
        const auto skipped = static_cast<qint64>(timer.missedCycles() - missedBefore);
        missedBefore = timer.missedCycles();
        if (cycle < 0 || (cycle - 500000) % 2000000 != 0 || now < cycle ||
            (previous >= 0 && cycle != previous + 2000000 * (1 + skipped)))
            regular = false;
        previous = cycle;
    }
    CHECK(regular);
    CHECK(timer.cycleCount() == 5);
    CHECK(statistics.snapshot().cycles == 5);
    CHECK(timer.maxWakeLatency() >= timer.lastWakeLatency());

    // Sleeping through cycles counts them as missed and moves on to the current one.
    QThread::msleep(11);
    const qint64 late = timer.waitForNextCycle();
    CHECK(late > previous + 2000000);
    CHECK(timer.missedCycles() >= missedBefore + 4);
    CHECK(statistics.snapshot().missedCycles == timer.missedCycles());

    // A phase offset wakes before the cycle but returns its start.
    timer.setPhaseOffset(-300000);
    const qint64 cycle = timer.waitForNextCycle();
    CHECK((cycle - 500000) % 2000000 == 0);
    timer.resetStatistics();
    CHECK(timer.cycleCount() == 0 && timer.missedCycles() == 0);
}

void testStatisticsAndRingBuffer() {
    QTsnStatistics s;
    s.recordCycle(500);
    s.recordCycle(200, 3);
    s.recordSent(2);
    s.recordReceived(1000);
    s.recordReceived();
    s.recordLaunchTimeErrors(4);
    const QTsnStatistics::Snapshot snap = s.snapshot();
    CHECK(snap.cycles == 2 && snap.missedCycles == 3);
    CHECK(snap.lastWakeLatency == 200 && snap.maxWakeLatency == 500);
    CHECK(snap.framesSent == 2 && snap.framesReceived == 2 && snap.maxReceiveLatency == 1000);
    CHECK(snap.launchTimeErrors == 4);
    s.reset();
    CHECK(s.snapshot().cycles == 0 && s.snapshot().maxWakeLatency == 0);

    QTsnRingBuffer<int> small(3);
    CHECK(small.capacity() == 4);
    CHECK(small.isEmpty());
    for (int i = 0; i < 4; ++i)
        CHECK(small.push(i));
    CHECK(!small.push(99));
    int v = -1;
    CHECK(small.pop(&v) && v == 0);
    CHECK(small.size() == 3);

    // One producer and one consumer thread, in order, with nothing lost.
    QTsnRingBuffer<quint64> ring(64);
    constexpr quint64 count = 200000;
    std::thread producer([&ring] {
        for (quint64 i = 0; i < count;) {
            if (ring.push(i))
                ++i;
            else
                std::this_thread::yield();
        }
    });
    quint64 expected = 0;
    bool ordered = true;
    while (expected < count) {
        quint64 got = 0;
        if (ring.pop(&got)) {
            ordered = ordered && got == expected;
            ++expected;
        } else {
            std::this_thread::yield();
        }
    }
    producer.join();
    CHECK(ordered);
    CHECK(ring.isEmpty());
}

void testMonitor() {
    QTsnStatistics statistics;
    QTsnMonitor monitor;
    monitor.setStatistics(&statistics);
    monitor.setInterval(10);
    CHECK(monitor.statistics() == &statistics);
    CHECK(monitor.interval() == 10);
    quint64 missed = 0;
    quint64 dropped = 0;
    int samples = 0;
    QObject::connect(&monitor, &QTsnMonitor::deadlinesMissed, [&](quint64 cycles, quint64 frames) {
        missed += cycles;
        dropped += frames;
    });
    QObject::connect(&monitor, &QTsnMonitor::sampled, [&] { ++samples; });
    monitor.start();
    CHECK(monitor.isActive());
    CHECK(samples == 1);
    statistics.recordCycle(100, 2);
    statistics.recordLaunchTimeErrors(1);
    QElapsedTimer t;
    t.start();
    while (missed == 0 && t.elapsed() < 2000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    CHECK(missed == 2 && dropped == 1);
    CHECK(monitor.snapshot().missedCycles == 2);
    CHECK(monitor.clockOffset() == 0); // the system clock against itself
    monitor.stop();
    CHECK(!monitor.isActive());
}

// A ptp4l stand-in on a Unix socket: it answers the management GETs it is sent with the data sets of a clock that
// receives the time from a grandmaster, and, like ptp4l with gPTP.cfg, ignores messages whose transportSpecific is
// not 1.
class FakePtp4l {
public:
    explicit FakePtp4l(const QString &path) : m_path(QFile::encodeName(path)) {
        ::unlink(m_path.constData());
        m_fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::memcpy(addr.sun_path, m_path.constData(), static_cast<std::size_t>(m_path.size()));
        m_bound = ::bind(m_fd, reinterpret_cast<const sockaddr *>(&addr), sizeof(addr)) == 0;
    }
    ~FakePtp4l() {
        ::close(m_fd);
        ::unlink(m_path.constData());
    }
    FakePtp4l(const FakePtp4l &) = delete;
    FakePtp4l &operator=(const FakePtp4l &) = delete;

    bool isBound() const { return m_bound; }
    int requests = 0;
    int ignored = 0;
    quint8 portState = 9; // SLAVE

    // Answers what has arrived.
    void serve() {
        char buffer[1500];
        for (;;) {
            sockaddr_un from{};
            socklen_t fromLength = sizeof(from);
            const ssize_t n =
                ::recvfrom(m_fd, buffer, sizeof(buffer), 0, reinterpret_cast<sockaddr *>(&from), &fromLength);
            if (n <= 0)
                return;
            const QByteArray request(buffer, static_cast<qsizetype>(n));
            ++requests;
            if (request.size() < 54 || (static_cast<quint8>(request.at(0)) >> 4) != 1) {
                ++ignored;
                continue;
            }
            const quint16 id =
                static_cast<quint16>((static_cast<quint8>(request.at(52)) << 8) | static_cast<quint8>(request.at(53)));
            const QByteArray reply = response(request, id);
            ::sendto(m_fd, reply.constData(), static_cast<std::size_t>(reply.size()), 0,
                     reinterpret_cast<const sockaddr *>(&from), fromLength);
        }
    }

private:
    static void put16(QByteArray *out, quint16 v) {
        out->append(static_cast<char>(v >> 8));
        out->append(static_cast<char>(v & 0xFF));
    }
    static void put64(QByteArray *out, qint64 v) {
        for (int shift = 56; shift >= 0; shift -= 8)
            out->append(static_cast<char>((static_cast<quint64>(v) >> shift) & 0xFF));
    }

    QByteArray response(const QByteArray &request, quint16 id) const {
        static const QByteArray own = QByteArray::fromHex("001122fffe334455");
        static const QByteArray grandmaster = QByteArray::fromHex("aabbccfffeddeeff");
        QByteArray data;
        quint16 tlvType = 1;
        switch (id) {
        case 0x2000: // DEFAULT_DATA_SET
            data = QByteArray(10, '\0') + own + QByteArray(2, '\0');
            break;
        case 0x2001: // CURRENT_DATA_SET: 2 steps, 1234 ns off, 567 ns of path delay
            put16(&data, 2);
            put64(&data, 1234LL * 65536);
            put64(&data, 567LL * 65536);
            break;
        case 0x2002: // PARENT_DATA_SET
            data = QByteArray(24, '\0') + grandmaster;
            break;
        case 0x2004: // PORT_DATA_SET
            data = own + QByteArray::fromHex("0001");
            data.append(static_cast<char>(portState));
            data.append(QByteArray(15, '\0'));
            break;
        case 0xC000: { // TIME_STATUS_NP: gmPresent at 38
            data = QByteArray(38, '\0');
            data.append(QByteArray::fromHex("00000001"));
            data.append(grandmaster);
            break;
        }
        default: // MANAGEMENT_ERROR_STATUS: NO_SUCH_ID
            tlvType = 2;
            put16(&data, 0x0002);
            put16(&data, id);
            data.append(QByteArray(4, '\0'));
            break;
        }
        QByteArray reply = request.left(48);
        reply[46] = 2; // RESPONSE
        put16(&reply, tlvType);
        if (tlvType == 1) {
            put16(&reply, static_cast<quint16>(2 + data.size()));
            put16(&reply, id);
        } else {
            put16(&reply, static_cast<quint16>(data.size()));
        }
        reply.append(data);
        reply[2] = static_cast<char>(reply.size() >> 8);
        reply[3] = static_cast<char>(reply.size() & 0xFF);
        return reply;
    }

    QByteArray m_path;
    int m_fd = -1;
    bool m_bound = false;
};

void testPtpManagement() {
    // The messages: a GET as pmc sends it, and reading a response.
    const QByteArray get = QtTsnPtp::getMessage(0x2001, 7, 0, 1, QByteArray::fromHex("4e74fffe00000001"), 1);
    CHECK(get.size() == 54);
    CHECK(static_cast<quint8>(get.at(0)) == 0x1D); // gPTP, management
    CHECK(get.at(1) == 2 && get.at(3) == 54);
    CHECK(get.at(31) == 7 && get.at(32) == 4);
    CHECK(get.mid(34, 10) == QByteArray(10, '\xff'));
    CHECK(get.mid(48) == QByteArray::fromHex("000100022001"));
    CHECK(!QtTsnPtp::parseResponse(get).valid); // a GET is no response
    CHECK(QtTsnPtp::clockIdentityString(QByteArray::fromHex("001122fffe334455")) ==
          QStringLiteral("001122.fffe.334455"));

    QTsnMonitor::PtpStatus status;
    CHECK(!status.isSynchronized());
    status.available = true;
    status.portState = QTsnMonitor::TimeReceiver;
    status.grandmasterPresent = true;
    CHECK(status.isSynchronized());
    QTsnMonitor::PtpStatus other = status;
    CHECK(other == status);
    other.offsetFromGrandmaster = 5;
    CHECK(other != status);

    // Off by default; with no ptp4l, the status says why.
    QTemporaryDir dir;
    QTsnMonitor monitor;
    CHECK(!monitor.isPtpEnabled());
    CHECK(monitor.ptpSocket() == QStringLiteral("/var/run/ptp4l"));
    monitor.setPtpEnabled(true);
    monitor.setPtpSocket(dir.filePath(QStringLiteral("ptp4l")));
    monitor.setInterval(20);
    QList<QTsnMonitor::PtpStatus> changes;
    QObject::connect(&monitor, &QTsnMonitor::ptpStatusChanged,
                     [&](const QTsnMonitor::PtpStatus &s) { changes.append(s); });
    monitor.sample();
    CHECK(changes.size() == 1);
    CHECK(!monitor.ptpStatus().available);
    CHECK(monitor.ptpStatus().errorString.contains(QStringLiteral("not running")));

    // A ptp4l that answers.
    FakePtp4l ptp4l(dir.filePath(QStringLiteral("ptp4l")));
    CHECK(ptp4l.isBound());
    qint64 exceeded = 0;
    monitor.setClockOffsetThreshold(1000);
    QObject::connect(&monitor, &QTsnMonitor::ptpOffsetExceeded, [&](qint64 offset) { exceeded = offset; });
    monitor.start();
    QElapsedTimer t;
    t.start();
    while (!monitor.ptpStatus().available && t.elapsed() < 3000) {
        ptp4l.serve();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    const QTsnMonitor::PtpStatus ptp = monitor.ptpStatus();
    CHECK(ptp.available);
    CHECK(ptp.errorString.isEmpty());
    CHECK(ptp.portState == QTsnMonitor::TimeReceiver);
    CHECK(ptp.grandmasterPresent);
    CHECK(!ptp.isGrandmaster);
    CHECK(ptp.isSynchronized());
    CHECK(ptp.clockIdentity == QStringLiteral("001122.fffe.334455"));
    CHECK(ptp.grandmasterIdentity == QStringLiteral("aabbcc.fffe.ddeeff"));
    CHECK(ptp.offsetFromGrandmaster == 1234);
    CHECK(ptp.meanPathDelay == 567);
    CHECK(ptp.stepsRemoved == 2);
    CHECK(exceeded == 1234);
    CHECK(changes.size() == 2 && changes.last().isSynchronized());
    CHECK(ptp4l.ignored > 0 && ptp4l.ignored < ptp4l.requests); // the PTP-only copies went unanswered

    // The port loses its grandmaster: one change, to a state that is not in step.
    ptp4l.portState = 4; // LISTENING
    t.restart();
    while (monitor.ptpStatus().portState != QTsnMonitor::Listening && t.elapsed() < 3000) {
        ptp4l.serve();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    CHECK(monitor.ptpStatus().portState == QTsnMonitor::Listening);
    CHECK(!monitor.ptpStatus().isSynchronized());
    CHECK(changes.size() == 3);
    monitor.stop();
    monitor.setPtpEnabled(false);
    CHECK(!monitor.ptpStatus().available);
}

void testUdpSocket() {
    QTsnUdpSocket receiver;
    CHECK(receiver.bind(QHostAddress(QHostAddress::LocalHost), 0));
    CHECK(receiver.localPort() != 0);
    CHECK(receiver.setTimestamping(QTsnUdpSocket::SoftwareReceiveTimestamps));
    QTsnUdpSocket sender;
    sender.setPriority(3);
    CHECK(sender.bind(QHostAddress(QHostAddress::LocalHost), 0));
    CHECK(sender.priority() == 3);

    QTsnUdpSocket unbound;
    CHECK(!unbound.setLaunchTime(QTsnClock()));
    CHECK(unbound.error() == QTsnUdpSocket::NotBoundError);
    CHECK(unbound.writeDatagram("x", 1, QHostAddress(QHostAddress::LocalHost), 1) == -1);

    // A launch time needs CAP_NET_ADMIN; without an etf qdisc the datagram leaves at once.
    const bool launch = sender.setLaunchTime(QTsnClock(), QTsnUdpSocket::ReportErrors);
    CHECK(launch || sender.error() == QTsnUdpSocket::PermissionError);
    CHECK(sender.isLaunchTimeEnabled() == launch);
    CHECK(!sender.setLaunchTime(QTsnClock::fromDevice(QStringLiteral("/dev/nt-no-such-ptp"))));

    const QByteArray payload("cycle 42");
    const qint64 sentAt = QTsnClock().now();
    CHECK(sender.writeDatagram(payload.constData(), payload.size(), QHostAddress(QHostAddress::LocalHost),
                               receiver.localPort(), sentAt + 1000000) == payload.size());
    CHECK(receiver.waitForReadyRead(2000));
    char buffer[64] = {};
    QHostAddress from;
    quint16 port = 0;
    qint64 n = receiver.readDatagram(buffer, sizeof buffer, &from, &port);
    CHECK(n == payload.size() && QByteArray(buffer, static_cast<qsizetype>(n)) == payload);
    CHECK(from == QHostAddress(QHostAddress::LocalHost) && port == sender.localPort());

    // A datagram without a launch time gets a software timestamp on the loopback interface (one with a launch time
    // may not: the loopback path can clear the time the sender set), converted to TAI.
    // The kernel turns receive timestamps on with deferred work, so the first datagrams may have none.
    qint64 stamp = -1;
    qint64 before = 0;
    for (int attempt = 0; attempt < 100 && stamp < 0; ++attempt) {
        before = QTsnClock().now();
        CHECK(sender.writeDatagram(payload.constData(), payload.size(), QHostAddress(QHostAddress::LocalHost),
                                   receiver.localPort()) == payload.size());
        CHECK(receiver.waitForReadyRead(2000));
        n = receiver.readDatagram(buffer, sizeof buffer, nullptr, nullptr, &stamp);
        CHECK(n == payload.size());
        if (stamp < 0)
            QThread::msleep(10);
    }
    CHECK(stamp >= before - 1000000 && stamp < QTsnClock().now() + 1000000);
    CHECK(receiver.readDatagram(buffer, sizeof buffer) == -1 && receiver.error() == QTsnUdpSocket::WouldBlockError);
    CHECK(sender.takeLaunchTimeErrors() == 0);
    CHECK(!receiver.waitForReadyRead(10));

    QTsnUdpSocket clash;
    CHECK(!clash.bind(QHostAddress(QHostAddress::LocalHost), receiver.localPort()));
    CHECK(clash.error() == QTsnUdpSocket::AddressInUseError);
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testSchedule();
    testStreamAndShaper();
    testConfiguration();
    testNetlink();
    testPreemption();
    testInterface();
    testClock();
    testCycleTimer();
    testStatisticsAndRingBuffer();
    testMonitor();
    testPtpManagement();
    testUdpSocket();
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("nt_tsn_tests: all checks passed\n");
    return 0;
}
