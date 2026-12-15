// MIT License - see LICENSE
//
// Introduction to time-sensitive networking for the NDoc documentation, for readers new to TSN. This file holds only
// a documentation comment and is not part of the library.

/*!
    \page nt-tsn-introduction.html
    \title Time-Sensitive Networking Explained
    \ingroup guides
    \brief What TSN is, the problems it solves, its building blocks and the benefits of using it.

    Time-sensitive networking (TSN) is a set of IEEE 802.1 standards that make ordinary Ethernet
    deterministic. Data still travels in standard Ethernet frames over standard cables and switches,
    but every device shares one clock, and traffic that must arrive on time is given its own
    reserved slots on the wire. A control loop, a video stream, a voice call and a file transfer can
    then share one network, and the control loop still gets every frame through in a bounded time,
    every time.

    This page explains the ideas for readers who are new to TSN. \l{Using Nt Tsn} shows how to use
    them from an Nt application.

    \section1 The problem with ordinary Ethernet

    Ethernet is \e{best effort}. A switch forwards frames in the order they arrive, and when two
    frames want the same port at once, one waits in a queue. Most of the time the wait is tiny, but
    it changes from frame to frame (\e jitter), and under load it can grow without limit. That is fine
    for a web page or a file copy. It is not fine for:

    \list
    \li a control loop that must read a sensor and drive an actuator every millisecond;
    \li a camera feed to a driver's display, where a late frame is as bad as a lost one;
    \li voice and intercom, where delay and jitter make speech hard to follow;
    \li several sensors whose readings must be time-stamped against one clock to be fused.
    \endlist

    Giving important frames a higher priority (the 3-bit PCP field of an IEEE 802.1Q VLAN tag)
    helps, but it does not guarantee anything. A switch cannot stop a frame that has already started
    to leave a port, so a small urgent frame can always find a large frame in its way:

    \image tsn/head-of-line.svg A 64-byte control frame waiting 12.3 microseconds behind a 1500-byte frame, and the same frame leaving on time in a protected window

    A full-size frame takes about 12.3 µs to send at 1 Gbit/s (1500 bytes of payload plus 38 bytes of
    framing and gap). That wait can happen at every switch on the path, and bursts of other traffic
    add more. The result is a latency that is usually low but cannot be bounded, which is exactly
    what a real-time system cannot accept.

    The traditional answer was a separate network for each job: a fieldbus such as CAN or MIL-STD-1553
    for control, a video network, an audio network and an IT network. That means more cables, more
    connectors, more weight and more boxes to maintain.

    \section1 What TSN adds

    TSN keeps Ethernet and adds four things to it:

    \list 1
    \li \b{A shared sense of time.} Every device's clock is synchronized to within a fraction of a
        microsecond, so "send at 10:00:00.000250" means the same instant everywhere.
    \li \b{Scheduling.} Each port opens and closes a gate for each class of traffic on a timetable
        that repeats every cycle, so time-critical frames have the wire to themselves when they need it.
    \li \b{Shaping.} Streams of audio and video are spread out evenly, so they cannot flood a link
        and starve everything else.
    \li \b{Reliability and policing.} Critical streams can be sent twice over separate paths, and
        frames that break their contract are dropped at the edge before they disturb others.
    \endlist

    None of this changes how ordinary traffic works. Best-effort traffic keeps flowing in whatever
    time the schedule leaves free.

    \section1 Benefits

    \table
    \header \li Benefit \li What it means in practice
    \row \li Bounded latency and low jitter
         \li A frame in a scheduled class arrives within a known worst-case time, cycle after cycle,
             however busy the rest of the network is. Control loops can be closed over the network.
    \row \li One converged network
         \li Control, video, voice, sensors and IT share one set of cables and switches. On a vehicle
             or an aircraft that saves weight, space, power and connectors, and simplifies upgrades.
    \row \li Open standards
         \li TSN is IEEE 802.1, so devices and switches from different vendors work together, without
             the lock-in of a proprietary fieldbus.
    \row \li Ethernet bandwidth
         \li Gigabit and faster links carry high-definition video and many sensors at once, far
             beyond what CAN or 1553 offer, with deterministic behaviour kept.
    \row \li One clock everywhere
         \li Every sensor reading and video frame can carry a timestamp from the same clock, which
             sensor fusion, recording and replay depend on.
    \row \li Graceful mixing
         \li Critical and non-critical traffic coexist. Adding a new best-effort service does not
             disturb the time-critical ones, because their windows are reserved.
    \endtable

    \section1 The building blocks

    TSN is a family of standards. A system uses the ones it needs:

    \table
    \header \li Standard \li Name \li What it does \li In Nt Tsn
    \row \li IEEE 802.1AS \li gPTP, generalized Precision Time Protocol
         \li Synchronizes every device's clock to a grandmaster clock.
         \li QTsnClock reads the result, and QTsnTimeSync the state of the protocol (port state, grandmaster,
             offset); ptp4l and phc2sys run the protocol on Linux.
    \row \li IEEE 802.1Q \li Priorities and traffic classes
         \li Sorts frames into up to eight traffic classes, each with its own queue.
         \li QTsnConfiguration (priority map, queues), QTsnUdpSocket::setPriority().
    \row \li IEEE 802.1Qbv \li Time-aware shaper (scheduled traffic)
         \li Opens and closes each class's gate on a repeating timetable.
         \li QTsnSchedule, installed by QTsnInterface as \c taprio.
    \row \li IEEE 802.1Qav \li Credit-based shaper
         \li Spreads audio and video streams out to their reserved bandwidth.
         \li QTsnCreditShaper, installed as \c cbs.
    \row \li Launch time \li Per-frame transmit time (Linux \c SO_TXTIME and \c etf)
         \li Holds each frame until the exact moment it should leave.
         \li QTsnUdpSocket::writeDatagram() with a launch time.
    \row \li IEEE 802.1Qbu, 802.3br \li Frame preemption
         \li Lets an urgent frame interrupt a large one and resume it afterwards.
         \li QTsnConfiguration::setFramePreemption() and QTsnInterface::preemptionStatus(), with the gate
             commands \c SetAndHold and \c SetAndRelease of QTsnSchedule.
    \row \li IEEE 802.1Qci \li Per-stream filtering and policing
         \li Drops frames that break their stream's contract, at the switch they enter.
         \li QTsnStreamFilter, installed by QTsnConfiguration::setStreamFilters() on the ingress port.
    \row \li IEEE 802.1CB \li Frame replication and elimination (FRER)
         \li Sends critical frames over two paths and discards the duplicate copy.
         \li QTsnRedundantUdpSocket, for UDP streams.
    \row \li IEEE 802.1Qcc \li Stream reservation and configuration
         \li Describes streams and the central configuration of switches (CNC and CUC).
         \li QTsnStream describes streams; switch configuration is planned.
    \endtable

    \section2 Time synchronization (802.1AS)

    One device on the network is the \e grandmaster, chosen automatically by the best master clock
    algorithm. Every other device measures the delay of each link and corrects its own clock to the
    grandmaster's, hop by hop. Network cards that support TSN have a \e{PTP hardware clock} and stamp
    each frame with it as it passes the wire, which is what makes sub-microsecond accuracy possible.

    On Linux, \c ptp4l runs gPTP and keeps the card's hardware clock (\c{/dev/ptp0}) in step with
    the grandmaster, and \c phc2sys keeps the system's clock in step with the card. TSN uses TAI,
    atomic time without leap seconds, so that no cycle ever repeats or skips a second.

    \section2 Traffic classes and priorities (802.1Q)

    Every frame belongs to a \e{traffic class}. On a Linux host, the application gives its socket a
    priority, and the interface's \e{priority map} turns that priority into a traffic class. Each
    class has one or more hardware queues on the network card. Across the network, the class travels
    with the frame as the PCP of its VLAN tag, so each switch can put it in the right queue too.

    \section2 Scheduled traffic (802.1Qbv)

    Each queue of a port has a \e gate. A frame can leave only while its gate is open. The \e{gate
    control list} is a short list of entries, each saying which gates are open and for how long; the
    list repeats every \e cycle, starting from a \e{base time} that all devices share:

    \image tsn/gate-schedule.svg A 1 ms cycle: class 0 open for 100 microseconds, class 1 for 300, class 2 for 600, repeating

    Because every device has the same time and the same schedule, the windows line up along the
    path: a control frame sent at the start of its window finds the window open at the next switch
    too. Just before a protected window, a \e{guard band} stops a large frame from starting if it could
    not finish in time; frame preemption shortens that guard band by interrupting the large frame.

    The schedule can run in software, where the kernel opens and closes the gates with an accuracy
    of tens of microseconds, or in the network card itself, accurate to tens of nanoseconds.

    \section2 Credit-based shaping (802.1Qav)

    Audio and video arrive in bursts, but they need a steady share of the link rather than exact
    instants. A credit-based shaper gives a class \e credit while its frames wait, at the \e{idle
    slope} (its reserved bandwidth), and takes credit away while it sends, at the \e{send slope}. The
    class may only send while its credit is zero or positive. The effect is that a stream never takes
    more than its share, and its bursts are smoothed out so that other classes are not starved.

    \section2 Launch time

    With a launch time, the application decides the exact moment each frame leaves. It hands the
    frame to the kernel a little early, with the time attached; the kernel (the \c etf qdisc) or the
    card holds it until then. Launch time removes the jitter of the application and the operating
    system from the path: however late the thread runs, within its margin, the frame leaves on time.

    \section2 Configuration models (802.1Qcc)

    A TSN network has to be configured as a whole: streams declared, paths chosen, schedules computed
    and pushed to every port. IEEE 802.1Qcc describes three models: fully distributed, where devices
    reserve bandwidth among themselves; a centralized network with distributed users, where a
    \e{Centralized Network Configuration} (CNC) computes schedules for the switches; and fully
    centralized, where a \e{Centralized User Configuration} (CUC) also gathers the streams of the
    end stations. Nt Tsn configures the end station today, from a plan such as a planning tool or a
    CNC would produce.

    \section1 A worked example

    Take a vehicle with a 1 Gbit/s network and three kinds of traffic:

    \list
    \li a control loop: one 128-byte frame every millisecond, which must arrive within 250 µs;
    \li a camera: one 1400-byte frame every 125 µs, about 92 Mbit/s;
    \li everything else: maps, logs, software updates, as fast as possible.
    \endlist

    Choose a cycle of 1 ms, the period of the control loop. Give class 0 (control) a window of
    100 µs at the start of each cycle, class 1 (video) 300 µs, and class 2 (everything else) the
    remaining 600 µs. The control frame needs about 1.4 µs on the wire and the eight video frames of
    each cycle about 92 µs, so both fit with room to spare, and QTsnConfiguration::validate() checks
    exactly that. The control frame is sent with a launch time at the start of its window, so it
    leaves at the same instant every millisecond and nothing else can be in its way. The camera can
    also be given a credit-based shaper, so its bursts are spread out within its share. Best-effort
    traffic uses 60 % of every cycle and never notices the rest.

    \section1 Where TSN is used

    TSN grew out of Audio Video Bridging (AVB), used in professional audio. It is now used in
    automotive networks, industrial automation and robotics, power substations, aircraft, and
    military land vehicles, where open, Ethernet-based electronic architectures replace a collection
    of separate buses with one deterministic network.

    \section1 Glossary

    \table
    \header \li Term \li Meaning
    \row \li Base time \li The instant, by the network's time, at which a schedule's first cycle starts.
    \row \li Cycle \li The period after which a gate schedule repeats.
    \row \li Gate control list \li The entries of a schedule: which gates are open, and for how long.
    \row \li gPTP \li The time-synchronization protocol of TSN, IEEE 802.1AS.
    \row \li Grandmaster \li The clock that every other clock of the network follows.
    \row \li Guard band \li Time before a protected window in which no new large frame may start.
    \row \li Jitter \li The variation of latency from one frame to the next.
    \row \li Launch time \li The time at which a frame should leave the network card.
    \row \li PCP \li Priority Code Point: the 3-bit priority in a VLAN tag.
    \row \li PTP hardware clock \li A clock on the network card, which timestamps frames on the wire.
    \row \li Stream \li Traffic with a known period, size and latency, from a talker to listeners.
    \row \li TAI \li International Atomic Time: like UTC, but without leap seconds.
    \row \li Traffic class \li A class of frames that share a queue, a gate and a shaper.
    \endtable

    \sa {TSN Concepts}, {Using Nt Tsn}, {Using Nt TSN Planner}, {Nt Tsn C++ Classes}
*/
