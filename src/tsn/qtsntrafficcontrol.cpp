// MIT License - see LICENSE
//
// The tc(8) and ethtool(8) command lines that do what QTsnInterface::apply() does on Linux, for a log, a script or the
// documentation.
#include "qtsnplatform_p.h"

#include <QtTsn/qtsnconfiguration.h>

namespace QtTsnPrivate {

namespace {

QString tcHandle(int queue) { return QStringLiteral("100:%1").arg(QString::number(queue + 1, 16)); }

// The "fp E P ..." option of taprio and mqprio.
QString preemptionOption(const QTsnConfiguration &c) {
    if (!c.framePreemption().preemptibleClasses)
        return QString();
    QString s = QStringLiteral(" fp");
    for (int tc = 0; tc < c.trafficClassCount(); ++tc)
        s += c.isPreemptible(tc) ? QStringLiteral(" P") : QStringLiteral(" E");
    return s;
}

QString time(qint64 nanoseconds) { return QString::number(nanoseconds); }

QString filterCommand(const QString &dev, const QTsnStreamFilter &f, int index) {
    const bool v6 = f.destination().protocol() == QAbstractSocket::IPv6Protocol;
    QString s = QStringLiteral("tc filter add dev %1 ingress").arg(dev);
    if (f.chain())
        s += QStringLiteral(" chain %1").arg(f.chain());
    s += QStringLiteral(" pref %1 handle %1 protocol ").arg(index + 1);
    s += f.vlanId() != -1 ? QStringLiteral("802.1Q") : v6 ? QStringLiteral("ipv6") : QStringLiteral("ip");
    s += QStringLiteral(" flower");
    if (f.isHardwareOnly())
        s += QStringLiteral(" skip_sw");
    if (f.vlanId() != -1) {
        s += QStringLiteral(" vlan_id %1").arg(f.vlanId());
        if (f.priority() != -1)
            s += QStringLiteral(" vlan_prio %1").arg(f.priority());
        if (!f.destination().isNull())
            s += v6 ? QStringLiteral(" vlan_ethtype ipv6") : QStringLiteral(" vlan_ethtype ip");
    }
    if (!f.destination().isNull()) {
        s += QStringLiteral(" dst_ip ") + f.destination().toString();
        if (f.port())
            s += QStringLiteral(" ip_proto udp dst_port %1").arg(f.port());
    }
    if (f.hasGate()) {
        s += QStringLiteral(" action gate clockid CLOCK_TAI base-time ") + time(f.gateBaseTime());
        if (f.gateCycleTime())
            s += QStringLiteral(" cycle-time ") + time(f.gateCycleTime());
        if (f.gateCycleTimeExtension())
            s += QStringLiteral(" cycle-time-ext ") + time(f.gateCycleTimeExtension());
        for (const QTsnStreamFilter::GateEntry &e : f.gateEntries())
            s += QStringLiteral(" sched-entry %1 %2 %3 %4")
                     .arg(e.open ? QStringLiteral("open") : QStringLiteral("close"), time(e.interval))
                     .arg(e.internalPriority)
                     .arg(e.maxOctets);
    }
    if (f.hasFlowMeter()) {
        s += QStringLiteral(" action police");
        if (f.rate() > 0)
            s += QStringLiteral(" rate %1kbit burst %2").arg(f.rate()).arg(f.burst());
        if (f.maxSdu() > 0)
            s += QStringLiteral(" mtu %1").arg(f.maxSdu() + 14 + (f.vlanId() != -1 ? 4 : 0));
        s += QStringLiteral(" conform-exceed drop/ok");
    }
    return s;
}

} // namespace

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
        root += preemptionOption(c);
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
        if (!c.maxSdu().isEmpty()) {
            root += QStringLiteral(" max-sdu");
            for (int tc = 0; tc < c.trafficClassCount(); ++tc)
                root += QLatin1Char(' ') + QString::number(c.maxSdu(tc));
        }
        root += preemptionOption(c);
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
    const QTsnConfiguration::FramePreemption p = c.framePreemption();
    if (p.preemptibleClasses)
        commands.append(QStringLiteral("ethtool --set-mm %1 verify-enabled %2 verify-time %3 tx-min-frag-size %4 "
                                       "pmac-enabled on tx-enabled on")
                            .arg(c.interfaceName(), p.verify ? QStringLiteral("on") : QStringLiteral("off"))
                            .arg(p.verifyTime)
                            .arg(p.minFragmentSize));
    const QList<QTsnStreamFilter> filters = c.streamFilters();
    if (!filters.isEmpty()) {
        commands.append(QStringLiteral("tc qdisc add dev %1 clsact").arg(c.interfaceName()));
        QList<int> chains;
        for (const QTsnStreamFilter &f : filters) {
            if (chains.contains(f.chain()))
                continue;
            chains.append(f.chain());
            commands.append(
                QStringLiteral("tc filter del dev %1 ingress chain %2").arg(c.interfaceName()).arg(f.chain()));
        }
        for (qsizetype i = 0; i < filters.size(); ++i)
            commands.append(filterCommand(c.interfaceName(), filters.at(i), static_cast<int>(i)));
    }
    return commands;
}

} // namespace QtTsnPrivate
