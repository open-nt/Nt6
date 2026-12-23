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
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Nt Quick table view tests passed\n");
    return g_failures ? 1 : 0;
}
