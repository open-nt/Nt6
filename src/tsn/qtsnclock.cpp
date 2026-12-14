// MIT License - see LICENSE
#include <QtTsn/qtsnclock.h>

#include "qtsnplatform_p.h"

#include <QtTsn/qtsninterface.h>

using namespace QtTsnPrivate;

/*!
    \class QTsnClock
    \brief The QTsnClock class reads the time that a time-sensitive network is scheduled by.
    \since 6.3

    Time-sensitive networking schedules traffic by the time of the network, which gPTP (IEEE 802.1AS)
    keeps the same on every device. A QTsnClock is either the system's TAI clock, which phc2sys keeps
    in step with the network, or the PTP hardware clock of a network interface, which ptp4l keeps in
    step with the grandmaster. All times are nanoseconds since the TAI epoch, as a \c qint64.

    \code
    QTsnClock tai;                                            // CLOCK_TAI
    QTsnClock nic = QTsnClock::fromInterface(QStringLiteral("eth0"));
    if (!nic.isValid())
        qWarning() << nic.errorString();
    qint64 skew = nic.offsetFromSystemClock();                // what phc2sys should keep near 0
    \endcode

    Copies of a clock share the open device, which is closed when the last copy goes. Reading a clock
    takes no lock and makes no allocation, so the real-time thread can call now() in every cycle.

    \differences
    This class is part of Nt only; Qt has no TSN support. It needs Linux; a hardware clock is opened
    as a dynamic POSIX clock, which needs read and write access to \c{/dev/ptpN}.
    \enddifferences

    \sa QTsnCycleTimer, QTsnInterface
*/

/*!
    Constructs the system's TAI clock, the same as systemClock().
*/
QTsnClock::QTsnClock() : QTsnClock(systemClock()) {}

QTsnClock::QTsnClock(std::shared_ptr<const QTsnClockData> data) : d(std::move(data)) {}

/*!
    Destroys the clock. The device is closed when no other copy uses it.
*/
QTsnClock::~QTsnClock() = default;

/*!
    Constructs a copy of \a other that shares its device.
*/
QTsnClock::QTsnClock(const QTsnClock &other) = default;

/*!
    Makes this clock a copy of \a other and returns a reference to it.
*/
QTsnClock &QTsnClock::operator=(const QTsnClock &other) = default;

/*!
    Constructs a clock that takes over \a other.
*/
QTsnClock::QTsnClock(QTsnClock &&other) noexcept = default;

/*!
    Takes over \a other and returns a reference to this clock.
*/
QTsnClock &QTsnClock::operator=(QTsnClock &&other) noexcept = default;

/*!
    Returns the system's TAI clock, \c CLOCK_TAI on Linux. Its offset from UTC is what ptp4l or
    phc2sys set; without them it is the offset the kernel was given, often 0.
*/
QTsnClock QTsnClock::systemClock() {
    static const std::shared_ptr<const QTsnClockData> tai = [] {
        auto data = std::make_shared<QTsnClockData>();
        data->clockId = systemClockId();
        return std::shared_ptr<const QTsnClockData>(std::move(data));
    }();
    return QTsnClock(tai);
}

/*!
    Returns the PTP hardware clock \a device, such as \c{/dev/ptp0}. The returned clock is not valid if the
    device cannot be opened; errorString() says why.
*/
QTsnClock QTsnClock::fromDevice(const QString &device) {
    auto data = std::make_shared<QTsnClockData>();
    data->device = device;
    if (!openClockDevice(device, data.get()))
        data->clockId = -1;
    return QTsnClock(std::move(data));
}

/*!
    Returns the PTP hardware clock of the network interface \a interfaceName, as ethtool reports it.
    The returned clock is not valid if the interface has no hardware clock.

    \sa QTsnInterface::clockIndex()
*/
QTsnClock QTsnClock::fromInterface(const QString &interfaceName) {
    const QTsnInterface nic(interfaceName);
    const int index = nic.clockIndex();
    if (index < 0) {
        auto data = std::make_shared<QTsnClockData>();
        data->error = nic.exists() ? QStringLiteral("%1 has no PTP hardware clock").arg(interfaceName)
                                   : QStringLiteral("%1: no such interface").arg(interfaceName);
        return QTsnClock(std::move(data));
    }
    return fromDevice(QStringLiteral("/dev/ptp%1").arg(index));
}

/*!
    Returns \c true if the clock can be read.
*/
bool QTsnClock::isValid() const { return d && d->clockId != -1; }

/*!
    Returns \c true if this is the PTP hardware clock of a network interface rather than a system clock.
*/
bool QTsnClock::isHardwareClock() const { return d && d->hardware; }

/*!
    Returns the device of a hardware clock, such as \c{/dev/ptp0}, or an empty string for the system clock.
*/
QString QTsnClock::deviceName() const { return d ? d->device : QString(); }

/*!
    Returns the platform's id of the clock, a \c clockid_t on Linux, for calls such as
    \c clock_gettime() and the \c SO_TXTIME socket option. Returns -1 if the clock is not valid.
*/
int QTsnClock::nativeClockId() const { return d ? d->clockId : -1; }

/*!
    Returns a description of why the clock is not valid, or an empty string.
*/
QString QTsnClock::errorString() const { return d ? d->error : QString(); }

/*!
    Returns the time of the clock in nanoseconds since the TAI epoch, or -1 if it cannot be read.
*/
qint64 QTsnClock::now() const { return isValid() ? readClock(d->clockId) : -1; }

/*!
    Returns how far this clock is ahead of the system's TAI clock, in nanoseconds. Each of a few
    readings is bracketed between two readings of the system clock, and the narrowest bracket is used;
    its width, the uncertainty of the result, is stored in \a uncertainty when it is not null.

    For the PTP hardware clock of an interface this is the offset that phc2sys works to keep near
    zero, and a large value means that the system's time and the network's time disagree. Returns 0
    for the system clock, and 0 with an uncertainty of -1 if the clock cannot be read.

    \sa QTsnMonitor
*/
qint64 QTsnClock::offsetFromSystemClock(qint64 *uncertainty) const {
    qint64 best = -1;
    qint64 offset = 0;
    const int system = systemClockId();
    if (isValid() && d->clockId == system) {
        best = 0;
    } else if (isValid()) {
        for (int i = 0; i < 5; ++i) {
            const qint64 before = readClock(system);
            const qint64 t = readClock(d->clockId);
            const qint64 after = readClock(system);
            if (before < 0 || t < 0 || after < 0)
                break;
            const qint64 width = after - before;
            if (best < 0 || width < best) {
                best = width;
                offset = t - (before + width / 2);
            }
        }
    }
    if (uncertainty)
        *uncertainty = best;
    return best < 0 ? 0 : offset;
}

bool operator==(const QTsnClock &a, const QTsnClock &b) noexcept {
    return a.nativeClockId() == b.nativeClockId() && a.deviceName() == b.deviceName();
}
