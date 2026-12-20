// MIT License - see LICENSE
//
// Tests for QtQuick.Particles and the sprites of QtQuick on the offscreen platform. The frame clocks run by hand,
// so that each test moves the simulation on by exact steps; the particles are read from the system, and what the
// painters draw from the pixels of the window.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qtemporarydir.h>
#include <QtGui/qcolor.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>

#include "qquickparticles_p.h"
#include "qquicksprite_p.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using QtQuickPrivate::FrameClock;
using QtQuickPrivate::ParticleData;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool near(double a, double b, double tolerance) { return std::abs(a - b) <= tolerance; }

static bool colorNear(const QColor &c, int r, int g, int b, int tolerance = 8) {
    return near(c.red(), r, tolerance) && near(c.green(), g, tolerance) && near(c.blue(), b, tolerance);
}

static QString g_dir;

// A view of 120 x 120 on a black background with the scene `body` in it.
struct Scene {
    QQuickView view;
    QQuickItem *root = nullptr;

    explicit Scene(const char *body, const char *background = "black") {
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(120, 120);
        QQmlComponent component(view.engine());
        const QByteArray source = QByteArray("import QtQuick\nimport QtQuick.Particles\nRectangle {\n"
                                             "width: 120; height: 120; color: \"") +
                                  background + "\"\n" + body + "\n}\n";
        component.setData(source, QUrl::fromLocalFile(g_dir + QStringLiteral("/scene.qml")));
        root = qobject_cast<QQuickItem *>(component.create());
        if (!root) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return;
        }
        root->setParentItem(view.contentItem());
        root->setSize(QSizeF(120, 120));
        view.show();
        FrameClock::advanceForTesting(0);
    }
    ~Scene() { delete root; }

    template <typename T = QObject> T *find(const char *name) const {
        return root ? root->findChild<T *>(QString::fromLatin1(name)) : nullptr;
    }
    QQuickParticleSystem *system(const char *name = "sys") const { return find<QQuickParticleSystem>(name); }
    QImage grab() { return view.grabWindow(); }
};

static void advance(int msecs) {
    // In frames of 16 ms, as a display would.
    while (msecs > 0) {
        const int step = std::min(msecs, 16);
        FrameClock::advanceForTesting(step);
        msecs -= step;
    }
}

static qsizetype alive(QQuickParticleSystem *system) { return system ? system->aliveCount() : -1; }

static const ParticleData *first(QQuickParticleSystem *system) {
    if (!system)
        return nullptr;
    for (const ParticleData &p : system->particles()) {
        if (!p.dead)
            return &p;
    }
    return nullptr;
}

static void testEmission() {
    Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        Emitter { objectName: "em"; anchors.fill: parent; emitRate: 100; lifeSpan: 1000 }
        Emitter { objectName: "burst"; emitRate: 0; lifeSpan: 300; enabled: false; width: 10; height: 10 }
    }
)");
    QQuickParticleSystem *system = scene.system();
    auto *em = scene.find<QQuickParticleEmitter>("em");
    auto *burst = scene.find<QQuickParticleEmitter>("burst");
    CHECK(system && em && burst);
    if (!system || !em || !burst)
        return;
    CHECK(em->system() == system);
    CHECK(system->isRunning());
    // The first frame emits the first particle.
    CHECK(alive(system) == 1);
    CHECK(!system->isEmpty());
    advance(500);
    // One at once, then one every 10 ms.
    CHECK(near(double(alive(system)), 51, 2));
    CHECK(!system->isEmpty());
    advance(1000);
    CHECK(near(double(alive(system)), 100, 3));
    // Every particle lies inside the emitter, and lives a second.
    for (const ParticleData &p : system->particles()) {
        CHECK(p.posX(system->time()) >= 0 && p.posX(system->time()) <= 120);
        CHECK(near(p.lifeSpan, 1.0, 1e-9));
        CHECK(near(double(p.startSize), 16, 1e-6) && near(double(p.endSize), 16, 1e-6));
    }

    em->setMaxParticleCount(20);
    advance(1100);
    CHECK(alive(system) == 20);
    em->setEnabled(false);
    advance(1100);
    CHECK(alive(system) == 0);
    CHECK(system->isEmpty());

    // A burst comes out on the next frame, a pulse emits at the rate for its time.
    burst->burst(10);
    advance(16);
    CHECK(alive(system) == 10);
    QMetaObject::invokeMethod(burst, "burst", Q_ARG(int, 5), Q_ARG(qreal, 2), Q_ARG(qreal, 3));
    advance(16);
    CHECK(alive(system) == 15);
    bool atPoint = false;
    for (const ParticleData &p : system->particles())
        atPoint = atPoint || (near(p.x, 2, 1e-9) && near(p.y, 3, 1e-9));
    CHECK(atPoint);
    advance(400);
    CHECK(alive(system) == 0);
    burst->setParticlesPerSecond(100);
    burst->pulse(200);
    advance(320);
    CHECK(near(double(alive(system)), 20, 2));
    advance(400);
    CHECK(alive(system) == 0);

    // A pause stops time; running false and true start over.
    em->setEnabled(true);
    advance(100);
    const qsizetype before = alive(system);
    const double time = system->time();
    system->setPaused(true);
    advance(500);
    CHECK(alive(system) == before);
    CHECK(system->time() == time);
    system->setPaused(false);
    advance(100);
    CHECK(alive(system) > before);
    system->setRunning(false);
    system->setRunning(true);
    advance(0);
    CHECK(alive(system) <= 1);
}

static void testStartTimeAndSizes() {
    Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        Emitter { x: 10; y: 10; width: 1; height: 1; emitRate: 10; lifeSpan: 2000; startTime: 1000
                  size: 10; endSize: 30; sizeVariation: 4; lifeSpanVariation: 500
                  velocity: PointDirection { x: 50 } }
    }
)");
    QQuickParticleSystem *system = scene.system();
    CHECK(system);
    if (!system)
        return;
    advance(16);
    // Ten particles from the second before the start, already on their way.
    CHECK(near(double(alive(system)), 11, 1));
    double furthest = 0;
    for (const ParticleData &p : system->particles()) {
        furthest = std::max(furthest, p.posX(system->time()));
        CHECK(p.startSize >= 6 && p.startSize <= 14);
        CHECK(near(double(p.endSize - p.startSize), 20, 1e-4));
        CHECK(p.lifeSpan >= 1.5 && p.lifeSpan <= 2.5);
    }
    CHECK(furthest > 55);
}

static void testMotion() {
    Scene scene(R"(
    ParticleSystem { objectName: "free"; anchors.fill: parent
        Emitter { objectName: "e1"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000
                  velocity: PointDirection { x: 100 } acceleration: PointDirection { y: 20 } }
    }
    ParticleSystem { objectName: "grav"; anchors.fill: parent
        Emitter { objectName: "e2"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000 }
        Gravity { anchors.fill: parent; magnitude: 100; angle: 90 }
    }
    ParticleSystem { objectName: "fric"; width: 1000; height: 120
        Emitter { objectName: "e3"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000
                  velocity: PointDirection { x: 200 } }
        Friction { anchors.fill: parent; factor: 1 }
    }
    ParticleSystem { objectName: "attr"; width: 1000; height: 1000
        Emitter { objectName: "e4"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000 }
        Attractor { anchors.fill: parent; pointX: 410; pointY: 10; strength: 10
                    proportionalToDistance: Attractor.Constant }
    }
    ParticleSystem { objectName: "angle"; anchors.fill: parent
        Emitter { objectName: "e5"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000
                  velocity: AngleDirection { angle: 90; magnitude: 40 } }
        Emitter { objectName: "e6"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000; group: "t"
                  velocity: TargetDirection { targetX: 50; targetY: 10; magnitude: 2; proportionalMagnitude: true } }
    }
)");
    const char *emitters[] = {"e1", "e2", "e3", "e4", "e5", "e6"};
    for (const char *name : emitters) {
        auto *emitter = scene.find<QQuickParticleEmitter>(name);
        CHECK(emitter);
        if (emitter)
            emitter->burst(1, 0, 0);
    }
    advance(16);
    advance(1000);
    // A parabola from the emitter's corner.
    if (const ParticleData *p = first(scene.system("free"))) {
        const double now = scene.system("free")->time();
        const double age = p->age(now);
        CHECK(near(p->posX(now), 10 + 100 * age, 1e-6));
        CHECK(near(p->posY(now), 10 + 10 * age * age, 1e-6));
        CHECK(near(p->velY(now), 20 * age, 1e-6));
    } else {
        CHECK(false);
    }
    // Gravity adds to the velocity: v = g t, y = g t^2 / 2.
    if (const ParticleData *p = first(scene.system("grav"))) {
        const double now = scene.system("grav")->time();
        const double age = p->age(now);
        CHECK(near(p->velY(now), 100 * age, 2.5));
        CHECK(near(p->posY(now), 10 + 50 * age * age, 3));
        CHECK(near(p->velX(now), 0, 1e-9));
    } else {
        CHECK(false);
    }
    // Friction takes factor * v a second: v = 200 e^-t.
    if (const ParticleData *p = first(scene.system("fric"))) {
        const double now = scene.system("fric")->time();
        CHECK(near(p->velX(now), 200 * std::exp(-p->age(now)), 4));
    } else {
        CHECK(false);
    }
    // A constant attractor of strength 10 adds 10 a second towards its point.
    if (const ParticleData *p = first(scene.system("attr"))) {
        const double now = scene.system("attr")->time();
        CHECK(near(p->velX(now), 10 * p->age(now), 0.3));
        CHECK(near(p->velY(now), 0, 1e-6));
    } else {
        CHECK(false);
    }
    QQuickParticleSystem *angle = scene.system("angle");
    CHECK(angle && angle->particles().size() == 2);
    if (angle && angle->particles().size() == 2) {
        const double now = angle->time();
        const ParticleData &down = angle->particles()[0].group == 0 ? angle->particles()[0] : angle->particles()[1];
        const ParticleData &aimed = angle->particles()[0].group == 0 ? angle->particles()[1] : angle->particles()[0];
        CHECK(near(down.velX(now), 0, 1e-6) && near(down.velY(now), 40, 1e-6));
        // Aimed at (50, 10) in the emitter's coordinates from its corner, twice the distance a second.
        CHECK(near(aimed.velX(now), 100, 1e-6) && near(aimed.velY(now), 20, 1e-6));
    }
}

static void testAttractorModes() {
    Scene scene(R"(
    ParticleSystem { objectName: "lin"; width: 1000; height: 100
        Emitter { objectName: "a"; x: 10; y: 50; width: 1; height: 1; emitRate: 0; lifeSpan: 5000 }
        Attractor { anchors.fill: parent; pointX: 410; pointY: 50; strength: 1; affectedParameter: Attractor.Position }
    }
    ParticleSystem { objectName: "inv"; width: 1000; height: 100
        Emitter { objectName: "b"; x: 10; y: 50; width: 1; height: 1; emitRate: 0; lifeSpan: 5000 }
        Attractor { anchors.fill: parent; pointX: 410; pointY: 50; strength: 400
                    proportionalToDistance: Attractor.InverseLinear; affectedParameter: Attractor.Acceleration }
    }
)");
    scene.find<QQuickParticleEmitter>("a")->burst(1, 0, 0);
    scene.find<QQuickParticleEmitter>("b")->burst(1, 0, 0);
    advance(16);
    advance(500);
    // Linear on position: the distance falls as e^(-strength t).
    if (const ParticleData *p = first(scene.system("lin"))) {
        const double now = scene.system("lin")->time();
        CHECK(near(410 - p->posX(now), 400 * std::exp(-p->age(now)), 6));
    } else {
        CHECK(false);
    }
    // Inverse linear on acceleration: 400 / 400 = 1 a second.
    if (const ParticleData *p = first(scene.system("inv"))) {
        CHECK(near(p->ax, p->age(scene.system("inv")->time()), 0.05));
    } else {
        CHECK(false);
    }
}

static void testScripts() {
    Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        Emitter { objectName: "em"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000
            property int made: 0
            onEmitParticles: function(particles) {
                made += particles.length
                for (var i = 0; i < particles.length; ++i) { particles[i].red = 0.25; particles[i].vy = 30 }
            } }
        Affector { objectName: "aff"; x: 0; y: 0; width: 60; height: 120
            property real seen: 0
            property real lastDt: 0
            onAffectParticles: function(particles, dt) {
                lastDt = dt
                for (var i = 0; i < particles.length; ++i) { particles[i].vx = 50; seen = particles[i].lifeLeft }
            } }
        Affector { objectName: "once"; x: 0; y: 0; width: 120; height: 120; once: true
            property int count: 0
            onAffected: function(x, y) { count++ } }
    }
)");
    auto *em = scene.find<QQuickParticleEmitter>("em");
    QObject *aff = scene.find("aff");
    QObject *once = scene.find("once");
    CHECK(em && aff && once);
    if (!em || !aff || !once)
        return;
    em->burst(3, 0, 0);
    advance(16);
    CHECK(em->property("made").toInt() == 3);
    QQuickParticleSystem *system = scene.system();
    advance(208);
    for (const ParticleData &p : system->particles()) {
        CHECK(near(double(p.red), 0.25, 1e-6));
        CHECK(near(p.velY(system->time()), 30, 1e-6));
        CHECK(near(p.velX(system->time()), 50, 1e-6));
    }
    CHECK(near(aff->property("lastDt").toDouble(), 0.016, 0.005));
    CHECK(near(aff->property("seen").toDouble(), 5 - 0.208, 0.05));
    // Once affects each particle a single time.
    CHECK(once->property("count").toInt() == 3);
    // Out of the first affector's area at 50 px/s from x = 10, the velocity stays.
    advance(1200);
    CHECK(near(first(system)->velX(system->time()), 50, 1e-6));
}

static void testGroups() {
    Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        ParticleGroup { name: "a"; duration: 200; to: { "b": 1 } }
        ParticleGroup { name: "b"
            Gravity { objectName: "bGravity"; anchors.fill: parent; magnitude: 100 }
        }
        Emitter { objectName: "em"; group: "a"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000 }
        Emitter { objectName: "plain"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 5000 }
        GroupGoal { objectName: "goal"; x: 100; y: 0; width: 20; height: 120; goalState: "c"; jump: true }
        Age { objectName: "age"; x: 0; y: 100; width: 120; height: 20; lifeLeft: 0; groups: ["b"] }
        ImageParticle { objectName: "painterB"; groups: ["b"]; anchors.fill: parent }
    }
)");
    QQuickParticleSystem *system = scene.system();
    auto *em = scene.find<QQuickParticleEmitter>("em");
    auto *gravity = scene.find<QQuickParticleAffector>("bGravity");
    CHECK(system && em && gravity);
    if (!system || !em || !gravity)
        return;
    // The affector inside the group affects the group.
    CHECK(gravity->groups() == QStringList{QStringLiteral("b")});
    CHECK(gravity->system() == system);
    em->burst(1, 0, 0);
    advance(16);
    CHECK(system->groupName(first(system)->group) == QLatin1String("a"));
    advance(250);
    CHECK(system->groupName(first(system)->group) == QLatin1String("b"));
    // Now gravity pulls it down, until Age ends it at y = 100.
    CHECK(first(system)->velY(system->time()) > 0);
    advance(2000);
    CHECK(alive(system) == 0);

    // A particle that moves right reaches the goal and jumps to group "c".
    auto *plain = scene.find<QQuickParticleEmitter>("plain");
    auto *direction = new QQuickPointDirection(plain);
    direction->setX(200);
    plain->setVelocity(direction);
    plain->burst(1, 0, 0);
    advance(600);
    CHECK(first(system) && system->groupName(first(system)->group) == QLatin1String("c"));
}

static void testTrails() {
    Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        Emitter { objectName: "em"; group: "head"; x: 10; y: 10; width: 1; height: 1; emitRate: 0; lifeSpan: 3000
                  velocity: PointDirection { x: 50 } }
        TrailEmitter { objectName: "trail"; group: "smoke"; follow: "head"; emitRatePerParticle: 20; lifeSpan: 5000
            property int trailed: 0
            // The second parameter is named followed, as in Qt.
            onEmitFollowParticles: function(particles, followed) { trailed += particles.length } }
    }
)");
    QQuickParticleSystem *system = scene.system();
    auto *em = scene.find<QQuickParticleEmitter>("em");
    QObject *trail = scene.find("trail");
    CHECK(system && em && trail);
    if (!system || !em || !trail)
        return;
    em->burst(2, 0, 0);
    advance(16);
    advance(1000);
    const int smoke = system->groupIndex(QStringLiteral("smoke"));
    qsizetype count = 0;
    bool onPath = true;
    for (const ParticleData &p : system->particles()) {
        if (p.group != smoke)
            continue;
        ++count;
        onPath = onPath && near(p.y, 10, 1e-6) && p.x >= 10 && p.x <= 61;
    }
    // Twenty a second from each of the two.
    CHECK(near(double(count), 40, 2));
    CHECK(onPath);
    CHECK(trail->property("trailed").toInt() == count);
}

static void testShapes() {
    Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        Emitter { group: "ellipse"; x: 0; y: 0; width: 100; height: 50; emitRate: 400; lifeSpan: 300
                  shape: EllipseShape { fill: false } }
        Emitter { group: "line"; x: 0; y: 0; width: 100; height: 50; emitRate: 400; lifeSpan: 300
                  shape: LineShape { mirrored: true } }
        Emitter { group: "mask"; x: 0; y: 0; width: 100; height: 100; emitRate: 400; lifeSpan: 300
                  shape: MaskShape { source: "mask.png" } }
    }
)");
    QQuickParticleSystem *system = scene.system();
    CHECK(system);
    if (!system)
        return;
    advance(200);
    const int ellipse = system->groupIndex(QStringLiteral("ellipse"));
    const int line = system->groupIndex(QStringLiteral("line"));
    const int mask = system->groupIndex(QStringLiteral("mask"));
    int counts[3] = {0, 0, 0};
    for (const ParticleData &p : system->particles()) {
        if (p.group == ellipse) {
            ++counts[0];
            const double dx = (p.x - 50) / 50, dy = (p.y - 25) / 25;
            CHECK(near(dx * dx + dy * dy, 1, 1e-6));
        } else if (p.group == line) {
            ++counts[1];
            // From the bottom left to the top right.
            CHECK(near(p.y, 50 - p.x / 2, 1e-6));
        } else if (p.group == mask) {
            ++counts[2];
            // The mask is opaque only in its left half.
            CHECK(p.x >= 0 && p.x < 50);
        }
    }
    CHECK(counts[0] > 50 && counts[1] > 50 && counts[2] > 50);
}

static void testPainting() {
    // One square particle of 20 px in the middle, red, with no entry effect.
    {
        Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        ImageParticle { anchors.fill: parent; source: "white.png"; color: "red"; entryEffect: ImageParticle.None }
        Emitter { objectName: "em"; x: 60; y: 60; width: 1; height: 1; emitRate: 0; lifeSpan: 100000; size: 20 }
    }
)");
        scene.find<QQuickParticleEmitter>("em")->burst(1, 0, 0);
        advance(32);
        const QImage image = scene.grab();
        CHECK(colorNear(image.pixelColor(60, 60), 255, 0, 0));
        CHECK(colorNear(image.pixelColor(52, 52), 255, 0, 0));
        CHECK(colorNear(image.pixelColor(45, 60), 0, 0, 0));
    }
    // Alpha lets the background through but keeps the colour whole, as Qt draws it.
    {
        Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        ImageParticle { anchors.fill: parent; source: "white.png"; color: Qt.rgba(0.25, 1, 0.5, 1); alpha: 0.5
                        entryEffect: ImageParticle.None }
        Emitter { objectName: "em"; x: 60; y: 60; width: 1; height: 1; emitRate: 0; lifeSpan: 100000; size: 20 }
    }
)",
                    "#808080");
        scene.find<QQuickParticleEmitter>("em")->burst(1, 0, 0);
        advance(32);
        CHECK(colorNear(scene.grab().pixelColor(60, 60), 128, 255, 192));
    }
    // The fade: up over the first tenth of the life, down over the last quarter.
    {
        Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        ImageParticle { objectName: "painter"; anchors.fill: parent; source: "white.png" }
        Emitter { objectName: "em"; x: 60; y: 60; width: 1; height: 1; emitRate: 0; lifeSpan: 1000; size: 20 }
    }
)");
        scene.find<QQuickParticleEmitter>("em")->burst(1, 0, 0);
        advance(16);
        advance(50); // 50 ms old: half way in
        const ParticleData *p = first(scene.system());
        CHECK(p);
        if (p) {
            const double expected = 255 * QtQuickPrivate::entryFactor(p->lifeFraction(scene.system()->time()));
            CHECK(near(expected, 128, 30));
            CHECK(near(scene.grab().pixelColor(60, 60).red(), expected, 6));
        }
        advance(450);
        CHECK(colorNear(scene.grab().pixelColor(60, 60), 255, 255, 255));
        advance(375); // 7/8 of the life: half way out
        p = first(scene.system());
        if (p) {
            const double expected = 255 * QtQuickPrivate::entryFactor(p->lifeFraction(scene.system()->time()));
            CHECK(near(expected, 128, 30));
            CHECK(near(scene.grab().pixelColor(60, 60).red(), expected, 6));
        }
        // Scale grows the particle instead.
        scene.find<QQuickImageParticle>("painter")->setEntryEffect(QQuickImageParticle::Scale);
        advance(16);
        const QImage image = scene.grab();
        CHECK(colorNear(image.pixelColor(60, 60), 255, 255, 255));
        CHECK(colorNear(image.pixelColor(52, 60), 0, 0, 0));
    }
    // A painter draws only its groups: the default group when it lists none.
    {
        Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        ImageParticle { anchors.fill: parent; source: "white.png"; color: "blue"; entryEffect: ImageParticle.None }
        ImageParticle { anchors.fill: parent; source: "white.png"; color: "lime"; groups: ["g"]
                        entryEffect: ImageParticle.None }
        Emitter { objectName: "a"; x: 30; y: 60; width: 1; height: 1; emitRate: 0; lifeSpan: 100000; size: 10 }
        Emitter { objectName: "b"; group: "g"; x: 90; y: 60; width: 1; height: 1; emitRate: 0; lifeSpan: 100000
                  size: 10 }
    }
)");
        scene.find<QQuickParticleEmitter>("a")->burst(1, 0, 0);
        scene.find<QQuickParticleEmitter>("b")->burst(1, 0, 0);
        advance(32);
        const QImage image = scene.grab();
        CHECK(colorNear(image.pixelColor(30, 60), 0, 0, 255));
        CHECK(colorNear(image.pixelColor(90, 60), 0, 255, 0));
    }
    // A sprite sheet of four colours, a frame every 100 ms.
    {
        Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        ImageParticle { anchors.fill: parent; entryEffect: ImageParticle.None
            sprites: Sprite { source: "sheet.png"; frameCount: 4; frameDuration: 100 } }
        Emitter { objectName: "em"; x: 60; y: 60; width: 1; height: 1; emitRate: 0; lifeSpan: 100000; size: 20 }
    }
)");
        scene.find<QQuickParticleEmitter>("em")->burst(1, 0, 0);
        advance(16);
        advance(48); // half way through each frame from here
        CHECK(colorNear(scene.grab().pixelColor(60, 60), 255, 0, 0));
        advance(100);
        CHECK(colorNear(scene.grab().pixelColor(60, 60), 0, 255, 0));
        advance(100);
        CHECK(colorNear(scene.grab().pixelColor(60, 60), 0, 0, 255));
        advance(200);
        CHECK(colorNear(scene.grab().pixelColor(60, 60), 255, 0, 0));
    }
    // The particle resources of Qt are drawn by Nt.
    CHECK(!QtQuickPrivate::loadSharedImage(QUrl(QStringLiteral("qrc:///particleresources/fuzzydot.png"))).isNull());
    CHECK(!QtQuickPrivate::loadSharedImage(QUrl(QStringLiteral("qrc:///particleresources/star.png"))).isNull());
    CHECK(!QtQuickPrivate::loadSharedImage(QUrl(QStringLiteral("qrc:///particleresources/glowdot.png"))).isNull());
}

static void testItemParticle() {
    Scene scene(R"(
    ParticleSystem { objectName: "sys"; anchors.fill: parent
        ItemParticle { objectName: "items"; anchors.fill: parent
            delegate: Rectangle { width: 10; height: 10; color: "yellow" } }
        Emitter { objectName: "em"; x: 60; y: 60; width: 1; height: 1; emitRate: 0; lifeSpan: 500 }
    }
)");
    auto *items = scene.find<QQuickItemParticle>("items");
    auto *em = scene.find<QQuickParticleEmitter>("em");
    CHECK(items && em);
    if (!items || !em)
        return;
    em->burst(3, 0, 0);
    advance(16);
    advance(200);
    CHECK(items->childItems().size() == 3);
    for (QQuickItem *item : items->childItems()) {
        CHECK(near(item->x(), 55, 1e-6) && near(item->y(), 55, 1e-6));
        CHECK(near(item->opacity(), 1, 1e-6));
    }
    CHECK(colorNear(scene.grab().pixelColor(60, 60), 255, 255, 0));
    advance(400);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qsizetype visible = 0;
    for (QQuickItem *item : items->childItems())
        visible += item->isVisible() ? 1 : 0;
    CHECK(visible == 0);

    // A taken item becomes the next particle.
    auto *mine = new QQuickItem;
    mine->setSize(QSizeF(4, 4));
    items->take(mine);
    em->burst(1, 10, 0);
    advance(16);
    CHECK(mine->parentItem() == items);
    CHECK(near(mine->x(), 68, 1e-6) && near(mine->y(), 58, 1e-6));
    items->give(mine);
    advance(16);
    CHECK(alive(scene.system()) == 0);
    CHECK(mine->isVisible());
    delete mine;
}

static void testAnimatedSprite() {
    Scene scene(R"(
    AnimatedSprite { objectName: "sprite"; x: 0; y: 0; width: 40; height: 40; source: "sheet.png"
                     frameCount: 4; frameDuration: 100; interpolate: false; loops: 2
                     property int finishedCount: 0
                     onFinished: finishedCount++ }
    SpriteSequence { objectName: "seq"; x: 60; y: 0; width: 40; height: 40; interpolate: false
        Sprite { name: "red"; source: "sheet.png"; frameCount: 1; frameWidth: 8; frameDuration: 100; to: { "green": 1 } }
        Sprite { name: "green"; source: "sheet.png"; frameX: 8; frameCount: 1; frameWidth: 8; frameDuration: 100
                 to: { "blue": 1 } }
        Sprite { name: "blue"; source: "sheet.png"; frameX: 16; frameCount: 1; frameWidth: 8; frameDuration: 100
                 to: { "blue": 1 } }
    }
)");
    auto *sprite = scene.find<QQuickAnimatedSprite>("sprite");
    auto *sequence = scene.find<QQuickSpriteSequence>("seq");
    CHECK(sprite && sequence);
    if (!sprite || !sequence)
        return;
    CHECK(sprite->implicitWidth() == 8 && sprite->implicitHeight() == 8);
    CHECK(sprite->running());
    CHECK(sprite->currentFrame() == 0);
    CHECK(colorNear(scene.grab().pixelColor(20, 20), 255, 0, 0));
    advance(250);
    CHECK(sprite->currentFrame() == 2);
    CHECK(colorNear(scene.grab().pixelColor(20, 20), 0, 0, 255));
    CHECK(sequence->currentSprite() == QLatin1String("blue"));
    CHECK(colorNear(scene.grab().pixelColor(80, 20), 0, 0, 255));
    sequence->jumpTo(QStringLiteral("red"));
    CHECK(colorNear(scene.grab().pixelColor(80, 20), 255, 0, 0));
    // Two loops of four frames end at the first frame.
    advance(600);
    CHECK(!sprite->running());
    CHECK(sprite->property("finishedCount").toInt() == 1);
    CHECK(sprite->currentFrame() == 0);
    sprite->setFinishBehavior(QQuickAnimatedSprite::FinishAtFinalFrame);
    sprite->restart();
    advance(816);
    CHECK(sprite->currentFrame() == 3);
    // Advancing by hand.
    sprite->setCurrentFrame(1);
    sprite->advance(2);
    CHECK(sprite->currentFrame() == 3);
    sprite->advance(1);
    CHECK(sprite->currentFrame() == 0);
}

static bool writeImages() {
    QImage white(8, 8, QImage::Format_ARGB32);
    white.fill(Qt::white);
    QImage sheet(32, 8, QImage::Format_ARGB32);
    const QColor colors[4] = {Qt::red, Qt::green, Qt::blue, Qt::yellow};
    for (int i = 0; i < 4; ++i) {
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                sheet.setPixelColor(i * 8 + x, y, colors[i]);
    }
    QImage mask(16, 16, QImage::Format_ARGB32);
    mask.fill(Qt::transparent);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 8; ++x)
            mask.setPixelColor(x, y, Qt::black);
    return white.save(g_dir + QStringLiteral("/white.png")) && sheet.save(g_dir + QStringLiteral("/sheet.png")) &&
           mask.save(g_dir + QStringLiteral("/mask.png"));
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    g_dir = dir.path();
    CHECK(writeImages());
    FrameClock::setManualForTesting(true);
    testEmission();
    testStartTimeAndSizes();
    testMotion();
    testAttractorModes();
    testScripts();
    testGroups();
    testTrails();
    testShapes();
    testPainting();
    testItemParticle();
    testAnimatedSprite();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all Nt Quick Particles tests passed\n");
    return 0;
}
