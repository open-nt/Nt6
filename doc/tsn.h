// MIT License - see LICENSE
//
// Overview page about Nt Tsn for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-tsn.html
    \title Using Nt Tsn
    \ingroup guides
    \brief Time-sensitive networking: gPTP time, gate schedules, shapers, frame preemption, stream filters, redundancy and launch-time sockets.

    Time-sensitive networking (TSN) lets control loops, voice and video share one Ethernet network
    with ordinary traffic and still arrive on time. Every device keeps the same time with gPTP
    (IEEE 802.1AS); each port opens and closes a gate for each traffic class on a schedule that
    repeats every cycle (IEEE 802.1Qbv); classes of audio and video are spread out by credit-based
    shapers (IEEE 802.1Qav); and a frame can carry the moment it should leave. Long frames can be
    interrupted for urgent ones (frame preemption, IEEE 802.1Qbu and 802.3br), arriving streams are
    held to their windows and rates (per-stream filtering and policing, IEEE 802.1Qci), and a stream
    can be sent over two paths at once so that losing one costs nothing (frame replication and
    elimination, IEEE 802.1CB). Nt Tsn gives an application all of that, on Linux and on Zephyr. Link with \c Nt::Tsn; it is Nt only, as Qt
    has no TSN support.

    New to TSN? \l{Time-Sensitive Networking Explained} introduces the ideas, the standards and
    their benefits before this page puts them to work.

    \section1 Architecture

    A TSN application has two very different jobs. Planning, configuring and watching the network
    can take milliseconds and fits naturally in Qt's event loop. Sending a frame at the right moment
    of each cycle cannot: an event loop is late by however long it is busy, often milliseconds, while
    a TSN window is measured in microseconds. Nt Tsn therefore splits an application into a control
    plane and a data plane, joined by structures that need no locks:

    \image tsn/architecture.svg The application on top; the control plane in the event loop and the data plane in a real-time thread side by side; the Linux kernel's qdiscs and PTP clock below them; the network interface at the bottom

    \section2 The control plane

    The control plane runs in the event loop, with signals and slots as usual.

    \list
    \li QTsnConfiguration is the plan for one interface: how many traffic classes, which socket
        priority goes to which class, which hardware queues each class uses, the gate schedule
        (QTsnSchedule), launch-time and credit-based shaping (QTsnCreditShaper) per class, and the
        streams (QTsnStream) it was planned for. It also says which classes are preemptible, the
        largest frame of each class, and the filters (QTsnStreamFilter) that police arriving
        streams. It reads and writes JSON, so a planning tool can produce it, and YANG
        (toYang(), fromYang()) for a TSN bridge configured over NETCONF or RESTCONF; validate()
        checks it before it reaches the kernel, including whether each stream fits its windows.
    \li QTsnInterface reports what a network card can do (queues, link speed, hardware timestamps,
        PTP hardware clock) and apply() installs a configuration: it replaces the root qdisc with
        \c taprio (or \c mqprio without a schedule) and adds \c etf and \c cbs to the queues that
        need them, over rtnetlink. Depending on QTsnConfiguration::Offload, the kernel or the card
        runs the schedule. It also turns on the MAC merge layer for frame preemption and installs
        the stream filters on the ingress side, and preemptionStatus() reports whether the link
        partner agreed to preemption.
    \li QTsnTimeSync asks the gPTP daemon (ptp4l on Linux, the gPTP stack on Zephyr) whether the
        clock is synchronised: the port state, the grandmaster, the offset from it and the path
        delay.
    \li QTsnMonitor samples what the real-time thread reports, the offset between the card's
        clock and the system's and, with a QTsnTimeSync, the gPTP status, and emits signals when
        deadlines are missed, the clocks drift, synchronisation is lost or the grandmaster changes.
    \li QTsnDiagnostics inspects an interface, measures how late a cycle timer wakes and checks a
        configuration against what it found. QTsnDiagnosticsServer answers its requests over UDP
        on a device, and QTsnDiagnosticsClient sends them; the Diagnostics tab of
        \l{Using Nt TSN Planner}{Nt TSN Planner} is such a client.
    \endlist

    \section2 The data plane

    The data plane is a thread of the application's own, with a real-time policy (\c SCHED_FIFO),
    a CPU of its own and its memory locked, so that nothing else delays it. Its classes take no
    locks, make no allocations when sending and emit no signals.

    \list
    \li QTsnClock reads the network's time: the system's TAI clock, which phc2sys keeps in step,
        or a card's PTP hardware clock directly.
    \li QTsnCycleTimer sleeps until the next cycle of the schedule, optionally a little early,
        and counts how late it woke and any cycles it had to skip.
    \li QTsnUdpSocket sends each datagram with a priority, which chooses its traffic class, and a
        launch time, at which the kernel or the card sends it. QTsnSchedule::nextGateOpen() gives
        the start of the next window to use as that time. Received datagrams come with the time
        they arrived, and with transmit timestamps the socket reports when each datagram left.
    \li QTsnRedundantUdpSocket sends each datagram over two or more paths with a sequence number,
        and QTsnSequenceRecovery passes the first copy of each and drops the rest (802.1CB), so a
        stream survives the loss of a path.
    \endlist

    \section2 Between the two

    QTsnStatistics is a set of atomic counters that the real-time thread writes and QTsnMonitor
    reads. QTsnRingBuffer carries values, such as samples for a plot or commands from the user
    interface, from one thread to the other without locks; use one buffer for each direction.

    \section2 The platform layer

    Everything that depends on the operating system sits behind one private interface: clocks,
    interface queries, installing a configuration and the socket options. The same application code
    runs on both platforms:

    \table
    \header \li Part \li Linux \li Zephyr (\c CONFIG_NT_TSN)
    \row \li Network time
         \li \c CLOCK_TAI, kept in step by ptp4l and phc2sys, or a NIC's \c{/dev/ptpN}
         \li The Ethernet driver's PTP clock, kept in step by Zephyr's gPTP
    \row \li Installing a configuration
         \li tc qdiscs (taprio, mqprio, etf, cbs) over rtnetlink; a schedule runs in software or in the NIC
         \li The driver's 802.1Qbv, 802.1Qav and TXTIME offloads, through Ethernet management requests;
             no software scheduler
    \row \li Priority map
         \li Set by the configuration
         \li Fixed when Zephyr is built (\c CONFIG_NET_TC_TX_COUNT); apply() checks it
    \row \li Launch time
         \li \c SO_TXTIME by \c CLOCK_TAI, with drop reports
         \li \c SO_TXTIME by the PTP clock, on drivers with \c ETHERNET_TXTIME; no drop reports
    \row \li Frame preemption
         \li \c fp in taprio or mqprio, and the MAC merge layer through ethtool's netlink
         \li The driver's 802.1Qbu offload (\c ETHERNET_QBU), on the i.MX RT1180 and i.MX 95 NETC switch
    \row \li Largest frame of a class
         \li taprio's \c max-sdu
         \li Refused: no driver offers it
    \row \li Stream filters (802.1Qci)
         \li \c clsact with \c flower filters and the \c gate and \c police actions, offloaded where the switch can
         \li Refused: Zephyr has no API for them
    \row \li gPTP status
         \li ptp4l's management messages over its Unix socket
         \li Zephyr's gPTP stack
    \row \li Transmit timestamps
         \li \c SO_TIMESTAMPING from the error queue
         \li Refused: Zephyr's sockets have no error queue
    \row \li Source \li \c{src/tsn/*_linux.cpp} \li \c{src/zephyr/qtsnplatform_zephyr.cpp}
    \endtable

    \l{Nt on Zephyr} has the Kconfig options.

    \section1 Configuring an interface

    A configuration is usually loaded from JSON that a planning tool wrote, checked, and applied:

    \code
    QFile file(QStringLiteral("/etc/astute/tsn-eth0.json"));
    file.open(QIODevice::ReadOnly);
    QString error;
    const QTsnConfiguration config = QTsnConfiguration::fromJson(file.readAll(), &error);
    for (const QString &problem : config.validate())
        qWarning() << problem;

    QTsnInterface nic(config.interfaceName());
    if (!nic.apply(config))                      // needs CAP_NET_ADMIN
        qWarning() << nic.errorString();
    qInfo().noquote() << QTsnInterface::trafficControlCommands(config).join(QLatin1Char('\n'));
    \endcode

    apply() replaces the root qdisc with \c taprio (or \c mqprio without a schedule) and adds
    \c etf and \c cbs qdiscs on the queues that ask for them, over rtnetlink. The kernel's own
    message comes back in errorString() when it refuses, for example an offload the driver lacks.
    Run ptp4l on the interface and phc2sys to keep the system's TAI clock in step with it.

    To hand the same plan to a TSN switch, write it with toYang() and send it with QRestconfClient::patch()
    (see \l{Using Nt Restconf}), or, through QYangContext::toXml(), with QNetconfClient::editConfig()
    (see \l{Using Nt Netconf}); the gate schedule, the largest frames, the priority map and which
    priorities are preemptible go in the IEEE 802.1Q modules.

    \section1 The real-time loop

    \code
    QTsnStatistics statistics;
    QTsnUdpSocket socket;
    socket.bind(QHostAddress::AnyIPv4, 0);
    socket.bindToInterface(QStringLiteral("eth0"));
    socket.setPriority(3);                                   // traffic class 0 by the priority map
    socket.setLaunchTime(QTsnClock(), QTsnUdpSocket::ReportErrors);

    std::thread rt([&] {                                     // give it SCHED_FIFO and a CPU of its own
        QTsnCycleTimer timer;
        timer.setCycleTime(config.schedule().effectiveCycleTime());
        timer.setBaseTime(config.schedule().baseTime());
        timer.setPhaseOffset(-200000);                       // wake 200 us early
        timer.setStatistics(&statistics);
        for (;;) {
            const qint64 cycle = timer.waitForNextCycle();
            const qint64 launch = config.schedule().nextGateOpen(0, cycle);
            if (socket.writeDatagram(frame, size, group, 7000, launch) > 0)
                statistics.recordSent();
            statistics.recordLaunchTimeErrors(static_cast<quint64>(socket.takeLaunchTimeErrors()));
        }
    });

    QTsnMonitor monitor;                                     // in the event loop
    monitor.setStatistics(&statistics);
    monitor.setClock(QTsnClock::fromInterface(QStringLiteral("eth0")));
    monitor.start();
    \endcode

    \section1 Hardware

    Any multi-queue NIC runs a schedule in software, accurate to tens of microseconds. For more,
    the NIC must do it:

    \table
    \header \li Hardware \li What Nt Tsn uses
    \row \li Intel i210 \li gPTP, launch time (\c etf with \c offload) and \c cbs offload;
             \c TxTimeAssist for the schedule.
    \row \li Intel i225, i226 \li gPTP and the whole schedule in hardware: \c FullOffload.
    \row \li NXP i.MX 95 (NETC) \li gPTP, and \c taprio and \c cbs offloaded to the ENETC ports
             and the NETC switch, on the Cortex-A55 under Linux: \c FullOffload.
    \row \li NXP i.MX RT1170, Zephyr \li gPTP on its ENET controllers with Zephyr's gPTP; the
             schedule is kept by the real-time thread, as Zephyr 4.5's driver offloads none of
             802.1Qbv, 802.1Qav or launch time.
    \row \li NXP i.MX RT1180, i.MX 95 (Cortex-M), Zephyr \li 802.1Qbv on the DSA ports of the NETC
             switch (\c CONFIG_NET_QBV).
    \row \li NXP i.MX 95 (NETC), Linux \li Also frame preemption on the ENETC ports and the switch, and
             stream filters offloaded to the switch (\c hardwareOnly filters).
    \row \li Microchip LAN966x, LAN969x \li gPTP, \c taprio and \c cbs offload, frame preemption and
             stream filters with gates and policers through the switch's Linux driver: \c FullOffload.
    \row \li NVIDIA Jetson AGX Orin \li gPTP on the MGBE (10GbE) port with linuxptp. Its driver
             sets scheduled traffic through a private ioctl rather than tc, so Nt Tsn runs the
             schedule in software there.
    \endtable

    \section1 Plans

    Linux and Zephyr are done, with frame preemption, stream filters, frame replication and
    elimination, gPTP status, transmit timestamps and YANG, which \l{Using Nt Restconf}{Nt Restconf} or
    \l{Using Nt Netconf}{Nt Netconf} sends to a switch. Next come a raw Ethernet socket for IEEE 1722 streams, and a backend for the TSN
    ioctl of the Jetson AGX Orin's \c nvethernet driver.

    \sa {Time-Sensitive Networking Explained}, {TSN Concepts}, {Nt Tsn C++ Classes}
*/
