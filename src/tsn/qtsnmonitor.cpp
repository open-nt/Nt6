// MIT License - see LICENSE
#include <QtTsn/qtsnmonitor.h>

#include <QtCore/qtimer.h>

/*!
    \class QTsnMonitor
    \brief The QTsnMonitor class watches a TSN application from the event loop: missed deadlines and clock offset.
    \since 6.3

    The real-time thread writes what it does to a QTsnStatistics; QTsnMonitor reads it every
    interval() milliseconds, in the event loop, and turns it into signals that a status page or a
    log can use. It also measures how far a hardware clock is from the system clock, which shows
    whether phc2sys is keeping the two together.

    \code
    QTsnMonitor monitor;
    monitor.setStatistics(&statistics);
    monitor.setClock(QTsnClock::fromInterface(QStringLiteral("eth0")));
    monitor.setClockOffsetThreshold(1000);              // warn beyond 1 us
    connect(&monitor, &QTsnMonitor::deadlinesMissed, [](quint64 cycles, quint64 frames) {
        qWarning() << "missed" << cycles << "cycles," << frames << "frames dropped late";
    });
    connect(&monitor, &QTsnMonitor::clockOffsetExceeded, [](qint64 ns) { qWarning() << "clock off by" << ns; });
    QTsnTimeSync sync;                                  // ptp4l's view of the grandmaster
    monitor.setTimeSync(&sync);
    connect(&monitor, &QTsnMonitor::synchronizedChanged, [](bool on) { qInfo() << "gPTP synchronised:" << on; });
    monitor.start();
    \endcode

    \differences
    This class is part of Nt only; Qt has no TSN support. clockOffset() is that of the clock from
    the system's TAI clock, which phc2sys keeps; the state of ptp4l comes from the QTsnTimeSync
    given to setTimeSync(), asked once a sample in the event loop.
    \enddifferences

    \sa QTsnStatistics, QTsnClock
*/

class QTsnMonitorPrivate {
public:
    QTimer timer;
    QTsnClock clock;
    QTsnStatistics *statistics = nullptr;
    QTsnTimeSync *timeSync = nullptr;
    QTsnTimeSync::Status syncStatus;
    QTsnStatistics::Snapshot last;
    qint64 syncThreshold = 1000;
    bool synchronized = false;
    qint64 offset = 0;
    qint64 threshold = 0;
    bool haveSample = false;
};

/*!
    Constructs a monitor with the given \a parent, for the system clock and no statistics.
*/
QTsnMonitor::QTsnMonitor(QObject *parent) : QObject(parent), d(std::make_unique<QTsnMonitorPrivate>()) {
    d->timer.setInterval(1000);
    connect(&d->timer, &QTimer::timeout, this, &QTsnMonitor::sample);
}

/*!
    Destroys the monitor.
*/
QTsnMonitor::~QTsnMonitor() = default;

/*!
    Makes the monitor read \a statistics, which must outlive it, or nothing if it is null.
*/
void QTsnMonitor::setStatistics(QTsnStatistics *statistics) {
    d->statistics = statistics;
    d->haveSample = false;
}

/*!
    Returns the statistics the monitor reads, or null.
*/
QTsnStatistics *QTsnMonitor::statistics() const { return d->statistics; }

/*!
    Sets the clock whose offset from the system clock the monitor measures to \a clock.
*/
void QTsnMonitor::setClock(const QTsnClock &clock) { d->clock = clock; }

/*!
    Returns the clock the monitor measures.
*/
QTsnClock QTsnMonitor::clock() const { return d->clock; }

/*!
    Sets the interval between samples to \a msecs milliseconds.
*/
void QTsnMonitor::setInterval(int msecs) { d->timer.setInterval(msecs); }

/*!
    Returns the interval between samples in milliseconds.
*/
int QTsnMonitor::interval() const { return d->timer.interval(); }

/*!
    Sets the offset beyond which clockOffsetExceeded() is emitted to \a nanoseconds.
*/
void QTsnMonitor::setClockOffsetThreshold(qint64 nanoseconds) { d->threshold = nanoseconds; }

/*!
    Returns the offset beyond which clockOffsetExceeded() is emitted, in nanoseconds.
*/
qint64 QTsnMonitor::clockOffsetThreshold() const { return d->threshold; }

/*!
    Makes the monitor ask \a timeSync for the state of gPTP at each sample, or nothing if it is
    null. It must outlive the monitor. Each request can block the event loop for its timeout, so
    keep QTsnTimeSync::timeout() short.
*/
void QTsnMonitor::setTimeSync(QTsnTimeSync *timeSync) { d->timeSync = timeSync; }

/*!
    Returns the QTsnTimeSync the monitor asks, or null.
*/
QTsnTimeSync *QTsnMonitor::timeSync() const { return d->timeSync; }

/*!
    Sets the largest offset from the master, in nanoseconds, at which the clock still counts as
    synchronised to \a nanoseconds. The default is 1000.
*/
void QTsnMonitor::setSyncOffsetThreshold(qint64 nanoseconds) { d->syncThreshold = qMax<qint64>(0, nanoseconds); }

/*!
    Returns the largest offset from the master at which the clock counts as synchronised.
*/
qint64 QTsnMonitor::syncOffsetThreshold() const { return d->syncThreshold; }

/*!
    Returns \c true if the last sample found gPTP synchronised within syncOffsetThreshold(), as
    QTsnTimeSync::Status::isSynchronized() decides. Without a QTsnTimeSync it is \c false.
*/
bool QTsnMonitor::isSynchronized() const { return d->synchronized; }

/*!
    Returns the state of gPTP at the last sample.
*/
QTsnTimeSync::Status QTsnMonitor::timeSyncStatus() const { return d->syncStatus; }

/*!
    Returns \c true if the monitor is sampling.
*/
bool QTsnMonitor::isActive() const { return d->timer.isActive(); }

/*!
    Returns the offset of the clock at the last sample, in nanoseconds.
*/
qint64 QTsnMonitor::clockOffset() const { return d->offset; }

/*!
    Returns the statistics as they were at the last sample.
*/
QTsnStatistics::Snapshot QTsnMonitor::snapshot() const { return d->last; }

/*!
    Starts sampling every interval(), with a first sample at once.
*/
void QTsnMonitor::start() {
    if (d->timer.isActive())
        return;
    d->timer.start();
    emit activeChanged(true);
    sample();
}

/*!
    Stops sampling.
*/
void QTsnMonitor::stop() {
    if (!d->timer.isActive())
        return;
    d->timer.stop();
    emit activeChanged(false);
}

/*!
    Takes a sample now: reads the statistics and measures the clock, and emits the signals that follow.
*/
void QTsnMonitor::sample() {
    if (d->statistics) {
        const QTsnStatistics::Snapshot s = d->statistics->snapshot();
        if (d->haveSample) {
            const quint64 cycles = s.missedCycles >= d->last.missedCycles ? s.missedCycles - d->last.missedCycles : 0;
            const quint64 frames =
                s.launchTimeErrors >= d->last.launchTimeErrors ? s.launchTimeErrors - d->last.launchTimeErrors : 0;
            d->last = s;
            if (cycles || frames)
                emit deadlinesMissed(cycles, frames);
        } else {
            d->last = s;
            d->haveSample = true;
        }
    }
    qint64 uncertainty = -1;
    const qint64 offset = d->clock.offsetFromSystemClock(&uncertainty);
    if (uncertainty >= 0) {
        if (offset != d->offset) {
            d->offset = offset;
            emit clockOffsetChanged(offset);
        }
        if (d->threshold > 0 && qAbs(offset) > d->threshold)
            emit clockOffsetExceeded(offset);
    }
    if (d->timeSync) {
        const QTsnTimeSync::Status s = d->timeSync->status();
        const quint64 before = d->syncStatus.grandmasterIdentity;
        d->syncStatus = s;
        if (s.valid && s.grandmasterIdentity != before)
            emit grandmasterChanged(s.grandmasterIdentity);
        const bool synchronized = s.isSynchronized(d->syncThreshold);
        if (synchronized != d->synchronized) {
            d->synchronized = synchronized;
            emit synchronizedChanged(synchronized);
        }
    }
    emit sampled();
}

/*!
    \fn void QTsnMonitor::activeChanged(bool active)

    This signal is emitted when the monitor starts or stops sampling; \a active is the new state.
*/

/*!
    \fn void QTsnMonitor::sampled()

    This signal is emitted after each sample; snapshot() and clockOffset() hold it.
*/

/*!
    \fn void QTsnMonitor::clockOffsetChanged(qint64 offset)

    This signal is emitted when a sample measures a new \a offset of the clock, in nanoseconds.
*/

/*!
    \fn void QTsnMonitor::clockOffsetExceeded(qint64 offset)

    This signal is emitted after each sample whose clock \a offset is beyond clockOffsetThreshold().
*/

/*!
    \fn void QTsnMonitor::synchronizedChanged(bool synchronized)

    This signal is emitted when a sample finds that gPTP gained or lost synchronisation;
    \a synchronized is the new state.
*/

/*!
    \fn void QTsnMonitor::grandmasterChanged(quint64 identity)

    This signal is emitted when a sample finds a new grandmaster, whose clock identity is
    \a identity; 0 means that none is known.
*/

/*!
    \fn void QTsnMonitor::deadlinesMissed(quint64 missedCycles, quint64 launchTimeErrors)

    This signal is emitted when the real-time thread missed \a missedCycles cycles, or the kernel
    dropped \a launchTimeErrors frames whose launch time had passed, since the sample before.
*/

#include "moc_qtsnmonitor.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
