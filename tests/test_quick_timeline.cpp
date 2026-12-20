// MIT License - see LICENSE
//
// Tests for QtQuick.Timeline on the offscreen platform: keyframes of numbers, colors and sizes, easing, the
// value before the first keyframe, enabling and disabling, and TimelineAnimation with and without ping-pong.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtimer.h>
#include <QtGui/qcolor.h>
#include <QtGui/qguiapplication.h>
#include <QtQml/QtQml>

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

static bool near(double a, double b) { return std::fabs(a - b) < 0.01; }

static double real(QObject *o, const char *name) { return o ? o->property(name).toDouble() : -1.0; }

static QObject *child(QObject *root, const char *name) {
    return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static std::unique_ptr<QObject> load(QQmlEngine &engine, const char *name, const char *source) {
    QQmlComponent component(&engine);
    component.setData(QByteArray(source), QUrl(QStringLiteral("file:///") + QLatin1String(name)));
    std::unique_ptr<QObject> root(component.create());
    if (!root) {
        for (const QQmlError &e : component.errors())
            std::printf("  %s\n", e.toString().toUtf8().constData());
    }
    return root;
}

static void testKeyframes() {
    QQmlEngine engine;
    auto root = load(engine, "keyframes.qml", R"(
import QtQuick
import QtQuick.Timeline

Item {
    id: root
    property real size: 10
    property alias frame: timeline.currentFrame
    property alias on: timeline.enabled

    Rectangle { id: box; objectName: "box"; color: "black" }
    Image { id: picture; objectName: "picture"; sourceSize: Qt.size(0, 0) }

    Timeline {
        id: timeline
        objectName: "timeline"
        startFrame: 0
        endFrame: 100
        enabled: true
        currentFrame: 0

        KeyframeGroup {
            target: root
            property: "size"
            Keyframe { frame: 50; value: 110 }
            Keyframe { frame: 100; value: 10; easing.type: Easing.InQuad }
        }
        KeyframeGroup {
            target: box
            property: "color"
            Keyframe { frame: 0; value: "black" }
            Keyframe { frame: 100; value: "white" }
        }
        KeyframeGroup {
            target: picture
            property: "sourceSize"
            Keyframe { frame: 100; value: Qt.size(100, 200) }
        }
    }
}
)");
    CHECK(root);
    if (!root)
        return;
    CHECK(near(real(root.get(), "size"), 10));
    root->setProperty("frame", 25);
    // Before the first keyframe: from the property's own value at the start frame.
    CHECK(near(real(root.get(), "size"), 60));
    root->setProperty("frame", 50);
    CHECK(near(real(root.get(), "size"), 110));
    root->setProperty("frame", 75);
    // InQuad on the segment that ends at frame 100: 110 + (10 - 110) * 0.25.
    CHECK(near(real(root.get(), "size"), 85));
    QObject *box = child(root.get(), "box");
    QObject *picture = child(root.get(), "picture");
    CHECK(box && picture);
    if (!box || !picture)
        return;
    const QColor tint = box->property("color").value<QColor>();
    CHECK(std::abs(tint.red() - 191) <= 1 && tint.red() == tint.green());
    const QSize size = picture->property("sourceSize").toSize();
    CHECK(size == QSize(75, 150));
    root->setProperty("frame", 150);
    CHECK(near(real(root.get(), "size"), 10));
    CHECK(box->property("color").value<QColor>() == QColor(Qt::white));

    // Disabling gives the properties back their own values; enabling applies the frame again.
    root->setProperty("frame", 50);
    CHECK(near(real(root.get(), "size"), 110));
    root->setProperty("on", false);
    CHECK(near(real(root.get(), "size"), 10));
    CHECK(box->property("color").value<QColor>() == QColor(Qt::black));
    root->setProperty("frame", 75);
    CHECK(near(real(root.get(), "size"), 10));
    root->setProperty("on", true);
    CHECK(near(real(root.get(), "size"), 85));
}

static void testAnimation() {
    QQmlEngine engine;
    auto root = load(engine, "animation.qml", R"(
import QtQuick
import QtQuick.Timeline 1.0

Item {
    id: root
    property real level: 0
    property int finishedCount: 0

    Timeline {
        id: timeline
        objectName: "timeline"
        startFrame: 0
        endFrame: 1000
        enabled: true
        animations: [
            TimelineAnimation {
                objectName: "forward"
                duration: 100
                running: true
                onFinished: root.finishedCount++
            },
            TimelineAnimation {
                objectName: "bounce"
                duration: 100
                from: 0
                to: 500
                pingPong: true
            }
        ]
        KeyframeGroup {
            target: root
            property: "level"
            Keyframe { frame: 0; value: 0 }
            Keyframe { frame: 1000; value: 100 }
        }
    }
}
)");
    CHECK(root);
    if (!root)
        return;
    QObject *timeline = child(root.get(), "timeline");
    QObject *forward = child(root.get(), "forward");
    QObject *bounce = child(root.get(), "bounce");
    CHECK(timeline && forward && bounce);
    if (!timeline || !forward || !bounce)
        return;
    for (int i = 0; i < 100 && forward->property("running").toBool(); ++i)
        wait(20);
    CHECK(!forward->property("running").toBool());
    CHECK(near(real(timeline, "currentFrame"), 1000));
    CHECK(near(real(root.get(), "level"), 100));
    CHECK(root->property("finishedCount").toInt() == 1);

    // A ping-pong goes to its end frame and comes back.
    double highest = 0;
    QMetaObject::invokeMethod(bounce, "start");
    CHECK(bounce->property("running").toBool());
    for (int i = 0; i < 200 && bounce->property("running").toBool(); ++i) {
        highest = std::max(highest, real(timeline, "currentFrame"));
        wait(5);
    }
    CHECK(!bounce->property("running").toBool());
    CHECK(highest > 250 && highest <= 500.01);
    CHECK(near(real(timeline, "currentFrame"), 0));
    CHECK(near(real(root.get(), "level"), 0));
}

// The example of the documentation: an endless ping-pong of a position and a color.
static void testDocumentedExample() {
    QQmlEngine engine;
    auto root = load(engine, "badge.qml", R"(
import QtQuick
import QtQuick.Timeline

Rectangle {
    id: badge
    width: 80; height: 80; color: "steelblue"

    Timeline {
        startFrame: 0; endFrame: 1000; enabled: true
        animations: TimelineAnimation { duration: 1500; running: true; loops: Animation.Infinite; pingPong: true }
        KeyframeGroup {
            target: badge; property: "x"
            Keyframe { frame: 500; value: 200; easing.type: Easing.OutQuad }
            Keyframe { frame: 1000; value: 0 }
        }
        KeyframeGroup {
            target: badge; property: "color"
            Keyframe { frame: 1000; value: "orange" }
        }
    }
}
)");
    CHECK(root);
    if (!root)
        return;
    double highest = 0;
    for (int i = 0; i < 40; ++i) {
        wait(10);
        highest = std::max(highest, real(root.get(), "x"));
    }
    CHECK(highest > 50 && highest <= 200.01);
    CHECK(root->property("color").value<QColor>() != QColor(QStringLiteral("steelblue")));
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    testKeyframes();
    testAnimation();
    testDocumentedExample();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("all Nt Quick Timeline tests passed\n");
    return EXIT_SUCCESS;
}
