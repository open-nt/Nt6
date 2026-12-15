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

    apply() and reset() need \c CAP_NET_ADMIN, and the kernel must have the qdiscs (\c sch_taprio,
    \c sch_mqprio, \c sch_etf and \c sch_cbs). trafficControlCommands() gives the tc(8) commands that do
    the same, for a log or a script.

    \differences
    This class is part of Nt only; Qt has no TSN support. It needs Linux and works through rtnetlink;
    the queues of a qdisc that the configuration does not name keep the default qdisc.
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
    Returns the number of transmit queues of the interface.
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
    Returns the speed of the link in megabits per second, or -1 if the link is down or has no speed.
*/
qint64 QTsnInterface::linkSpeed() const {
    InterfaceInfo info;
    interfaceInfo(m_name, &info);
    return info.linkSpeed;
}

/*!
    Returns the index of the interface's PTP hardware clock, \e N of \c{/dev/ptpN}, or -1 if it has none.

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
    if (timestampingHasSoftware(info.timestamping))
        caps |= SoftwareTimestamps;
    if (timestampingHasHardwareTransmit(info.timestamping))
        caps |= HardwareTransmitTimestamps;
    if (timestampingHasHardwareReceive(info.timestamping))
        caps |= HardwareReceiveTimestamps;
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
    return sendRouteMessages(qdiscMessages(c, info.index), true, &m_errorString);
}

/*!
    Removes the interface's root qdisc, so that the kernel's default takes over again, and returns
    \c true, or returns \c false and sets errorString(). Removing a qdisc that is not there succeeds.
*/
bool QTsnInterface::reset() {
    m_errorString.clear();
    InterfaceInfo info;
    if (!interfaceInfo(m_name, &info)) {
        m_errorString = QStringLiteral("%1: no such interface").arg(m_name);
        return false;
    }
    return sendRouteMessages({deleteRootQdiscMessage(info.index)}, true, &m_errorString);
}

/*!
    Returns the tc(8) commands that install \a configuration on its interface, as apply() does.
*/
QStringList QTsnInterface::trafficControlCommands(const QTsnConfiguration &configuration) {
    return QtTsnPrivate::trafficControlCommands(configuration);
}

/*!
    Returns a description of the last error, or an empty string.
*/
QString QTsnInterface::errorString() const { return m_errorString; }
