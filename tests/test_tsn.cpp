// MIT License - see LICENSE
//
// Nt Tsn: the arithmetic of schedules, streams and credit-based shapers, the JSON configuration and its checks, the
// rtnetlink messages and tc commands for taprio, mqprio, etf and cbs, the clocks and the cycle timer, statistics and
// the ring buffer across two threads, the monitor's signals, and launch-time datagrams on the loopback interface. No
// qdisc is installed: that needs a multi-queue interface and CAP_NET_ADMIN.
#include <QtCore>
#include <QtTsn>

#include "qtsnnetlink_linux_p.h"
#include "qtsnptpmanagement_p.h"
#include "qtsntc_linux_p.h"

#include <arpa/inet.h>
#include <linux/genetlink.h>
#include <linux/if_ether.h>
#include <linux/netlink.h>
#include <linux/pkt_sched.h>
#include <linux/rtnetlink.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using namespace QtTsnPrivate::Tc;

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

QTsnConfiguration preemptionConfiguration() {
    QTsnConfiguration c = sampleConfiguration();
    c.setOffload(QTsnConfiguration::FullOffload);
    c.setLaunchTimes({});
    QTsnConfiguration::FramePreemption fp;
    fp.preemptibleClasses = 0x4; // best effort
    fp.minFragmentSize = 124;
    fp.verifyTime = 20;
    c.setFramePreemption(fp);
    c.setMaxSdu({0, 1400, 1500});
    QTsnStreamFilter filter = QTsnStreamFilter::forStream(c.streams().at(0));
    filter.setGateBaseTime(1000);
    filter.setGateCycleTime(1000000);
    filter.appendGateEntry(true, 100000, 3);
    filter.appendGateEntry(false, 900000);
    filter.setChain(2);
    QTsnStreamFilter tagged;
    tagged.setName(QStringLiteral("sensor"));
    tagged.setVlanId(100);
    tagged.setPriority(5);
    tagged.setRate(2000);
    tagged.setBurst(3000);
    tagged.setMaxSdu(256);
    tagged.setHardwareOnly(true);
    c.setStreamFilters({filter, tagged});
    return c;
}

void testYang() {
    const QTsnConfiguration c = preemptionConfiguration();
    const QByteArray yang = c.toYang();
    const QJsonObject root = QJsonDocument::fromJson(yang).object();
    const QJsonObject interface = root.value(QLatin1String("ietf-interfaces:interfaces"))
                                      .toObject()
                                      .value(QLatin1String("interface"))
                                      .toArray()
                                      .at(0)
                                      .toObject();
    CHECK(interface.value(QLatin1String("name")).toString() == c.interfaceName());
    const QJsonObject port = interface.value(QLatin1String("ieee802-dot1q-bridge:bridge-port")).toObject();
    const QJsonObject table =
        port.value(QLatin1String("traffic-class")).toObject().value(QLatin1String("traffic-class-table")).toObject();
    CHECK(table.value(QLatin1String("number-of-traffic-classes")).toInt() == c.trafficClassCount());
    for (int p = 0; p < 8; ++p)
        CHECK(table.value(QStringLiteral("priority%1").arg(p)).toInt() == c.trafficClassForPriority(p));
    const QJsonObject gates = port.value(QLatin1String("ieee802-dot1q-sched-bridge:gate-parameter-table")).toObject();
    CHECK(gates.value(QLatin1String("gate-enabled")).toBool());
    const QJsonArray entries = gates.value(QLatin1String("admin-control-list"))
                                   .toObject()
                                   .value(QLatin1String("gate-control-entry"))
                                   .toArray();
    CHECK(entries.size() == c.schedule().entries().size());
    const QJsonObject first = entries.at(0).toObject();
    CHECK(first.value(QLatin1String("operation-name")).toString() ==
          QLatin1String("ieee802-dot1q-sched:set-gate-states"));
    CHECK(first.value(QLatin1String("gate-states-value")).toInt() ==
          static_cast<int>(c.schedule().entries().at(0).gateMask));
    CHECK(first.value(QLatin1String("time-interval-value")).toDouble() ==
          static_cast<double>(c.schedule().entries().at(0).interval));
    const QJsonObject cycle = gates.value(QLatin1String("admin-cycle-time")).toObject();
    CHECK(cycle.value(QLatin1String("numerator")).toDouble() * 1e9 /
              cycle.value(QLatin1String("denominator")).toDouble() ==
          static_cast<double>(c.schedule().effectiveCycleTime()));
    CHECK(gates.value(QLatin1String("admin-base-time")).toObject().value(QLatin1String("seconds")).isString());
    CHECK(gates.value(QLatin1String("queue-max-sdu-table"))
              .toArray()
              .at(1)
              .toObject()
              .value(QLatin1String("queue-max-sdu"))
              .toInt() == 1400);
    const QJsonObject status = port.value(QLatin1String("ieee802-dot1q-preemption-bridge:frame-preemption-parameters"))
                                   .toObject()
                                   .value(QLatin1String("frame-preemption-status-table"))
                                   .toObject();
    for (int p = 0; p < 8; ++p)
        CHECK(status.value(QStringLiteral("priority%1").arg(p)).toString() ==
              QLatin1String(c.isPreemptible(c.trafficClassForPriority(p)) ? "preemptable" : "express"));
    const QJsonArray algorithms = port.value(QLatin1String("transmission-selection-algorithm-table"))
                                      .toObject()
                                      .value(QLatin1String("transmission-selection-algorithm-map"))
                                      .toArray();
    CHECK(algorithms.size() == c.trafficClassCount());
    for (const QJsonValue v : algorithms) {
        const QJsonObject a = v.toObject();
        CHECK(a.value(QLatin1String("transmission-selection-algorithm")).toString() ==
              QLatin1String(c.creditShapers().contains(a.value(QLatin1String("traffic-class")).toInt())
                                ? "ieee802-dot1q-types:credit-based-shaper"
                                : "ieee802-dot1q-types:strict-priority"));
    }

    // Back again: what the modules hold comes back; the queues are one per class and shapers have no slopes.
    QString error;
    const QTsnConfiguration back = QTsnConfiguration::fromYang(yang, QString(), &error);
    CHECK(error.isEmpty());
    CHECK(back.interfaceName() == c.interfaceName() && back.trafficClassCount() == c.trafficClassCount());
    for (int p = 0; p < 16; ++p)
        CHECK(back.trafficClassForPriority(p) == c.trafficClassForPriority(p % 8));
    // The modules always give the cycle time, which the sample leaves to the sum of the intervals.
    CHECK(back.schedule().entries() == c.schedule().entries());
    CHECK(back.schedule().baseTime() == c.schedule().baseTime());
    CHECK(back.schedule().cycleTime() == c.schedule().effectiveCycleTime());
    CHECK(back.maxSdu() == c.maxSdu());
    CHECK(back.framePreemption().preemptibleClasses == c.framePreemption().preemptibleClasses);
    CHECK(back.creditShapers().keys() == c.creditShapers().keys());
    CHECK(back.queues().size() == c.trafficClassCount() && back.queues().at(2).offset == 2);
    CHECK(back.toYang() == yang || back.creditShapers() != c.creditShapers());

    // Errors, and picking the interface.
    CHECK(QTsnConfiguration::fromYang(yang, QStringLiteral("eth9"), &error).interfaceName().isEmpty() &&
          error.contains(QLatin1String("eth9")));
    CHECK(QTsnConfiguration::fromYang(yang, c.interfaceName(), &error).interfaceName() == c.interfaceName() &&
          error.isEmpty());
    CHECK(QTsnConfiguration::fromYang("[]", QString(), &error).interfaceName().isEmpty() && !error.isEmpty());
    QByteArray bad = yang;
    bad.replace("ieee802-dot1q-sched:set-gate-states", "ieee802-dot1q-sched:open-sesame");
    QTsnConfiguration::fromYang(bad, QString(), &error);
    CHECK(error.contains(QLatin1String("open-sesame")));
    // A configuration with no schedule leaves the gates disabled and has no preemption table.
    QTsnConfiguration plain;
    plain.setInterfaceName(QStringLiteral("eth1"));
    const QJsonObject plainPort = QJsonDocument::fromJson(plain.toYang())
                                      .object()
                                      .value(QLatin1String("ietf-interfaces:interfaces"))
                                      .toObject()
                                      .value(QLatin1String("interface"))
                                      .toArray()
                                      .at(0)
                                      .toObject()
                                      .value(QLatin1String("ieee802-dot1q-bridge:bridge-port"))
                                      .toObject();
    CHECK(!plainPort.value(QLatin1String("ieee802-dot1q-sched-bridge:gate-parameter-table"))
               .toObject()
               .value(QLatin1String("gate-enabled"))
               .toBool());
    CHECK(!plainPort.contains(QLatin1String("ieee802-dot1q-preemption-bridge:frame-preemption-parameters")));
    CHECK(QTsnConfiguration::fromYang(plain.toYang(), QString(), &error).schedule().isEmpty() && error.isEmpty());
}

void testPreemptionAndFilters() {
    const QTsnConfiguration c = preemptionConfiguration();
    CHECK(c.validate().isEmpty());
    CHECK(c.isPreemptible(2) && !c.isPreemptible(0));
    CHECK(c.maxSdu(1) == 1400 && c.maxSdu(5) == 0);

    // The stream's filter: its rate, a burst of one frame, the frame size and its priority.
    const QTsnStreamFilter control = c.streamFilters().at(0);
    CHECK(control.rate() == 1360 && control.burst() == 170 && control.maxSdu() == 156);
    CHECK(control.priority() == -1 && control.effectiveGateCycleTime() == 1000000);

    QString error;
    const QTsnConfiguration back = QTsnConfiguration::fromJson(c.toJson(), &error);
    CHECK(error.isEmpty());
    CHECK(back == c);
    CHECK(back.framePreemption() == c.framePreemption());
    CHECK(back.streamFilters() == c.streamFilters());

    const QTsnConfiguration parsed = QTsnConfiguration::fromJson(R"({
        "interface": "eth2", "trafficClasses": 2, "priorityMap": [1,1,1,0,1,1,1,1,1,1,1,1,1,1,1,1],
        "queues": [{"count": 1, "offset": 0}, {"count": 1, "offset": 1}],
        "preemption": {"preemptibleClasses": "0x2", "verify": false, "minFragmentSize": 252, "verifyTime": 5},
        "streamFilters": [{"name": "s", "destination": "ff02::5", "port": 9000, "rate": 500, "burst": 1500,
                           "gate": {"cycleTime": "500000", "entries": [{"open": true, "interval": 250000},
                                                                      {"open": false, "interval": 250000}]}}]
    })",
                                                                 &error);
    CHECK(error.isEmpty());
    CHECK(parsed.isValid());
    CHECK(parsed.framePreemption().preemptibleClasses == 0x2 && !parsed.framePreemption().verify);
    CHECK(parsed.framePreemption().minFragmentSize == 252);
    CHECK(parsed.streamFilters().size() == 1);
    if (parsed.streamFilters().size() == 1) {
        const QTsnStreamFilter f = parsed.streamFilters().at(0);
        CHECK(f.destination() == QHostAddress(QStringLiteral("ff02::5")) && f.port() == 9000);
        CHECK(f.gateEntries().size() == 2 && f.gateEntries().at(0).interval == 250000 && !f.gateEntries().at(1).open);
        CHECK(f.gateCycleTime() == 500000 && f.rate() == 500 && f.burst() == 1500);
    }

    // What validate() refuses.
    QTsnConfiguration allPreemptible = c;
    QTsnConfiguration::FramePreemption all = c.framePreemption();
    all.preemptibleClasses = 0x7;
    allPreemptible.setFramePreemption(all);
    CHECK(!allPreemptible.isValid());
    QTsnConfiguration badFragment = c;
    QTsnConfiguration::FramePreemption odd = c.framePreemption();
    odd.minFragmentSize = 100;
    badFragment.setFramePreemption(odd);
    CHECK(!badFragment.isValid());
    QTsnConfiguration shortSdu = c;
    shortSdu.setMaxSdu({0, 1400});
    CHECK(!shortSdu.isValid());
    QTsnConfiguration noSchedule = c;
    noSchedule.setSchedule(QTsnSchedule());
    CHECK(!noSchedule.isValid()); // a max SDU needs taprio
    QTsnStreamFilter empty;
    empty.setDestination(QHostAddress(QStringLiteral("239.1.1.1")));
    CHECK(!empty.isValid()); // neither gate nor meter
    QTsnStreamFilter badVlan = c.streamFilters().at(1);
    badVlan.setVlanId(4095);
    CHECK(!badVlan.isValid());
    QTsnStreamFilter priorityOnly = c.streamFilters().at(1);
    priorityOnly.setVlanId(-1);
    CHECK(!priorityOnly.isValid());
    QTsnStreamFilter shortCycle = control;
    shortCycle.setGateCycleTime(500000);
    CHECK(!shortCycle.isValid());
    QTsnStreamFilter noBurst = control;
    noBurst.setBurst(0);
    CHECK(!noBurst.isValid());

    // taprio carries a max SDU and a preemption mark for every class.
    const QList<QtTsnPrivate::RouteRequest> requests = QtTsnPrivate::configurationRequests(c, 9);
    // Remove the root, taprio, cbs; clsact, flush chains 2 and 0, two filters.
    CHECK(requests.size() == 8);
    if (requests.size() != 8)
        return;
    const QList<Attribute> options =
        attributes(find(attributes(requests.at(1).message.mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_OPTIONS).data);
    QList<Attribute> classes;
    for (const Attribute &a : options)
        if (a.type == QtTsnPrivate::Netlink::TaprioAttrTcEntry)
            classes.append(a);
    CHECK(classes.size() == 3);
    if (classes.size() == 3) {
        const QList<Attribute> third = attributes(classes.at(2).data);
        CHECK(as<quint32>(find(third, QtTsnPrivate::Netlink::TaprioTcEntryIndex).data) == 2);
        CHECK(as<quint32>(find(third, QtTsnPrivate::Netlink::TaprioTcEntryMaxSdu).data) == 1500);
        CHECK(as<quint32>(find(third, QtTsnPrivate::Netlink::TaprioTcEntryFp).data) ==
              QtTsnPrivate::Netlink::FpPreemptible);
        CHECK(as<quint32>(find(attributes(classes.at(0).data), QtTsnPrivate::Netlink::TaprioTcEntryFp).data) ==
              QtTsnPrivate::Netlink::FpExpress);
    }
    CHECK(requests.at(0).tolerated.contains(ENOENT));

    const QByteArray clsact = requests.at(3).message;
    CHECK(as<nlmsghdr>(clsact).nlmsg_type == RTM_NEWQDISC);
    CHECK(as<tcmsg>(clsact.mid(sizeof(nlmsghdr))).tcm_parent == TC_H_CLSACT);
    CHECK(find(attributes(clsact.mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_KIND).data == QByteArray("clsact", 7));
    CHECK(requests.at(3).tolerated.contains(EEXIST));
    const QByteArray flush = requests.at(4).message;
    CHECK(as<nlmsghdr>(flush).nlmsg_type == RTM_DELTFILTER);
    CHECK(as<quint32>(find(attributes(flush.mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_CHAIN).data) == 2);

    const QByteArray filter = requests.at(6).message;
    CHECK(as<nlmsghdr>(filter).nlmsg_type == RTM_NEWTFILTER);
    const auto ftc = as<tcmsg>(filter.mid(sizeof(nlmsghdr)));
    CHECK(ftc.tcm_ifindex == 9 && ftc.tcm_parent == TC_H_MAKE(TC_H_CLSACT, TC_H_MIN_INGRESS));
    CHECK(TC_H_MIN(ftc.tcm_info) == htons(ETH_P_IP) && TC_H_MAJ(ftc.tcm_info) >> 16 == 1);
    const QList<Attribute> ftop = attributes(filter.mid(sizeof(nlmsghdr) + sizeof(tcmsg)));
    CHECK(find(ftop, TCA_KIND).data == QByteArray("flower", 7));
    CHECK(as<quint32>(find(ftop, TCA_CHAIN).data) == 2);
    const QList<Attribute> flower = attributes(find(ftop, TCA_OPTIONS).data);
    CHECK(as<quint32>(find(flower, TCA_FLOWER_KEY_IPV4_DST).data) == htonl(0xef000001U));
    CHECK(as<quint16>(find(flower, TCA_FLOWER_KEY_UDP_DST).data) == htons(7000));
    CHECK(as<quint8>(find(flower, TCA_FLOWER_KEY_IP_PROTO).data) == IPPROTO_UDP);
    const QList<Attribute> actions = attributes(find(flower, TCA_FLOWER_ACT).data);
    CHECK(actions.size() == 2);
    if (actions.size() == 2) {
        const QList<Attribute> gate = attributes(actions.at(0).data);
        CHECK(find(gate, TCA_ACT_KIND).data == QByteArray("gate", 5));
        const QList<Attribute> gateOptions = attributes(find(gate, TCA_ACT_OPTIONS).data);
        CHECK(as<qint64>(find(gateOptions, TCA_GATE_BASE_TIME).data) == 1000);
        CHECK(as<qint64>(find(gateOptions, TCA_GATE_CYCLE_TIME).data) == 1000000);
        CHECK(as<qint32>(find(gateOptions, TCA_GATE_CLOCKID).data) == CLOCK_TAI);
        const QList<Attribute> gateEntries = attributes(find(gateOptions, TCA_GATE_ENTRY_LIST).data);
        CHECK(gateEntries.size() == 2);
        if (gateEntries.size() == 2) {
            const QList<Attribute> first = attributes(gateEntries.at(0).data);
            CHECK(find(first, TCA_GATE_ENTRY_GATE).type == TCA_GATE_ENTRY_GATE);
            CHECK(as<quint32>(find(first, TCA_GATE_ENTRY_INTERVAL).data) == 100000);
            CHECK(as<qint32>(find(first, TCA_GATE_ENTRY_IPV).data) == 3);
            CHECK(find(attributes(gateEntries.at(1).data), TCA_GATE_ENTRY_GATE).type == 0); // closed: no flag
        }
        const QList<Attribute> police = attributes(actions.at(1).data);
        CHECK(find(police, TCA_ACT_KIND).data == QByteArray("police", 7));
        const QList<Attribute> policeOptions = attributes(find(police, TCA_ACT_OPTIONS).data);
        const auto tbf = as<tc_police>(find(policeOptions, TCA_POLICE_TBF).data);
        CHECK(tbf.rate.rate == 1360000 / 8 && tbf.mtu == 170 && tbf.action == TC_ACT_SHOT);
        CHECK(find(policeOptions, TCA_POLICE_RATE).data.size() == 1024);
    }
    const QList<Attribute> tagged =
        attributes(find(attributes(requests.at(7).message.mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_OPTIONS).data);
    CHECK(as<quint32>(find(tagged, TCA_FLOWER_FLAGS).data) == TCA_CLS_FLAGS_SKIP_SW);
    CHECK(as<quint16>(find(tagged, TCA_FLOWER_KEY_ETH_TYPE).data) == htons(ETH_P_8021Q));
    CHECK(as<quint16>(find(tagged, TCA_FLOWER_KEY_VLAN_ID).data) == 100);
    CHECK(as<quint8>(find(tagged, TCA_FLOWER_KEY_VLAN_PRIO).data) == 5);
    CHECK(attributes(find(tagged, TCA_FLOWER_ACT).data).size() == 1); // the meter alone

    // Without a schedule, preemption goes to mqprio as attributes after its structure.
    QTsnConfiguration plain = c;
    plain.setSchedule(QTsnSchedule());
    plain.setMaxSdu({});
    plain.setStreamFilters({});
    const QByteArray mqprio = QtTsnPrivate::qdiscMessages(plain, 9).at(1);
    const QByteArray mqOptions = find(attributes(mqprio.mid(sizeof(nlmsghdr) + sizeof(tcmsg))), TCA_OPTIONS).data;
    CHECK(as<tc_mqprio_qopt>(mqOptions).num_tc == 3);
    const QList<Attribute> mqClasses = attributes(mqOptions.mid((sizeof(tc_mqprio_qopt) + 3) & ~std::size_t(3)));
    CHECK(mqClasses.size() == 3);
    if (mqClasses.size() == 3)
        CHECK(as<quint32>(find(attributes(mqClasses.at(2).data), QtTsnPrivate::Netlink::MqprioTcEntryFp).data) ==
              QtTsnPrivate::Netlink::FpPreemptible);
    CHECK(QtTsnPrivate::configurationRequests(plain, 9).size() == 3); // no filters, no clsact

    // ethtool's MAC merge request and the parsing of its reply.
    const QByteArray set = QtTsnPrivate::macMergeSetMessage(27, QStringLiteral("eth0"), c.framePreemption(), true);
    CHECK(as<nlmsghdr>(set).nlmsg_type == 27 && (as<nlmsghdr>(set).nlmsg_flags & NLM_F_ACK));
    CHECK(as<genlmsghdr>(set.mid(sizeof(nlmsghdr))).cmd == QtTsnPrivate::Netlink::EthtoolMmSet);
    const QList<Attribute> mm = attributes(set.mid(sizeof(nlmsghdr) + GENL_HDRLEN));
    CHECK(find(attributes(find(mm, QtTsnPrivate::Netlink::EthtoolMmHeader).data),
               QtTsnPrivate::Netlink::EthtoolHeaderDevName)
              .data == QByteArray("eth0", 5));
    CHECK(as<quint32>(find(mm, QtTsnPrivate::Netlink::EthtoolMmTxMinFrag).data) == 124);
    CHECK(as<quint32>(find(mm, QtTsnPrivate::Netlink::EthtoolMmVerifyTime).data) == 20);
    CHECK(as<quint8>(find(mm, QtTsnPrivate::Netlink::EthtoolMmTxEnabled).data) == 1);
    const QList<Attribute> off =
        attributes(QtTsnPrivate::macMergeSetMessage(27, QStringLiteral("eth0"), c.framePreemption(), false)
                       .mid(sizeof(nlmsghdr) + GENL_HDRLEN));
    CHECK(as<quint8>(find(off, QtTsnPrivate::Netlink::EthtoolMmTxEnabled).data) == 0);

    QByteArray reply = QtTsnPrivate::macMergeGetMessage(27, QStringLiteral("eth0"));
    auto add = [&reply](quint16 type, quint32 value, qsizetype size) {
        nlattr a{};
        a.nla_type = type;
        a.nla_len = static_cast<quint16>(static_cast<qsizetype>(sizeof a) + size);
        reply.append(reinterpret_cast<const char *>(&a), sizeof a);
        reply.append(reinterpret_cast<const char *>(&value), size);
        while (reply.size() % 4)
            reply.append('\0');
    };
    add(QtTsnPrivate::Netlink::EthtoolMmTxEnabled, 1, 1);
    add(QtTsnPrivate::Netlink::EthtoolMmTxActive, 1, 1);
    add(QtTsnPrivate::Netlink::EthtoolMmVerifyStatus, 3, 1);
    add(QtTsnPrivate::Netlink::EthtoolMmTxMinFrag, 124, 4);
    QtTsnPrivate::MacMergeState state;
    CHECK(QtTsnPrivate::parseMacMergeReply(reply, &state));
    CHECK(state.transmitEnabled && state.transmitActive && state.verifyStatus == 3);
    CHECK(state.transmitMinFragmentSize == 124 && !state.pmacEnabled);
    CHECK(!QtTsnPrivate::parseMacMergeReply(QByteArray(8, '\0'), &state));

    // The same as commands.
    const QStringList commands = QTsnInterface::trafficControlCommands(c);
    CHECK(commands.size() == 8);
    CHECK(commands.value(0).endsWith(QStringLiteral(" max-sdu 0 1400 1500 fp E E P flags 0x2")));
    CHECK(commands.value(2) == QStringLiteral("ethtool --set-mm eth0 verify-enabled on verify-time 20 "
                                              "tx-min-frag-size 124 pmac-enabled on tx-enabled on"));
    CHECK(commands.value(3) == QStringLiteral("tc qdisc add dev eth0 clsact"));
    CHECK(commands.value(4) == QStringLiteral("tc filter del dev eth0 ingress chain 2"));
    CHECK(commands.value(6) ==
          QStringLiteral("tc filter add dev eth0 ingress chain 2 pref 1 handle 1 protocol ip flower dst_ip 239.0.0.1 "
                         "ip_proto udp dst_port 7000 action gate clockid CLOCK_TAI base-time 1000 cycle-time 1000000 "
                         "sched-entry open 100000 3 -1 sched-entry close 900000 -1 -1 action police rate 1360kbit "
                         "burst 170 mtu 170 conform-exceed drop/ok"));
    CHECK(commands.value(7) == QStringLiteral("tc filter add dev eth0 ingress pref 2 handle 2 protocol 802.1Q flower "
                                              "skip_sw vlan_id 100 vlan_prio 5 action police rate 2000kbit burst 3000 "
                                              "mtu 274 conform-exceed drop/ok"));

    // lo has no MAC merge layer: that is a state, not an error.
    QTsnInterface lo(QStringLiteral("lo"));
    CHECK(!(lo.capabilities() & QTsnInterface::FramePreemption));
    const QTsnInterface::PreemptionStatus status = lo.preemptionStatus();
    CHECK(!status.supported && !status.active);
    QTsnInterface missing(QStringLiteral("nt-no-such0"));
    CHECK(!missing.resetStreamFilters());
    CHECK(missing.errorString().contains(QStringLiteral("no such interface")));
}

void testSequenceRecovery() {
    QTsnSequenceRecovery vector(QTsnSequenceRecovery::VectorAlgorithm, 8);
    CHECK(vector.isTakingAny());
    CHECK(vector.accept(100));
    CHECK(!vector.accept(100)); // the copy from the second path
    CHECK(vector.accept(102));  // 101 is late
    CHECK(vector.accept(101));
    CHECK(!vector.accept(101));
    CHECK(!vector.accept(102));
    CHECK(vector.recoverySequenceNumber() == 102);
    CHECK(!vector.accept(90)); // outside the window of 8: rogue
    CHECK(vector.roguePackets() == 1);
    CHECK(vector.outOfOrderPackets() == 2);
    CHECK(vector.passedPackets() == 3 && vector.discardedPackets() == 4);
    // 103 and 104 never come; they are lost when they leave the window.
    CHECK(vector.accept(105));
    CHECK(vector.lostPackets() == 0);
    CHECK(vector.accept(112));
    CHECK(vector.lostPackets() == 2);
    // Numbers wrap.
    QTsnSequenceRecovery wrap;
    CHECK(wrap.accept(65535));
    CHECK(wrap.accept(0));
    CHECK(!wrap.accept(65535));
    CHECK(wrap.outOfOrderPackets() == 0);
    // The reset timeout takes any number again.
    QTsnSequenceRecovery timed(QTsnSequenceRecovery::VectorAlgorithm, 4);
    timed.setResetTimeout(1000);
    CHECK(timed.accept(10, 0));
    CHECK(!timed.accept(500, 500));
    CHECK(timed.accept(500, 2000));
    CHECK(timed.resets() == 1);

    QTsnSequenceRecovery match(QTsnSequenceRecovery::MatchAlgorithm);
    CHECK(match.accept(7));
    CHECK(!match.accept(7));
    CHECK(match.accept(9));
    CHECK(match.accept(7)); // the match algorithm only refuses the last number
    CHECK(match.outOfOrderPackets() == 2);
    match.clearCounters();
    CHECK(match.passedPackets() == 0);

    // Two paths on the loopback interface: every datagram arrives twice and is passed once.
    QTsnRedundantUdpSocket listener;
    const int first = listener.addPath(QHostAddress(QHostAddress::LocalHost), 0);
    const int second = listener.addPath(QHostAddress(QHostAddress::LocalHost), 0);
    CHECK(first == 0 && second == 1);
    QTsnRedundantUdpSocket talker;
    const int a = talker.addPath(QHostAddress(QHostAddress::LocalHost), 0);
    const int b = talker.addPath(QHostAddress(QHostAddress::LocalHost), 0);
    CHECK(a >= 0 && b >= 0);
    talker.setDestination(a, QHostAddress(QHostAddress::LocalHost), listener.path(first)->localPort());
    talker.setDestination(b, QHostAddress(QHostAddress::LocalHost), listener.path(second)->localPort());
    talker.setNextSequenceNumber(65534);
    for (int i = 0; i < 4; ++i) {
        const char payload[] = {'f', 'r', 'e', static_cast<char>('0' + i)};
        CHECK(talker.writeDatagram(payload, sizeof payload) == 4);
    }
    CHECK(talker.nextSequenceNumber() == 2);
    QList<quint16> numbers;
    QList<int> paths;
    char buffer[64];
    for (int round = 0; round < 50 && numbers.size() < 4; ++round) {
        if (!listener.waitForReadyRead(100))
            continue;
        int path = -1;
        quint16 number = 0;
        qint64 n = 0;
        while ((n = listener.readDatagram(buffer, sizeof buffer, &path, nullptr, &number)) >= 0) {
            CHECK(n == 4 && buffer[0] == 'f');
            numbers.append(number);
            paths.append(path);
        }
    }
    // Drain the duplicates still queued.
    while (listener.waitForReadyRead(20) && listener.readDatagram(buffer, sizeof buffer) >= 0)
        CHECK(false);
    CHECK((numbers == QList<quint16>{65534, 65535, 0, 1}));
    CHECK(listener.recovery().passedPackets() == 4);
    CHECK(listener.recovery().discardedPackets() == 4);
    CHECK(paths.contains(0) || paths.contains(1));

    // A datagram without the tag is dropped.
    QTsnUdpSocket plain;
    CHECK(plain.bind(QHostAddress(QHostAddress::LocalHost), 0));
    plain.writeDatagram("hello!!", 7, QHostAddress(QHostAddress::LocalHost), listener.path(0)->localPort());
    CHECK(listener.waitForReadyRead(1000));
    CHECK(listener.readDatagram(buffer, sizeof buffer) == -1);
    CHECK(listener.malformedDatagrams() == 1);

    QTsnRedundantUdpSocket lonely;
    CHECK(lonely.writeDatagram("x", 1) == -1);
    CHECK(!lonely.errorString().isEmpty());
}

QByteArray bigEndian(quint64 value, int bytes) {
    QByteArray b(bytes, '\0');
    for (int i = bytes - 1; i >= 0; --i) {
        b[i] = static_cast<char>(value & 0xff);
        value >>= 8;
    }
    return b;
}

// A stand-in for ptp4l's management socket: answers each GET with the data set it is given, and with an error for
// the others.
class FakePtp4l {
public:
    explicit FakePtp4l(const QByteArray &path) : m_path(path) {
        m_fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::memcpy(a.sun_path, path.constData(), static_cast<std::size_t>(path.size()));
        ::unlink(path.constData());
        m_ok = ::bind(m_fd, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0;
        m_thread = std::thread([this] { run(); });
    }
    ~FakePtp4l() {
        m_stop = true;
        m_thread.join();
        ::close(m_fd);
        ::unlink(m_path.constData());
    }
    FakePtp4l(const FakePtp4l &) = delete;
    FakePtp4l &operator=(const FakePtp4l &) = delete;

    void setDataSet(quint16 id, const QByteArray &data) {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_dataSets.insert(id, data);
    }
    void removeDataSet(quint16 id) {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_dataSets.remove(id);
    }
    // Answers only requests with this transportSpecific, as ptp4l does (1 with gPTP.cfg).
    void setTransportSpecific(quint8 value) { m_transportSpecific = value; }
    bool ok() const { return m_ok; }

private:
    void run() {
        while (!m_stop) {
            pollfd p{m_fd, POLLIN, 0};
            if (::poll(&p, 1, 20) <= 0)
                continue;
            char buffer[512];
            sockaddr_un from{};
            socklen_t len = sizeof from;
            const ssize_t n = ::recvfrom(m_fd, buffer, sizeof buffer, 0, reinterpret_cast<sockaddr *>(&from), &len);
            if (n < 0)
                continue;
            const QByteArray request(buffer, static_cast<qsizetype>(n));
            if ((static_cast<quint8>(request.at(0)) >> 4) != m_transportSpecific)
                continue;
            const auto id =
                static_cast<quint16>((static_cast<quint8>(request.at(52)) << 8) | static_cast<quint8>(request.at(53)));
            const auto sequence =
                static_cast<quint16>((static_cast<quint8>(request.at(30)) << 8) | static_cast<quint8>(request.at(31)));
            CHECK(static_cast<quint8>(request.at(46)) == QtTsnPrivate::Ptp::ActionGet);
            QByteArray data;
            bool known = false;
            {
                const std::lock_guard<std::mutex> lock(m_mutex);
                known = m_dataSets.contains(id);
                data = m_dataSets.value(id);
            }
            QByteArray reply =
                QtTsnPrivate::Ptp::managementMessage(id, QtTsnPrivate::Ptp::ActionResponse, sequence,
                                                     static_cast<quint8>(request.at(4)), data, m_transportSpecific);
            if (!known) {
                reply[48] = 0;
                reply[49] = 0x02; // MANAGEMENT_ERROR_STATUS
                reply[52] = 0;
                reply[53] = 0x02; // NO_SUCH_ID
            }
            ::sendto(m_fd, reply.constData(), static_cast<std::size_t>(reply.size()), 0,
                     reinterpret_cast<sockaddr *>(&from), len);
        }
    }

    QByteArray m_path;
    std::mutex m_mutex;
    QMap<quint16, QByteArray> m_dataSets;
    std::thread m_thread;
    std::atomic<bool> m_stop{false};
    std::atomic<quint8> m_transportSpecific{0};
    int m_fd = -1;
    bool m_ok = false;
};

void testTimeSync() {
    using namespace QtTsnPrivate;
    // The message layout: a GET of PORT_DATA_SET in domain 24.
    const QByteArray get = Ptp::managementMessage(Ptp::PortDataSet, Ptp::ActionGet, 7, 24);
    CHECK(get.size() == 54);
    CHECK(static_cast<quint8>(get.at(0)) == 0x0d && get.at(1) == 2 && get.at(4) == 24);
    CHECK(get.at(2) == 0 && get.at(3) == 54);
    CHECK(static_cast<quint8>(get.at(34)) == 0xff && static_cast<quint8>(get.at(43)) == 0xff);
    CHECK(get.at(52) == 0x20 && get.at(53) == 0x04);
    Ptp::Reply reply;
    CHECK(!Ptp::parseManagement(get, &reply)); // a GET is no response
    CHECK(!Ptp::parseManagement(QByteArray(20, '\0'), &reply));

    const QByteArray timeStatus =
        bigEndian(static_cast<quint64>(-42), 8) + bigEndian(Q_UINT64_C(1765750000000000000), 8) +
        bigEndian(static_cast<quint32>(static_cast<qint32>(2199023)), 4) + QByteArray(4 + 2 + 12, '\0') +
        bigEndian(1, 4) + bigEndian(Q_UINT64_C(0x001b21fffe0a1b2c), 8);
    const QByteArray port = bigEndian(Q_UINT64_C(0x0011223344556677), 8) + bigEndian(1, 2) + QByteArray(1, 9) +
                            QByteArray(1, 0) + bigEndian(static_cast<quint64>(Q_INT64_C(850) * 65536), 8) +
                            QByteArray(6, '\0');
    const QByteArray parent = bigEndian(Q_UINT64_C(0x00aabbfffe000001), 8) + bigEndian(3, 2) + QByteArray(8, '\0') +
                              QByteArray(1, static_cast<char>(246)) + QByteArray(1, 6) + QByteArray(3, '\0') +
                              QByteArray(1, static_cast<char>(248)) + bigEndian(Q_UINT64_C(0x001b21fffe0a1b2c), 8);
    const QByteArray current = bigEndian(2, 2) + bigEndian(static_cast<quint64>(Q_INT64_C(-40) * 65536), 8) +
                               bigEndian(Q_INT64_C(1200) * 65536, 8);

    const QByteArray path = QFile::encodeName(QDir::tempPath()) + "/nt-test-ptp4l." + QByteArray::number(::getpid());
    QTsnTimeSync sync;
    sync.setServerPath(QFile::decodeName(path));
    sync.setTimeout(500);
    CHECK(!sync.status().valid); // nothing listens yet
    CHECK(sync.errorString().contains(QStringLiteral("not running")));
    {
        FakePtp4l ptp4l(path);
        CHECK(ptp4l.ok());
        ptp4l.setDataSet(Ptp::TimeStatusNp, timeStatus);
        ptp4l.setDataSet(Ptp::PortDataSet, port);
        ptp4l.setDataSet(Ptp::ParentDataSet, parent);
        ptp4l.setDataSet(Ptp::CurrentDataSet, current);
        const QTsnTimeSync::Status s = sync.status();
        CHECK(s.valid);
        CHECK(sync.errorString().isEmpty());
        CHECK(s.grandmasterPresent && s.portState == QTsnTimeSync::Slave);
        CHECK(s.offsetFromMaster == -42); // TIME_STATUS_NP's exact value
        CHECK(s.meanPathDelay == 1200 && s.peerMeanPathDelay == 850 && s.stepsRemoved == 2);
        CHECK(s.grandmasterIdentity == Q_UINT64_C(0x001b21fffe0a1b2c));
        CHECK(s.parentIdentity == Q_UINT64_C(0x00aabbfffe000001));
        CHECK(s.grandmasterPriority1 == 246 && s.grandmasterClockClass == 6 && s.grandmasterPriority2 == 248);
        CHECK(s.rateRatio > 1.0000019 && s.rateRatio < 1.0000021);
        CHECK(s.ingressTime == Q_INT64_C(1765750000000000000));
        CHECK(s.isSynchronized(100) && !s.isSynchronized(10));
        CHECK(QTsnTimeSync::clockIdentityText(s.grandmasterIdentity) == QStringLiteral("001b21.fffe.0a1b2c"));

        // The monitor follows it.
        QTsnMonitor monitor;
        monitor.setTimeSync(&sync);
        monitor.setSyncOffsetThreshold(100);
        int changes = 0;
        quint64 grandmaster = 0;
        QObject::connect(&monitor, &QTsnMonitor::synchronizedChanged, [&](bool) { ++changes; });
        QObject::connect(&monitor, &QTsnMonitor::grandmasterChanged, [&](quint64 id) { grandmaster = id; });
        monitor.sample();
        CHECK(monitor.isSynchronized() && changes == 1);
        CHECK(grandmaster == Q_UINT64_C(0x001b21fffe0a1b2c));
        CHECK(monitor.timeSyncStatus().stepsRemoved == 2);

        // A ptp4l configured for 802.1AS answers only transportSpecific 1; status() finds that out, and back.
        ptp4l.setTransportSpecific(1);
        CHECK(sync.status().valid && sync.status().stepsRemoved == 2);
        ptp4l.setTransportSpecific(0);
        CHECK(sync.status().valid);
        CHECK(static_cast<quint8>(
                  Ptp::managementMessage(Ptp::PortDataSet, Ptp::ActionGet, 1, 0, QByteArray(), 1).at(0)) == 0x1d);

        // linuxptp before TIME_STATUS_NP was answered: an error, reported.
        ptp4l.removeDataSet(Ptp::TimeStatusNp);
        CHECK(!sync.status().valid);
        CHECK(sync.errorString().contains(QStringLiteral("0xc000")));
        monitor.sample();
        CHECK(!monitor.isSynchronized() && changes == 2);
    }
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

bool hasFinding(const QList<QTsnDiagnostics::Finding> &findings, QTsnDiagnostics::Severity severity, const char *text) {
    for (const QTsnDiagnostics::Finding &f : findings) {
        if (f.severity == severity && f.text.contains(QLatin1String(text)))
            return true;
    }
    return false;
}

void testDiagnostics() {
    // Reports of this computer: the loopback interface exists, has no PTP clock, and round-trips through JSON.
    CHECK(QTsnDiagnostics::histogramLimits().size() == 10);
    CHECK(QTsnDiagnostics::severityName(QTsnDiagnostics::Problem) == QLatin1String("problem"));
    const QTsnDiagnostics::InterfaceReport lo = QTsnDiagnostics::inspectInterface(QStringLiteral("lo"), 0);
    CHECK(lo.exists);
    CHECK(lo.platform == QLatin1String("linux"));
    CHECK(!lo.hardwareClock);
    const QTsnDiagnostics::InterfaceReport loBack =
        QTsnDiagnostics::interfaceReportFromJson(QTsnDiagnostics::toJson(lo));
    CHECK(loBack.exists && loBack.interfaceName == lo.interfaceName && loBack.capabilities == lo.capabilities);
    CHECK(!QTsnDiagnostics::inspectInterface(QStringLiteral("ntnosuch0"), 0).exists);

    // A cycle test on the system clock: every cycle counted, and with a negative threshold every cycle is late, in
    // one burst.
    const QTsnDiagnostics::CycleReport cycle = QTsnDiagnostics::runCycleTest(QTsnClock::systemClock(), 1000000, 50, -1);
    CHECK(cycle.cycles == 50);
    int counted = 0;
    for (int n : cycle.histogram)
        counted += n;
    CHECK(counted == 50);
    CHECK(cycle.histogram.size() == QTsnDiagnostics::histogramLimits().size() + 1);
    CHECK(cycle.lateCycles == 50 && cycle.lateBursts == 1 && cycle.lateBurstSpacing == 0);
    CHECK(cycle.medianLatency <= cycle.latency99 && cycle.latency99 <= cycle.maxLatency);
    const QTsnDiagnostics::CycleReport cycleBack = QTsnDiagnostics::cycleReportFromJson(QTsnDiagnostics::toJson(cycle));
    CHECK(cycleBack.cycles == 50 && cycleBack.histogram == cycle.histogram && cycleBack.maxLatency == cycle.maxLatency);

    // A plan that asks for more than a small Zephyr board offers.
    QTsnConfiguration plan;
    plan.setInterfaceName(QStringLiteral("eth0"));
    plan.setTrafficClassCount(4);
    plan.setPriorityMap({0, 1, 2, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    QTsnSchedule schedule;
    schedule.appendEntry(0x2, 100000);
    schedule.appendEntry(0xd, 900000);
    plan.setSchedule(schedule);
    plan.setOffload(QTsnConfiguration::FullOffload);
    QTsnConfiguration::LaunchTime launch;
    launch.trafficClass = 1;
    plan.setLaunchTimes({launch});
    plan.setStreams(
        {QTsnStream(QStringLiteral("control"), QHostAddress(QStringLiteral("10.0.0.2")), 5000, 1, 1000000, 128)});
    QTsnDiagnostics::InterfaceReport board;
    board.platform = QStringLiteral("zephyr");
    board.interfaceName = QStringLiteral("eth0");
    board.exists = true;
    board.capabilities = QTsnInterface::HardwareClock | QTsnInterface::HardwareTransmitTimestamps;
    board.transmitQueues = 2;
    board.clockDevice = QStringLiteral("ptp_clock");
    board.hardwareClock = true;
    QTsnDiagnostics::TimeSyncReport sync;
    sync.available = true;
    sync.status.valid = true;
    sync.status.portState = QTsnTimeSync::Master;
    QTsnDiagnostics::CycleReport slow;
    slow.cycles = 5000;
    slow.missedCycles = 3;
    slow.latency999 = 400000; // longer than the 100 µs window of the control stream's class
    slow.lateCycles = 400;
    slow.lateBursts = 40;
    slow.lateBurstSpacing = 120;
    const QList<QTsnDiagnostics::Finding> findings = QTsnDiagnostics::checkPlan(plan, board, sync, slow);
    CHECK(hasFinding(findings, QTsnDiagnostics::Problem, "802.1Qbv"));
    CHECK(hasFinding(findings, QTsnDiagnostics::Problem, "launch-time offload"));
    CHECK(hasFinding(findings, QTsnDiagnostics::Problem, "4 traffic classes"));
    CHECK(hasFinding(findings, QTsnDiagnostics::Problem, "cycles were missed"));
    CHECK(hasFinding(findings, QTsnDiagnostics::Problem, "shortest window"));
    CHECK(hasFinding(findings, QTsnDiagnostics::Warning, "bursts"));
    CHECK(hasFinding(findings, QTsnDiagnostics::Warning, "master"));
    slow.cycleTime = 1000000;
    slow.lateBurstSpacing = 125;
    CHECK(hasFinding(QTsnDiagnostics::checkPlan(plan, board, sync, slow), QTsnDiagnostics::Warning,
                     "gPTP's Sync interval"));
    slow.lateBurstSpacing = 120;
    sync.status.portState = QTsnTimeSync::Uncalibrated;
    sync.status.grandmasterIdentity = Q_UINT64_C(0xa22740fffef9aec2);
    CHECK(hasFinding(QTsnDiagnostics::checkPlan(plan, board, sync, slow), QTsnDiagnostics::Warning,
                     "a22740.fffe.f9aec2 but is not yet in step"));
    sync.status.portState = QTsnTimeSync::Master;
    CHECK(hasFinding(findings, QTsnDiagnostics::Information, "ptp_clock"));
    const QTsnDiagnostics::Finding back = QTsnDiagnostics::findingFromJson(QTsnDiagnostics::toJson(findings.first()));
    CHECK(back.severity == findings.first().severity && back.text == findings.first().text);
    board.exists = false;
    const QList<QTsnDiagnostics::Finding> missing =
        QTsnDiagnostics::checkPlan(plan, board, QTsnDiagnostics::TimeSyncReport(), QTsnDiagnostics::CycleReport());
    CHECK(missing.size() == 1 && missing.first().severity == QTsnDiagnostics::Problem);

    // A server on its own thread, and a client that inspects, runs a cycle test and a talker test through it.
    std::atomic<quint16> serverPort{0};
    std::atomic<bool> stop{false};
    std::atomic<int> handled{0};
    QThread *thread = QThread::create([&] {
        QTsnDiagnosticsServer server;
        server.setInterfaceName(QStringLiteral("lo"));
        server.setMaximumCycles(1000);
        QObject::connect(&server, &QTsnDiagnosticsServer::requestHandled, [&](const QString &, bool) { ++handled; });
        if (server.listen(QHostAddress(QHostAddress::LocalHost), 0))
            serverPort = server.serverPort();
        else
            serverPort = 1; // tells the test that listen() failed
        while (!stop)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    });
    thread->start();
    for (int i = 0; i < 200 && serverPort == 0; ++i)
        QThread::msleep(5);
    CHECK(serverPort > 1);
    if (serverPort > 1) {
        QTsnDiagnosticsClient client;
        client.setServer(QHostAddress(QHostAddress::LocalHost), serverPort);
        QJsonObject info;
        CHECK(client.hello(&info));
        CHECK(info.value(QStringLiteral("platform")).toString() == QLatin1String("linux"));
        CHECK(info.value(QStringLiteral("defaultInterface")).toString() == QLatin1String("lo"));
        QTsnDiagnostics::InterfaceReport remote;
        CHECK(client.inspectInterface(QString(), &remote, 0));
        CHECK(remote.exists && remote.interfaceName == QLatin1String("lo"));
        QTsnDiagnostics::TimeSyncReport remoteSync;
        CHECK(client.inspectTimeSync(&remoteSync));
        QTsnDiagnostics::CycleReport remoteCycle;
        CHECK(client.runCycleTest(1000000, 20, &remoteCycle));
        CHECK(remoteCycle.cycles == 20);
        CHECK(!client.runCycleTest(1000000, 5000, &remoteCycle)); // over maximumCycles()
        CHECK(client.errorString().contains(QLatin1String("cycles")));
        QJsonObject unknown;
        unknown[QStringLiteral("request")] = QStringLiteral("dance");
        CHECK(!client.request(unknown).value(QStringLiteral("ok")).toBool());

        // The talker sends to the port the client listens on; on loopback every datagram arrives, in order.
        QUdpSocket probe;
        probe.bind(QHostAddress(QHostAddress::LocalHost), 0);
        const quint16 listenPort = probe.localPort();
        probe.close();
        QTsnDiagnostics::CycleReport talked;
        QTsnDiagnostics::ArrivalReport arrived;
        CHECK(client.runTalkerTest(1000000, 100, listenPort, &talked, &arrived));
        CHECK(talked.cycles == 100 && talked.datagramsSent == 100 && talked.sendErrors == 0);
        CHECK(arrived.received == 100 && arrived.lost == 0 && arrived.outOfOrder == 0);
        CHECK(arrived.expectedSpacing == 1000000);
        CHECK(arrived.meanSpacing > 500000 && arrived.meanSpacing < 2000000);
        const QTsnDiagnostics::ArrivalReport arrivedBack =
            QTsnDiagnostics::arrivalReportFromJson(QTsnDiagnostics::toJson(arrived));
        CHECK(arrivedBack.received == 100 && arrivedBack.meanSpacing == arrived.meanSpacing);

        client.setServer(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(serverPort + 1));
        client.setTimeout(100);
        CHECK(!client.hello(nullptr));
        CHECK(client.errorString().contains(QLatin1String("no reply")));
    }
    stop = true;
    thread->wait();
    delete thread;
    CHECK(handled >= 7);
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

    // Software transmit timestamps come back on the error queue, numbered from 0, and survive takeLaunchTimeErrors().
    QTsnUdpSocket stamped;
    CHECK(stamped.bind(QHostAddress(QHostAddress::LocalHost), 0));
    CHECK(stamped.setTimestamping(QTsnUdpSocket::SoftwareTransmitTimestamps));
    CHECK(stamped.timestamping() == QTsnUdpSocket::SoftwareTransmitTimestamps);
    QTsnUdpSocket::TransmitTimestamp stamps[4];
    CHECK(stamped.takeTransmitTimestamps(stamps, 4) == 0);
    const qint64 firstSent = QTsnClock().now();
    for (int i = 0; i < 3; ++i)
        CHECK(stamped.writeDatagram(payload.constData(), payload.size(), QHostAddress(QHostAddress::LocalHost),
                                    receiver.localPort()) == payload.size());
    CHECK(stamped.lastTransmitId() == 2);
    CHECK(stamped.takeLaunchTimeErrors() == 0);
    qsizetype got = 0;
    for (int attempt = 0; attempt < 200 && got < 3; ++attempt) {
        got += stamped.takeTransmitTimestamps(stamps + got, 4 - got);
        if (got < 3)
            QThread::msleep(5);
    }
    CHECK(got == 3);
    for (qsizetype i = 0; i < got; ++i) {
        CHECK(stamps[i].id == static_cast<quint32>(i));
        CHECK(!stamps[i].hardware);
        CHECK(stamps[i].time >= firstSent - 1000000 && stamps[i].time < QTsnClock().now() + 1000000);
    }
    CHECK(stamped.lostTransmitTimestamps() == 0);
    // Turning them on again numbers the datagrams from 0.
    CHECK(
        stamped.setTimestamping(QTsnUdpSocket::SoftwareTransmitTimestamps | QTsnUdpSocket::SoftwareReceiveTimestamps));
    CHECK(stamped.writeDatagram(payload.constData(), payload.size(), QHostAddress(QHostAddress::LocalHost),
                                receiver.localPort()) == payload.size());
    CHECK(stamped.lastTransmitId() == 0);
    got = 0;
    for (int attempt = 0; attempt < 200 && got < 1; ++attempt) {
        got = stamped.takeTransmitTimestamps(stamps, 4);
        if (!got)
            QThread::msleep(5);
    }
    CHECK(got == 1 && stamps[0].id == 0);
    while (receiver.readDatagram(buffer, sizeof buffer) >= 0) {
    }
    CHECK(QTsnUdpSocket().takeTransmitTimestamps(stamps, 4) == 0);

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
    testPreemptionAndFilters();
    testYang();
    testSequenceRecovery();
    testTimeSync();
    testInterface();
    testClock();
    testCycleTimer();
    testStatisticsAndRingBuffer();
    testMonitor();
    testUdpSocket();
    testDiagnostics();
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("nt_tsn_tests: all checks passed\n");
    return 0;
}
