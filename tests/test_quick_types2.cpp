// MIT License - see LICENSE
//
// Tests for more QtQuick types on the offscreen platform: Item.transform with Rotation, Scale and Translate,
// Flipable, BorderImage (the nine parts and the tile modes, drawn and grabbed), AnimatedImage (with a GIF made
// here), Shortcut and PathView (places along the path, PathAttribute and PathPercent, the current index and the
// offset, pathItemCount, dragging, snapping and flicking).
#include <QtCore/qbuffer.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qtestsupport_gui.h>
#include <QtGui/qvectornd.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>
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

static QObject *make(QQmlEngine &engine, const QByteArray &qml) {
    QQmlComponent component(&engine);
    component.setData(qml, QUrl(QStringLiteral("file:///test.qml")));
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

static QVariant prop(const QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static bool near(qreal a, qreal b, qreal tolerance = 0.5) { return std::abs(a - b) <= tolerance; }

static std::unique_ptr<QQuickView> show(QQmlEngine &engine, const QByteArray &qml, QQuickItem **root) {
    auto view = std::make_unique<QQuickView>(&engine, nullptr);
    QQmlComponent component(&engine);
    component.setData(qml, QUrl(QStringLiteral("file:///view.qml")));
    *root = qobject_cast<QQuickItem *>(component.create());
    if (!*root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return view;
    }
    (*root)->setParentItem(view->contentItem());
    (*root)->setParent(view->contentItem());
    view->resize(static_cast<int>((*root)->width()), static_cast<int>((*root)->height()));
    view->show();
    return view;
}

static bool sameColor(QRgb a, QColor b, int tolerance = 40) {
    return std::abs(qRed(a) - b.red()) <= tolerance && std::abs(qGreen(a) - b.green()) <= tolerance &&
           std::abs(qBlue(a) - b.blue()) <= tolerance;
}

// ---- Item.transform ----

static void testTransforms() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
Item {
    width: 200; height: 200
    Item {
        objectName: "moved"
        x: 5; width: 10; height: 10
        transform: [ Translate { x: 10 }, Scale { xScale: 2; yScale: 3 } ]
    }
    Item {
        objectName: "turned"
        width: 10; height: 10
        transform: Rotation { id: turn; objectName: "turn"; angle: 90 }
    }
    Item {
        objectName: "both"
        width: 10; height: 10
        scale: 2; transformOrigin: Item.TopLeft
        transform: Translate { x: 7 }
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *rootItem = qobject_cast<QQuickItem *>(root.get());
    auto *moved = root->findChild<QQuickItem *>(QStringLiteral("moved"));
    auto *turned = root->findChild<QQuickItem *>(QStringLiteral("turned"));
    auto *both = root->findChild<QQuickItem *>(QStringLiteral("both"));
    CHECK(moved && turned && both);
    if (!moved || !turned || !both)
        return;
    // Applied in order: translated by 10, then scaled, then placed at x.
    QPointF p = moved->mapToItem(rootItem, QPointF(1, 1));
    CHECK(near(p.x(), 5 + (1 + 10) * 2, 0.01) && near(p.y(), 3, 0.01));
    QQmlListProperty<QQuickTransform> transforms = moved->transform();
    CHECK(transforms.count(&transforms) == 2);
    // A quarter turn clockwise about the origin.
    p = turned->mapToItem(rootItem, QPointF(1, 0));
    CHECK(near(p.x(), 0, 0.01) && near(p.y(), 1, 0.01));
    // The item's own scale comes before its transforms.
    p = both->mapToItem(rootItem, QPointF(1, 0));
    CHECK(near(p.x(), 9, 0.01));
    // A change of the transform moves the item.
    QObject *turn = root->findChild<QObject *>(QStringLiteral("turn"));
    turn->setProperty("angle", 180);
    p = turned->mapToItem(rootItem, QPointF(1, 0));
    CHECK(near(p.x(), -1, 0.01) && near(p.y(), 0, 0.01));
    // A transform that goes takes its effect with it.
    delete turn;
    p = turned->mapToItem(rootItem, QPointF(1, 0));
    CHECK(near(p.x(), 1, 0.01));
}

// ---- Flipable ----

static void testFlipable() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto view = show(engine, R"(
import QtQuick
Item {
    width: 100; height: 100
    Flipable {
        id: flipable
        objectName: "flipable"
        anchors.fill: parent
        property int sides: 0
        onSideChanged: sides++
        front: Rectangle { objectName: "front"; anchors.fill: parent; color: "red" }
        back: Rectangle {
            objectName: "back"; anchors.fill: parent; color: "blue"
            Rectangle { width: 50; height: 100; color: "lime" }
        }
        transform: Rotation {
            objectName: "rotation"
            origin.x: 50; origin.y: 50
            axis { x: 0; y: 1; z: 0 }
            angle: 0
        }
    }
}
)",
                     &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *flipable = root->findChild<QObject *>(QStringLiteral("flipable"));
    auto *front = root->findChild<QQuickItem *>(QStringLiteral("front"));
    auto *back = root->findChild<QQuickItem *>(QStringLiteral("back"));
    QObject *rotation = root->findChild<QObject *>(QStringLiteral("rotation"));
    CHECK(flipable && front && back && rotation);
    if (!flipable || !front || !back || !rotation)
        return;
    const int frontSide = 0;
    const int backSide = 1;
    CHECK(prop(flipable, "side").toInt() == frontSide);
    CHECK(front->isVisible() && !back->isVisible());
    CHECK(front->parentItem() == flipable && back->parentItem() == flipable);

    QImage image = view->grabWindow();
    CHECK(sameColor(image.pixel(50, 50), Qt::red));

    rotation->setProperty("angle", 89);
    CHECK(prop(flipable, "side").toInt() == frontSide);
    rotation->setProperty("angle", 91);
    CHECK(prop(flipable, "side").toInt() == backSide);
    CHECK(!front->isVisible() && back->isVisible());
    rotation->setProperty("angle", 180);
    CHECK(prop(flipable, "side").toInt() == backSide);
    CHECK(prop(flipable, "sides").toInt() == 1);
    // The back reads the right way round: its green left half is on the left.
    image = view->grabWindow();
    CHECK(sameColor(image.pixel(20, 50), QColor(0, 255, 0)));
    CHECK(sameColor(image.pixel(80, 50), Qt::blue));

    rotation->setProperty("angle", 270);
    CHECK(prop(flipable, "side").toInt() == frontSide);
    CHECK(front->isVisible() && !back->isVisible());
    // A turn about the z axis does not flip it.
    rotation->setProperty("axis", QVariant::fromValue(QVector3D(0, 0, 1)));
    rotation->setProperty("angle", 180);
    CHECK(prop(flipable, "side").toInt() == frontSide);
}

// ---- BorderImage ----

static qreal real(const QObject *o, const char *name) { return prop(o, name).toReal(); }

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

template <typename Done> static bool waitUntil(Done done, int timeoutMs = 3000) {
    for (int waited = 0; !done() && waited < timeoutMs; waited += 10)
        wait(10);
    return done();
}

static QString dataUrl(const QByteArray &bytes, const char *type) {
    return QStringLiteral("data:%1;base64,%2").arg(QLatin1String(type), QString::fromLatin1(bytes.toBase64()));
}

// A 30 by 30 image cut by borders of 10: a colour for each corner, edge and the middle; the top edge is yellow on
// its left half and cyan on its right half.
static QImage ninePatchImage() {
    QImage image(30, 30, QImage::Format_ARGB32);
    const QColor colors[3][3] = {{Qt::red, Qt::yellow, Qt::green},
                                 {Qt::magenta, Qt::white, Qt::darkCyan},
                                 {Qt::darkRed, Qt::darkBlue, Qt::black}};
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 30; ++x)
            image.setPixelColor(x, y, colors[y / 10][x / 10]);
    for (int y = 0; y < 10; ++y)
        for (int x = 15; x < 20; ++x)
            image.setPixelColor(x, y, Qt::cyan);
    return image;
}

static void testBorderImage() {
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    CHECK(ninePatchImage().save(&buffer, "PNG"));
    const QString url = dataUrl(png, "image/png");

    QQmlEngine engine;
    QQuickItem *root = nullptr;
    const QByteArray qml = QStringLiteral(R"(
import QtQuick
Item {
    width: 85; height: 60
    BorderImage {
        objectName: "image"
        width: 85; height: 60
        smooth: false
        source: "%1"
        border { left: 10; top: 10; right: 10; bottom: 10 }
    }
}
)")
                               .arg(url)
                               .toUtf8();
    auto view = show(engine, qml, &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *image = root->findChild<QObject *>(QStringLiteral("image"));
    CHECK(image != nullptr);
    if (!image)
        return;
    CHECK(prop(image, "status").toInt() == 1); // Ready
    CHECK(near(real(image, "progress"), 1.0, 0.001));
    CHECK(prop(image, "sourceSize").toSize() == QSize(30, 30));
    QObject *border = prop(image, "border").value<QObject *>();
    CHECK(border && prop(border, "left").toInt() == 10 && prop(border, "bottom").toInt() == 10);
    CHECK(near(real(image, "implicitWidth"), 30));

    QImage shot = view->grabWindow();
    // The corners at their size.
    CHECK(sameColor(shot.pixel(4, 4), Qt::red));
    CHECK(sameColor(shot.pixel(80, 4), Qt::green));
    CHECK(sameColor(shot.pixel(4, 55), Qt::darkRed));
    CHECK(sameColor(shot.pixel(80, 55), Qt::black));
    // The edges and the middle fill the rest.
    CHECK(sameColor(shot.pixel(4, 30), Qt::magenta));
    CHECK(sameColor(shot.pixel(80, 30), Qt::darkCyan));
    CHECK(sameColor(shot.pixel(42, 55), Qt::darkBlue));
    CHECK(sameColor(shot.pixel(42, 30), Qt::white));
    // Stretched, the top edge is yellow on the left half of the space between the corners, cyan on the right.
    CHECK(sameColor(shot.pixel(27, 4), Qt::yellow));
    CHECK(sameColor(shot.pixel(60, 4), Qt::cyan));

    // Repeated at its size: yellow and cyan every five pixels from the corner, the last copy cut.
    image->setProperty("horizontalTileMode", 1);
    shot = view->grabWindow();
    CHECK(sameColor(shot.pixel(12, 4), Qt::yellow));
    CHECK(sameColor(shot.pixel(17, 4), Qt::cyan));
    CHECK(sameColor(shot.pixel(27, 4), Qt::cyan));
    CHECK(sameColor(shot.pixel(72, 4), Qt::yellow));
    // Rounded: seven whole copies, a little narrower, so that the last ends in cyan.
    image->setProperty("horizontalTileMode", 2);
    shot = view->grabWindow();
    CHECK(sameColor(shot.pixel(72, 4), Qt::cyan));
    CHECK(sameColor(shot.pixel(12, 4), Qt::yellow));

    // Mirrored, the right corner shows the left one.
    image->setProperty("mirror", true);
    shot = view->grabWindow();
    CHECK(sameColor(shot.pixel(80, 4), Qt::red));

    // A source that cannot be read is an error.
    image->setProperty("source", QUrl(QStringLiteral("file:///no/such/image.png")));
    CHECK(prop(image, "status").toInt() == 3);
}

// ---- AnimatedImage ----

// An animated GIF of 2 by 2 pixels with three frames, red, green and blue, each shown for 30 ms, looping forever.
static QByteArray threeFrameGif() {
    QByteArray gif("GIF89a");
    const auto word = [&gif](int v) {
        gif.append(char(v & 0xff));
        gif.append(char((v >> 8) & 0xff));
    };
    word(2);
    word(2);
    gif.append(char(0x91)); // a global table of 4 colours
    gif.append(char(0));
    gif.append(char(0));
    const unsigned char table[] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0};
    gif.append(reinterpret_cast<const char *>(table), sizeof table);
    const unsigned char loop[] = {0x21, 0xFF, 0x0B, 'N', 'E',  'T',  'S',  'C',  'A', 'P',
                                  'E',  '2',  '.',  '0', 0x03, 0x01, 0x00, 0x00, 0x00};
    gif.append(reinterpret_cast<const char *>(loop), sizeof loop);
    for (int frame = 0; frame < 3; ++frame) {
        const unsigned char control[] = {0x21, 0xF9, 0x04, 0x04, 3, 0, 0, 0};
        gif.append(reinterpret_cast<const char *>(control), sizeof control);
        gif.append(char(0x2C));
        word(0);
        word(0);
        word(2);
        word(2);
        gif.append(char(0));
        // LZW with codes of 3 bits: a clear code before each pixel, so that the table never grows.
        gif.append(char(2));
        const int codes[] = {4, frame, 4, frame, 4, frame, 4, frame, 5};
        QByteArray data;
        quint32 bits = 0;
        int count = 0;
        for (int code : codes) {
            bits |= quint32(code) << count;
            count += 3;
            while (count >= 8) {
                data.append(char(bits & 0xff));
                bits >>= 8;
                count -= 8;
            }
        }
        if (count > 0)
            data.append(char(bits & 0xff));
        gif.append(char(data.size()));
        gif.append(data);
        gif.append(char(0));
    }
    gif.append(char(0x3B));
    return gif;
}

static void testAnimatedImage() {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("frames.gif"));
    {
        QFile file(path);
        CHECK(file.open(QIODevice::WriteOnly));
        file.write(threeFrameGif());
    }
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    const QByteArray qml = QStringLiteral(R"(
import QtQuick
Item {
    width: 20; height: 20
    AnimatedImage {
        objectName: "image"
        anchors.fill: parent
        smooth: false
        source: "%1"
        property int frames: 0
        onFrameChanged: frames++
    }
}
)")
                               .arg(QUrl::fromLocalFile(path).toString())
                               .toUtf8();
    auto view = show(engine, qml, &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *image = root->findChild<QObject *>(QStringLiteral("image"));
    CHECK(image != nullptr);
    if (!image)
        return;
    CHECK(prop(image, "status").toInt() == 1);
    CHECK(prop(image, "frameCount").toInt() == 3);
    CHECK(prop(image, "playing").toBool());
    CHECK(!prop(image, "paused").toBool());
    CHECK(near(real(image, "implicitWidth"), 2));
    // It plays: every frame comes, and loops round.
    CHECK(waitUntil([&] { return prop(image, "currentFrame").toInt() == 1; }));
    CHECK(waitUntil([&] { return prop(image, "currentFrame").toInt() == 2; }));
    CHECK(waitUntil([&] { return prop(image, "currentFrame").toInt() == 0; }));
    CHECK(prop(image, "frames").toInt() >= 3);

    // Paused, it holds its frame, and shows the frame it is set to.
    image->setProperty("paused", true);
    image->setProperty("currentFrame", 2);
    CHECK(prop(image, "currentFrame").toInt() == 2);
    wait(150);
    CHECK(prop(image, "currentFrame").toInt() == 2);
    QImage shot = view->grabWindow();
    CHECK(sameColor(shot.pixel(10, 10), Qt::blue));
    image->setProperty("currentFrame", 1);
    shot = view->grabWindow();
    CHECK(sameColor(shot.pixel(10, 10), Qt::green));
    image->setProperty("paused", false);
    CHECK(waitUntil([&] { return prop(image, "currentFrame").toInt() != 1; }));

    // Stopped, it stays where it is.
    image->setProperty("playing", false);
    const int stoppedAt = prop(image, "currentFrame").toInt();
    wait(150);
    CHECK(prop(image, "currentFrame").toInt() == stoppedAt);
    image->setProperty("speed", 2.0);
    CHECK(near(real(image, "speed"), 2.0, 0.001));
}

// ---- Shortcut ----

static void testShortcut() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto view = show(engine, R"(
import QtQuick
Item {
    width: 50; height: 50
    property int kays: 0
    property int jays: 0
    property int copies: 0
    property int apps: 0
    Shortcut { objectName: "k"; sequence: "Ctrl+K"; onActivated: kays++ }
    Shortcut { objectName: "j"; sequence: "Ctrl+J"; enabled: false; onActivated: jays++ }
    Shortcut { sequence: StandardKey.Copy; onActivated: copies++ }
    Shortcut { sequences: ["F5", "Ctrl+R"]; context: Qt.ApplicationShortcut; onActivated: apps++ }
}
)",
                     &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *k = root->findChild<QObject *>(QStringLiteral("k"));
    QObject *j = root->findChild<QObject *>(QStringLiteral("j"));
    CHECK(k && j);
    if (!k || !j)
        return;
    CHECK(prop(k, "portableText").toString() == QStringLiteral("Ctrl+K"));
    CHECK(!prop(k, "nativeText").toString().isEmpty());
    CHECK(prop(k, "enabled").toBool() && !prop(j, "enabled").toBool());

    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_K, Qt::ControlModifier, QString());
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyRelease, Qt::Key_K, Qt::ControlModifier, QString());
    CHECK(prop(root, "kays").toInt() == 1);
    // A plain K is not the shortcut.
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_K, Qt::NoModifier, QStringLiteral("k"));
    CHECK(prop(root, "kays").toInt() == 1);
    // Disabled, a shortcut does nothing; enabled, it fires.
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_J, Qt::ControlModifier, QString());
    CHECK(prop(root, "jays").toInt() == 0);
    j->setProperty("enabled", true);
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_J, Qt::ControlModifier, QString());
    CHECK(prop(root, "jays").toInt() == 1);
    // A standard key, and a list of sequences.
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier, QString());
    CHECK(prop(root, "copies").toInt() == 1);
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_R, Qt::ControlModifier, QString());
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_F5, Qt::NoModifier, QString());
    CHECK(prop(root, "apps").toInt() == 2);
    // The sequence can change.
    k->setProperty("sequence", QStringLiteral("Ctrl+L"));
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_K, Qt::ControlModifier, QString());
    QTestPrivate::sendKeyEvent(view.get(), QEvent::KeyPress, Qt::Key_L, Qt::ControlModifier, QString());
    CHECK(prop(root, "kays").toInt() == 2);

    // In another window, only the application shortcut is active.
    QQuickView other(&engine, nullptr);
    other.resize(20, 20);
    other.show();
    QTestPrivate::sendKeyEvent(&other, QEvent::KeyPress, Qt::Key_L, Qt::ControlModifier, QString());
    CHECK(prop(root, "kays").toInt() == 2);
    QTestPrivate::sendKeyEvent(&other, QEvent::KeyPress, Qt::Key_F5, Qt::NoModifier, QString());
    CHECK(prop(root, "apps").toInt() == 3);
}

// ---- PathView ----

static QQuickItem *itemAtIndex(QObject *view, int index) {
    QQuickItem *item = nullptr;
    if (view)
        QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, index));
    return item;
}

// The simulated mouse events carry this time, so that the speed of a drag does not depend on the machine.
static quint64 g_eventTime = 1000;

static void advance(quint64 ms) { g_eventTime += ms; }

static void mouse(QWindow *window, QEvent::Type type, QPointF pos) {
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, pos, pos, button, buttons, Qt::NoModifier);
    event.setTimestamp(g_eventTime);
    QCoreApplication::sendEvent(window, &event);
}

// Drags from `from` to `to` in eight steps of `stepMs`, then holds still for `holdMs` before it lifts: a hold of
// more than 100 ms does not flick.
static void drag(QWindow *window, QPointF from, QPointF to, quint64 stepMs, quint64 holdMs) {
    mouse(window, QEvent::MouseButtonPress, from);
    for (int i = 1; i <= 8; ++i) {
        advance(stepMs);
        mouse(window, QEvent::MouseMove, from + (to - from) * (i / 8.0));
    }
    advance(holdMs);
    mouse(window, QEvent::MouseButtonRelease, to);
    advance(stepMs);
}

static const char *const kLineView = R"(
import QtQuick
PathView {
    id: view
    width: 300; height: 100
    model: 5
    highlightMoveDuration: 0
    path: Path {
        startX: 0; startY: 50
        PathAttribute { name: "size"; value: 1 }
        PathLine { x: 300; y: 50 }
        PathAttribute { name: "size"; value: 3 }
    }
    delegate: Rectangle {
        objectName: "d" + index
        width: 10; height: 10
        property real size: PathView.size
        property bool current: PathView.isCurrentItem
        property bool onPath: PathView.onPath
        property Item owner: PathView.view
    }
}
)";

static void testPathViewPlaces() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, kLineView));
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(prop(root.get(), "count").toInt() == 5);
    CHECK(prop(root.get(), "currentIndex").toInt() == 0);
    CHECK(near(real(root.get(), "offset"), 0, 0.001));
    // Five places along the line, a fifth of it apart, each delegate centred on its place.
    for (int i = 0; i < 5; ++i) {
        QQuickItem *d = itemAtIndex(root.get(), i);
        CHECK(d != nullptr);
        if (!d)
            continue;
        CHECK(near(d->x(), i * 60 - 5, 0.01));
        CHECK(near(d->y(), 45, 0.01));
        // The attribute goes from 1 to 3 along the path.
        CHECK(near(real(d, "size"), 1 + 2 * (i / 5.0), 0.01));
        CHECK(prop(d, "onPath").toBool());
        CHECK(prop(d, "owner").value<QQuickItem *>() == root.get());
        CHECK(prop(d, "current").toBool() == (i == 0));
    }
    CHECK(prop(root.get(), "currentItem").value<QQuickItem *>() == itemAtIndex(root.get(), 0));

    // A new current index moves its item to the highlight, at the start of the path.
    root->setProperty("currentIndex", 2);
    CHECK(near(real(root.get(), "offset"), 3, 0.001));
    CHECK(near(itemAtIndex(root.get(), 2)->x(), -5, 0.01));
    CHECK(near(real(itemAtIndex(root.get(), 2), "size"), 1, 0.01));
    CHECK(prop(itemAtIndex(root.get(), 2), "current").toBool());
    CHECK(!prop(itemAtIndex(root.get(), 0), "current").toBool());
    QMetaObject::invokeMethod(root.get(), "incrementCurrentIndex");
    CHECK(prop(root.get(), "currentIndex").toInt() == 3);
    CHECK(near(real(root.get(), "offset"), 2, 0.001));
    QMetaObject::invokeMethod(root.get(), "decrementCurrentIndex");
    QMetaObject::invokeMethod(root.get(), "decrementCurrentIndex");
    CHECK(prop(root.get(), "currentIndex").toInt() == 1);
    CHECK(near(real(root.get(), "offset"), 4, 0.001));
    // Decrementing past the first goes round to the last.
    QMetaObject::invokeMethod(root.get(), "decrementCurrentIndex");
    QMetaObject::invokeMethod(root.get(), "decrementCurrentIndex");
    CHECK(prop(root.get(), "currentIndex").toInt() == 4);

    // The offset moves the items; strictly in range, the item at the highlight becomes current.
    root->setProperty("offset", 1.0);
    CHECK(prop(root.get(), "currentIndex").toInt() == 4);
    CHECK(near(itemAtIndex(root.get(), 0)->x(), 60 - 5, 0.01));
    root->setProperty("offset", 2.2);
    CHECK(prop(root.get(), "currentIndex").toInt() == 3);

    // With the highlight in the middle, the current item is there.
    root->setProperty("preferredHighlightBegin", 0.5);
    root->setProperty("preferredHighlightEnd", 0.5);
    root->setProperty("currentIndex", 1);
    CHECK(near(itemAtIndex(root.get(), 1)->x(), 150 - 5, 0.01));
    CHECK(near(real(itemAtIndex(root.get(), 1), "size"), 2, 0.01));

    // indexAt() and itemAt() find the delegate under a point.
    int index = -2;
    QMetaObject::invokeMethod(root.get(), "indexAt", Q_RETURN_ARG(int, index), Q_ARG(qreal, 150), Q_ARG(qreal, 50));
    CHECK(index == 1);
    QQuickItem *found = nullptr;
    QMetaObject::invokeMethod(root.get(), "itemAt", Q_RETURN_ARG(QQuickItem *, found), Q_ARG(qreal, 150),
                              Q_ARG(qreal, 50));
    CHECK(found == itemAtIndex(root.get(), 1));
    QMetaObject::invokeMethod(root.get(), "indexAt", Q_RETURN_ARG(int, index), Q_ARG(qreal, 150), Q_ARG(qreal, 90));
    CHECK(index == -1);

    // positionViewAtIndex() puts an item at the start, in the middle or at the highlight.
    QMetaObject::invokeMethod(root.get(), "positionViewAtIndex", Q_ARG(int, 3), Q_ARG(int, 0));
    CHECK(near(itemAtIndex(root.get(), 3)->x(), -5, 0.01));
    QMetaObject::invokeMethod(root.get(), "positionViewAtIndex", Q_ARG(int, 3), Q_ARG(int, 1));
    CHECK(near(itemAtIndex(root.get(), 3)->x(), 150 - 5, 0.01));
}

static void testPathViewItemCountAndPercent() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
PathView {
    width: 300; height: 100
    model: ListModel {
        objectName: "fruit"
        ListElement { name: "apple" }
        ListElement { name: "banana" }
        ListElement { name: "cherry" }
        ListElement { name: "date" }
    }
    highlightMoveDuration: 0
    path: Path {
        startX: 0; startY: 50
        PathLine { x: 100; y: 50 }
        PathPercent { value: 0.5 }
        PathLine { x: 300; y: 50 }
    }
    delegate: Item {
        width: 10; height: 10
        property string label: name
        property bool onPath: PathView.onPath
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    // Half the items on the first third of the path, the other half on the rest.
    CHECK(near(itemAtIndex(root.get(), 0)->x() + 5, 0, 0.01));
    CHECK(near(itemAtIndex(root.get(), 1)->x() + 5, 50, 0.01));
    CHECK(near(itemAtIndex(root.get(), 2)->x() + 5, 100, 0.01));
    CHECK(near(itemAtIndex(root.get(), 3)->x() + 5, 200, 0.01));
    CHECK(prop(itemAtIndex(root.get(), 1), "label").toString() == QStringLiteral("banana"));

    // Only pathItemCount places: the others have no delegate.
    root->setProperty("pathItemCount", 2);
    CHECK(itemAtIndex(root.get(), 0) && itemAtIndex(root.get(), 1));
    CHECK(!itemAtIndex(root.get(), 2) && !itemAtIndex(root.get(), 3));
    CHECK(near(itemAtIndex(root.get(), 1)->x() + 5, 100, 0.01));
    // Cached items are made, off the path.
    root->setProperty("cacheItemCount", 1);
    QQuickItem *cached = itemAtIndex(root.get(), 2);
    CHECK(cached && !cached->isVisible() && !prop(cached, "onPath").toBool());
    root->setProperty("cacheItemCount", 0);
    const QMetaObject *mo = root->metaObject();
    mo->property(mo->indexOfProperty("pathItemCount")).reset(root.get());
    CHECK(prop(root.get(), "pathItemCount").toInt() == -1);
    CHECK(itemAtIndex(root.get(), 3) != nullptr);

    // Model changes.
    QObject *fruit = root->findChild<QObject *>(QStringLiteral("fruit"));
    QVariantMap row;
    row.insert(QStringLiteral("name"), QStringLiteral("elder"));
    QMetaObject::invokeMethod(fruit, "append", Q_ARG(QVariant, QVariant(row)));
    CHECK(prop(root.get(), "count").toInt() == 5);
    CHECK(itemAtIndex(root.get(), 4) && prop(itemAtIndex(root.get(), 4), "label").toString() == "elder");
    root->setProperty("currentIndex", 2);
    QMetaObject::invokeMethod(fruit, "remove", Q_ARG(int, 0), Q_ARG(int, 1));
    CHECK(prop(root.get(), "count").toInt() == 4);
    CHECK(prop(root.get(), "currentIndex").toInt() == 1);
    CHECK(prop(prop(root.get(), "currentItem").value<QQuickItem *>(), "label").toString() == "cherry");
}

static const char *const kDragView = R"(
import QtQuick
Item {
    width: 400; height: 100
    PathView {
        id: view
        objectName: "view"
        anchors.fill: parent
        model: 8
        highlightMoveDuration: 50
        maximumFlickVelocity: 600
        property int dragStarts: 0
        property int dragEnds: 0
        property int flickStarts: 0
        property int flickEnds: 0
        property int moveStarts: 0
        property int moveEnds: 0
        onDragStarted: dragStarts++
        onDragEnded: dragEnds++
        onFlickStarted: flickStarts++
        onFlickEnded: flickEnds++
        onMovementStarted: moveStarts++
        onMovementEnded: moveEnds++
        path: Path {
            startX: 0; startY: 50
            PathLine { x: 400; y: 50 }
        }
        highlight: Rectangle { objectName: "highlight"; width: 30; height: 30; color: "yellow" }
        delegate: Rectangle {
            width: 40; height: 40; color: "steelblue"
            MouseArea { anchors.fill: parent }
        }
    }
}
)";

static void testPathViewDrag() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto view = show(engine, kDragView, &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *pathView = root->findChild<QObject *>(QStringLiteral("view"));
    CHECK(pathView != nullptr);
    if (!pathView)
        return;
    QQuickItem *highlight = prop(pathView, "highlightItem").value<QQuickItem *>();
    CHECK(highlight && highlight->isVisible());
    CHECK(highlight && near(highlight->x() + 15, 0, 0.01));

    // A slow drag of two places (50 pixels each), on a delegate's MouseArea, moves the items and snaps; strictly in
    // range, the item now at the highlight is current.
    drag(view.get(), QPointF(52, 50), QPointF(152, 50), 30, 200);
    CHECK(prop(pathView, "dragStarts").toInt() == 1);
    CHECK(prop(pathView, "dragEnds").toInt() == 1);
    CHECK(prop(pathView, "flickStarts").toInt() == 0);
    CHECK(waitUntil([&] { return !prop(pathView, "moving").toBool(); }));
    CHECK(near(real(pathView, "offset"), 2, 0.001));
    CHECK(prop(pathView, "currentIndex").toInt() == 6);
    CHECK(prop(pathView, "moveStarts").toInt() == 1);
    CHECK(prop(pathView, "moveEnds").toInt() == 1);
    // A drag of a little less than one and a half places snaps to the nearest place.
    drag(view.get(), QPointF(52, 50), QPointF(-18, 50), 30, 200);
    CHECK(waitUntil([&] { return !prop(pathView, "moving").toBool(); }));
    CHECK(near(real(pathView, "offset"), 1, 0.001));
    CHECK(prop(pathView, "currentIndex").toInt() == 7);

    // A fast drag that lifts while it moves flicks on, further than the drag.
    drag(view.get(), QPointF(52, 50), QPointF(132, 50), 8, 0);
    CHECK(prop(pathView, "flickStarts").toInt() == 1);
    CHECK(prop(pathView, "flicking").toBool());
    CHECK(waitUntil([&] { return !prop(pathView, "moving").toBool(); }));
    CHECK(prop(pathView, "flickEnds").toInt() == 1);
    const qreal offset = real(pathView, "offset");
    CHECK(near(offset, std::round(offset), 0.001));
    // A place and a half from the drag itself, and more from the flick: at 600 pixels a second, slowing by 1000
    // pixels a second each second, it goes on for 180 pixels, about four places.
    const qreal moved = std::fmod(offset - 1 + 8, 8.0);
    CHECK(moved > 3.5 && moved < 6.5);

    // Not interactive, it does not move.
    pathView->setProperty("interactive", false);
    const qreal before = real(pathView, "offset");
    drag(view.get(), QPointF(52, 50), QPointF(152, 50), 30, 200);
    CHECK(near(real(pathView, "offset"), before, 0.001));
    pathView->setProperty("interactive", true);

    // Away from the items and the path, a press does not drag; within dragMargin of the path, it does.
    drag(view.get(), QPointF(25, 5), QPointF(125, 5), 30, 200);
    CHECK(near(real(pathView, "offset"), before, 0.001));
    pathView->setProperty("dragMargin", 50);
    drag(view.get(), QPointF(25, 5), QPointF(125, 5), 30, 200);
    CHECK(waitUntil([&] { return !prop(pathView, "moving").toBool(); }));
    CHECK(near(std::fmod(real(pathView, "offset") - before + 8, 8.0), 2, 0.001));

    // An animated change of the current index.
    pathView->setProperty("highlightMoveDuration", 100);
    const int target = (prop(pathView, "currentIndex").toInt() + 3) % 8;
    pathView->setProperty("currentIndex", target);
    CHECK(prop(pathView, "currentIndex").toInt() == target);
    CHECK(waitUntil([&] { return near(real(pathView, "offset"), std::fmod(8.0 - target, 8.0), 0.001); }));
    CHECK(prop(pathView, "currentIndex").toInt() == target);
}

static void testPathViewSnapOneItem() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto view = show(engine, R"(
import QtQuick
Item {
    width: 400; height: 100
    PathView {
        objectName: "view"
        anchors.fill: parent
        model: 8
        highlightRangeMode: PathView.NoHighlightRange
        snapMode: PathView.SnapOneItem
        highlightMoveDuration: 30
        path: Path { startX: 0; startY: 50; PathLine { x: 400; y: 50 } }
        delegate: Rectangle { width: 40; height: 40 }
    }
}
)",
                     &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *pathView = root->findChild<QObject *>(QStringLiteral("view"));
    // However fast the flick, the items move one place; the current index stays.
    drag(view.get(), QPointF(52, 50), QPointF(132, 50), 8, 0);
    CHECK(waitUntil([&] { return !prop(pathView, "moving").toBool(); }));
    CHECK(near(real(pathView, "offset"), 1, 0.001));
    CHECK(prop(pathView, "currentIndex").toInt() == 0);
    // Without a highlight range a new current index does not move the items.
    pathView->setProperty("currentIndex", 3);
    CHECK(near(real(pathView, "offset"), 1, 0.001));
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testTransforms();
    testFlipable();
    testBorderImage();
    testAnimatedImage();
    testShortcut();
    testPathViewPlaces();
    testPathViewItemCountAndPercent();
    testPathViewDrag();
    testPathViewSnapOneItem();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick types2 tests passed\n");
    return g_failures ? 1 : 0;
}
