// MIT License - see LICENSE
//
// The ethtool(8) and tc(8) command lines that do what QTsnInterface::apply() does on Linux, for a log, a script or the
// documentation.
#include "qtsnplatform_p.h"

#include <QtTsn/qtsnconfiguration.h>

namespace QtTsnPrivate {

namespace {

QString tcHandle(int queue) { return QStringLiteral("100:%1").arg(QString::number(queue + 1, 16)); }

// " fp E E P P": which classes are express and which preemptible, when frame preemption is on.
QString preemptionList(const QTsnConfiguration &c) {
    if (!c.framePreemption().enabled)
        return QString();
    QString list = QStringLiteral(" fp");
    for (int tc = 0; tc < c.trafficClassCount(); ++tc)
        list += c.isPreemptible(tc) ? QStringLiteral(" P") : QStringLiteral(" E");
    return list;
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
    root += preemptionList(c);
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
    QStringList commands;
    const QTsnConfiguration::FramePreemption fp = c.framePreemption();
    if (fp.enabled)
        commands.append(QStringLiteral("ethtool --set-mm %1 pmac-enabled on tx-enabled on verify-enabled %2 "
                                       "verify-time %3 tx-min-frag-size %4")
                            .arg(c.interfaceName(), fp.verify ? QStringLiteral("on") : QStringLiteral("off"))
                            .arg(fp.verifyTime)
                            .arg(fp.minimumFragmentSize));
    commands.append(root);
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
