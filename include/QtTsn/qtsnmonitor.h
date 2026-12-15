// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtTsn/qtsnclock.h>
#include <QtTsn/qtsnstatistics.h>

#include <memory>

class QTsnMonitorPrivate;

class QTsnMonitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(int interval READ interval WRITE setInterval)
    Q_PROPERTY(qint64 clockOffsetThreshold READ clockOffsetThreshold WRITE setClockOffsetThreshold)
    Q_PROPERTY(qint64 clockOffset READ clockOffset NOTIFY clockOffsetChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(bool ptpEnabled READ isPtpEnabled WRITE setPtpEnabled)
    Q_PROPERTY(QString ptpSocket READ ptpSocket WRITE setPtpSocket)
    Q_PROPERTY(int ptpDomain READ ptpDomain WRITE setPtpDomain)
public:
    // The states of a PTP port, numbered as IEEE 1588 numbers them.
    enum PtpPortState {
        UnknownPortState = 0,
        Initializing = 1,
        Faulty = 2,
        Disabled = 3,
        Listening = 4,
        PreTimeTransmitter = 5,
        TimeTransmitter = 6,
        Passive = 7,
        Uncalibrated = 8,
        TimeReceiver = 9
    };
    Q_ENUM(PtpPortState)

    struct PtpStatus {
        bool available = false;
        QString errorString;
        PtpPortState portState = UnknownPortState;
        bool grandmasterPresent = false;
        bool isGrandmaster = false;
        QString clockIdentity;
        QString grandmasterIdentity;
        qint64 offsetFromGrandmaster = 0;
        qint64 meanPathDelay = 0;
        int stepsRemoved = 0;

        bool isSynchronized() const;
        bool operator==(const PtpStatus &other) const;
        bool operator!=(const PtpStatus &other) const { return !(*this == other); }
    };

    explicit QTsnMonitor(QObject *parent = nullptr);
    ~QTsnMonitor() override;

    void setStatistics(QTsnStatistics *statistics);
    QTsnStatistics *statistics() const;
    void setClock(const QTsnClock &clock);
    QTsnClock clock() const;
    void setInterval(int msecs);
    int interval() const;
    void setClockOffsetThreshold(qint64 nanoseconds);
    qint64 clockOffsetThreshold() const;
    void setPtpEnabled(bool enabled);
    bool isPtpEnabled() const;
    void setPtpSocket(const QString &path);
    QString ptpSocket() const;
    void setPtpDomain(int domain);
    int ptpDomain() const;

    bool isActive() const;
    qint64 clockOffset() const;
    QTsnStatistics::Snapshot snapshot() const;
    PtpStatus ptpStatus() const;

public Q_SLOTS:
    void start();
    void stop();
    void sample();

Q_SIGNALS:
    void activeChanged(bool active);
    void sampled();
    void clockOffsetChanged(qint64 offset);
    void clockOffsetExceeded(qint64 offset);
    void deadlinesMissed(quint64 missedCycles, quint64 launchTimeErrors);
    void ptpStatusChanged(const QTsnMonitor::PtpStatus &status);
    void ptpOffsetExceeded(qint64 offset);

private:
    void startPtpRound();
    void readPtp();
    void finishPtpRound();
    void publishPtp(const PtpStatus &status);
    std::unique_ptr<QTsnMonitorPrivate> d;
};
