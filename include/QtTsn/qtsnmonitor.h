// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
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
public:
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

    bool isActive() const;
    qint64 clockOffset() const;
    QTsnStatistics::Snapshot snapshot() const;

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

private:
    std::unique_ptr<QTsnMonitorPrivate> d;
};
