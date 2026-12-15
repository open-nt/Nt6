// MIT License - see LICENSE
#include "planner.h"

#include <algorithm>

namespace NtTsnPlannerApp {

qint64 guardBand(qint64 linkSpeed) {
    if (linkSpeed <= 0)
        return 0;
    // 1522 bytes already hold the header, VLAN tag and check sequence; add the preamble and the gap between frames.
    const qint64 bits = static_cast<qint64>(1522 + QTsnStream::EthernetOverhead - 22) * 8;
    return (bits * 1000 + linkSpeed - 1) / linkSpeed;
}

qint64 preemptionGuardBand(qint64 linkSpeed, int minFragmentSize) {
    if (linkSpeed <= 0)
        return 0;
    const qint64 bits = static_cast<qint64>(minFragmentSize + 4 + 63 + 8 + 12) * 8;
    return (bits * 1000 + linkSpeed - 1) / linkSpeed;
}

qint64 guardBand(const QTsnConfiguration &configuration, int trafficClass, qint64 linkSpeed) {
    const QTsnConfiguration::FramePreemption fp = configuration.framePreemption();
    if (!fp.preemptibleClasses || configuration.isPreemptible(trafficClass))
        return guardBand(linkSpeed);
    const QList<int> scheduled = scheduledClasses(configuration);
    for (int tc = 0; tc < configuration.trafficClassCount(); ++tc) {
        if (tc != trafficClass && !scheduled.contains(tc) && !configuration.isPreemptible(tc))
            return guardBand(linkSpeed);
    }
    return preemptionGuardBand(linkSpeed, fp.minFragmentSize);
}

qint64 classDemand(const QTsnConfiguration &configuration, int trafficClass, qint64 cycle, qint64 linkSpeed) {
    qint64 total = 0;
    for (const QTsnStream &s : configuration.streams()) {
        if (!s.isValid() || configuration.trafficClassForPriority(s.priority()) != trafficClass)
            continue;
        const qint64 periods = cycle > 0 ? (cycle + s.period() - 1) / s.period() : 1;
        total += s.transmissionTime(linkSpeed) * periods;
    }
    return total;
}

QList<int> scheduledClasses(const QTsnConfiguration &configuration) {
    QList<int> classes;
    for (const QTsnStream &s : configuration.streams()) {
        const int tc = configuration.trafficClassForPriority(s.priority());
        if (s.isValid() && tc >= 0 && !classes.contains(tc))
            classes.append(tc);
    }
    std::sort(classes.begin(), classes.end());
    return classes;
}

QTsnSchedule sizedSchedule(const QTsnConfiguration &configuration, qint64 cycle, qint64 linkSpeed, QString *error) {
    QTsnSchedule schedule;
    schedule.setBaseTime(configuration.schedule().baseTime());
    schedule.setCycleTime(cycle); // fixed, so that moving an entry's end does not stretch the cycle
    if (cycle <= 0 || linkSpeed <= 0) {
        if (error)
            *error = QStringLiteral("set a cycle time and a link speed first");
        return QTsnSchedule();
    }
    const QList<int> classes = scheduledClasses(configuration);
    quint32 rest = 0;
    for (int tc = 0; tc < configuration.trafficClassCount() && tc < 32; ++tc)
        if (!classes.contains(tc))
            rest |= 1U << tc;
    qint64 used = 0;
    for (int tc : classes) {
        const qint64 demand =
            classDemand(configuration, tc, cycle, linkSpeed) + guardBand(configuration, tc, linkSpeed);
        const qint64 window = (demand + 999) / 1000 * 1000;
        schedule.appendEntry(1U << tc, window);
        used += window;
    }
    if (used >= cycle) {
        if (error)
            *error =
                QStringLiteral("the windows need %1 of a %2 cycle").arg(formatDuration(used), formatDuration(cycle));
        return QTsnSchedule();
    }
    // Every class may use what is left; with no class left over, the scheduled ones share it.
    schedule.appendEntry(
        rest ? rest
             : (configuration.trafficClassCount() >= 32 ? 0xffffffffU : (1U << configuration.trafficClassCount()) - 1),
        cycle - used);
    if (error)
        error->clear();
    return schedule;
}

qint64 moveBoundary(QTsnSchedule *schedule, int index, qint64 delta, qint64 minimum) {
    QList<QTsnSchedule::Entry> entries = schedule->entries();
    if (index < 0 || index + 1 >= entries.size())
        return 0;
    QTsnSchedule::Entry &left = entries[index];
    QTsnSchedule::Entry &right = entries[index + 1];
    delta = qBound(minimum - left.interval, delta, right.interval - minimum);
    left.interval += delta;
    right.interval -= delta;
    schedule->setEntries(entries);
    return delta;
}

QList<std::pair<qint64, qint64>> windows(const QTsnSchedule &schedule, int trafficClass) {
    QList<std::pair<qint64, qint64>> list;
    if (trafficClass < 0 || trafficClass > 31)
        return list;
    const quint32 bit = 1U << trafficClass;
    const qint64 cycle = schedule.effectiveCycleTime();
    qint64 at = 0;
    const QList<QTsnSchedule::Entry> entries = schedule.entries();
    for (qsizetype i = 0; i < entries.size() && at < cycle; ++i) {
        const bool last = i == entries.size() - 1;
        const qint64 end = last ? cycle : qMin(at + entries.at(i).interval, cycle);
        if (entries.at(i).gateMask & bit) {
            if (!list.isEmpty() && list.last().second == at)
                list.last().second = end;
            else
                list.append({at, end});
        }
        at = end;
    }
    return list;
}

QStringList plannerWarnings(const QTsnConfiguration &configuration, qint64 linkSpeed) {
    QStringList warnings;
    if (configuration.framePreemption().preemptibleClasses &&
        configuration.offload() != QTsnConfiguration::FullOffload)
        warnings << QStringLiteral("frame preemption needs full offload: the MAC preempts frames, not the kernel");
    const QTsnSchedule schedule = configuration.schedule();
    if (schedule.isEmpty())
        return warnings;
    const qint64 cycle = schedule.effectiveCycleTime();
    for (const QTsnStream &s : configuration.streams()) {
        if (!s.isValid())
            continue;
        const int tc = configuration.trafficClassForPriority(s.priority());
        const QList<std::pair<qint64, qint64>> open = windows(schedule, tc);
        if (open.isEmpty()) {
            warnings << QStringLiteral("stream \"%1\": traffic class %2 has no window").arg(s.name()).arg(tc);
            continue;
        }
        // A stream with a frame a cycle or less is sent in its window by the cycle timer, and does not wait. Frames
        // that come more often than the cycle are made between windows, and wait for the next one.
        if (s.period() >= cycle)
            continue;
        // The longest closed stretch of the class, round the end of the cycle too, is the longest a frame can wait.
        qint64 longest = 0;
        for (qsizetype i = 0; i < open.size(); ++i) {
            const qint64 nextOpen = i + 1 < open.size() ? open.at(i + 1).first : open.first().first + cycle;
            longest = qMax(longest, nextOpen - open.at(i).second);
        }
        if (s.maxLatency() > 0 && longest + s.transmissionTime(linkSpeed) > s.maxLatency())
            warnings << QStringLiteral("stream \"%1\" may wait %2 for its window; its latency limit is %3")
                            .arg(s.name(), formatDuration(longest), formatDuration(s.maxLatency()));
    }
    for (int tc : scheduledClasses(configuration)) {
        const qint64 guard = guardBand(configuration, tc, linkSpeed);
        const QList<std::pair<qint64, qint64>> open = windows(schedule, tc);
        qint64 openTime = 0;
        for (const std::pair<qint64, qint64> &w : open)
            openTime += w.second - w.first;
        const qint64 needed = classDemand(configuration, tc, cycle, linkSpeed) + guard * open.size();
        if (!open.isEmpty() && openTime < needed)
            warnings << QStringLiteral("traffic class %1 is open %2 a cycle; its frames and guard bands need %3")
                            .arg(tc)
                            .arg(formatDuration(openTime), formatDuration(needed));
    }
    return warnings;
}

namespace {

// A string as a C++ literal for QStringLiteral(): quotes, backslashes and control characters escaped.
QString cppString(const QString &text) {
    QString out = QStringLiteral("QStringLiteral(\"");
    for (const QChar ch : text) {
        if (ch == QLatin1Char('"') || ch == QLatin1Char('\\')) {
            out += QLatin1Char('\\');
            out += ch;
        } else if (ch.unicode() < 0x20)
            out += QStringLiteral("\\x%1\"\"").arg(ch.unicode(), 2, 16, QLatin1Char('0'));
        else
            out += ch;
    }
    return out + QStringLiteral("\")");
}

// A 64-bit number, with Q_INT64_C() where it does not fit in an int.
QString cppInt64(qint64 v) {
    if (v >= -2147483647 && v <= 2147483647)
        return QString::number(v);
    return QStringLiteral("Q_INT64_C(%1)").arg(v);
}

QString cppBool(bool v) { return v ? QStringLiteral("true") : QStringLiteral("false"); }

} // namespace

QString cppFunctionName(const QString &fileName) {
    QString base = fileName.section(QLatin1Char('/'), -1);
    const qsizetype dot = base.lastIndexOf(QLatin1Char('.'));
    if (dot > 0)
        base.truncate(dot);
    QString name;
    bool upper = false;
    for (const QChar ch : base) {
        if (ch.isLetterOrNumber() && ch.unicode() < 0x80) {
            name += name.isEmpty() ? ch.toLower() : upper ? ch.toUpper() : ch;
            upper = false;
        } else {
            upper = true;
        }
    }
    if (name.isEmpty())
        return QStringLiteral("tsnConfiguration");
    if (name.at(0).isDigit())
        name.prepend(QStringLiteral("plan"));
    return name + QStringLiteral("TsnConfiguration");
}

QString cppHeader(const QTsnConfiguration &c, const QString &function, const QString &source) {
    QStringList lines;
    lines << QStringLiteral("// Made by nttsnplanner from %1. Export it again after changing the plan.").arg(source)
          << QStringLiteral("//")
          << QStringLiteral("// The TSN configuration of %1, built in code for a device that does not read JSON:")
                 .arg(c.interfaceName().isEmpty() ? QStringLiteral("the interface") : c.interfaceName())
          << QStringLiteral("//") << QStringLiteral("//     QTsnInterface nic(%1);").arg(cppString(c.interfaceName()))
          << QStringLiteral("//     if (!nic.apply(%1()))").arg(function)
          << QStringLiteral("//         qWarning() << nic.errorString();") << QStringLiteral("#pragma once")
          << QString() << QStringLiteral("#include <QtTsn/qtsnconfiguration.h>") << QString()
          << QStringLiteral("inline QTsnConfiguration %1() {").arg(function)
          << QStringLiteral("    QTsnConfiguration c;")
          << QStringLiteral("    c.setInterfaceName(%1);").arg(cppString(c.interfaceName()))
          << QStringLiteral("    c.setTrafficClassCount(%1);").arg(c.trafficClassCount());
    QStringList map;
    for (int tc : c.priorityMap())
        map << QString::number(tc);
    lines << QStringLiteral("    c.setPriorityMap({%1});").arg(map.join(QStringLiteral(", ")));
    QStringList queues;
    for (const QTsnConfiguration::QueueRange &q : c.queues())
        queues << QStringLiteral("{%1, %2}").arg(q.count).arg(q.offset);
    lines << QStringLiteral("    c.setQueues({%1});").arg(queues.join(QStringLiteral(", ")));
    static const char *const offloads[] = {"SoftwareScheduling", "TxTimeAssist", "FullOffload"};
    lines << QStringLiteral("    c.setOffload(QTsnConfiguration::%1);")
                 .arg(QLatin1String(offloads[static_cast<int>(c.offload())]));
    if (c.txTimeDelay())
        lines << QStringLiteral("    c.setTxTimeDelay(%1);").arg(cppInt64(c.txTimeDelay()));
    const QTsnSchedule schedule = c.schedule();
    if (!schedule.isEmpty() || schedule.baseTime() || schedule.cycleTime() || schedule.cycleTimeExtension()) {
        lines << QStringLiteral("    QTsnSchedule schedule;");
        if (schedule.baseTime())
            lines << QStringLiteral("    schedule.setBaseTime(%1);").arg(cppInt64(schedule.baseTime()));
        if (schedule.cycleTime())
            lines << QStringLiteral("    schedule.setCycleTime(%1);").arg(cppInt64(schedule.cycleTime()));
        if (schedule.cycleTimeExtension())
            lines << QStringLiteral("    schedule.setCycleTimeExtension(%1);")
                         .arg(cppInt64(schedule.cycleTimeExtension()));
        static const char *const commands[] = {"", ", QTsnSchedule::SetAndHold", ", QTsnSchedule::SetAndRelease"};
        for (const QTsnSchedule::Entry &e : schedule.entries())
            lines << QStringLiteral("    schedule.appendEntry(0x%1, %2%3);")
                         .arg(e.gateMask, 0, 16)
                         .arg(cppInt64(e.interval), QLatin1String(commands[static_cast<int>(e.command)]));
        lines << QStringLiteral("    c.setSchedule(schedule);");
    }
    if (!c.launchTimes().isEmpty()) {
        QStringList launch;
        for (const QTsnConfiguration::LaunchTime &l : c.launchTimes())
            launch << QStringLiteral("{%1, %2, %3, %4}")
                          .arg(l.trafficClass)
                          .arg(cppInt64(l.delta), cppBool(l.deadlineMode), cppBool(l.offload));
        lines << QStringLiteral("    c.setLaunchTimes({%1});").arg(launch.join(QStringLiteral(", ")));
    }
    const QMap<int, QTsnCreditShaper> shapers = c.creditShapers();
    for (auto it = shapers.cbegin(); it != shapers.cend(); ++it) {
        const QTsnCreditShaper &s = it.value();
        lines << QStringLiteral("    {")
              << QStringLiteral("        QTsnCreditShaper shaper(%1, %2, %3, %4);")
                     .arg(cppInt64(s.idleSlope()), cppInt64(s.sendSlope()), cppInt64(s.hiCredit()),
                          cppInt64(s.loCredit()));
        if (s.isOffloaded())
            lines << QStringLiteral("        shaper.setOffloaded(true);");
        lines << QStringLiteral("        c.setCreditShaper(%1, shaper);").arg(it.key()) << QStringLiteral("    }");
    }
    const QTsnConfiguration::FramePreemption fp = c.framePreemption();
    if (fp.preemptibleClasses) {
        lines << QStringLiteral("    QTsnConfiguration::FramePreemption preemption;")
              << QStringLiteral("    preemption.preemptibleClasses = 0x%1;").arg(fp.preemptibleClasses, 0, 16)
              << QStringLiteral("    preemption.verify = %1;").arg(cppBool(fp.verify))
              << QStringLiteral("    preemption.minFragmentSize = %1;").arg(fp.minFragmentSize)
              << QStringLiteral("    preemption.verifyTime = %1;").arg(fp.verifyTime)
              << QStringLiteral("    c.setFramePreemption(preemption);");
    }
    if (!c.streams().isEmpty()) {
        lines << QStringLiteral("    QList<QTsnStream> streams;");
        for (const QTsnStream &s : c.streams()) {
            lines << QStringLiteral("    {")
                  << QStringLiteral("        QTsnStream s(%1, QHostAddress(%2), %3, %4, %5, %6);")
                         .arg(cppString(s.name()), cppString(s.destination().toString()))
                         .arg(s.port())
                         .arg(s.priority())
                         .arg(cppInt64(s.period()))
                         .arg(s.maxFrameSize());
            if (s.role() == QTsnStream::Listener)
                lines << QStringLiteral("        s.setRole(QTsnStream::Listener);");
            if (s.vlanId() != -1)
                lines << QStringLiteral("        s.setVlanId(%1);").arg(s.vlanId());
            if (s.framesPerPeriod() != 1)
                lines << QStringLiteral("        s.setFramesPerPeriod(%1);").arg(s.framesPerPeriod());
            if (s.maxLatency())
                lines << QStringLiteral("        s.setMaxLatency(%1);").arg(cppInt64(s.maxLatency()));
            lines << QStringLiteral("        streams.append(s);") << QStringLiteral("    }");
        }
        lines << QStringLiteral("    c.setStreams(streams);");
    }
    lines << QStringLiteral("    return c;") << QStringLiteral("}");
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString formatDuration(qint64 nanoseconds) {
    if (nanoseconds == 0)
        return QStringLiteral("0");
    const qint64 n = qAbs(nanoseconds);
    const QString sign = nanoseconds < 0 ? QStringLiteral("-") : QString();
    auto trimmed = [](double v) {
        QString s = QString::number(v, 'f', 3);
        while (s.endsWith(QLatin1Char('0')))
            s.chop(1);
        if (s.endsWith(QLatin1Char('.')))
            s.chop(1);
        return s;
    };
    if (n >= 1000000)
        return sign + trimmed(static_cast<double>(n) / 1e6) + QStringLiteral(" ms");
    if (n >= 1000)
        return sign + trimmed(static_cast<double>(n) / 1e3) + QStringLiteral(" µs");
    return sign + QString::number(n) + QStringLiteral(" ns");
}

} // namespace NtTsnPlannerApp
