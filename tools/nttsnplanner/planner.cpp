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
        const qint64 demand = classDemand(configuration, tc, cycle, linkSpeed) + guardBand(linkSpeed);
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
    const qint64 guard = guardBand(linkSpeed);
    for (int tc : scheduledClasses(configuration)) {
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
