// MIT License - see LICENSE
//
// TSN concepts for the NDoc documentation: a course in the ideas behind a gate schedule (time, priorities and classes,
// gates, frame times and guard bands, streams and latency, Linux's taprio) with a worked example in nttsnplanner. The
// same chapters are built into nttsnplanner as its TSN guide (tools/nttsnplanner/guide). This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-tsn-concepts.html
    \title TSN Concepts
    \ingroup guides
    \brief A course in the ideas behind a TSN gate schedule, from clocks to tc commands, with a worked example.

    This page teaches what you need to plan and run a Time-Sensitive Networking (TSN) schedule: how devices agree on
    the time, how frames are sorted into traffic classes, how gates open and close on a timetable, how long frames
    take and why windows need guard bands, how streams and their latency limits decide a schedule, and how Linux runs
    it. It ends with a tutorial that plans a schedule step by step.

    Read \l{Time-Sensitive Networking Explained} first for the problem TSN solves, the family of standards and a
    glossary. The examples use \l{Using Nt TSN Planner}{\c nttsnplanner}, which has these chapters built in as its TSN guide: press \b F1 there
    to open the chapter about the tab you are working on. \l{Using Nt Tsn} shows how to do the same from an Nt
    application.

    \section1 Time and synchronisation

    A timetable only works if everyone's watch agrees. A gate schedule says "class 0 may send from 0 to 14 µs of
    every millisecond". If a talker and the switch it is connected to disagree about when a millisecond starts
    by even 20 µs, the talker sends while the switch's gate is closed, and the frame waits a whole cycle. So the
    first job of every TSN network is to give all devices the same time.

    \section2 gPTP (IEEE 802.1AS)

    The \b{generalized Precision Time Protocol} is a profile of IEEE 1588 PTP. One device, the \b{grandmaster},
    is chosen as the source of time (the best clock wins an election, the \e{best master clock algorithm}). It
    sends its time in \e{Sync} messages. Every link measures its own delay with \e{peer delay} messages, and
    every switch adds the time a Sync spent inside it, so each device can correct for the path. The result is
    typically agreement to within tens of nanoseconds across several hops.

    This precision needs \b{hardware timestamping}: the network card notes the exact moment a PTP frame passes
    the wire, instead of when software gets round to looking. Cards that do this have their own clock, the
    \b{PTP hardware clock} (PHC).

    \section2 Clocks on Linux

    \list
    \li \b{The PHC} lives on the network card (\c{/dev/ptp0} and so on). \c{ptp4l}, from the linuxptp project,
        runs gPTP and steers the PHC to the grandmaster's time. Run it with the gPTP profile, for example
        \c{ptp4l -i eth0 -f gPTP.cfg}.
    \li \b{The system clocks} live in the kernel. \c{phc2sys} copies the PHC's time to them, so that software
        and the kernel's own schedulers see the network's time.
    \li \b{CLOCK_TAI} is the system clock TSN uses. TAI (International Atomic Time) has no leap seconds, so a
        schedule never jumps; it is currently 37 seconds ahead of UTC. When the kernel itself runs the schedule
        (software scheduling), it reads CLOCK_TAI; when the card runs it (full offload), the card uses its PHC.
    \endlist

    Check that a card timestamps in hardware with \c{ethtool -T eth0}: look for \e{hardware-transmit},
    \e{hardware-receive} and a \e{PTP Hardware Clock} number.

    \section2 The base time

    The schedule repeats every cycle, but it must also start at an agreed moment, so that every device's cycles
    line up. That moment is the \b{base time}, in nanoseconds of TAI since 1970. The cycles start at the base
    time and at every whole number of cycles after it. If the base time is in the past, as it usually is, the
    schedule simply starts at the next of those moments; this is why a base time of 0 means "line up with whole
    cycles of TAI", which every device with the same cycle time agrees on without further coordination.

    In the planner, the base time is on the \b{Interface} tab. Leave it at 0 unless you need the cycles of
    different devices offset from each other, for example to let a frame travel one hop before the next switch
    opens its window.

    \section1 Priorities, traffic classes and queues

    Before a schedule can treat control frames differently from video, the network card has to tell them apart.
    That happens in three steps: a frame carries a \b{priority}, the priority picks a \b{traffic class}, and the
    class owns one or more \b{transmit queues}.

    \section2 Priority

    On Linux, every packet a program sends has a \b{socket priority}, a number from 0 to 15, set with the
    \c{SO_PRIORITY} socket option (see \l{TSN on Linux}{TSN on Linux}). On the wire, a VLAN-tagged frame carries
    a 3-bit \b{PCP} (Priority Code Point, 0 to 7) in its tag, so that switches can sort it too. A VLAN
    interface's \e{egress QoS map} turns socket priorities into PCP values.

    In the planner, each stream has a \b{Priority} on the \b{Streams} tab: the socket priority its program uses.

    \section2 Traffic classes

    A \b{traffic class} is a group of frames that are scheduled the same way. IEEE 802.1Q allows up to eight per
    port. Each class has its own gate in the schedule (see \l{Gates and the gate control list}{Gates}), its own
    row in the planner's schedule view, and its own colour. Use few classes: typically one for each kind of
    time-critical traffic, and one for everything else ("best effort").

    Set the number of classes with \b{Traffic classes} on the \b{Interface} tab.

    \section2 The priority map

    The \b{priority map} says which class each priority belongs to: sixteen numbers, the class of priority 0, of
    priority 1, and so on to 15. With three classes, a typical map is

    \badcode
    2 2 2 0 1 2 2 2 2 2 2 2 2 2 2 2
    \endcode

    which puts priority 3 in class 0, priority 4 in class 1 and everything else in class 2. A stream's class is
    not something you set on the stream: it follows from its priority and the map. To move a stream to another
    class, change its priority, or change where its priority goes in the map.

    On the \b{Interface} tab the map is a grid: a row for each class, a column for each priority, and a dot in
    the class each priority goes to. Click a cell to move that priority to that class. Columns marked • are
    priorities your streams use; hover over a cell to see which streams. The text line underneath holds the same
    map, in the form the tc command uses.

    Several priorities may share a class, but one priority cannot be in two classes. Keep the classes that carry
    critical streams for the priorities those streams use, and leave all the other priorities in the best-effort
    class, so that nothing else sneaks into a critical window.

    \image tsn/nttsnplanner-interface.png The Interface tab: the priority map grid sends priority 3 to class 0, priority 4 to class 1 and the rest to class 2, and the queue grid gives each class one of the card's four queues

    \section2 Queues

    A network card has several \b{transmit queues} (an Intel i225, for example, has four). Each class is given a
    range of them, written \c{count@offset}: \c{1@0 1@1 2@2} gives class 0 queue 0, class 1 queue 1, and class 2
    queues 2 and 3. A class needs at least one queue, and the ranges must not overlap. See how many queues a
    card has with \c{ethtool -l eth0}.

    On the \b{Interface} tab, \b{Queues} is a grid with a row for each class: set how many queues the class has in
    its box, and the columns show which of the card's queues it owns, in the class's colour. The classes' queues
    always follow on from each other, as Linux requires, so changing one class's count moves the ones after it. Set
    \b{The card has … transmit queues} to what \c{ethtool -l} reports; if the classes need more, the queues past the
    card's are marked \b{!} and the Problems list says so. That number is only for checking, and is not saved in the
    plan. The text line underneath holds the same queues in the \c{count@offset} form the tc command uses.

    Giving a class more than one queue helps when several programs or threads send its traffic, since each can have
    a queue of its own. One queue per class is enough to begin with.

    \section1 Gates and the gate control list

    IEEE 802.1Qbv, \e{scheduled traffic}, puts a \b{gate} in front of each traffic class's queues. When a
    class's gate is \b{open}, its frames may be sent; when it is \b{closed}, they wait. A timetable opens and
    closes the gates, and repeats every cycle. That timetable is the \b{gate control list} (GCL).

    \section2 The cycle

    The \b{cycle time} is how long the timetable takes before it repeats: 1 ms in the planner's example. Choose
    it from your streams: usually the period of the most frequent critical stream, or a common divisor of their
    periods, so that each stream sends at the same point in every cycle. A shorter cycle gives shorter waits but
    spends more of the link on guard bands (see \l{Frame times and guard bands}{Frame times and guard bands}).

    On the \b{Interface} tab, \b{Cycle time} fixes the cycle. Left at "sum of the entries", the cycle is as long
    as the entries together.

    \section2 Entries

    The gate control list is a list of \b{entries}, carried out in order, each for its \b{interval}. Each entry
    has a \b{gate mask}: one bit for each class, set if that class's gate is open during the entry. The
    planner's example has three entries:

    \table
    \header
        \li Entry
        \li Interval
        \li Gates open
        \li Mask
        \li Meaning
    \row
        \li 1
        \li 14 µs
        \li class 0
        \li 01
        \li only the control loop may send
    \row
        \li 2
        \li 105 µs
        \li class 1
        \li 02
        \li only the camera may send
    \row
        \li 3
        \li 881 µs
        \li class 2
        \li 04
        \li everything else
    \endtable

    The mask is written in hexadecimal: class 0 is 01, class 1 is 02, class 2 is 04, and classes 0 and 2
    together are 05. An entry may open several gates at once; frames of the open classes then compete by
    priority as usual.

    On the \b{Gate Control List} tab, each row is an entry: type its interval in microseconds, and tick the
    classes whose gates it opens. \b{Schedule ▸ Add Entry} and \b{Remove Entry} change the list.

    \section2 Commands

    Each entry also has a \b{command}. Usually it is \b{set} (\c{S}): set the gates to the mask. The other two
    belong to frame preemption (IEEE 802.1Qbu): \b{hold} (\c{H}) sets the gates and holds preemptable frames, so
    that express frames get the link, and \b{release} (\c{R}) sets the gates and lets preemptable frames go
    again. Use them only with frame preemption on (see \l{Frame preemption}).

    \section2 Reading the schedule view

    The picture at the top of the planner is one cycle of the gate control list:

    \list
    \li The \b{strip at the top} shows the entries, with their numbers and lengths. Click one to select it in
        the table.
    \li Each \b{row} is a traffic class. A pale block is a window, a time when the class's gate is open. The
        solid part at its start is how much of the window the class's streams fill; the percentage on the left says
        the same. Over 100% means the frames do not fit.
    \li The \b{lines} between entries can be dragged to move the boundary: one entry grows as its neighbour
        shrinks, in whole microseconds.
    \li \b{Zoom} with the mouse wheel, \b{+} and \b{−}, or the View menu; \b{0} shows the whole cycle again.
        Zoomed in, Shift and the wheel or the scroll bar move along the cycle. Zoomed out past one cycle, the
        schedule repeats, up to four cycles, with a dashed line where each one starts, which shows how the windows
        follow each other from one cycle into the next.
    \endlist

    \image tsn/nttsnplanner-cycles.png The schedule zoomed out to four cycles: the control loop's short window, the camera's window and best effort repeat every millisecond, with a dashed line where each cycle starts

    \section1 Frame times and guard bands

    Every window must be long enough for the frames it carries. This chapter is the arithmetic.

    \section2 How long a frame takes

    A frame takes \e{bits ÷ link speed} to send. Ethernet adds to every frame more than its payload: the
    preamble and start delimiter (8 bytes), the header (14), the VLAN tag (4), the frame check sequence (4) and
    the gap that must follow every frame (12). That is 42 bytes, which the planner adds to each stream's
    \b{Frame (bytes)}. At 1 Gbit/s one bit takes 1 ns, so one byte takes 8 ns:

    \table
    \header
        \li Frame
        \li On the wire
        \li 100 Mbit/s
        \li 1 Gbit/s
        \li 10 Gbit/s
    \row
        \li 128 bytes (a control message)
        \li 170 bytes
        \li 13.6 µs
        \li 1.36 µs
        \li 0.136 µs
    \row
        \li 1400 bytes (a video packet)
        \li 1442 bytes
        \li 115.4 µs
        \li 11.54 µs
        \li 1.154 µs
    \row
        \li 1522 bytes (the largest tagged frame)
        \li 1542 bytes*
        \li 123.4 µs
        \li 12.34 µs
        \li 1.234 µs
    \endtable

    * 1522 bytes already include the header, tag and check sequence, so only the preamble and gap are added.

    Set the speed the planner works with as \b{Link speed} on the \b{Interface} tab. It is only used for this
    arithmetic, and is not saved in the plan.

    \section2 Bandwidth

    A stream's \b{bandwidth} is the bits of its frames per second: frame bytes on the wire × 8 × frames per
    period ÷ the period. The Streams tab shows it in Mbit/s. A camera sending one 1400-byte frame every 125 µs
    uses 1442 × 8 ÷ 125 µs = 92.3 Mbit/s.

    \section2 The guard band

    A gate controls when a frame may \e{start}. Once started, a frame is sent to the end. Suppose the
    best-effort class starts a 1522-byte frame 5 µs before the control window opens: at 1 Gbit/s that frame runs
    7 µs into the control window, and the control frame waits for it. The protection is lost.

    The cure is a \b{guard band}: a time before each critical window in which no frame may start that would not
    finish in time. Cards that support 802.1Qbv work this out themselves for the frames in their queues, but the
    time is still lost from the link: in the worst case, a whole largest frame's time, 12.34 µs at 1 Gbit/s. The
    planner therefore sizes each window as the class's frames \e{plus} one guard band, and warns when a window
    is shorter than that.

    Guard bands are why very short cycles are expensive. At 1 Gbit/s with a 100 µs cycle and two critical
    windows, about a quarter of the link goes on guard bands alone. Frame preemption shrinks the guard band to the
    time of a short fragment, if the card and the switch both support it.

    \section2 Frame preemption

    With \b{frame preemption} (IEEE 802.1Qbu, with the MAC merge layer of 802.3br) the traffic classes are split
    into \b{express} and \b{preemptible} ones. When an express frame is waiting, the MAC stops a preemptible frame
    part way, sends the express frame, and then sends the rest of the preempted frame as another fragment. The
    receiving MAC puts the fragments back together, so nothing above the MAC notices.

    A frame cannot be cut just anywhere: the first fragment must be at least the \b{smallest fragment} (60 bytes
    by default, or 124, 188 or 252 if the other end needs larger ones) and at least 64 bytes must be left over. So
    an express frame waits for at most about 147 bytes instead of 1542: \b{1.18 µs} instead of \b{12.34 µs} at
    1 Gbit/s. In a 100 µs cycle with two critical windows, that gives back about a fifth of the link.

    In code, QTsnConfiguration::setFramePreemption() turns it on and names the preemptible classes, and
    QTsnInterface::preemptionStatus() says whether the MAC preempts now. In the planner, tick \b{Preempt frames}
    on the \b{Interface} tab and mark the preemptible classes; usually the best-effort ones, the classes without
    streams. The planner then sizes the windows of express classes with the shorter guard band, as long as every
    class without streams is preemptible. Preemption needs:

    \list
    \li \b{Full offload}: the MAC preempts frames, not the kernel.
    \li A card with a MAC merge layer, such as the NXP i.MX 95's ENETC or an Intel i226 (\c{ethtool --show-mm eth0}
        says whether it has one), and Linux 6.3 or newer.
    \li A link partner that supports it too. With verification the MAC sends verify frames first and only preempts
        once the other end answers.
    \endlist

    The commands then start with \c{ethtool --set-mm}, which turns the MAC merge layer on, and the taprio command gets
    an \c fp list with \c E (express) or \c P (preemptible) for each class.

    \section2 Putting it together

    For each class, the planner adds up the time the class's streams need in one cycle (each stream's frames ×
    the number of its periods that start in the cycle), adds a guard band for each window the class has, and
    compares that with the time the class's gate is open. The \b{Problems} list says when it does not fit, and
    the summary below it shows, for each class, how long its gate is open and how long its frames take.

    \section1 Streams, latency and sizing a schedule

    A schedule exists to carry \b{streams}: steady flows of frames from one talker to one or more listeners,
    such as a control loop, a camera or a sensor. Describe your streams first; the schedule follows from them.

    \section2 Describing a stream

    Each row of the \b{Streams} tab is a stream:

    \table
    \header
        \li Column
        \li Meaning
    \row
        \li Name
        \li Your name for it, used in warnings.
    \row
        \li Destination, Port
        \li Where its frames go: often a multicast group, so that several listeners can receive them.
    \row
        \li Priority
        \li The socket priority its program sends with, 0 to 15. With the priority map, this picks its class.
    \row
        \li Period (µs)
        \li How often it sends: 1000 for once a millisecond.
    \row
        \li Frame (bytes)
        \li The largest frame it sends, without the Ethernet overhead.
    \row
        \li Frames
        \li How many frames it sends each period.
    \row
        \li Latency limit (µs)
        \li The longest a frame may wait before it is sent; 0 for no limit.
    \row
        \li Class
        \li The traffic class it falls in, from its priority. It cannot be typed; see
            \l{Priorities, traffic classes and queues}{Priorities, traffic classes and queues}.
    \row
        \li Mbit/s
        \li The bandwidth it uses on the link.
    \endtable

    \section2 Period and cycle

    How a stream's period relates to the cycle matters:

    \list
    \li \b{Period equal to the cycle} (or a whole multiple of it): the stream sends once per cycle, and its
        program can time its frame to arrive just before the window. Nothing waits. This is the ideal: it is why the
        cycle is usually chosen as the period of the main control loop.
    \li \b{Period shorter than the cycle}: the stream sends several frames per cycle, but its class has only the
        windows the schedule gives it. Frames made between windows wait for the next one. Either give the class a
        window in each period (several entries per cycle), or check that the longest wait fits the latency limit.
    \endlist

    \section2 Latency

    The \b{latency} that matters here is the time from a frame being ready to its leaving the card. In a
    scheduled class it is at most the longest stretch of the cycle in which the class's gate is closed, plus the
    frame's own time. The planner works this out for each stream whose period is shorter than the cycle, and
    warns if it exceeds the stream's latency limit. Across a network, each hop adds its own wait and the link's
    propagation; if the switches' schedules are lined up with the talker's (the same cycle, base times offset by
    the hop delay), a frame finds every gate open as it arrives.

    \section2 Sizing a schedule from the streams

    \b{Schedule ▸ Size from Streams} (also on the toolbar) builds a schedule for you:

    \list 1
    \li For each class that carries a stream, in order of class, it makes one entry that opens only that class's
        gate. Its interval is the class's frames in one cycle, plus a guard band, rounded up to a whole microsecond.
    \li A last entry fills the rest of the cycle, open to every class that carries no stream (best effort).
    \li If the windows do not fit in the cycle, it says so in the status bar and leaves the schedule as it was.
    \endlist

    Size from the streams first, then adjust by hand: drag boundaries in the view, split a window into several
    entries for streams with short periods, or open best-effort gates in the critical windows when the critical
    streams leave room.

    \section2 The Problems list

    The list to the right checks the plan every time it changes. It reports what the TSN configuration itself
    gets wrong (such as a gate mask opening a class that does not exist, or queues that overlap), and what the
    planner works out: a stream whose class has no window, a window too short for its frames and guard band, and
    a stream that may wait longer than its latency limit. "No problems" means every stream fits.

    \section1 TSN on Linux

    On Linux, a gate schedule is installed on a network interface as a \b{queueing discipline} (qdisc) with the
    \c{tc} command. The \b{tc Commands} tab shows the commands for your plan; \b{File ▸ Export tc Commands}
    saves them as a shell script. Programs built with Nt can apply the same configuration directly with
    \c{QTsnInterface::apply()}.

    \section2 The taprio qdisc

    \b{taprio} (time-aware priority) is Linux's 802.1Qbv scheduler. A typical command from the planner:

    \badcode
    tc qdisc replace dev eth0 parent root handle 100 taprio num_tc 3 \
        map 2 2 2 0 1 2 2 2 2 2 2 2 2 2 2 2 queues 1@0 1@1 1@2 \
        base-time 0 sched-entry S 01 14000 sched-entry S 02 105000 \
        sched-entry S 04 881000 cycle-time 1000000 flags 0x2
    \endcode

    \table
    \header
        \li Part
        \li Meaning
        \li In the planner
    \row
        \li \c{num_tc 3}
        \li three traffic classes
        \li Interface: Traffic classes
    \row
        \li \c{map …}
        \li the class of each priority 0 to 15
        \li Interface: Priority map
    \row
        \li \c{queues 1@0 …}
        \li the queues of each class
        \li Interface: Queues
    \row
        \li \c{base-time 0}
        \li when the cycles start, in TAI nanoseconds
        \li Interface: Base time
    \row
        \li \c{sched-entry S 01 14000}
        \li an entry: command, gate mask in hexadecimal, interval in nanoseconds
        \li Gate Control List
    \row
        \li \c{cycle-time 1000000}
        \li the cycle, in nanoseconds
        \li Interface: Cycle time
    \row
        \li \c{flags 0x2}
        \li the offload mode
        \li Interface: Offload
    \endtable

    \section2 Offload modes

    \list
    \li \b{Software scheduling} (no flags, \c{clockid CLOCK_TAI}): the kernel opens and closes the gates with
        timers. It works with any card, but timer jitter of some microseconds blurs the edges of the windows. Good
        for learning and for testing a plan.
    \li \b{TxTime assist} (\c{flags 0x1} with a \b{TxTime delay}): the kernel works out when each frame may go
        and stamps it with a launch time; an \b{ETF} qdisc on each queue then hands the frame to the card, which
        sends it at that time. Needs a card with launch time support (such as an Intel i210).
    \li \b{Full offload} (\c{flags 0x2}): the card runs the gate control list itself from its PTP hardware
        clock, with nanosecond edges and no load on the processor. Needs a card and driver that support taprio
        offload (such as an Intel i225 or i226, and many system-on-chip Ethernet controllers). If the command fails
        with "Operation not supported", the card cannot do it.
    \endlist

    \section2 Applying and checking

    \list 1
    \li Synchronise the time first (see \l{Time and synchronisation}{Time and synchronisation}): \c{ptp4l} for
        the card's clock and, for software and TxTime modes, \c{phc2sys} for CLOCK_TAI.
    \li Run the commands as root, or with the \c{CAP_NET_ADMIN} capability.
    \li Check what is installed with \c{tc qdisc show dev eth0}, and the counters with
        \c{tc -s qdisc show dev eth0}.
    \li To go back to the default, \c{tc qdisc del dev eth0 root}.
    \endlist

    \section2 Sending with a priority

    The schedule only helps if each program's frames carry the right priority. In C or C++, before sending:

    \badcode
    int priority = 3;   // the control loop: class 0 through the map
    setsockopt(fd, SOL_SOCKET, SO_PRIORITY, &priority, sizeof priority);
    \endcode

    With Nt, \c{QTsnUdpSocket::setPriority()} does the same, and \c{QTsnUdpSocket} also sends with launch times.
    Priorities 7 and above need \c{CAP_NET_ADMIN}. To carry the priority on the wire for switches, send through
    a VLAN interface whose egress QoS map turns it into a PCP value, for example
    \c{ip link add link eth0 name eth0.10 type vlan id 10 egress-qos-map 3:3 4:4}.

    A program with a period equal to the cycle should time its sends to just before its window opens: wake on
    CLOCK_TAI with \c{clock_nanosleep()} at the base time plus the window's offset, plus a whole number of
    cycles. With ETF, it can instead stamp each frame with its exact launch time (\c{SO_TXTIME}).

    \section1 Tutorial: planning a schedule

    This walk-through builds the plan the planner opens with, from scratch, and then changes it. It takes about
    ten minutes. Start with \b{File ▸ New}.

    \section2 The system

    A vehicle's turret controller sends a 128-byte command every millisecond, and it must leave the card within
    250 µs. A driver's camera sends one 1400-byte packet every 125 µs (about 92 Mbit/s), and may wait up to 2
    ms. Everything else on the network, such as diagnostics, file transfers and video recording, is best effort.
    The link runs at 1 Gbit/s.

    \section2 Step 1: the interface

    \list 1
    \li On the \b{Interface} tab, type the interface name, for example \c{eth0}.
    \li Set \b{Traffic classes} to 3: class 0 for control, class 1 for the camera, class 2 for best effort.
    \li Set \b{Link speed} to 1000 Mbit/s and \b{Cycle time} to 1000 µs, the control loop's period.
    \endlist

    \section2 Step 2: the priority map

    Decide which priorities the programs will use: 3 for control, 4 for the camera. In the \b{Priority map}
    grid, click row \e{Class 0} in column 3, and row \e{Class 1} in column 4. Every other priority should be in
    class 2; the text line should read \c{2 2 2 0 1 2 2 2 2 2 2 2 2 2 2 2}.

    \section2 Step 3: the streams

    On the \b{Streams} tab, \b{Streams ▸ Add Stream} twice, and fill in:

    \list
    \li \b{turret control}: destination 239.0.0.1, port 7000, priority 3, period 1000, frame 128, frames 1,
        latency limit 250.
    \li \b{driver camera}: destination 239.0.0.10, port 5004, priority 4, period 125, frame 1400, frames 1,
        latency limit 2000.
    \endlist

    The \b{Class} column shows 0 and 1: the map is doing its job.

    \section2 Step 4: size the schedule

    Press \b{Size from Streams}. The planner works out:

    \list
    \li Control: one 170-byte frame per cycle, 1.36 µs, plus a 12.34 µs guard band: a \b{14 µs} window.
    \li Camera: eight frames per cycle (1000 ÷ 125), 8 × 11.54 µs = 92.3 µs, plus the guard band: a \b{105 µs}
        window.
    \li Best effort: the remaining \b{881 µs}.
    \endlist

    The schedule view shows the three windows. The control loop sends once per cycle and does not wait, so it
    has no latency warning; the camera's frames are made every 125 µs but its gate opens only once per cycle, so
    a frame may wait up to 895 µs. That is inside its 2 ms limit, so the Problems list is clear.

    \section2 Step 5: tighten the camera

    Suppose the camera's latency limit drops to 500 µs. Type 500 in its \b{Latency limit}: the Problems list now
    warns that it may wait 895 µs. To fix it, the camera needs a window at least every 500 µs:

    \list 1
    \li On the \b{Gate Control List} tab, add an entry, and arrange the entries as: control 14 µs (class 0),
        camera 53 µs (class 1), best effort 433 µs (class 2), camera 53 µs (class 1), best effort 447 µs (class 2).
    \li Each camera window must hold four frames (46.2 µs) and a guard band (12.3 µs): 59 µs. The Problems list
        says the class is short; widen both camera windows to 59 µs by dragging their boundaries in the view, and
        shorten the best-effort windows to keep the cycle at 1 ms.
    \endlist

    Zoom out with \b{−} to see several cycles: the camera's windows now come about every 500 µs, across the end
    of one cycle into the next as well.

    \section2 Step 6: deploy

    \list 1
    \li Choose the \b{Offload} your card supports (see \l{TSN on Linux}{TSN on Linux}).
    \li \b{File ▸ Save} keeps the plan as JSON, which Nt programs load with \c{QTsnConfiguration}.
    \li \b{File ▸ Export tc Commands} writes the shell script; run it on the device after \c{ptp4l} has
        synchronised the clock.
    \li Make each program send with its priority, and check the counters with \c{tc -s qdisc}.
    \endlist

    \sa {Time-Sensitive Networking Explained}, {Using Nt Tsn}, {Using Nt TSN Planner}
*/
