// MIT License - see LICENSE
//
// Tests for the smaller QtQuick types on the offscreen platform: RotationAnimation, SmoothedAnimation,
// SpringAnimation, FrameAnimation, FontMetrics, TextMetrics, FontLoader and SystemPalette.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtimer.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpalette.h>
#include <QtQml/QtQml>
#include <QtTest/qsignalspy.h>

#include <algorithm>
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

static std::unique_ptr<QObject> make(QQmlEngine &engine, const QByteArray &qml) {
    QQmlComponent component(&engine);
    component.setData(qml, QUrl(QStringLiteral("file:///small.qml")));
    std::unique_ptr<QObject> o(component.create());
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

static double real(QObject *o, const char *name) { return o ? o->property(name).toDouble() : -1.0; }

static QObject *child(QObject *root, const char *name) {
    return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// Waits until `done` holds, at most `ms` milliseconds, calling `sample` at each turn.
template <typename Done, typename Sample> static void waitFor(int ms, Done done, Sample sample) {
    for (int t = 0; t < ms && !done(); t += 5) {
        wait(5);
        sample();
    }
}

static void testRotationAnimation() {
    QQmlEngine engine;
    auto root = make(engine, R"(
import QtQuick
Item {
    Item { id: box; objectName: "box"; rotation: 0 }
    RotationAnimation { id: shortest; objectName: "shortest"; target: box; property: "rotation"
                        from: 350; to: 10; duration: 200; direction: RotationAnimation.Shortest }
    RotationAnimation { id: ccw; objectName: "ccw"; target: box; property: "rotation"
                        from: 10; to: 350; duration: 200; direction: RotationAnimation.Counterclockwise }
    RotationAnimation { id: numeric; objectName: "numeric"; target: box; property: "rotation"
                        from: 350; to: 10; duration: 200 }
}
)");
    CHECK(root != nullptr);
    QObject *box = child(root.get(), "box");
    QObject *shortest = child(root.get(), "shortest");
    CHECK(shortest && shortest->property("direction").toInt() == 3);

    // The shortest way from 350 to 10 goes through 360, never near 180.
    double farthest = 0;
    QMetaObject::invokeMethod(shortest, "start");
    waitFor(
        2000, [&] { return !shortest->property("running").toBool(); },
        [&] { farthest = std::max(farthest, std::fabs(real(box, "rotation") - 180.0)); });
    CHECK(farthest >= 170.0);
    CHECK(std::fabs(real(box, "rotation") - 10.0) < 0.001);

    // Counterclockwise from 10 to 350 goes down through 0.
    double lowest = 1000;
    QObject *ccw = child(root.get(), "ccw");
    QMetaObject::invokeMethod(ccw, "start");
    waitFor(
        2000, [&] { return !ccw->property("running").toBool(); },
        [&] { lowest = std::min(lowest, real(box, "rotation")); });
    CHECK(lowest < 5.0);
    CHECK(std::fabs(real(box, "rotation") - 350.0) < 0.001);

    // Numerical passes 180.
    bool passed180 = false;
    QObject *numeric = child(root.get(), "numeric");
    QMetaObject::invokeMethod(numeric, "start");
    waitFor(
        2000, [&] { return !numeric->property("running").toBool(); },
        [&] { passed180 = passed180 || std::fabs(real(box, "rotation") - 180.0) < 60.0; });
    CHECK(passed180);

    // In a transition that names no property, only rotation is animated.
    auto states = make(engine, R"(
import QtQuick
Item {
    id: root
    Item { id: box; objectName: "box"; rotation: 0; opacity: 1 }
    states: State { name: "turned"; PropertyChanges { box.rotation: 90; box.opacity: 0.5 } }
    transitions: Transition { RotationAnimation { duration: 300 } }
}
)");
    CHECK(states != nullptr);
    QObject *sbox = child(states.get(), "box");
    states->setProperty("state", QStringLiteral("turned"));
    wait(60);
    CHECK(std::fabs(real(sbox, "opacity") - 0.5) < 0.001);
    CHECK(real(sbox, "rotation") > 0.0 && real(sbox, "rotation") < 90.0);
    wait(600);
    CHECK(std::fabs(real(sbox, "rotation") - 90.0) < 0.001);
}

static void testSmoothedAnimation() {
    QQmlEngine engine;
    auto root = make(engine, R"(
import QtQuick
Item {
    property real goal: 0
    Item { id: box; objectName: "box"; x: goal
           Behavior on x { SmoothedAnimation { objectName: "smooth"; velocity: 400 } } }
}
)");
    CHECK(root != nullptr);
    QObject *box = child(root.get(), "box");
    QObject *smooth = child(root.get(), "smooth");
    CHECK(smooth && real(smooth, "velocity") == 400.0);
    CHECK(smooth && smooth->property("duration").toInt() == -1);
    CHECK(smooth && smooth->property("maximumEasingTime").toDouble() == -1.0);
    root->setProperty("goal", 100);
    wait(80);
    const double partway = real(box, "x");
    CHECK(partway > 0.0 && partway < 100.0);
    // Never faster than 400 units a second: 100 units take at least a quarter of a second.
    double previous = partway;
    bool monotonic = true;
    waitFor(
        3000, [&] { return real(box, "x") == 100.0; },
        [&] {
            const double x = real(box, "x");
            monotonic = monotonic && x >= previous - 1e-9;
            previous = x;
        });
    CHECK(monotonic);
    CHECK(real(box, "x") == 100.0);

    // A new target on the other side: the default Eased mode turns round without a jump.
    root->setProperty("goal", 300);
    wait(60);
    const double going = real(box, "x");
    CHECK(going > 100.0 && going < 300.0);
    root->setProperty("goal", 0);
    wait(10);
    CHECK(std::fabs(real(box, "x") - going) < 40.0);
    waitFor(4000, [&] { return real(box, "x") == 0.0; }, [] {});
    CHECK(real(box, "x") == 0.0);

    // Sync jumps to a target in the other direction.
    smooth->setProperty("reversingMode", 2);
    root->setProperty("goal", 200);
    wait(60);
    root->setProperty("goal", 0);
    wait(30);
    CHECK(real(box, "x") == 0.0);
}

static void testSpringAnimation() {
    QQmlEngine engine;
    auto root = make(engine, R"(
import QtQuick
Item {
    property real bouncyGoal: 0
    property real steadyGoal: 0
    property real dialGoal: 350
    Item { id: bouncy; objectName: "bouncy"; x: bouncyGoal
           Behavior on x { SpringAnimation { objectName: "spring"; spring: 3; damping: 0.2 } } }
    Item { id: steady; objectName: "steady"; x: steadyGoal
           Behavior on x { SpringAnimation { velocity: 200 } } }
    Item { id: dial; objectName: "dial"; rotation: dialGoal
           Behavior on rotation { SpringAnimation { spring: 5; damping: 0.6; modulus: 360 } } }
}
)");
    CHECK(root != nullptr);
    QObject *spring = child(root.get(), "spring");
    CHECK(spring && real(spring, "epsilon") == 0.01 && real(spring, "mass") == 1.0);
    QObject *bouncy = child(root.get(), "bouncy");
    root->setProperty("bouncyGoal", 100);
    double highest = 0;
    waitFor(5000, [&] { return real(bouncy, "x") == 100.0; }, [&] { highest = std::max(highest, real(bouncy, "x")); });
    CHECK(highest > 101.0); // it overshoots
    CHECK(real(bouncy, "x") == 100.0);

    QObject *steady = child(root.get(), "steady");
    root->setProperty("steadyGoal", 100);
    wait(250);
    const double mid = real(steady, "x");
    CHECK(mid > 20.0 && mid < 80.0); // about 50 after a quarter of a second at 200 units a second
    waitFor(3000, [&] { return real(steady, "x") == 100.0; }, [] {});
    CHECK(real(steady, "x") == 100.0);

    // With a modulus of 360, 350 to 10 goes forward through 0 and the value stays in [0, 360).
    QObject *dial = child(root.get(), "dial");
    root->setProperty("dialGoal", 10);
    double low = 1000;
    bool inRange = true;
    waitFor(
        5000, [&] { return real(dial, "rotation") == 10.0; },
        [&] {
            const double r = real(dial, "rotation");
            inRange = inRange && r >= 0.0 && r < 360.0;
            low = std::min(low, r);
        });
    CHECK(inRange);
    CHECK(low < 10.0);
    CHECK(real(dial, "rotation") == 10.0);
}

static void testFrameAnimation() {
    QQmlEngine engine;
    auto root = make(engine, R"(
import QtQuick
Item {
    property int triggers: 0
    FrameAnimation { objectName: "frames"; running: true; onTriggered: triggers++ }
}
)");
    CHECK(root != nullptr);
    QObject *frames = child(root.get(), "frames");
    wait(300);
    const int count = frames->property("currentFrame").toInt();
    CHECK(count >= 3);
    CHECK(root->property("triggers").toInt() == count);
    CHECK(real(frames, "frameTime") > 0.0 && real(frames, "frameTime") < 0.3);
    CHECK(real(frames, "smoothFrameTime") > 0.0);
    CHECK(real(frames, "elapsedTime") > 0.05 && real(frames, "elapsedTime") <= 0.35);

    QMetaObject::invokeMethod(frames, "pause");
    CHECK(frames->property("paused").toBool());
    const int paused = frames->property("currentFrame").toInt();
    wait(100);
    CHECK(frames->property("currentFrame").toInt() == paused);
    QMetaObject::invokeMethod(frames, "resume");
    wait(100);
    CHECK(frames->property("currentFrame").toInt() > paused);

    QMetaObject::invokeMethod(frames, "stop");
    CHECK(!frames->property("running").toBool());
    const int stopped = frames->property("currentFrame").toInt();
    wait(100);
    CHECK(frames->property("currentFrame").toInt() == stopped);
    QMetaObject::invokeMethod(frames, "reset");
    CHECK(frames->property("currentFrame").toInt() == 0);
    CHECK(real(frames, "elapsedTime") == 0.0);
}

static void testMetrics() {
    QQmlEngine engine;
    auto root = make(engine, R"(
import QtQuick
Item {
    FontMetrics { id: fm; objectName: "fm"; font.pixelSize: 20 }
    TextMetrics { id: tm; objectName: "tm"; font.pixelSize: 20; text: "Hello, metrics" }
    property real abcWidth: fm.advanceWidth("abc")
    property string elided: fm.elidedText("a rather long line of text", Qt.ElideRight, 60)
}
)");
    CHECK(root != nullptr);
    QFont font;
    font.setPixelSize(20);
    const QFontMetricsF expected(font);
    QObject *fm = child(root.get(), "fm");
    CHECK(fm && std::fabs(real(fm, "height") - expected.height()) < 0.001);
    CHECK(fm && std::fabs(real(fm, "ascent") - expected.ascent()) < 0.001);
    CHECK(fm && std::fabs(real(fm, "descent") - expected.descent()) < 0.001);
    CHECK(fm && std::fabs(real(fm, "lineSpacing") - expected.lineSpacing()) < 0.001);
    CHECK(fm && real(fm, "maximumCharacterWidth") >= real(fm, "averageCharacterWidth"));
    CHECK(fm && real(fm, "lineWidth") >= 1.0);
    CHECK(fm && real(fm, "underlinePosition") > 0.0);
    CHECK(fm && real(fm, "strikeOutPosition") > 0.0);
    CHECK(std::fabs(real(root.get(), "abcWidth") - expected.horizontalAdvance(QStringLiteral("abc"))) < 0.001);
    const QString elided = root->property("elided").toString();
    CHECK(!elided.isEmpty() && elided != QStringLiteral("a rather long line of text"));
    CHECK(elided == expected.elidedText(QStringLiteral("a rather long line of text"), Qt::ElideRight, 60));

    QObject *tm = child(root.get(), "tm");
    const QString text = QStringLiteral("Hello, metrics");
    CHECK(tm && std::fabs(real(tm, "advanceWidth") - expected.horizontalAdvance(text)) < 0.001);
    CHECK(tm && real(tm, "width") > 0.0 && real(tm, "height") > 0.0);
    CHECK(tm && tm->property("elidedText").toString() == text); // no elide by default
    QSignalSpy metrics(tm, SIGNAL(metricsChanged()));
    tm->setProperty("elide", int(Qt::ElideRight));
    tm->setProperty("elideWidth", 40.0);
    CHECK(metrics.count() == 2);
    CHECK(tm->property("elidedText").toString() == expected.elidedText(text, Qt::ElideRight, 40));
    CHECK(tm->property("elidedText").toString() != text);
}

static void testFontLoader() {
    QQmlEngine engine;
    const QByteArray qml = "import QtQuick\nItem {\n"
                           "    FontLoader { objectName: \"good\"; source: \"file://" NT_TEST_FONT "\" }\n"
                           "    FontLoader { objectName: \"bad\"; source: \"file:///no/such/font.ttf\" }\n"
                           "    FontLoader { objectName: \"none\" }\n"
                           "}\n";
    auto root = make(engine, qml);
    CHECK(root != nullptr);
    QObject *good = child(root.get(), "good");
    // Nt GUI built without FreeType loads no font files, so there even a good file ends in Error.
    const int probe = QFontDatabase::addApplicationFont(QStringLiteral(NT_TEST_FONT));
    if (probe >= 0) {
        QFontDatabase::removeApplicationFont(probe);
        CHECK(good && good->property("status").toInt() == 1); // Ready
        CHECK(good && !good->property("name").toString().isEmpty());
        CHECK(good && good->property("font").value<QFont>().family() == good->property("name").toString());
    } else {
        std::printf("  no font file support in this build: FontLoader's Ready path not checked\n");
        CHECK(good && good->property("status").toInt() == 3); // Error
    }
    QObject *bad = child(root.get(), "bad");
    CHECK(bad && bad->property("status").toInt() == 3); // Error
    CHECK(bad && bad->property("name").toString().isEmpty());
    QObject *none = child(root.get(), "none");
    CHECK(none && none->property("status").toInt() == 0); // Null
}

static void testSystemPalette() {
    QQmlEngine engine;
    auto root = make(engine, R"(
import QtQuick
Item {
    SystemPalette { objectName: "active" }
    SystemPalette { objectName: "disabled"; colorGroup: SystemPalette.Disabled }
}
)");
    CHECK(root != nullptr);
    const QPalette palette = QGuiApplication::palette();
    QObject *active = child(root.get(), "active");
    CHECK(active && active->property("window").value<QColor>() == palette.color(QPalette::Active, QPalette::Window));
    CHECK(active &&
          active->property("highlight").value<QColor>() == palette.color(QPalette::Active, QPalette::Highlight));
    CHECK(active && active->property("accent").value<QColor>() == palette.color(QPalette::Active, QPalette::Accent));
    QObject *disabled = child(root.get(), "disabled");
    CHECK(disabled && disabled->property("text").value<QColor>() == palette.color(QPalette::Disabled, QPalette::Text));
    QSignalSpy changed(active, SIGNAL(paletteChanged()));
    active->setProperty("colorGroup", int(QPalette::Inactive));
    CHECK(changed.count() == 1);
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testRotationAnimation();
    testSmoothedAnimation();
    testSpringAnimation();
    testFrameAnimation();
    testMetrics();
    testFontLoader();
    testSystemPalette();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all small Nt Quick tests passed\n");
    return g_failures ? 1 : 0;
}
