// MIT License - see LICENSE
//
// Tests for Qt Quick Layouts on the offscreen platform: RowLayout and ColumnLayout sizes, fill, alignment and
// margins, GridLayout cells and spans, StackLayout, and a layout inside a window that relayouts on a resize.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>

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

static QQuickItem *child(QObject *root, const char *name) {
    return root ? root->findChild<QQuickItem *>(QString::fromLatin1(name)) : nullptr;
}

static QRectF geometry(QObject *root, const char *name) {
    QQuickItem *item = child(root, name);
    if (!item) {
        std::printf("  no item %s\n", name);
        return QRectF(-1, -1, -1, -1);
    }
    return QRectF(item->x(), item->y(), item->width(), item->height());
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void testRowLayout() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Layouts 1.15
RowLayout {
    objectName: "layout"; width: 300; height: 40; spacing: 10
    Rectangle { objectName: "a"; implicitWidth: 50; implicitHeight: 20 }
    Rectangle { objectName: "b"; Layout.fillWidth: true; Layout.fillHeight: true; implicitWidth: 20 }
    Rectangle { objectName: "c"; Layout.preferredWidth: 40; implicitHeight: 10; Layout.alignment: Qt.AlignBottom }
}
)"));
    CHECK(root != nullptr);
    // 300 wide, 2 gaps of 10: a takes 50, c takes 40, b fills the 190 that is left.
    CHECK(geometry(root.get(), "a") == QRectF(0, 10, 50, 20));
    CHECK(geometry(root.get(), "b") == QRectF(60, 0, 190, 40));
    CHECK(geometry(root.get(), "c") == QRectF(260, 30, 40, 10));
    QQuickItem *layout = child(root.get(), "layout");
    if (!layout)
        layout = qobject_cast<QQuickItem *>(root.get());
    CHECK(layout && layout->implicitWidth() == 130);
    CHECK(layout && layout->implicitHeight() == 20);

    // Hiding an item takes it out of the layout.
    if (QQuickItem *a = child(root.get(), "a"))
        a->setVisible(false);
    CHECK(geometry(root.get(), "b") == QRectF(0, 0, 250, 40));
}

static void testColumnLayout() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Layouts 1.15
Item {
    ColumnLayout {
        objectName: "layout"; spacing: 4
        Rectangle { objectName: "a"; implicitWidth: 60; implicitHeight: 20 }
        Rectangle { objectName: "b"; implicitWidth: 30; implicitHeight: 10; Layout.fillWidth: true
                    Layout.topMargin: 6 }
        Rectangle { objectName: "c"; implicitWidth: 20; implicitHeight: 10; Layout.alignment: Qt.AlignHCenter }
    }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *layout = child(root.get(), "layout");
    CHECK(layout != nullptr);
    if (!layout)
        return;
    // The layout takes its implicit size: widest item, heights plus gaps and margins.
    CHECK(layout->implicitWidth() == 60);
    CHECK(layout->implicitHeight() == 20 + 4 + 6 + 10 + 4 + 10);
    CHECK(layout->width() == 60 && layout->height() == 54);
    CHECK(geometry(root.get(), "a") == QRectF(0, 0, 60, 20));
    CHECK(geometry(root.get(), "b") == QRectF(0, 30, 60, 10));
    CHECK(geometry(root.get(), "c") == QRectF(20, 44, 20, 10));
}

static void testGridLayout() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Layouts 1.15
GridLayout {
    columns: 2; columnSpacing: 0; rowSpacing: 0; width: 200; height: 60
    Rectangle { objectName: "a"; implicitWidth: 50; implicitHeight: 20 }
    Rectangle { objectName: "b"; implicitWidth: 30; implicitHeight: 20; Layout.fillWidth: true }
    Rectangle { objectName: "c"; implicitWidth: 40; implicitHeight: 20; Layout.columnSpan: 2
                Layout.fillWidth: true; Layout.fillHeight: true }
}
)"));
    CHECK(root != nullptr);
    CHECK(geometry(root.get(), "a").topLeft() == QPointF(0, 0));
    CHECK(geometry(root.get(), "a").width() == 50);
    CHECK(geometry(root.get(), "b") == QRectF(50, 0, 150, 20));
    CHECK(geometry(root.get(), "c") == QRectF(0, 20, 200, 40));
}

static void testStackLayout() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Layouts 1.15
StackLayout {
    objectName: "stack"; width: 100; height: 50; currentIndex: 1
    Rectangle { objectName: "a" }
    Rectangle { objectName: "b" }
    Rectangle { objectName: "c" }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(root->property("count").toInt() == 3);
    QQuickItem *a = child(root.get(), "a");
    QQuickItem *b = child(root.get(), "b");
    CHECK(a && !a->isVisible());
    CHECK(b && b->isVisible());
    CHECK(geometry(root.get(), "b") == QRectF(0, 0, 100, 50));
    root->setProperty("currentIndex", 2);
    CHECK(b && !b->isVisible());
    QQuickItem *c = child(root.get(), "c");
    CHECK(c && c->isVisible() && c->width() == 100);
}

static void testNestedLayout() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Layouts 1.15
RowLayout {
    width: 200; height: 100; spacing: 0
    Rectangle { implicitWidth: 50; implicitHeight: 10 }
    ColumnLayout {
        objectName: "inner"; Layout.margins: 5
        Rectangle { objectName: "x"; implicitWidth: 10; implicitHeight: 10; Layout.fillWidth: true }
    }
}
)"));
    CHECK(root != nullptr);
    // A layout inside a layout fills its cell, also once it has attached properties of its own.
    CHECK(geometry(root.get(), "inner") == QRectF(55, 5, 140, 90));
    CHECK(geometry(root.get(), "x").width() == 140);
}

static void testInWindow() {
    QQuickView view;
    QQmlComponent component(view.engine());
    component.setData(QByteArray(R"(
import QtQuick 2.15
import QtQuick.Layouts 1.15
RowLayout {
    spacing: 0
    Rectangle { objectName: "a"; implicitWidth: 40; Layout.fillHeight: true }
    Rectangle { objectName: "b"; Layout.fillWidth: true; Layout.fillHeight: true }
}
)"),
                      QUrl(QStringLiteral("file:///window.qml")));
    auto *root = qobject_cast<QQuickItem *>(component.create());
    CHECK(root != nullptr);
    if (!root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return;
    }
    root->setParentItem(view.contentItem());
    root->setSize(QSizeF(200, 100));
    view.resize(200, 100);
    view.show();
    wait(50);
    CHECK(geometry(root, "b") == QRectF(40, 0, 160, 100));
    root->setWidth(300);
    wait(50);
    CHECK(geometry(root, "b") == QRectF(40, 0, 260, 100));
    delete root;
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testRowLayout();
    testColumnLayout();
    testGridLayout();
    testStackLayout();
    testNestedLayout();
    testInWindow();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Qt Quick Layouts tests passed\n");
    return g_failures ? 1 : 0;
}
