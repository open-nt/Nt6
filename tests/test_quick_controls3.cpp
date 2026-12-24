// MIT License - see LICENSE
//
// Tests for TextArea, SwipeDelegate, the calendar types (MonthGrid, DayOfWeekRow, WeekNumberColumn, CalendarModel)
// and DelegateChooser, on the offscreen platform.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qlocale.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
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

static QVariant prop(QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static QObject *child(QObject *root, const char *name) {
    return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
}

static QQuickItem *item(QObject *root, const char *name) { return qobject_cast<QQuickItem *>(child(root, name)); }

// The items named `name` in the tree of visual children of `root`, where views put their delegates.
static QList<QQuickItem *> named(QQuickItem *root, const QString &name) {
    QList<QQuickItem *> found;
    if (!root)
        return found;
    if (root->objectName() == name)
        found << root;
    for (QQuickItem *c : root->childItems())
        found << named(c, name);
    return found;
}

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void key(QWindow *window, int code, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                const QString &text = QString()) {
    QKeyEvent press(QEvent::KeyPress, code, modifiers, text);
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, code, modifiers, text);
    QCoreApplication::sendEvent(window, &release);
}

static void type(QWindow *window, const QString &text) {
    for (const QChar c : text) {
        if (c == u'\n')
            key(window, Qt::Key_Return);
        else
            key(window, c.toUpper().unicode(), Qt::NoModifier, QString(c));
    }
}

static void mouse(QWindow *window, QEvent::Type type, QPointF pos) {
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, pos, pos, Qt::LeftButton, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &event);
}

// A drag in steps, so that the item sees it pass its threshold.
static void drag(QWindow *window, QPointF from, QPointF to) {
    mouse(window, QEvent::MouseButtonPress, from);
    for (int i = 1; i <= 10; ++i)
        mouse(window, QEvent::MouseMove, from + (to - from) * (i / 10.0));
    mouse(window, QEvent::MouseButtonRelease, to);
}

static void click(QWindow *window, QPointF pos) {
    mouse(window, QEvent::MouseButtonPress, pos);
    mouse(window, QEvent::MouseButtonRelease, pos);
}

static QPointF centre(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }

// The items under `parent` that have the property `name`, in the order of their positions.
static void collect(QQuickItem *parent, const char *name, QList<QQuickItem *> *out) {
    for (QQuickItem *c : parent->childItems()) {
        if (c->property(name).isValid())
            *out << c;
        collect(c, name, out);
    }
}

static QList<QQuickItem *> cellsWith(QQuickItem *parent, const char *name) {
    QList<QQuickItem *> cells;
    collect(parent, name, &cells);
    std::sort(cells.begin(), cells.end(), [](QQuickItem *a, QQuickItem *b) {
        return qFuzzyCompare(a->y(), b->y()) ? a->x() < b->x() : a->y() < b->y();
    });
    return cells;
}

// TextArea

static void testTextAreaEditing() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQuick.Window
Window {
    width: 400; height: 300; visible: true
    property int edits: 0
    property int finished: 0
    TextArea {
        id: area; objectName: "area"; focus: true
        width: 300; height: 200
        placeholderText: "Notes"
        onTextChanged: edits++
        onEditingFinished: finished++
    }
    TextField { objectName: "field"; y: 220 }
}
)"));
    CHECK(root != nullptr);
    auto *window = qobject_cast<QQuickWindow *>(root.get());
    QQuickItem *area = item(root.get(), "area");
    CHECK(window && area);
    if (!window || !area)
        return;
    area->forceActiveFocus();
    CHECK(area->hasActiveFocus());
    CHECK(prop(area, "lineCount").toInt() == 1);
    CHECK(prop(area, "placeholderText").toString() == QLatin1String("Notes"));
    CHECK(area->implicitWidth() >= 200 && area->implicitHeight() >= 40);

    type(window, QStringLiteral("ab\ncd"));
    CHECK(prop(area, "text").toString() == QLatin1String("ab\ncd"));
    CHECK(prop(area, "length").toInt() == 5);
    CHECK(prop(area, "lineCount").toInt() == 2);
    CHECK(prop(area, "cursorPosition").toInt() == 5);
    CHECK(prop(root.get(), "edits").toInt() == 5);

    // Up keeps the column; Home and End go to the ends of the line.
    key(window, Qt::Key_Up);
    CHECK(prop(area, "cursorPosition").toInt() == 2);
    key(window, Qt::Key_Home);
    CHECK(prop(area, "cursorPosition").toInt() == 0);
    key(window, Qt::Key_Down);
    CHECK(prop(area, "cursorPosition").toInt() == 3);
    key(window, Qt::Key_End);
    CHECK(prop(area, "cursorPosition").toInt() == 5);
    key(window, Qt::Key_Home, Qt::ControlModifier);
    CHECK(prop(area, "cursorPosition").toInt() == 0);
    key(window, Qt::Key_PageDown);
    CHECK(prop(area, "cursorPosition").toInt() == 5);
    key(window, Qt::Key_PageUp);
    CHECK(prop(area, "cursorPosition").toInt() == 0);
    const QRectF top = prop(area, "cursorRectangle").toRectF();
    key(window, Qt::Key_Down);
    CHECK(prop(area, "cursorRectangle").toRectF().y() > top.y());

    // Selection with the keyboard and by the methods.
    key(window, Qt::Key_Home);
    key(window, Qt::Key_End, Qt::ShiftModifier);
    CHECK(prop(area, "selectedText").toString() == QLatin1String("cd"));
    CHECK(prop(area, "selectionStart").toInt() == 3 && prop(area, "selectionEnd").toInt() == 5);
    QMetaObject::invokeMethod(area, "selectAll");
    CHECK(prop(area, "selectedText").toString() == QLatin1String("ab\ncd"));
    QMetaObject::invokeMethod(area, "select", Q_ARG(int, 1), Q_ARG(int, 4));
    CHECK(prop(area, "selectedText").toString() == QLatin1String("b\nc"));
    QMetaObject::invokeMethod(area, "deselect");
    CHECK(prop(area, "selectedText").toString().isEmpty());
    QString got;
    QMetaObject::invokeMethod(area, "getText", Q_RETURN_ARG(QString, got), Q_ARG(int, 0), Q_ARG(int, 2));
    CHECK(got == QLatin1String("ab"));

    // Typing over a selection, then undo and redo.
    QMetaObject::invokeMethod(area, "select", Q_ARG(int, 3), Q_ARG(int, 5));
    type(window, QStringLiteral("xyz"));
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nxyz"));
    CHECK(prop(area, "canUndo").toBool());
    QMetaObject::invokeMethod(area, "undo");
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nx"));
    QMetaObject::invokeMethod(area, "undo");
    CHECK(prop(area, "text").toString() == QLatin1String("ab\ncd"));
    CHECK(prop(area, "canRedo").toBool());
    QMetaObject::invokeMethod(area, "redo");
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nx"));
    key(window, Qt::Key_Z, Qt::ControlModifier);
    CHECK(prop(area, "text").toString() == QLatin1String("ab\ncd"));
    key(window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nx"));
    key(window, Qt::Key_Y, Qt::ControlModifier);
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nxyz"));

    // Backspace, Delete, insert(), remove() and append().
    key(window, Qt::Key_End, Qt::ControlModifier);
    key(window, Qt::Key_Backspace);
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nxy"));
    key(window, Qt::Key_Home, Qt::ControlModifier);
    key(window, Qt::Key_Delete);
    CHECK(prop(area, "text").toString() == QLatin1String("b\nxy"));
    QMetaObject::invokeMethod(area, "insert", Q_ARG(int, 0), Q_ARG(QString, QStringLiteral("a")));
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nxy"));
    QMetaObject::invokeMethod(area, "remove", Q_ARG(int, 2), Q_ARG(int, 5));
    CHECK(prop(area, "text").toString() == QLatin1String("ab"));
    QMetaObject::invokeMethod(area, "append", Q_ARG(QString, QStringLiteral("line")));
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nline"));
    CHECK(prop(area, "lineCount").toInt() == 2);

    // Read-only text takes no typing but can still be selected.
    area->setProperty("readOnly", true);
    type(window, QStringLiteral("q"));
    CHECK(prop(area, "text").toString() == QLatin1String("ab\nline"));
    key(window, Qt::Key_A, Qt::ControlModifier);
    CHECK(prop(area, "selectedText").toString() == QLatin1String("ab\nline"));
    area->setProperty("readOnly", false);

    // Setting the text starts a new history; clear() is undoable.
    area->setProperty("text", QStringLiteral("one"));
    CHECK(!prop(area, "canUndo").toBool());
    QMetaObject::invokeMethod(area, "clear");
    CHECK(prop(area, "text").toString().isEmpty());
    QMetaObject::invokeMethod(area, "undo");
    CHECK(prop(area, "text").toString() == QLatin1String("one"));

    // Losing focus finishes editing.
    QQuickItem *field = item(root.get(), "field");
    field->forceActiveFocus();
    CHECK(!area->hasActiveFocus());
    CHECK(prop(root.get(), "finished").toInt() == 1);

    // A click gives the focus back and puts the cursor where it lands.
    const QRectF line = qvariant_cast<QRectF>(prop(area, "cursorRectangle"));
    click(window, area->mapToScene(QPointF(9, line.center().y())));
    CHECK(area->hasActiveFocus());
    CHECK(prop(area, "cursorPosition").toInt() == 0);
    CHECK(prop(area, "focusReason").toInt() == Qt::MouseFocusReason);
}

static void testTextAreaWrapping() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
Item {
    TextArea {
        objectName: "wrapped"; width: 120; wrapMode: TextArea.Wrap
        text: "the quick brown fox jumps over the lazy dog"
    }
    TextArea {
        objectName: "plain"; width: 120
        text: "the quick brown fox jumps over the lazy dog"
    }
    TextArea { objectName: "anywhere"; width: 60; wrapMode: TextArea.WrapAnywhere; text: "abcdefghijklmnopqrstuvwxyz" }
    TextArea { objectName: "word"; width: 60; wrapMode: TextArea.WordWrap; text: "abcdefghijklmnopqrstuvwxyz ab" }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *wrapped = item(root.get(), "wrapped");
    QQuickItem *plain = item(root.get(), "plain");
    CHECK(wrapped && plain);
    if (!wrapped || !plain)
        return;
    CHECK(prop(plain, "lineCount").toInt() == 1);
    const int lines = prop(wrapped, "lineCount").toInt();
    CHECK(lines > 2);
    CHECK(prop(wrapped, "contentWidth").toReal() <= 120 - 16 + 0.5);
    CHECK(wrapped->implicitHeight() > plain->implicitHeight());
    // Wider, it needs fewer lines.
    wrapped->setWidth(400);
    CHECK(prop(wrapped, "lineCount").toInt() < lines);
    // The cursor goes down through the wrapped lines.
    wrapped->setWidth(120);
    CHECK(prop(wrapped, "lineCount").toInt() == lines);
    wrapped->setProperty("cursorPosition", 0);
    int position = 0;
    qreal y = prop(wrapped, "cursorRectangle").toRectF().y();
    for (int i = 1; i < lines; ++i) {
        QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QCoreApplication::sendEvent(wrapped, &down);
        CHECK(prop(wrapped, "cursorPosition").toInt() > position);
        CHECK(prop(wrapped, "cursorRectangle").toRectF().y() > y);
        position = prop(wrapped, "cursorPosition").toInt();
        y = prop(wrapped, "cursorRectangle").toRectF().y();
    }
    // positionAt() and positionToRectangle() agree.
    const QRectF r = qvariant_cast<QRectF>(prop(wrapped, "cursorRectangle"));
    int at = -1;
    QMetaObject::invokeMethod(wrapped, "positionAt", Q_RETURN_ARG(int, at), Q_ARG(qreal, r.x()),
                              Q_ARG(qreal, r.y() + r.height() / 2));
    CHECK(at == position);

    QQuickItem *anywhere = item(root.get(), "anywhere");
    CHECK(anywhere && prop(anywhere, "lineCount").toInt() > 2);
    QQuickItem *word = item(root.get(), "word");
    // A word longer than the line stays whole with WordWrap.
    CHECK(word && prop(word, "lineCount").toInt() == 2);
}

static void testTextAreaInScrollView() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQuick.Window
Window {
    width: 300; height: 200; visible: true
    ScrollView {
        objectName: "view"; width: 200; height: 100
        TextArea { objectName: "area"; wrapMode: TextArea.Wrap; focus: true }
    }
    Flickable {
        objectName: "flick"; x: 0; y: 110; width: 200; height: 80
        TextArea.flickable: TextArea { objectName: "attached"; text: "attached" }
    }
}
)"));
    CHECK(root != nullptr);
    auto *window = qobject_cast<QQuickWindow *>(root.get());
    QQuickItem *area = item(root.get(), "area");
    QQuickItem *view = item(root.get(), "view");
    CHECK(window && area && view);
    if (!window || !area || !view)
        return;
    // The area fills the width of the view and wraps there.
    CHECK(area->width() > 150 && area->width() <= 200);
    area->forceActiveFocus();
    QString lines;
    for (int i = 0; i < 20; ++i)
        lines += QStringLiteral("line %1\n").arg(i);
    type(window, lines);
    CHECK(prop(area, "lineCount").toInt() == 21);
    CHECK(area->height() > 100);
    // The view scrolled to keep the cursor in sight.
    QQuickItem *flickable = area->parentItem() ? area->parentItem()->parentItem() : nullptr;
    CHECK(flickable && flickable->property("contentY").toReal() > 0);
    CHECK(flickable && flickable->property("contentHeight").toReal() >= area->implicitHeight() - 1);
    key(window, Qt::Key_Home, Qt::ControlModifier);
    CHECK(flickable && flickable->property("contentY").toReal() < 1);

    QQuickItem *attached = item(root.get(), "attached");
    QQuickItem *flick = item(root.get(), "flick");
    CHECK(attached && flick);
    if (attached && flick) {
        CHECK(attached->parentItem() == flick->property("contentItem").value<QQuickItem *>());
        CHECK(qFuzzyCompare(attached->width(), 200));
        CHECK(attached->height() >= 80);
    }
}

// SwipeDelegate

static void testSwipeDelegate() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQuick.Window
Window {
    width: 300; height: 200; visible: true
    property int completed: 0
    property int closed: 0
    property int clicks: 0
    property int removes: 0
    SwipeDelegate {
        id: delegate; objectName: "delegate"; text: "Message"; width: 300; height: 48
        swipe.onCompleted: completed++
        swipe.onClosed: closed++
        onClicked: clicks++
        swipe.left: Rectangle {
            objectName: "left"; width: 80; height: parent.height; color: "green"
        }
        swipe.right: Rectangle {
            objectName: "right"; width: 80; height: parent.height; color: "tomato"
            anchors.right: parent.right
            property bool down: SwipeDelegate.pressed
            SwipeDelegate.onClicked: removes++
        }
    }
}
)"));
    CHECK(root != nullptr);
    auto *window = qobject_cast<QQuickWindow *>(root.get());
    QQuickItem *delegate = item(root.get(), "delegate");
    CHECK(window && delegate);
    if (!window || !delegate)
        return;
    QObject *swipe = prop(delegate, "swipe").value<QObject *>();
    CHECK(swipe != nullptr);
    if (!swipe)
        return;
    CHECK(qFuzzyIsNull(prop(swipe, "position").toReal()));
    CHECK(prop(swipe, "leftItem").value<QObject *>() == nullptr);

    // A click is a click.
    click(window, QPointF(150, 24));
    CHECK(prop(root.get(), "clicks").toInt() == 1);

    // Dragged left past half way, it opens to the right item.
    drag(window, QPointF(250, 24), QPointF(50, 24));
    CHECK(prop(root.get(), "clicks").toInt() == 1);
    CHECK(qFuzzyCompare(prop(swipe, "position").toReal(), -1));
    CHECK(prop(swipe, "complete").toBool());
    CHECK(prop(root.get(), "completed").toInt() == 1);
    auto *right = prop(swipe, "rightItem").value<QQuickItem *>();
    CHECK(right && right->isVisible());
    CHECK(right && qFuzzyCompare(right->x() + right->width(), 300));
    CHECK(right && qFuzzyCompare(right->height(), 48));
    // The background and the content moved aside.
    auto *background = prop(delegate, "background").value<QQuickItem *>();
    CHECK(background && qFuzzyCompare(background->x(), -300));

    // A click on the revealed item is that item's.
    if (right) {
        const QPointF at = centre(right);
        mouse(window, QEvent::MouseButtonPress, at);
        CHECK(right->property("down").toBool());
        mouse(window, QEvent::MouseButtonRelease, at);
        CHECK(!right->property("down").toBool());
        CHECK(prop(root.get(), "removes").toInt() == 1);
        CHECK(prop(root.get(), "clicks").toInt() == 1);
    }

    // close() puts it back.
    QMetaObject::invokeMethod(swipe, "close");
    CHECK(qFuzzyIsNull(prop(swipe, "position").toReal()));
    CHECK(!prop(swipe, "complete").toBool());
    CHECK(prop(root.get(), "closed").toInt() == 1);
    CHECK(background && qFuzzyIsNull(background->x()));
    CHECK(right && !right->isVisible());

    // A short drag right moves it, and it falls back on release.
    mouse(window, QEvent::MouseButtonPress, QPointF(50, 24));
    for (int i = 1; i <= 5; ++i)
        mouse(window, QEvent::MouseMove, QPointF(50 + i * 12, 24));
    CHECK(prop(swipe, "position").toReal() > 0.1);
    auto *left = prop(swipe, "leftItem").value<QQuickItem *>();
    CHECK(left && left->isVisible() && qFuzzyIsNull(left->x()));
    mouse(window, QEvent::MouseButtonRelease, QPointF(110, 24));
    CHECK(qFuzzyIsNull(prop(swipe, "position").toReal()));
    CHECK(!prop(swipe, "complete").toBool());

    // Dragged right past half way, it opens to the left item.
    drag(window, QPointF(50, 24), QPointF(250, 24));
    CHECK(qFuzzyCompare(prop(swipe, "position").toReal(), 1));
    CHECK(prop(swipe, "complete").toBool());

    // open() from code, and no swipe while it is disabled.
    QMetaObject::invokeMethod(swipe, "open", Q_ARG(int, -1));
    CHECK(qFuzzyCompare(prop(swipe, "position").toReal(), -1));
    QMetaObject::invokeMethod(swipe, "close");
    swipe->setProperty("enabled", false);
    drag(window, QPointF(250, 24), QPointF(50, 24));
    CHECK(qFuzzyIsNull(prop(swipe, "position").toReal()));
}

// Calendar

static void testMonthGrid() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQuick.Window
Window {
    width: 400; height: 400; visible: true
    property var clickedDate
    MonthGrid {
        objectName: "grid"; width: 280; height: 240
        month: Calendar.December; year: 2026
        locale: Qt.locale("en_US")
        onClicked: (date) => clickedDate = date
    }
    MonthGrid {
        objectName: "german"; y: 250; month: Calendar.December; year: 2026; locale: Qt.locale("de_DE")
        delegate: Text {
            required property var model
            text: model.day
            property int month: model.month
            property int week: model.weekNumber
        }
    }
    DayOfWeekRow { objectName: "days"; locale: Qt.locale("en_US"); width: 280 }
    DayOfWeekRow {
        objectName: "germanDays"; locale: Qt.locale("de_DE")
        delegate: Text { text: model.shortName; property string longName: model.longName; property int day: model.day }
    }
    WeekNumberColumn { objectName: "weeks"; month: Calendar.December; year: 2026; locale: Qt.locale("de_DE") }
    WeekNumberColumn {
        objectName: "weeksUS"; month: Calendar.January; year: 2027; locale: Qt.locale("en_US")
        delegate: Text { text: model.weekNumber; property int week: model.weekNumber }
    }
}
)"));
    CHECK(root != nullptr);
    auto *window = qobject_cast<QQuickWindow *>(root.get());
    QQuickItem *grid = item(root.get(), "grid");
    CHECK(window && grid);
    if (!window || !grid)
        return;
    CHECK(prop(grid, "title").toString() == QLatin1String("December 2026"));
    // December 2026 starts on a Tuesday; the US week starts on Sunday, so the grid starts on 29 November.
    const QVariantList source = prop(grid, "source").toList();
    CHECK(source.size() == 42);
    CHECK(source.value(0).toMap().value(QStringLiteral("date")).toDate() == QDate(2026, 11, 29));
    CHECK(source.value(0).toMap().value(QStringLiteral("month")).toInt() == 10);
    CHECK(source.value(2).toMap().value(QStringLiteral("date")).toDate() == QDate(2026, 12, 1));
    CHECK(source.value(2).toMap().value(QStringLiteral("day")).toInt() == 1);
    CHECK(source.value(41).toMap().value(QStringLiteral("date")).toDate() == QDate(2027, 1, 9));

    // The built-in cells hide the days of other months.
    int hidden = 0;
    int shown = 0;
    for (QQuickItem *cell : grid->findChildren<QQuickItem *>()) {
        if (!cell->inherits("QQuickText"))
            continue;
        if (qFuzzyIsNull(cell->opacity()))
            ++hidden;
        else
            ++shown;
    }
    CHECK(shown == 31);
    CHECK(hidden == 11);

    // German weeks start on Monday: the grid starts on 30 November.
    QQuickItem *german = item(root.get(), "german");
    CHECK(german);
    if (german) {
        const QVariantList g = prop(german, "source").toList();
        CHECK(g.value(0).toMap().value(QStringLiteral("date")).toDate() == QDate(2026, 11, 30));
        CHECK(g.value(1).toMap().value(QStringLiteral("date")).toDate() == QDate(2026, 12, 1));
        CHECK(german->implicitWidth() > 0 && german->implicitHeight() > 0);
        const QList<QQuickItem *> cells = cellsWith(german, "week");
        CHECK(cells.size() == 42);
        CHECK(!cells.isEmpty() && cells.first()->property("text").toString() == QLatin1String("30"));
        CHECK(!cells.isEmpty() && cells.first()->property("month").toInt() == 10);
        CHECK(!cells.isEmpty() && cells.first()->property("week").toInt() == 49);
    }

    // A click on a cell gives its date: 15 December 2026 is cell 16, in row 2 and column 2, inside 6 px of padding
    // and spacing.
    const qreal cellW = (280 - 12 - 6 * 6) / 7.0;
    const qreal cellH = (240 - 12 - 5 * 6) / 6.0;
    click(window, grid->mapToScene(QPointF(6 + 2 * (cellW + 6) + cellW / 2, 6 + 2 * (cellH + 6) + cellH / 2)));
    const QVariant clickedValue = prop(root.get(), "clickedDate");
    QDate clicked = clickedValue.toDate();
    if (!clicked.isValid())
        clicked = clickedValue.toDateTime().toUTC().date();
    CHECK(clicked == QDate(2026, 12, 15));

    // Day names follow the locale.
    QQuickItem *days = item(root.get(), "days");
    CHECK(days);
    if (days) {
        const QVariantList d = prop(days, "source").toList();
        CHECK(d.size() == 7);
        CHECK(d.value(0).toMap().value(QStringLiteral("day")).toInt() == Qt::Sunday);
        CHECK(d.value(0).toMap().value(QStringLiteral("longName")).toString() == QLatin1String("Sunday"));
        CHECK(d.value(1).toMap().value(QStringLiteral("shortName")).toString() == QLatin1String("Mon"));
        CHECK(!d.value(1).toMap().value(QStringLiteral("narrowName")).toString().isEmpty());
    }
    QQuickItem *germanDays = item(root.get(), "germanDays");
    CHECK(germanDays);
    if (germanDays) {
        const QList<QQuickItem *> cells = cellsWith(germanDays, "day");
        CHECK(cells.size() == 7);
        const QLocale de(QStringLiteral("de_DE"));
        CHECK(!cells.isEmpty() && cells.first()->property("day").toInt() == Qt::Monday);
        CHECK(!cells.isEmpty() && cells.first()->property("longName").toString() == de.standaloneDayName(1));
        CHECK(!cells.isEmpty() && cells.last()->property("longName").toString() == de.standaloneDayName(7));
    }

    // ISO week numbers: December 2026 from Monday 30 November is weeks 49 to 53, then week 1 of 2027.
    QQuickItem *weeks = item(root.get(), "weeks");
    CHECK(weeks);
    if (weeks) {
        QList<int> numbers;
        for (const QVariant &v : prop(weeks, "source").toList())
            numbers << v.toMap().value(QStringLiteral("weekNumber")).toInt();
        CHECK(numbers == (QList<int>{49, 50, 51, 52, 53, 1}));
    }
    QQuickItem *weeksUS = item(root.get(), "weeksUS");
    CHECK(weeksUS);
    if (weeksUS) {
        QList<int> numbers;
        for (QQuickItem *cell : cellsWith(weeksUS, "week"))
            numbers << cell->property("week").toInt();
        // January 2027 from Sunday 27 December 2026: the week of each row's Wednesday.
        CHECK(numbers == (QList<int>{53, 1, 2, 3, 4, 5}));
    }
}

static void testCalendarModel() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
ListView {
    width: 200; height: 2000
    model: CalendarModel { id: months; objectName: "months"; from: new Date(2026, 10, 15); to: new Date(2027, 2, 1) }
    delegate: Text { text: model.year + "-" + model.month; height: 20 }
    property int firstMonth: months.count > 0 ? months.monthAt(0) : -1
    property int lastYear: months.yearAt(months.count - 1)
    property int march: months.count > 0 ? months.indexOf(2027, Calendar.March) : -1
}
)"));
    CHECK(root != nullptr);
    QObject *months = child(root.get(), "months");
    CHECK(months);
    if (!months)
        return;
    CHECK(prop(months, "count").toInt() == 5);
    CHECK(prop(root.get(), "firstMonth").toInt() == 10);
    CHECK(prop(root.get(), "lastYear").toInt() == 2027);
    CHECK(prop(root.get(), "march").toInt() == 4);
    int index = -1;
    QMetaObject::invokeMethod(months, "indexOf", Q_RETURN_ARG(int, index), Q_ARG(QDate, QDate(2027, 1, 20)));
    CHECK(index == 2);
    QMetaObject::invokeMethod(months, "indexOf", Q_RETURN_ARG(int, index), Q_ARG(QDate, QDate(2028, 1, 20)));
    CHECK(index == -1);
    CHECK(prop(root.get(), "count").toInt() == 5);
    months->setProperty("to", QDate(2026, 12, 31));
    CHECK(prop(months, "count").toInt() == 2);
    CHECK(prop(root.get(), "count").toInt() == 2);
}

// DelegateChooser

static void testDelegateChooser() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import Qt.labs.models
Column {
    ListModel {
        id: items
        ListElement { kind: "header"; label: "Fruit" }
        ListElement { kind: "item"; label: "Apple" }
        ListElement { kind: "item"; label: "Pear" }
        ListElement { kind: "other"; label: "?" }
    }
    ListView {
        objectName: "list"; width: 200; height: 200
        model: items
        delegate: DelegateChooser {
            role: "kind"
            DelegateChoice { roleValue: "header"; Text { objectName: "header"; text: label; font.bold: true } }
            DelegateChoice { roleValue: "item"; Rectangle { objectName: "row"; width: 100; height: 20 } }
            DelegateChoice { Item { objectName: "fallback"; width: 10; height: 10 } }
        }
    }
    Repeater {
        objectName: "repeater"
        model: [1, 2, 3, 4]
        DelegateChooser {
            role: "modelData"
            DelegateChoice { roleValue: 2; Rectangle { objectName: "two"; width: 5; height: 5 } }
            DelegateChoice { index: 3; Rectangle { objectName: "fourth"; width: 5; height: 5 } }
            DelegateChoice { Item { objectName: "other"; width: 5; height: 5 } }
        }
    }
}
)"));
    CHECK(root != nullptr);
    QQuickItem *list = item(root.get(), "list");
    CHECK(list);
    if (list) {
        QStringList names;
        QQuickItem *content = list->property("contentItem").value<QQuickItem *>();
        QList<QQuickItem *> children = content ? content->childItems() : QList<QQuickItem *>();
        std::sort(children.begin(), children.end(), [](QQuickItem *a, QQuickItem *b) { return a->y() < b->y(); });
        for (QQuickItem *c : children)
            if (!c->objectName().isEmpty())
                names << c->objectName();
        CHECK(names == (QStringList{QStringLiteral("header"), QStringLiteral("row"), QStringLiteral("row"),
                                    QStringLiteral("fallback")}));
        const QList<QQuickItem *> headers = named(list, QStringLiteral("header"));
        CHECK(headers.size() == 1 && headers.first()->property("text").toString() == QLatin1String("Fruit"));
    }
    QObject *repeater = child(root.get(), "repeater");
    CHECK(repeater && prop(repeater, "count").toInt() == 4);
    if (repeater) {
        QStringList names;
        for (int i = 0; i < 4; ++i) {
            QQuickItem *made = nullptr;
            QMetaObject::invokeMethod(repeater, "itemAt", Q_RETURN_ARG(QQuickItem *, made), Q_ARG(int, i));
            names << (made ? made->objectName() : QString());
        }
        CHECK(names == (QStringList{QStringLiteral("other"), QStringLiteral("two"), QStringLiteral("other"),
                                    QStringLiteral("fourth")}));
    }
}

static void testDelegateChooserModels() {
    // QtQml.Models has DelegateChooser too, from Qt 6.9; a GridView takes it as well.
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQml.Models
GridView {
    width: 200; height: 200; cellWidth: 50; cellHeight: 50
    model: ["a", "b", "a"]
    delegate: DelegateChooser {
        role: "modelData"
        DelegateChoice { roleValue: "a"; Text { objectName: "a"; text: modelData } }
        DelegateChoice { roleValue: "b"; Text { objectName: "b"; text: modelData } }
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *grid = qobject_cast<QQuickItem *>(root.get());
    CHECK(named(grid, QStringLiteral("a")).size() == 2);
    CHECK(named(grid, QStringLiteral("b")).size() == 1);
    CHECK(named(grid, QStringLiteral("b")).value(0) &&
          named(grid, QStringLiteral("b")).value(0)->property("text").toString() == QLatin1String("b"));
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testTextAreaEditing();
    testTextAreaWrapping();
    testTextAreaInScrollView();
    testSwipeDelegate();
    testMonthGrid();
    testCalendarModel();
    testDelegateChooser();
    testDelegateChooserModels();
    wait(10);
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all TextArea, SwipeDelegate, calendar and DelegateChooser tests passed\n");
    return g_failures ? 1 : 0;
}
