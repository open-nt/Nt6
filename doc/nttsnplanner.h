// MIT License - see LICENSE
//
// Page about the nttsnplanner tool for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nttsnplanner.html
    \title Using Nt TSN Planner
    \ingroup tools
    \brief The TSN Planner: designing the gate schedule and streams of an interface, and checking them.

    \image tools/nttsnplanner.svg The TSN Planner icon: three gate lanes and a clock on the teal hexagon of the Nt logo

    \c nttsnplanner plans the time-sensitive networking of one network interface. It draws one cycle of the gate
    schedule, sizes the schedule from the streams it has to carry, checks the plan as it changes, and opens and saves
    the JSON that QTsnConfiguration reads on the device. It is built with Nt Widgets and Nt Tsn, so on Linux, and has a
    package of its own, \c nt6-tsnplanner (\c{sudo apt install nt6-tsnplanner} or \c{sudo dnf install
    nt6-tsnplanner}; see \l{install.html}{Installing Nt}), which puts it in the desktop's menu as Nt TSN Planner; in
    the installer it is an option under Tools. It needs none of the development files. If TSN is new to you, read
    \l{Time-Sensitive Networking Explained} first, then \l{TSN Concepts}, which the planner also has built in as its
    TSN guide.

    \image tsn/nttsnplanner.png The TSN Planner: a 1 ms cycle with a window for the control loop, one for the camera and the rest for best effort, the gate control list below it and no problems

    \badcode
    nttsnplanner vehicle-eth0.json
    \endcode

    \section1 The window

    \list
    \li \b{The schedule} at the top shows one cycle, a row for each traffic class. A class's open windows are drawn in
        its colour; the darker part of each is what its streams' frames fill, and the share is printed by the class's
        name. The strip above names the entries with their lengths. Drag a line between two entries to move the
        boundary between them, in whole microseconds; the cycle keeps its length. Click an entry to select it in the
        table, and hover over one to see its gates. The mouse wheel, \b + and \b - zoom in and out around the
        pointer, and \b 0 shows the whole cycle again (View > Zoom In, Zoom Out, Whole Cycle, also with Ctrl).
        Zoomed in, Shift and the wheel or the scroll bar under the rows move along the cycle; zoomed out, the
        schedule repeats, up to four cycles, with a dashed line where each one starts.
    \li \b{Gate Control List} has a row for each entry: its command (\c set, \c hold or \c release, the last two for
        frame preemption), its interval in microseconds, and a box for each class whose gate it opens.
    \li \b{Streams} lists what the network has to carry: a name, the destination and port, the socket priority, the
        period, the frame size, the frames each period and the latency limit. The class (from the priority map) and the
        bandwidth follow from them.
    \li \b{Interface} holds the rest of QTsnConfiguration: the interface, the number of traffic classes, the priority
        map, the queues, who runs the schedule, the cycle time and the base time. The link speed is what the planner
        works out frame times for; it is not saved. The priority map is a grid, a row for each class and a column for
        each socket priority, with a dot in the class each priority goes to: click a cell to move that priority, and
        the streams that use it, to that class. Priorities that streams use are marked; the text line under the grid
        holds the same map as tc writes it. The queues are a grid too: a box for how many transmit queues each class
        has, and a column for each of the card's queues, marked in the colour of the class that owns it; the classes'
        queues follow on from each other. The card's own number of queues (\c{ethtool -l}) is only for checking, and
        is not saved: queues past it are marked \b{!} and listed as a problem. Under \b{Frame preemption}, tick
        \b{Preempt frames} and the classes that may be interrupted; with every class that has no streams
        preemptible, the windows of the express classes need only a fragment's guard band (see \l{Frame preemption}).
    \li \b{tc Commands} shows the tc(8) commands that install the plan on Linux, as QTsnInterface::apply() does, after
        the ethtool(8) command that turns frame preemption on when the plan uses it;
        File > Export tc Commands saves them as a shell script.
    \li \b{C++} shows the plan as a C++ header that builds it with QTsnConfiguration's setters, for a device that
        does not read JSON; File > Export C++ Header saves it (see \l{On a device without JSON}).
    \li \b{Diagnostics} checks the plan against this computer, or against a device that runs
        QTsnDiagnosticsServer (see \l{Checking a plan on the hardware}).
    \li \b{Problems} lists what QTsnConfiguration::validate() finds, and what the planner finds besides: a stream whose
        class has no window, a window too short for its frames and a guard band, and a stream that sends more than once
        a cycle and may wait between windows longer than its latency limit. Under it, each class's open time and the
        time its frames need.
    \endlist

    \image tsn/nttsnplanner-zoom.png The schedule zoomed in 6.5 times on the first 150 µs of the cycle: the control loop's 14 µs window and the camera's 105 µs window, with the scroll bar under the rows

    \image tsn/nttsnplanner-interface.png The Interface tab, with the priority map and queue grids

    \section1 The TSN guide

    Help > TSN Guide (\b F1) opens a guide to TSN beside the window, at the chapter about the tab that is showing: time
    and synchronisation, priorities and classes, gates, frame times and guard bands, streams and latency, TSN on Linux,
    a tutorial that plans a schedule step by step, checking a plan on the hardware, and a glossary. It is the same course as \l{TSN Concepts}.

    \image tsn/nttsnplanner-guide.png The TSN guide open at its chapter on gates and the gate control list, with the list of chapters beside it

    \section1 Sizing a schedule from the streams

    Schedule > Size from Streams replaces the schedule with one window for each class that carries streams, in class
    order, then one window for every other class to the end of the cycle. Each window is as long as its class's frames
    need on the link in one cycle (a stream that sends more often than the cycle needs room for every frame), plus a
    guard band of one full-size frame, 12.3 µs at 1 Gbit/s, rounded up to a microsecond. The cycle is the one set on
    the Interface page, or else the longest stream period. If the windows do not fit, the status bar says by how much.

    A schedule sized like this is a starting point. A stream that sends many times a cycle, such as a camera, has all
    of its frames sent in one window, so they wait in between; if its latency limit is shorter than that wait, the
    planner says so, and the fix is a shorter cycle or a second window for the class, made by adding an entry and
    dragging the boundaries.

    \section1 On the device

    Copy the saved JSON to the device and install it, on Linux or on Zephyr:

    \code
    QFile file(QStringLiteral("/etc/tsn/vehicle-eth0.json"));
    file.open(QIODevice::ReadOnly);
    QTsnInterface nic(QStringLiteral("eth0"));
    if (!nic.apply(QTsnConfiguration::fromJson(file.readAll())))
        qWarning() << nic.errorString();
    \endcode

    \section1 On a device without JSON

    A small device, such as a Zephyr board with no file system, can have the plan built into its program instead.
    File > Export C++ Header writes a header with one inline function, named after the plan's file
    (\c vehicle-eth0.json gives \c vehicleEth0TsnConfiguration()), that builds the same QTsnConfiguration with
    its setters, so the device needs neither the file nor a JSON parser:

    \code
    #include "vehicle-eth0.h"

    QTsnInterface nic(QStringLiteral("eth0"));
    if (!nic.apply(vehicleEth0TsnConfiguration()))
        qWarning() << nic.errorString();
    \endcode

    The header holds the whole plan: the classes, the priority map and queues, the schedule, launch times, shapers,
    frame preemption and the streams, whose priorities and periods the device's sockets and cycle timer use. It is
    made from the plan, so export it again after changing the plan, rather than editing it.

    \section1 Checking a plan on the hardware

    The Diagnostics tab measures what a plan depends on, on this computer or on a device, and lists what the
    measurements mean for the plan that is open, with QTsnDiagnostics::checkPlan():

    \list
    \li \b Inspect reads the interface (the offloads it has, its transmit queues, its clock and how fast that clock
        runs against the system clock) and the gPTP status.
    \li \b{Cycle Test} wakes a thread once a cycle of the plan, on the interface's clock, and shows how late each
        wake-up was as bars from 1 µs to over 1 ms, with the late ones in red, and how the late cycles bunch.
    \li \b{Talker Test} has a device send a datagram each cycle, with the priority of the plan's first stream, to
        this computer, which counts those lost or out of order and measures how evenly they arrived.
    \endlist

    The findings are sorted by severity: a problem (an offload the plan needs and the card lacks, more classes than
    queues, missed cycles, wake-ups later than the shortest window), a warning, or information. They are checked again
    when the plan changes. Save Report writes the plan, the measurements and the findings as one JSON file.

    A device takes part by running a QTsnDiagnosticsServer, which answers on UDP port 47480:

    \code
    QTsnDiagnosticsServer server;
    server.setInterfaceName(QStringLiteral("eth0"));
    server.listen(QHostAddress::AnyIPv4);
    \endcode

    The \c zephyr/tsn-probe example of the examples repository is such a firmware for Zephyr boards.

    \section1 Command line

    \table
    \header \li Option \li Meaning
    \row \li \c file \li A TSN configuration to open.
    \row \li \c{--grab FILE} \li Save a picture of the window to \c FILE and exit.
    \endtable

    \sa {TSN Concepts}, {Using Nt Tsn}, QTsnConfiguration, QTsnSchedule
*/
