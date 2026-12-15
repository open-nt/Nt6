// MIT License - see LICENSE
//
// Page about the nttsnplanner tool for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nttsnplanner.html
    \title nttsnplanner
    \ingroup tools
    \brief The TSN Planner: designing the gate schedule and streams of an interface, and checking them.

    \c nttsnplanner plans the time-sensitive networking of one network interface. It draws one cycle of the gate
    schedule, sizes the schedule from the streams it has to carry, checks the plan as it changes, and opens and saves
    the JSON that QTsnConfiguration reads on the device. It is built with Nt Widgets and Nt Tsn, so on Linux, and is
    installed with the other tools (\c nt6-tools). If TSN is new to you, read
    \l{Time-Sensitive Networking Explained} first.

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
        table, and hover over one to see its gates.
    \li \b{Gate Control List} has a row for each entry: its command (\c set, \c hold or \c release, the last two for
        frame preemption), its interval in microseconds, and a box for each class whose gate it opens.
    \li \b{Streams} lists what the network has to carry: a name, the destination and port, the socket priority, the
        period, the frame size, the frames each period and the latency limit. The class (from the priority map) and the
        bandwidth follow from them.
    \li \b{Interface} holds the rest of QTsnConfiguration: the interface, the number of traffic classes, the priority
        map, the queues, who runs the schedule, the cycle time and the base time. The link speed is what the planner
        works out frame times for; it is not saved.
    \li \b{tc Commands} shows the tc(8) commands that install the plan on Linux, as QTsnInterface::apply() does;
        File > Export tc Commands saves them as a shell script.
    \li \b{Problems} lists what QTsnConfiguration::validate() finds, and what the planner finds besides: a stream whose
        class has no window, a window too short for its frames and a guard band, and a stream that sends more than once
        a cycle and may wait between windows longer than its latency limit. Under it, each class's open time and the
        time its frames need.
    \endlist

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

    \section1 Command line

    \table
    \header \li Option \li Meaning
    \row \li \c file \li A TSN configuration to open.
    \row \li \c{--grab FILE} \li Save a picture of the window to \c FILE and exit.
    \endtable

    \sa {Using Nt Tsn}, QTsnConfiguration, QTsnSchedule
*/
