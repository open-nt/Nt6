// MIT License - see LICENSE
#include <QtTsn/qtsnmonitor.h>

#include "qtsnplatform_p.h"
#include "qtsnptpmanagement_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qset.h>
#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtimer.h>

/*!
    \class QTsnMonitor
    \brief The QTsnMonitor class watches a TSN application from the event loop: missed deadlines, clock offset and
    the health of gPTP.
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
    monitor.start();
    \endcode

    \section1 gPTP health

    With setPtpEnabled(), each sample also asks the time synchronization how it is doing: whether this device
    receives the time from a grandmaster, which clock that is, how far this clock is from it and how long the path to
    it is. ptpStatus() holds the answer, ptpStatusChanged() reports when the state changes (a port that stops
    receiving the time, a new grandmaster, ptp4l going away) and ptpOffsetExceeded() when the offset from the
    grandmaster is beyond clockOffsetThreshold().

    \code
    monitor.setPtpEnabled(true);                          // ptp4l's socket, /var/run/ptp4l
    connect(&monitor, &QTsnMonitor::ptpStatusChanged, [](const QTsnMonitor::PtpStatus &ptp) {
        if (!ptp.isSynchronized())
            qWarning() << "not in sync:" << ptp.portState << ptp.errorString;
    });
    \endcode

    On Linux the monitor asks ptp4l of linuxptp, as \c{pmc -u -b 0} does, with the management messages of IEEE 1588
    on ptp4l's Unix socket (ptpSocket()): the default, current and parent data sets, the port data set and linuxptp's
    \c TIME_STATUS_NP. It sends each question with the transportSpecific of both PTP (0) and gPTP (1), since ptp4l
    drops what does not match its configuration. The answers arrive in the event loop, so a ptp4l that does not
    answer never blocks it. The socket belongs to root unless ptp4l's \c uds_file_mode lets others use it; without
    permission, ptpStatus() says so. On Zephyr the monitor asks the gPTP stack of the network stack
    (\c CONFIG_NET_GPTP), which tells whether a grandmaster is present, but not the port state, the identities or the
    offset.

    \differences
    This class is part of Nt only; Qt has no TSN support. The clock offset is that of the clock from the
    system's TAI clock; the offset from the grandmaster is ptp4l's, in ptpStatus().
    \enddifferences

    \sa QTsnStatistics, QTsnClock
*/

class QTsnMonitorPrivate {
public:
    QTimer timer;
    QTsnClock clock;
    QTsnStatistics *statistics = nullptr;
    QTsnStatistics::Snapshot last;
    qint64 offset = 0;
    qint64 threshold = 0;
    bool haveSample = false;

    // gPTP: the socket to ptp4l, and the round of questions of the last sample.
    bool ptpEnabled = false;
    QString ptpSocket = QStringLiteral("/var/run/ptp4l");
    int ptpDomain = 0;
    int ptpFd = -1;
    std::unique_ptr<QSocketNotifier> ptpNotifier;
    quint16 ptpSequence = 0;
    bool ptpRoundOpen = false;
    QSet<quint16> ptpAnswered; // the IDs answered with data
    QSet<quint16> ptpDone;     // and those answered at all
    QTsnMonitor::PtpStatus ptpPending;
    QTsnMonitor::PtpStatus ptpStatus;
    bool havePtpStatus = false;

    void closePtp() {
        ptpNotifier.reset();
        if (ptpFd >= 0)
            QtTsnPrivate::closePtpManagement(ptpFd);
        ptpFd = -1;
        ptpRoundOpen = false;
    }
    ~QTsnMonitorPrivate() { closePtp(); }
};

namespace {

// The state ptpStatusChanged() reports: everything but the offset and the path delay, which change with each sample.
bool sameState(const QTsnMonitor::PtpStatus &a, const QTsnMonitor::PtpStatus &b) {
    return a.available == b.available && a.errorString == b.errorString && a.portState == b.portState &&
           a.grandmasterPresent == b.grandmasterPresent && a.isGrandmaster == b.isGrandmaster &&
           a.clockIdentity == b.clockIdentity && a.grandmasterIdentity == b.grandmasterIdentity &&
           a.stepsRemoved == b.stepsRemoved;
}

} // namespace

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
    \since 6.3

    Turns the monitoring of gPTP on or off as \a enabled says. It is off by default.

    \sa ptpStatus(), setPtpSocket()
*/
void QTsnMonitor::setPtpEnabled(bool enabled) {
    if (d->ptpEnabled == enabled)
        return;
    d->ptpEnabled = enabled;
    if (!enabled) {
        d->closePtp();
        d->havePtpStatus = false;
        d->ptpStatus = PtpStatus();
    }
}

/*!
    \since 6.3

    Returns \c true if the monitor asks gPTP how it is doing at each sample.
*/
bool QTsnMonitor::isPtpEnabled() const { return d->ptpEnabled; }

/*!
    \since 6.3

    Sets the Unix socket ptp4l answers management messages on to \a path: ptp4l's \c uds_address, by default
    \c{/var/run/ptp4l}. It is not used on Zephyr.
*/
void QTsnMonitor::setPtpSocket(const QString &path) {
    if (d->ptpSocket == path)
        return;
    d->ptpSocket = path;
    d->closePtp();
}

/*!
    \since 6.3

    Returns the Unix socket of ptp4l that the monitor asks.
*/
QString QTsnMonitor::ptpSocket() const { return d->ptpSocket; }

/*!
    \since 6.3

    Sets the PTP domain the monitor asks about to \a domain, ptp4l's \c domainNumber; 0 by default, as gPTP uses.
*/
void QTsnMonitor::setPtpDomain(int domain) { d->ptpDomain = qBound(0, domain, 255); }

/*!
    \since 6.3

    Returns the PTP domain the monitor asks about.
*/
int QTsnMonitor::ptpDomain() const { return d->ptpDomain; }

/*!
    \since 6.3

    Returns the state of gPTP at the last sample that had an answer, or a status that is not available when gPTP is
    not monitored or has not answered yet.

    \sa setPtpEnabled(), ptpStatusChanged()
*/
QTsnMonitor::PtpStatus QTsnMonitor::ptpStatus() const { return d->ptpStatus; }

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
    d->closePtp();
    emit activeChanged(false);
}

/*!
    Takes a sample now: reads the statistics and measures the clock, and emits the signals that follow. With
    setPtpEnabled(), it also asks gPTP how it is doing; the answer arrives in the event loop, after sampled().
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
    if (d->ptpEnabled) {
        if (d->ptpRoundOpen)
            finishPtpRound(); // the answers of the last sample are all there will be
        startPtpRound();
    }
    emit sampled();
}

// Asks ptp4l the questions of one sample, or reads the platform's own gPTP.
void QTsnMonitor::startPtpRound() {
    PtpStatus native;
    if (QtTsnPrivate::nativePtpStatus(&native)) {
        publishPtp(native);
        return;
    }
    PtpStatus failed;
    if (d->ptpFd < 0) {
        d->ptpFd = QtTsnPrivate::openPtpManagement(d->ptpSocket, &failed.errorString);
        if (d->ptpFd < 0) {
            publishPtp(failed);
            return;
        }
        d->ptpNotifier = std::make_unique<QSocketNotifier>(d->ptpFd, QSocketNotifier::Read);
        connect(d->ptpNotifier.get(), &QSocketNotifier::activated, this, [this] { readPtp(); });
    }
    ++d->ptpSequence;
    d->ptpPending = PtpStatus();
    d->ptpAnswered.clear();
    d->ptpDone.clear();
    // An identity of the asker's own, as pmc has: the process, so that two monitors do not answer each other.
    const quint32 process = static_cast<quint32>(QCoreApplication::applicationPid());
    QByteArray source("Nt\xff\xfe", 4);
    for (int shift = 24; shift >= 0; shift -= 8)
        source.append(static_cast<char>((process >> shift) & 0xFF));
    for (const quint16 id : QtTsnPtp::sampleIds()) {
        for (const int transportSpecific : {0, 1}) {
            if (!QtTsnPrivate::sendPtpManagement(
                    d->ptpFd, QtTsnPtp::getMessage(id, d->ptpSequence, d->ptpDomain, transportSpecific, source, 1),
                    &failed.errorString)) {
                // ptp4l went away: open its socket afresh at the next sample.
                d->closePtp();
                publishPtp(failed);
                return;
            }
        }
    }
    d->ptpRoundOpen = true;
}

void QTsnMonitor::readPtp() {
    if (d->ptpFd < 0)
        return;
    for (const QByteArray &message : QtTsnPrivate::receivePtpManagement(d->ptpFd)) {
        const QtTsnPtp::Response response = QtTsnPtp::parseResponse(message);
        if (!d->ptpRoundOpen || !response.valid || response.sequence != d->ptpSequence)
            continue;
        // An error answers too: the daemon does not know the ID (TIME_STATUS_NP is linuxptp's own).
        if (!response.error && QtTsnPtp::apply(response, &d->ptpPending))
            d->ptpAnswered.insert(response.id);
        d->ptpDone.insert(response.id);
    }
    if (!d->ptpRoundOpen)
        return;
    bool all = true;
    for (const quint16 id : QtTsnPtp::sampleIds())
        all = all && d->ptpDone.contains(id);
    if (all)
        finishPtpRound();
}

// Ends the round of questions: what ptp4l answered becomes ptpStatus().
void QTsnMonitor::finishPtpRound() {
    d->ptpRoundOpen = false;
    PtpStatus status = d->ptpPending;
    if (d->ptpAnswered.isEmpty()) {
        status = PtpStatus();
        status.errorString =
            QStringLiteral("ptp4l did not answer on %1 in domain %2").arg(d->ptpSocket).arg(d->ptpDomain);
    } else {
        status.available = true;
        status.isGrandmaster = !status.clockIdentity.isEmpty() && status.clockIdentity == status.grandmasterIdentity;
        // Without linuxptp's TIME_STATUS_NP, a port that receives the time has a grandmaster to receive it from.
        if (!d->ptpAnswered.contains(QtTsnPtp::TimeStatusNp))
            status.grandmasterPresent = !status.isGrandmaster && status.portState == TimeReceiver;
    }
    publishPtp(status);
}

void QTsnMonitor::publishPtp(const PtpStatus &status) {
    const bool changed = !d->havePtpStatus || !sameState(status, d->ptpStatus);
    d->ptpStatus = status;
    d->havePtpStatus = true;
    if (changed)
        emit ptpStatusChanged(status);
    if (status.available && d->threshold > 0 && qAbs(status.offsetFromGrandmaster) > d->threshold)
        emit ptpOffsetExceeded(status.offsetFromGrandmaster);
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
    \fn void QTsnMonitor::deadlinesMissed(quint64 missedCycles, quint64 launchTimeErrors)

    This signal is emitted when the real-time thread missed \a missedCycles cycles, or the kernel
    dropped \a launchTimeErrors frames whose launch time had passed, since the sample before.
*/

/*!
    \fn void QTsnMonitor::ptpStatusChanged(const QTsnMonitor::PtpStatus &status)
    \since 6.3

    This signal is emitted when the state of gPTP changes to \a status: whether it answers, the port state, the
    grandmaster, the steps to it or the error. A new offset or path delay alone does not emit it; ptpStatus() holds
    them after each answer.
*/

/*!
    \fn void QTsnMonitor::ptpOffsetExceeded(qint64 offset)
    \since 6.3

    This signal is emitted after each answer of gPTP whose \a offset from the grandmaster, in nanoseconds, is beyond
    clockOffsetThreshold().
*/

/*!
    \enum QTsnMonitor::PtpPortState
    \since 6.3

    The state of a PTP port, as IEEE 1588 numbers it. IEEE 1588-2019 and IEEE 802.1AS-2020 call the two roles of a
    port timeTransmitter and timeReceiver; ptp4l and older texts call them master and slave.

    \value UnknownPortState The state is not known: gPTP did not answer, or the platform does not report it.
    \value Initializing The port is starting.
    \value Faulty The port has a fault and takes no part.
    \value Disabled The port is turned off.
    \value Listening The port waits for the announcements of a grandmaster.
    \value PreTimeTransmitter The port is about to send the time (\c PRE_MASTER in ptp4l).
    \value TimeTransmitter The port sends the time to the devices behind it (\c MASTER in ptp4l).
    \value Passive The port takes no part, so that the network has no loop.
    \value Uncalibrated The port has found its grandmaster and is settling on its time.
    \value TimeReceiver The port receives the time from the grandmaster (\c SLAVE in ptp4l): this device is in step.
*/

/*!
    \class QTsnMonitor::PtpStatus
    \inmodule QtTsn
    \since 6.3
    \brief The PtpStatus struct holds the state of gPTP as QTsnMonitor last read it.

    \differences
    Part of Nt only.
    \enddifferences

    \sa QTsnMonitor::ptpStatus()
*/

/*!
    \variable QTsnMonitor::PtpStatus::available
    \c true if gPTP answered: ptp4l on Linux, the gPTP stack on Zephyr.
*/

/*!
    \variable QTsnMonitor::PtpStatus::errorString
    Why gPTP did not answer, or an empty string.
*/

/*!
    \variable QTsnMonitor::PtpStatus::portState
    The state of the port; with several ports, that of the one that receives the time, if one does.
*/

/*!
    \variable QTsnMonitor::PtpStatus::grandmasterPresent
    \c true if the domain has a grandmaster that this device takes its time from.
*/

/*!
    \variable QTsnMonitor::PtpStatus::isGrandmaster
    \c true if this device is the grandmaster.
*/

/*!
    \variable QTsnMonitor::PtpStatus::clockIdentity
    This device's clock identity, as ptp4l prints it (\c{001122.fffe.334455}).
*/

/*!
    \variable QTsnMonitor::PtpStatus::grandmasterIdentity
    The grandmaster's clock identity, as ptp4l prints it.
*/

/*!
    \variable QTsnMonitor::PtpStatus::offsetFromGrandmaster
    How far this device's PTP clock is from the grandmaster, in nanoseconds, as ptp4l last measured it.
*/

/*!
    \variable QTsnMonitor::PtpStatus::meanPathDelay
    The delay of the path to the device the time comes from, in nanoseconds.
*/

/*!
    \variable QTsnMonitor::PtpStatus::stepsRemoved
    The number of devices between this one and the grandmaster: 1 next to it, 0 for the grandmaster itself.
*/

/*!
    Returns \c true if this device is in step with the network: gPTP answered and either this device is the
    grandmaster, or its port receives the time from one. Where the platform does not report the port state (Zephyr),
    a grandmaster in the domain is taken to mean in step.
*/
bool QTsnMonitor::PtpStatus::isSynchronized() const {
    return available &&
           (isGrandmaster || (grandmasterPresent && (portState == TimeReceiver || portState == UnknownPortState)));
}

/*!
    Returns \c true if this status equals \a other in every field.
*/
bool QTsnMonitor::PtpStatus::operator==(const PtpStatus &other) const {
    return sameState(*this, other) && offsetFromGrandmaster == other.offsetFromGrandmaster &&
           meanPathDelay == other.meanPathDelay;
}

/*!
    \fn bool QTsnMonitor::PtpStatus::operator!=(const PtpStatus &other) const

    Returns \c true if this status differs from \a other in any field.
*/

#include "moc_qtsnmonitor.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
