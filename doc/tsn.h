// MIT License - see LICENSE
//
// Overview page about Nt Tsn for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-tsn.html
    \title Using Nt Tsn
    \ingroup guides
    \brief Time-sensitive networking: gPTP time, gate schedules, credit-based shapers and launch-time sockets on Linux.

    Time-sensitive networking (TSN) lets control loops, voice and video share one Ethernet network
    with ordinary traffic and still arrive on time. Every device keeps the same time with gPTP
    (IEEE 802.1AS); each port opens and closes a gate for each traffic class on a schedule that
    repeats every cycle (IEEE 802.1Qbv); classes of audio and video are spread out by credit-based
    shapers (IEEE 802.1Qav); and a frame can carry the moment it should leave. Nt Tsn gives an
    application all of that. Link with \c Nt::Tsn; it is Nt only, as Qt has no TSN support.

    \section1 The design: Qt plans, a real-time thread sends

    An event loop is late by however long it is busy, often milliseconds, while a TSN budget is
    measured in microseconds. So the time-critical path never goes through the event loop:

    \list
    \li \b{The control plane}, in the event loop: QTsnInterface reports what a NIC can do and
        installs a QTsnConfiguration (traffic classes, QTsnSchedule, QTsnCreditShaper, launch-time
        qdiscs), and QTsnMonitor watches clock offset and missed deadlines.
    \li \b{The data plane}, in a thread of its own with \c SCHED_FIFO, a CPU of its own and locked
        memory: QTsnCycleTimer wakes it at each cycle by a QTsnClock, and QTsnUdpSocket sends each
        frame with a launch time. Neither locks, allocates nor emits signals.
    \li Between the two, QTsnRingBuffer passes values without locks, and QTsnStatistics counts
        what the real-time thread did for the monitor to read.
    \endlist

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
    \row \li NVIDIA Jetson AGX Orin \li gPTP on the MGBE (10GbE) port with linuxptp. Its driver
             sets scheduled traffic through a private ioctl rather than tc, so Nt Tsn runs the
             schedule in software there.
    \endtable

    \section1 Plans

    This is the first stage, on Linux. Next come a Zephyr backend (NXP i.MX RT1170, and the
    Cortex-M7 of the i.MX 95) over Zephyr's gPTP and Ethernet Qav and Qbv, the configuration of TSN
    switches over NETCONF and YANG (802.1Qcc), tools to plan schedules and streams and to watch them
    run, and a backend for the TSN ioctl of the Jetson AGX Orin's \c nvethernet driver.

    \sa {Nt Tsn C++ Classes}
*/
