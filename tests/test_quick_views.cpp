// MIT License - see LICENSE
//
// Tests for the scrolling types of Nt Quick on the offscreen platform: Flickable (dragging, flicking, the
// bounds and the wheel), ListModel and ListElement, ObjectModel, DelegateModel and Instantiator, ListView
// (delegates made only for the visible part, model changes, the current item, the highlight, the header and
// footer, positioning and keys), GridView, and model indexes in scripts with DelegateModel.rootIndex and
// ItemSelectionModel.
#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qitemselectionmodel.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontinfo.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtGui/qstandarditemmodel.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>
#include <QtQuick/qquickwindow.h>

#include "platforms/offscreen/qoffscreenintegration_p.h"
#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"
#include "qsgpainternode_p.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QObject *make(QQmlEngine &engine, const char *qml) {
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///test.qml")));
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

static QVariant prop(const QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static qreal real(const QObject *o, const char *name) { return prop(o, name).toReal(); }

static QQuickItem *itemProp(const QObject *o, const char *name) { return prop(o, name).value<QQuickItem *>(); }

static QQuickItem *itemAtIndex(QObject *view, int index) {
    QQuickItem *item = nullptr;
    if (view)
        QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, index));
    return item;
}

static void call(QObject *o, const char *method) {
    if (o)
        QMetaObject::invokeMethod(o, method);
}

static void positionAt(QObject *view, int index, int mode) {
    if (view)
        QMetaObject::invokeMethod(view, "positionViewAtIndex", Q_ARG(int, index), Q_ARG(int, mode));
}

static bool near(qreal a, qreal b, qreal tolerance = 0.5) { return std::abs(a - b) <= tolerance; }

// The delegates a view has made that are still shown.
static int liveDelegates(QQuickItem *view) {
    QQuickItem *content = itemProp(view, "contentItem");
    int n = 0;
    if (content)
        for (QQuickItem *child : content->childItems())
            if (child->isVisible() && child->objectName().startsWith(QLatin1String("row")))
                ++n;
    return n;
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// Runs the event loop until `done` returns true or `timeoutMs` have passed, so that a check of an animation does
// not depend on how busy the machine is.
template <typename Done> static bool waitUntil(Done done, int timeoutMs = 3000) {
    for (int waited = 0; !done() && waited < timeoutMs; waited += 10)
        wait(10);
    return done();
}

// The time the simulated mouse events carry, in milliseconds. Flickable measures the speed of a drag from the
// events' timestamps, so a simulated drag moves at the same speed however busy the machine is.
static quint64 g_eventTime = 1000;

static void advance(quint64 ms) { g_eventTime += ms; }

static void mouse(QWindow *window, QEvent::Type type, QPointF pos) {
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, pos, pos, button, buttons, Qt::NoModifier);
    event.setTimestamp(g_eventTime);
    QCoreApplication::sendEvent(window, &event);
}

// Drags from `from` to `to` in four steps of `stepMs` milliseconds. Unless `release` is false the finger then
// holds still for `holdMs` before it lifts; a hold longer than the last 100 ms that Flickable measures a flick's
// speed over means that the release does not flick.
static void drag(QWindow *window, QPointF from, QPointF to, bool release = true, quint64 stepMs = 16,
                 quint64 holdMs = 200) {
    mouse(window, QEvent::MouseButtonPress, from);
    for (int i = 1; i <= 4; ++i) {
        advance(stepMs);
        mouse(window, QEvent::MouseMove, from + (to - from) * (i / 4.0));
    }
    if (release) {
        advance(holdMs);
        mouse(window, QEvent::MouseButtonRelease, to);
    }
    advance(stepMs);
}

static std::unique_ptr<QQuickView> show(QQmlEngine &engine, const char *qml, QQuickItem **root) {
    auto view = std::make_unique<QQuickView>(&engine, nullptr);
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///view.qml")));
    *root = qobject_cast<QQuickItem *>(component.create());
    if (!*root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return view;
    }
    (*root)->setParentItem(view->contentItem());
    (*root)->setParent(view->contentItem()); // deleted with the view
    view->resize(static_cast<int>((*root)->width()), static_cast<int>((*root)->height()));
    view->show();
    return view;
}

static void testFlickableBasics() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
Flickable {
    width: 100; height: 100
    contentWidth: 100; contentHeight: 400
    Rectangle { objectName: "inner"; width: 100; height: 400 }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *content = itemProp(root.get(), "contentItem");
    QQuickItem *inner = root ? root->findChild<QQuickItem *>(QStringLiteral("inner")) : nullptr;
    CHECK(content != nullptr);
    CHECK(inner && inner->parentItem() == content);
    CHECK(prop(root.get(), "atYBeginning").toBool());
    CHECK(!prop(root.get(), "atYEnd").toBool());
    QObject *area = prop(root.get(), "visibleArea").value<QObject *>();
    CHECK(area && near(real(area, "heightRatio"), 0.25, 0.001));
    CHECK(area && near(real(area, "yPosition"), 0.0, 0.001));

    root->setProperty("contentY", 300);
    CHECK(content && near(content->y(), -300));
    CHECK(prop(root.get(), "atYEnd").toBool());
    CHECK(!prop(root.get(), "atYBeginning").toBool());
    CHECK(area && near(real(area, "yPosition"), 0.75, 0.001));
    // As high as the view, the content does not move sideways.
    CHECK(prop(root.get(), "atXBeginning").toBool() && prop(root.get(), "atXEnd").toBool());
}

static void testFlickableDrag() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto view = show(engine, R"(
import QtQuick
Flickable {
    width: 100; height: 100
    contentHeight: 400
    property int clicks: 0
    property int starts: 0
    property int ends: 0
    onMovementStarted: starts++
    onMovementEnded: ends++
    Rectangle {
        width: 100; height: 400; color: "white"
        MouseArea { anchors.fill: parent; onClicked: clicks++ }
    }
}
)",
                     &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickWindow *window = view.get();

    // A click on a child is a click.
    mouse(window, QEvent::MouseButtonPress, QPointF(50, 50));
    advance(50);
    mouse(window, QEvent::MouseButtonRelease, QPointF(50, 50));
    advance(50);
    CHECK(prop(root, "clicks").toInt() == 1);

    // A drag moves the content and is not a click.
    drag(window, QPointF(50, 80), QPointF(50, 20));
    CHECK(prop(root, "clicks").toInt() == 1);
    CHECK(real(root, "contentY") > 40 && real(root, "contentY") < 70);
    CHECK(prop(root, "starts").toInt() == 1);
    CHECK(prop(root, "ends").toInt() == 1);
    CHECK(!prop(root, "moving").toBool());

    // Dragging past the top goes over the bounds at half speed, then comes back.
    root->setProperty("contentY", 0);
    drag(window, QPointF(50, 10), QPointF(50, 90), false);
    CHECK(real(root, "contentY") < -10);
    CHECK(prop(root, "dragging").toBool());
    mouse(window, QEvent::MouseButtonRelease, QPointF(50, 90));
    CHECK(!prop(root, "dragging").toBool());
    CHECK(waitUntil([&] { return !prop(root, "moving").toBool(); }));
    CHECK(near(real(root, "contentY"), 0));

    // StopAtBounds keeps the content inside.
    root->setProperty("boundsBehavior", 0);
    drag(window, QPointF(50, 10), QPointF(50, 90));
    CHECK(near(real(root, "contentY"), 0));
    for (int i = 0; i < 6; ++i)
        drag(window, QPointF(50, 90), QPointF(50, 10));
    CHECK(near(real(root, "contentY"), 300));
    CHECK(prop(root, "atYEnd").toBool());

    // The wheel scrolls without going past the bounds.
    root->setProperty("contentY", 0);
    QWheelEvent wheel(QPointF(50, 50), QPointF(50, 50), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    CHECK(near(real(root, "contentY"), 60));
    QWheelEvent up(QPointF(50, 50), QPointF(50, 50), QPoint(), QPoint(0, 600), Qt::NoButton, Qt::NoModifier,
                   Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &up);
    CHECK(near(real(root, "contentY"), 0));

    // A non-interactive Flickable leaves the drag to its children.
    root->setProperty("interactive", false);
    drag(window, QPointF(50, 80), QPointF(50, 20));
    CHECK(near(real(root, "contentY"), 0));
}

static void testDragFlick() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto view = show(engine, R"(
import QtQuick
Flickable {
    width: 100; height: 100
    contentHeight: 2000
    property int flickStarts: 0
    onFlickStarted: flickStarts++
}
)",
                     &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickWindow *window = view.get();

    // A finger that moves up 60 pixels in 40 ms and lifts at once flicks the content on at 1500 pixels a second.
    drag(window, QPointF(50, 90), QPointF(50, 30), true, 10, 0);
    CHECK(prop(root, "flicking").toBool());
    CHECK(prop(root, "flickStarts").toInt() == 1);
    // The flick's first step, taken as it starts, may already have slowed it by up to 50 ms of deceleration.
    CHECK(real(root, "verticalVelocity") >= 1400 && real(root, "verticalVelocity") <= 1500);
    call(root, "cancelFlick");

    // The same drag held still before the finger lifts leaves the content where the finger left it.
    root->setProperty("contentY", 0);
    drag(window, QPointF(50, 90), QPointF(50, 30), true, 10, 200);
    CHECK(!prop(root, "flicking").toBool());
    CHECK(prop(root, "flickStarts").toInt() == 1);
    CHECK(real(root, "contentY") > 40 && real(root, "contentY") <= 60);
}

// A finger on the touch screen, as the platform passes it, with the time it was there: the android platform gives the
// times Android stamped the moves with, and when the UI thread was busy they all arrive, and are handled, at once.
static void touch(QWindow *window, QEventPoint::State state, QPointF pos, quint64 timestamp) {
    QWindowSystemInterface::handleTouchEvent(window, timestamp, {QEventPoint(0, state, pos, pos)});
}

static void testTouchFlick() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto view = show(engine, R"(
import QtQuick
Flickable {
    width: 100; height: 400
    contentHeight: 4000
}
)",
                     &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickWindow *window = view.get();

    // Up 300 pixels in 80 ms in ten moves, as `adb shell input swipe 50 380 50 80 80` does, lifted at once: the
    // events are handled in no time at all, but the speed comes from their timestamps, so the content flicks on.
    const quint64 t0 = 500000;
    touch(window, QEventPoint::Pressed, QPointF(50, 380), t0);
    for (int i = 1; i <= 10; ++i)
        touch(window, QEventPoint::Updated, QPointF(50, 380 - 30 * i), t0 + 8 * static_cast<quint64>(i));
    touch(window, QEventPoint::Released, QPointF(50, 80), t0 + 81);
    CHECK(prop(root, "flicking").toBool());
    // About 3700 pixels a second, held to the most a flick may have (2500), less what its first step slowed it by.
    CHECK(real(root, "verticalVelocity") >= 2300 && real(root, "verticalVelocity") <= 2500);
    const qreal released = real(root, "contentY");
    CHECK(released > 250);
    // It goes on past where the finger left it, slows down and stops.
    CHECK(waitUntil([&] { return !prop(root, "flicking").toBool(); }, 10000));
    CHECK(real(root, "contentY") > released + 200);
    CHECK(near(real(root, "verticalVelocity"), 0, 1));

    // The same moves with a pause before the finger lifts do not flick.
    root->setProperty("contentY", 0);
    const quint64 t1 = t0 + 5000;
    touch(window, QEventPoint::Pressed, QPointF(50, 380), t1);
    for (int i = 1; i <= 10; ++i)
        touch(window, QEventPoint::Updated, QPointF(50, 380 - 30 * i), t1 + 8 * static_cast<quint64>(i));
    touch(window, QEventPoint::Released, QPointF(50, 80), t1 + 300);
    CHECK(!prop(root, "flicking").toBool());
}

static void testFlick() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
Flickable {
    width: 100; height: 100
    contentHeight: 2000
    property int flickStarts: 0
    property int flickEnds: 0
    onFlickStarted: flickStarts++
    onFlickEnded: flickEnds++
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    // A negative velocity moves the content towards its end, as a finger moving up does.
    QMetaObject::invokeMethod(root.get(), "flick", Q_ARG(qreal, 0), Q_ARG(qreal, -1500));
    CHECK(prop(root.get(), "flicking").toBool());
    CHECK(prop(root.get(), "flickStarts").toInt() == 1);
    wait(150);
    CHECK(real(root.get(), "contentY") > 50);
    CHECK(real(root.get(), "verticalVelocity") > 0);
    wait(1300);
    // v^2 / (2 * deceleration) = 1500^2 / 3000 = 750 pixels.
    CHECK(!prop(root.get(), "flicking").toBool());
    CHECK(prop(root.get(), "flickEnds").toInt() == 1);
    CHECK(real(root.get(), "contentY") > 650 && real(root.get(), "contentY") < 800);

    // A flick that runs into the end overshoots and comes back to it.
    root->setProperty("contentY", 1850);
    QMetaObject::invokeMethod(root.get(), "flick", Q_ARG(qreal, 0), Q_ARG(qreal, -2500));
    wait(1500);
    CHECK(near(real(root.get(), "contentY"), 1900));
    CHECK(!prop(root.get(), "moving").toBool());

    // cancelFlick() stops it where it is.
    root->setProperty("contentY", 0);
    QMetaObject::invokeMethod(root.get(), "flick", Q_ARG(qreal, 0), Q_ARG(qreal, -2000));
    wait(100);
    call(root.get(), "cancelFlick");
    const qreal stopped = real(root.get(), "contentY");
    wait(100);
    CHECK(stopped > 0 && near(real(root.get(), "contentY"), stopped));
}

static void testListModel() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
Item {
    property string log: ""
    ListModel {
        id: fruit
        ListElement { name: "Apple"; cost: 2.45 }
        ListElement { name: "Orange"; cost: 3.25 }
        ListElement { name: "Banana"; cost: 1.95 }
    }
    Component.onCompleted: {
        log += fruit.count + ":" + fruit.get(1).name;
        fruit.append({ name: "Cherry", cost: 5 });
        fruit.insert(0, { name: "Kiwi", cost: 1 });
        fruit.setProperty(1, "cost", 9);
        fruit.set(2, { name: "Lemon" });
        fruit.remove(4);
        fruit.move(0, 2, 1);
        log += "," + fruit.count;
        for (var i = 0; i < fruit.count; ++i)
            log += "," + fruit.get(i).name + "=" + fruit.get(i).cost;
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    // Kiwi Apple Orange Banana Cherry; Apple costs 9, Orange becomes Lemon, Cherry goes, Kiwi moves to 2.
    CHECK(prop(root.get(), "log").toString() == QLatin1String("3:Orange,4,Apple=9,Lemon=3.25,Kiwi=1,Banana=1.95"));
    auto *model = root->findChild<QAbstractItemModel *>();
    CHECK(model != nullptr);
    if (!model)
        return;
    CHECK(model->rowCount() == 4);
    const QHash<int, QByteArray> roles = model->roleNames();
    CHECK(roles.size() == 2);
    const int nameRole = roles.key("name", -1);
    const int costRole = roles.key("cost", -1);
    CHECK(nameRole >= Qt::UserRole && costRole >= Qt::UserRole);
    CHECK(model->data(model->index(3, 0), nameRole).toString() == QLatin1String("Banana"));
    CHECK(near(model->data(model->index(0, 0), costRole).toReal(), 9, 0.001));

    int inserted = 0;
    QObject::connect(model, &QAbstractItemModel::rowsInserted, [&] { ++inserted; });
    QVariantMap row;
    row.insert(QStringLiteral("name"), QStringLiteral("Mango"));
    QMetaObject::invokeMethod(model, "append", Q_ARG(QVariant, QVariant(row)));
    CHECK(inserted == 1);
    CHECK(model->rowCount() == 5);
    QMetaObject::invokeMethod(model, "clear");
    CHECK(model->rowCount() == 0);
}

static void testListViewVirtual() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
ListView {
    width: 100; height: 100
    cacheBuffer: 0
    model: 1000
    delegate: Rectangle { objectName: "row" + index; width: ListView.view.width; height: 20 }
}
)"));
    CHECK(root != nullptr);
    auto *view = qobject_cast<QQuickItem *>(root.get());
    if (!view)
        return;
    CHECK(prop(view, "count").toInt() == 1000);
    CHECK(near(real(view, "contentHeight"), 20000));
    // Only the rows in view are made.
    CHECK(liveDelegates(view) == 5);
    view->setProperty("currentIndex", -1); // the current item is kept even out of view
    QQuickItem *third = itemAtIndex(view, 3);
    CHECK(third && near(third->y(), 60) && near(third->width(), 100));
    CHECK(itemAtIndex(view, 50) == nullptr);

    view->setProperty("contentY", 205);
    CHECK(itemAtIndex(view, 0) == nullptr);
    QQuickItem *row10 = itemAtIndex(view, 10);
    CHECK(row10 && near(row10->y(), 200));
    CHECK(liveDelegates(view) == 6);

    positionAt(view, 500, 0); // ListView.Beginning
    CHECK(near(real(view, "contentY"), 10000));
    QQuickItem *row500 = itemAtIndex(view, 500);
    CHECK(row500 && near(row500->y(), 10000));
    positionAt(view, 600, 1); // ListView.Center
    QQuickItem *row600 = itemAtIndex(view, 600);
    CHECK(row600 && near(row600->y() + 10, real(view, "contentY") + 50));

    call(view, "positionViewAtEnd");
    CHECK(near(real(view, "contentY"), 19900));
    CHECK(prop(view, "atYEnd").toBool());
    QQuickItem *last = itemAtIndex(view, 999);
    CHECK(last && near(last->y(), 19980));
    call(view, "positionViewAtBeginning");
    CHECK(near(real(view, "contentY"), 0));

    int index = -1;
    QMetaObject::invokeMethod(view, "indexAt", Q_RETURN_ARG(int, index), Q_ARG(qreal, 10), Q_ARG(qreal, 45));
    CHECK(index == 2);
}

static void testListViewVariableSizes() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
ListView {
    width: 100; height: 100
    spacing: 5
    model: 100
    delegate: Rectangle { objectName: "row" + index; width: 100; height: index % 2 ? 30 : 10 }
}
)"));
    auto *view = qobject_cast<QQuickItem *>(root.get());
    CHECK(view != nullptr);
    if (!view)
        return;
    QQuickItem *row1 = itemAtIndex(view, 1);
    QQuickItem *row2 = itemAtIndex(view, 2);
    CHECK(row1 && near(row1->y(), 15));
    CHECK(row2 && near(row2->y(), 50));
    call(view, "positionViewAtEnd");
    // 50 rows of 10 and 50 of 30, with 99 gaps of 5: the rows not made are estimated.
    CHECK(near(real(view, "contentHeight"), 2495, 100));
    QQuickItem *last = itemAtIndex(view, 99);
    CHECK(last && near(last->y() + last->height(), real(view, "contentY") + 100, 1));
    // Back at the top, the first row starts the content again.
    call(view, "positionViewAtBeginning");
    QQuickItem *first = itemAtIndex(view, 0);
    CHECK(first && near(first->y(), 0));
    CHECK(near(real(view, "contentY"), 0));
}

static QVariant named(const QString &name) {
    QVariantMap map;
    map.insert(QStringLiteral("name"), name);
    return map;
}

static void testListViewModelChanges() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
ListView {
    width: 100; height: 100
    model: ListModel {
        ListElement { name: "Hydraulic pressure" }
        ListElement { name: "Coolant temperature" }
        ListElement { name: "Door open" }
    }
    delegate: Text { objectName: "row" + index; width: 100; height: 20; text: name }
}
)"));
    auto *view = qobject_cast<QQuickItem *>(root.get());
    CHECK(view != nullptr);
    if (!view)
        return;
    QObject *model = prop(view, "model").value<QObject *>();
    CHECK(model != nullptr);
    const auto text = [&](int i) { return prop(itemAtIndex(view, i), "text").toString(); };
    CHECK(prop(view, "count").toInt() == 3);
    CHECK(text(1) == QLatin1String("Coolant temperature"));

    view->setProperty("currentIndex", 0);
    QMetaObject::invokeMethod(model, "insert", Q_ARG(int, 0), Q_ARG(QVariant, named(QStringLiteral("Low fuel"))));
    CHECK(prop(view, "count").toInt() == 4);
    CHECK(text(0) == QLatin1String("Low fuel"));
    QQuickItem *row0 = itemAtIndex(view, 0);
    CHECK(row0 && near(row0->y(), 0));
    QQuickItem *row1 = itemAtIndex(view, 1);
    CHECK(row1 && near(row1->y(), 20) && text(1) == QLatin1String("Hydraulic pressure"));
    CHECK(prop(view, "currentIndex").toInt() == 1); // the current entry moved down with its row

    QMetaObject::invokeMethod(model, "remove", Q_ARG(int, 0), Q_ARG(int, 1));
    CHECK(prop(view, "count").toInt() == 3);
    CHECK(text(0) == QLatin1String("Hydraulic pressure"));
    QQuickItem *row2 = itemAtIndex(view, 2);
    CHECK(row2 && near(row2->y(), 40));

    QMetaObject::invokeMethod(model, "setProperty", Q_ARG(int, 2), Q_ARG(QString, QStringLiteral("name")),
                              Q_ARG(QVariant, QStringLiteral("Door closed")));
    CHECK(text(2) == QLatin1String("Door closed"));
    QMetaObject::invokeMethod(model, "append", Q_ARG(QVariant, named(QStringLiteral("GPS lost"))));
    CHECK(text(3) == QLatin1String("GPS lost"));
    CHECK(near(real(view, "contentHeight"), 80));
}

// An index set in the document is kept, though the model gets its entries later.
static void testCurrentIndexBeforeModel() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
Item {
    width: 100; height: 200
    function fill() { late.append({ n: 1 }); late.append({ n: 2 }); late.append({ n: 3 }); }
    property bool filled: false
    onFilledChanged: fill()
    ListModel { id: late }
    ListView {
        objectName: "written"
        width: 100; height: 100
        currentIndex: 1
        highlight: Rectangle { color: "yellow" }
        delegate: Item { width: 100; height: 20 }
        model: ListModel { ListElement { n: 1 } ListElement { n: 2 } }
    }
    ListView {
        objectName: "late"
        y: 100; width: 100; height: 100
        currentIndex: 1
        delegate: Item { width: 100; height: 20 }
        model: late
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *written = root->findChild<QQuickItem *>(QStringLiteral("written"));
    CHECK(prop(written, "currentIndex").toInt() == 1);
    CHECK(itemProp(written, "currentItem") && itemProp(written, "currentItem") == itemAtIndex(written, 1));
    CHECK(itemProp(written, "highlightItem") && near(itemProp(written, "highlightItem")->y(), 20));
    auto *lateView = root->findChild<QQuickItem *>(QStringLiteral("late"));
    CHECK(prop(lateView, "currentIndex").toInt() == 1);
    CHECK(!itemProp(lateView, "currentItem"));
    root->setProperty("filled", true);
    QCoreApplication::processEvents();
    CHECK(prop(lateView, "currentIndex").toInt() == 1);
    CHECK(itemProp(lateView, "currentItem") && itemProp(lateView, "currentItem") == itemAtIndex(lateView, 1));
}

static void testListViewCurrentAndHighlight() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
ListView {
    width: 100; height: 100
    focus: true
    model: 20
    highlightMoveDuration: 0
    header: Rectangle { objectName: "header"; width: 100; height: 30 }
    footer: Rectangle { objectName: "footer"; width: 100; height: 10 }
    highlight: Rectangle { objectName: "highlight"; color: "yellow" }
    delegate: Rectangle {
        objectName: "row" + index
        width: 100; height: 20
        property bool current: ListView.isCurrentItem
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    // The header comes first, above the first row.
    CHECK(near(real(root, "originY"), -30));
    CHECK(near(real(root, "contentY"), -30));
    CHECK(near(real(root, "contentHeight"), 30 + 400 + 10));
    QQuickItem *header = itemProp(root, "headerItem");
    CHECK(header && near(header->y(), -30));
    QQuickItem *row0 = itemAtIndex(root, 0);
    CHECK(row0 && near(row0->y(), 0));

    CHECK(prop(root, "currentIndex").toInt() == 0);
    CHECK(itemProp(root, "currentItem") == row0);
    CHECK(prop(row0, "current").toBool());
    QQuickItem *highlight = itemProp(root, "highlightItem");
    CHECK(highlight && near(highlight->y(), 0) && near(highlight->height(), 20) && near(highlight->width(), 100));
    CHECK(highlight && row0 && highlight->z() < row0->z());

    root->forceActiveFocus();
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(window.get(), &down);
    QCoreApplication::sendEvent(window.get(), &down);
    CHECK(prop(root, "currentIndex").toInt() == 2);
    CHECK(!prop(row0, "current").toBool());
    CHECK(prop(itemAtIndex(root, 2), "current").toBool());
    CHECK(highlight && near(highlight->y(), 40));

    // The view follows the current item.
    root->setProperty("currentIndex", 15);
    QQuickItem *row15 = itemAtIndex(root, 15);
    CHECK(row15 && row15->y() + 20 <= real(root, "contentY") + 100 + 0.5);
    CHECK(row15 && row15->y() >= real(root, "contentY") - 0.5);
    CHECK(highlight && near(highlight->y(), 300));

    // At the end the index stops, unless it wraps.
    root->setProperty("currentIndex", 19);
    call(root, "incrementCurrentIndex");
    CHECK(prop(root, "currentIndex").toInt() == 19);
    root->setProperty("keyNavigationWraps", true);
    call(root, "incrementCurrentIndex");
    CHECK(prop(root, "currentIndex").toInt() == 0);

    call(root, "positionViewAtEnd");
    QQuickItem *footer = itemProp(root, "footerItem");
    CHECK(footer && near(footer->y(), 400));
    CHECK(near(real(root, "contentY"), 410 - 100));

    // A drag moves the list and makes the rows that come into view.
    call(root, "positionViewAtBeginning");
    drag(window.get(), QPointF(50, 90), QPointF(50, 10));
    CHECK(real(root, "contentY") > 20);
    CHECK(itemAtIndex(root, 4) != nullptr);
}

static void testListViewModels() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
Item {
    width: 200; height: 100
    ListView {
        objectName: "objects"; width: 100; height: 100
        model: [ { label: "Speed", value: 42 }, { label: "Heading", value: 270 } ]
        delegate: Text { width: 100; height: 20; text: label + " " + modelData.value }
    }
    ListView {
        objectName: "strings"; x: 100; width: 100; height: 100
        model: ["north", "east"]
        delegate: Text { width: 100; height: 20; text: index + ":" + modelData }
    }
    ListView {
        objectName: "required"; width: 100; height: 100
        model: ListModel { ListElement { callsign: "Bravo" } ListElement { callsign: "Charlie" } }
        delegate: Text {
            required property string callsign
            required property int index
            width: 100; height: 20
            text: index + " " + callsign
        }
    }
    ListView {
        objectName: "horizontal"; width: 100; height: 20
        orientation: ListView.Horizontal
        spacing: 2
        model: 10
        delegate: Rectangle { width: 30; height: 20 }
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *objects = root->findChild<QQuickItem *>(QStringLiteral("objects"));
    auto *strings = root->findChild<QQuickItem *>(QStringLiteral("strings"));
    auto *required = root->findChild<QQuickItem *>(QStringLiteral("required"));
    auto *horizontal = root->findChild<QQuickItem *>(QStringLiteral("horizontal"));
    CHECK(prop(itemAtIndex(objects, 1), "text").toString() == QLatin1String("Heading 270"));
    CHECK(prop(itemAtIndex(strings, 1), "text").toString() == QLatin1String("1:east"));
    CHECK(prop(itemAtIndex(required, 1), "text").toString() == QLatin1String("1 Charlie"));
    QQuickItem *h3 = itemAtIndex(horizontal, 3);
    CHECK(h3 && near(h3->x(), 96) && near(h3->y(), 0));
    CHECK(near(real(horizontal, "contentWidth"), 10 * 30 + 9 * 2));
    CHECK(prop(horizontal, "flickableDirection").toInt() == 1); // Flickable.HorizontalFlick
}

// ObjectModel, DelegateModel and Instantiator, the other types of QtQml.Models.
static void testQmlModels() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQml.Models
Item {
    width: 300; height: 100
    property string added
    ObjectModel {
        id: objectModel
        objectName: "objectModel"
        Rectangle { objectName: "red"; width: 50; height: 20; property int place: ObjectModel.index }
        Rectangle { objectName: "green"; width: 50; height: 30; property int place: ObjectModel.index }
    }
    ListView { objectName: "list"; width: 100; height: 100; model: objectModel }
    DelegateModel {
        id: dm
        objectName: "delegateModel"
        model: ListModel { objectName: "fruitModel"; ListElement { name: "Apple" } ListElement { name: "Orange" } }
        delegate: Text { width: 100; height: 20; text: index + " " + name }
    }
    ListView { objectName: "fruit"; x: 100; width: 100; height: 100; model: dm }
    Column {
        objectName: "column"; x: 200
        Repeater { objectName: "repeater"; model: dm }
    }
    Instantiator {
        id: inst
        objectName: "instantiator"
        model: ["alpha", "bravo", "charlie"]
        delegate: QtObject { property string name: modelData; property int place: index }
        onObjectAdded: (index, object) => added += index + object.name + " "
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *objects = root->findChild<QObject *>(QStringLiteral("objectModel"));
    auto *list = root->findChild<QQuickItem *>(QStringLiteral("list"));
    auto *red = root->findChild<QQuickItem *>(QStringLiteral("red"));
    auto *green = root->findChild<QQuickItem *>(QStringLiteral("green"));
    CHECK(prop(objects, "count").toInt() == 2);
    CHECK(prop(list, "count").toInt() == 2);
    CHECK(itemAtIndex(list, 0) == red && itemAtIndex(list, 1) == green);
    CHECK(green && near(green->y(), 20));
    CHECK(prop(red, "place").toInt() == 0 && prop(green, "place").toInt() == 1);
    // Moving the items in the model moves them in the view and changes their index.
    QMetaObject::invokeMethod(objects, "move", Q_ARG(int, 0), Q_ARG(int, 1), Q_ARG(int, 1));
    CHECK(prop(red, "place").toInt() == 1 && prop(green, "place").toInt() == 0);
    CHECK(itemAtIndex(list, 0) == green && itemAtIndex(list, 1) == red);
    // Removed from the model, the item leaves the view but is not deleted.
    QMetaObject::invokeMethod(objects, "remove", Q_ARG(int, 0), Q_ARG(int, 1));
    CHECK(prop(list, "count").toInt() == 1);
    CHECK(green != nullptr && green->parentItem() == nullptr && prop(green, "place").toInt() == -1);

    // A DelegateModel gives the views its model and delegate.
    auto *dm = root->findChild<QObject *>(QStringLiteral("delegateModel"));
    auto *fruit = root->findChild<QQuickItem *>(QStringLiteral("fruit"));
    auto *repeater = root->findChild<QQuickItem *>(QStringLiteral("repeater"));
    CHECK(prop(dm, "count").toInt() == 2);
    CHECK(prop(itemAtIndex(fruit, 1), "text").toString() == QLatin1String("1 Orange"));
    CHECK(prop(repeater, "count").toInt() == 2);
    QObject *fruitModel = root->findChild<QObject *>(QStringLiteral("fruitModel"));
    CHECK(fruitModel != nullptr);
    QMetaObject::invokeMethod(fruitModel, "append",
                              Q_ARG(QVariant, QVariantMap({{QStringLiteral("name"), QStringLiteral("Pear")}})));
    CHECK(prop(dm, "count").toInt() == 3);
    CHECK(prop(fruit, "count").toInt() == 3);
    CHECK(prop(itemAtIndex(fruit, 2), "text").toString() == QLatin1String("2 Pear"));
    CHECK(prop(repeater, "count").toInt() == 3);

    // An Instantiator makes one object for each entry.
    auto *inst = root->findChild<QObject *>(QStringLiteral("instantiator"));
    CHECK(inst != nullptr);
    if (!inst)
        return;
    CHECK(prop(inst, "count").toInt() == 3);
    QObject *second = nullptr;
    QMetaObject::invokeMethod(inst, "objectAt", Q_RETURN_ARG(QObject *, second), Q_ARG(int, 1));
    CHECK(prop(second, "name").toString() == QLatin1String("bravo") && prop(second, "place").toInt() == 1);
    CHECK(prop(prop(inst, "object").value<QObject *>(), "name").toString() == QLatin1String("alpha"));
    CHECK(prop(root.get(), "added").toString() == QLatin1String("0alpha 1bravo 2charlie "));
    inst->setProperty("active", false);
    CHECK(prop(inst, "count").toInt() == 0 && prop(inst, "object").value<QObject *>() == nullptr);
    inst->setProperty("model", 2);
    inst->setProperty("active", true);
    CHECK(prop(inst, "count").toInt() == 2);
}

static void testGridView() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
GridView {
    width: 200; height: 100
    cellWidth: 50; cellHeight: 50
    cacheBuffer: 0
    focus: true
    model: 100
    highlight: Rectangle { color: "yellow" }
    highlightMoveDuration: 0
    delegate: Rectangle { objectName: "row" + index; width: 40; height: 40; property bool current: GridView.isCurrentItem }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(near(real(root, "contentHeight"), 25 * 50));
    CHECK(liveDelegates(root) == 8);
    QQuickItem *five = itemAtIndex(root, 5);
    CHECK(five && near(five->x(), 50) && near(five->y(), 50));

    root->forceActiveFocus();
    QKeyEvent right(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(window.get(), &right);
    QCoreApplication::sendEvent(window.get(), &down);
    CHECK(prop(root, "currentIndex").toInt() == 5);
    CHECK(prop(five, "current").toBool());
    QQuickItem *highlight = itemProp(root, "highlightItem");
    CHECK(highlight && near(highlight->x(), 50) && near(highlight->y(), 50) && near(highlight->width(), 50));

    positionAt(root, 99, 2); // GridView.End
    CHECK(near(real(root, "contentY"), 1250 - 100));
    QQuickItem *last = itemAtIndex(root, 99);
    CHECK(last && near(last->x(), 150) && near(last->y(), 1200));

    // A wider grid has more columns.
    root->setWidth(250);
    QQuickItem *row99 = itemAtIndex(root, 99);
    CHECK(near(real(root, "contentHeight"), 20 * 50));
    CHECK(row99 && near(row99->x(), 200));
}

static void testRendering() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
ListView {
    width: 40; height: 40
    clip: true
    model: ["#ff0000", "#00ff00", "#0000ff", "#ffffff"]
    delegate: Rectangle { width: 40; height: 20; color: modelData }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QImage image = window->grabWindow();
    CHECK(!image.isNull());
    if (!image.isNull()) {
        CHECK(image.pixelColor(20, 10) == QColor(255, 0, 0));
        CHECK(image.pixelColor(20, 30) == QColor(0, 255, 0));
    }
    root->setProperty("contentY", 20);
    image = window->grabWindow();
    if (!image.isNull()) {
        CHECK(image.pixelColor(20, 10) == QColor(0, 255, 0));
        CHECK(image.pixelColor(20, 30) == QColor(0, 0, 255));
    }
}

// The software renderer copies a texture that is as big on the screen as it is in pixels, as a painted item's is at a
// device pixel ratio of 1.75 and a position that is not on a whole pixel, rather than resampling it (which blurs it,
// and costs a sample of four pixels for every pixel, on every frame of a scroll).
static void testTextureAtDeviceSize() {
    // Columns of one pixel, black and red, as big as an item 50.3 by 20 is at 1.75: 89 by 35.
    QImage stripes(89, 35, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < stripes.height(); ++y)
        for (int x = 0; x < stripes.width(); ++x)
            stripes.setPixel(x, y, (x + y) % 2 ? qRgb(255, 0, 0) : qRgb(0, 0, 0));
    const QtQuickPrivate::PlainTexture texture(stripes);
    QImage device(300, 100, QImage::Format_ARGB32_Premultiplied);
    device.fill(Qt::white);
    {
        QPainter p(&device);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.scale(1.75, 1.75);
        QtQuickPrivate::drawTexture(&p, QRectF(10.3, 5.1, 50.3, 20), &texture, QRectF(), false, false, true);
    }
    // At (18.025, 8.925) on the device, rounded to (18, 9): every pixel as it is in the texture, and nothing beside.
    bool same = true;
    for (int y = 0; y < stripes.height(); ++y)
        for (int x = 0; x < stripes.width(); ++x)
            same = same && device.pixel(18 + x, 9 + y) == stripes.pixel(x, y);
    CHECK(same);
    CHECK(device.pixel(17, 20) == qRgb(255, 255, 255) && device.pixel(18 + 89, 20) == qRgb(255, 255, 255));
    CHECK(device.pixel(40, 8) == qRgb(255, 255, 255) && device.pixel(40, 9 + 35) == qRgb(255, 255, 255));

    // Twice as big, it is still scaled smoothly: the columns mix.
    device.fill(Qt::white);
    {
        QPainter p(&device);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.scale(1.75, 1.75);
        QtQuickPrivate::drawTexture(&p, QRectF(10, 5, 100.6, 40), &texture, QRectF(), false, false, true);
    }
    bool mixed = false;
    for (int x = 40; x < 60; ++x) {
        const QRgb c = device.pixel(x, 40);
        mixed = mixed || (qRed(c) > 20 && qRed(c) < 235);
    }
    CHECK(mixed);
}

// An item that counts how often it is painted.
class PaintCounter : public QQuickItem {
public:
    explicit PaintCounter(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }
    int paints = 0;

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override {
        if (old)
            return old;
        return new QtQuickPrivate::FunctionNode([this](QPainter *p) {
            ++paints;
            p->fillRect(boundingRect(), Qt::black);
        });
    }
};

// The renderer passes over what is out of sight: rows of a long page that are outside the view that clips them.
static void testOutOfSightIsNotPainted() {
    QQuickWindow window;
    window.resize(100, 100);
    auto *view = new QQuickItem(window.contentItem());
    view->setSize(QSizeF(100, 100));
    view->setClip(true);
    auto *content = new QQuickItem(view); // as the content of a Flickable, moved by contentY
    QList<PaintCounter *> rows;
    for (int i = 0; i < 20; ++i) {
        auto *row = new PaintCounter(content);
        row->setY(50 * i);
        row->setSize(QSizeF(100, 40));
        rows.append(row);
    }
    window.show();
    const auto paintsAfterGrab = [&] {
        for (PaintCounter *row : rows)
            row->paints = 0;
        (void)window.grabWindow();
    };
    paintsAfterGrab();
    // Rows 0 and 1 are in the view, row 2 is within the margin of 48 below it; row 4 and on are well out of it.
    CHECK(rows[0]->paints == 1 && rows[1]->paints == 1);
    bool skipped = true;
    for (int i = 4; i < rows.size(); ++i)
        skipped = skipped && rows[i]->paints == 0;
    CHECK(skipped);

    content->setY(-500); // scrolled: rows 10 and 11 are in view
    paintsAfterGrab();
    CHECK(rows[10]->paints == 1 && rows[11]->paints == 1);
    CHECK(rows[0]->paints == 0 && rows[5]->paints == 0 && rows[19]->paints == 0);

    // Text taller than its item still shows where it runs into the view, though its item is out of sight.
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(QByteArrayLiteral("import QtQuick\nText { width: 100; height: 1; color: \"black\"; "
                                        "font.pixelSize: 40; text: \"\\u2588\\n\\u2588\\n\\u2588\\n\\u2588\" }"),
                      QUrl(QStringLiteral("file:///text.qml")));
    auto *text = qobject_cast<QQuickItem *>(component.create());
    CHECK(text != nullptr);
    if (!text)
        return;
    content->setY(0);
    for (PaintCounter *row : rows)
        row->setVisible(false);
    text->setParentItem(content);
    text->setParent(content);
    text->setY(-100); // its one pixel of height is 100 above the view; its lines run down into it
    const QImage image = window.grabWindow();
    {
        auto rowsInked = [](const QImage &img) {
            QByteArray out;
            int first = -1, last = -1;
            for (int y = 0; y < img.height(); ++y) {
                bool any = false;
                for (int x = 0; x < img.width(); ++x)
                    any = any || qGray(img.pixel(x, y)) < 128;
                if (any && first < 0)
                    first = y;
                if (any)
                    last = y;
            }
            return QString::asprintf("%dx%d ink rows %d..%d", img.width(), img.height(), first, last);
        };
        std::printf("DIAG contentHeight=%g contentWidth=%g lineCount=%d family=%s\n",
                    text->property("contentHeight").toDouble(), text->property("contentWidth").toDouble(),
                    text->property("lineCount").toInt(),
                    qPrintable(QFontInfo(text->property("font").value<QFont>()).family()));
        std::printf("DIAG at y=-100: %s\n", qPrintable(rowsInked(image)));
        text->setY(0);
        std::printf("DIAG at y=0: %s\n", qPrintable(rowsInked(window.grabWindow())));
        text->setProperty("text", QStringLiteral("MMM\nMMM\nMMM\nMMM"));
        std::printf("DIAG MMM at y=0: %s ch=%g\n", qPrintable(rowsInked(window.grabWindow())),
                    text->property("contentHeight").toDouble());
        text->setY(-100);
        std::printf("DIAG MMM at y=-100: %s\n", qPrintable(rowsInked(window.grabWindow())));
        text->setProperty("text", QStringLiteral("\u2588\n\u2588\n\u2588\n\u2588"));
        std::fflush(stdout);
    }
    bool inked = false;
    for (int y = 0; y < 40 && !image.isNull(); ++y)
        for (int x = 0; x < 100; ++x)
            inked = inked || qGray(image.pixel(x, y)) < 128;
    CHECK(inked);
}

// Model indexes in scripts: the functions of an item model, the properties of an index, DelegateModel.rootIndex
// and ItemSelectionModel.
static void testModelIndexes() {
    QStandardItemModel tree;
    auto *fruit = new QStandardItem(QStringLiteral("Fruit"));
    fruit->appendRow(new QStandardItem(QStringLiteral("Apple")));
    fruit->appendRow(new QStandardItem(QStringLiteral("Pear")));
    auto *veg = new QStandardItem(QStringLiteral("Veg"));
    veg->appendRow(new QStandardItem(QStringLiteral("Leek")));
    tree.appendRow(fruit);
    tree.appendRow(veg);

    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("tree"), &tree);
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQml.Models
Item {
    width: 200; height: 200
    property int rows: tree.rowCount()
    property int row: -1
    property bool valid: false
    property string text
    property int kids: 0
    property string childText
    property int childParentRow: -1
    property bool sameModel: false
    property bool topParentInvalid: false
    property string asText
    property int currentRow: -1
    property int previousRow: -2
    property int selectedCount: 0
    property bool rowSelected: false
    property bool written: false
    Component.onCompleted: {
        var fruit = tree.index(0, 0)
        row = fruit.row
        valid = fruit.valid
        text = tree.data(fruit)
        kids = tree.rowCount(fruit)
        var pear = tree.index(1, 0, fruit)
        childText = tree.data(pear, Qt.DisplayRole)
        childParentRow = pear.parent.row
        sameModel = pear.model === tree
        topParentInvalid = !fruit.parent.valid && !tree.index(5, 0).valid
        asText = String(pear)
        written = tree.setData(tree.index(1, 0), "Vegetables")
    }
    DelegateModel {
        id: dm
        objectName: "dm"
        model: tree
        delegate: Text { width: 100; height: 20; text: display; property bool more: hasModelChildren }
    }
    ListView { objectName: "list"; width: 100; height: 200; model: dm }
    ItemSelectionModel {
        id: selection
        objectName: "selection"
        model: tree
        onCurrentChanged: (current, previous) => { currentRow = current.row; previousRow = previous.row }
    }
    function enterVeg() { dm.rootIndex = dm.modelIndex(1) }
    function goUp() { dm.rootIndex = dm.parentModelIndex() }
    function selectFirst() {
        selection.select(tree.index(0, 0), ItemSelectionModel.Select | ItemSelectionModel.Rows)
        selection.setCurrentIndex(tree.index(1, 0), ItemSelectionModel.NoUpdate)
        selectedCount = selection.selectedIndexes.length
        rowSelected = selection.isRowSelected(0) && selection.isSelected(selection.selectedIndexes[0])
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *o = root.get();
    CHECK(prop(o, "rows").toInt() == 2);
    CHECK(prop(o, "row").toInt() == 0);
    CHECK(prop(o, "valid").toBool());
    CHECK(prop(o, "text").toString() == QStringLiteral("Fruit"));
    CHECK(prop(o, "kids").toInt() == 2);
    CHECK(prop(o, "childText").toString() == QStringLiteral("Pear"));
    CHECK(prop(o, "childParentRow").toInt() == 0);
    CHECK(prop(o, "sameModel").toBool());
    CHECK(prop(o, "topParentInvalid").toBool());
    CHECK(prop(o, "asText").toString() == QStringLiteral("QModelIndex(1,0)"));
    CHECK(prop(o, "written").toBool());
    CHECK(veg->text() == QStringLiteral("Vegetables"));

    // DelegateModel.rootIndex: the view shows the children of the root.
    auto *dm = o->findChild<QObject *>(QStringLiteral("dm"));
    auto *list = o->findChild<QQuickItem *>(QStringLiteral("list"));
    CHECK(prop(dm, "count").toInt() == 2);
    QQuickItem *first = itemAtIndex(list, 0);
    CHECK(first && first->property("text").toString() == QStringLiteral("Fruit"));
    CHECK(first && first->property("more").toBool());
    QJSValue self = engine.newQObject(o);
    self.property("enterVeg").call();
    CHECK(prop(dm, "count").toInt() == 1);
    CHECK(prop(list, "count").toInt() == 1);
    first = itemAtIndex(list, 0);
    CHECK(first && first->property("text").toString() == QStringLiteral("Leek"));
    CHECK(first && !first->property("more").toBool());
    CHECK(prop(dm, "rootIndex").value<QModelIndex>() == tree.index(1, 0));
    // Rows added under the root reach the view; rows elsewhere do not.
    veg->appendRow(new QStandardItem(QStringLiteral("Onion")));
    CHECK(prop(list, "count").toInt() == 2);
    fruit->appendRow(new QStandardItem(QStringLiteral("Plum")));
    CHECK(prop(list, "count").toInt() == 2);
    self.property("goUp").call();
    CHECK(prop(dm, "count").toInt() == 2);
    CHECK(!prop(dm, "rootIndex").value<QModelIndex>().isValid());

    // ItemSelectionModel.
    auto *selection = qobject_cast<QItemSelectionModel *>(o->findChild<QObject *>(QStringLiteral("selection")));
    CHECK(selection && selection->model() == &tree);
    self.property("selectFirst").call();
    CHECK(selection && selection->isSelected(tree.index(0, 0)));
    CHECK(prop(o, "selectedCount").toInt() == 1);
    CHECK(prop(o, "rowSelected").toBool());
    CHECK(prop(o, "currentRow").toInt() == 1);
    CHECK(prop(o, "previousRow").toInt() == -1);
    CHECK(prop(selection, "hasSelection").toBool());
    CHECK(prop(selection, "currentIndex").value<QModelIndex>() == tree.index(1, 0));
}

// A platform with an on-screen keyboard shows it when a text input takes the focus, is told where the input is so that
// the window can slide up, puts it away when the focus goes to an item that takes no text, and shows it again when the
// input that has the focus is pressed.
static void testTextInputShowsKeyboard() {
    auto *platform = dynamic_cast<QOffscreenIntegration *>(QtPrivate::GuiAccess::integration());
    CHECK(platform != nullptr);
    if (!platform)
        return;
    platform->inputPanel = {};
    platform->inputPanel.present = true;
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    const std::unique_ptr<QQuickView> view = show(engine, R"(
import QtQuick
Item {
    width: 200; height: 300
    TextInput { objectName: "field"; x: 10; y: 200; width: 180; height: 30 }
    TextInput { objectName: "secret"; x: 10; y: 100; width: 180; height: 30; echoMode: TextInput.Password }
    TextInput { objectName: "fixed"; x: 10; y: 20; width: 180; height: 30; readOnly: true }
    Item { objectName: "other"; focus: false; activeFocusOnTab: true }
}
)", &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *field = root->findChild<QQuickItem *>(QStringLiteral("field"));
    auto *other = root->findChild<QQuickItem *>(QStringLiteral("other"));
    CHECK(field && other);
    if (!field || !other)
        return;
    CHECK(!platform->inputPanel.visible);

    mouse(view.get(), QEvent::MouseButtonPress, QPointF(50, 215));
    mouse(view.get(), QEvent::MouseButtonRelease, QPointF(50, 215));
    CHECK(field->hasActiveFocus());
    CHECK(platform->inputPanel.visible);
    CHECK(platform->inputPanel.window == view.get());
    CHECK(platform->inputPanel.item == QRect(10, 200, 180, 30));
    CHECK(platform->inputPanel.minimumHeight == view->height()); // slid up, not squeezed
    CHECK(platform->inputPanel.hints == Qt::ImhNone);

    // The user put it away (the Back key of Android); pressing the input brings it back.
    platform->inputPanel.visible = false;
    const int before = platform->inputPanel.requests;
    mouse(view.get(), QEvent::MouseButtonPress, QPointF(60, 215));
    mouse(view.get(), QEvent::MouseButtonRelease, QPointF(60, 215));
    CHECK(platform->inputPanel.visible);
    CHECK(platform->inputPanel.requests == before + 1);

    // A password: the keyboard is told not to remember it.
    mouse(view.get(), QEvent::MouseButtonPress, QPointF(50, 115));
    mouse(view.get(), QEvent::MouseButtonRelease, QPointF(50, 115));
    CHECK(platform->inputPanel.visible);
    CHECK(platform->inputPanel.hints.testFlag(Qt::ImhHiddenText));
    CHECK(platform->inputPanel.item == QRect(10, 100, 180, 30));

    // An item that takes no text, and a read-only input, put it away.
    other->forceActiveFocus();
    CHECK(!platform->inputPanel.visible);
    mouse(view.get(), QEvent::MouseButtonPress, QPointF(50, 35));
    mouse(view.get(), QEvent::MouseButtonRelease, QPointF(50, 35));
    CHECK(!platform->inputPanel.visible);
    platform->inputPanel = {};
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testFlickableBasics();
    testFlickableDrag();
    testDragFlick();
    testTouchFlick();
    testTextInputShowsKeyboard();
    testFlick();
    testListModel();
    testListViewVirtual();
    testListViewVariableSizes();
    testListViewModelChanges();
    testCurrentIndexBeforeModel();
    testListViewCurrentAndHighlight();
    testListViewModels();
    testQmlModels();
    testModelIndexes();
    testGridView();
    testRendering();
    testTextureAtDeviceSize();
    testOutOfSightIsNotPainted();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick view tests passed\n");
    return g_failures ? 1 : 0;
}
