// MIT License - see LICENSE
//
// Tests for nttsnplanner on the offscreen platform: the planner's arithmetic (demand, guard band, sizing a schedule,
// moving a boundary, the windows of a class, the latency warning), and the window: the example plan, editing the gate
// control list and the streams, dragging a boundary in the schedule view, sizing from the streams, the settings, the
// problems list and the tc commands, and saving and opening the JSON.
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
    }

    // The window paints without trouble at a small and a large size.
    window.resize(700, 500);
    CHECK(!window.grab().isNull());
    window.resize(1400, 900);
    CHECK(!window.grab().isNull());
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testPlanner();
    testWindow();
    if (g_failures) {
        std::printf("%d check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("nt_tsnplanner_app_tests: all checks passed\n");
    return 0;
}
