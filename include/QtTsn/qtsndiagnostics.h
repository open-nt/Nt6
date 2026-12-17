// MIT License - see LICENSE
#pragma once

#include <QtCore/qjsonobject.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>
#include <QtTsn/qtsnclock.h>
#include <QtTsn/qtsninterface.h>
#include <QtTsn/qtsntimesync.h>

class QTsnConfiguration;

class QTsnDiagnostics {
public:
    enum Severity { Information, Warning, Problem };

    struct Finding {
        Severity severity = Information;
        QString text;
    };

    struct InterfaceReport {
        QString platform;
        QString interfaceName;
        bool exists = false;
        QTsnInterface::Capabilities capabilities;
        int transmitQueues = 0;
        QString clockDevice;
        bool hardwareClock = false;
        bool clockRateMeasured = false;
        double clockRate = 0.0;
        QString error;
    };

    struct TimeSyncReport {
        bool available = false;
        QString error;
        QTsnTimeSync::Status status;
    };

    struct CycleReport {
        qint64 cycleTime = 0;
        int cycles = 0;
        quint64 missedCycles = 0;
        qint64 medianLatency = 0;
        qint64 latency99 = 0;
        qint64 latency999 = 0;
        qint64 maxLatency = 0;
        QList<int> histogram;
        qint64 lateThreshold = 0;
        int lateCycles = 0;
        int lateBursts = 0;
        int lateBurstSpacing = 0;
        int datagramsSent = 0;
        int sendErrors = 0;
    };

    struct ArrivalReport {
        int received = 0;
        int lost = 0;
        int outOfOrder = 0;
        bool hardwareTimestamps = false;
        qint64 expectedSpacing = 0;
        qint64 meanSpacing = 0;
        qint64 minSpacing = 0;
        qint64 maxSpacing = 0;
        qint64 spacing999 = 0;
        qint64 spacingDeviation = 0;
    };

    struct TalkerOptions {
        QHostAddress address;
        quint16 port = 0;
        int priority = -1;
        int payloadSize = 32;
        QString interfaceName;
    };

    static constexpr int TalkerHeaderSize = 24;
    static constexpr quint32 TalkerStartSequence = 0xffffffffu;

    static InterfaceReport inspectInterface(const QString &interfaceName, int clockCheckMsecs = 1000);
    static TimeSyncReport inspectTimeSync();
    static CycleReport runCycleTest(const QTsnClock &clock, qint64 cycleTime, int cycles, qint64 lateThreshold = 50000);
    static CycleReport runTalkerTest(const QTsnClock &clock, qint64 cycleTime, int cycles, const TalkerOptions &talker,
                                     qint64 lateThreshold = 50000);
    static QList<Finding> checkPlan(const QTsnConfiguration &plan, const InterfaceReport &interfaceReport,
                                    const TimeSyncReport &timeSync, const CycleReport &cycle);

    static QList<qint64> histogramLimits();
    static QString severityName(Severity severity);

    static QJsonObject toJson(const InterfaceReport &report);
    static QJsonObject toJson(const TimeSyncReport &report);
    static QJsonObject toJson(const CycleReport &report);
    static QJsonObject toJson(const ArrivalReport &report);
    static QJsonObject toJson(const Finding &finding);
    static InterfaceReport interfaceReportFromJson(const QJsonObject &object);
    static TimeSyncReport timeSyncReportFromJson(const QJsonObject &object);
    static CycleReport cycleReportFromJson(const QJsonObject &object);
    static ArrivalReport arrivalReportFromJson(const QJsonObject &object);
    static Finding findingFromJson(const QJsonObject &object);
};
