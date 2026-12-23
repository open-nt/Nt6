// MIT License - see LICENSE
//
// Tests for TableView and TreeView of Nt Quick on the offscreen platform: cells laid out with spacing and size
// providers, delegates made only for the visible cells, scrolling, model changes, roles and required properties,
// positioning, selection and the current cell with the mouse and the keys, resizing by dragging, views kept in
// step with syncView and with a HorizontalHeaderView, editing with TableView.editDelegate; TreeView's expanding
// and collapsing over a QStandardItemModel, its keys and model changes under expanded rows, and the indicator of
// TreeViewDelegate.
#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qitemselectionmodel.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qstandarditemmodel.h>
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

static QVariant prop(const QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static qreal real(const QObject *o, const char *name) { return prop(o, name).toReal(); }

static bool near(qreal a, qreal b, qreal tolerance = 0.5) { return std::abs(a - b) <= tolerance; }

static QQuickItem *itemAtCell(QObject *view, int column, int row) {
    QQuickItem *item = nullptr;
    if (view)
        QMetaObject::invokeMethod(view, "itemAtCell", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, column),
                                  Q_ARG(int, row));
    return item;
}

[[maybe_unused]] static QModelIndex viewIndex(QObject *view, int row, int column) {
    QModelIndex index;
    if (view)
        QMetaObject::invokeMethod(view, "index", Q_RETURN_ARG(QModelIndex, index), Q_ARG(int, row), Q_ARG(int, column));
    return index;
}

// Calls a function declared in the QML of `root`.
static QJSValue callJs(QQmlEngine &engine, QObject *root, const char *function, const QJSValueList &args = {}) {
    if (!root)
        return {};
    QJSValue self = engine.newQObject(root);
    return self.property(QString::fromLatin1(function)).call(args);
}

// The delegates a view shows: its content item's visible children named "cell".
static int liveCells(QQuickItem *view) {
    QQuickItem *content = view ? prop(view, "contentItem").value<QQuickItem *>() : nullptr;
    int n = 0;
    if (content)
        for (QQuickItem *child : content->childItems())
            if (child->isVisible() && child->objectName() == QLatin1String("cell"))
                ++n;
    return n;
}

[[maybe_unused]] static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static quint64 g_eventTime = 1000;

static void mouse(QWindow *window, QEvent::Type type, QPointF pos, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, pos, pos, button, buttons, modifiers);
    event.setTimestamp(g_eventTime);
    g_eventTime += 16;
    QCoreApplication::sendEvent(window, &event);
}

[[maybe_unused]] static void click(QWindow *window, QPointF pos, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
    mouse(window, QEvent::MouseButtonPress, pos, modifiers);
    mouse(window, QEvent::MouseButtonRelease, pos, modifiers);
    g_eventTime += 400; // not a double click
}

[[maybe_unused]] static void doubleClick(QWindow *window, QPointF pos) {
    mouse(window, QEvent::MouseButtonPress, pos);
    mouse(window, QEvent::MouseButtonRelease, pos);
    mouse(window, QEvent::MouseButtonDblClick, pos);
    mouse(window, QEvent::MouseButtonRelease, pos);
    g_eventTime += 400;
}

// Drags from `from` to `to` in four steps, holding still before the release so that it does not flick.
[[maybe_unused]] static void drag(QWindow *window, QPointF from, QPointF to) {
    mouse(window, QEvent::MouseButtonPress, from);
    for (int i = 1; i <= 4; ++i)
        mouse(window, QEvent::MouseMove, from + (to - from) * (i / 4.0));
    g_eventTime += 200;
    mouse(window, QEvent::MouseButtonRelease, to);
}

[[maybe_unused]] static void key(QWindow *window, int k, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                                 const QString &text = {}) {
    QKeyEvent press(QEvent::KeyPress, k, modifiers, text);
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, k, modifiers, text);
    QCoreApplication::sendEvent(window, &release);
}

static std::unique_ptr<QQuickView> show(QQmlEngine &engine, const char *qml, QQuickItem **root) {
    auto view = std::make_unique<QQuickView>(&engine, nullptr);
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///view.qml")));
    *root = qobject_cast<QQuickItem *>(component.create());
    if (!*root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return view;
    }
    (*root)->setParentItem(view->contentItem());
    (*root)->setParent(view->contentItem()); // deleted with the view
    view->resize(static_cast<int>((*root)->width()), static_cast<int>((*root)->height()));
    view->show();
    return view;
}

// A table of `rows` by `columns` whose cells read "r,c" in the display role.
static std::unique_ptr<QStandardItemModel> tableModel(int rows, int columns) {
    auto model = std::make_unique<QStandardItemModel>(rows, columns);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c)
            model->setItem(r, c, new QStandardItem(QStringLiteral("%1,%2").arg(r).arg(c)));
    for (int c = 0; c < columns; ++c)
        model->setHeaderData(c, Qt::Horizontal, QStringLiteral("H%1").arg(c));
    return model;
}

[[maybe_unused]] static QQuickItem *find(QQuickItem *root, const char *name) {
    return root ? root->findChild<QQuickItem *>(QString::fromLatin1(name)) : nullptr;
}

static void testLayout() {
    QQmlEngine engine;
    auto model = tableModel(100, 20);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
TableView {
    width: 250; height: 100
    rowSpacing: 2; columnSpacing: 4
    model: tableModel
    delegate: Rectangle {
        objectName: "cell"
        implicitWidth: 50; implicitHeight: 20
        property string label: display
        property int r: row
        property int c: column
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(prop(root, "rows").toInt() == 100);
    CHECK(prop(root, "columns").toInt() == 20);
    QQuickItem *cell = itemAtCell(root, 2, 3);
    CHECK(cell && near(cell->x(), 2 * 54) && near(cell->y(), 3 * 22));
    CHECK(cell && near(cell->width(), 50) && near(cell->height(), 20));
    CHECK(prop(cell, "label").toString() == QLatin1String("3,2"));
    CHECK(prop(cell, "r").toInt() == 3 && prop(cell, "c").toInt() == 2);
    CHECK(near(real(root, "contentWidth"), 20 * 54 - 4));
    CHECK(near(real(root, "contentHeight"), 100 * 22 - 2));
    // Only the visible cells and a row and a column around them are made: 5 columns by 5 rows show.
    CHECK(prop(root, "topRow").toInt() == 0 && prop(root, "bottomRow").toInt() == 4);
    CHECK(prop(root, "leftColumn").toInt() == 0 && prop(root, "rightColumn").toInt() == 4);
    CHECK(liveCells(root) == 6 * 6);
    CHECK(itemAtCell(root, 10, 10) == nullptr);

    // Scrolling loads the cells that come into view and puts away those that leave.
    root->setProperty("contentY", 22 * 50);
    root->setProperty("contentX", 54 * 10);
    CHECK(prop(root, "topRow").toInt() == 50);
    CHECK(prop(root, "leftColumn").toInt() == 10);
    CHECK(itemAtCell(root, 0, 0) == nullptr);
    QQuickItem *far = itemAtCell(root, 11, 51);
    CHECK(far && prop(far, "label").toString() == QLatin1String("51,11"));
    CHECK(liveCells(root) <= 7 * 7);
    CHECK(prop(root, "isRowLoaded").isValid() == false);
    bool loaded = false;
    QMetaObject::invokeMethod(root, "isRowLoaded", Q_RETURN_ARG(bool, loaded), Q_ARG(int, 52));
    CHECK(loaded);
    QMetaObject::invokeMethod(root, "isColumnLoaded", Q_RETURN_ARG(bool, loaded), Q_ARG(int, 2));
    CHECK(!loaded);

    // cellAtPosition() looks in the content.
    QPoint at;
    QMetaObject::invokeMethod(root, "cellAtPosition", Q_RETURN_ARG(QPoint, at),
                              Q_ARG(QPointF, QPointF(54 * 11 + 10, 22 * 51 + 5)), Q_ARG(bool, false));
    CHECK(at == QPoint(11, 51));
    // In the spacing, a cell is found only with includeSpacing.
    QMetaObject::invokeMethod(root, "cellAtPosition", Q_RETURN_ARG(QPoint, at),
                              Q_ARG(QPointF, QPointF(54 * 11 + 51, 22 * 51 + 5)), Q_ARG(bool, false));
    CHECK(at == QPoint(-1, -1));
    QMetaObject::invokeMethod(root, "cellAtPosition", Q_RETURN_ARG(QPoint, at),
                              Q_ARG(QPointF, QPointF(54 * 11 + 51, 22 * 51 + 5)), Q_ARG(bool, true));
    CHECK(at == QPoint(11, 51));
}

static void testProviders() {
    QQmlEngine engine;
    auto model = tableModel(10, 6);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
TableView {
    width: 400; height: 300
    model: tableModel
    property int wide: 80
    columnWidthProvider: function(column) { return column === 1 ? 0 : (column === 2 ? wide : -1) }
    rowHeightProvider: (row) => row === 3 ? 0 : undefined
    delegate: Rectangle { objectName: "cell"; implicitWidth: 40; implicitHeight: 25 }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    // Column 1 and row 3 are hidden; column 2 is as wide as the provider says; the rest take the delegate's size.
    CHECK(itemAtCell(root, 1, 0) == nullptr);
    CHECK(itemAtCell(root, 0, 3) == nullptr);
    QQuickItem *c2 = itemAtCell(root, 2, 0);
    CHECK(c2 && near(c2->x(), 40) && near(c2->width(), 80));
    QQuickItem *c3 = itemAtCell(root, 3, 4);
    CHECK(c3 && near(c3->x(), 120) && near(c3->y(), 75));
    CHECK(near(real(root, "contentWidth"), 40 + 80 + 3 * 40));
    CHECK(near(real(root, "contentHeight"), 9 * 25));
    qreal w = 0;
    QMetaObject::invokeMethod(root, "columnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 2));
    CHECK(near(w, 80));
    QMetaObject::invokeMethod(root, "implicitColumnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 2));
    CHECK(near(w, 40));

    // A provider whose value changes needs forceLayout().
    root->setProperty("wide", 60);
    QMetaObject::invokeMethod(root, "forceLayout");
    c3 = itemAtCell(root, 3, 4);
    CHECK(c3 && near(c3->x(), 100));

    // Without providers, setColumnWidth() and setRowHeight() decide; clearing goes back to the delegates.
    root->setProperty("columnWidthProvider", QVariant::fromValue(QJSValue()));
    root->setProperty("rowHeightProvider", QVariant::fromValue(QJSValue()));
    QMetaObject::invokeMethod(root, "setColumnWidth", Q_ARG(int, 0), Q_ARG(qreal, 70));
    QMetaObject::invokeMethod(root, "setRowHeight", Q_ARG(int, 1), Q_ARG(qreal, 0));
    QMetaObject::invokeMethod(root, "explicitColumnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 0));
    CHECK(near(w, 70));
    QMetaObject::invokeMethod(root, "explicitColumnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 3));
    CHECK(near(w, -1));
    QQuickItem *b = itemAtCell(root, 1, 2);
    CHECK(b && near(b->x(), 70) && near(b->y(), 25));
    CHECK(itemAtCell(root, 0, 1) == nullptr);
    QMetaObject::invokeMethod(root, "clearColumnWidths");
    QMetaObject::invokeMethod(root, "clearRowHeights");
    b = itemAtCell(root, 1, 2);
    CHECK(b && near(b->x(), 40) && near(b->y(), 50));
}

static void testModels() {
    QQmlEngine engine;
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
Item {
    width: 300; height: 200
    TableView {
        objectName: "array"; width: 100; height: 200
        model: ["alpha", "beta", "gamma"]
        delegate: Text { objectName: "cell"; implicitWidth: 100; implicitHeight: 20; text: index + ":" + modelData + ":" + display }
    }
    TableView {
        objectName: "number"; x: 100; width: 100; height: 200
        model: 4
        delegate: Text { objectName: "cell"; implicitWidth: 100; implicitHeight: 20; text: modelData }
    }
    TableView {
        objectName: "list"; x: 200; width: 100; height: 200
        model: ListModel { id: lm; ListElement { name: "Bravo"; size: 2 } ListElement { name: "Charlie"; size: 3 } }
        delegate: Text {
            objectName: "cell"
            required property string name
            required property int size
            required property int row
            implicitWidth: 100; implicitHeight: 20
            text: row + " " + name + " " + size
        }
    }
    function addOne() { lm.append({ name: "Delta", size: 4 }) }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickItem *array = find(root, "array");
    QQuickItem *number = find(root, "number");
    QQuickItem *list = find(root, "list");
    CHECK(prop(array, "rows").toInt() == 3 && prop(array, "columns").toInt() == 1);
    CHECK(prop(itemAtCell(array, 0, 1), "text").toString() == QLatin1String("1:beta:beta"));
    CHECK(prop(number, "rows").toInt() == 4);
    CHECK(prop(itemAtCell(number, 0, 3), "text").toString() == QLatin1String("3"));
    CHECK(viewIndex(array, 2, 0).isValid() && viewIndex(array, 2, 0).data().toString() == QLatin1String("gamma"));
    CHECK(prop(list, "rows").toInt() == 2);
    CHECK(prop(itemAtCell(list, 0, 1), "text").toString() == QLatin1String("1 Charlie 3"));
    callJs(engine, root, "addOne");
    CHECK(prop(list, "rows").toInt() == 3);
    CHECK(prop(itemAtCell(list, 0, 2), "text").toString() == QLatin1String("2 Delta 4"));
    // A new array is a new model.
    array->setProperty("model", QStringList{QStringLiteral("one")});
    CHECK(prop(array, "rows").toInt() == 1);
    CHECK(prop(itemAtCell(array, 0, 0), "text").toString() == QLatin1String("0:one:one"));
    CHECK(itemAtCell(array, 0, 1) == nullptr);
}

static void testModelChanges() {
    QQmlEngine engine;
    auto model = tableModel(5, 3);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
TableView {
    width: 300; height: 300
    model: tableModel
    property int pooled: 0
    property int reused: 0
    delegate: Text {
        objectName: "cell"
        implicitWidth: 60; implicitHeight: 20
        text: display || ""
        TableView.onPooled: TableView.view.pooled++
        TableView.onReused: TableView.view.reused++
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(liveCells(root) == 15);
    model->insertRow(1, {new QStandardItem(QStringLiteral("new0")), new QStandardItem(QStringLiteral("new1")),
                         new QStandardItem(QStringLiteral("new2"))});
    CHECK(prop(root, "rows").toInt() == 6);
    CHECK(prop(itemAtCell(root, 1, 1), "text").toString() == QLatin1String("new1"));
    CHECK(prop(itemAtCell(root, 1, 2), "text").toString() == QLatin1String("1,1"));
    CHECK(liveCells(root) == 18);
    // Delegates are put in the pool and taken out again rather than made anew.
    CHECK(prop(root, "pooled").toInt() > 0 && prop(root, "reused").toInt() > 0);

    model->removeRows(0, 2);
    CHECK(prop(root, "rows").toInt() == 4);
    CHECK(prop(itemAtCell(root, 0, 0), "text").toString() == QLatin1String("1,0"));
    CHECK(liveCells(root) == 12);

    model->item(0, 2)->setText(QStringLiteral("changed"));
    CHECK(prop(itemAtCell(root, 2, 0), "text").toString() == QLatin1String("changed"));

    model->insertColumn(0, {new QStandardItem(QStringLiteral("x")), new QStandardItem(QStringLiteral("x")),
                            new QStandardItem(QStringLiteral("x")), new QStandardItem(QStringLiteral("x"))});
    CHECK(prop(root, "columns").toInt() == 4);
    CHECK(prop(itemAtCell(root, 0, 0), "text").toString() == QLatin1String("x"));
    CHECK(prop(itemAtCell(root, 3, 0), "text").toString() == QLatin1String("changed"));

    model->clear();
    CHECK(prop(root, "rows").toInt() == 0);
    CHECK(liveCells(root) == 0);
    CHECK(near(real(root, "contentHeight"), 0));

    // With reuseItems off, delegates that leave are deleted.
    root->setProperty("reuseItems", false);
    auto other = tableModel(2, 2);
    root->setProperty("model", QVariant::fromValue<QObject *>(other.get()));
    CHECK(liveCells(root) == 4);
    root->setProperty("model", QVariant());
    CHECK(liveCells(root) == 0);
}

static void testPositioning() {
    QQmlEngine engine;
    auto model = tableModel(100, 50);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
TableView {
    width: 200; height: 100
    model: tableModel
    delegate: Rectangle { objectName: "cell"; implicitWidth: 50; implicitHeight: 20 }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    const int alignLeftTop = Qt::AlignLeft | Qt::AlignTop;
    QMetaObject::invokeMethod(root, "positionViewAtCell", Q_ARG(QPointF, QPointF(10, 40)), Q_ARG(int, alignLeftTop),
                              Q_ARG(QPointF, QPointF()), Q_ARG(QRectF, QRectF()));
    CHECK(near(real(root, "contentX"), 500) && near(real(root, "contentY"), 800));
    CHECK(itemAtCell(root, 10, 40) != nullptr);
    CHECK(prop(root, "leftColumn").toInt() == 10 && prop(root, "topRow").toInt() == 40);
    // Centered.
    QMetaObject::invokeMethod(root, "positionViewAtCell", Q_ARG(QPointF, QPointF(20, 60)), Q_ARG(int, Qt::AlignCenter),
                              Q_ARG(QPointF, QPointF()), Q_ARG(QRectF, QRectF()));
    CHECK(near(real(root, "contentX"), 20 * 50 + 25 - 100) && near(real(root, "contentY"), 60 * 20 + 10 - 50));
    // Contain moves only as far as needed; nothing if the cell is in view.
    const int contain = 0x02000;
    QMetaObject::invokeMethod(root, "positionViewAtCell", Q_ARG(QPointF, QPointF(23, 63)), Q_ARG(int, contain),
                              Q_ARG(QPointF, QPointF()), Q_ARG(QRectF, QRectF()));
    CHECK(near(real(root, "contentX"), 24 * 50 - 200) && near(real(root, "contentY"), 64 * 20 - 100));
    const qreal x = real(root, "contentX");
    QMetaObject::invokeMethod(root, "positionViewAtCell", Q_ARG(QPointF, QPointF(22, 62)), Q_ARG(int, contain),
                              Q_ARG(QPointF, QPointF()), Q_ARG(QRectF, QRectF()));
    CHECK(near(real(root, "contentX"), x));
    // A row alone leaves contentX; the end is clamped to the content.
    QMetaObject::invokeMethod(root, "positionViewAtRow", Q_ARG(int, 99), Q_ARG(int, int(Qt::AlignTop)), Q_ARG(qreal, 0),
                              Q_ARG(QRectF, QRectF()));
    CHECK(near(real(root, "contentY"), 2000 - 100) && near(real(root, "contentX"), x));
    QMetaObject::invokeMethod(root, "positionViewAtColumn", Q_ARG(int, 0), Q_ARG(int, int(Qt::AlignLeft)),
                              Q_ARG(qreal, 0), Q_ARG(QRectF, QRectF()));
    CHECK(near(real(root, "contentX"), 0) && near(real(root, "contentY"), 1900));
}

static void testSelection() {
    QQmlEngine engine;
    auto model = tableModel(20, 5);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
import QtQml.Models
TableView {
    width: 250; height: 100
    model: tableModel
    selectionModel: ItemSelectionModel {}
    delegate: Rectangle {
        objectName: "cell"
        required property bool current
        required property bool selected
        implicitWidth: 50; implicitHeight: 20
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *sm = prop(root, "selectionModel").value<QItemSelectionModel *>();
    CHECK(sm && sm->model() == model.get());
    CHECK(prop(root, "currentRow").toInt() == -1);

    // A click makes the cell current and selects it.
    click(window.get(), QPointF(75, 30));
    CHECK(prop(root, "currentRow").toInt() == 1 && prop(root, "currentColumn").toInt() == 1);
    CHECK(sm && sm->isSelected(model->index(1, 1)));
    QQuickItem *c11 = itemAtCell(root, 1, 1);
    CHECK(prop(c11, "current").toBool() && prop(c11, "selected").toBool());
    CHECK(root->hasActiveFocus());

    // Shift extends it from the anchor; Control adds a cell.
    click(window.get(), QPointF(125, 50), Qt::ShiftModifier);
    CHECK(sm && sm->selectedIndexes().size() == 4);
    CHECK(prop(itemAtCell(root, 2, 2), "selected").toBool() && prop(itemAtCell(root, 1, 2), "selected").toBool());
    click(window.get(), QPointF(25, 70), Qt::ControlModifier);
    CHECK(sm && sm->selectedIndexes().size() == 5 && sm->isSelected(model->index(3, 0)));
    CHECK(!prop(c11, "current").toBool() && prop(itemAtCell(root, 0, 3), "current").toBool());

    // The keys move the current cell, and Shift selects along.
    key(window.get(), Qt::Key_Right);
    CHECK(prop(root, "currentColumn").toInt() == 1 && prop(root, "currentRow").toInt() == 3);
    CHECK(sm && !sm->hasSelection());
    key(window.get(), Qt::Key_Down, Qt::ShiftModifier);
    key(window.get(), Qt::Key_Down, Qt::ShiftModifier);
    CHECK(prop(root, "currentRow").toInt() == 5);
    CHECK(sm && sm->selectedIndexes().size() == 3);
    // Moving down follows with the view.
    for (int i = 0; i < 10; ++i)
        key(window.get(), Qt::Key_Down);
    CHECK(prop(root, "currentRow").toInt() == 15);
    QQuickItem *c = itemAtCell(root, 1, 15);
    CHECK(c && c->y() >= real(root, "contentY") - 0.5 && c->y() + 20 <= real(root, "contentY") + 100.5);
    key(window.get(), Qt::Key_End);
    CHECK(prop(root, "currentColumn").toInt() == 4);
    key(window.get(), Qt::Key_Home, Qt::ControlModifier);
    CHECK(prop(root, "currentColumn").toInt() == 0 && prop(root, "currentRow").toInt() == 0);

    // Rows, and a single selection.
    root->setProperty("selectionBehavior", 2); // SelectRows
    root->setProperty("selectionMode", 0);     // SingleSelection
    click(window.get(), QPointF(125, 10));
    click(window.get(), QPointF(125, 30), Qt::ShiftModifier);
    CHECK(sm && sm->selectedIndexes().size() == 5 && sm->isRowSelected(1));
    // The current cell from C++ shows in the delegates.
    sm->setCurrentIndex(model->index(2, 3), QItemSelectionModel::NoUpdate);
    CHECK(prop(root, "currentRow").toInt() == 2 && prop(itemAtCell(root, 3, 2), "current").toBool());
    // With pointer navigation off a click changes nothing.
    root->setProperty("pointerNavigationEnabled", false);
    click(window.get(), QPointF(25, 10));
    CHECK(prop(root, "currentRow").toInt() == 2);
}

static void testResize() {
    QQmlEngine engine;
    auto model = tableModel(5, 5);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
TableView {
    width: 300; height: 200
    model: tableModel
    resizableColumns: true
    resizableRows: true
    delegate: Rectangle { objectName: "cell"; implicitWidth: 50; implicitHeight: 20 }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    // A drag from the edge between columns 0 and 1 widens column 0.
    drag(window.get(), QPointF(50, 30), QPointF(80, 30));
    qreal w = 0;
    QMetaObject::invokeMethod(root, "columnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 0));
    CHECK(near(w, 80));
    QMetaObject::invokeMethod(root, "explicitColumnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 0));
    CHECK(near(w, 80));
    QQuickItem *c = itemAtCell(root, 1, 1);
    CHECK(c && near(c->x(), 80));
    CHECK(near(real(root, "contentX"), 0));
    // The edge under row 1 makes it taller.
    drag(window.get(), QPointF(120, 40), QPointF(120, 60));
    c = itemAtCell(root, 1, 2);
    CHECK(c && near(c->y(), 60));
    // A drag in the middle of a cell does not resize.
    drag(window.get(), QPointF(110, 70), QPointF(140, 70));
    QMetaObject::invokeMethod(root, "columnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 1));
    CHECK(near(w, 50));
}

static void testSync() {
    QQmlEngine engine;
    auto model = tableModel(50, 20);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
Item {
    width: 300; height: 200
    TableView {
        id: main
        objectName: "main"
        width: 300; height: 100
        model: tableModel
        columnSpacing: 2
        columnWidthProvider: (c) => 60 + c
        delegate: Rectangle { objectName: "cell"; implicitWidth: 50; implicitHeight: 20 }
    }
    TableView {
        objectName: "follower"
        y: 100; width: 300; height: 100
        model: tableModel
        syncView: main
        syncDirection: Qt.Horizontal
        delegate: Rectangle { objectName: "cell"; implicitWidth: 10; implicitHeight: 25 }
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickItem *main = find(root, "main");
    QQuickItem *follower = find(root, "follower");
    // The follower takes the main view's column widths and spacing, but keeps its own rows.
    QQuickItem *f = itemAtCell(follower, 2, 1);
    QQuickItem *m = itemAtCell(main, 2, 1);
    CHECK(f && m && near(f->x(), m->x()) && near(f->width(), 62));
    CHECK(f && near(f->y(), 25) && m && near(m->y(), 20));
    // Flicking either moves the other horizontally only.
    main->setProperty("contentX", 300);
    main->setProperty("contentY", 200);
    CHECK(near(real(follower, "contentX"), 300) && near(real(follower, "contentY"), 0));
    follower->setProperty("contentX", 500);
    CHECK(near(real(main, "contentX"), 500));
    CHECK(prop(follower, "leftColumn").toInt() == prop(main, "leftColumn").toInt());
    // setColumnWidth() on the follower goes to the main view.
    main->setProperty("columnWidthProvider", QVariant::fromValue(QJSValue()));
    QMetaObject::invokeMethod(follower, "setColumnWidth", Q_ARG(int, 9), Q_ARG(qreal, 33));
    qreal w = 0;
    QMetaObject::invokeMethod(main, "explicitColumnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 9));
    CHECK(near(w, 33));
    QQuickItem *f9 = itemAtCell(follower, 9, 0);
    CHECK(f9 && near(f9->width(), 33));
}

static void testEditing() {
    QQmlEngine engine;
    auto model = tableModel(5, 3);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
import QtQml.Models
TableView {
    width: 300; height: 200
    model: tableModel
    selectionModel: ItemSelectionModel {}
    delegate: Rectangle {
        objectName: "cell"
        implicitWidth: 80; implicitHeight: 20
        required property bool editing
        required property var model
        property string shown: display || ""
        TableView.editDelegate: TextInput {
            objectName: "editor"
            text: display
            TableView.onCommit: TableView.view.model.setData(TableView.view.index(row, column), text)
        }
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    // A double click opens the editor over the cell.
    doubleClick(window.get(), QPointF(100, 30));
    QQuickItem *cell = itemAtCell(root, 1, 1);
    QPointer<QQuickItem> editor = cell ? cell->findChild<QQuickItem *>(QStringLiteral("editor")) : nullptr;
    CHECK(editor && cell && editor->parentItem() == cell);
    CHECK(editor && near(editor->width(), 80) && editor->hasActiveFocus());
    CHECK(prop(cell, "editing").toBool());
    CHECK(prop(editor, "text").toString() == QLatin1String("1,1"));
    CHECK(prop(root, "currentRow").toInt() == 1 && prop(root, "currentColumn").toInt() == 1);
    // Typing and Return commit through TableView.commit; the editor goes.
    if (editor)
        editor->setProperty("text", QStringLiteral("edited"));
    key(window.get(), Qt::Key_Return);
    wait(0);
    CHECK(model->item(1, 1)->text() == QLatin1String("edited"));
    CHECK(prop(cell, "shown").toString() == QLatin1String("edited"));
    CHECK(!prop(cell, "editing").toBool());
    CHECK(!editor || !editor->isVisible());

    // Return on the current cell opens it again; Escape closes without committing.
    root->forceActiveFocus();
    key(window.get(), Qt::Key_Return);
    editor = nullptr;
    if (cell)
        for (QQuickItem *child : cell->childItems())
            if (child->objectName() == QLatin1String("editor") && child->isVisible())
                editor = child;
    CHECK(editor != nullptr);
    if (editor)
        editor->setProperty("text", QStringLiteral("dropped"));
    key(window.get(), Qt::Key_Escape);
    CHECK(model->item(1, 1)->text() == QLatin1String("edited"));
    CHECK(!prop(cell, "editing").toBool());

    // edit() and closeEditor() from code.
    QMetaObject::invokeMethod(root, "edit", Q_ARG(QModelIndex, model->index(3, 2)));
    CHECK(prop(itemAtCell(root, 2, 3), "editing").toBool());
    QMetaObject::invokeMethod(root, "closeEditor");
    CHECK(!prop(itemAtCell(root, 2, 3), "editing").toBool());
    // No edit triggers: a double click does nothing.
    root->setProperty("editTriggers", 0);
    doubleClick(window.get(), QPointF(100, 30));
    CHECK(!prop(cell, "editing").toBool());
}

// A tree of fruit and vegetables, two columns: name and count.
static std::unique_ptr<QStandardItemModel> treeModel() {
    auto model = std::make_unique<QStandardItemModel>(0, 2);
    const auto row = [](const QString &name, int count) {
        return QList<QStandardItem *>{new QStandardItem(name), new QStandardItem(QString::number(count))};
    };
    QList<QStandardItem *> fruit = row(QStringLiteral("Fruit"), 3);
    QList<QStandardItem *> apples = row(QStringLiteral("Apples"), 2);
    apples.first()->appendRow(row(QStringLiteral("Braeburn"), 1));
    apples.first()->appendRow(row(QStringLiteral("Gala"), 1));
    fruit.first()->appendRow(apples);
    fruit.first()->appendRow(row(QStringLiteral("Pears"), 1));
    QList<QStandardItem *> veg = row(QStringLiteral("Vegetables"), 1);
    veg.first()->appendRow(row(QStringLiteral("Leek"), 1));
    model->appendRow(fruit);
    model->appendRow(veg);
    model->appendRow(row(QStringLiteral("Bread"), 0));
    return model;
}

static QString cellText(QQuickItem *view, int column, int row) {
    return prop(itemAtCell(view, column, row), "text").toString();
}

static int callInt(QObject *view, const char *method, int row) {
    int result = -1;
    if (view)
        QMetaObject::invokeMethod(view, method, Q_RETURN_ARG(int, result), Q_ARG(int, row));
    return result;
}

static bool callBool(QObject *view, const char *method, int row) {
    bool result = false;
    if (view)
        QMetaObject::invokeMethod(view, method, Q_RETURN_ARG(bool, result), Q_ARG(int, row));
    return result;
}

static void testTreeView() {
    QQmlEngine engine;
    auto model = treeModel();
    engine.rootContext()->setContextProperty(QStringLiteral("treeModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
import QtQml.Models
TreeView {
    width: 300; height: 300
    model: treeModel
    selectionModel: ItemSelectionModel {}
    rowHeightProvider: () => 20
    property string log
    onExpanded: (row, depth) => log += "e" + row + ":" + depth + " "
    onCollapsed: (row, recursively) => log += "c" + row + ":" + recursively + " "
    delegate: Text {
        objectName: "cell"
        required property TreeView treeView
        required property bool isTreeNode
        required property bool expanded
        required property bool hasChildren
        required property int depth
        required property int row
        implicitWidth: 100; implicitHeight: 20
        text: display
        property string flags: (isTreeNode ? "T" : "-") + (expanded ? "E" : "-") + (hasChildren ? "C" : "-") + depth
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    // Collapsed: the three top-level rows, two columns.
    CHECK(prop(root, "rows").toInt() == 3 && prop(root, "columns").toInt() == 2);
    CHECK(cellText(root, 0, 1) == QLatin1String("Vegetables"));
    CHECK(cellText(root, 1, 0) == QLatin1String("3"));
    CHECK(prop(itemAtCell(root, 0, 0), "flags").toString() == QLatin1String("T-C0"));
    CHECK(prop(itemAtCell(root, 1, 0), "flags").toString() == QLatin1String("--C0"));
    CHECK(prop(itemAtCell(root, 0, 0), "treeView").value<QObject *>() == root);
    CHECK(callBool(root, "hasChildren", 0) && !callBool(root, "hasChildren", 2));
    CHECK(callBool(root, "hasSiblings", 0));

    // Expanding a row shows its children under it.
    QMetaObject::invokeMethod(root, "expand", Q_ARG(int, 0));
    CHECK(prop(root, "rows").toInt() == 5);
    CHECK(cellText(root, 0, 1) == QLatin1String("Apples") && cellText(root, 0, 2) == QLatin1String("Pears"));
    CHECK(cellText(root, 0, 3) == QLatin1String("Vegetables"));
    CHECK(callInt(root, "depth", 1) == 1 && callBool(root, "isExpanded", 0));
    CHECK(prop(itemAtCell(root, 0, 0), "flags").toString() == QLatin1String("TEC0"));
    CHECK(prop(itemAtCell(root, 0, 1), "flags").toString() == QLatin1String("T-C1"));
    // index() gives the tree's own indexes, and rowAtIndex() goes back.
    const QModelIndex pears = viewIndex(root, 2, 1);
    CHECK(pears.isValid() && pears.model() == model.get() && pears.parent() == model->index(0, 0));
    CHECK(pears.data().toString() == QLatin1String("1"));
    int r = -1;
    QMetaObject::invokeMethod(root, "rowAtIndex", Q_RETURN_ARG(int, r), Q_ARG(QModelIndex, model->index(1, 0)));
    CHECK(r == 3);
    QQuickItem *item = nullptr;
    QMetaObject::invokeMethod(root, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(QModelIndex, pears));
    CHECK(item && item == itemAtCell(root, 1, 2));

    QMetaObject::invokeMethod(root, "collapse", Q_ARG(int, 0));
    CHECK(prop(root, "rows").toInt() == 3);
    QMetaObject::invokeMethod(root, "toggleExpanded", Q_ARG(int, 1));
    CHECK(prop(root, "rows").toInt() == 4 && cellText(root, 0, 2) == QLatin1String("Leek"));
    CHECK(prop(root, "log").toString() == QLatin1String("e0:1 c0:false e1:1 "));

    // Everything at once, then everything collapsed.
    QMetaObject::invokeMethod(root, "expandRecursively", Q_ARG(int, -1), Q_ARG(int, -1));
    CHECK(prop(root, "rows").toInt() == 8);
    CHECK(cellText(root, 0, 3) == QLatin1String("Gala") && callInt(root, "depth", 3) == 2);
    QMetaObject::invokeMethod(root, "collapseRecursively", Q_ARG(int, -1));
    CHECK(prop(root, "rows").toInt() == 3);
    // One level from the first row.
    QMetaObject::invokeMethod(root, "expandRecursively", Q_ARG(int, 0), Q_ARG(int, 1));
    CHECK(prop(root, "rows").toInt() == 5 && !callBool(root, "isExpanded", 1));
    QMetaObject::invokeMethod(root, "collapseRecursively", Q_ARG(int, 0));
    CHECK(prop(root, "rows").toInt() == 3);
    // expandToIndex() opens the ancestors of an index.
    const QModelIndex gala = model->index(1, 0, model->index(0, 0, model->index(0, 0)));
    QMetaObject::invokeMethod(root, "expandToIndex", Q_ARG(QModelIndex, gala));
    QMetaObject::invokeMethod(root, "rowAtIndex", Q_RETURN_ARG(int, r), Q_ARG(QModelIndex, gala));
    CHECK(r == 3 && cellText(root, 0, 3) == QLatin1String("Gala"));
    CHECK(prop(root, "log").toString().endsWith(QLatin1String("e3:2 ")));

    // Model changes under an expanded row.
    QStandardItem *apples = model->item(0)->child(0);
    apples->appendRow({new QStandardItem(QStringLiteral("Jazz")), new QStandardItem(QStringLiteral("5"))});
    CHECK(prop(root, "rows").toInt() == 8);
    CHECK(cellText(root, 0, 4) == QLatin1String("Jazz") && cellText(root, 1, 4) == QLatin1String("5"));
    model->item(0)->child(1)->setText(QStringLiteral("Quince"));
    CHECK(cellText(root, 0, 5) == QLatin1String("Quince"));
    model->insertRow(0, {new QStandardItem(QStringLiteral("Cheese")), new QStandardItem(QStringLiteral("2"))});
    CHECK(prop(root, "rows").toInt() == 9 && cellText(root, 0, 0) == QLatin1String("Cheese"));
    CHECK(callBool(root, "isExpanded", 1) && callBool(root, "isExpanded", 2));
    apples->removeRows(0, 2);
    CHECK(prop(root, "rows").toInt() == 7 && cellText(root, 0, 3) == QLatin1String("Jazz"));

    // Keys: Right expands, Left collapses, Space toggles; Up and Down move between rows.
    auto *sm = prop(root, "selectionModel").value<QItemSelectionModel *>();
    CHECK(sm != nullptr);
    if (!sm)
        return;
    QMetaObject::invokeMethod(root, "collapseRecursively", Q_ARG(int, -1));
    root->forceActiveFocus();
    CHECK(prop(root, "rows").toInt() == 4);
    click(window.get(), QPointF(50, 30)); // Fruit
    CHECK(prop(root, "currentRow").toInt() == 1);
    key(window.get(), Qt::Key_Right);
    CHECK(callBool(root, "isExpanded", 1) && prop(root, "rows").toInt() == 6);
    key(window.get(), Qt::Key_Down);
    CHECK(prop(root, "currentRow").toInt() == 2 && sm->currentIndex() == model->index(0, 0, model->index(1, 0)));
    key(window.get(), Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
    CHECK(callBool(root, "isExpanded", 2) && prop(root, "rows").toInt() == 7);
    key(window.get(), Qt::Key_Left);
    CHECK(!callBool(root, "isExpanded", 2) && prop(root, "rows").toInt() == 6);
    // The current cell stays on its node when rows above it go.
    QMetaObject::invokeMethod(root, "collapse", Q_ARG(int, 1));
    CHECK(prop(root, "currentRow").toInt() == -1 || sm->currentIndex() == model->index(0, 0, model->index(1, 0)));
    // A double click toggles a row.
    doubleClick(window.get(), QPointF(50, 50)); // Vegetables
    CHECK(callBool(root, "isExpanded", 2));
    // rootIndex shows a branch.
    root->setProperty("rootIndex", QVariant::fromValue(model->index(1, 0)));
    CHECK(prop(root, "rows").toInt() == 2 && cellText(root, 0, 0) == QLatin1String("Apples"));
    root->setProperty("rootIndex", QVariant::fromValue(QModelIndex()));
    CHECK(cellText(root, 0, 0) == QLatin1String("Cheese"));
}

static void testHeaderView() {
    QQmlEngine engine;
    auto model = tableModel(50, 20);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 340; height: 230
    HorizontalHeaderView {
        id: header
        objectName: "header"
        x: 40; width: 300; height: 30
        syncView: main
    }
    VerticalHeaderView {
        objectName: "rowHeader"
        y: 30; width: 40; height: 200
        syncView: main
        model: ["a", "b", "c"]
    }
    TableView {
        id: main
        objectName: "main"
        x: 40; y: 30; width: 300; height: 200
        model: tableModel
        columnSpacing: 2
        delegate: Rectangle { objectName: "cell"; implicitWidth: 60; implicitHeight: 20 }
    }
    HorizontalHeaderView {
        objectName: "labels"
        y: 230; width: 300; height: 30
        model: ["North", "East"]
        delegate: Text { required property string modelData; text: modelData; implicitWidth: 50; implicitHeight: 20 }
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickItem *main = find(root, "main");
    QQuickItem *header = find(root, "header");
    QQuickItem *rowHeader = find(root, "rowHeader");
    QQuickItem *labels = find(root, "labels");
    // The header shows the header data of the sync view's model in one row, with its column widths.
    CHECK(prop(header, "rows").toInt() == 1 && prop(header, "columns").toInt() == 20);
    QQuickItem *h1 = itemAtCell(header, 1, 0);
    QQuickItem *m1 = itemAtCell(main, 1, 0);
    CHECK(h1 && m1 && near(h1->x(), m1->x()) && near(h1->width(), m1->width()));
    CHECK(prop(h1, "text").toString() == QLatin1String("H1"));
    CHECK(h1 && h1->height() > 10);
    // It follows the sync view horizontally, and moves it.
    main->setProperty("contentX", 400);
    CHECK(near(real(header, "contentX"), 400));
    QQuickItem *h8 = itemAtCell(header, 8, 0);
    CHECK(h8 && prop(h8, "text").toString() == QLatin1String("H8"));
    header->setProperty("contentX", 0);
    CHECK(near(real(main, "contentX"), 0));
    // Header data that changes shows.
    model->setHeaderData(2, Qt::Horizontal, QStringLiteral("Speed"));
    CHECK(prop(itemAtCell(header, 2, 0), "text").toString() == QLatin1String("Speed"));
    // A drag on the edge of a section resizes the sync view's column.
    drag(window.get(), QPointF(40 + 60, 15), QPointF(40 + 90, 15));
    qreal w = 0;
    QMetaObject::invokeMethod(main, "columnWidth", Q_RETURN_ARG(qreal, w), Q_ARG(int, 0));
    CHECK(near(w, 90));
    m1 = itemAtCell(main, 1, 0);
    h1 = itemAtCell(header, 1, 0);
    CHECK(h1 && m1 && near(h1->x(), 92) && near(m1->x(), 92));
    // A model of its own: the vertical header shows the array down its column, with the rows' heights.
    CHECK(prop(rowHeader, "rows").toInt() == 3 && prop(rowHeader, "columns").toInt() == 1);
    QQuickItem *b = itemAtCell(rowHeader, 0, 1);
    CHECK(b && prop(b, "text").toString() == QLatin1String("b") && near(b->y(), 20) && near(b->height(), 20));
    // A horizontal header lays an array out in its row.
    CHECK(prop(labels, "rows").toInt() == 1 && prop(labels, "columns").toInt() == 2);
    CHECK(prop(itemAtCell(labels, 1, 0), "text").toString() == QLatin1String("East"));
    // textRole picks the role the built-in delegate shows.
    model->setHeaderData(3, Qt::Horizontal, QStringLiteral("tip"), Qt::ToolTipRole);
    header->setProperty("textRole", QStringLiteral("toolTip"));
    CHECK(prop(itemAtCell(header, 3, 0), "text").toString() == QLatin1String("tip"));
}

static void testTreeViewDelegate() {
    QQmlEngine engine;
    auto model = treeModel();
    engine.rootContext()->setContextProperty(QStringLiteral("treeModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQml.Models
TreeView {
    width: 300; height: 300
    model: treeModel
    selectionModel: ItemSelectionModel {}
    delegate: TreeViewDelegate {}
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickItem *fruit = itemAtCell(root, 0, 0);
    CHECK(fruit && prop(fruit, "text").toString() == QLatin1String("Fruit"));
    CHECK(prop(itemAtCell(root, 1, 0), "text").toString() == QLatin1String("3"));
    CHECK(prop(fruit, "isTreeNode").toBool() && prop(fruit, "hasChildren").toBool());
    CHECK(!prop(fruit, "expanded").toBool() && prop(fruit, "depth").toInt() == 0);
    QQuickItem *indicator = prop(fruit, "indicator").value<QQuickItem *>();
    CHECK(indicator && indicator->isVisible());
    // The indicator of a leaf, or of a cell out of the tree's column, is hidden.
    QQuickItem *bread = itemAtCell(root, 0, 2);
    QQuickItem *breadIndicator = prop(bread, "indicator").value<QQuickItem *>();
    CHECK(breadIndicator && !breadIndicator->isVisible());
    QQuickItem *countIndicator = prop(itemAtCell(root, 1, 0), "indicator").value<QQuickItem *>();
    CHECK(countIndicator && !countIndicator->isVisible());
    if (!fruit || !indicator)
        return;
    // A click on the indicator expands the row.
    const QPointF onIndicator = indicator->mapToScene(QPointF(indicator->width() / 2, indicator->height() / 2));
    click(window.get(), onIndicator);
    CHECK(prop(root, "rows").toInt() == 5);
    fruit = itemAtCell(root, 0, 0);
    CHECK(prop(fruit, "expanded").toBool());
    // A child is indented by one level.
    QQuickItem *apples = itemAtCell(root, 0, 1);
    CHECK(apples && prop(apples, "depth").toInt() == 1);
    const qreal indentation = real(apples, "indentation");
    CHECK(indentation > 0 && near(real(apples, "leftPadding") - real(fruit, "leftPadding"), indentation));
    QQuickItem *appleIndicator = prop(apples, "indicator").value<QQuickItem *>();
    CHECK(appleIndicator && near(appleIndicator->x(), real(apples, "leftMargin") + indentation));
    // A click on the text selects the row's cell, and does not toggle.
    click(window.get(), QPointF(80, apples ? apples->y() + apples->height() / 2 : 0));
    CHECK(prop(root, "currentRow").toInt() == 1 && prop(root, "rows").toInt() == 5);
    CHECK(prop(itemAtCell(root, 0, 1), "current").toBool() && prop(itemAtCell(root, 0, 1), "selected").toBool());
    // Clicked again on the indicator, the row collapses.
    fruit = itemAtCell(root, 0, 0);
    indicator = prop(fruit, "indicator").value<QQuickItem *>();
    if (indicator)
        click(window.get(), indicator->mapToScene(QPointF(indicator->width() / 2, indicator->height() / 2)));
    CHECK(prop(root, "rows").toInt() == 3);

    // TableViewDelegate shows the display role and follows the selection.
    QQuickItem *table = nullptr;
    auto tableModelPtr = tableModel(3, 3);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), tableModelPtr.get());
    auto window2 = show(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQml.Models
TableView {
    width: 300; height: 100
    model: tableModel
    selectionModel: ItemSelectionModel {}
    delegate: TableViewDelegate {}
}
)",
                        &table);
    CHECK(table != nullptr);
    QQuickItem *cell = itemAtCell(table, 2, 1);
    CHECK(prop(cell, "text").toString() == QLatin1String("1,2"));
    CHECK(prop(cell, "tableView").value<QObject *>() == table);
    click(window2.get(), cell ? cell->mapToScene(QPointF(5, 5)) : QPointF());
    CHECK(prop(cell, "selected").toBool() && prop(cell, "current").toBool() && prop(cell, "highlighted").toBool());
}

// The cells drawn: placed by the view, scrolled with it, and a selected TableViewDelegate in the accent colour.
static void testRendering() {
    QQmlEngine engine;
    auto model = tableModel(3, 3);
    engine.rootContext()->setContextProperty(QStringLiteral("tableModel"), model.get());
    QQuickItem *root = nullptr;
    auto window = show(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQml.Models
Item {
    width: 80; height: 80
    TableView {
        objectName: "colors"
        width: 40; height: 40
        clip: true
        model: ["#ff0000", "#00ff00", "#0000ff"]
        delegate: Rectangle { implicitWidth: 40; implicitHeight: 20; color: modelData }
    }
    TableView {
        objectName: "table"
        y: 40; width: 80; height: 40
        model: tableModel
        selectionModel: ItemSelectionModel {}
        delegate: TableViewDelegate { implicitWidth: 40; implicitHeight: 20 }
    }
}
)",
                       &root);
    CHECK(root != nullptr);
    if (!root)
        return;
    QQuickItem *table = find(root, "table");
    auto *sm = prop(table, "selectionModel").value<QItemSelectionModel *>();
    if (sm)
        sm->select(model->index(0, 1), QItemSelectionModel::Select);
    QImage image = window->grabWindow();
    CHECK(!image.isNull());
    if (image.isNull())
        return;
    CHECK(image.pixelColor(20, 10) == QColor(255, 0, 0));
    CHECK(image.pixelColor(20, 30) == QColor(0, 255, 0));
    const QColor selected = image.pixelColor(78, 42);
    CHECK(selected.blue() > 150 && selected.red() < 100);
    const QColor plain = image.pixelColor(2, 42);
    CHECK(plain != selected);
    find(root, "colors")->setProperty("contentY", 20);
    image = window->grabWindow();
    CHECK(image.pixelColor(20, 10) == QColor(0, 255, 0));
    CHECK(image.pixelColor(20, 30) == QColor(0, 0, 255));
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testLayout();
    testProviders();
    testModels();
    testModelChanges();
    testPositioning();
    testSelection();
    testResize();
    testSync();
    testEditing();
    testTreeView();
    testHeaderView();
    testTreeViewDelegate();
    testRendering();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick table view tests passed\n");
    return g_failures ? 1 : 0;
}
