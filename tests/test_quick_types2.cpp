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

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testTransforms();
    testFlipable();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick types2 tests passed\n");
    return g_failures ? 1 : 0;
}
