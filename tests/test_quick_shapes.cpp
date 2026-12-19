// MIT License - see LICENSE
//
// Tests for Path and its elements, QtQuick.Shapes and Canvas on the offscreen platform: the geometry of each path
// element, SVG path data, shapes filled with colours and gradients and stroked, the "2d" context of Canvas and what
// both draw in a window.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainterpath.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>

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

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static bool near(qreal a, qreal b, qreal tolerance = 0.5) { return std::fabs(a - b) <= tolerance; }
static bool near(const QPointF &a, const QPointF &b, qreal tolerance = 0.5) {
    return near(a.x(), b.x(), tolerance) && near(a.y(), b.y(), tolerance);
}

static QPointF pointAt(QObject *path, qreal t) {
    QPointF result;
    QMetaObject::invokeMethod(path, "pointAtPercent", Q_RETURN_ARG(QPointF, result), Q_ARG(qreal, t));
    return result;
}

// Loads `qml`, whose root is an item, into a view of `size` and grabs what it draws.
static QImage render(QQuickView &view, const char *qml, const QSize &size, QQuickItem **rootOut = nullptr) {
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(size);
    QQmlComponent component(view.engine());
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///view.qml")));
    auto *item = qobject_cast<QQuickItem *>(component.create());
    if (!item) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return QImage();
    }
    item->setParent(&view);
    item->setParentItem(view.contentItem());
    item->setSize(QSizeF(size));
    view.show();
    if (rootOut)
        *rootOut = item;
    return view.grabWindow();
}

static bool colorNear(const QColor &a, const QColor &b, int tolerance = 12) {
    return std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance &&
           std::abs(a.blue() - b.blue()) <= tolerance && std::abs(a.alpha() - b.alpha()) <= tolerance;
}

static void testPathElements() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"qml(
import QtQuick 2.15
QtObject {
    property Path lines: Path {
        startX: 10; startY: 10
        PathLine { x: 50; y: 10 }
        PathLine { relativeX: 0; relativeY: 40 }
        PathLine { x: 10 }
    }
    property Path arc: Path {
        startX: 0; startY: 0
        PathArc { x: 20; y: 0; radiusX: 10; radiusY: 10 }
    }
    property Path counter: Path {
        startX: 0; startY: 0
        PathArc { x: 20; y: 0; radiusX: 10; radiusY: 10; direction: PathArc.Counterclockwise }
    }
    property Path angle: Path {
        PathAngleArc { centerX: 50; centerY: 50; radiusX: 40; radiusY: 40; startAngle: 0; sweepAngle: 90 }
    }
    property Path curves: Path {
        startX: 0; startY: 0
        PathQuad { x: 20; y: 0; controlX: 10; controlY: 20 }
        PathCubic { x: 40; y: 0; control1X: 25; control1Y: -10; control2X: 35; control2Y: -10 }
    }
    property Path svg: Path {
        PathSvg { path: "M 0 0 h 30 v 20 H 0 z" }
    }
    property Path polyline: Path {
        PathPolyline { path: [Qt.point(0, 0), Qt.point(10, 5), Qt.point(20, 0)] }
    }
    property Path rect: Path {
        PathRectangle { x: 5; y: 5; width: 40; height: 20; radius: 5 }
    }
    property Path closedPath: Path {
        startX: 0; startY: 0
        PathLine { x: 10; y: 0 }
        PathLine { x: 10; y: 10 }
        PathLine { x: 0; y: 0 }
    }
}
)qml"));
    CHECK(root != nullptr);
    if (!root)
        return;
    const auto path = [&](const char *name) { return root->property(name).value<QObject *>(); };
    QObject *lines = path("lines");
    CHECK(lines != nullptr);
    if (lines) {
        CHECK(near(pointAt(lines, 0), QPointF(10, 10)));
        CHECK(near(pointAt(lines, 1), QPointF(10, 50)));
        // 40 + 40 + 40 long: the middle is the end of the second line.
        CHECK(near(pointAt(lines, 0.5), QPointF(50, 30), 1.0));
        CHECK(!lines->property("closed").toBool());
    }
    // Clockwise, with y down, the arc from (0, 0) to (20, 0) goes over the top.
    if (QObject *arc = path("arc"))
        CHECK(near(pointAt(arc, 0.5), QPointF(10, -10), 0.6));
    if (QObject *counter = path("counter"))
        CHECK(near(pointAt(counter, 0.5), QPointF(10, 10), 0.6));
    if (QObject *angle = path("angle")) {
        CHECK(near(pointAt(angle, 0), QPointF(90, 50)));
        CHECK(near(pointAt(angle, 1), QPointF(50, 90)));
    }
    if (QObject *curves = path("curves")) {
        CHECK(near(pointAt(curves, 1), QPointF(40, 0)));
        CHECK(near(pointAt(curves, 0.25), QPointF(10, 10), 2.5));
    }
    if (QObject *svg = path("svg")) {
        CHECK(near(pointAt(svg, 0), QPointF(0, 0)));
        // 30 + 20 + 30 + 20 long: the corner at (30, 0) is 0.3 of the way along.
        CHECK(near(pointAt(svg, 0.3), QPointF(30, 0), 1.0));
        CHECK(svg->property("closed").toBool());
    }
    if (QObject *polyline = path("polyline"))
        CHECK(near(pointAt(polyline, 1), QPointF(20, 0)));
    if (QObject *rect = path("rect")) {
        CHECK(rect->property("closed").toBool());
        CHECK(near(pointAt(rect, 0), QPointF(10, 5)));
    }
    if (QObject *closedPath = path("closedPath"))
        CHECK(closedPath->property("closed").toBool());
}

static void testSvgCommands() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"qml(
import QtQuick 2.15
QtObject {
    property Path smooth: Path { PathSvg { path: "M0,0 C10,-10 20,-10 30,0 S50,10 60,0" } }
    property Path quads: Path { PathSvg { path: "M0 0Q10 10 20 0T40 0" } }
    property Path arcs: Path { PathSvg { path: "M0 0 a10 10 0 0 1 20 0" } }
    property Path packed: Path { PathSvg { path: "M1.5.5l10-.5e1" } }
}
)qml"));
    CHECK(root != nullptr);
    if (!root)
        return;
    const auto path = [&](const char *name) { return root->property(name).value<QObject *>(); };
    if (QObject *smooth = path("smooth"))
        CHECK(near(pointAt(smooth, 1), QPointF(60, 0)));
    if (QObject *quads = path("quads")) {
        CHECK(near(pointAt(quads, 1), QPointF(40, 0)));
        // T reflects the control point of Q: the second curve dips below.
        CHECK(near(pointAt(quads, 0.75), QPointF(30, -5), 1.0));
    }
    if (QObject *arcs = path("arcs"))
        CHECK(near(pointAt(arcs, 0.5), QPointF(10, -10), 0.6));
    if (QObject *packed = path("packed")) {
        CHECK(near(pointAt(packed, 0), QPointF(1.5, 0.5)));
        CHECK(near(pointAt(packed, 1), QPointF(11.5, -4.5)));
    }
}

static void testShapeProperties() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"qml(
import QtQuick 2.15
import QtQuick.Shapes 1.15
Shape {
    width: 100; height: 100
    containsMode: Shape.FillContains
    ShapePath {
        objectName: "triangle"
        fillColor: "red"; strokeColor: "blue"; strokeWidth: 2
        startX: 10; startY: 10
        PathLine { x: 90; y: 10 }
        PathLine { x: 10; y: 90 }
        PathLine { x: 10; y: 10 }
    }
}
)qml"));
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(root->property("status").toInt() == 1); // Shape.Ready
    const QRectF bounds = root->property("boundingRect").toRectF();
    CHECK(near(bounds.left(), 9) && near(bounds.top(), 9) && near(bounds.right(), 91) && near(bounds.bottom(), 91));
    auto *shape = qobject_cast<QQuickItem *>(root.get());
    CHECK(shape && shape->contains(QPointF(20, 20)));
    CHECK(shape && !shape->contains(QPointF(80, 80)));
    QObject *triangle = root->findChild<QObject *>(QStringLiteral("triangle"));
    CHECK(triangle != nullptr);
    if (triangle) {
        CHECK(triangle->property("joinStyle").toInt() == Qt::BevelJoin);
        CHECK(triangle->property("capStyle").toInt() == Qt::SquareCap);
        CHECK(triangle->property("fillRule").toInt() == Qt::OddEvenFill);
        triangle->setProperty("strokeWidth", 10);
        const QRectF wider = root->property("boundingRect").toRectF();
        CHECK(near(wider.left(), 5));
    }
}

static void testShapeRendering() {
    QQuickView view;
    QQuickItem *root = nullptr;
    const QImage image = render(view, R"qml(
import QtQuick 2.15
import QtQuick.Shapes 1.15
Item {
    Shape {
        ShapePath {
            fillColor: "#ff0000"; strokeColor: "transparent"
            PathRectangle { x: 0; y: 0; width: 40; height: 40 }
        }
        ShapePath {
            strokeColor: "transparent"
            fillGradient: LinearGradient {
                x1: 50; y1: 0; x2: 90; y2: 0
                GradientStop { position: 0; color: "#0000ff" }
                GradientStop { position: 1; color: "#00ff00" }
            }
            PathSvg { path: "M 50 0 L 90 0 L 90 40 L 50 40 Z" }
        }
        ShapePath {
            fillColor: "transparent"; strokeColor: "#ff00ff"; strokeWidth: 4; capStyle: ShapePath.FlatCap
            startX: 0; startY: 60
            PathLine { x: 100; y: 60 }
        }
        ShapePath {
            objectName: "dashed"
            fillColor: "transparent"; strokeColor: "#ffff00"; strokeWidth: 4
            strokeStyle: ShapePath.DashLine; dashPattern: [2, 2]; capStyle: ShapePath.FlatCap
            startX: 0; startY: 80
            PathLine { x: 100; y: 80 }
        }
    }
}
)qml",
                                QSize(100, 100), &root);
    CHECK(!image.isNull());
    if (image.isNull())
        return;
    CHECK(colorNear(image.pixelColor(20, 20), QColor(255, 0, 0)));
    CHECK(colorNear(image.pixelColor(51, 20), QColor(0, 0, 255), 30));
    CHECK(colorNear(image.pixelColor(89, 20), QColor(0, 255, 0), 30));
    CHECK(colorNear(image.pixelColor(50, 60), QColor(255, 0, 255)));
    CHECK(!colorNear(image.pixelColor(50, 66), QColor(255, 0, 255)));
    // Dashes of 8 pixels and gaps of 8: yellow, then not.
    CHECK(colorNear(image.pixelColor(4, 80), QColor(255, 255, 0)));
    CHECK(!colorNear(image.pixelColor(12, 80), QColor(255, 255, 0)));
    CHECK(colorNear(image.pixelColor(20, 80), QColor(255, 255, 0)));
}

static void testShapeFillMode() {
    QQuickView view;
    const QImage image = render(view, R"qml(
import QtQuick 2.15
import QtQuick.Shapes 1.15
Shape {
    fillMode: Shape.PreserveAspectFit
    horizontalAlignment: Shape.AlignHCenter
    ShapePath {
        fillColor: "#00ff00"; strokeWidth: -1
        PathRectangle { x: 0; y: 0; width: 10; height: 10 }
    }
}
)qml",
                                QSize(100, 50));
    CHECK(!image.isNull());
    if (image.isNull())
        return;
    // The 10 by 10 square fits the 50 pixels of height, in the middle.
    CHECK(colorNear(image.pixelColor(50, 25), QColor(0, 255, 0)));
    CHECK(colorNear(image.pixelColor(30, 25), QColor(0, 255, 0)));
    CHECK(!colorNear(image.pixelColor(10, 25), QColor(0, 255, 0)));
}

static void testCanvasDrawing() {
    QQuickView view;
    QQuickItem *root = nullptr;
    const QImage image = render(view, R"qml(
import QtQuick 2.15
Canvas {
    property int paints: 0
    onPaint: {
        paints++
        var ctx = getContext("2d")
        ctx.fillStyle = "red"
        ctx.fillRect(0, 0, 40, 40)
        ctx.save()
        ctx.translate(60, 20)
        ctx.fillStyle = "rgba(0, 0, 255, 1)"
        ctx.beginPath()
        ctx.arc(0, 0, 15, 0, 2 * Math.PI)
        ctx.fill()
        ctx.restore()
        var g = ctx.createLinearGradient(0, 0, 100, 0)
        g.addColorStop(0, "#000000")
        g.addColorStop(1, "#ffffff")
        ctx.fillStyle = g
        ctx.fillRect(0, 50, 100, 10)
        ctx.strokeStyle = Qt.rgba(0, 1, 0, 1)
        ctx.lineWidth = 4
        ctx.lineCap = "butt"
        ctx.beginPath()
        ctx.moveTo(0, 80)
        ctx.lineTo(100, 80)
        ctx.stroke()
        ctx.clearRect(10, 10, 5, 5)
    }
}
)qml",
                                QSize(100, 100), &root);
    CHECK(!image.isNull());
    if (image.isNull() || !root)
        return;
    CHECK(root->property("paints").toInt() >= 1);
    CHECK(colorNear(image.pixelColor(30, 30), QColor(255, 0, 0)));
    CHECK(colorNear(image.pixelColor(60, 20), QColor(0, 0, 255)));
    CHECK(!colorNear(image.pixelColor(60, 40), QColor(0, 0, 255)));
    CHECK(image.pixelColor(2, 55).red() < 30);
    CHECK(image.pixelColor(97, 55).red() > 225);
    CHECK(colorNear(image.pixelColor(50, 80), QColor(0, 255, 0)));
    CHECK(!colorNear(image.pixelColor(12, 12), QColor(255, 0, 0)));
}

static void testContext2D() {
    QQuickView view;
    QQuickItem *root = nullptr;
    render(view, R"qml(
import QtQuick 2.15
Canvas {
    property bool inside: false
    property bool outside: true
    property real textWidth: -1
    property var dash: []
    property string url: ""
    property int pixelRed: -1
    property int pixelAlpha: -1
    property int putGreen: -1
    property string compositeAfterRestore: ""
    property real lineWidthAfterBad: -1
    property string fillAfterBad: ""
    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        ctx.beginPath()
        ctx.rect(10, 10, 20, 20)
        inside = ctx.isPointInPath(15, 15)
        outside = ctx.isPointInPath(50, 50)
        ctx.font = "bold 12px sans-serif"
        textWidth = ctx.measureText("Hello").width
        ctx.setLineDash([3, 1])
        dash = ctx.getLineDash()
        ctx.fillStyle = "#ff0000"
        ctx.fillRect(0, 0, 4, 4)
        var data = ctx.getImageData(0, 0, 2, 2)
        pixelRed = data.data[0]
        pixelAlpha = data.data[3]
        var put = ctx.createImageData(2, 2)
        for (var i = 0; i < put.data.length; i += 4) { put.data[i + 1] = 255; put.data[i + 3] = 255 }
        ctx.putImageData(put, 50, 50)
        putGreen = ctx.getImageData(50, 50, 1, 1).data[1]
        ctx.save()
        ctx.globalCompositeOperation = "destination-over"
        ctx.restore()
        compositeAfterRestore = ctx.globalCompositeOperation
        ctx.lineWidth = 3
        ctx.lineWidth = -1
        lineWidthAfterBad = ctx.lineWidth
        ctx.fillStyle = "#00ff00"
        ctx.fillStyle = "not a colour"
        fillAfterBad = ctx.fillStyle
        url = toDataURL()
    }
}
)qml",
           QSize(64, 64), &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(root->property("inside").toBool());
    CHECK(!root->property("outside").toBool());
    CHECK(root->property("textWidth").toDouble() >= 0);
    const QVariantList dash = root->property("dash").toList();
    CHECK(dash.size() == 2 && dash.value(0).toDouble() == 3 && dash.value(1).toDouble() == 1);
    CHECK(root->property("pixelRed").toInt() == 255);
    CHECK(root->property("pixelAlpha").toInt() == 255);
    CHECK(root->property("putGreen").toInt() == 255);
    CHECK(root->property("compositeAfterRestore").toString() == QLatin1String("source-over"));
    CHECK(root->property("lineWidthAfterBad").toDouble() == 3);
    CHECK(root->property("fillAfterBad").toString() == QLatin1String("#00ff00"));
    CHECK(root->property("url").toString().startsWith(QLatin1String("data:image/png;base64,")));
}

static void testCanvasRepaintAndFrames() {
    QQuickView view;
    QQuickItem *root = nullptr;
    render(view, R"qml(
import QtQuick 2.15
Canvas {
    property int paints: 0
    property int frames: 0
    property bool sized: false
    onPaint: paints++
    onAvailableChanged: { if (available) requestAnimationFrame(function(time) { frames++; sized = time > 0 }) }
}
)qml",
           QSize(32, 32), &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(root->property("available").toBool());
    const int before = root->property("paints").toInt();
    CHECK(before >= 1);
    QMetaObject::invokeMethod(root, "requestPaint");
    view.grabWindow();
    CHECK(root->property("paints").toInt() == before + 1);
    wait(100);
    CHECK(root->property("frames").toInt() == 1);
    CHECK(root->property("sized").toBool());
    // A new size paints again.
    root->setWidth(48);
    view.grabWindow();
    CHECK(root->property("paints").toInt() == before + 2);
    CHECK(root->property("canvasSize").toSizeF() == QSizeF(48, 32));
}

static void testCanvasShadowAndClip() {
    QQuickView view;
    const QImage image = render(view, R"qml(
import QtQuick 2.15
Canvas {
    onPaint: {
        var ctx = getContext("2d")
        ctx.save()
        ctx.beginPath()
        ctx.rect(0, 0, 20, 64)
        ctx.clip()
        ctx.fillStyle = "#0000ff"
        ctx.fillRect(0, 0, 64, 20)
        ctx.restore()
        ctx.shadowColor = "#ff0000"
        ctx.shadowOffsetX = 10
        ctx.shadowOffsetY = 0
        ctx.fillStyle = "#00ff00"
        ctx.fillRect(30, 40, 10, 10)
    }
}
)qml",
                                QSize(64, 64));
    CHECK(!image.isNull());
    if (image.isNull())
        return;
    CHECK(colorNear(image.pixelColor(10, 10), QColor(0, 0, 255)));
    CHECK(!colorNear(image.pixelColor(40, 10), QColor(0, 0, 255)));
    CHECK(colorNear(image.pixelColor(35, 45), QColor(0, 255, 0)));
    CHECK(colorNear(image.pixelColor(45, 45), QColor(255, 0, 0)));
}

static void testShapeGradientsAndCurves() {
    QQuickView view;
    const QImage image = render(view, R"qml(
import QtQuick 2.15
import QtQuick.Shapes 1.15
Shape {
    ShapePath {
        strokeWidth: -1
        fillGradient: RadialGradient {
            centerX: 20; centerY: 20; centerRadius: 20; focalX: 20; focalY: 20
            GradientStop { position: 0; color: "#ffffff" }
            GradientStop { position: 1; color: "#000000" }
        }
        PathRectangle { x: 0; y: 0; width: 40; height: 40 }
    }
    ShapePath {
        strokeWidth: -1
        fillGradient: ConicalGradient {
            centerX: 70; centerY: 20; angle: 0
            GradientStop { position: 0; color: "#ff0000" }
            GradientStop { position: 0.5; color: "#0000ff" }
            GradientStop { position: 1; color: "#ff0000" }
        }
        PathRectangle { x: 50; y: 0; width: 40; height: 40 }
    }
    ShapePath {
        objectName: "curve"
        fillColor: "transparent"; strokeColor: "#00ff00"; strokeWidth: 3
        startX: 0; startY: 70
        PathCurve { x: 30; y: 60 }
        PathCurve { x: 60; y: 80 }
        PathCurve { x: 90; y: 70 }
    }
}
)qml",
                                QSize(100, 100));
    CHECK(!image.isNull());
    if (image.isNull())
        return;
    // White in the middle of the radial gradient, dark at its edge.
    CHECK(image.pixelColor(20, 20).red() > 220);
    CHECK(image.pixelColor(20, 1).red() < 60);
    // Blue opposite the start of the conical gradient, red at it.
    CHECK(image.pixelColor(52, 20).blue() > 180);
    CHECK(image.pixelColor(88, 18).red() > 180);
    // The spline passes through its points.
    CHECK(image.pixelColor(30, 60).green() > 150);
    CHECK(image.pixelColor(60, 80).green() > 150);
}

static void testCanvasImages() {
    QQuickView view;
    const QImage image = render(view, R"qml(
import QtQuick 2.15
Item {
    Canvas {
        id: source
        width: 8; height: 8
        onPaint: {
            var ctx = getContext("2d")
            ctx.fillStyle = "#ff0000"; ctx.fillRect(0, 0, 4, 8)
            ctx.fillStyle = "#0000ff"; ctx.fillRect(4, 0, 4, 8)
        }
    }
    Canvas {
        x: 0; y: 10; width: 64; height: 40
        onPaint: {
            var ctx = getContext("2d")
            source.requestPaint()
            ctx.drawImage(source, 0, 0, 16, 16)
            var pattern = ctx.createPattern(source, "repeat")
            ctx.fillStyle = pattern
            ctx.fillRect(32, 0, 32, 8)
            ctx.fillStyle = ctx.createPattern("#00ff00", Qt.SolidPattern)
            ctx.fillRect(0, 30, 8, 8)
        }
    }
}
)qml",
                                QSize(64, 64));
    CHECK(!image.isNull());
    if (image.isNull())
        return;
    CHECK(colorNear(image.pixelColor(3, 15), QColor(255, 0, 0), 40));
    CHECK(colorNear(image.pixelColor(12, 15), QColor(0, 0, 255), 40));
    CHECK(colorNear(image.pixelColor(33, 13), QColor(255, 0, 0), 40));
    CHECK(colorNear(image.pixelColor(38, 13), QColor(0, 0, 255), 40));
    CHECK(colorNear(image.pixelColor(41, 13), QColor(255, 0, 0), 40));
    CHECK(colorNear(image.pixelColor(4, 44), QColor(0, 255, 0)));
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testPathElements();
    testSvgCommands();
    testShapeProperties();
    testShapeRendering();
    testShapeFillMode();
    testShapeGradientsAndCurves();
    testCanvasDrawing();
    testContext2D();
    testCanvasRepaintAndFrames();
    testCanvasShadowAndClip();
    testCanvasImages();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick Shapes and Canvas tests passed\n");
    return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
