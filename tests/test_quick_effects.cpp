// MIT License - see LICENSE
//
// Tests for QtQuick.Effects on the offscreen platform: MultiEffect with colour changes, blur, shadow and masks
// read back from the pixels of the window, the padding it draws into, RectangularShadow, and Qt.vector2d().
#include <QtCore/qcoreapplication.h>
#include <QtGui/qcolor.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qvectornd.h>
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

static bool near(int a, int b, int tolerance = 6) { return std::abs(a - b) <= tolerance; }

static bool colorNear(const QColor &c, int r, int g, int b, int tolerance = 6) {
    return near(c.red(), r, tolerance) && near(c.green(), g, tolerance) && near(c.blue(), b, tolerance);
}

static QObject *child(QObject *root, const char *name) {
    return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
}

// A view of 120 x 120 on a white background with the scene `body` in it.
struct Scene {
    QQuickView view;
    QQuickItem *root = nullptr;

    explicit Scene(const char *body) {
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(120, 120);
        QQmlComponent component(view.engine());
        const QByteArray source = QByteArray("import QtQuick\nimport QtQuick.Effects\nRectangle {\n"
                                             "width: 120; height: 120; color: \"white\"\n") +
                                  body + "\n}\n";
        component.setData(source, QUrl(QStringLiteral("file:///effects.qml")));
        root = qobject_cast<QQuickItem *>(component.create());
        if (!root) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return;
        }
        root->setParentItem(view.contentItem());
        root->setSize(QSizeF(120, 120));
        view.show();
    }
    ~Scene() { delete root; }
    QImage grab() { return view.grabWindow(); }
};

static void testColors() {
    Scene scene(R"(
    Rectangle { id: src; x: 20; y: 20; width: 40; height: 40; color: "#ff0000"; visible: false }
    MultiEffect { objectName: "effect"; source: src; x: 20; y: 20; width: 40; height: 40 }
)");
    CHECK(scene.root);
    QObject *effect = child(scene.root, "effect");
    CHECK(effect);
    if (!effect)
        return;
    // The effect draws the hidden source unchanged, and needs no padding.
    CHECK(effect->property("itemRect").toRectF() == QRectF(0, 0, 40, 40));
    CHECK(effect->property("hasProxySource").toBool());
    CHECK(effect->property("fragmentShader").toString().isEmpty());
    QImage image = scene.grab();
    CHECK(colorNear(image.pixelColor(40, 40), 255, 0, 0));
    CHECK(colorNear(image.pixelColor(10, 10), 255, 255, 255));
    CHECK(colorNear(image.pixelColor(70, 40), 255, 255, 255));

    effect->setProperty("brightness", 1.0);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(40, 40), 255, 255, 255));

    effect->setProperty("brightness", -1.0);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(40, 40), 0, 0, 0));

    effect->setProperty("brightness", 0.0);
    effect->setProperty("saturation", -1.0);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(40, 40), 76, 76, 76));

    effect->setProperty("saturation", 0.0);
    effect->setProperty("contrast", -1.0);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(40, 40), 128, 128, 128));

    // Colorized white turns into the colour; the source changes and the effect follows.
    effect->setProperty("contrast", 0.0);
    effect->setProperty("colorization", 1.0);
    effect->setProperty("colorizationColor", QColor(0, 0, 255));
    QObject *src = scene.root->findChildren<QQuickItem *>().value(0);
    CHECK(src && src->property("visible").toBool() == false);
    if (src)
        src->setProperty("color", QColor(255, 255, 255));
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(40, 40), 0, 0, 255));
}

static void testBlurAndPadding() {
    Scene scene(R"(
    Rectangle { id: src; width: 40; height: 40; color: "#ff0000"; visible: false }
    MultiEffect { objectName: "effect"; source: src; x: 40; y: 40; width: 40; height: 40
                  blurEnabled: true; blur: 1.0; blurMax: 16 }
)");
    QObject *effect = child(scene.root, "effect");
    CHECK(effect);
    if (!effect)
        return;
    CHECK(effect->property("itemRect").toRectF() == QRectF(-16, -16, 72, 72));
    const QImage image = scene.grab();
    // The middle stays red, the edge is half covered, and the blur reaches outside the item.
    CHECK(colorNear(image.pixelColor(60, 60), 255, 0, 0, 10));
    const QColor edge = image.pixelColor(40, 60);
    CHECK(edge.green() > 80 && edge.green() < 180 && edge.red() == 255);
    const QColor outside = image.pixelColor(37, 60); // the blur has a standard deviation of 2 units here
    CHECK(outside.green() < 250 && outside.green() > edge.green());
    CHECK(colorNear(image.pixelColor(20, 60), 255, 255, 255));

    // Manual padding, and no padding: nothing is drawn outside the item.
    effect->setProperty("autoPaddingEnabled", false);
    CHECK(effect->property("itemRect").toRectF() == QRectF(0, 0, 40, 40));
    effect->setProperty("paddingRect", QRectF(4, 2, 6, 8));
    CHECK(effect->property("itemRect").toRectF() == QRectF(-4, -2, 50, 50));
    effect->setProperty("paddingRect", QRectF());
    const QImage clipped = scene.grab();
    CHECK(colorNear(clipped.pixelColor(36, 60), 255, 255, 255));
}

static void testShadow() {
    Scene scene(R"(
    Rectangle { id: src; width: 40; height: 40; color: "#00ff00"; visible: false }
    MultiEffect { objectName: "effect"; source: src; x: 20; y: 20; width: 40; height: 40
                  shadowEnabled: true; shadowBlur: 0; shadowHorizontalOffset: 20; shadowVerticalOffset: 10
                  shadowColor: "#0000ff" }
)");
    QObject *effect = child(scene.root, "effect");
    CHECK(effect);
    if (!effect)
        return;
    CHECK(effect->property("itemRect").toRectF() == QRectF(-32, -32, 104, 104));
    QImage image = scene.grab();
    CHECK(colorNear(image.pixelColor(30, 30), 0, 255, 0)); // the source over its shadow
    CHECK(colorNear(image.pixelColor(70, 45), 0, 0, 255)); // the shadow beside it
    CHECK(colorNear(image.pixelColor(30, 65), 255, 255, 255));

    effect->setProperty("shadowOpacity", 0.5);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(70, 45), 128, 128, 255, 8));

    // A blurred shadow is softer at its edge.
    effect->setProperty("shadowOpacity", 1.0);
    effect->setProperty("shadowBlur", 0.5);
    image = scene.grab();
    const QColor soft = image.pixelColor(80, 45);
    CHECK(soft.red() > 40 && soft.red() < 220);
}

static void testMask() {
    Scene scene(R"(
    Rectangle { id: src; width: 60; height: 60; color: "#ff0000"; visible: false }
    Item { id: mask; width: 60; height: 60; visible: false
        Rectangle { x: 0; y: 0; width: 30; height: 60; color: "black" }
        Rectangle { x: 30; y: 0; width: 30; height: 60; color: Qt.rgba(0, 0, 0, 0.5) }
    }
    MultiEffect { objectName: "effect"; source: src; x: 20; y: 20; width: 60; height: 60
                  maskEnabled: true; maskSource: mask }
)");
    QObject *effect = child(scene.root, "effect");
    CHECK(effect);
    if (!effect)
        return;
    QImage image = scene.grab();
    CHECK(colorNear(image.pixelColor(30, 50), 255, 0, 0));
    CHECK(colorNear(image.pixelColor(70, 50), 255, 0, 0)); // above the default threshold of 0

    effect->setProperty("maskThresholdMin", 0.7);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(30, 50), 255, 0, 0));
    CHECK(colorNear(image.pixelColor(70, 50), 255, 255, 255));

    effect->setProperty("maskInverted", true);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(30, 50), 255, 255, 255));
    CHECK(colorNear(image.pixelColor(70, 50), 255, 0, 0));

    // A soft edge: the half-transparent part lands between the thresholds.
    effect->setProperty("maskInverted", false);
    effect->setProperty("maskThresholdMin", 0.25);
    effect->setProperty("maskSpreadAtMin", 0.5);
    image = scene.grab();
    const QColor mid = image.pixelColor(70, 50);
    CHECK(mid.green() > 60 && mid.green() < 200);
}

static void testRectangularShadow() {
    Scene scene(R"(
    RectangularShadow { objectName: "shadow"; x: 30; y: 30; width: 40; height: 40
                        offset: Qt.vector2d(10, 5); blur: 12; color: "black" }
)");
    QObject *shadow = child(scene.root, "shadow");
    CHECK(shadow);
    if (!shadow)
        return;
    CHECK(shadow->property("offset").value<QVector2D>() == QVector2D(10, 5));
    CHECK(shadow->property("radius").toDouble() == 0 && shadow->property("blur").toDouble() == 12);
    QImage image = scene.grab();
    CHECK(colorNear(image.pixelColor(60, 55), 0, 0, 0, 10));         // inside, moved by the offset
    CHECK(colorNear(image.pixelColor(5, 5), 255, 255, 255));         // far away
    const QColor edge = image.pixelColor(80, 55);                      // on the right edge of the moved shape
    CHECK(edge.red() > 60 && edge.red() < 200);
    CHECK(image.pixelColor(87, 55).red() > edge.red());

    // Spread grows the shape.
    shadow->setProperty("blur", 0.0);
    shadow->setProperty("spread", 6.0);
    image = scene.grab();
    CHECK(colorNear(image.pixelColor(84, 55), 0, 0, 0, 10));
}

static void testLayers() {
    Scene scene(R"(
    Item { objectName: "plain"; x: 0; y: 0; width: 40; height: 40; opacity: 0.5
        Rectangle { width: 30; height: 30; color: "#ff0000" }
        Rectangle { x: 10; y: 10; width: 30; height: 30; color: "#0000ff" } }
    Item { objectName: "grouped"; x: 60; y: 0; width: 40; height: 40; opacity: 0.5; layer.enabled: true
        Rectangle { width: 30; height: 30; color: "#ff0000" }
        Rectangle { x: 10; y: 10; width: 30; height: 30; color: "#0000ff" } }
    Rectangle { objectName: "bright"; x: 10; y: 60; width: 30; height: 30; color: "#ff0000"
        layer.enabled: true
        layer.effect: MultiEffect { brightness: 1.0 } }
    Rectangle { objectName: "shadowed"; x: 60; y: 60; width: 30; height: 30; color: "#00ff00"
        layer.enabled: true
        layer.effect: MultiEffect { shadowEnabled: true; shadowBlur: 0; shadowHorizontalOffset: 15
                                    shadowColor: "#0000ff" } }
)");
    CHECK(scene.root);
    if (!scene.root)
        return;
    QImage image = scene.grab();
    // Without a layer the red shows through the half-transparent blue; with one the group fades as a whole.
    const QColor plain = image.pixelColor(20, 20);
    const QColor grouped = image.pixelColor(80, 20);
    CHECK(colorNear(grouped, 128, 128, 255, 8));
    CHECK(plain.green() < grouped.green() - 30);
    // The effect draws the item in its place.
    CHECK(colorNear(image.pixelColor(25, 75), 255, 255, 255));
    CHECK(colorNear(image.pixelColor(75, 75), 0, 255, 0));
    CHECK(colorNear(image.pixelColor(100, 75), 0, 0, 255));

    QObject *bright = child(scene.root, "bright");
    QObject *layer = bright ? bright->property("layer").value<QObject *>() : nullptr;
    CHECK(layer && layer->property("enabled").toBool());
    CHECK(layer && layer->property("samplerName").toString() == "source");
    if (layer) {
        // Turning the layer off draws the item itself again.
        layer->setProperty("enabled", false);
        image = scene.grab();
        CHECK(colorNear(image.pixelColor(25, 75), 255, 0, 0));
        layer->setProperty("enabled", true);
        image = scene.grab();
        CHECK(colorNear(image.pixelColor(25, 75), 255, 255, 255));
        // The source changes, and the effect follows.
        bright->setProperty("width", 50.0);
        image = scene.grab();
        CHECK(colorNear(image.pixelColor(55, 75), 255, 255, 255));
    }
}

static void testVectors() {
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
import QtQuick
import QtQuick.Effects
RectangularShadow {
    property var v3: Qt.vector3d(1, 2, 3)
    property var v4: Qt.vector4d(1, 2, 3, 4)
    offset: "3,4"
    property real sum: offset.x + offset.y + v3.z + v4.w
    RectangularShadow { objectName: "grouped"; property real dy: 2; offset.x: 5; offset.y: dy }
}
)",
                      QUrl(QStringLiteral("file:///vectors.qml")));
    std::unique_ptr<QObject> root(component.create());
    CHECK(root);
    if (!root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return;
    }
    CHECK(root->property("offset").value<QVector2D>() == QVector2D(3, 4));
    CHECK(root->property("sum").toDouble() == 14);
    root->setProperty("offset", QVariant::fromValue(QVector2D(7, 8)));
    CHECK(root->property("sum").toDouble() == 22);
    // Grouped bindings write one component each, and follow their dependencies.
    QObject *grouped = child(root.get(), "grouped");
    CHECK(grouped && grouped->property("offset").value<QVector2D>() == QVector2D(5, 2));
    if (grouped) {
        grouped->setProperty("dy", 9.0);
        CHECK(grouped->property("offset").value<QVector2D>() == QVector2D(5, 9));
    }
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testColors();
    testBlurAndPadding();
    testShadow();
    testMask();
    testRectangularShadow();
    testLayers();
    testVectors();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick Effects tests passed\n");
    return g_failures ? 1 : 0;
}
