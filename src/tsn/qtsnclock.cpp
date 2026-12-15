// MIT License - see LICENSE
#include <QtTsn/qtsnclock.h>

#include "qtsnplatform_p.h"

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
    This class is part of Nt only; Qt has no TSN support. On Linux a hardware clock is opened as a
    dynamic POSIX clock, which needs read and write access to \c{/dev/ptpN}. On Zephyr, with
    \c CONFIG_NT_TSN, a clock is a PTP clock device (\c CONFIG_PTP_CLOCK), and gPTP
    (\c CONFIG_NET_GPTP) keeps it in step with the network.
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
    Returns the system's clock of the network's time. On Linux it is the TAI clock, \c CLOCK_TAI,
    whose offset from UTC is what ptp4l or phc2sys set (without them, the offset the kernel was
    given, often 0). On Zephyr it is the PTP clock of the first network interface that has one,
    which Zephyr's gPTP keeps in step with the grandmaster; on a board without one it is the
    kernel's real-time clock, which is not synchronized with the network.
*/
QTsnClock QTsnClock::systemClock() {
    // The system's clock lives as long as the program; the pointer shares nothing.
    static const std::shared_ptr<const QTsnClockData> system(&QtTsnPrivate::systemClock(),
                                                             [](const QTsnClockData *) {});
    return QTsnClock(system);
}

/*!
    Returns the PTP clock \a device: on Linux a hardware clock such as \c{/dev/ptp0}, on Zephyr the
    name of a PTP clock device. The returned clock is not valid if the device cannot be opened;
    errorString() says why.
*/
QTsnClock QTsnClock::fromDevice(const QString &device) {
    auto data = std::make_shared<QTsnClockData>();
    openClockDevice(device, data.get());
    return QTsnClock(std::move(data));
}

/*!
    Returns the PTP hardware clock of the network interface \a interfaceName: on Linux the clock that
    ethtool reports, on Zephyr the PTP clock of its Ethernet driver. The returned clock is not valid
    if the interface has no hardware clock.

    \sa QTsnInterface::clockIndex()
*/
QTsnClock QTsnClock::fromInterface(const QString &interfaceName) {
    auto data = std::make_shared<QTsnClockData>();
    openInterfaceClock(interfaceName, data.get());
    return QTsnClock(std::move(data));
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
    Returns the platform's id of the clock, or -1 if the clock is not valid. On Linux it is a
    \c clockid_t, for calls such as \c clock_gettime() and the \c SO_TXTIME socket option. On
    Zephyr it is 1 for a PTP clock device and 0 for the kernel's real-time clock.
*/
int QTsnClock::nativeClockId() const { return d ? d->clockId : -1; }

/*!
    Returns a description of why the clock is not valid, or an empty string.
*/
QString QTsnClock::errorString() const { return d ? d->error : QString(); }

/*!
    Returns the time of the clock in nanoseconds since the TAI epoch, or -1 if it cannot be read.
*/
qint64 QTsnClock::now() const { return isValid() ? readClock(*d) : -1; }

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
    const QTsnClockData &system = QtTsnPrivate::systemClock();
    if (isValid() && (d.get() == &system || (d->clockId == system.clockId && d->handle == system.handle))) {
        best = 0;
    } else if (isValid()) {
        for (int i = 0; i < 5; ++i) {
            const qint64 before = readClock(system);
            const qint64 t = readClock(*d);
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
    const void *ha = a.d ? a.d->handle : nullptr;
    const void *hb = b.d ? b.d->handle : nullptr;
    return a.nativeClockId() == b.nativeClockId() && ha == hb && a.deviceName() == b.deviceName();
}
