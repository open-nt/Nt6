// MIT License - see LICENSE
//
// Tests for the GPU backend of Nt Quick: windows that draw with QRhi on OpenGL (QSG_RHI_BACKEND or setGraphicsApi()),
// on the offscreen platform. Scenes of rectangles, text, images, opacity, transforms, clips, shapes and geometry nodes
// with the built-in materials are drawn on the GPU and in software, and the pictures compared; then the batching of
// draws, the textures kept for painted items between frames, the order of what QPainter paints among what the GPU
// draws, the swap chain of a shown window, and the software fallback. Where there is no OpenGL the GPU parts are
// skipped.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>
#include <QtQuick/qquickwindow.h>
#include <QtQuick/qsgflatcolormaterial.h>
#include <QtQuick/qsggeometry.h>
#include <QtQuick/qsgnode.h>
#include <QtQuick/qsgtexturematerial.h>
#include <QtQuick/qsgvertexcolormaterial.h>
#include <rhi/qrhi.h>

#include "qquickwindow_p.h"
#include "qsgrhirenderer_p.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

// Under AddressSanitizer: the OpenGL drivers keep their EGL displays and dispatch tables to the end of the process (see
// test_opengl.cpp).
#if defined(__SANITIZE_ADDRESS__)
extern "C" const char *__asan_default_options();
extern "C" const char *__lsan_default_suppressions();
extern "C" const char *__asan_default_options() { return "fast_unwind_on_malloc=0"; }
extern "C" const char *__lsan_default_suppressions() {
    return "leak:libEGL_mesa\nleak:libgallium\nleak:libGLX_mesa\nleak:libEGL_nvidia\nleak:libnvidia-\n"
           "leak:libGLdispatch\nleak:libdrm\nleak:libdbus-1\nleak:libxcb\nleak:libX11\nleak:libLLVM\n";
}
#endif

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QString g_imagePath;

// An item with geometry nodes of the three built-in kinds of material: a flat red triangle, a strip of vertex colors
// and a textured quad.
class GeometryItem : public QQuickItem {
public:
    GeometryItem() { setFlag(ItemHasContents); }

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override {
        if (old)
            return old;
        auto *root = new QSGNode;

        auto *triangle = new QSGGeometryNode;
        auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 3);
        g->setDrawingMode(QSGGeometry::DrawTriangles);
        g->vertexDataAsPoint2D()[0].set(10, 10);
        g->vertexDataAsPoint2D()[1].set(70, 10);
        g->vertexDataAsPoint2D()[2].set(10, 70);
        triangle->setGeometry(g);
        triangle->setFlag(QSGNode::OwnsGeometry);
        auto *red = new QSGFlatColorMaterial;
        red->setColor(QColor(255, 0, 0));
        triangle->setMaterial(red);
        triangle->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(triangle);

        auto *strip = new QSGGeometryNode;
        auto *s = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 4);
        s->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        s->vertexDataAsColoredPoint2D()[0].set(90, 10, 0, 0, 255, 255);
        s->vertexDataAsColoredPoint2D()[1].set(150, 10, 0, 0, 255, 255);
        s->vertexDataAsColoredPoint2D()[2].set(90, 70, 0, 0, 255, 255);
        s->vertexDataAsColoredPoint2D()[3].set(150, 70, 0, 0, 255, 255);
        strip->setGeometry(s);
        strip->setFlag(QSGNode::OwnsGeometry);
        strip->setMaterial(new QSGVertexColorMaterial);
        strip->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(strip);

        QImage image(2, 2, QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor(0, 200, 0));
        m_texture.reset(window()->createTextureFromImage(image));
        auto *quad = new QSGGeometryNode;
        auto *t = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
        t->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        t->vertexDataAsTexturedPoint2D()[0].set(170, 10, 0, 0);
        t->vertexDataAsTexturedPoint2D()[1].set(230, 10, 1, 0);
        t->vertexDataAsTexturedPoint2D()[2].set(170, 70, 0, 1);
        t->vertexDataAsTexturedPoint2D()[3].set(230, 70, 1, 1);
        quad->setGeometry(t);
        quad->setFlag(QSGNode::OwnsGeometry);
        auto *material = new QSGTextureMaterial;
        material->setTexture(m_texture.get());
        quad->setMaterial(material);
        quad->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(quad);
        return root;
    }

private:
    std::unique_ptr<QSGTexture> m_texture;
};

// Loads qml into view, at size, and returns the root item; the view is not shown.
static QQuickItem *load(QQuickView &view, const QByteArray &qml, const QSize &size) {
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(size);
    QQmlComponent component(view.engine());
    component.setData(qml, QUrl::fromLocalFile(QDir::currentPath() + QStringLiteral("/view.qml")));
    auto *item = qobject_cast<QQuickItem *>(component.create());
    if (!item) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return nullptr;
    }
    item->setParent(&view);
    item->setParentItem(view.contentItem());
    item->setSize(QSizeF(size));
    return item;
}

// Draws qml with the given API and returns the picture.
static QImage draw(QSGRendererInterface::GraphicsApi api, const QByteArray &qml, const QSize &size,
                   bool *usedRhi = nullptr, bool withGeometry = false) {
    QQuickWindow::setGraphicsApi(api);
    QQuickView view;
    QQuickItem *root = load(view, qml, size);
    if (root && withGeometry) {
        auto *g = new GeometryItem;
        g->setParent(root);
        g->setParentItem(root);
        g->setSize(QSizeF(size));
    }
    view.show();
    const QImage image = view.grabWindow();
    if (usedRhi)
        *usedRhi = view.rhi() != nullptr;
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// The share of the pixels of a and b that differ by more than tolerance in a channel.
static double difference(const QImage &a, const QImage &b, int tolerance) {
    if (a.size() != b.size() || a.isNull())
        return 1.0;
    qint64 differ = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto *la = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        const auto *lb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            const QRgb pa = la[x], pb = lb[x];
            if (std::abs(qRed(pa) - qRed(pb)) > tolerance || std::abs(qGreen(pa) - qGreen(pb)) > tolerance ||
                std::abs(qBlue(pa) - qBlue(pb)) > tolerance || std::abs(qAlpha(pa) - qAlpha(pb)) > tolerance)
                ++differ;
        }
    }
    return double(differ) / double(qint64(a.width()) * a.height());
}

static bool near(const QColor &a, const QColor &b, int tolerance = 3) {
    return std::abs(a.red() - b.red()) <= tolerance && std::abs(a.green() - b.green()) <= tolerance &&
           std::abs(a.blue() - b.blue()) <= tolerance && std::abs(a.alpha() - b.alpha()) <= tolerance;
}

static bool gpuAvailable() {
    bool used = false;
    draw(QSGRendererInterface::OpenGL, "import QtQuick 2.15\nItem {}", QSize(8, 8), &used);
    return used;
}

static const char sceneShapes[] = R"(
import QtQuick 2.15
Rectangle {
    color: "#203040"
    Rectangle { x: 10; y: 10; width: 60; height: 40; color: "#ff8000" }
    Rectangle { x: 80; y: 10; width: 60; height: 40; color: "#80ffffff"; radius: 8; border.width: 3; border.color: "navy" }
    Rectangle { x: 150; y: 10; width: 60; height: 40
                gradient: Gradient { GradientStop { position: 0; color: "white" } GradientStop { position: 1; color: "black" } } }
    Rectangle { x: 10; y: 60; width: 60; height: 40; color: "lime"; opacity: 0.5 }
    Item { x: 120; y: 80; rotation: 30
        Rectangle { width: 50; height: 30; color: "yellow" } }
    Text { x: 10; y: 110; text: "Nt on the GPU"; color: "white"; font.pixelSize: 18 }
    Image { x: 170; y: 110; width: 40; height: 30; source: "IMAGE" }
    Item { x: 160; y: 60; width: 30; height: 30; clip: true
        Rectangle { x: -10; y: -10; width: 30; height: 30; color: "red" } }
}
)";

static void testCompareScenes() {
    QByteArray qml(sceneShapes);
    qml.replace("IMAGE", QUrl::fromLocalFile(g_imagePath).toString().toUtf8());
    const QSize size(240, 150);
    bool usedRhi = false;
    const QImage gpu = draw(QSGRendererInterface::OpenGL, qml, size, &usedRhi);
    const QImage cpu = draw(QSGRendererInterface::Software, qml, size);
    CHECK(usedRhi);
    CHECK(gpu.size() == size && cpu.size() == size);
    const double d = difference(gpu, cpu, 8);
    std::printf("quick rhi: scene differs from software in %.2f%% of pixels\n", d * 100);
    CHECK(d < 0.02);
    // The plain rectangle, the rounded one's border, the gradient's ends and the clipped red square.
    CHECK(near(gpu.pixelColor(40, 30), QColor(0xff, 0x80, 0x00)));
    CHECK(near(gpu.pixelColor(81, 30), QColor(0, 0, 0x80), 8));
    CHECK(near(gpu.pixelColor(180, 11), QColor(255, 255, 255), 12));
    CHECK(near(gpu.pixelColor(165, 65), QColor(255, 0, 0)));
    CHECK(near(gpu.pixelColor(185, 85), QColor(0x20, 0x30, 0x40))); // outside the clip
    // Half of lime over the background.
    CHECK(near(gpu.pixelColor(40, 80), QColor(0x10, 0x98, 0x20), 4));
    // The image is a 4 by 4 of blue.
    CHECK(near(gpu.pixelColor(190, 125), QColor(0, 0, 255)));
}

static const char sceneFallbacks[] = R"(
import QtQuick 2.15
import QtQuick.Shapes 1.15
Rectangle {
    color: "white"
    Rectangle { x: 10; y: 10; width: 100; height: 100; color: "red" }
    Shape {
        ShapePath { fillColor: "blue"; strokeColor: "transparent"
            startX: 20; startY: 20
            PathLine { x: 90; y: 20 } PathLine { x: 90; y: 90 } PathLine { x: 20; y: 90 } PathLine { x: 20; y: 20 } }
    }
    Rectangle { x: 50; y: 50; width: 100; height: 30; color: "green" }
    Item { x: 170; y: 20; width: 50; height: 50; rotation: 45; clip: true
        Rectangle { width: 100; height: 100; color: "purple" } }
}
)";

static void testFallbacksKeepOrder() {
    const QSize size(240, 130);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickView view;
    load(view, sceneFallbacks, size);
    view.show();
    const QImage gpu = view.grabWindow().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    CHECK(view.rhi() != nullptr);
    auto *renderer = QQuickWindowPrivate::get(&view)->rhiRenderer.get();
    // The shape has bounds, so it is a picture of its own; the rotated clip is painted with QPainter.
    CHECK(renderer && renderer->lastStats().segments >= 1 &&
          renderer->lastStats().rasterized + renderer->lastStats().cached >= 1);
    // Red under the blue shape, which is under the green rectangle.
    CHECK(near(gpu.pixelColor(15, 15), QColor(255, 0, 0)));
    CHECK(near(gpu.pixelColor(30, 30), QColor(0, 0, 255)));
    CHECK(near(gpu.pixelColor(70, 60), QColor(0, 128, 0)));
    CHECK(near(gpu.pixelColor(120, 60), QColor(0, 128, 0)));
    // The rotated clip shows a diamond of purple, with white at the corners of its box.
    CHECK(near(gpu.pixelColor(195, 45), QColor(128, 0, 128)));
    CHECK(near(gpu.pixelColor(166, 16), QColor(255, 255, 255)));
    const QImage cpu = draw(QSGRendererInterface::Software, sceneFallbacks, size);
    const double d = difference(gpu, cpu, 8);
    std::printf("quick rhi: fallbacks differ from software in %.2f%% of pixels\n", d * 100);
    CHECK(d < 0.01);
}

static void testGeometryMaterials() {
    const QSize size(240, 80);
    const char qml[] = "import QtQuick 2.15\nRectangle { color: \"white\" }";
    const QImage gpu = draw(QSGRendererInterface::OpenGL, qml, size, nullptr, true);
    const QImage cpu = draw(QSGRendererInterface::Software, qml, size, nullptr, true);
    CHECK(near(gpu.pixelColor(20, 20), QColor(255, 0, 0)));
    CHECK(near(gpu.pixelColor(65, 65), QColor(255, 255, 255))); // beyond the triangle's edge
    CHECK(near(gpu.pixelColor(120, 40), QColor(0, 0, 255)));
    CHECK(near(gpu.pixelColor(200, 40), QColor(0, 200, 0)));
    const double d = difference(gpu, cpu, 8);
    std::printf("quick rhi: geometry differs from software in %.2f%% of pixels\n", d * 100);
    CHECK(d < 0.01);
}

static void testBatching() {
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickView view;
    load(view, R"(
import QtQuick 2.15
Rectangle {
    color: "black"
    Grid { columns: 10; spacing: 2
        Repeater { model: 50; Rectangle { width: 10; height: 10; color: Qt.rgba(index / 50, 0.5, 1 - index / 50, 1) } } }
}
)",
         QSize(120, 60));
    view.show();
    view.grabWindow();
    auto *renderer = QQuickWindowPrivate::get(&view)->rhiRenderer.get();
    CHECK(renderer != nullptr);
    if (!renderer)
        return;
    const auto &stats = renderer->lastStats();
    // The background and 50 rectangles: plain fills, drawn as triangles in one draw call.
    CHECK(stats.solidFills == 51);
    CHECK(stats.drawCalls == 1);
    CHECK(stats.vertices == 51 * 6);
    CHECK(stats.rasterized == 0 && stats.segments == 0);
}

static void testCulling() {
    // A clipped column of 20 rows, 2 of them in sight: the rows out of sight are passed over, as in software.
    const QByteArray qml = R"(
import QtQuick 2.15
Rectangle {
    color: "white"
    Item { width: 100; height: 50; clip: true
        Column { Repeater { model: 20; Rectangle { width: 100; height: 25; color: index % 2 ? "red" : "blue"
                                                   Text { text: index; color: "white" } } } } }
}
)";
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickView view;
    load(view, qml, QSize(120, 60));
    view.show();
    const QImage gpu = view.grabWindow().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    auto *renderer = QQuickWindowPrivate::get(&view)->rhiRenderer.get();
    CHECK(renderer && renderer->lastStats().culled >= 15);
    CHECK(near(gpu.pixelColor(90, 10), QColor(0, 0, 255)));
    CHECK(near(gpu.pixelColor(90, 40), QColor(255, 0, 0)));
    const double d = difference(gpu, draw(QSGRendererInterface::Software, qml, QSize(120, 60)), 2);
    CHECK(d < 0.001);
}

static void testCachedRasters() {
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickView view;
    QQuickItem *root = load(view, R"(
import QtQuick 2.15
Rectangle {
    color: "white"
    Text { objectName: "label"; x: 10; y: 10; text: "Hello"; font.pixelSize: 20 }
    Rectangle { objectName: "box"; x: 100; y: 10; width: 40; height: 40; radius: 10; color: "teal" }
}
)",
                            QSize(160, 60));
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *label = root->findChild<QQuickItem *>(QStringLiteral("label"));
    auto *box = root->findChild<QQuickItem *>(QStringLiteral("box"));
    view.show();
    const QImage first = view.grabWindow();
    auto *renderer = QQuickWindowPrivate::get(&view)->rhiRenderer.get();
    CHECK(renderer != nullptr && label && box);
    if (!renderer || !label || !box)
        return;
    // The text and the rounded rectangle, painted for this grab or for the frame that showing the window drew.
    CHECK(renderer->lastStats().rasterized + renderer->lastStats().cached == 2);
    view.grabWindow();
    CHECK(renderer->lastStats().rasterized == 0 && renderer->lastStats().cached == 2);
    // Moving by whole pixels and fading reuse the pictures; new text paints the text again.
    label->setX(30);
    box->setOpacity(0.5);
    const QImage moved = view.grabWindow();
    CHECK(renderer->lastStats().rasterized == 0 && renderer->lastStats().cached == 2);
    label->setProperty("text", QStringLiteral("World"));
    view.grabWindow();
    CHECK(renderer->lastStats().rasterized == 1 && renderer->lastStats().cached == 1);
    // A moved picture is the same picture: the text's pixels move with it.
    bool same = true;
    for (int y = 10; y < 40; ++y)
        for (int x = 10; x < 60; ++x)
            same = same && first.pixel(x, y) == moved.pixel(x + 20, y);
    CHECK(same);
    // Scaling paints again, at the new scale.
    box->setScale(2);
    view.grabWindow();
    CHECK(renderer->lastStats().rasterized == 1);
    // A cached text drawn at the same place matches software.
    const QByteArray text = "import QtQuick 2.15\nRectangle { color: \"white\"; Text { x: 5; y: 5; text: \"Quick\"; "
                            "font.pixelSize: 24; color: \"#333\" } }";
    const double d = difference(draw(QSGRendererInterface::OpenGL, text, QSize(100, 40)),
                                draw(QSGRendererInterface::Software, text, QSize(100, 40)), 2);
    CHECK(d < 0.001);
}

// A shape says where it paints, its strokes included: it is drawn into a texture of its own and kept while it does not
// change, not painted into a window-sized picture every frame, and nothing of a wide stroke is cut off.
static void testShapeBounds() {
    const QByteArray scene = R"(
import QtQuick 2.15
import QtQuick.Shapes 1.15
Rectangle {
    color: "white"
    Shape {
        objectName: "arc"
        ShapePath { fillColor: "transparent"; strokeColor: "navy"; strokeWidth: 16; capStyle: ShapePath.RoundCap
            PathAngleArc { centerX: 50; centerY: 50; radiusX: 30; radiusY: 30; startAngle: 135; sweepAngle: 270 } }
        ShapePath { fillColor: "transparent"; strokeColor: "darkred"; strokeWidth: 10; joinStyle: ShapePath.MiterJoin
            startX: 110; startY: 80
            PathLine { x: 130; y: 20 } PathLine { x: 150; y: 80 } }
    }
}
)";
    const QSize size(170, 100);
    const double d = difference(draw(QSGRendererInterface::OpenGL, scene, size),
                                draw(QSGRendererInterface::Software, scene, size), 2);
    CHECK(d < 0.001);

    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickView view;
    QQuickItem *root = load(view, scene, size);
    CHECK(root != nullptr);
    if (!root)
        return;
    view.show();
    view.grabWindow();
    auto *renderer = QQuickWindowPrivate::get(&view)->rhiRenderer.get();
    CHECK(renderer != nullptr);
    if (!renderer)
        return;
    CHECK(renderer->lastStats().segments == 0);
    view.grabWindow();
    CHECK(renderer->lastStats().segments == 0 && renderer->lastStats().rasterized == 0 &&
          renderer->lastStats().cached == 1);

    // A shape that moves by fractions of a pixel (a flicked page) keeps its texture, moving or at rest: it is drawn
    // to the nearest whole pixel.
    auto *arc = root->findChild<QQuickItem *>(QStringLiteral("arc"));
    CHECK(arc != nullptr);
    if (!arc)
        return;
    arc->setY(2.25);
    view.grabWindow();
    arc->setY(4.5);
    const QImage moving = view.grabWindow();
    CHECK(renderer->lastStats().rasterized == 0 && renderer->lastStats().cached == 1);
    // The arc's stroke went down with it: its bottom-left cap, once at y 71, is now near y 75.
    CHECK(near(moving.pixelColor(29, 76), QColor(0, 0, 128)));
    view.grabWindow();
    CHECK(renderer->lastStats().rasterized == 0 && renderer->lastStats().cached == 1);
    // A change of what it draws paints it again.
    arc->setScale(1.5);
    view.grabWindow();
    CHECK(renderer->lastStats().rasterized == 1);
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void testSwapChain() {
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQuickView view;
    QQuickItem *root = load(view, "import QtQuick 2.15\nRectangle { color: \"orange\" }", QSize(64, 48));
    CHECK(root != nullptr);
    // Grabbed before it is shown, the window is painted in software, with no OpenGL.
    const QImage hidden = view.grabWindow();
    CHECK(view.rhi() == nullptr && near(hidden.pixelColor(5, 5), QColor(255, 165, 0)));
    int swapped = 0;
    QObject::connect(&view, &QQuickWindow::frameSwapped, [&swapped] { ++swapped; });
    view.show();
    for (int i = 0; i < 50 && swapped == 0; ++i)
        wait(10);
    CHECK(swapped > 0);
    CHECK(view.rhi() != nullptr && view.swapChain() != nullptr);
    CHECK(view.rendererInterface()->graphicsApi() == QSGRendererInterface::OpenGL);
    CHECK(view.rendererInterface()->getResource(&view, QSGRendererInterface::RhiResource) == view.rhi());
    CHECK(view.rendererInterface()->getResource(&view, QSGRendererInterface::RhiSwapchainResource) == view.swapChain());
    CHECK(view.rendererInterface()->getResource(&view, QSGRendererInterface::OpenGLContextResource) != nullptr);
    if (view.swapChain())
        CHECK(view.swapChain()->currentPixelSize() == QSize(64, 48));
    // A resized window resizes the swap chain with its next frame.
    view.resize(80, 40);
    const int before = swapped;
    for (int i = 0; i < 50 && swapped == before; ++i)
        wait(10);
    CHECK(swapped > before);
    if (view.swapChain())
        CHECK(view.swapChain()->currentPixelSize() == QSize(80, 40));
    // Without persistent graphics, hiding lets the GPU resources go.
    view.setPersistentGraphics(false);
    view.hide();
    CHECK(view.rhi() == nullptr && view.swapChain() == nullptr);
}

static void testSoftware() {
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    QQuickView view;
    load(view, "import QtQuick 2.15\nRectangle { color: \"red\" }", QSize(20, 20));
    view.show();
    const QImage image = view.grabWindow();
    CHECK(view.rhi() == nullptr && view.swapChain() == nullptr);
    CHECK(view.rendererInterface()->graphicsApi() == QSGRendererInterface::Software);
    CHECK(near(image.pixelColor(10, 10), QColor(255, 0, 0)));
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    g_imagePath = dir.path() + QStringLiteral("/blue.png");
    QImage blue(4, 4, QImage::Format_ARGB32);
    blue.fill(QColor(0, 0, 255));
    CHECK(blue.save(g_imagePath));

    testSoftware();
    if (!gpuAvailable()) {
        std::printf("quick rhi: GPU parts skipped, no OpenGL\n");
    } else {
        testCompareScenes();
        testFallbacksKeepOrder();
        testGeometryMaterials();
        testBatching();
        testCulling();
        testCachedRasters();
        testShapeBounds();
        testSwapChain();
    }
    std::printf("quick rhi: %s\n", g_failures ? "FAILED" : "all checks passed");
    return g_failures ? 1 : 0;
}
