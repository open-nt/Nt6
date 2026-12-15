// MIT License - see LICENSE
#include <QtTsn/qtsnconfiguration.h>

#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>

/*!
    \class QTsnConfiguration
    \brief The QTsnConfiguration class describes the TSN set-up of a network interface, and reads and writes it as JSON.
    \since 6.3

    A configuration says how an interface sorts traffic into traffic classes and when each class may
    send: the number of classes, the priority map from socket priorities to classes, the hardware
    queues of each class, the gate schedule, launch-time (\c etf) qdiscs for classes whose frames
    carry a launch time, credit-based shapers, and the streams it is planned for. QTsnInterface::apply()
    installs it; validate() lists what is wrong with it first.

    The JSON form is what a planning tool writes and a device loads at start-up. Times are integers
    of nanoseconds, or strings of them where they do not fit in a double, such as an absolute base time:

    \code
    {
        "interface": "eth0",
        "trafficClasses": 3,
        "priorityMap": [2, 2, 1, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2],
        "queues": [{"count": 1, "offset": 0}, {"count": 1, "offset": 1}, {"count": 2, "offset": 2}],
        "offload": "txtime-assist",
        "txTimeDelay": 200000,
        "schedule": {
            "baseTime": "1765750000000000000",
            "entries": [
                {"gates": "0x1", "interval": 100000},
                {"gates": "0x2", "interval": 300000},
                {"gates": "0x4", "interval": 600000}
            ]
        },
        "launchTime": [{"trafficClass": 0, "delta": 150000}],
        "streams": [{"name": "control", "destination": "239.0.0.1", "port": 7000, "priority": 3,
                     "period": 1000000, "maxFrameSize": 128}]
    }
    \endcode

    \c offload is \c software, \c txtime-assist or \c full. A shaper is an object of the \c shapers
    array with \c trafficClass, \c idleSlope, \c sendSlope, \c hiCredit, \c loCredit and \c offload;
    \c launchTime entries may also have \c deadline and \c offload. Frame preemption is an object,
    written only when it is set:

    \code
    "framePreemption": {"enabled": true, "verify": true, "verifyTime": 10,
                        "minimumFragmentSize": 60, "preemptibleClasses": [2]}
    \endcode

    Members that are left out keep their defaults.

    \section1 Frame preemption

    A large frame of a best-effort class that starts just before an express window holds the link
    until it is sent, which is why each window needs a guard band as long as a full-size frame
    (12.3 µs at 1 Gbit/s). With frame preemption (IEEE 802.1Qbu and 802.3br) the MAC interrupts a
    frame of a \e preemptible class to send an express frame, and sends the rest as another fragment
    after it, so a window only has to wait for the smallest fragment: about 1.2 µs at 1 Gbit/s.
    setFramePreemption() turns on the MAC merge layer and names the preemptible classes; the
    others are express. Both ends of the link must support it, which verification checks:

    \code
    QTsnConfiguration::FramePreemption preemption;
    preemption.enabled = true;
    preemption.preemptibleClasses = {2};          // best effort may be interrupted
    config.setFramePreemption(preemption);
    config.setOffload(QTsnConfiguration::FullOffload);
    \endcode

    Preemption is done by the MAC, so it needs full offload, and QTsnInterface::capabilities() to
    report QTsnInterface::FramePreemption. The hold and release commands of a schedule
    (QTsnSchedule::SetAndHold and QTsnSchedule::SetAndRelease) act on the preemptible frames.

    \section1 Offload and the i.MX 95

    With \c SoftwareScheduling the kernel opens and closes the gates; it is accurate to tens of
    microseconds and works on any multi-queue interface. \c TxTimeAssist has the kernel give each
    frame a launch time inside its window, for NICs such as the Intel i210 that send by launch time
    (with \c etf and \c offload on its queues). \c FullOffload hands the whole schedule to the NIC,
    for interfaces with a time-aware shaper in hardware: the Intel i225 and i226, and the NETC
    Ethernet controllers of the NXP i.MX 95, whose ENETC ports and switch implement IEEE 802.1Qbv and
    802.1Qav in hardware. With full offload the hardware runs on its own PTP clock, so ptp4l must
    keep that clock in step with the grandmaster.

    \differences
    This class is part of Nt only; Qt has no TSN support. The clock of a software schedule and of
    \c etf is always \c CLOCK_TAI.
    \enddifferences

    \sa QTsnInterface, QTsnSchedule, QTsnCreditShaper, QTsnStream
*/

/*!
    \enum QTsnConfiguration::Offload

    Who runs the gate schedule.

    \value SoftwareScheduling The kernel's taprio qdisc opens and closes the gates.
    \value TxTimeAssist The kernel sets a launch time on each frame, which the NIC sends by.
    \value FullOffload The NIC runs the schedule in hardware.
*/

/*!
    \class QTsnConfiguration::QueueRange
    \inmodule NtTsn
    \brief The hardware transmit queues of one traffic class: \c count queues from \c offset.
*/

/*!
    \class QTsnConfiguration::LaunchTime
    \inmodule NtTsn
    \brief An \c etf qdisc for the queues of a traffic class whose frames carry launch times.

    \c delta is how many nanoseconds before a frame's launch time the qdisc hands it to the driver.
    With \c deadlineMode the launch time is a deadline and the frame is sent at once; with
    \c offload the NIC sends at the launch time.
*/

/*!
    \class QTsnConfiguration::FramePreemption
    \inmodule NtTsn
    \brief Frame preemption (IEEE 802.1Qbu and 802.3br): the MAC merge layer and the preemptible traffic classes.
    \since 6.3

    \sa QTsnConfiguration::setFramePreemption(), QTsnInterface::preemptionStatus()
*/

/*!
    \variable QTsnConfiguration::FramePreemption::enabled
    Whether the MAC merge layer is on, so that frames of the preemptible classes can be preempted;
    \c false by default.
*/

/*!
    \variable QTsnConfiguration::FramePreemption::verify
    Whether the MAC checks that the link partner supports preemption before it preempts; \c true by
    default. Without verification the MAC preempts as soon as it is enabled.
*/

/*!
    \variable QTsnConfiguration::FramePreemption::verifyTime
    How long the MAC waits between verification attempts, in milliseconds, from 1 to 128; 10 by
    default.
*/

/*!
    \variable QTsnConfiguration::FramePreemption::minimumFragmentSize
    The smallest fragment the MAC sends before it preempts a frame, in bytes without the fragment's
    check sequence: 60, 124, 188 or 252; 60 by default. A link partner that cannot reassemble small
    fragments needs a larger one.
*/

/*!
    \variable QTsnConfiguration::FramePreemption::preemptibleClasses
    The traffic classes whose frames may be preempted; every other class is express.
*/

/*!
    \variable QTsnConfiguration::QueueRange::count
    The number of queues; 1 by default.
*/

/*!
    \variable QTsnConfiguration::QueueRange::offset
    The first queue, counted from 0.
*/

/*!
    \variable QTsnConfiguration::LaunchTime::trafficClass
    The traffic class whose queues get the \c etf qdisc.
*/

/*!
    \variable QTsnConfiguration::LaunchTime::delta
    How long before a frame's launch time the qdisc hands it to the driver, in nanoseconds.
*/

/*!
    \variable QTsnConfiguration::LaunchTime::deadlineMode
    Whether a launch time is a deadline, so that the frame is sent at once.
*/

/*!
    \variable QTsnConfiguration::LaunchTime::offload
    Whether the NIC sends the frame at its launch time, rather than the kernel.
*/

namespace {

constexpr qint64 LargestExactDouble = qint64(1) << 53;

QJsonValue timeValue(qint64 v) {
    if (v > -LargestExactDouble && v < LargestExactDouble)
        return QJsonValue(static_cast<double>(v));
    return QJsonValue(QString::number(v));
}

bool readTime(const QJsonValue &v, qint64 *out) {
    if (v.isUndefined())
        return true;
    if (v.isDouble()) {
        *out = static_cast<qint64>(v.toDouble());
        return true;
    }
    if (v.isString()) {
        bool ok = false;
        *out = v.toString().toLongLong(&ok);
        return ok;
    }
    return false;
}

bool readMask(const QJsonValue &v, quint32 *out) {
    if (v.isDouble()) {
        *out = static_cast<quint32>(v.toDouble());
        return true;
    }
    if (v.isString()) {
        bool ok = false;
        *out = v.toString().toUInt(&ok, 0);
        return ok;
    }
    return false;
}

const char *offloadName(QTsnConfiguration::Offload o) {
    switch (o) {
    case QTsnConfiguration::TxTimeAssist:
        return "txtime-assist";
    case QTsnConfiguration::FullOffload:
        return "full";
    case QTsnConfiguration::SoftwareScheduling:
        break;
    }
    return "software";
}

} // namespace

/*!
    Constructs a configuration with one traffic class on one queue, every priority mapped to it, no
    schedule and software scheduling.
*/
QTsnConfiguration::QTsnConfiguration() : m_priorityMap(16, 0), m_queues{QueueRange{1, 0}} {}

/*!
    Returns the configuration that \a json describes. If it cannot be read, returns a default
    configuration and stores why in \a errorString when it is not null.
*/
QTsnConfiguration QTsnConfiguration::fromJson(const QByteArray &json, QString *errorString) {
    auto fail = [errorString](const QString &message) {
        if (errorString)
            *errorString = message;
        return QTsnConfiguration();
    };
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parse);
    if (!doc.isObject())
        return fail(parse.error != QJsonParseError::NoError ? parse.errorString()
                                                            : QStringLiteral("the configuration is not an object"));
    const QJsonObject o = doc.object();
    QTsnConfiguration c;
    c.m_interface = o.value(QLatin1String("interface")).toString();
    c.m_trafficClasses = o.value(QLatin1String("trafficClasses")).toInt(1);
    if (o.contains(QLatin1String("priorityMap"))) {
        c.m_priorityMap.clear();
        for (const QJsonValue v : o.value(QLatin1String("priorityMap")).toArray())
            c.m_priorityMap.append(v.toInt(-1));
    }
    if (o.contains(QLatin1String("queues"))) {
        c.m_queues.clear();
        for (const QJsonValue v : o.value(QLatin1String("queues")).toArray()) {
            const QJsonObject q = v.toObject();
            c.m_queues.append(
                QueueRange{q.value(QLatin1String("count")).toInt(1), q.value(QLatin1String("offset")).toInt()});
        }
    }
    const QString offload = o.value(QLatin1String("offload")).toString(QStringLiteral("software"));
    if (offload == QLatin1String("software"))
        c.m_offload = SoftwareScheduling;
    else if (offload == QLatin1String("txtime-assist"))
        c.m_offload = TxTimeAssist;
    else if (offload == QLatin1String("full"))
        c.m_offload = FullOffload;
    else
        return fail(QStringLiteral("unknown offload \"%1\"").arg(offload));
    if (!readTime(o.value(QLatin1String("txTimeDelay")), &c.m_txTimeDelay))
        return fail(QStringLiteral("txTimeDelay is not a time"));

    const QJsonObject s = o.value(QLatin1String("schedule")).toObject();
    qint64 t = 0;
    if (!readTime(s.value(QLatin1String("baseTime")), &t))
        return fail(QStringLiteral("schedule.baseTime is not a time"));
    c.m_schedule.setBaseTime(t);
    t = 0;
    if (!readTime(s.value(QLatin1String("cycleTime")), &t))
        return fail(QStringLiteral("schedule.cycleTime is not a time"));
    c.m_schedule.setCycleTime(t);
    t = 0;
    if (!readTime(s.value(QLatin1String("cycleTimeExtension")), &t))
        return fail(QStringLiteral("schedule.cycleTimeExtension is not a time"));
    c.m_schedule.setCycleTimeExtension(t);
    for (const QJsonValue v : s.value(QLatin1String("entries")).toArray()) {
        const QJsonObject e = v.toObject();
        QTsnSchedule::Entry entry;
        if (!readMask(e.value(QLatin1String("gates")), &entry.gateMask))
            return fail(QStringLiteral("a schedule entry has no gate mask"));
        if (!readTime(e.value(QLatin1String("interval")), &entry.interval))
            return fail(QStringLiteral("a schedule entry's interval is not a time"));
        const QString command = e.value(QLatin1String("command")).toString(QStringLiteral("set"));
        if (command == QLatin1String("set"))
            entry.command = QTsnSchedule::SetGates;
        else if (command == QLatin1String("hold"))
            entry.command = QTsnSchedule::SetAndHold;
        else if (command == QLatin1String("release"))
            entry.command = QTsnSchedule::SetAndRelease;
        else
            return fail(QStringLiteral("unknown schedule command \"%1\"").arg(command));
        c.m_schedule.setEntries(c.m_schedule.entries() << entry);
    }

    for (const QJsonValue v : o.value(QLatin1String("launchTime")).toArray()) {
        const QJsonObject l = v.toObject();
        LaunchTime launch;
        launch.trafficClass = l.value(QLatin1String("trafficClass")).toInt(-1);
        if (!readTime(l.value(QLatin1String("delta")), &launch.delta))
            return fail(QStringLiteral("launchTime.delta is not a time"));
        launch.deadlineMode = l.value(QLatin1String("deadline")).toBool();
        launch.offload = l.value(QLatin1String("offload")).toBool();
        c.m_launchTimes.append(launch);
    }
    for (const QJsonValue v : o.value(QLatin1String("shapers")).toArray()) {
        const QJsonObject sh = v.toObject();
        QTsnCreditShaper shaper(static_cast<qint64>(sh.value(QLatin1String("idleSlope")).toDouble()),
                                static_cast<qint64>(sh.value(QLatin1String("sendSlope")).toDouble()),
                                static_cast<qint64>(sh.value(QLatin1String("hiCredit")).toDouble()),
                                static_cast<qint64>(sh.value(QLatin1String("loCredit")).toDouble()));
        shaper.setOffloaded(sh.value(QLatin1String("offload")).toBool());
        c.m_shapers.insert(sh.value(QLatin1String("trafficClass")).toInt(-1), shaper);
    }
    for (const QJsonValue v : o.value(QLatin1String("streams")).toArray()) {
        const QJsonObject st = v.toObject();
        QTsnStream stream;
        stream.setName(st.value(QLatin1String("name")).toString());
        stream.setRole(st.value(QLatin1String("role")).toString() == QLatin1String("listener") ? QTsnStream::Listener
                                                                                               : QTsnStream::Talker);
        stream.setDestination(QHostAddress(st.value(QLatin1String("destination")).toString()));
        stream.setPort(static_cast<quint16>(st.value(QLatin1String("port")).toInt()));
        stream.setVlanId(st.value(QLatin1String("vlan")).toInt(-1));
        stream.setPriority(st.value(QLatin1String("priority")).toInt());
        qint64 period = 0;
        qint64 latency = 0;
        if (!readTime(st.value(QLatin1String("period")), &period) ||
            !readTime(st.value(QLatin1String("maxLatency")), &latency))
            return fail(QStringLiteral("a stream's period or latency is not a time"));
        stream.setPeriod(period);
        stream.setMaxLatency(latency);
        stream.setMaxFrameSize(st.value(QLatin1String("maxFrameSize")).toInt());
        stream.setFramesPerPeriod(st.value(QLatin1String("framesPerPeriod")).toInt(1));
        c.m_streams.append(stream);
    }
    if (o.contains(QLatin1String("framePreemption"))) {
        const QJsonObject fp = o.value(QLatin1String("framePreemption")).toObject();
        c.m_preemption.enabled = fp.value(QLatin1String("enabled")).toBool();
        c.m_preemption.verify = fp.value(QLatin1String("verify")).toBool(true);
        c.m_preemption.verifyTime = fp.value(QLatin1String("verifyTime")).toInt(10);
        c.m_preemption.minimumFragmentSize = fp.value(QLatin1String("minimumFragmentSize")).toInt(60);
        for (const QJsonValue v : fp.value(QLatin1String("preemptibleClasses")).toArray())
            c.m_preemption.preemptibleClasses.append(v.toInt(-1));
    }
    if (errorString)
        errorString->clear();
    return c;
}

/*!
    Returns the configuration as an indented JSON document that fromJson() reads back.
*/
QByteArray QTsnConfiguration::toJson() const {
    QJsonObject o;
    o.insert(QLatin1String("interface"), m_interface);
    o.insert(QLatin1String("trafficClasses"), m_trafficClasses);
    QJsonArray map;
    for (int tc : m_priorityMap)
        map.append(tc);
    o.insert(QLatin1String("priorityMap"), map);
    QJsonArray queues;
    for (const QueueRange &q : m_queues)
        queues.append(QJsonObject{{QLatin1String("count"), q.count}, {QLatin1String("offset"), q.offset}});
    o.insert(QLatin1String("queues"), queues);
    o.insert(QLatin1String("offload"), QLatin1String(offloadName(m_offload)));
    if (m_txTimeDelay)
        o.insert(QLatin1String("txTimeDelay"), timeValue(m_txTimeDelay));
    if (!m_schedule.isEmpty() || m_schedule.baseTime() || m_schedule.cycleTime()) {
        QJsonObject s;
        s.insert(QLatin1String("baseTime"), timeValue(m_schedule.baseTime()));
        if (m_schedule.cycleTime())
            s.insert(QLatin1String("cycleTime"), timeValue(m_schedule.cycleTime()));
        if (m_schedule.cycleTimeExtension())
            s.insert(QLatin1String("cycleTimeExtension"), timeValue(m_schedule.cycleTimeExtension()));
        QJsonArray entries;
        for (const QTsnSchedule::Entry &e : m_schedule.entries()) {
            static const char *const commands[] = {"set", "hold", "release"};
            entries.append(QJsonObject{{QLatin1String("command"), QLatin1String(commands[static_cast<int>(e.command)])},
                                       {QLatin1String("gates"), QStringLiteral("0x%1").arg(e.gateMask, 0, 16)},
                                       {QLatin1String("interval"), timeValue(e.interval)}});
        }
        s.insert(QLatin1String("entries"), entries);
        o.insert(QLatin1String("schedule"), s);
    }
    if (!m_launchTimes.isEmpty()) {
        QJsonArray launch;
        for (const LaunchTime &l : m_launchTimes)
            launch.append(QJsonObject{{QLatin1String("trafficClass"), l.trafficClass},
                                      {QLatin1String("delta"), timeValue(l.delta)},
                                      {QLatin1String("deadline"), l.deadlineMode},
                                      {QLatin1String("offload"), l.offload}});
        o.insert(QLatin1String("launchTime"), launch);
    }
    if (!m_shapers.isEmpty()) {
        QJsonArray shapers;
        for (auto it = m_shapers.cbegin(); it != m_shapers.cend(); ++it)
            shapers.append(QJsonObject{{QLatin1String("trafficClass"), it.key()},
                                       {QLatin1String("idleSlope"), static_cast<double>(it.value().idleSlope())},
                                       {QLatin1String("sendSlope"), static_cast<double>(it.value().sendSlope())},
                                       {QLatin1String("hiCredit"), static_cast<double>(it.value().hiCredit())},
                                       {QLatin1String("loCredit"), static_cast<double>(it.value().loCredit())},
                                       {QLatin1String("offload"), it.value().isOffloaded()}});
        o.insert(QLatin1String("shapers"), shapers);
    }
    if (!m_streams.isEmpty()) {
        QJsonArray streams;
        for (const QTsnStream &s : m_streams) {
            QJsonObject st{{QLatin1String("name"), s.name()},
                           {QLatin1String("role"),
                            s.role() == QTsnStream::Listener ? QLatin1String("listener") : QLatin1String("talker")},
                           {QLatin1String("destination"), s.destination().toString()},
                           {QLatin1String("port"), s.port()},
                           {QLatin1String("priority"), s.priority()},
                           {QLatin1String("period"), timeValue(s.period())},
                           {QLatin1String("maxFrameSize"), s.maxFrameSize()},
                           {QLatin1String("framesPerPeriod"), s.framesPerPeriod()}};
            if (s.vlanId() != -1)
                st.insert(QLatin1String("vlan"), s.vlanId());
            if (s.maxLatency())
                st.insert(QLatin1String("maxLatency"), timeValue(s.maxLatency()));
            streams.append(st);
        }
        o.insert(QLatin1String("streams"), streams);
    }
    if (m_preemption != FramePreemption()) {
        QJsonArray classes;
        for (int tc : m_preemption.preemptibleClasses)
            classes.append(tc);
        o.insert(QLatin1String("framePreemption"),
                 QJsonObject{{QLatin1String("enabled"), m_preemption.enabled},
                             {QLatin1String("verify"), m_preemption.verify},
                             {QLatin1String("verifyTime"), m_preemption.verifyTime},
                             {QLatin1String("minimumFragmentSize"), m_preemption.minimumFragmentSize},
                             {QLatin1String("preemptibleClasses"), classes}});
    }
    return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

/*!
    Returns the name of the network interface, such as \c eth0.
*/
QString QTsnConfiguration::interfaceName() const { return m_interface; }

/*!
    Sets the name of the network interface to \a name.
*/
void QTsnConfiguration::setInterfaceName(const QString &name) { m_interface = name; }

/*!
    Returns the number of traffic classes, 1 to 16.
*/
int QTsnConfiguration::trafficClassCount() const { return m_trafficClasses; }

/*!
    Sets the number of traffic classes to \a count.
*/
void QTsnConfiguration::setTrafficClassCount(int count) { m_trafficClasses = count; }

/*!
    Returns the priority map: entry \e p is the traffic class of socket priority \e p, for the 16 priorities.
*/
QList<int> QTsnConfiguration::priorityMap() const { return m_priorityMap; }

/*!
    Sets the priority map to \a map, which must have 16 entries.
*/
void QTsnConfiguration::setPriorityMap(const QList<int> &map) { m_priorityMap = map; }

/*!
    Returns the traffic class that the priority map gives socket priority \a priority, or -1 if
    \a priority is out of range.
*/
int QTsnConfiguration::trafficClassForPriority(int priority) const {
    return priority >= 0 && priority < m_priorityMap.size() ? m_priorityMap.at(priority) : -1;
}

/*!
    Returns the transmit queues of each traffic class, one range for each class in order.
*/
QList<QTsnConfiguration::QueueRange> QTsnConfiguration::queues() const { return m_queues; }

/*!
    Sets the transmit queues of the traffic classes to \a queues.
*/
void QTsnConfiguration::setQueues(const QList<QueueRange> &queues) { m_queues = queues; }

/*!
    Returns who runs the schedule. The default is \c SoftwareScheduling.
*/
QTsnConfiguration::Offload QTsnConfiguration::offload() const { return m_offload; }

/*!
    Sets who runs the schedule to \a offload.
*/
void QTsnConfiguration::setOffload(Offload offload) { m_offload = offload; }

/*!
    Returns how long before its window a frame is handed to the NIC with \c TxTimeAssist, in nanoseconds.
*/
qint64 QTsnConfiguration::txTimeDelay() const { return m_txTimeDelay; }

/*!
    Sets the transmit-time delay of \c TxTimeAssist to \a nanoseconds.
*/
void QTsnConfiguration::setTxTimeDelay(qint64 nanoseconds) { m_txTimeDelay = nanoseconds; }

/*!
    Returns the gate schedule; an empty schedule installs \c mqprio, which sorts traffic into classes
    without gates.
*/
QTsnSchedule QTsnConfiguration::schedule() const { return m_schedule; }

/*!
    Sets the gate schedule to \a schedule.
*/
void QTsnConfiguration::setSchedule(const QTsnSchedule &schedule) { m_schedule = schedule; }

/*!
    Returns the launch-time qdiscs.
*/
QList<QTsnConfiguration::LaunchTime> QTsnConfiguration::launchTimes() const { return m_launchTimes; }

/*!
    Sets the launch-time qdiscs to \a launchTimes.
*/
void QTsnConfiguration::setLaunchTimes(const QList<LaunchTime> &launchTimes) { m_launchTimes = launchTimes; }

/*!
    Returns the credit-based shapers, by traffic class.
*/
QMap<int, QTsnCreditShaper> QTsnConfiguration::creditShapers() const { return m_shapers; }

/*!
    Shapes \a trafficClass with \a shaper, in place of any shaper it had.
*/
void QTsnConfiguration::setCreditShaper(int trafficClass, const QTsnCreditShaper &shaper) {
    m_shapers.insert(trafficClass, shaper);
}

/*!
    Removes the shaper of \a trafficClass.
*/
void QTsnConfiguration::removeCreditShaper(int trafficClass) { m_shapers.remove(trafficClass); }

/*!
    Returns the streams the configuration is planned for.
*/
QList<QTsnStream> QTsnConfiguration::streams() const { return m_streams; }

/*!
    Sets the streams the configuration is planned for to \a streams.
*/
void QTsnConfiguration::setStreams(const QList<QTsnStream> &streams) { m_streams = streams; }

/*!
    \since 6.3
    Returns the frame preemption of the interface: off, with no preemptible class, by default.

    \sa setFramePreemption(), isPreemptible()
*/
QTsnConfiguration::FramePreemption QTsnConfiguration::framePreemption() const { return m_preemption; }

/*!
    \since 6.3
    Sets the frame preemption of the interface to \a preemption.

    \sa {Frame preemption}
*/
void QTsnConfiguration::setFramePreemption(const FramePreemption &preemption) { m_preemption = preemption; }

/*!
    \since 6.3
    Returns \c true if frame preemption is on and the frames of \a trafficClass may be preempted;
    otherwise the class is express and returns \c false.
*/
bool QTsnConfiguration::isPreemptible(int trafficClass) const {
    return m_preemption.enabled && m_preemption.preemptibleClasses.contains(trafficClass);
}

/*!
    Returns a list of what is wrong with the configuration, one problem a line, or an empty list.
    It checks the classes, priority map and queues against each other, the schedule, the gate masks,
    the launch times and shapers, and that each stream's class has its gate open long enough in each
    cycle on a gigabit link.
*/
QStringList QTsnConfiguration::validate() const {
    QStringList problems;
    if (m_interface.isEmpty())
        problems << QStringLiteral("no interface");
    if (m_trafficClasses < 1 || m_trafficClasses > 16)
        problems << QStringLiteral("%1 traffic classes; there must be 1 to 16").arg(m_trafficClasses);
    if (m_priorityMap.size() != 16)
        problems << QStringLiteral("the priority map has %1 entries, not 16").arg(m_priorityMap.size());
    for (qsizetype p = 0; p < m_priorityMap.size(); ++p) {
        if (m_priorityMap.at(p) < 0 || m_priorityMap.at(p) >= m_trafficClasses)
            problems << QStringLiteral("priority %1 maps to traffic class %2, which does not exist")
                            .arg(p)
                            .arg(m_priorityMap.at(p));
    }
    if (m_queues.size() != m_trafficClasses)
        problems << QStringLiteral("%1 queue ranges for %2 traffic classes").arg(m_queues.size()).arg(m_trafficClasses);
    int expected = 0;
    for (qsizetype i = 0; i < m_queues.size(); ++i) {
        const QueueRange &q = m_queues.at(i);
        if (q.count < 1 || q.offset != expected)
            problems << QStringLiteral("the queues of traffic class %1 must follow on from the class before").arg(i);
        expected = q.offset + q.count;
    }
    if (m_offload == TxTimeAssist && m_txTimeDelay <= 0)
        problems << QStringLiteral("txtime-assist needs a transmit-time delay");
    if (!m_schedule.isEmpty()) {
        if (!m_schedule.isValid())
            problems << QStringLiteral("the schedule is not valid");
        const quint32 classes = m_trafficClasses >= 32 ? 0xffffffffU : (1U << m_trafficClasses) - 1;
        for (const QTsnSchedule::Entry &e : m_schedule.entries()) {
            if (e.gateMask & ~classes)
                problems << QStringLiteral("gate mask 0x%1 opens a traffic class that does not exist")
                                .arg(e.gateMask, 0, 16);
        }
    } else if (m_offload == TxTimeAssist) {
        problems << QStringLiteral("txtime-assist needs a schedule");
    }
    for (const LaunchTime &l : m_launchTimes) {
        if (l.trafficClass < 0 || l.trafficClass >= m_trafficClasses)
            problems << QStringLiteral("a launch time is set for traffic class %1, which does not exist")
                            .arg(l.trafficClass);
        if (l.delta < 0 || l.delta > 0x7fffffff)
            problems << QStringLiteral("the launch-time delta of traffic class %1 is out of range").arg(l.trafficClass);
        if (m_shapers.contains(l.trafficClass))
            problems << QStringLiteral("traffic class %1 has both a launch time and a shaper").arg(l.trafficClass);
    }
    for (auto it = m_shapers.cbegin(); it != m_shapers.cend(); ++it) {
        if (it.key() < 0 || it.key() >= m_trafficClasses)
            problems << QStringLiteral("a shaper is set for traffic class %1, which does not exist").arg(it.key());
        if (!it.value().isValid())
            problems << QStringLiteral("the shaper of traffic class %1 is not valid").arg(it.key());
    }
    const FramePreemption &fp = m_preemption;
    for (int tc : fp.preemptibleClasses) {
        if (tc < 0 || tc >= m_trafficClasses)
            problems << QStringLiteral("traffic class %1 is preemptible, but it does not exist").arg(tc);
    }
    if (fp.enabled) {
        if (fp.verifyTime < 1 || fp.verifyTime > 128)
            problems << QStringLiteral("the preemption verify time is %1 ms; it must be 1 to 128").arg(fp.verifyTime);
        if (fp.minimumFragmentSize != 60 && fp.minimumFragmentSize != 124 && fp.minimumFragmentSize != 188 &&
            fp.minimumFragmentSize != 252)
            problems << QStringLiteral("the minimum fragment size is %1 bytes; it must be 60, 124, 188 or 252")
                            .arg(fp.minimumFragmentSize);
        int preemptible = 0;
        for (int tc = 0; tc < m_trafficClasses; ++tc)
            preemptible += fp.preemptibleClasses.contains(tc) ? 1 : 0;
        if (preemptible == 0)
            problems << QStringLiteral("frame preemption is on, but no traffic class is preemptible");
        else if (preemptible == m_trafficClasses)
            problems << QStringLiteral("every traffic class is preemptible; at least one must be express");
        if (m_offload != FullOffload)
            problems << QStringLiteral("frame preemption needs full offload: the MAC preempts frames, not the kernel");
    }
    for (const QTsnStream &s : m_streams) {
        if (!s.isValid()) {
            problems << QStringLiteral("stream \"%1\" is not valid").arg(s.name());
            continue;
        }
        const int tc = trafficClassForPriority(s.priority());
        if (tc < 0 || m_schedule.isEmpty())
            continue;
        const qint64 cycle = m_schedule.effectiveCycleTime();
        if (cycle <= 0)
            continue;
        const qint64 open = m_schedule.gateOpenTime(tc);
        // The frames of all periods that fall in one cycle must fit in the class's windows.
        const qint64 periods = (cycle + s.period() - 1) / s.period();
        if (open < s.transmissionTime(1000) * periods)
            problems << QStringLiteral(
                            "stream \"%1\" needs %2 ns of traffic class %3 each cycle at 1 Gbit/s; it has %4 ns")
                            .arg(s.name())
                            .arg(s.transmissionTime(1000) * periods)
                            .arg(tc)
                            .arg(open);
    }
    return problems;
}

/*!
    Returns \c true if validate() finds nothing wrong.
*/
bool QTsnConfiguration::isValid() const { return validate().isEmpty(); }

bool operator==(const QTsnConfiguration &a, const QTsnConfiguration &b) noexcept {
    return a.m_interface == b.m_interface && a.m_trafficClasses == b.m_trafficClasses &&
           a.m_priorityMap == b.m_priorityMap && a.m_queues == b.m_queues && a.m_offload == b.m_offload &&
           a.m_txTimeDelay == b.m_txTimeDelay && a.m_schedule == b.m_schedule && a.m_launchTimes == b.m_launchTimes &&
           a.m_shapers == b.m_shapers && a.m_streams == b.m_streams && a.m_preemption == b.m_preemption;
}
