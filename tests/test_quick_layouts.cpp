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
    // A layout inside a layout grows as far as its items can: here in width only.
    CHECK(geometry(root.get(), "inner") == QRectF(55, 45, 140, 10));
    CHECK(geometry(root.get(), "x").width() == 140);
}

// Lays out `items` in a layout of the type and properties `layout`, and compares the geometries of the items with
// `expected`, which was measured in Qt 6.10, to the pixel.
static bool laysOut(const char *layout, const QByteArray &items, const QList<QRectF> &expected) {
    QQmlEngine engine;
    const QByteArray qml = QByteArray("import QtQuick\nimport QtQuick.Layouts\n") + layout + "\n" + items + "\n}";
    std::unique_ptr<QObject> root(make(engine, qml.constData()));
    auto *item = qobject_cast<QQuickItem *>(root.get());
    if (!item)
        return false;
    const QList<QQuickItem *> children = item->childItems();
    bool ok = children.size() == expected.size();
    for (qsizetype i = 0; i < children.size() && ok; ++i) {
        const QQuickItem *c = children[i];
        const QRectF &e = expected[i];
        ok = std::abs(c->x() - e.x()) <= 1 && std::abs(c->y() - e.y()) <= 1 && std::abs(c->width() - e.width()) <= 1 &&
             std::abs(c->height() - e.height()) <= 1;
    }
    if (!ok)
        for (const QQuickItem *c : children)
            std::printf("  %g,%g %gx%g\n", c->x(), c->y(), c->width(), c->height());
    return ok;
}

static void testNestedLimits() {
    const char *column = "ColumnLayout { width: 300; height: 300; spacing: 0";
    const char *row = "RowLayout { width: 300; height: 30; spacing: 0";
    const char *filler = "Item { implicitWidth: 50; implicitHeight: 50; Layout.fillHeight: true }";
    const auto above = [&](const char *inner) { return QByteArray(inner) + filler; };
    // A row of items that do not fill keeps its height, also if it says that it fills.
    CHECK(laysOut(column, above("RowLayout { Item { implicitWidth: 50; implicitHeight: 30 } }"),
                  {QRectF(0, 0, 50, 30), QRectF(0, 30, 50, 270)}));
    CHECK(laysOut(column,
                  above("RowLayout { Layout.fillHeight: true; Item { implicitWidth: 50; implicitHeight: 30 } }"),
                  {QRectF(0, 0, 50, 30), QRectF(0, 30, 50, 270)}));
    // Through more levels, and in a grid.
    CHECK(laysOut(column, above("RowLayout { ColumnLayout { Item { implicitWidth: 50; implicitHeight: 30 } } }"),
                  {QRectF(0, 0, 50, 30), QRectF(0, 30, 50, 270)}));
    CHECK(laysOut(column,
                  above("GridLayout { columns: 2; columnSpacing: 0; rowSpacing: 0; Item { implicitWidth: 50; "
                        "implicitHeight: 30 } Item { implicitWidth: 70; implicitHeight: 40 } Item { implicitWidth: "
                        "60; implicitHeight: 20 } }"),
                  {QRectF(0, 0, 130, 60), QRectF(0, 60, 50, 240)}));
    // As far as its items can grow, with their margins, or to its own maximum.
    CHECK(laysOut(column,
                  above("RowLayout { Item { implicitWidth: 50; implicitHeight: 30; Layout.fillHeight: true; "
                        "Layout.maximumHeight: 70 } }"),
                  {QRectF(0, 0, 50, 70), QRectF(0, 70, 50, 230)}));
    CHECK(laysOut(column,
                  above("RowLayout { Layout.margins: 5; Item { implicitWidth: 50; implicitHeight: 30; "
                        "Layout.margins: 7 } }"),
                  {QRectF(5, 5, 64, 44), QRectF(0, 54, 50, 246)}));
    CHECK(laysOut(column,
                  above("RowLayout { Layout.maximumHeight: 100; Item { implicitWidth: 50; implicitHeight: 30 } }"),
                  {QRectF(0, 0, 50, 100), QRectF(0, 100, 50, 200)}));
    // A stack and an empty layout take any size.
    CHECK(laysOut(column, above("StackLayout { Item { implicitWidth: 50; implicitHeight: 30 } }"),
                  {QRectF(0, 0, 300, 113), QRectF(0, 113, 50, 187)}));
    CHECK(laysOut(column, above("RowLayout { }"), {QRectF(0, 0, 300, 5), QRectF(0, 5, 50, 295)}));
    // Items that do not fill do not shrink, unless the layout may be smaller.
    const char *wide = "Item { implicitWidth: 250; implicitHeight: 30; Layout.fillWidth: true }";
    CHECK(laysOut(row, QByteArray("RowLayout { Item { implicitWidth: 250; implicitHeight: 30 } }") + wide,
                  {QRectF(0, 0, 250, 30), QRectF(250, 0, 50, 30)}));
    CHECK(laysOut(
        row, QByteArray("RowLayout { Layout.minimumWidth: 0; Item { implicitWidth: 250; implicitHeight: 30 } }") + wide,
        {QRectF(0, 0, 150, 30), QRectF(150, 0, 150, 30)}));
}

static void testGrowth() {
    const char *row = "RowLayout { width: 360; height: 30; spacing: 0";
    const auto item = [](int width, const char *more = "") {
        return QByteArray("Item { implicitHeight: 30; implicitWidth: ") + QByteArray::number(width) + "; " + more +
               " }\n";
    };
    const auto widths = [](std::initializer_list<qreal> sizes) {
        QList<QRectF> rects;
        qreal x = 0;
        for (qreal w : sizes) {
            rects.append(QRectF(x, 0, w, 30));
            x += w;
        }
        return rects;
    };
    const char *fill = "Layout.fillWidth: true";
    const char *fill0 = "Layout.fillWidth: true; Layout.horizontalStretchFactor: 0";
    const char *fill1 = "Layout.fillWidth: true; Layout.horizontalStretchFactor: 1";
    const char *fill2 = "Layout.fillWidth: true; Layout.horizontalStretchFactor: 2";
    // In proportion to the preferred sizes, or by the stretch factors.
    CHECK(laysOut(row, item(60, fill) + item(150, fill), widths({103, 257})));
    CHECK(laysOut(row, item(90, fill1) + item(90, fill2), widths({126, 234})));
    CHECK(laysOut(row, item(60, fill1) + item(150, fill1), widths({163, 197})));
    CHECK(laysOut(row, item(90, fill0) + item(90, fill1), widths({90, 270})));
    CHECK(laysOut(row, item(90, fill) + item(90, fill1), widths({90, 270})));
    // Once the item with a factor is at its maximum, the item without one grows.
    CHECK(laysOut(row,
                  item(60, "Layout.fillWidth: true; Layout.horizontalStretchFactor: 1; Layout.maximumWidth: 100") +
                      item(60, fill),
                  widths({100, 260})));
    // Shrinking keeps to the minimum sizes and ignores the factors.
    CHECK(laysOut(row, item(300, "Layout.minimumWidth: 200") + item(100, fill), widths({300, 60})));
    CHECK(laysOut(row, item(300, fill1) + item(300, fill2), widths({180, 180})));
    // Space that no item fills goes to the cells, and the items are aligned in them.
    CHECK(laysOut(row, item(50) + item(50), {QRectF(0, 0, 50, 30), QRectF(180, 0, 50, 30)}));
    CHECK(laysOut(row, item(30) + item(60, "Layout.alignment: Qt.AlignRight"),
                  {QRectF(0, 0, 30, 30), QRectF(300, 0, 60, 30)}));
    // From right to left, the alignment is mirrored too.
    const char *mirrored = "RowLayout { width: 300; height: 30; spacing: 0; layoutDirection: Qt.RightToLeft";
    CHECK(laysOut(mirrored, item(50) + item(50), {QRectF(250, 0, 50, 30), QRectF(100, 0, 50, 30)}));
    CHECK(laysOut(mirrored, item(50) + item(50, "Layout.alignment: Qt.AlignRight"),
                  {QRectF(250, 0, 50, 30), QRectF(0, 0, 50, 30)}));
    // Cells of one size.
    CHECK(laysOut("RowLayout { width: 300; height: 30; spacing: 0; uniformCellSizes: true", item(50) + item(70, fill),
                  {QRectF(0, 0, 50, 30), QRectF(150, 0, 150, 30)}));
    // The rows and columns of a grid grow alike, and share what an item that spans them needs.
    const char *grid = "GridLayout { width: 300; height: 60; columns: 3; columnSpacing: 0; rowSpacing: 0";
    CHECK(laysOut(grid, item(300, "Layout.columnSpan: 3") + item(20, fill) + item(40, fill) + item(60, fill),
                  {QRectF(0, 0, 300, 30), QRectF(0, 30, 50, 30), QRectF(50, 30, 100, 30), QRectF(150, 30, 150, 30)}));
    CHECK(laysOut(grid, item(50) + item(100, "Layout.columnSpan: 2; Layout.fillWidth: true") + item(50),
                  {QRectF(0, 0, 50, 30), QRectF(50, 0, 250, 30), QRectF(0, 30, 50, 30)}));
    CHECK(laysOut("GridLayout { width: 300; height: 200; columns: 2; columnSpacing: 0; rowSpacing: 0",
                  item(50) + item(100) + item(20) + item(20),
                  {QRectF(0, 35, 50, 30), QRectF(100, 35, 100, 30), QRectF(0, 135, 20, 30), QRectF(100, 135, 20, 30)}));
}

// A change of what an inner layout allows reaches the outer one.
static void testNestedChange() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Layouts
ColumnLayout {
    width: 300; height: 300; spacing: 0
    property bool grows: false
    ColumnLayout {
        objectName: "middle"
        RowLayout { Item { implicitWidth: 50; implicitHeight: 50; Layout.fillHeight: grows } }
    }
    Item { objectName: "filler"; implicitWidth: 50; implicitHeight: 50; Layout.fillHeight: true }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(geometry(root.get(), "middle") == QRectF(0, 0, 50, 50));
    root->setProperty("grows", true);
    CHECK(geometry(root.get(), "middle") == QRectF(0, 0, 50, 150));
    CHECK(geometry(root.get(), "filler") == QRectF(0, 150, 50, 150));
    root->setProperty("grows", false);
    CHECK(geometry(root.get(), "middle") == QRectF(0, 0, 50, 50));
}

static void testGridImplicitSize() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Layouts
GridLayout {
    columns: 2; columnSpacing: 4; rowSpacing: 6
    Item { implicitWidth: 50; implicitHeight: 30 }
    Item { implicitWidth: 60; implicitHeight: 20 }
    Item { implicitWidth: 10; implicitHeight: 10 }
}
)"));
    auto *grid = qobject_cast<QQuickItem *>(root.get());
    CHECK(grid && grid->implicitWidth() == 114 && grid->implicitHeight() == 46);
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
    testNestedLimits();
    testGrowth();
    testNestedChange();
    testGridImplicitSize();
    testInWindow();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Qt Quick Layouts tests passed\n");
    return g_failures ? 1 : 0;
}
