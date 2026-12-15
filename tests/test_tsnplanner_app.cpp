// MIT License - see LICENSE
//
// Tests for nttsnplanner on the offscreen platform: the planner's arithmetic (demand, guard band, sizing a schedule,
// moving a boundary, the windows of a class, the latency warning), and the window: the example plan, editing the gate
// control list and the streams, dragging a boundary in the schedule view, zooming it, sizing from the streams, the
// settings, the priority map and queue grids, frame preemption and its shorter guard band, the problems list and the tc
// commands, the C++ header for devices that do not read JSON (compiled into this test from tests/data), the TSN guide,
// and saving and opening the JSON.
#include "guidewindow.h"
#include "mainwindow.h"
#include "planner.h"
#include "scheduleview.h"

#include <QtCore/QtCore>
#include <QtGui/QtGui>
#include <QtWidgets/QtWidgets>

#include <cstdio>

using namespace NtTsnPlannerApp;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

// A plan that uses every part of QTsnConfiguration, for the C++ header: a hold command, a base time past 32 bits, a
// launch time, an offloaded shaper, preemption, and streams with a listener, a VLAN, several frames a period and a
// name that needs escaping.
QTsnConfiguration richConfiguration() {
    QTsnConfiguration c;
    c.setInterfaceName(QStringLiteral("eth1"));
    c.setTrafficClassCount(3);
    QList<int> map(16, 2);
    map[3] = 0;
    map[4] = 1;
    c.setPriorityMap(map);
    c.setQueues({{1, 0}, {1, 1}, {2, 2}});
    c.setOffload(QTsnConfiguration::FullOffload);
    QTsnSchedule s;
    s.setBaseTime(Q_INT64_C(1765750000000000123));
    s.setCycleTime(1000000);
    s.setCycleTimeExtension(5000);
    s.appendEntry(0x1, 100000, QTsnSchedule::SetAndHold);
    s.appendEntry(0x2, 300000, QTsnSchedule::SetAndRelease);
    s.appendEntry(0x4, 600000);
    c.setSchedule(s);
    c.setLaunchTimes({{0, 150000, true, true}});
    QTsnStream control(QStringLiteral("control \"loop\" \\ 1"), QHostAddress(QStringLiteral("239.0.0.1")), 7000, 3,
                       1000000, 128);
    control.setMaxLatency(250000);
    QTsnStream video(QStringLiteral("vidéo"), QHostAddress(QStringLiteral("239.0.0.10")), 5004, 4, 125000, 1400);
    video.setRole(QTsnStream::Listener);
    video.setVlanId(3);
    video.setFramesPerPeriod(2);
    c.setStreams({control, video});
    QTsnCreditShaper shaper = QTsnCreditShaper::forStreams({video}, 1000);
    shaper.setOffloaded(true);
    c.setCreditShaper(1, shaper);
    QTsnConfiguration::FramePreemption fp;
    fp.enabled = true;
    fp.verify = false;
    fp.verifyTime = 20;
    fp.minimumFragmentSize = 188;
    fp.preemptibleClasses = {2};
    c.setFramePreemption(fp);
    return c;
}

} // namespace

// What the planner wrote for richConfiguration(): set NT_TSNPLANNER_UPDATE=1 to write it again.
#include "tsnplanner_rich_plan.inc"

namespace {

void testCppHeader() {
    CHECK(cppFunctionName(QStringLiteral("/plans/vehicle-eth0.json")) == QStringLiteral("vehicleEth0TsnConfiguration"));
    CHECK(cppFunctionName(QStringLiteral("Line 3 .json")) == QStringLiteral("line3TsnConfiguration"));
    CHECK(cppFunctionName(QStringLiteral("2024.json")) == QStringLiteral("plan2024TsnConfiguration"));
    CHECK(cppFunctionName(QString()) == QStringLiteral("tsnConfiguration"));

    const QTsnConfiguration rich = richConfiguration();
    const QString header =
        cppHeader(rich, QStringLiteral("richTsnConfiguration"), QStringLiteral("the planner's test"));
    if (qEnvironmentVariableIsSet("NT_TSNPLANNER_UPDATE")) {
        QFile out(QStringLiteral(NT_TSNPLANNER_RICH_PLAN));
        CHECK(out.open(QIODevice::WriteOnly) && out.write(header.toUtf8()) > 0);
    }
    QFile golden(QStringLiteral(NT_TSNPLANNER_RICH_PLAN));
    CHECK(golden.open(QIODevice::ReadOnly));
    CHECK(QString::fromUtf8(golden.readAll()) == header);
    // The header, compiled into this test, builds the same configuration.
    CHECK(richTsnConfiguration() == rich);
    CHECK(richTsnConfiguration().isValid());
    CHECK(header.contains(QStringLiteral("schedule.setBaseTime(Q_INT64_C(1765750000000000123));")));
    CHECK(header.contains(QStringLiteral("QStringLiteral(\"control \\\"loop\\\" \\\\ 1\")")));

    // The example plan: the C++ tab shows it, under the name of its file.
    MainWindow window;
    CHECK(window.cppText().contains(QStringLiteral("inline QTsnConfiguration tsnConfiguration() {")));
    CHECK(window.cppView()->toPlainText() == window.cppText());
    CHECK(window.cppText().contains(QStringLiteral("schedule.appendEntry(0x1, 14000);")));
    window.tabs()->setCurrentWidget(window.cppView());
    CHECK(window.chapterForCurrentTab() == QStringLiteral("linux.html"));
}

void testPlanner() {
    CHECK(guardBand(1000) == 12336); // 1542 bytes on the wire at 1 Gbit/s
    CHECK(guardBand(100) == 123360);
    CHECK(formatDuration(1250000) == QStringLiteral("1.25 ms"));
    CHECK(formatDuration(300000) == QStringLiteral("300 µs"));
    CHECK(formatDuration(750) == QStringLiteral("750 ns"));

    const QTsnConfiguration c = MainWindow::exampleConfiguration();
    CHECK(scheduledClasses(c) == QList<int>({0, 1}));
    CHECK(classDemand(c, 0, 1000000, 1000) == 1360);      // one 128-byte frame a millisecond
    CHECK(classDemand(c, 1, 1000000, 1000) == 8 * 11536); // eight 1400-byte frames
    CHECK(classDemand(c, 2, 1000000, 1000) == 0);

    QString error;
    const QTsnSchedule s = sizedSchedule(c, 1000000, 1000, &error);
    CHECK(error.isEmpty());
    CHECK(s.entries().size() == 3);
    if (s.entries().size() == 3) {
        CHECK(s.entries().at(0).gateMask == 0x1 && s.entries().at(0).interval == 14000); // 1.36 + 12.34 µs, rounded
        CHECK(s.entries().at(1).gateMask == 0x2 && s.entries().at(1).interval == 105000);
        CHECK(s.entries().at(2).gateMask == 0x4 && s.entries().at(2).interval == 1000000 - 14000 - 105000);
    }
    CHECK(s.cycleTime() == 1000000 && s.effectiveCycleTime() == 1000000);
    CHECK(!sizedSchedule(c, 50000, 1000, &error).isEmpty()); // 14 + 24 µs fit in 50
    CHECK(sizedSchedule(c, 30000, 1000, &error).isEmpty() && error.contains(QStringLiteral("cycle")));

    QTsnSchedule moved = s;
    CHECK(moveBoundary(&moved, 0, 6000) == 6000);
    CHECK(moved.entries().at(0).interval == 20000 && moved.entries().at(1).interval == 99000);
    CHECK(moveBoundary(&moved, 0, -1000000) == 1000 - 20000); // stops at a microsecond
    CHECK(moved.entries().at(0).interval == 1000);
    CHECK(moveBoundary(&moved, 2, 1000) == 0); // no boundary after the last entry
    CHECK(moved.effectiveCycleTime() == 1000000);

    QTsnSchedule joined;
    joined.appendEntry(0x3, 100);
    joined.appendEntry(0x1, 100);
    joined.appendEntry(0x2, 800);
    const QList<std::pair<qint64, qint64>> w0 = windows(joined, 0);
    CHECK(w0.size() == 1 && w0.first().first == 0 && w0.first().second == 200);
    const QList<std::pair<qint64, qint64>> w1 = windows(joined, 1);
    CHECK(w1.size() == 2 && w1.at(1).first == 200 && w1.at(1).second == 1000);

    // The camera's latency limit, 2 ms, is met; at 50 µs it is not, as its class is closed for most of a cycle.
    QTsnConfiguration tight = c;
    tight.setSchedule(s);
    CHECK(plannerWarnings(tight, 1000).isEmpty());
    QList<QTsnStream> streams = tight.streams();
    streams[1].setMaxLatency(50000);
    tight.setStreams(streams);
    CHECK(plannerWarnings(tight, 1000).join(QLatin1Char('\n')).contains(QStringLiteral("driver camera")));
    // A window too short for its frames and a guard band.
    QTsnSchedule shortWindow = s;
    moveBoundary(&shortWindow, 0, -12000);
    tight.setSchedule(shortWindow);
    CHECK(plannerWarnings(tight, 1000).join(QLatin1Char('\n')).contains(QStringLiteral("traffic class 0 is open")));
}

void testPreemptionPlanning() {
    // The longest piece of a preempted frame: 60 + 4 + 63 bytes, the preamble and the gap, 147 bytes at 1 Gbit/s.
    CHECK(preemptionGuardBand(1000, 60) == 1176);
    CHECK(preemptionGuardBand(1000, 252) == 2712);
    CHECK(preemptionGuardBand(0, 60) == 0);

    QTsnConfiguration c = MainWindow::exampleConfiguration();
    CHECK(guardBand(c, 0, 1000) == 12336); // preemption off
    QTsnConfiguration::FramePreemption fp;
    fp.enabled = true;
    fp.preemptibleClasses = {2}; // best effort, the class without streams
    c.setFramePreemption(fp);
    c.setOffload(QTsnConfiguration::FullOffload);
    CHECK(guardBand(c, 0, 1000) == 1176);
    CHECK(guardBand(c, 1, 1000) == 1176);
    CHECK(guardBand(c, 2, 1000) == 12336); // a preemptible class waits for whole frames
    QString error;
    const QTsnSchedule s = sizedSchedule(c, 1000000, 1000, &error);
    CHECK(s.entries().size() == 3);
    if (s.entries().size() == 3) {
        CHECK(s.entries().at(0).interval == 3000);  // 1.36 + 1.18 µs, rounded up
        CHECK(s.entries().at(1).interval == 94000); // 92.29 + 1.18 µs
    }
    // With best effort express, its full frames can still run into a window.
    fp.preemptibleClasses = {1};
    c.setFramePreemption(fp);
    CHECK(guardBand(c, 0, 1000) == 12336);
    // A window long enough with preemption is too short without it.
    fp.preemptibleClasses = {2};
    c.setFramePreemption(fp);
    c.setSchedule(s);
    CHECK(!plannerWarnings(c, 1000).join(QLatin1Char('\n')).contains(QStringLiteral("is open")));
    c.setFramePreemption({});
    CHECK(plannerWarnings(c, 1000).join(QLatin1Char('\n')).contains(QStringLiteral("traffic class 0 is open")));
}

void testPreemptionControls() {
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    CHECK(window.preemptibleChecks().size() == 3);
    CHECK(!window.preemptionCheck()->isChecked());
    CHECK(!window.preemptibleChecks().at(0)->isEnabled());
    // Turning it on makes the class without streams preemptible; the example already uses full offload.
    window.preemptionCheck()->setChecked(true);
    QTsnConfiguration::FramePreemption fp = window.configuration().framePreemption();
    CHECK(fp.enabled);
    CHECK(fp.preemptibleClasses == QList<int>({2}));
    CHECK(window.preemptibleChecks().at(2)->isChecked() && window.preemptibleChecks().at(0)->isEnabled());
    CHECK(window.problems().isEmpty());
    // Preemption is the MAC's work: with software scheduling it is a problem.
    QTsnConfiguration software = window.configuration();
    software.setOffload(QTsnConfiguration::SoftwareScheduling);
    window.setConfiguration(software);
    CHECK(window.problems().join(QLatin1Char('\n')).contains(QStringLiteral("full offload")));
    software.setOffload(QTsnConfiguration::FullOffload);
    window.setConfiguration(software);
    CHECK(window.problems().isEmpty());
    // The boxes, verification and the fragment size go into the configuration.
    window.preemptibleChecks().at(1)->setChecked(true);
    CHECK(window.configuration().framePreemption().preemptibleClasses == QList<int>({1, 2}));
    window.preemptionVerifyCheck()->setChecked(false);
    CHECK(!window.configuration().framePreemption().verify);
    window.fragmentSizeBox()->setCurrentIndex(2);
    CHECK(window.configuration().framePreemption().minimumFragmentSize == 188);
    const QString commands = window.trafficControlText();
    CHECK(commands.contains(QStringLiteral("ethtool --set-mm eth0 pmac-enabled on tx-enabled on verify-enabled off "
                                           "verify-time 10 tx-min-frag-size 188")));
    CHECK(commands.contains(QStringLiteral(" fp E P P ")));
    auto *note = window.findChild<QLabel *>(QStringLiteral("preemptionNote"));
    CHECK(note && note->text().contains(QStringLiteral("12.336 µs")));
    // More classes, more boxes; fewer, fewer.
    QTsnConfiguration four = window.configuration();
    four.setTrafficClassCount(4);
    four.setQueues({{1, 0}, {1, 1}, {1, 2}, {1, 3}});
    window.setConfiguration(four);
    CHECK(window.preemptibleChecks().size() == 4);
    CHECK(!window.preemptibleChecks().at(3)->isChecked());
    // Off again: the boxes are kept but greyed, and no ethtool command is made.
    window.preemptionCheck()->setChecked(false);
    CHECK(!window.configuration().framePreemption().enabled);
    CHECK(!window.preemptibleChecks().at(1)->isEnabled());
    CHECK(!window.trafficControlText().contains(QStringLiteral("ethtool")));
}

void testWindow() {
    MainWindow window;
    window.show();
    QCoreApplication::processEvents();
    CHECK(window.windowTitle().startsWith(QStringLiteral("untitled.json")));
    CHECK(window.problems().isEmpty());
    CHECK(window.entriesTable()->rowCount() == 3);
    CHECK(window.entriesTable()->columnCount() == 2 + 3);
    CHECK(window.streamsTable()->rowCount() == 2);
    CHECK(window.streamsTable()->item(1, 8)->text() == QStringLiteral("1")); // the camera's class
    CHECK(window.trafficControlText().contains(QStringLiteral("sched-entry S 01 14000")));

    // Editing an interval in the table changes the schedule, the view and the title.
    window.entriesTable()->item(0, 1)->setText(QStringLiteral("20"));
    CHECK(window.configuration().schedule().entries().at(0).interval == 20000);
    CHECK(window.scheduleView()->configuration().schedule().entries().at(0).interval == 20000);
    CHECK(window.windowTitle().contains(QLatin1Char('*')));
    // A bad value is refused and put back.
    window.entriesTable()->item(0, 1)->setText(QStringLiteral("soon"));
    CHECK(window.configuration().schedule().entries().at(0).interval == 20000);
    CHECK(window.entriesTable()->item(0, 1)->text() == QStringLiteral("20"));
    // Opening class 2's gate in entry 1, and the command.
    window.entriesTable()->item(0, 2 + 2)->setCheckState(Qt::Checked);
    CHECK(window.configuration().schedule().entries().at(0).gateMask == 0x5);
    window.entriesTable()->item(0, 0)->setText(QStringLiteral("hold"));
    CHECK(window.configuration().schedule().entries().at(0).command == QTsnSchedule::SetAndHold);

    // Dragging the first boundary 30 µs to the right.
    ScheduleView *view = window.scheduleView();
    view->resize(1000, 220);
    const qint64 boundary = window.configuration().schedule().entries().at(0).interval;
    const double x = view->xForTime(boundary);
    CHECK(view->boundaryAt(x) == 0);
    const double y = view->timeArea().center().y();
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(x, y), QPointF(x, y), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(view, &press);
    const double to = view->xForTime(boundary + 30000);
    QMouseEvent move(QEvent::MouseMove, QPointF(to, y), QPointF(to, y), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(view, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(to, y), QPointF(to, y), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(view, &release);
    const qint64 now = window.configuration().schedule().entries().at(0).interval;
    CHECK(now >= boundary + 28000 && now <= boundary + 32000);
    CHECK(window.configuration().schedule().effectiveCycleTime() == 1000000);
    // A click in an entry selects it, here and in the table.
    const double inSecond = view->xForTime(now + 10000);
    QMouseEvent click(QEvent::MouseButtonPress, QPointF(inSecond, y), QPointF(inSecond, y), Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(view, &click);
    CHECK(view->selectedEntry() == 1);
    CHECK(window.entriesTable()->currentRow() == 1);

    // Zooming: the wheel zooms around the pointer, Shift and the wheel then move along the cycle, and dragging a
    // boundary still moves it by the time under the pointer.
    {
        const qint64 cycle = window.configuration().schedule().effectiveCycleTime();
        CHECK(view->zoom() == 1.0);
        CHECK(view->visibleSpan() == cycle);
        CHECK(view->scrollBar()->isHidden());
        const qint64 b0 = window.configuration().schedule().entries().at(0).interval;
        const double bx = view->xForTime(b0);
        QWheelEvent zoomWheel(QPointF(bx, y), QPointF(bx, y), QPoint(), QPoint(0, 480), Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(view, &zoomWheel);
        CHECK(view->zoom() > 2.0);
        CHECK(view->visibleSpan() < cycle / 2);
        CHECK(qAbs(view->xForTime(b0) - bx) < 2.0); // the boundary stays under the pointer
        CHECK(view->boundaryAt(bx) == 0);
        CHECK(!view->scrollBar()->isHidden());
        CHECK(view->timeForX(view->timeArea().left()) == view->viewStart());
        // Shift and the wheel move along the cycle, and the scroll bar follows.
        const qint64 start = view->viewStart();
        const int bar = view->scrollBar()->value();
        QWheelEvent pan(QPointF(bx, y), QPointF(bx, y), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::ShiftModifier,
                        Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(view, &pan);
        CHECK(view->viewStart() > start);
        CHECK(view->scrollBar()->value() > bar);
        // Moving the scroll bar to its end shows the end of the cycle.
        view->scrollBar()->setValue(view->scrollBar()->maximum());
        CHECK(qAbs(view->viewStart() + view->visibleSpan() - cycle) <= cycle / 1000);
        // Zoom in and out by steps, never past the whole cycle or a microsecond across.
        view->zoomIn();
        const double zoomed = view->zoom();
        view->zoomOut();
        CHECK(view->zoom() < zoomed);
        for (int i = 0; i < 100; ++i)
            view->zoomIn();
        CHECK(view->zoom() == view->maximumZoom());
        CHECK(view->visibleSpan() >= 1000);
        CHECK(!view->grab().isNull());
        // Zoomed out past the whole cycle, the schedule repeats, up to four cycles: the entries and boundaries of
        // each repeat can be picked.
        for (int i = 0; i < 100; ++i)
            view->zoomOut();
        CHECK(view->zoom() == ScheduleView::minimumZoom());
        CHECK(view->visibleSpan() == 4 * cycle);
        CHECK(view->viewStart() == 0);
        CHECK(view->scrollBar()->isHidden());
        const qint64 b1 = window.configuration().schedule().entries().at(0).interval;
        CHECK(view->entryAt(view->xForTime(3 * cycle + b1 / 2)) == 0);
        CHECK(view->entryAt(view->xForTime(2 * cycle + b1 + 1000)) == 1);
        CHECK(view->boundaryAt(view->xForTime(cycle + b1)) == 0);
        CHECK(!view->grab().isNull());
        view->resetZoom();
        CHECK(view->zoom() == 1.0);
        CHECK(view->visibleSpan() == cycle);
        // + and - with no Ctrl, and 0 for the whole cycle.
        QKeyEvent plus(QEvent::KeyPress, Qt::Key_Plus, Qt::ShiftModifier, QStringLiteral("+"));
        QCoreApplication::sendEvent(view, &plus);
        CHECK(view->zoom() > 1.0);
        QKeyEvent zero(QEvent::KeyPress, Qt::Key_0, Qt::NoModifier, QStringLiteral("0"));
        QCoreApplication::sendEvent(view, &zero);
        CHECK(view->zoom() == 1.0);
        QKeyEvent minus(QEvent::KeyPress, Qt::Key_Minus, Qt::NoModifier, QStringLiteral("-"));
        QCoreApplication::sendEvent(view, &minus);
        CHECK(view->zoom() < 1.0);
        view->resetZoom();
        // Zoomed in, a drag moves a boundary by the time under the pointer: finer than at the whole cycle.
        view->setZoom(10, view->xForTime(b0));
        const double zx = view->xForTime(b0);
        CHECK(view->boundaryAt(zx) == 0);
        QMouseEvent zpress(QEvent::MouseButtonPress, QPointF(zx, y), QPointF(zx, y), Qt::LeftButton, Qt::LeftButton,
                           Qt::NoModifier);
        QCoreApplication::sendEvent(view, &zpress);
        const double zto = view->xForTime(b0 + 5000);
        QMouseEvent zmove(QEvent::MouseMove, QPointF(zto, y), QPointF(zto, y), Qt::NoButton, Qt::LeftButton,
                          Qt::NoModifier);
        QCoreApplication::sendEvent(view, &zmove);
        QMouseEvent zrelease(QEvent::MouseButtonRelease, QPointF(zto, y), QPointF(zto, y), Qt::LeftButton, Qt::NoButton,
                             Qt::NoModifier);
        QCoreApplication::sendEvent(view, &zrelease);
        const qint64 after = window.configuration().schedule().entries().at(0).interval;
        CHECK(after >= b0 + 4000 && after <= b0 + 6000);
        view->resetZoom();
        CHECK(view->zoom() == 1.0);
    }

    // A faster camera no longer fits its window; sizing from the streams fixes it.
    window.streamsTable()->item(1, 4)->setText(QStringLiteral("25")); // a frame every 25 µs
    CHECK(window.configuration().streams().at(1).period() == 25000);
    CHECK(!window.problems().isEmpty());
    CHECK(window.sizeFromStreams());
    CHECK(window.configuration().schedule().entries().at(1).interval >= 40 * 11536);
    CHECK(window.problems().isEmpty());
    // Too fast for the link at all.
    window.streamsTable()->item(1, 4)->setText(QStringLiteral("5"));
    CHECK(!window.sizeFromStreams());

    // Saving and opening again gives the same plan.
    window.streamsTable()->item(1, 4)->setText(QStringLiteral("125"));
    CHECK(window.sizeFromStreams());
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("plan.json"));
    CHECK(window.saveFile(path));
    CHECK(window.windowTitle().startsWith(QStringLiteral("plan.json —")));
    MainWindow other;
    CHECK(other.openFile(path));
    CHECK(other.configuration() == window.configuration());
    CHECK(!other.openFile(dir.filePath(QStringLiteral("missing.json"))));

    // The priority map grid: a row for each class, a column for each priority, a dot where the priority goes, a mark
    // on the priorities the streams use; a click moves a priority, and with it the streams, to another class.
    {
        QTableWidget *grid = window.priorityMapGrid();
        CHECK(grid->rowCount() == window.configuration().trafficClassCount());
        CHECK(grid->columnCount() == 16);
        CHECK(grid->item(0, 3)->text() == QStringLiteral("●")); // the control loop's priority 3 goes to class 0
        CHECK(grid->item(1, 3)->text().isEmpty());
        CHECK(grid->horizontalHeaderItem(3)->text() == QStringLiteral("3•"));
        CHECK(grid->horizontalHeaderItem(5)->text() == QStringLiteral("5"));
        CHECK(grid->item(1, 4)->toolTip().contains(QStringLiteral("driver camera")));
        const QTsnConfiguration before = window.configuration();
        emit grid->cellClicked(2, 4); // the camera's priority to class 2
        CHECK(window.configuration().priorityMap().at(4) == 2);
        CHECK(window.configuration().trafficClassForPriority(4) == 2);
        CHECK(window.streamsTable()->item(1, 8)->text() == QStringLiteral("2"));
        CHECK(grid->item(2, 4)->text() == QStringLiteral("●"));
        CHECK(grid->item(1, 4)->text().isEmpty());
        CHECK(window.priorityMapGrid() == grid);
        // The text line follows the grid.
        QList<QLineEdit *> lines = window.findChildren<QLineEdit *>();
        bool textFollows = false;
        for (QLineEdit *line : lines)
            if (line->text().startsWith(QStringLiteral("2 2 2 0 2")))
                textFollows = true;
        CHECK(textFollows);
        // A click on the cell it already has changes nothing; and back again.
        emit grid->cellClicked(2, 4);
        CHECK(window.configuration().priorityMap().at(4) == 2);
        emit grid->cellClicked(1, 4);
        CHECK(window.configuration().priorityMap() == before.priorityMap());
    }

    // The queue grid: a row for each class with a box for its count, and the card's queues marked in the colour of the
    // class that owns them; changing a count packs the queues again, and more than the card has is a problem.
    {
        QTableWidget *queues = window.queueGrid();
        const int classes = window.configuration().trafficClassCount();
        CHECK(queues->rowCount() == classes);
        CHECK(queues->columnCount() == 1 + window.cardQueues());
        CHECK(queues->item(0, 1)->text() == QStringLiteral("●"));
        CHECK(queues->item(1, 2)->text() == QStringLiteral("●"));
        CHECK(queues->item(0, 2)->text().isEmpty());
        auto *count = qobject_cast<QSpinBox *>(queues->cellWidget(1, 0));
        CHECK(count != nullptr);
        if (count) {
            count->setValue(2); // class 1 gets queues 1 and 2, class 2 moves on to queue 3
            CHECK(window.configuration().queues().at(1).count == 2);
            CHECK(window.configuration().queues().at(1).offset == 1);
            CHECK(window.configuration().queues().at(2).offset == 3);
            CHECK(window.configuration().validate().isEmpty() ||
                  !window.configuration().validate().join(QLatin1Char(' ')).contains(QStringLiteral("queues")));
            CHECK(queues->cellWidget(1, 0) == count); // the box that changed is still there
            CHECK(queues->item(1, 3)->text() == QStringLiteral("●"));
            CHECK(queues->item(2, 4)->text() == QStringLiteral("●"));
            CHECK(window.problems().isEmpty()); // four queues, and the card has four
            count->setValue(3);                 // five queues
            CHECK(window.problems().join(QLatin1Char('\n')).contains(QStringLiteral("use 5 queues; the card has 4")));
            CHECK(queues->columnCount() == 1 + 5);
            CHECK(queues->horizontalHeaderItem(5)->text() == QStringLiteral("4!"));
            window.setCardQueues(8);
            CHECK(window.problems().isEmpty());
            CHECK(queues->columnCount() == 1 + 8);
            CHECK(window.trafficControlText().contains(QStringLiteral("queues 1@0 3@1 1@4")));
            count->setValue(1);
            window.setCardQueues(4);
            CHECK(window.trafficControlText().contains(QStringLiteral("queues 1@0 1@1 1@2")));
        }
    }

    // Fewer classes: the queues follow, priorities of the class that went move to the last one, and the problems
    // list names the gate that opens a class that no longer exists.
    window.setLinkSpeed(1000);
    QSpinBox *classes = window.findChild<QSpinBox *>();
    CHECK(classes != nullptr);
    if (classes) {
        classes->setValue(2);
        CHECK(window.configuration().trafficClassCount() == 2);
        CHECK(window.configuration().queues().size() == 2);
        CHECK(window.configuration().trafficClassForPriority(0) == 1);
        CHECK(window.problems().join(QLatin1Char('\n')).contains(QStringLiteral("does not exist")));
        CHECK(window.priorityMapGrid()->rowCount() == 2);
        CHECK(window.queueGrid()->rowCount() == 2);
    }

    // The TSN guide: every chapter is compiled in and has a title, links between chapters move the list with them,
    // and F1 opens the chapter about the tab that is showing.
    {
        window.tabs()->setCurrentWidget(window.streamsTable());
        CHECK(window.chapterForCurrentTab() == QStringLiteral("streams.html"));
        GuideWindow *guide = window.showGuide();
        CHECK(guide != nullptr);
        CHECK(guide->currentChapter() == QStringLiteral("streams.html"));
        CHECK(guide->chapterList()->currentRow() == 5);
        CHECK(guide->browser()->toPlainText().contains(QStringLiteral("Sizing a schedule from the streams")));
        for (const GuideWindow::Chapter &chapter : GuideWindow::chapters()) {
            QFile file(QStringLiteral(":/nttsnplanner/guide/") + chapter.file);
            CHECK(file.open(QIODevice::ReadOnly));
            const QString html = QString::fromUtf8(file.readAll());
            CHECK(html.contains(QStringLiteral("<h1>")));
            // Every link to another chapter names one that exists.
            qsizetype at = 0;
            while ((at = html.indexOf(QStringLiteral("href=\""), at)) >= 0) {
                at += 6;
                const QString target = html.mid(at, html.indexOf(QLatin1Char('"'), at) - at);
                if (target.startsWith(QStringLiteral("http")))
                    continue;
                bool known = false;
                for (const GuideWindow::Chapter &candidate : GuideWindow::chapters())
                    known = known || candidate.file == target;
                if (!known)
                    std::printf("guide %s links to missing %s\n", qPrintable(chapter.file), qPrintable(target));
                CHECK(known);
            }
            guide->showChapter(chapter.file);
            CHECK(guide->currentChapter() == chapter.file);
            CHECK(!guide->browser()->toPlainText().trimmed().isEmpty());
        }
        guide->chapterList()->setCurrentRow(3);
        CHECK(guide->currentChapter() == QStringLiteral("gates.html"));
        guide->browser()->backward();
        CHECK(guide->currentChapter() == QStringLiteral("glossary.html"));
        CHECK(guide->chapterList()->currentRow() == GuideWindow::chapters().size() - 1);
        window.showGuide(QStringLiteral("tutorial.html"));
        CHECK(guide->currentChapter() == QStringLiteral("tutorial.html"));
        CHECK(window.showGuide() == guide); // one guide window
        CHECK(!guide->grab().isNull());
        guide->close();
    }

    // The window paints without trouble at a small and a large size.
    window.resize(700, 500);
    CHECK(!window.grab().isNull());
    window.resize(1400, 900);
    CHECK(!window.grab().isNull());
}

// The priority map grid shows every class, and what follows it on the Interface tab moves down as classes are added
// and up as they go, in `style`.
void testMapGridLayout(const QString &style) {
    QApplication::setStyle(style);
    MainWindow window;
    window.resize(1100, 900);
    window.tabs()->setCurrentIndex(2);
    window.show();
    QCoreApplication::processEvents();
    QTableWidget *grid = window.priorityMapGrid();
    QLabel *note = window.findChild<QLabel *>(QStringLiteral("priorityMapNote"));
    QSpinBox *classes = window.findChild<QSpinBox *>();
    CHECK(note != nullptr && classes != nullptr);
    if (!note || !classes)
        return;
    for (int count : {4, 8, 2, 5}) {
        classes->setValue(count);
        QCoreApplication::processEvents();
        CHECK(grid->rowCount() == count);
        // Every row inside the grid, none cut off or scrolled.
        const int rowsBottom = grid->viewport()->mapTo(grid, QPoint(0, grid->verticalHeader()->length())).y();
        if (rowsBottom > grid->height())
            std::printf("%s, %d classes: rows end at %d, grid is %d high\n", qPrintable(style), count, rowsBottom,
                        grid->height());
        CHECK(rowsBottom <= grid->height());
        // The note under the grid, not over it.
        const int gridBottom = grid->mapTo(&window, QPoint(0, grid->height())).y();
        const int noteTop = note->mapTo(&window, QPoint(0, 0)).y();
        if (noteTop < gridBottom)
            std::printf("%s, %d classes: note at %d, grid ends at %d\n", qPrintable(style), count, noteTop, gridBottom);
        CHECK(noteTop >= gridBottom);
        // The queue grid too: every class's row inside it, and nothing over it.
        QTableWidget *queues = window.queueGrid();
        CHECK(queues->rowCount() == count);
        const int queueRows = queues->viewport()->mapTo(queues, QPoint(0, queues->verticalHeader()->length())).y();
        CHECK(queueRows <= queues->height());
        const int queuesTop = queues->mapTo(&window, QPoint(0, 0)).y();
        const int queuesBottom = queues->mapTo(&window, QPoint(0, queues->height())).y();
        CHECK(queuesTop >= note->mapTo(&window, QPoint(0, note->height())).y());
        for (QSpinBox *box : window.findChildren<QSpinBox *>()) {
            const int top = box->mapTo(&window, QPoint(0, 0)).y();
            if (box->parentWidget() == window.findChild<QLabel *>(QStringLiteral("priorityMapNote"))->parentWidget() ||
                queues->isAncestorOf(box) || !box->isVisible())
                continue;
            if (top > queuesTop && top < queuesBottom)
                std::printf("%s, %d classes: a spin box at %d is over the queue grid (%d to %d)\n", qPrintable(style),
                            count, top, queuesTop, queuesBottom);
            CHECK(!(top > queuesTop && top < queuesBottom));
        }
    }
    // All sixteen priorities show, without scrolling the tab sideways, at the window's first size.
    window.resize(1180, 760);
    QCoreApplication::processEvents();
    auto *settings = qobject_cast<QScrollArea *>(window.tabs()->widget(2));
    CHECK(settings != nullptr);
    if (settings) {
        if (settings->horizontalScrollBar()->isVisible())
            std::printf("%s: the Interface tab scrolls sideways (grid %d wide, tab %d)\n", qPrintable(style),
                        grid->width(), settings->viewport()->width());
        CHECK(!settings->horizontalScrollBar()->isVisible());
    }
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testPlanner();
    testPreemptionPlanning();
    testWindow();
    testPreemptionControls();
    testCppHeader();
    testMapGridLayout(QStringLiteral("Fusion"));
    testMapGridLayout(QStringLiteral("NtAdwaita"));
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("nt_tsnplanner_app_tests: all checks passed\n");
    return 0;
}
