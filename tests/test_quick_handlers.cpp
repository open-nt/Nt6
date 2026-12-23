// MIT License - see LICENSE
//
// Tests for the pointer handlers of QtQuick on the offscreen platform: TapHandler, DragHandler, HoverHandler,
// WheelHandler, PinchHandler and PointHandler, alone and beside MouseArea.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtimer.h>
#include <QtGui/qcursor.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>
#include <QtGui/qvectornd.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>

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

static bool near(double a, double b, double tolerance = 0.01) { return std::abs(a - b) <= tolerance; }

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// A QML document shown in a window of 300 by 300.
class Scene {
public:
    explicit Scene(const char *qml) {
        QQmlComponent component(&engine);
        component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///handlers.qml")));
        root.reset(qobject_cast<QQuickItem *>(component.create()));
        if (!root) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return;
        }
        window.resize(300, 300);
        root->setParentItem(window.contentItem());
        window.show();
    }
    ~Scene() { root.reset(); }
    Scene(const Scene &) = delete;
    Scene &operator=(const Scene &) = delete;

    QVariant prop(const char *name) const { return root ? root->property(name) : QVariant(); }
    QObject *object(const char *name) const {
        return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
    }
    QQuickItem *item(const char *name) const {
        return root ? root->findChild<QQuickItem *>(QString::fromLatin1(name)) : nullptr;
    }

    void mouse(QEvent::Type type, QPointF pos, Qt::MouseButton button, Qt::MouseButtons buttons,
               Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QMouseEvent event(type, pos, pos, button, buttons, modifiers);
        QCoreApplication::sendEvent(&window, &event);
    }
    void press(QPointF pos, Qt::MouseButton button = Qt::LeftButton) {
        mouse(QEvent::MouseButtonPress, pos, button, button);
    }
    void move(QPointF pos, Qt::MouseButtons buttons = Qt::LeftButton) {
        mouse(QEvent::MouseMove, pos, Qt::NoButton, buttons);
    }
    void release(QPointF pos, Qt::MouseButton button = Qt::LeftButton) {
        mouse(QEvent::MouseButtonRelease, pos, button, Qt::NoButton);
    }
    void click(QPointF pos) {
        press(pos);
        release(pos);
    }
    void touch(QEvent::Type type, const QList<QEventPoint> &points) {
        QTouchEvent event(type, Qt::NoModifier, points);
        QCoreApplication::sendEvent(&window, &event);
    }
    void wheel(QPointF pos, QPoint angle) {
        QWheelEvent event(pos, pos, QPoint(), angle, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &event);
    }

    QQmlEngine engine;
    QQuickWindow window;
    std::unique_ptr<QQuickItem> root;
};

static void waitDoubleClickInterval() { wait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50); }

static QEventPoint touchPoint(int id, QEventPoint::State state, QPointF pos) {
    return QEventPoint(id, state, pos, pos);
}

// A tap and a double tap on a rectangle that has no MouseArea, and the arguments of the signals.
static void testTap() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int taps: 0
    property int singles: 0
    property int doubles: 0
    property bool wasPressed: false
    property real lastX: -1
    property real lastSceneX: -1
    property int lastButton: -1
    property real singleX: -1
    property int stateSeen: -1
    property bool releasedState: false
    property string parentName: ""
    Rectangle {
        objectName: "tapped rectangle"
        x: 20; y: 20; width: 100; height: 100
        TapHandler {
            objectName: "tap"
            onPressedChanged: if (pressed) wasPressed = true
            onTapped: (eventPoint, button) => {
                taps++; lastX = eventPoint.position.x; lastSceneX = eventPoint.scenePosition.x; lastButton = button
                stateSeen = eventPoint.state
                releasedState = eventPoint.state === EventPoint.Released
                parentName = parent.objectName
            }
            onSingleTapped: { singles++; singleX = eventPoint.position.x }
            onDoubleTapped: doubles++
        }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QObject *tap = scene.object("tap");
    CHECK(tap != nullptr);
    scene.press(QPointF(30, 40));
    CHECK(tap && tap->property("pressed").toBool());
    CHECK(tap && tap->property("active").toBool());
    scene.release(QPointF(30, 40));
    CHECK(tap && !tap->property("pressed").toBool());
    CHECK(scene.prop("wasPressed").toBool());
    CHECK(scene.prop("taps").toInt() == 1);
    CHECK(scene.prop("singles").toInt() == 1);
    CHECK(scene.prop("doubles").toInt() == 0);
    CHECK(near(scene.prop("lastX").toDouble(), 10));
    CHECK(near(scene.prop("lastSceneX").toDouble(), 30));
    CHECK(near(scene.prop("singleX").toDouble(), 10));
    CHECK(scene.prop("lastButton").toInt() == Qt::LeftButton);
    CHECK(scene.prop("stateSeen").toInt() == QEventPoint::Released);
    CHECK(scene.prop("releasedState").toBool());
    CHECK(scene.prop("parentName").toString() == QStringLiteral("tapped rectangle"));
    CHECK(tap && tap->property("tapCount").toInt() == 1);

    scene.click(QPointF(31, 41));
    CHECK(scene.prop("taps").toInt() == 2);
    CHECK(scene.prop("doubles").toInt() == 1);
    CHECK(tap && tap->property("tapCount").toInt() == 2);

    // Outside the rectangle nothing happens.
    scene.click(QPointF(200, 200));
    CHECK(scene.prop("taps").toInt() == 2);

    // A drag past the threshold is no tap.
    wait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
    scene.press(QPointF(30, 40));
    scene.move(QPointF(80, 40));
    CHECK(tap && !tap->property("pressed").toBool());
    scene.release(QPointF(80, 40));
    CHECK(scene.prop("taps").toInt() == 2);

    // A tap of a touch screen.
    scene.touch(QEvent::TouchBegin, {touchPoint(3, QEventPoint::Pressed, QPointF(50, 50))});
    CHECK(tap && tap->property("pressed").toBool());
    scene.touch(QEvent::TouchEnd, {touchPoint(3, QEventPoint::Released, QPointF(50, 50))});
    CHECK(scene.prop("taps").toInt() == 3);
    CHECK(scene.prop("lastButton").toInt() == Qt::NoButton);

    // A handler disabled during a press lets the point go and is no longer pressed.
    scene.press(QPointF(30, 40));
    CHECK(tap && tap->property("pressed").toBool());
    if (tap)
        tap->setProperty("enabled", false);
    scene.move(QPointF(31, 40));
    CHECK(tap && !tap->property("pressed").toBool());
    scene.release(QPointF(31, 40));
    CHECK(scene.prop("taps").toInt() == 3);
    if (tap)
        tap->setProperty("enabled", true);
}

// A TapHandler beside a MouseArea: both see the press, and the MouseArea still clicks.
static void testTapBesideMouseArea() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int taps: 0
    property int clicks: 0
    property int areaPresses: 0
    property int withinTaps: 0
    Rectangle {
        width: 100; height: 100
        TapHandler { onTapped: taps++ }
        MouseArea { anchors.fill: parent; onClicked: clicks++ }
    }
    Item {
        x: 150; width: 100; height: 100
        MouseArea { anchors.fill: parent; onPressed: areaPresses++ }
        Rectangle {
            anchors.fill: parent
            TapHandler { gesturePolicy: TapHandler.WithinBounds; onTapped: withinTaps++ }
        }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    scene.click(QPointF(50, 50));
    CHECK(scene.prop("clicks").toInt() == 1);
    CHECK(scene.prop("taps").toInt() == 1);

    // A touch that the TapHandler watches still reaches the MouseArea as the mouse.
    waitDoubleClickInterval();
    scene.touch(QEvent::TouchBegin, {touchPoint(5, QEventPoint::Pressed, QPointF(50, 50))});
    scene.touch(QEvent::TouchEnd, {touchPoint(5, QEventPoint::Released, QPointF(50, 50))});
    CHECK(scene.prop("clicks").toInt() == 2);
    CHECK(scene.prop("taps").toInt() == 2);

    // A TapHandler that takes the press for itself keeps it from the MouseArea below.
    scene.click(QPointF(200, 50));
    CHECK(scene.prop("withinTaps").toInt() == 1);
    CHECK(scene.prop("areaPresses").toInt() == 0);
}

// A long press, and timeHeld.
static void testLongPress() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int taps: 0
    property int longs: 0
    Rectangle {
        width: 100; height: 100
        TapHandler { objectName: "tap"; longPressThreshold: 0.1; onTapped: taps++; onLongPressed: longs++ }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QObject *tap = scene.object("tap");
    CHECK(tap && near(tap->property("timeHeld").toDouble(), -1));
    scene.press(QPointF(50, 50));
    wait(250);
    CHECK(scene.prop("longs").toInt() == 1);
    CHECK(tap && tap->property("timeHeld").toDouble() >= 0.1);
    scene.release(QPointF(50, 50));
    CHECK(scene.prop("taps").toInt() == 0);
    CHECK(tap && near(tap->property("timeHeld").toDouble(), -1));
    // A short press is a tap.
    scene.click(QPointF(50, 50));
    CHECK(scene.prop("taps").toInt() == 1);
    CHECK(scene.prop("longs").toInt() == 1);
}

// A DragHandler moves its target once the point passes the threshold, and takes the press from the MouseArea.
static void testDrag() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int areaPresses: 0
    property int areaCanceled: 0
    property int areaClicks: 0
    Rectangle {
        objectName: "box"
        width: 50; height: 50
        DragHandler { objectName: "drag" }
        MouseArea {
            anchors.fill: parent
            onPressed: areaPresses++
            onCanceled: areaCanceled++
            onClicked: areaClicks++
        }
    }
    Rectangle {
        objectName: "slider"
        y: 100; width: 20; height: 20
        DragHandler { objectName: "limited"; xAxis.minimum: 0; xAxis.maximum: 30; yAxis.enabled: false }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QQuickItem *box = scene.item("box");
    QObject *drag = scene.object("drag");
    CHECK(box && drag);
    if (!box || !drag)
        return;
    scene.press(QPointF(10, 10));
    CHECK(scene.prop("areaPresses").toInt() == 1);
    scene.move(QPointF(13, 12));
    CHECK(!drag->property("active").toBool());
    CHECK(near(box->x(), 0) && near(box->y(), 0));
    scene.move(QPointF(40, 40));
    CHECK(drag->property("active").toBool());
    CHECK(scene.prop("areaCanceled").toInt() == 1);
    scene.move(QPointF(60, 70));
    CHECK(near(box->x(), 50) && near(box->y(), 60));
    scene.release(QPointF(60, 70));
    CHECK(!drag->property("active").toBool());
    CHECK(scene.prop("areaClicks").toInt() == 0);
    const QVector2D persistent = drag->property("persistentTranslation").value<QVector2D>();
    CHECK(near(persistent.x(), 50) && near(persistent.y(), 60));

    // A second drag adds to the persistent translation and starts the active one again.
    scene.press(QPointF(60, 70));
    scene.move(QPointF(80, 70));
    scene.move(QPointF(90, 70));
    scene.release(QPointF(90, 70));
    CHECK(near(box->x(), 80) && near(box->y(), 60));
    const QVector2D active = drag->property("activeTranslation").value<QVector2D>();
    CHECK(near(active.x(), 30) && near(active.y(), 0));
    CHECK(near(drag->property("persistentTranslation").value<QVector2D>().x(), 80));

    // The axes: x is bounded, y does not move.
    QQuickItem *slider = scene.item("slider");
    CHECK(slider != nullptr);
    if (!slider)
        return;
    scene.press(QPointF(10, 110));
    scene.move(QPointF(40, 150));
    scene.move(QPointF(200, 200));
    CHECK(near(slider->x(), 30));
    CHECK(near(slider->y(), 100));
    scene.move(QPointF(-100, 200));
    CHECK(near(slider->x(), 0));
    scene.release(QPointF(-100, 200));
}

// A MouseArea that keeps its grab is not robbed by a DragHandler.
static void testDragRespectsKeepMouseGrab() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int areaCanceled: 0
    Rectangle {
        objectName: "box"
        width: 50; height: 50
        DragHandler { objectName: "drag" }
        MouseArea { anchors.fill: parent; preventStealing: true; onCanceled: areaCanceled++ }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QQuickItem *box = scene.item("box");
    scene.press(QPointF(10, 10));
    scene.move(QPointF(40, 40));
    scene.move(QPointF(60, 60));
    scene.release(QPointF(60, 60));
    CHECK(scene.prop("areaCanceled").toInt() == 0);
    CHECK(box && near(box->x(), 0));
}

// HoverHandler: hovered, its point, and the cursor of the window.
static void testHover() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property real hoverX: hover.point.position.x
    Rectangle {
        x: 100; width: 50; height: 50
        HoverHandler { id: hover; objectName: "hover"; cursorShape: Qt.PointingHandCursor }
    }
    Rectangle {
        y: 200; width: 50; height: 50
        HoverHandler { objectName: "shift"; acceptedModifiers: Qt.ShiftModifier }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QObject *hover = scene.object("hover");
    CHECK(hover && !hover->property("hovered").toBool());
    scene.move(QPointF(120, 20), Qt::NoButton);
    CHECK(hover && hover->property("hovered").toBool());
    CHECK(near(scene.prop("hoverX").toDouble(), 20));
    CHECK(scene.window.cursor().shape() == Qt::PointingHandCursor);
    scene.move(QPointF(10, 120), Qt::NoButton);
    CHECK(hover && !hover->property("hovered").toBool());
    CHECK(scene.window.cursor().shape() == Qt::ArrowCursor);

    // The modifiers it accepts.
    QObject *shift = scene.object("shift");
    scene.move(QPointF(10, 220), Qt::NoButton);
    CHECK(shift && !shift->property("hovered").toBool());
    scene.mouse(QEvent::MouseMove, QPointF(11, 221), Qt::NoButton, Qt::NoButton, Qt::ShiftModifier);
    CHECK(shift && shift->property("hovered").toBool());

    // Leaving the window ends the hover.
    scene.move(QPointF(120, 20), Qt::NoButton);
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(&scene.window, &leave);
    CHECK(hover && !hover->property("hovered").toBool());
}

// WheelHandler: its rotation, and the property of its target that it changes.
static void testWheel() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int wheels: 0
    property int areaWheels: 0
    Rectangle {
        objectName: "mover"
        width: 100; height: 100
        WheelHandler { objectName: "wheel"; property: "x"; onWheel: (event) => wheels++ }
    }
    MouseArea { x: 150; width: 100; height: 100; onWheel: areaWheels++ }
    Rectangle {
        objectName: "zoom"
        x: 150; width: 100; height: 100
        WheelHandler { property: "scale"; targetTransformAroundCursor: false }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QQuickItem *mover = scene.item("mover");
    QObject *wheel = scene.object("wheel");
    scene.wheel(QPointF(50, 50), QPoint(0, 120));
    CHECK(mover && near(mover->x(), 15));
    CHECK(wheel && near(wheel->property("rotation").toDouble(), 15));
    CHECK(wheel && wheel->property("active").toBool());
    CHECK(scene.prop("wheels").toInt() == 1);
    scene.wheel(QPointF(60, 50), QPoint(0, -240));
    CHECK(mover && near(mover->x(), -15));
    wait(200);
    CHECK(wheel && !wheel->property("active").toBool());

    // The scale is multiplied by the cube root of two for each step; the MouseArea under the handler's item sees no
    // wheel.
    QQuickItem *zoom = scene.item("zoom");
    scene.wheel(QPointF(200, 50), QPoint(0, 360));
    CHECK(zoom && near(zoom->scale(), 2.0));
    CHECK(scene.prop("areaWheels").toInt() == 0);
}

// PinchHandler: two touch points that move apart scale the target.
static void testPinch() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    Rectangle {
        objectName: "photo"
        x: 50; y: 50; width: 100; height: 100
        PinchHandler { objectName: "pinch"; rotationAxis.enabled: false; maximumScale: 3 }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QQuickItem *photo = scene.item("photo");
    QObject *pinch = scene.object("pinch");
    CHECK(photo && pinch);
    if (!photo || !pinch)
        return;
    using S = QEventPoint;
    scene.touch(QEvent::TouchBegin,
                {touchPoint(1, S::Pressed, QPointF(80, 100)), touchPoint(2, S::Pressed, QPointF(120, 100))});
    CHECK(!pinch->property("active").toBool());
    scene.touch(QEvent::TouchUpdate,
                {touchPoint(1, S::Updated, QPointF(60, 100)), touchPoint(2, S::Updated, QPointF(140, 100))});
    CHECK(pinch->property("active").toBool());
    CHECK(near(photo->scale(), 1));
    scene.touch(QEvent::TouchUpdate,
                {touchPoint(1, S::Updated, QPointF(40, 100)), touchPoint(2, S::Updated, QPointF(160, 100))});
    CHECK(near(photo->scale(), 1.5));
    CHECK(near(pinch->property("activeScale").toDouble(), 1.5));
    // The centroid stayed put, so the centre of the rectangle did too.
    const QPointF centre = photo->mapToScene(QPointF(50, 50));
    CHECK(near(centre.x(), 100) && near(centre.y(), 100));
    // The maximum scale holds.
    scene.touch(QEvent::TouchUpdate,
                {touchPoint(1, S::Updated, QPointF(0, 100)), touchPoint(2, S::Updated, QPointF(400, 100))});
    CHECK(near(photo->scale(), 3));
    scene.touch(QEvent::TouchEnd,
                {touchPoint(1, S::Released, QPointF(0, 100)), touchPoint(2, S::Released, QPointF(400, 100))});
    CHECK(!pinch->property("active").toBool());
    CHECK(near(pinch->property("persistentScale").toDouble(), 3));
}

// PointHandler, the device filter and the margin.
static void testPointAndFilters() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int touchTaps: 0
    property int marginTaps: 0
    Rectangle {
        width: 100; height: 100
        PointHandler { objectName: "point" }
        TapHandler { acceptedDevices: PointerDevice.TouchScreen; onTapped: touchTaps++ }
    }
    Rectangle {
        x: 200; y: 200; width: 20; height: 20
        TapHandler { margin: 10; onTapped: marginTaps++ }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QObject *point = scene.object("point");
    scene.press(QPointF(20, 30));
    CHECK(point && point->property("active").toBool());
    scene.move(QPointF(25, 50));
    CHECK(point && near(point->property("translation").value<QVector2D>().y(), 20));
    scene.release(QPointF(25, 50));
    CHECK(point && !point->property("active").toBool());
    CHECK(scene.prop("touchTaps").toInt() == 0);

    scene.click(QPointF(195, 195));
    CHECK(scene.prop("marginTaps").toInt() == 1);
    scene.click(QPointF(185, 185));
    CHECK(scene.prop("marginTaps").toInt() == 1);
}

// A handler deleted while it holds the mouse leaves nothing behind.
static void testDeletion() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    Rectangle { objectName: "box"; width: 100; height: 100; TapHandler { objectName: "tap" } }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    scene.press(QPointF(50, 50));
    delete scene.item("box");
    scene.move(QPointF(60, 60));
    scene.release(QPointF(60, 60));
    scene.click(QPointF(50, 50));
    CHECK(scene.object("tap") == nullptr);
}

// More of the handlers: wheel zoom about the cursor, a pinch that rotates, exclusive tap signals, grab permissions,
// canceled taps and a TapHandler inside a Flickable.
static void testMore() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    property int singles: 0
    property int doubles: 0
    property int canceledTaps: 0
    property int flickTaps: 0
    property int areaCanceled: 0
    Rectangle {
        objectName: "zoom"
        width: 100; height: 100
        WheelHandler { property: "scale" }
    }
    Rectangle {
        objectName: "taps"
        x: 150; width: 100; height: 100
        TapHandler {
            exclusiveSignals: TapHandler.SingleTap | TapHandler.DoubleTap
            onSingleTapped: singles++
            onDoubleTapped: doubles++
            onCanceled: canceledTaps++
        }
    }
    Rectangle {
        objectName: "polite"
        y: 150; width: 50; height: 50
        DragHandler { grabPermissions: PointerHandler.TakeOverForbidden }
        MouseArea { anchors.fill: parent; onCanceled: areaCanceled++ }
    }
    Flickable {
        objectName: "flick"
        x: 150; y: 150; width: 100; height: 100
        contentWidth: 100; contentHeight: 400
        Rectangle { width: 100; height: 400; TapHandler { onTapped: flickTaps++ } }
    }
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    // A step of the wheel about the point (25, 25) keeps that point where it is.
    QQuickItem *zoom = scene.item("zoom");
    scene.wheel(QPointF(25, 25), QPoint(0, 120));
    CHECK(zoom && near(zoom->scale(), 1.2599));
    if (zoom) {
        const QPointF under = zoom->mapToScene(QPointF(25, 25));
        CHECK(near(under.x(), 25) && near(under.y(), 25));
    }

    // With both signals exclusive, a single tap waits for the double-click interval; a double tap gives only
    // doubleTapped.
    const int interval = QGuiApplication::styleHints()->mouseDoubleClickInterval();
    scene.click(QPointF(200, 50));
    CHECK(scene.prop("singles").toInt() == 0);
    wait(interval + 100);
    CHECK(scene.prop("singles").toInt() == 1);
    scene.click(QPointF(200, 50));
    scene.click(QPointF(200, 50));
    wait(interval + 100);
    CHECK(scene.prop("singles").toInt() == 1);
    CHECK(scene.prop("doubles").toInt() == 1);
    // A drag cancels the tap.
    scene.press(QPointF(200, 50));
    scene.move(QPointF(240, 50));
    scene.release(QPointF(240, 50));
    CHECK(scene.prop("canceledTaps").toInt() == 1);

    // A DragHandler that may not take over leaves the MouseArea alone.
    QQuickItem *polite = scene.item("polite");
    scene.press(QPointF(10, 160));
    scene.move(QPointF(40, 190));
    scene.move(QPointF(60, 210));
    scene.release(QPointF(60, 210));
    CHECK(scene.prop("areaCanceled").toInt() == 0);
    CHECK(polite && near(polite->x(), 0));

    // Inside a Flickable: a tap is a tap, and a drag flicks rather than taps.
    QQuickItem *flick = scene.item("flick");
    wait(interval + 50);
    scene.click(QPointF(200, 200));
    CHECK(scene.prop("flickTaps").toInt() == 1);
    scene.press(QPointF(200, 240));
    for (int y = 230; y >= 160; y -= 10)
        scene.move(QPointF(200, y));
    scene.release(QPointF(200, 160));
    CHECK(scene.prop("flickTaps").toInt() == 1);
    CHECK(flick && flick->property("contentY").toDouble() > 0);
}

// A pinch that turns the target, and a DragHandler moved by a finger.
static void testPinchRotationAndTouchDrag() {
    Scene scene(R"(
import QtQuick
Item {
    width: 300; height: 300
    Rectangle {
        objectName: "photo"
        x: 50; y: 50; width: 100; height: 100
        PinchHandler { objectName: "pinch" }
    }
    Rectangle {
        objectName: "card"
        x: 200; y: 200; width: 50; height: 50
        DragHandler { }
        MouseArea { anchors.fill: parent; onPressed: areaPresses++; onCanceled: areaCanceled++ }
    }
    property int areaPresses: 0
    property int areaCanceled: 0
}
)");
    CHECK(scene.root != nullptr);
    if (!scene.root)
        return;
    QQuickItem *photo = scene.item("photo");
    QObject *pinch = scene.object("pinch");
    using S = QEventPoint;
    scene.touch(QEvent::TouchBegin,
                {touchPoint(1, S::Pressed, QPointF(70, 100)), touchPoint(2, S::Pressed, QPointF(130, 100))});
    scene.touch(QEvent::TouchUpdate,
                {touchPoint(1, S::Updated, QPointF(70, 85)), touchPoint(2, S::Updated, QPointF(130, 115))});
    // From here, a quarter turn about the centre.
    scene.touch(QEvent::TouchUpdate,
                {touchPoint(1, S::Updated, QPointF(115, 70)), touchPoint(2, S::Updated, QPointF(85, 130))});
    CHECK(pinch && pinch->property("active").toBool());
    CHECK(photo && near(photo->rotation(), 90, 0.5));
    CHECK(pinch && near(pinch->property("activeRotation").toDouble(), 90, 0.5));
    scene.touch(QEvent::TouchEnd,
                {touchPoint(1, S::Released, QPointF(115, 70)), touchPoint(2, S::Released, QPointF(85, 130))});
    CHECK(pinch && !pinch->property("active").toBool());

    QQuickItem *card = scene.item("card");
    scene.touch(QEvent::TouchBegin, {touchPoint(7, S::Pressed, QPointF(210, 210))});
    scene.touch(QEvent::TouchUpdate, {touchPoint(7, S::Updated, QPointF(190, 210))});
    scene.touch(QEvent::TouchUpdate, {touchPoint(7, S::Updated, QPointF(160, 220))});
    scene.touch(QEvent::TouchEnd, {touchPoint(7, S::Released, QPointF(160, 220))});
    CHECK(card && near(card->x(), 150) && near(card->y(), 210));
    CHECK(scene.prop("areaPresses").toInt() == 1);
    CHECK(scene.prop("areaCanceled").toInt() == 1);
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testTap();
    testTapBesideMouseArea();
    testLongPress();
    testDrag();
    testDragRespectsKeepMouseGrab();
    testHover();
    testWheel();
    testPinch();
    testPointAndFilters();
    testDeletion();
    testMore();
    testPinchRotationAndTouchDrag();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick handler tests passed\n");
    return g_failures ? 1 : 0;
}
