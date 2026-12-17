// MIT License - see LICENSE
//
// QTsnDiagnostics: what an interface, its clock and its gPTP port offer, how evenly a thread on the interface's clock
// keeps its cycle, and what of a plan the device cannot do. The same reports travel as JSON between
// QTsnDiagnosticsServer on a device and QTsnDiagnosticsClient in a tool.
#include <QtTsn/qtsndiagnostics.h>

#include <QtCore/qjsonarray.h>
#include <QtCore/qthread.h>
#include <QtTsn/qtsnconfiguration.h>
#include <QtTsn/qtsncycletimer.h>
#include <QtTsn/qtsnudpsocket.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <vector>

/*!
    \class QTsnDiagnostics
    \inmodule QtTsn
    \since 6.3
    \brief The QTsnDiagnostics class checks what a device's TSN interface can do, and whether it can carry a plan.

    QTsnDiagnostics answers the questions that come up when a schedule works on paper and not on a board: does
    the interface have a PTP clock and the offloads the plan uses, is gPTP running, and how late does a thread
    on the interface's clock wake for each cycle. Each answer is a report, a plain struct that also converts to
    and from JSON, so a device can send it to a tool with QTsnDiagnosticsServer:

    \list
    \li inspectInterface() reports the interface's capabilities, transmit queues and clock, and measures the
        clock's rate against the system clock.
    \li inspectTimeSync() reports the gPTP port: its role, the grandmaster and the peer delay.
    \li runCycleTest() runs a QTsnCycleTimer on a clock for a number of cycles and reports how late it woke:
        percentiles, a histogram (histogramLimits()), missed cycles, and how the late cycles bunch up. Late cycles
        that come in bursts point to a periodic load, such as traffic the board has to receive, rather than to
        the timer.
    \li runTalkerTest() does the same, and sends a datagram each cycle to a listener, which can measure how
        evenly they arrive (QTsnDiagnosticsClient does).
    \li checkPlan() compares a QTsnConfiguration with the reports and returns findings, from information to
        problems the plan will not survive: an offload the driver lacks, more traffic classes than queues, a wake-up
        latency longer than a window.
    \endlist

    \code
    const QTsnDiagnostics::InterfaceReport iface = QTsnDiagnostics::inspectInterface(QStringLiteral("eth0"));
    const QTsnDiagnostics::CycleReport cycle =
        QTsnDiagnostics::runCycleTest(QTsnInterface(QStringLiteral("eth0")).clock(), 1000000, 5000);
    for (const QTsnDiagnostics::Finding &f :
         QTsnDiagnostics::checkPlan(plan, iface, QTsnDiagnostics::inspectTimeSync(), cycle))
        qInfo() << QTsnDiagnostics::severityName(f.severity) << f.text;
    \endcode

    The cycle tests block the calling thread for their whole length (cycles times the cycle time), as the
    measurement is of that thread. Run them on the thread, and at the priority, that will run the real cycle.

    \section1 Talker datagrams

    Each datagram of runTalkerTest() starts with a header of TalkerHeaderSize bytes, little-endian: the cycle's
    sequence number (32 bits), how late the thread woke in nanoseconds (32 bits), the start of the cycle and the
    time the datagram was written, both by the test's clock in nanoseconds (64 bits each). Zeros pad it to the
    payload size. One datagram with the sequence number TalkerStartSequence goes first, and is sent again until the
    network stack takes it (a link-local address is only usable once the stack has checked it), so the cycles
    start on a working link.

    \differences
    This class is part of Nt only; Qt has no TSN support.
    \enddifferences

    \sa QTsnDiagnosticsServer, QTsnDiagnosticsClient, QTsnCycleTimer, QTsnInterface, QTsnTimeSync
*/

/*!
    \enum QTsnDiagnostics::Severity

    How much a finding of checkPlan() matters.

    \value Information Something worth knowing; the plan works.
    \value Warning The plan may work, or works less well than it could.
    \value Problem The plan cannot work as written on this device.
*/

/*!
    \class QTsnDiagnostics::Finding
    \inmodule QtTsn
    \brief The Finding struct is one result of QTsnDiagnostics::checkPlan().
*/

/*!
    \variable QTsnDiagnostics::Finding::severity
    \brief How much the finding matters.
*/

/*!
    \variable QTsnDiagnostics::Finding::text
    \brief The finding, as a sentence.
*/

/*!
    \class QTsnDiagnostics::InterfaceReport
    \inmodule QtTsn
    \brief The InterfaceReport struct is what QTsnDiagnostics::inspectInterface() found out about an interface.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::platform
    \brief The platform the report was made on: \c linux or \c zephyr.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::interfaceName
    \brief The name of the interface.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::exists
    \brief Whether the interface exists.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::capabilities
    \brief What the interface's driver offers, as QTsnInterface::capabilities() reports it.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::transmitQueues
    \brief The number of transmit queues (on Zephyr, of traffic classes).
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::clockDevice
    \brief The name of the interface's clock device, or empty without one.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::hardwareClock
    \brief Whether the interface's clock is a PTP hardware clock.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::clockRateMeasured
    \brief Whether clockRate was measured.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::clockRate
    \brief How much faster the interface's clock ran than the system clock, in parts per million.
*/

/*!
    \variable QTsnDiagnostics::InterfaceReport::error
    \brief Why the interface or its clock could not be inspected, or empty.
*/

/*!
    \class QTsnDiagnostics::TimeSyncReport
    \inmodule QtTsn
    \brief The TimeSyncReport struct is what QTsnDiagnostics::inspectTimeSync() found out about gPTP.
*/

/*!
    \variable QTsnDiagnostics::TimeSyncReport::available
    \brief Whether gPTP answered.
*/

/*!
    \variable QTsnDiagnostics::TimeSyncReport::error
    \brief Why gPTP did not answer, or what it has not done yet, or empty.
*/

/*!
    \variable QTsnDiagnostics::TimeSyncReport::status
    \brief The status of the gPTP port, as QTsnTimeSync::status() returned it.
*/

/*!
    \class QTsnDiagnostics::CycleReport
    \inmodule QtTsn
    \brief The CycleReport struct is how evenly QTsnDiagnostics::runCycleTest() or runTalkerTest() kept the cycle.

    Latencies are in nanoseconds: how long after the start of its cycle the thread woke.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::cycleTime
    \brief The length of a cycle in nanoseconds.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::cycles
    \brief The number of cycles the thread woke for.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::missedCycles
    \brief The number of cycles the thread woke too late for and skipped.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::medianLatency
    \brief Half the wake-ups were later than this.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::latency99
    \brief One wake-up in a hundred was later than this.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::latency999
    \brief One wake-up in a thousand was later than this.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::maxLatency
    \brief The latest wake-up.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::histogram
    \brief The number of wake-ups at or under each of QTsnDiagnostics::histogramLimits(), and above the last.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::lateThreshold
    \brief The latency over which a cycle counts as late.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::lateCycles
    \brief The number of late cycles.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::lateBursts
    \brief The number of runs of consecutive late cycles.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::lateBurstSpacing
    \brief The median number of cycles between the starts of two bursts, or 0 with fewer than two.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::datagramsSent
    \brief The number of datagrams a talker test sent.
*/

/*!
    \variable QTsnDiagnostics::CycleReport::sendErrors
    \brief The number of datagrams a talker test could not send.
*/

/*!
    \class QTsnDiagnostics::ArrivalReport
    \inmodule QtTsn
    \brief The ArrivalReport struct is how evenly a talker's datagrams arrived at a listener.

    Spacings are in nanoseconds, between datagrams of consecutive cycles, by the listener's receive timestamps.
    Without a clock shared with the talker (gPTP) only the spacing can be measured, not when in the talker's cycle
    a datagram arrived.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::received
    \brief The number of datagrams received.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::lost
    \brief The number of sequence numbers missing between the first and the last datagram.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::outOfOrder
    \brief The number of datagrams that arrived after one with a higher sequence number.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::hardwareTimestamps
    \brief Whether the receive timestamps came from the network card's clock.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::expectedSpacing
    \brief The talker's cycle time.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::meanSpacing
    \brief The mean spacing.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::minSpacing
    \brief The shortest spacing.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::maxSpacing
    \brief The longest spacing.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::spacing999
    \brief One spacing in a thousand was longer than this.
*/

/*!
    \variable QTsnDiagnostics::ArrivalReport::spacingDeviation
    \brief The standard deviation of the spacing.
*/

/*!
    \class QTsnDiagnostics::TalkerOptions
    \inmodule QtTsn
    \brief The TalkerOptions struct says where QTsnDiagnostics::runTalkerTest() sends its datagrams.
*/

/*!
    \variable QTsnDiagnostics::TalkerOptions::address
    \brief The listener's address.
*/

/*!
    \variable QTsnDiagnostics::TalkerOptions::port
    \brief The listener's UDP port.
*/

/*!
    \variable QTsnDiagnostics::TalkerOptions::priority
    \brief The socket priority of the datagrams (QTsnUdpSocket::setPriority()), or -1 to leave it.
*/

/*!
    \variable QTsnDiagnostics::TalkerOptions::payloadSize
    \brief The size of each datagram in bytes, at least TalkerHeaderSize.
*/

/*!
    \variable QTsnDiagnostics::TalkerOptions::interfaceName
    \brief The interface the datagrams leave by (QTsnUdpSocket::bindToInterface()), or empty for the one the routes
    choose. On Zephyr, a socket bound to an interface finds its link-local source address where one that is not may
    not.
*/

/*!
    \variable QTsnDiagnostics::TalkerHeaderSize
    \brief The size of the header at the start of each talker datagram, in bytes.
*/

/*!
    \variable QTsnDiagnostics::TalkerStartSequence
    \brief The sequence number of the datagram a talker sends before its first cycle.
*/

namespace {

const char *portStateText(QTsnTimeSync::PortState state) {
    static const char *const names[] = {"unknown",    "initializing", "faulty",  "disabled",     "listening",
                                        "pre-master", "master",       "passive", "uncalibrated", "slave"};
    const auto i = static_cast<std::size_t>(state);
    return i < std::size(names) ? names[i] : "unknown";
}

} // namespace

namespace {

constexpr qint64 Microsecond = 1000;

const char *platformName() {
#if defined(__ZEPHYR__)
    return "zephyr";
#elif defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

qint64 percentile(const std::vector<qint64> &sorted, double p) {
    if (sorted.empty())
        return 0;
    const auto index = static_cast<std::size_t>(p * static_cast<double>(sorted.size() - 1));
    return sorted[index];
}

void putLittle(char *out, quint64 value, int bytes) {
    for (int i = 0; i < bytes; ++i)
        out[i] = static_cast<char>((value >> (8 * i)) & 0xffu);
}

QString durationText(qint64 ns) {
    if (ns >= 1000000)
        return QStringLiteral("%1 ms").arg(static_cast<double>(ns) / 1e6, 0, 'g', 3);
    if (ns >= 1000)
        return QStringLiteral("%1 µs").arg(static_cast<double>(ns) / 1e3, 0, 'g', 3);
    return QStringLiteral("%1 ns").arg(ns);
}

// The shortest window that a traffic class carrying streams has in the plan's cycle, or 0 without one.
qint64 shortestStreamWindow(const QTsnConfiguration &plan) {
    const QTsnSchedule schedule = plan.schedule();
    QList<int> classes;
    for (const QTsnStream &stream : plan.streams()) {
        const int tc = plan.trafficClassForPriority(stream.priority());
        if (!classes.contains(tc))
            classes.append(tc);
    }
    qint64 shortest = 0;
    for (const QTsnSchedule::Entry &entry : schedule.entries()) {
        for (int tc : classes) {
            if ((entry.gateMask >> tc) & 1u) {
                if (shortest == 0 || entry.interval < shortest)
                    shortest = entry.interval;
            }
        }
    }
    return shortest;
}

QTsnDiagnostics::CycleReport cycleTest(const QTsnClock &clock, qint64 cycleTime, int cycles,
                                       const QTsnDiagnostics::TalkerOptions *talker, qint64 lateThreshold) {
    QTsnDiagnostics::CycleReport report;
    report.cycleTime = cycleTime;
    report.lateThreshold = lateThreshold;
    report.histogram = QList<int>(QTsnDiagnostics::histogramLimits().size() + 1, 0);
    if (cycleTime <= 0 || cycles <= 0 || !clock.isValid())
        return report;

    QTsnUdpSocket socket;
    std::vector<char> datagram;
    if (talker) {
        datagram.assign(static_cast<std::size_t>(qMax(talker->payloadSize, QTsnDiagnostics::TalkerHeaderSize)), 0);
        socket.bind();
        if (!talker->interfaceName.isEmpty())
            socket.bindToInterface(talker->interfaceName);
        if (talker->priority >= 0)
            socket.setPriority(talker->priority);
        // The first datagram goes once the network stack takes it.
        putLittle(datagram.data(), QTsnDiagnostics::TalkerStartSequence, 4);
        for (int tries = 0; tries < 30; ++tries) {
            if (socket.writeDatagram(datagram.data(), static_cast<qint64>(datagram.size()), talker->address,
                                     talker->port) == static_cast<qint64>(datagram.size()))
                break;
            QThread::msleep(100);
        }
    }

    QTsnCycleTimer timer(clock);
    timer.setCycleTime(cycleTime);
    std::vector<qint64> latency;
    latency.reserve(static_cast<std::size_t>(cycles));
    for (int i = 0; i < cycles; ++i) {
        const qint64 start = timer.waitForNextCycle();
        if (start < 0)
            break;
        const qint64 wake = timer.lastWakeLatency();
        latency.push_back(wake);
        if (talker) {
            putLittle(datagram.data(), static_cast<quint32>(i), 4);
            putLittle(datagram.data() + 4, static_cast<quint32>(qMin<qint64>(wake, 0xffffffff)), 4);
            putLittle(datagram.data() + 8, static_cast<quint64>(start), 8);
            putLittle(datagram.data() + 16, static_cast<quint64>(clock.now()), 8);
            if (socket.writeDatagram(datagram.data(), static_cast<qint64>(datagram.size()), talker->address,
                                     talker->port) == static_cast<qint64>(datagram.size()))
                ++report.datagramsSent;
            else
                ++report.sendErrors;
        }
    }
    report.cycles = static_cast<int>(latency.size());
    report.missedCycles = timer.missedCycles();

    // Late cycles: how many, in how many runs, and how far apart the runs start.
    std::vector<int> burstStarts;
    bool inBurst = false;
    for (std::size_t i = 0; i < latency.size(); ++i) {
        const bool late = latency[i] > lateThreshold;
        if (late) {
            ++report.lateCycles;
            if (!inBurst)
                burstStarts.push_back(static_cast<int>(i));
        }
        inBurst = late;
    }
    report.lateBursts = static_cast<int>(burstStarts.size());
    if (burstStarts.size() >= 2) {
        std::vector<int> gaps;
        for (std::size_t i = 1; i < burstStarts.size(); ++i)
            gaps.push_back(burstStarts[i] - burstStarts[i - 1]);
        std::sort(gaps.begin(), gaps.end());
        report.lateBurstSpacing = gaps[gaps.size() / 2];
    }

    const QList<qint64> limits = QTsnDiagnostics::histogramLimits();
    for (qint64 value : latency) {
        qsizetype bucket = 0;
        while (bucket < limits.size() && value > limits[bucket])
            ++bucket;
        ++report.histogram[bucket];
    }
    std::sort(latency.begin(), latency.end());
    report.medianLatency = percentile(latency, 0.5);
    report.latency99 = percentile(latency, 0.99);
    report.latency999 = percentile(latency, 0.999);
    report.maxLatency = latency.empty() ? 0 : latency.back();
    return report;
}

} // namespace

/*!
    Inspects the interface \a interfaceName: whether it exists, its capabilities, transmit queues and clock. With
    a \a clockCheckMsecs greater than 0, it also compares the interface's clock with the system clock over that
    many milliseconds, and blocks for as long.
*/
QTsnDiagnostics::InterfaceReport QTsnDiagnostics::inspectInterface(const QString &interfaceName, int clockCheckMsecs) {
    InterfaceReport report;
    report.platform = QString::fromLatin1(platformName());
    report.interfaceName = interfaceName;
    const QTsnInterface iface(interfaceName);
    report.exists = iface.exists();
    if (!report.exists) {
        report.error = iface.errorString().isEmpty() ? QStringLiteral("%1: no such interface").arg(interfaceName)
                                                     : iface.errorString();
        return report;
    }
    report.capabilities = iface.capabilities();
    report.transmitQueues = iface.transmitQueueCount();
    QTsnClock clock = iface.clock();
    if (!clock.isValid())
        clock = QTsnClock::fromInterface(interfaceName);
    if (!clock.isValid()) {
        report.error = clock.errorString();
        return report;
    }
    report.clockDevice = clock.deviceName();
    report.hardwareClock = clock.isHardwareClock();
    if (clockCheckMsecs > 0) {
        const QTsnClock system = QTsnClock::systemClock();
        const qint64 c0 = clock.now();
        const qint64 s0 = system.now();
        QThread::msleep(static_cast<unsigned long>(clockCheckMsecs));
        const qint64 c1 = clock.now();
        const qint64 s1 = system.now();
        if (c0 >= 0 && c1 > c0 && s1 > s0) {
            report.clockRateMeasured = true;
            report.clockRate = (static_cast<double>(c1 - c0) / static_cast<double>(s1 - s0) - 1.0) * 1e6;
        } else {
            report.error = QStringLiteral("the clock %1 does not advance").arg(report.clockDevice);
        }
    }
    return report;
}

/*!
    Asks gPTP for the state of its port, with QTsnTimeSync.
*/
QTsnDiagnostics::TimeSyncReport QTsnDiagnostics::inspectTimeSync() {
    TimeSyncReport report;
    QTsnTimeSync sync;
    report.status = sync.status();
    report.available = report.status.valid;
    report.error = sync.errorString();
    return report;
}

/*!
    Runs a QTsnCycleTimer on \a clock for \a cycles cycles of \a cycleTime nanoseconds, and reports how late it
    woke for each. Wake-ups later than \a lateThreshold nanoseconds count as late. Blocks the calling thread for
    the whole test.
*/
QTsnDiagnostics::CycleReport QTsnDiagnostics::runCycleTest(const QTsnClock &clock, qint64 cycleTime, int cycles,
                                                           qint64 lateThreshold) {
    return cycleTest(clock, cycleTime, cycles, nullptr, lateThreshold);
}

/*!
    Runs a cycle test like runCycleTest(), on \a clock for \a cycles cycles of \a cycleTime nanoseconds with
    wake-ups later than \a lateThreshold nanoseconds counted as late, and sends a datagram to the listener of
    \a talker as soon as each cycle starts (see \l{Talker datagrams}). The report also counts the datagrams sent.
    Blocks the calling thread for the whole test.
*/
QTsnDiagnostics::CycleReport QTsnDiagnostics::runTalkerTest(const QTsnClock &clock, qint64 cycleTime, int cycles,
                                                            const TalkerOptions &talker, qint64 lateThreshold) {
    return cycleTest(clock, cycleTime, cycles, &talker, lateThreshold);
}

/*!
    Returns what of \a plan the device cannot do, or should know, from \a interfaceReport, \a timeSync and \a cycle.
    Pass a default-constructed report for what was not measured: a time sync report that is not available gives a
    warning that gPTP did not answer, and a cycle report of no cycles is left out.
*/
QList<QTsnDiagnostics::Finding> QTsnDiagnostics::checkPlan(const QTsnConfiguration &plan,
                                                           const InterfaceReport &interfaceReport,
                                                           const TimeSyncReport &timeSync, const CycleReport &cycle) {
    QList<Finding> findings;
    const auto add = [&](Severity severity, const QString &text) { findings.append(Finding{severity, text}); };
    const bool zephyr = interfaceReport.platform == QLatin1String("zephyr");
    const QTsnInterface::Capabilities caps = interfaceReport.capabilities;

    if (!interfaceReport.exists) {
        add(Problem, interfaceReport.error.isEmpty()
                         ? QStringLiteral("The interface %1 does not exist.").arg(interfaceReport.interfaceName)
                         : interfaceReport.error);
        return findings;
    }
    if (!plan.interfaceName().isEmpty() && plan.interfaceName() != interfaceReport.interfaceName)
        add(Information, QStringLiteral("The plan is for %1; this report is of %2.")
                             .arg(plan.interfaceName(), interfaceReport.interfaceName));

    // The clock.
    if (!interfaceReport.hardwareClock)
        add(Problem, QStringLiteral("%1 has no PTP hardware clock: cycles cannot follow the network's time.")
                         .arg(interfaceReport.interfaceName));
    else
        add(Information, QStringLiteral("PTP hardware clock %1.").arg(interfaceReport.clockDevice));
    if (interfaceReport.clockRateMeasured && std::fabs(interfaceReport.clockRate) > 100.0)
        add(Warning, QStringLiteral("The PTP clock runs %1 ppm away from the system clock.")
                         .arg(interfaceReport.clockRate, 0, 'f', 1));

    // Offloads the plan relies on.
    const QTsnSchedule schedule = plan.schedule();
    const bool scheduled = !schedule.entries().isEmpty();
    if (scheduled && plan.offload() == QTsnConfiguration::FullOffload && !(caps & QTsnInterface::HardwareScheduling))
        add(Problem, QStringLiteral("The plan offloads the schedule, but the driver does not run 802.1Qbv in "
                                    "hardware. Use software scheduling, with a cycle timer on the PTP clock."));
    if (plan.offload() == QTsnConfiguration::TxTimeAssist && zephyr)
        add(Problem, QStringLiteral("Zephyr has no txtime-assist; use full offload or software scheduling."));
    if (!plan.launchTimes().isEmpty() && !(caps & QTsnInterface::HardwareLaunchTime))
        add(zephyr ? Problem : Warning,
            zephyr ? QStringLiteral("The plan uses launch times, but the driver has no launch-time offload "
                                    "(ETHERNET_TXTIME): datagrams would go at once.")
                   : QStringLiteral("The plan uses launch times, but the driver has no launch-time offload: "
                                    "the etf qdisc keeps them in software, less precisely."));
    if (!plan.creditShapers().isEmpty() && !(caps & QTsnInterface::HardwareCreditShaping))
        add(zephyr ? Problem : Information,
            zephyr ? QStringLiteral("The plan shapes classes with 802.1Qav, which this driver does not offload.")
                   : QStringLiteral("The credit-based shapers will run in software (cbs without offload)."));
    if (plan.framePreemption().preemptibleClasses != 0 && !(caps & QTsnInterface::FramePreemption))
        add(Problem, QStringLiteral("The plan uses frame preemption, which the interface does not support."));
    if (interfaceReport.transmitQueues > 0 && plan.trafficClassCount() > interfaceReport.transmitQueues)
        add(zephyr ? Problem : Warning,
            QStringLiteral("The plan has %1 traffic classes and the interface %2 transmit queues%3.")
                .arg(plan.trafficClassCount())
                .arg(interfaceReport.transmitQueues)
                .arg(zephyr ? QStringLiteral(" (CONFIG_NET_TC_TX_COUNT)") : QString()));
    if (!(caps & QTsnInterface::HardwareTransmitTimestamps))
        add(Information, QStringLiteral("No hardware transmit timestamps: when frames left cannot be measured."));
    else if (zephyr)
        add(Information, QStringLiteral("Zephyr's sockets do not return transmit timestamps."));

    // Time.
    if (!timeSync.available) {
        add(Warning, timeSync.error.isEmpty() ? QStringLiteral("gPTP did not answer.")
                                              : QStringLiteral("gPTP: %1.").arg(timeSync.error));
    } else {
        const QTsnTimeSync::Status &s = timeSync.status;
        if (s.portState == QTsnTimeSync::Slave)
            add(Information, QStringLiteral("gPTP follows grandmaster %1.")
                                 .arg(QTsnTimeSync::clockIdentityText(s.grandmasterIdentity)));
        else if (s.portState == QTsnTimeSync::Master)
            add(Warning, QStringLiteral("gPTP is master: no other clock on the link is better, or none answers. "
                                        "Other devices follow this one."));
        else if (s.portState == QTsnTimeSync::Uncalibrated)
            add(Warning, QStringLiteral("gPTP has chosen grandmaster %1 but is not yet in step with it (port "
                                        "uncalibrated): wait for the servo to lock; a ptp4l with free_running "
                                        "stays here.")
                             .arg(QTsnTimeSync::clockIdentityText(s.grandmasterIdentity)));
        else
            add(Warning, QStringLiteral("gPTP is not synchronised (port %1).")
                             .arg(QString::fromLatin1(portStateText(s.portState))));
    }

    // The cycle.
    if (cycle.cycles > 0) {
        if (cycle.missedCycles > 0)
            add(Problem, QStringLiteral("%1 of %2 cycles were missed: the thread woke a whole cycle late.")
                             .arg(cycle.missedCycles)
                             .arg(cycle.cycles));
        const qint64 window = shortestStreamWindow(plan);
        if (window > 0 && cycle.latency999 > window)
            add(Problem, QStringLiteral("One wake-up in a thousand is later than %1, longer than the shortest "
                                        "window (%2): frames will miss it.")
                             .arg(durationText(cycle.latency999), durationText(window)));
        else if (window > 0 && cycle.latency999 * 10 > window)
            add(Warning, QStringLiteral("One wake-up in a thousand is later than %1, over a tenth of the "
                                        "shortest window (%2).")
                             .arg(durationText(cycle.latency999), durationText(window)));
        else
            add(Information, QStringLiteral("Wake-up latency: median %1, 99.9% %2, worst %3.")
                                 .arg(durationText(cycle.medianLatency), durationText(cycle.latency999),
                                      durationText(cycle.maxLatency)));
        if (cycle.lateBursts >= 2 && cycle.lateCycles > cycle.lateBursts) {
            // gPTP sends Sync every 125 ms (logSyncInterval -3), and Pdelay every second.
            const qint64 period = static_cast<qint64>(cycle.lateBurstSpacing) * cycle.cycleTime;
            const auto near = [period](qint64 ns) { return period > ns * 9 / 10 && period < ns * 11 / 10; };
            const QString cause = near(125000000)
                                      ? QStringLiteral(" Every 125 ms is gPTP's Sync interval: handling its messages "
                                                       "delays the thread.")
                                  : near(1000000000) ? QStringLiteral(" Every second is gPTP's peer delay "
                                                                      "measurement: handling it delays the thread.")
                                                     : QString();
            add(Warning, QStringLiteral("Late cycles come in %1 bursts, about %2 cycles apart: a periodic load "
                                        "holds the thread, such as frames the device has to receive.%3%4")
                             .arg(cycle.lateBursts)
                             .arg(cycle.lateBurstSpacing)
                             .arg(cause, zephyr ? QStringLiteral(" Run the cycle above the Ethernet driver's receive "
                                                                 "thread, and keep the port off a general LAN.")
                                                : QString()));
        }
        if (cycle.sendErrors > 0)
            add(Problem, QStringLiteral("%1 datagrams could not be sent.").arg(cycle.sendErrors));
    }
    return findings;
}

/*!
    Returns the upper bounds, in nanoseconds, of the buckets of CycleReport::histogram: 1, 2, 5, 10, 20, 50, 100,
    200 and 500 microseconds and 1 millisecond. The histogram has one more bucket, for everything above.
*/
QList<qint64> QTsnDiagnostics::histogramLimits() {
    return {1 * Microsecond,  2 * Microsecond,   5 * Microsecond,   10 * Microsecond,  20 * Microsecond,
            50 * Microsecond, 100 * Microsecond, 200 * Microsecond, 500 * Microsecond, 1000 * Microsecond};
}

/*!
    Returns the name of \a severity: \c information, \c warning or \c problem.
*/
QString QTsnDiagnostics::severityName(Severity severity) {
    switch (severity) {
    case Information:
        return QStringLiteral("information");
    case Warning:
        return QStringLiteral("warning");
    case Problem:
        return QStringLiteral("problem");
    }
    return QString();
}

/*!
    Returns \a report as a JSON object.
*/
QJsonObject QTsnDiagnostics::toJson(const InterfaceReport &report) {
    QJsonObject o;
    o[QStringLiteral("platform")] = report.platform;
    o[QStringLiteral("interface")] = report.interfaceName;
    o[QStringLiteral("exists")] = report.exists;
    o[QStringLiteral("capabilities")] = static_cast<int>(report.capabilities.toInt());
    o[QStringLiteral("transmitQueues")] = report.transmitQueues;
    o[QStringLiteral("clockDevice")] = report.clockDevice;
    o[QStringLiteral("hardwareClock")] = report.hardwareClock;
    if (report.clockRateMeasured)
        o[QStringLiteral("clockRate")] = report.clockRate;
    if (!report.error.isEmpty())
        o[QStringLiteral("error")] = report.error;
    return o;
}

/*!
    \overload
*/
QJsonObject QTsnDiagnostics::toJson(const TimeSyncReport &report) {
    const QTsnTimeSync::Status &s = report.status;
    QJsonObject o;
    o[QStringLiteral("available")] = report.available;
    if (!report.error.isEmpty())
        o[QStringLiteral("error")] = report.error;
    o[QStringLiteral("grandmasterPresent")] = s.grandmasterPresent;
    o[QStringLiteral("portState")] = static_cast<int>(s.portState);
    o[QStringLiteral("grandmaster")] = QTsnTimeSync::clockIdentityText(s.grandmasterIdentity);
    o[QStringLiteral("parent")] = QTsnTimeSync::clockIdentityText(s.parentIdentity);
    o[QStringLiteral("grandmasterPriority1")] = s.grandmasterPriority1;
    o[QStringLiteral("grandmasterPriority2")] = s.grandmasterPriority2;
    o[QStringLiteral("grandmasterClockClass")] = s.grandmasterClockClass;
    o[QStringLiteral("stepsRemoved")] = s.stepsRemoved;
    o[QStringLiteral("offsetFromMaster")] = static_cast<double>(s.offsetFromMaster);
    o[QStringLiteral("meanPathDelay")] = static_cast<double>(s.meanPathDelay);
    o[QStringLiteral("peerMeanPathDelay")] = static_cast<double>(s.peerMeanPathDelay);
    o[QStringLiteral("rateRatio")] = s.rateRatio;
    return o;
}

/*!
    \overload
*/
QJsonObject QTsnDiagnostics::toJson(const CycleReport &report) {
    QJsonObject o;
    o[QStringLiteral("cycleTime")] = static_cast<double>(report.cycleTime);
    o[QStringLiteral("cycles")] = report.cycles;
    o[QStringLiteral("missedCycles")] = static_cast<double>(report.missedCycles);
    o[QStringLiteral("medianLatency")] = static_cast<double>(report.medianLatency);
    o[QStringLiteral("latency99")] = static_cast<double>(report.latency99);
    o[QStringLiteral("latency999")] = static_cast<double>(report.latency999);
    o[QStringLiteral("maxLatency")] = static_cast<double>(report.maxLatency);
    QJsonArray histogram;
    for (int count : report.histogram)
        histogram.append(count);
    o[QStringLiteral("histogram")] = histogram;
    o[QStringLiteral("lateThreshold")] = static_cast<double>(report.lateThreshold);
    o[QStringLiteral("lateCycles")] = report.lateCycles;
    o[QStringLiteral("lateBursts")] = report.lateBursts;
    o[QStringLiteral("lateBurstSpacing")] = report.lateBurstSpacing;
    o[QStringLiteral("datagramsSent")] = report.datagramsSent;
    o[QStringLiteral("sendErrors")] = report.sendErrors;
    return o;
}

/*!
    \overload
*/
QJsonObject QTsnDiagnostics::toJson(const ArrivalReport &report) {
    QJsonObject o;
    o[QStringLiteral("received")] = report.received;
    o[QStringLiteral("lost")] = report.lost;
    o[QStringLiteral("outOfOrder")] = report.outOfOrder;
    o[QStringLiteral("hardwareTimestamps")] = report.hardwareTimestamps;
    o[QStringLiteral("expectedSpacing")] = static_cast<double>(report.expectedSpacing);
    o[QStringLiteral("meanSpacing")] = static_cast<double>(report.meanSpacing);
    o[QStringLiteral("minSpacing")] = static_cast<double>(report.minSpacing);
    o[QStringLiteral("maxSpacing")] = static_cast<double>(report.maxSpacing);
    o[QStringLiteral("spacing999")] = static_cast<double>(report.spacing999);
    o[QStringLiteral("spacingDeviation")] = static_cast<double>(report.spacingDeviation);
    return o;
}

/*!
    \overload
*/
QJsonObject QTsnDiagnostics::toJson(const Finding &finding) {
    QJsonObject o;
    o[QStringLiteral("severity")] = severityName(finding.severity);
    o[QStringLiteral("text")] = finding.text;
    return o;
}

namespace {

qint64 int64Of(const QJsonObject &o, const char *key) {
    return static_cast<qint64>(o.value(QLatin1String(key)).toDouble());
}

quint64 identityOf(const QString &text) {
    QString hex = text;
    hex.remove(QLatin1Char('.'));
    hex.remove(QLatin1Char('-'));
    bool ok = false;
    const quint64 value = hex.toULongLong(&ok, 16);
    return ok ? value : 0;
}

} // namespace

/*!
    Returns the interface report in \a object, as toJson() writes it.
*/
QTsnDiagnostics::InterfaceReport QTsnDiagnostics::interfaceReportFromJson(const QJsonObject &object) {
    InterfaceReport r;
    r.platform = object.value(QStringLiteral("platform")).toString();
    r.interfaceName = object.value(QStringLiteral("interface")).toString();
    r.exists = object.value(QStringLiteral("exists")).toBool();
    r.capabilities = QTsnInterface::Capabilities::fromInt(object.value(QStringLiteral("capabilities")).toInt());
    r.transmitQueues = object.value(QStringLiteral("transmitQueues")).toInt();
    r.clockDevice = object.value(QStringLiteral("clockDevice")).toString();
    r.hardwareClock = object.value(QStringLiteral("hardwareClock")).toBool();
    r.clockRateMeasured = object.contains(QStringLiteral("clockRate"));
    r.clockRate = object.value(QStringLiteral("clockRate")).toDouble();
    r.error = object.value(QStringLiteral("error")).toString();
    return r;
}

/*!
    Returns the time sync report in \a object, as toJson() writes it.
*/
QTsnDiagnostics::TimeSyncReport QTsnDiagnostics::timeSyncReportFromJson(const QJsonObject &object) {
    TimeSyncReport r;
    r.available = object.value(QStringLiteral("available")).toBool();
    r.error = object.value(QStringLiteral("error")).toString();
    QTsnTimeSync::Status &s = r.status;
    s.valid = r.available;
    s.grandmasterPresent = object.value(QStringLiteral("grandmasterPresent")).toBool();
    const int state = object.value(QStringLiteral("portState")).toInt();
    s.portState = state >= QTsnTimeSync::UnknownState && state <= QTsnTimeSync::Slave
                      ? static_cast<QTsnTimeSync::PortState>(state)
                      : QTsnTimeSync::UnknownState;
    s.grandmasterIdentity = identityOf(object.value(QStringLiteral("grandmaster")).toString());
    s.parentIdentity = identityOf(object.value(QStringLiteral("parent")).toString());
    s.grandmasterPriority1 = object.value(QStringLiteral("grandmasterPriority1")).toInt(-1);
    s.grandmasterPriority2 = object.value(QStringLiteral("grandmasterPriority2")).toInt(-1);
    s.grandmasterClockClass = object.value(QStringLiteral("grandmasterClockClass")).toInt(-1);
    s.stepsRemoved = object.value(QStringLiteral("stepsRemoved")).toInt(-1);
    s.offsetFromMaster = int64Of(object, "offsetFromMaster");
    s.meanPathDelay = int64Of(object, "meanPathDelay");
    s.peerMeanPathDelay = int64Of(object, "peerMeanPathDelay");
    s.rateRatio = object.value(QStringLiteral("rateRatio")).toDouble(1.0);
    return r;
}

/*!
    Returns the cycle report in \a object, as toJson() writes it.
*/
QTsnDiagnostics::CycleReport QTsnDiagnostics::cycleReportFromJson(const QJsonObject &object) {
    CycleReport r;
    r.cycleTime = int64Of(object, "cycleTime");
    r.cycles = object.value(QStringLiteral("cycles")).toInt();
    r.missedCycles = static_cast<quint64>(int64Of(object, "missedCycles"));
    r.medianLatency = int64Of(object, "medianLatency");
    r.latency99 = int64Of(object, "latency99");
    r.latency999 = int64Of(object, "latency999");
    r.maxLatency = int64Of(object, "maxLatency");
    for (const auto &v : object.value(QStringLiteral("histogram")).toArray())
        r.histogram.append(v.toInt());
    r.lateThreshold = int64Of(object, "lateThreshold");
    r.lateCycles = object.value(QStringLiteral("lateCycles")).toInt();
    r.lateBursts = object.value(QStringLiteral("lateBursts")).toInt();
    r.lateBurstSpacing = object.value(QStringLiteral("lateBurstSpacing")).toInt();
    r.datagramsSent = object.value(QStringLiteral("datagramsSent")).toInt();
    r.sendErrors = object.value(QStringLiteral("sendErrors")).toInt();
    return r;
}

/*!
    Returns the arrival report in \a object, as toJson() writes it.
*/
QTsnDiagnostics::ArrivalReport QTsnDiagnostics::arrivalReportFromJson(const QJsonObject &object) {
    ArrivalReport r;
    r.received = object.value(QStringLiteral("received")).toInt();
    r.lost = object.value(QStringLiteral("lost")).toInt();
    r.outOfOrder = object.value(QStringLiteral("outOfOrder")).toInt();
    r.hardwareTimestamps = object.value(QStringLiteral("hardwareTimestamps")).toBool();
    r.expectedSpacing = int64Of(object, "expectedSpacing");
    r.meanSpacing = int64Of(object, "meanSpacing");
    r.minSpacing = int64Of(object, "minSpacing");
    r.maxSpacing = int64Of(object, "maxSpacing");
    r.spacing999 = int64Of(object, "spacing999");
    r.spacingDeviation = int64Of(object, "spacingDeviation");
    return r;
}

/*!
    Returns the finding in \a object, as toJson() writes it.
*/
QTsnDiagnostics::Finding QTsnDiagnostics::findingFromJson(const QJsonObject &object) {
    Finding f;
    const QString severity = object.value(QStringLiteral("severity")).toString();
    f.severity = severity == QLatin1String("problem")   ? Problem
                 : severity == QLatin1String("warning") ? Warning
                                                        : Information;
    f.text = object.value(QStringLiteral("text")).toString();
    return f;
}
