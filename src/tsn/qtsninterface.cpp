// MIT License - see LICENSE
#include <QtTsn/qtsninterface.h>

#include "qtsnplatform_p.h"

using namespace QtTsnPrivate;

/*!
    \module NtTsn
    \title Nt Tsn C++ Classes
    \brief Time-sensitive networking: gPTP clocks, gate schedules, shapers and launch-time sockets.
    \cmaketarget Nt::Tsn

    Nt Tsn is a module of Nt only. An application plans its traffic with QTsnStream, QTsnSchedule
    and QTsnCreditShaper, describes an interface's set-up with QTsnConfiguration and installs it with
    QTsnInterface. Its real-time thread wakes at each cycle with QTsnCycleTimer by a QTsnClock and
    sends with launch times through QTsnUdpSocket, while QTsnRingBuffer, QTsnStatistics and
    QTsnMonitor carry what it does to the event loop. It needs Linux; see \l{Using Nt Tsn}, and \l{Time-Sensitive Networking Explained} for an introduction to TSN.
*/

/*!
    \class QTsnInterface
    \brief The QTsnInterface class reports what a network interface can do for TSN, and installs a configuration on it.
    \since 6.3

    Ask an interface what it has before planning for it: how many transmit queues (one for each
    traffic class, at least), its link speed, whether it timestamps in hardware, and which PTP
    hardware clock it has. Then apply() a QTsnConfiguration, which replaces the root qdisc with
    taprio (or mqprio) and adds etf and cbs qdiscs on the queues that need them.

    \code
    QTsnInterface nic(QStringLiteral("eth0"));
    if (!(nic.capabilities() & QTsnInterface::HardwareClock))
        qWarning() << "eth0 cannot run a schedule by the network's time";

    QString error;
    const QTsnConfiguration config = QTsnConfiguration::fromJson(file.readAll(), &error);
    for (const QString &problem : config.validate())
        qWarning() << problem;
    if (!nic.apply(config))
        qWarning() << nic.errorString();     // the kernel's own message, such as an unsupported offload
    \endcode

    On Linux, apply() and reset() need \c CAP_NET_ADMIN, and the kernel must have the qdiscs
    (\c sch_taprio, \c sch_mqprio, \c sch_etf and \c sch_cbs). trafficControlCommands() gives the
    tc(8) commands that do the same, for a log or a script.

    \section1 On Zephyr

    Zephyr has no qdiscs: its Ethernet drivers do the shaping themselves, and apply() hands each part
    of the configuration to the driver with the Ethernet management requests of Zephyr's network
    stack. The schedule goes to the driver's 802.1Qbv support, shapers to its 802.1Qav support
    (with the idle slope; the driver works out the rest) and launch times to its TXTIME support; a
    part the driver does not offload, as capabilities() reports, is refused with a message that
    names it. The schedule always runs in hardware there, so \c TxTimeAssist is refused and
    \c SoftwareScheduling is taken as \c FullOffload. The priority map is fixed when Zephyr is
    built (\c CONFIG_NET_TC_TX_COUNT and the mapping chosen with it), so apply() checks that the
    configuration's map agrees with it for priorities 0 to 7.

    In Zephyr 4.5 the scheduling and shaping offloads come from the NETC switch of the NXP i.MX
    RT1180 and i.MX 95 (Qbv on its DSA ports, \c CONFIG_NET_QBV). The ENET controllers of the
    i.MX RT1170 give a PTP clock and timestamps for gPTP, but no offloads: there the real-time
    thread keeps the schedule itself, sending at the start of each window as QTsnCycleTimer and
    QTsnSchedule::nextGateOpen() tell it.

    \differences
    This class is part of Nt only; Qt has no TSN support. On Linux it works through rtnetlink, and
    the queues of a qdisc that the configuration does not name keep the default qdisc. On Zephyr
    see above.
    \enddifferences

    \sa QTsnConfiguration, QTsnClock
*/

/*!
    \enum QTsnInterface::Capability

    What an interface can do.

    \value NoCapabilities None of the below.
    \value SoftwareTimestamps The kernel timestamps the interface's frames.
    \value HardwareTransmitTimestamps The NIC timestamps frames it sends.
    \value HardwareReceiveTimestamps The NIC timestamps frames it receives.
    \value HardwareClock The NIC has a PTP hardware clock.
    \value MultipleQueues The interface has more than one transmit queue, so traffic classes can be separated.
    \value HardwareScheduling The NIC runs a gate schedule (802.1Qbv) itself.
    \value HardwareCreditShaping The NIC runs credit-based shapers (802.1Qav) itself.
    \value HardwareLaunchTime The NIC sends each frame at its launch time.
    \value FramePreemption The NIC has a MAC merge layer (IEEE 802.3br), so the frames of
           preemptible traffic classes can be interrupted by express ones (since 6.3).

    HardwareScheduling, HardwareCreditShaping and HardwareLaunchTime are reported on Zephyr, whose
    Ethernet drivers say what they offload. On Linux they are never set: a driver's support shows
    when apply() asks for it. FramePreemption is reported on both: on Linux when the driver answers
    ethtool's MAC merge request (Linux 6.3 or newer).
*/

/*!
    \enum QTsnInterface::Verification
    \since 6.3

    Where the MAC is in checking that the link partner supports frame preemption (IEEE 802.3br
    verification).

    \value VerificationUnknown The MAC does not say.
    \value VerificationInitial Verification has not started.
    \value VerificationVerifying The MAC is sending verify frames and waiting for the answer.
    \value VerificationSucceeded The link partner answered: frames are preempted.
    \value VerificationFailed The link partner did not answer: frames are not preempted.
    \value VerificationDisabled Verification is off: frames are preempted without it.
*/

/*!
    \class QTsnInterface::PreemptionStatus
    \inmodule NtTsn
    \brief The state of an interface's frame preemption, as preemptionStatus() reads it.
    \since 6.3
*/

/*!
    \variable QTsnInterface::PreemptionStatus::supported
    Whether the interface has a MAC merge layer at all.
*/

/*!
    \variable QTsnInterface::PreemptionStatus::enabled
    Whether frame preemption is turned on.
*/

/*!
    \variable QTsnInterface::PreemptionStatus::active
    Whether the MAC preempts frames now: preemption is on and, with verification, the link partner
    answered.
*/

/*!
    \variable QTsnInterface::PreemptionStatus::verification
    Where verification of the link partner is.
*/

/*!
    \variable QTsnInterface::PreemptionStatus::minimumFragmentSize
    The smallest fragment the MAC sends, in bytes without its check sequence; 0 when unknown.
*/

/*!
    Constructs an object for the network interface \a name.
*/
QTsnInterface::QTsnInterface(const QString &name) : m_name(name) {}

/*!
    Returns the names of the system's network interfaces.
*/
QStringList QTsnInterface::interfaceNames() { return QtTsnPrivate::interfaceNames(); }

/*!
    Returns the name of the interface.
*/
QString QTsnInterface::name() const { return m_name; }

/*!
    Returns \c true if the interface exists.
*/
bool QTsnInterface::exists() const {
    InterfaceInfo info;
    return interfaceInfo(m_name, &info);
}

/*!
    Returns the index of the interface, or 0 if it does not exist.
*/
int QTsnInterface::index() const {
    InterfaceInfo info;
    interfaceInfo(m_name, &info);
    return info.index;
}

/*!
    Returns the number of transmit queues of the interface. On Zephyr it is the driver's priority
    queues, or the traffic classes Zephyr was built with (\c CONFIG_NET_TC_TX_COUNT).
*/
int QTsnInterface::transmitQueueCount() const {
    InterfaceInfo info;
    interfaceInfo(m_name, &info);
    return info.transmitQueues;
}

/*!
    Returns the number of receive queues of the interface.
*/
int QTsnInterface::receiveQueueCount() const {
    InterfaceInfo info;
    interfaceInfo(m_name, &info);
    return info.receiveQueues;
}

/*!
    Returns the speed of the link in megabits per second, or -1 if the link is down or has no speed. On
    Zephyr it is the fastest speed the Ethernet driver supports, not the speed negotiated.
*/
qint64 QTsnInterface::linkSpeed() const {
    InterfaceInfo info;
    interfaceInfo(m_name, &info);
    return info.linkSpeed;
}

/*!
    Returns the index of the interface's PTP hardware clock, \e N of \c{/dev/ptpN} on Linux and 0 on
    Zephyr, or -1 if it has none.

    \sa clock()
*/
int QTsnInterface::clockIndex() const {
    InterfaceInfo info;
    interfaceInfo(m_name, &info);
    return info.clockIndex;
}

/*!
    Returns what the interface can do.
*/
QTsnInterface::Capabilities QTsnInterface::capabilities() const {
    InterfaceInfo info;
    Capabilities caps;
    if (!interfaceInfo(m_name, &info))
        return caps;
    if (info.softwareTimestamps)
        caps |= SoftwareTimestamps;
    if (info.transmitTimestamps)
        caps |= HardwareTransmitTimestamps;
    if (info.receiveTimestamps)
        caps |= HardwareReceiveTimestamps;
    if (info.offloads & OffloadScheduling)
        caps |= HardwareScheduling;
    if (info.offloads & OffloadCreditShaping)
        caps |= HardwareCreditShaping;
    if (info.offloads & OffloadLaunchTime)
        caps |= HardwareLaunchTime;
    if ((info.offloads & OffloadPreemption) || QtTsnPrivate::preemptionStatus(m_name, info).supported)
        caps |= FramePreemption;
    if (info.clockIndex >= 0)
        caps |= HardwareClock;
    if (info.transmitQueues > 1)
        caps |= MultipleQueues;
    return caps;
}

/*!
    Returns the interface's PTP hardware clock, which is not valid if it has none.
*/
QTsnClock QTsnInterface::clock() const { return QTsnClock::fromInterface(m_name); }

/*!
    \since 6.3
    Returns the state of the interface's frame preemption: whether it has a MAC merge layer, whether
    preemption is on, and whether the MAC preempts frames now, after verifying the link partner.
    An interface without preemption returns a status whose \c supported is \c false.

    \code
    const QTsnInterface::PreemptionStatus fp = nic.preemptionStatus();
    if (fp.enabled && !fp.active)
        qWarning() << "the link partner does not answer preemption's verify frames";
    \endcode

    On Zephyr the driver reports whether preemption is on and whether the link partner supports it;
    \c verification stays \c VerificationUnknown.

    \sa QTsnConfiguration::setFramePreemption()
*/
QTsnInterface::PreemptionStatus QTsnInterface::preemptionStatus() const {
    InterfaceInfo info;
    if (!interfaceInfo(m_name, &info))
        return PreemptionStatus();
    return QtTsnPrivate::preemptionStatus(m_name, info);
}

/*!
    Turns hardware timestamping of the interface on for frames it sends if \a transmit is \c true and
    for all frames it receives if \a receive is \c true, or off. Sockets then ask for the timestamps
    with QTsnUdpSocket::setTimestamping(). Needs \c CAP_NET_ADMIN; ptp4l sets the same for its own use.
    Returns \c false if the driver refuses.
*/
bool QTsnInterface::setHardwareTimestamping(bool transmit, bool receive) {
    m_errorString.clear();
    return QtTsnPrivate::setHardwareTimestamping(m_name, transmit, receive, &m_errorString);
}

/*!
    Replaces the interface's qdiscs with those of \a configuration and returns \c true, or returns
    \c false and sets errorString() if the configuration is not valid or the kernel refuses it. The
    interface name of \a configuration is not used; this interface is. A failure part way can leave
    the root qdisc in place without all of its children; reset() clears it.

    When the configuration turns frame preemption on, apply() first sets the interface's MAC merge
    layer, as \c{ethtool --set-mm} does, and fails if the interface has none. A configuration with
    preemption off leaves the MAC merge layer as it is.
*/
bool QTsnInterface::apply(const QTsnConfiguration &configuration) {
    m_errorString.clear();
    QTsnConfiguration c = configuration;
    c.setInterfaceName(m_name);
    const QStringList problems = c.validate();
    if (!problems.isEmpty()) {
        m_errorString = problems.join(QLatin1String("; "));
        return false;
    }
    InterfaceInfo info;
    if (!interfaceInfo(m_name, &info)) {
        m_errorString = QStringLiteral("%1: no such interface").arg(m_name);
        return false;
    }
    const int needed = c.queues().constLast().offset + c.queues().constLast().count;
    if (needed > info.transmitQueues) {
        m_errorString = QStringLiteral("%1 has %2 transmit queues; the configuration needs %3")
                            .arg(m_name)
                            .arg(info.transmitQueues)
                            .arg(needed);
        return false;
    }
    return applyConfiguration(c, m_name, info, &m_errorString);
}

/*!
    Removes the interface's root qdisc, so that the kernel's default takes over again, and turns frame
    preemption off if it is on. Returns \c true, or returns \c false and sets errorString(). Removing
    a qdisc that is not there succeeds.
*/
bool QTsnInterface::reset() {
    m_errorString.clear();
    InterfaceInfo info;
    if (!interfaceInfo(m_name, &info)) {
        m_errorString = QStringLiteral("%1: no such interface").arg(m_name);
        return false;
    }
    return resetConfiguration(m_name, info, &m_errorString);
}

/*!
    Returns the tc(8) commands that install \a configuration on its interface on Linux, as apply()
    does there, after the ethtool(8) command that turns frame preemption on when the configuration
    asks for it. They are the same on every platform, for documentation and logs.
*/
QStringList QTsnInterface::trafficControlCommands(const QTsnConfiguration &configuration) {
    return QtTsnPrivate::trafficControlCommands(configuration);
}

/*!
    Returns a description of the last error, or an empty string.
*/
QString QTsnInterface::errorString() const { return m_errorString; }
