// MIT License - see LICENSE
//
// Tests for Nt Quick 3D on the offscreen platform: the software renderer on its own (depth, clipping, culling,
// blending, lights and textures), the QtQuick3D types in QML (nodes and their transforms, cameras, lights,
// materials, textures, custom geometry and texture data), the vector3d and quaternion value types, picking and
// mapping between the view and the scene, RuntimeLoader with a glTF file, and a View3D in a window.
#include "qquick3dmaterial_p.h"
#include "qquick3drenderer_p.h"
#include "qquick3dviewport_p.h"
#include "quick3d_classes.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickview.h>
#include <QtQuick/qquickwindow.h>
#include <QtQuick3D/QtQuick3D>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QObject *make(QQmlEngine &engine, const QByteArray &qml,
                     const QUrl &url = QUrl(QStringLiteral("file:///t.qml"))) {
    QQmlComponent component(&engine);
    component.setData(qml, url);
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

// Takes float and double alike: clang warns where a float is converted without a cast.
template <typename A, typename B> static bool near(A a, B b, double tolerance = 0.01) {
    return std::abs(static_cast<double>(a) - static_cast<double>(b)) <= tolerance;
}

static bool nearVec(const QVector3D &a, const QVector3D &b, float tolerance = 0.01f) {
    return (a - b).length() <= tolerance;
}

static QColor pixel(const QImage &image, int x, int y) { return image.pixelColor(x, y); }

// A view 200 by 200 with a camera 300 units in front of the origin and a black background.
static QByteArray scene(const QByteArray &body, const QByteArray &environment = QByteArray()) {
    return "import QtQuick\nimport QtQuick3D\n"
           "View3D { width: 200; height: 200\n"
           "  environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: \"black\"; " +
           environment +
           " }\n"
           "  PerspectiveCamera { id: camera; objectName: \"camera\"; z: 300 }\n" +
           body + "\n}\n";
}

static QImage renderQml(QQmlEngine &engine, const QByteArray &qml, std::unique_ptr<QObject> *keep = nullptr) {
    std::unique_ptr<QObject> root(make(engine, qml));
    auto *view = qobject_cast<QQuick3DViewport *>(root.get());
    CHECK(view != nullptr);
    if (!view)
        return QImage();
    const QImage image = view->renderToImage();
    if (keep)
        *keep = std::move(root);
    return image;
}

// The renderer alone: a triangle in front of another, cut by the near plane, culled from the back.
static void testRenderer() {
    using namespace QtQuick3DPrivate;
    auto quad = [](float z, float size) {
        auto *m = new Mesh;
        m->positions = {{-size, -size, z}, {size, -size, z}, {size, size, z}, {-size, size, z}};
        m->normals.assign(4, QVector3D(0, 0, 1));
        m->indices = {0, 1, 2, 0, 2, 3};
        m->updateBounds();
        return MeshPtr(m);
    };
    Scene s;
    s.clearColor = Qt::black;
    s.camera.view.lookAt(QVector3D(0, 0, 10), QVector3D(0, 0, 0), QVector3D(0, 1, 0));
    s.camera.projection.perspective(60, 1, 1, 100);
    s.camera.position = QVector3D(0, 0, 10);
    DrawItem back;
    back.mesh = quad(-1, 4);
    back.material.lit = false;
    back.material.baseColor = QVector3D(0, 0, 1);
    DrawItem front;
    front.mesh = quad(1, 1);
    front.material.lit = false;
    front.material.baseColor = QVector3D(1, 0, 0);
    // Drawn far-last: the depth buffer still keeps the near one in front.
    s.items = {front, back};
    QImage image = render(s, QSize(100, 100));
    CHECK(image.size() == QSize(100, 100));
    CHECK(pixel(image, 50, 50) == QColor(255, 0, 0));
    CHECK(pixel(image, 30, 50) == QColor(0, 0, 255));
    CHECK(pixel(image, 1, 1) == QColor(0, 0, 0));

    // Seen from behind, the quads are culled, unless culling is off.
    Scene behind = s;
    behind.camera.view = QMatrix4x4();
    behind.camera.view.lookAt(QVector3D(0, 0, -10), QVector3D(0, 0, 0), QVector3D(0, 1, 0));
    behind.camera.position = QVector3D(0, 0, -10);
    image = render(behind, QSize(100, 100));
    CHECK(pixel(image, 50, 50) == QColor(0, 0, 0));
    behind.items[1].material.cull = Material::CullNone;
    image = render(behind, QSize(100, 100));
    CHECK(pixel(image, 50, 50) == QColor(0, 0, 255));

    // A quad that crosses the near plane is clipped, not dropped or wrapped around.
    Scene close = s;
    auto *wide = new Mesh;
    wide->positions = {{-50, -1, 20}, {50, -1, 20}, {50, -1, -40}, {-50, -1, -40}};
    wide->indices = {0, 1, 2, 0, 2, 3};
    wide->updateBounds();
    close.items.clear();
    DrawItem floor;
    floor.mesh = MeshPtr(wide);
    floor.material.lit = false;
    floor.material.cull = Material::CullNone;
    floor.material.baseColor = QVector3D(0, 1, 0);
    close.items = {floor};
    image = render(close, QSize(100, 100));
    CHECK(pixel(image, 50, 95) == QColor(0, 255, 0)); // the floor runs to the bottom edge
    CHECK(pixel(image, 50, 5) == QColor(0, 0, 0));    // and not above the horizon

    // Half-transparent red over blue.
    Scene blend = s;
    blend.items[0].material.opacity = 0.5f;
    image = render(blend, QSize(100, 100));
    const QColor mixed = pixel(image, 50, 50);
    CHECK(near(mixed.redF(), linearToSrgb(0.5f), 0.02));
    CHECK(near(mixed.blueF(), linearToSrgb(0.5f), 0.02));

    // A directional light straight at a white quad lights it fully; turned away, only ambient light is left.
    Scene lit = s;
    lit.items = {back};
    lit.items[0].material = Material();
    lit.items[0].material.specularAmount = 0;
    Light light;
    light.direction = QVector3D(0, 0, -1);
    lit.lights = {light};
    image = render(lit, QSize(100, 100));
    CHECK(pixel(image, 50, 50).red() >= 250);
    lit.lights[0].direction = QVector3D(0, 0, 1);
    lit.lights[0].ambient = QVector3D(0.2f, 0.2f, 0.2f);
    image = render(lit, QSize(100, 100));
    CHECK(near(pixel(image, 50, 50).redF(), linearToSrgb(0.2f), 0.02));

    // Picking: the ray through the centre crosses the red quad first.
    Scene picked = s;
    picked.items[0].pickable = true;
    picked.items[1].pickable = true;
    QVector3D origin;
    QVector3D direction;
    CHECK(viewRay(picked.camera, QSize(100, 100), QPointF(50, 50), &origin, &direction));
    std::vector<Hit> hits = pick(picked, origin, direction, true);
    CHECK(hits.size() == 2);
    if (hits.size() == 2) {
        CHECK(hits[0].item == 0);
        CHECK(hits[1].item == 1);
        CHECK(near(hits[0].distance, 8.0, 0.2));
        CHECK(nearVec(hits[0].sceneNormal, QVector3D(0, 0, 1)));
    }
    CHECK(viewRay(picked.camera, QSize(100, 100), QPointF(1, 1), &origin, &direction));
    CHECK(pick(picked, origin, direction, false).empty());
}

static void testValueTypes() {
    QQmlEngine engine;
    std::unique_ptr<QObject> o(
        make(engine, "import QtQuick\nimport QtQuick3D\n"
                     "Node {\n"
                     "  property vector3d v: Qt.vector3d(1, 2, 3)\n"
                     "  property real len: Qt.vector3d(3, 4, 0).length()\n"
                     "  property string text: Qt.vector3d(1, 2, 3).toString()\n"
                     "  property real dot: v.dotProduct(Qt.vector3d(1, 1, 1))\n"
                     "  property vector3d sum: v.plus(Qt.vector3d(1, 1, 1))\n"
                     "  property vector3d cross: Qt.vector3d(1, 0, 0).crossProduct(Qt.vector3d(0, 1, 0))\n"
                     "  property real vx: v.x\n"
                     "  position.x: 5\n"
                     "  position.y: v.y * 10\n"
                     "  scale: \"2, 2, 2\"\n"
                     "  eulerRotation.y: 90\n"
                     "  property quaternion q: Qt.quaternion(1, 0, 0, 0)\n"
                     "  property vector3d turned: rotation.times(Qt.vector3d(0, 0, -1))\n"
                     "}\n"));
    CHECK(o != nullptr);
    if (!o)
        return;
    auto *node = qobject_cast<QQuick3DNode *>(o.get());
    CHECK(node != nullptr);
    CHECK(o->property("v").value<QVector3D>() == QVector3D(1, 2, 3));
    CHECK(near(o->property("len").toDouble(), 5.0));
    CHECK(o->property("text").toString() == QLatin1String("QVector3D(1, 2, 3)"));
    CHECK(near(o->property("dot").toDouble(), 6.0));
    CHECK(o->property("sum").value<QVector3D>() == QVector3D(2, 3, 4));
    CHECK(o->property("cross").value<QVector3D>() == QVector3D(0, 0, 1));
    CHECK(near(o->property("vx").toDouble(), 1.0));
    CHECK(node && node->position() == QVector3D(5, 20, 0));
    CHECK(node && node->scale() == QVector3D(2, 2, 2));
    CHECK(node && near(node->eulerRotation().y(), 90.0));
    CHECK(o->property("q").value<QQuaternion>() == QQuaternion(1, 0, 0, 0));
    // A quarter turn about y takes the forward direction (-z) to -x.
    CHECK(nearVec(o->property("turned").value<QVector3D>(), QVector3D(-1, 0, 0)));
    CHECK(node && nearVec(node->forward(), QVector3D(-1, 0, 0)));
}

static void testNodes() {
    QQmlEngine engine;
    std::unique_ptr<QObject> o(make(engine, "import QtQuick3D\n"
                                            "Node {\n"
                                            "  x: 100; eulerRotation.y: 90\n"
                                            "  Node { objectName: \"child\"; z: -50; scale: Qt.vector3d(2, 2, 2) }\n"
                                            "  Node { objectName: \"hidden\"; visible: false; opacity: 0.5 }\n"
                                            "}\n"));
    CHECK(o != nullptr);
    if (!o)
        return;
    auto *parent = qobject_cast<QQuick3DNode *>(o.get());
    auto *child = o->findChild<QQuick3DNode *>(QStringLiteral("child"));
    CHECK(parent && child);
    if (!parent || !child)
        return;
    CHECK(child->parentItem() == parent);
    CHECK(parent->childItems().size() == 2);
    // The child is 50 units down the parent's z axis, which points along x after the turn.
    CHECK(nearVec(child->scenePosition(), QVector3D(50, 0, 0)));
    CHECK(nearVec(child->sceneScale(), QVector3D(2, 2, 2)));
    CHECK(nearVec(child->mapPositionToScene(QVector3D(0, 0, -10)), QVector3D(30, 0, 0)));
    CHECK(nearVec(child->mapPositionFromScene(QVector3D(30, 0, 0)), QVector3D(0, 0, -10)));
    CHECK(nearVec(parent->mapDirectionToScene(QVector3D(0, 0, 1)), QVector3D(1, 0, 0)));
    int moved = 0;
    QObject::connect(child, &QQuick3DNode::scenePositionChanged, child, [&moved] { ++moved; });
    parent->setX(200);
    CHECK(moved == 1);
    CHECK(nearVec(child->scenePosition(), QVector3D(150, 0, 0)));
    parent->rotate(-90, QVector3D(0, 1, 0), QQuick3DNode::LocalSpace);
    CHECK(nearVec(parent->forward(), QVector3D(0, 0, -1)));
    CHECK(nearVec(child->scenePosition(), QVector3D(200, 0, -50)));
    auto *hidden = o->findChild<QQuick3DNode *>(QStringLiteral("hidden"));
    CHECK(hidden && !hidden->visible() && near(hidden->localOpacity(), 0.5));
}

static void testCameras() {
    QQmlEngine engine;
    std::unique_ptr<QObject> o(make(engine, "import QtQuick3D\n"
                                            "Node {\n"
                                            "  PerspectiveCamera { objectName: \"p\"; x: 300 }\n"
                                            "  OrthographicCamera { objectName: \"o\"; horizontalMagnification: 2 }\n"
                                            "}\n"));
    CHECK(o != nullptr);
    if (!o)
        return;
    auto *p = o->findChild<QQuick3DPerspectiveCamera *>(QStringLiteral("p"));
    CHECK(p != nullptr);
    if (!p)
        return;
    CHECK(near(p->fieldOfView(), 60.0));
    CHECK(near(p->clipNear(), 10.0) && near(p->clipFar(), 10000.0));
    p->lookAt(QVector3D(0, 0, 0));
    CHECK(nearVec(p->forward(), QVector3D(-1, 0, 0)));
    CHECK(nearVec(p->up(), QVector3D(0, 1, 0)));
    p->setViewSize(QSizeF(200, 100));
    const QVector3D mapped = p->mapToViewport(QVector3D(0, 0, 0));
    CHECK(near(mapped.x(), 0.5) && near(mapped.y(), 0.5) && near(mapped.z(), 300.0, 0.1));
    CHECK(nearVec(p->mapFromViewport(mapped), QVector3D(0, 0, 0), 0.1f));
    auto *ortho = o->findChild<QQuick3DOrthographicCamera *>(QStringLiteral("o"));
    CHECK(ortho && ortho->isOrthographic());
    if (ortho) {
        const QMatrix4x4 m = ortho->projectionMatrix(QSizeF(200, 100));
        // 200 pixels at magnification 2 cover 100 units.
        CHECK(near(m(0, 0), 2.0 / 100.0, 1e-5));
    }
}

static void testRendering() {
    QQmlEngine engine;
    // A red cube, lit from the front, in the middle of the view.
    QImage image = renderQml(
        engine,
        scene("DirectionalLight { }\n"
              "Model { source: \"#Cube\"; materials: PrincipledMaterial { baseColor: \"red\"; specularAmount: 0 } }"));
    CHECK(!image.isNull());
    if (!image.isNull()) {
        const QColor center = pixel(image, 100, 100);
        CHECK(center.red() > 200 && center.green() < 30 && center.blue() < 30);
        CHECK(pixel(image, 2, 2) == QColor(0, 0, 0));
    }

    // Unlit materials show their color exactly; the cube is about 100 * 200 / (2 * 250 * tan 30) = 69 pixels wide.
    image =
        renderQml(engine, scene("Model { source: \"#Cube\"; materials: DefaultMaterial { diffuseColor: \"#ff8000\"; "
                                "lighting: DefaultMaterial.NoLighting } }"));
    if (!image.isNull()) {
        CHECK(pixel(image, 100, 100) == QColor(255, 128, 0));
        CHECK(pixel(image, 100 - 30, 100) == QColor(255, 128, 0));
        CHECK(pixel(image, 100 - 40, 100) == QColor(0, 0, 0));
    }

    // A transparent background, and a model hidden or at opacity 0 draws nothing.
    image = renderQml(engine, "import QtQuick3D\nView3D { width: 50; height: 50\n PerspectiveCamera { z: 300 }\n"
                              " Model { source: \"#Sphere\"; visible: false }\n"
                              " Model { source: \"#Sphere\"; opacity: 0 } }");
    if (!image.isNull())
        CHECK(pixel(image, 25, 25).alpha() == 0);

    // The built-in meshes all draw.
    for (const char *mesh : {"#Sphere", "#Cylinder", "#Cone", "#Rectangle"}) {
        image = renderQml(engine, scene(QByteArray("Model { source: \"") + mesh +
                                        "\"; materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting } }"));
        CHECK(!image.isNull() && pixel(image, 100, 100) == QColor(255, 255, 255));
    }

    // A point light close to the left side lights it more than the right.
    image = renderQml(engine, scene("PointLight { x: -60; z: 60; quadraticFade: 0 }\n"
                                    "Model { source: \"#Rectangle\"; scale: \"3, 3, 1\"; materials: PrincipledMaterial "
                                    "{ specularAmount: 0 } }"));
    if (!image.isNull())
        CHECK(pixel(image, 40, 100).red() > pixel(image, 160, 100).red() + 20);

    // A spot light pointing at the centre leaves the edges dark.
    image = renderQml(engine, scene("SpotLight { z: 200; coneAngle: 10; innerConeAngle: 5; quadraticFade: 0 }\n"
                                    "Model { source: \"#Rectangle\"; scale: \"3, 3, 1\"; materials: PrincipledMaterial "
                                    "{ specularAmount: 0 } }"));
    if (!image.isNull()) {
        CHECK(pixel(image, 100, 100).red() > 200);
        CHECK(pixel(image, 30, 100).red() < 10);
    }

    // Supersampling gives the edge of a cube in-between colors.
    image =
        renderQml(engine, scene("Model { source: \"#Cube\"; eulerRotation.z: 30; materials: DefaultMaterial { "
                                "lighting: DefaultMaterial.NoLighting } }",
                                "antialiasingMode: SceneEnvironment.SSAA; antialiasingQuality: SceneEnvironment.High"));
    if (!image.isNull()) {
        int partial = 0;
        for (int x = 0; x < 200; ++x) {
            const int r = pixel(image, x, 100).red();
            if (r > 20 && r < 235)
                ++partial;
        }
        CHECK(partial >= 2);
    }

    // An orthographic camera shows the cube 100 pixels wide at magnification 1.
    image = renderQml(
        engine, "import QtQuick\nimport QtQuick3D\nView3D { width: 200; height: 200\n"
                " environment: SceneEnvironment { backgroundMode: SceneEnvironment.Color; clearColor: \"black\" }\n"
                " camera: cam\n OrthographicCamera { id: cam; z: 500 }\n"
                " Model { source: \"#Cube\"; materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting } } }");
    if (!image.isNull()) {
        CHECK(pixel(image, 52, 100) == QColor(255, 255, 255));
        CHECK(pixel(image, 47, 100) == QColor(0, 0, 0));
    }
}

static void testTexturesAndGeometry() {
    qmlRegisterType<Checker>("Test3D", 1, 0, "Checker");
    qmlRegisterType<Triangle>("Test3D", 1, 0, "Triangle");
    QQmlEngine engine;
    // The texture data's rows start at the top of the image; texture coordinates start at the bottom.
    QImage image = renderQml(
        engine, "import QtQuick\nimport QtQuick3D\nimport Test3D\n"
                "View3D { width: 100; height: 100\n camera: cam\n OrthographicCamera { id: cam; z: 100 }\n"
                " Model { source: \"#Rectangle\"; materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting\n"
                "   diffuseMap: Texture { textureData: Checker { } magFilter: Texture.Nearest } } } }");
    if (!image.isNull()) {
        CHECK(pixel(image, 25, 25) == QColor(255, 0, 0));
        CHECK(pixel(image, 75, 25) == QColor(0, 255, 0));
        CHECK(pixel(image, 25, 75) == QColor(0, 0, 255));
        CHECK(pixel(image, 75, 75) == QColor(255, 255, 255));
    }

    // The same from an image file, flipped vertically.
    QTemporaryDir dir;
    QImage file(2, 2, QImage::Format_RGB32);
    file.setPixel(0, 0, qRgb(255, 0, 0));
    file.setPixel(1, 0, qRgb(0, 255, 0));
    file.setPixel(0, 1, qRgb(0, 0, 255));
    file.setPixel(1, 1, qRgb(255, 255, 255));
    const QString path = dir.filePath(QStringLiteral("checker.png"));
    CHECK(file.save(path));
    const QByteArray qml =
        "import QtQuick\nimport QtQuick3D\n"
        "View3D { width: 100; height: 100\n camera: cam\n OrthographicCamera { id: cam; z: 100 }\n"
        " Model { source: \"#Rectangle\"; materials: PrincipledMaterial { lighting: PrincipledMaterial.NoLighting\n"
        "   baseColorMap: Texture { source: \"checker.png\"; flipV: true; magFilter: Texture.Nearest } } } }";
    std::unique_ptr<QObject> root(make(engine, qml, QUrl::fromLocalFile(dir.filePath(QStringLiteral("view.qml")))));
    if (auto *view = qobject_cast<QQuick3DViewport *>(root.get())) {
        image = view->renderToImage();
        CHECK(pixel(image, 25, 25) == QColor(0, 0, 255));
        CHECK(pixel(image, 25, 75) == QColor(255, 0, 0));
    } else {
        CHECK(false);
    }

    // Custom geometry with vertex colors.
    image = renderQml(
        engine, "import QtQuick\nimport QtQuick3D\nimport Test3D\n"
                "View3D { width: 200; height: 200\n camera: cam\n OrthographicCamera { id: cam; z: 100 }\n"
                " Model { geometry: Triangle { } materials: DefaultMaterial { lighting: DefaultMaterial.NoLighting;"
                " vertexColorsEnabled: true; cullMode: Material.NoCulling } } }");
    if (!image.isNull()) {
        const QColor nearRed = pixel(image, 8, 196);
        CHECK(nearRed.red() > 200 && nearRed.green() < 60);
        const QColor nearGreen = pixel(image, 192, 196);
        CHECK(nearGreen.green() > 200 && nearGreen.red() < 60);
        CHECK(pixel(image, 100, 20).alpha() == 0);
    }
}

static void testPicking() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(
        make(engine, scene("Model { objectName: \"cube\"; source: \"#Cube\"; pickable: true }\n"
                           "Model { objectName: \"ball\"; source: \"#Sphere\"; x: 150; pickable: true }\n"
                           "Model { source: \"#Cube\"; z: -200 }\n"
                           "property var hit: pick(100, 100)\n"
                           "property string hitName: hit.objectHit ? hit.objectHit.objectName : \"\"\n"
                           "property real hitDistance: hit.distance\n"
                           "property real hitZ: hit.scenePosition.z\n"
                           "property int count: pickAll(100, 100).length\n")));
    auto *view = qobject_cast<QQuick3DViewport *>(root.get());
    CHECK(view != nullptr);
    if (!view)
        return;
    const QQuick3DPickResult hit = view->pick(100, 100);
    CHECK(hit.objectHit() && hit.objectHit()->objectName() == QLatin1String("cube"));
    CHECK(near(hit.distance(), 250.0, 0.5));
    CHECK(nearVec(hit.sceneNormal(), QVector3D(0, 0, 1)));
    CHECK(nearVec(hit.scenePosition(), QVector3D(0, 0, 50), 0.5f));
    CHECK(near(hit.uvPosition().x(), 0.5, 0.01) && near(hit.uvPosition().y(), 0.5, 0.01));
    CHECK(hit.hitType() == QQuick3DPickResult::HitType::Model);
    // The third model is not pickable: one result only.
    CHECK(view->pickAll(100, 100).size() == 1);
    CHECK(view->pick(2, 2).objectHit() == nullptr);
    const QQuick3DPickResult ray = view->rayPick(QVector3D(150, 0, 300), QVector3D(0, 0, -1));
    CHECK(ray.objectHit() && ray.objectHit()->objectName() == QLatin1String("ball"));
    // In scripts.
    CHECK(root->property("hitName").toString() == QLatin1String("cube"));
    CHECK(near(root->property("hitDistance").toDouble(), 250.0, 0.5));
    CHECK(near(root->property("hitZ").toDouble(), 50.0, 0.5));
    CHECK(root->property("count").toInt() == 1);
    // Between the view and the scene: the origin is at the centre of the view, 300 units away.
    const QVector3D center = view->mapFrom3DScene(QVector3D(0, 0, 0));
    CHECK(near(center.x(), 100.0, 0.1) && near(center.y(), 100.0, 0.1) && near(center.z(), 300.0, 0.1));
    CHECK(nearVec(view->mapTo3DScene(center), QVector3D(0, 0, 0), 0.1f));
}

static QString writeGltf(const QTemporaryDir &dir) {
    // A unit quad in the z = 0 plane, with a green unlit material.
    const float positions[] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0};
    const quint16 indices[] = {0, 1, 2, 0, 2, 3};
    QByteArray buffer(reinterpret_cast<const char *>(positions), sizeof(positions));
    buffer.append(reinterpret_cast<const char *>(indices), sizeof(indices));
    const QByteArray json =
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":[{\"mesh\":0,\"scale\":[25,25,1]}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],"
        "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0,1,0,1]},"
        "\"extensions\":{\"KHR_materials_unlit\":{}}}],"
        "\"extensionsUsed\":[\"KHR_materials_unlit\"],"
        "\"buffers\":[{\"byteLength\":60,\"uri\":\"data:application/octet-stream;base64," +
        buffer.toBase64() +
        "\"}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":48},"
        "{\"buffer\":0,\"byteOffset\":48,\"byteLength\":12}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\","
        "\"min\":[-1,-1,0],\"max\":[1,1,0]},"
        "{\"bufferView\":1,\"componentType\":5123,\"count\":6,\"type\":\"SCALAR\"}]}";
    const QString path = dir.filePath(QStringLiteral("quad.gltf"));
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(json);
    return path;
}

static void testRuntimeLoader() {
    QTemporaryDir dir;
    writeGltf(dir);
    QQmlEngine engine;
    const QByteArray qml = "import QtQuick\nimport QtQuick3D\nimport QtQuick3D.AssetUtils\n"
                           "View3D { width: 100; height: 100\n camera: cam\n OrthographicCamera { id: cam; z: 100 }\n"
                           " RuntimeLoader { objectName: \"loader\"; source: \"quad.gltf\" }\n"
                           " RuntimeLoader { objectName: \"missing\"; source: \"missing.gltf\" } }";
    std::unique_ptr<QObject> root(make(engine, qml, QUrl::fromLocalFile(dir.filePath(QStringLiteral("view.qml")))));
    auto *view = qobject_cast<QQuick3DViewport *>(root.get());
    CHECK(view != nullptr);
    if (!view)
        return;
    auto *loader = root->findChild<QQuick3DRuntimeLoader *>(QStringLiteral("loader"));
    CHECK(loader && loader->status() == QQuick3DRuntimeLoader::Success);
    CHECK(loader && loader->parts().size() == 1);
    auto *missing = root->findChild<QQuick3DRuntimeLoader *>(QStringLiteral("missing"));
    CHECK(missing && missing->status() == QQuick3DRuntimeLoader::Error && !missing->errorString().isEmpty());
    const QImage image = view->renderToImage();
    CHECK(pixel(image, 50, 50) == QColor(0, 255, 0));
    CHECK(pixel(image, 2, 2).alpha() == 0);
}

static void testWindow() {
    QQuickView window;
    window.setSource(QUrl());
    QQmlComponent component(window.engine());
    component.setData(scene("Model { source: \"#Sphere\"; materials: DefaultMaterial { diffuseColor: \"blue\"; "
                            "lighting: DefaultMaterial.NoLighting } }"),
                      QUrl(QStringLiteral("file:///window.qml")));
    auto *view = qobject_cast<QQuick3DViewport *>(component.create());
    CHECK(view != nullptr);
    if (!view) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return;
    }
    view->setParentItem(window.contentItem());
    window.resize(200, 200);
    window.show();
    QImage image = window.grabWindow();
    CHECK(!image.isNull());
    if (!image.isNull()) {
        CHECK(pixel(image, 100, 100) == QColor(0, 0, 255));
        CHECK(pixel(image, 2, 2) == QColor(0, 0, 0));
    }
    // A change to the scene shows in the next frame.
    auto *model = view->findChild<QQuick3DModel *>();
    CHECK(model != nullptr);
    if (model) {
        model->setX(400);
        image = window.grabWindow();
        CHECK(pixel(image, 100, 100) == QColor(0, 0, 0));
    }
    delete view;
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testRenderer();
    testValueTypes();
    testNodes();
    testCameras();
    testRendering();
    testTexturesAndGeometry();
    testPicking();
    testRuntimeLoader();
    testWindow();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick 3D tests passed\n");
    return g_failures ? 1 : 0;
}
