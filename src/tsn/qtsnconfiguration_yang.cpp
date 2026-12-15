// MIT License - see LICENSE
//
// QTsnConfiguration in the JSON encoding of YANG (RFC 7951), with the IEEE 802.1Q modules for a bridge port: the
// traffic class table of ieee802-dot1q-bridge, the gate parameters of ieee802-dot1q-sched-bridge (802.1Qbv) and the
// frame preemption status table of ieee802-dot1q-preemption-bridge (802.1Qbu), as published with 802.1Qcw-2023.
#include <QtTsn/qtsnconfiguration.h>

#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>

#include <algorithm>
#include <numeric>

namespace {

constexpr qint64 NanosecondsPerSecond = 1000000000;
constexpr int YangPriorities = 8; // 802.1Q priorities and traffic classes are 0 to 7
constexpr quint32 Uint32Max = 0xffffffffU;

const QLatin1String InterfacesKey("ietf-interfaces:interfaces");
const QLatin1String BridgePortKey("ieee802-dot1q-bridge:bridge-port");
const QLatin1String GateParametersKey("ieee802-dot1q-sched-bridge:gate-parameter-table");
const QLatin1String PreemptionKey("ieee802-dot1q-preemption-bridge:frame-preemption-parameters");
const QLatin1String StrictPriority("ieee802-dot1q-types:strict-priority");
const QLatin1String CreditBasedShaper("ieee802-dot1q-types:credit-based-shaper");

const char *const Operations[] = {"ieee802-dot1q-sched:set-gate-states", "ieee802-dot1q-sched:set-and-hold-mac",
                                  "ieee802-dot1q-sched:set-and-release-mac"};

QString priorityKey(int priority) { return QStringLiteral("priority%1").arg(priority); }

// Reads a YANG unsigned integer: a number, or a string for the 64-bit types (RFC 7951, 6.1).
bool readUnsigned(const QJsonValue &v, quint64 max, quint64 *out) {
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (d < 0 || d > static_cast<double>(max) || d != static_cast<double>(static_cast<quint64>(d)))
            return false;
        *out = static_cast<quint64>(d);
        return true;
    }
    if (v.isString()) {
        bool ok = false;
        *out = v.toString().toULongLong(&ok);
        return ok && *out <= max;
    }
    return false;
}

// An identityref may be written with or without its module's name (RFC 7951, 6.8).
QString identityName(const QString &value) { return value.mid(value.indexOf(QLatin1Char(':')) + 1); }

// A member of a node from the same module may be written without its module's name, and one augmented from another
// module with it.
QJsonValue member(const QJsonObject &o, const QLatin1String &qualified) {
    QJsonValue v = o.value(qualified);
    if (!v.isUndefined())
        return v;
    const QString name(qualified);
    return o.value(name.mid(name.indexOf(QLatin1Char(':')) + 1));
}

} // namespace

/*!
    Returns the configuration as YANG instance data in JSON (RFC 7951), for a TSN bridge configured
    over NETCONF or RESTCONF: an \c ietf-interfaces interface named interfaceName() with its
    \c ieee802-dot1q-bridge bridge port, holding

    \list
    \li the traffic class of each of the priorities 0 to 7 and the number of traffic classes
        (\c traffic-class-table);
    \li the transmission selection algorithm of each class: \c credit-based-shaper for a class
        with a credit-based shaper, \c strict-priority for the others;
    \li the schedule as \c ieee802-dot1q-sched-bridge gate parameters, with the largest frame of
        each class (\c queue-max-sdu-table);
    \li which priorities are preemptible, as the \c ieee802-dot1q-preemption-bridge frame
        preemption status table, when any class is.
    \endlist

    The modules have no place for the rest: the queues, the offload, launch times, the slopes of
    the shapers, the MAC merge settings of frame preemption, streams and stream filters. A bridge
    port has at most eight traffic classes, and its gate states are eight bits. A cycle time that
    cannot be written as a fraction of 32-bit numbers of seconds is left out.

    \sa fromYang(), toJson()
*/
QByteArray QTsnConfiguration::toYang() const {
    QJsonObject port;

    QJsonObject table;
    table.insert(QLatin1String("number-of-traffic-classes"), qBound(1, m_trafficClasses, YangPriorities));
    for (int p = 0; p < YangPriorities; ++p)
        table.insert(priorityKey(p), qBound(0, trafficClassForPriority(p), YangPriorities - 1));
    port.insert(QLatin1String("traffic-class"), QJsonObject{{QLatin1String("traffic-class-table"), table}});

    QJsonArray algorithms;
    for (int tc = 0; tc < qMin(m_trafficClasses, YangPriorities); ++tc)
        algorithms.append(QJsonObject{{QLatin1String("traffic-class"), tc},
                                      {QLatin1String("transmission-selection-algorithm"),
                                       m_shapers.contains(tc) ? CreditBasedShaper : StrictPriority}});
    port.insert(QLatin1String("transmission-selection-algorithm-table"),
                QJsonObject{{QLatin1String("transmission-selection-algorithm-map"), algorithms}});

    QJsonObject gates;
    const quint32 allClasses = (1U << qBound(1, m_trafficClasses, YangPriorities)) - 1;
    gates.insert(QLatin1String("gate-enabled"), !m_schedule.isEmpty());
    gates.insert(QLatin1String("admin-gate-states"), static_cast<int>(allClasses));
    if (!m_maxSdu.isEmpty()) {
        QJsonArray sdu;
        for (int tc = 0; tc < qMin(static_cast<int>(m_maxSdu.size()), YangPriorities); ++tc)
            sdu.append(QJsonObject{{QLatin1String("traffic-class"), tc},
                                   {QLatin1String("queue-max-sdu"), qMax(0, m_maxSdu.at(tc))}});
        gates.insert(QLatin1String("queue-max-sdu-table"), sdu);
    }
    if (!m_schedule.isEmpty()) {
        QJsonArray entries;
        int index = 0;
        for (const QTsnSchedule::Entry &e : m_schedule.entries())
            entries.append(QJsonObject{
                {QLatin1String("index"), index++},
                {QLatin1String("operation-name"), QLatin1String(Operations[static_cast<int>(e.command)])},
                {QLatin1String("time-interval-value"), static_cast<double>(qBound<qint64>(0, e.interval, Uint32Max))},
                {QLatin1String("gate-states-value"), static_cast<int>(e.gateMask & 0xffU)}});
        gates.insert(QLatin1String("admin-control-list"), QJsonObject{{QLatin1String("gate-control-entry"), entries}});
        const qint64 cycle = m_schedule.effectiveCycleTime();
        const qint64 divisor = std::gcd(cycle, NanosecondsPerSecond);
        const qint64 numerator = cycle / divisor;
        const qint64 denominator = NanosecondsPerSecond / divisor;
        if (cycle > 0 && numerator <= Uint32Max)
            gates.insert(QLatin1String("admin-cycle-time"),
                         QJsonObject{{QLatin1String("numerator"), static_cast<double>(numerator)},
                                     {QLatin1String("denominator"), static_cast<double>(denominator)}});
        gates.insert(QLatin1String("admin-cycle-time-extension"),
                     static_cast<double>(qBound<qint64>(0, m_schedule.cycleTimeExtension(), Uint32Max)));
        const qint64 base = qMax<qint64>(0, m_schedule.baseTime());
        gates.insert(QLatin1String("admin-base-time"),
                     QJsonObject{{QLatin1String("seconds"), QString::number(base / NanosecondsPerSecond)},
                                 {QLatin1String("nanoseconds"), static_cast<double>(base % NanosecondsPerSecond)}});
        gates.insert(QLatin1String("config-change"), true);
    }
    port.insert(GateParametersKey, gates);

    if (m_preemption.preemptibleClasses) {
        QJsonObject status;
        for (int p = 0; p < YangPriorities; ++p)
            status.insert(priorityKey(p),
                          QLatin1String(isPreemptible(trafficClassForPriority(p)) ? "preemptable" : "express"));
        port.insert(PreemptionKey, QJsonObject{{QLatin1String("frame-preemption-status-table"), status}});
    }

    QJsonObject interface{{QLatin1String("name"), m_interface},
                          {QLatin1String("type"), QLatin1String("iana-if-type:ethernetCsmacd")},
                          {BridgePortKey, port}};
    QJsonObject interfaces{{QLatin1String("interface"), QJsonArray{interface}}};
    return QJsonDocument(QJsonObject{{InterfacesKey, interfaces}}).toJson(QJsonDocument::Indented);
}

/*!
    Returns the configuration of the interface \a interfaceName, or of the first interface if it is
    empty, in the YANG instance data \a json, as toYang() writes it and a TSN bridge reports it.
    Each traffic class gets a queue of its own, priorities 8 to 15 take the class of the priority 8
    below, and a class with \c credit-based-shaper as its algorithm gets a shaper with no slopes, to
    be filled in. A class is preemptible when its priorities are. If the data cannot be read, returns
    a default configuration and stores why in \a errorString when it is not null.

    \sa toYang(), fromJson()
*/
QTsnConfiguration QTsnConfiguration::fromYang(const QByteArray &json, const QString &interfaceName,
                                              QString *errorString) {
    auto fail = [errorString](const QString &message) {
        if (errorString)
            *errorString = message;
        return QTsnConfiguration();
    };
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parse);
    if (!doc.isObject())
        return fail(parse.error != QJsonParseError::NoError ? parse.errorString()
                                                            : QStringLiteral("the YANG data is not an object"));
    const QJsonArray list = doc.object().value(InterfacesKey).toObject().value(QLatin1String("interface")).toArray();
    QJsonObject interface;
    for (const QJsonValue v : list) {
        const QJsonObject candidate = v.toObject();
        if (interfaceName.isEmpty() || candidate.value(QLatin1String("name")).toString() == interfaceName) {
            interface = candidate;
            break;
        }
    }
    if (interface.isEmpty())
        return fail(interfaceName.isEmpty() ? QStringLiteral("the YANG data has no interface")
                                            : QStringLiteral("the YANG data has no interface %1").arg(interfaceName));
    const QJsonObject port = interface.value(BridgePortKey).toObject();

    QTsnConfiguration c;
    c.setInterfaceName(interface.value(QLatin1String("name")).toString());

    const QJsonObject table = member(port, QLatin1String("ieee802-dot1q-bridge:traffic-class"))
                                  .toObject()
                                  .value(QLatin1String("traffic-class-table"))
                                  .toObject();
    quint64 classes = 1;
    if (table.contains(QLatin1String("number-of-traffic-classes")) &&
        (!readUnsigned(table.value(QLatin1String("number-of-traffic-classes")), YangPriorities, &classes) || !classes))
        return fail(QStringLiteral("number-of-traffic-classes is not 1 to 8"));
    c.setTrafficClassCount(static_cast<int>(classes));
    QList<int> map(16, 0);
    for (int p = 0; p < YangPriorities; ++p) {
        quint64 tc = 0;
        if (table.contains(priorityKey(p)) && (!readUnsigned(table.value(priorityKey(p)), classes - 1, &tc)))
            return fail(QStringLiteral("%1 is not a traffic class").arg(priorityKey(p)));
        map[p] = map[p + YangPriorities] = static_cast<int>(tc);
    }
    c.setPriorityMap(map);
    QList<QueueRange> queues;
    for (int tc = 0; tc < static_cast<int>(classes); ++tc)
        queues.append(QueueRange{1, tc});
    c.setQueues(queues);

    const QJsonArray algorithms =
        member(port, QLatin1String("ieee802-dot1q-bridge:transmission-selection-algorithm-table"))
            .toObject()
            .value(QLatin1String("transmission-selection-algorithm-map"))
            .toArray();
    for (const QJsonValue v : algorithms) {
        const QJsonObject a = v.toObject();
        quint64 tc = 0;
        if (!readUnsigned(a.value(QLatin1String("traffic-class")), classes - 1, &tc))
            return fail(QStringLiteral("a transmission selection algorithm is for no traffic class"));
        if (identityName(a.value(QLatin1String("transmission-selection-algorithm")).toString()) ==
            QLatin1String("credit-based-shaper"))
            c.setCreditShaper(static_cast<int>(tc), QTsnCreditShaper());
    }

    const QJsonObject gates = port.value(GateParametersKey).toObject();
    QList<int> maxSdu;
    for (const QJsonValue v : gates.value(QLatin1String("queue-max-sdu-table")).toArray()) {
        const QJsonObject e = v.toObject();
        quint64 tc = 0;
        quint64 bytes = 0;
        if (!readUnsigned(e.value(QLatin1String("traffic-class")), classes - 1, &tc) ||
            !readUnsigned(e.value(QLatin1String("queue-max-sdu")), 0x7fffffff, &bytes))
            return fail(QStringLiteral("a queue-max-sdu-table entry is not valid"));
        if (maxSdu.size() <= static_cast<qsizetype>(tc))
            maxSdu.resize(static_cast<qsizetype>(tc) + 1);
        maxSdu[static_cast<qsizetype>(tc)] = static_cast<int>(bytes);
    }
    if (std::any_of(maxSdu.cbegin(), maxSdu.cend(), [](int b) { return b > 0; }))
        c.setMaxSdu(maxSdu);

    if (gates.value(QLatin1String("gate-enabled")).toBool()) {
        QTsnSchedule schedule;
        const QJsonArray entries = gates.value(QLatin1String("admin-control-list"))
                                       .toObject()
                                       .value(QLatin1String("gate-control-entry"))
                                       .toArray();
        QMap<quint64, QTsnSchedule::Entry> ordered;
        for (const QJsonValue v : entries) {
            const QJsonObject e = v.toObject();
            quint64 index = 0;
            quint64 interval = 0;
            quint64 states = 0;
            if (!readUnsigned(e.value(QLatin1String("index")), Uint32Max, &index) ||
                !readUnsigned(e.value(QLatin1String("time-interval-value")), Uint32Max, &interval) ||
                !readUnsigned(e.value(QLatin1String("gate-states-value")), 0xff, &states))
                return fail(QStringLiteral("a gate-control-entry is not valid"));
            const QString operation = identityName(e.value(QLatin1String("operation-name")).toString());
            QTsnSchedule::Entry entry;
            if (operation == QLatin1String("set-and-hold-mac"))
                entry.command = QTsnSchedule::SetAndHold;
            else if (operation == QLatin1String("set-and-release-mac"))
                entry.command = QTsnSchedule::SetAndRelease;
            else if (operation != QLatin1String("set-gate-states"))
                return fail(QStringLiteral("unknown gate operation %1").arg(operation));
            entry.gateMask = static_cast<quint32>(states);
            entry.interval = static_cast<qint64>(interval);
            ordered.insert(index, entry);
        }
        schedule.setEntries(ordered.values());
        const QJsonObject cycle = gates.value(QLatin1String("admin-cycle-time")).toObject();
        if (!cycle.isEmpty()) {
            quint64 numerator = 0;
            quint64 denominator = 0;
            if (!readUnsigned(cycle.value(QLatin1String("numerator")), Uint32Max, &numerator) ||
                !readUnsigned(cycle.value(QLatin1String("denominator")), Uint32Max, &denominator) || !denominator ||
                (numerator * static_cast<quint64>(NanosecondsPerSecond)) % denominator)
                return fail(QStringLiteral("admin-cycle-time is not a whole number of nanoseconds"));
            schedule.setCycleTime(
                static_cast<qint64>(numerator * static_cast<quint64>(NanosecondsPerSecond) / denominator));
        }
        quint64 extension = 0;
        if (gates.contains(QLatin1String("admin-cycle-time-extension")) &&
            !readUnsigned(gates.value(QLatin1String("admin-cycle-time-extension")), Uint32Max, &extension))
            return fail(QStringLiteral("admin-cycle-time-extension is not valid"));
        schedule.setCycleTimeExtension(static_cast<qint64>(extension));
        const QJsonObject base = gates.value(QLatin1String("admin-base-time")).toObject();
        quint64 seconds = 0;
        quint64 nanoseconds = 0;
        if (!base.isEmpty() &&
            (!readUnsigned(base.value(QLatin1String("seconds")), 9223372035ULL, &seconds) ||
             !readUnsigned(base.value(QLatin1String("nanoseconds")), NanosecondsPerSecond - 1, &nanoseconds)))
            return fail(QStringLiteral("admin-base-time is not valid"));
        schedule.setBaseTime(static_cast<qint64>(seconds) * NanosecondsPerSecond + static_cast<qint64>(nanoseconds));
        c.setSchedule(schedule);
    }

    const QJsonObject status =
        port.value(PreemptionKey).toObject().value(QLatin1String("frame-preemption-status-table")).toObject();
    quint32 preemptible = 0;
    quint32 express = 0;
    for (int p = 0; p < YangPriorities; ++p) {
        const QString value = status.value(priorityKey(p)).toString();
        const quint32 bit = 1U << map.at(p);
        if (value == QLatin1String("preemptable"))
            preemptible |= bit;
        else if (value == QLatin1String("express") || value.isEmpty())
            express |= bit;
        else
            return fail(QStringLiteral("%1 has no frame preemption status").arg(priorityKey(p)));
    }
    if (preemptible & express)
        return fail(QStringLiteral("a traffic class has both express and preemptable priorities"));
    if (preemptible) {
        FramePreemption fp;
        fp.preemptibleClasses = preemptible;
        c.setFramePreemption(fp);
    }
    if (errorString)
        errorString->clear();
    return c;
}
