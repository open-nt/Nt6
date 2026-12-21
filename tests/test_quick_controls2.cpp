// MIT License - see LICENSE
//
// Tests for the second set of Qt Quick Controls on the offscreen platform: Action and ActionGroup, scroll bars,
// scroll indicators and ScrollView, item delegates, DelayButton, separators, RangeSlider, Dial, Tumbler,
// Container, SwipeView, PageIndicator, DialogButtonBox, SplitView, Menu, MenuBar, ToolTip and Drawer.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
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

static bool call(QObject *o, const char *method) { return o && QMetaObject::invokeMethod(o, method); }

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static void click(QWindow *window, QPointF pos) {
    QMouseEvent press(QEvent::MouseButtonPress, pos, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, pos, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
}

static void key(QWindow *window, int code) {
    QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, code, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
}

static QPointF centre(QQuickItem *item) { return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)); }

static QQuickItem *showIn(QQuickView &view, const char *qml) {
    QQmlComponent component(view.engine());
    component.setData(QByteArray(qml), QUrl(QStringLiteral("file:///window.qml")));
    auto *root = qobject_cast<QQuickItem *>(component.create());
    if (!root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return nullptr;
    }
    root->setParentItem(view.contentItem());
    view.resize(static_cast<int>(root->width()), static_cast<int>(root->height()));
    view.show();
    wait(20);
    return root;
}

static void drag(QWindow *window, QPointF from, QPointF to, int steps = 5) {
    QMouseEvent press(QEvent::MouseButtonPress, from, from, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    for (int i = 1; i <= steps; ++i) {
        const QPointF p = from + (to - from) * (qreal(i) / steps);
        QMouseEvent move(QEvent::MouseMove, p, p, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &move);
    }
    QMouseEvent release(QEvent::MouseButtonRelease, to, to, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
}

static bool near(qreal a, qreal b, qreal tolerance = 0.01) { return std::abs(a - b) <= tolerance; }

static void testActions() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
Column {
    property int triggers: 0
    Action { id: copy; objectName: "copy"; text: "Copy"; onTriggered: triggers++ }
    ActionGroup { id: modes; objectName: "modes" }
    Action { id: draw; objectName: "draw"; text: "Draw"; ActionGroup.group: modes; checked: true }
    Action { id: erase; objectName: "erase"; text: "Erase"; ActionGroup.group: modes }
    Button { objectName: "button"; action: copy }
    ToolButton { objectName: "eraseButton"; action: erase }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *button = child(root.get(), "button");
    CHECK(prop(button, "text").toString() == QStringLiteral("Copy"));
    CHECK(call(button, "click"));
    CHECK(prop(root.get(), "triggers").toInt() == 1);
    QObject *copy = child(root.get(), "copy");
    copy->setProperty("enabled", false);
    CHECK(!prop(button, "enabled").toBool());
    CHECK(call(button, "click"));
    CHECK(prop(root.get(), "triggers").toInt() == 1);

    QObject *modes = child(root.get(), "modes");
    QObject *draw = child(root.get(), "draw");
    QObject *erase = child(root.get(), "erase");
    CHECK(prop(modes, "checkedAction").value<QObject *>() == draw);
    CHECK(prop(erase, "checkable").toBool());
    QObject *eraseButton = child(root.get(), "eraseButton");
    CHECK(prop(eraseButton, "checkable").toBool() && !prop(eraseButton, "checked").toBool());
    CHECK(call(eraseButton, "click"));
    CHECK(prop(erase, "checked").toBool() && !prop(draw, "checked").toBool());
    CHECK(prop(eraseButton, "checked").toBool());
    CHECK(prop(modes, "checkedAction").value<QObject *>() == erase);
    // Clicking the checked button of an exclusive group leaves it checked.
    CHECK(call(eraseButton, "click"));
    CHECK(prop(erase, "checked").toBool());
}

static void testScrollBars() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 200; height: 200
    Flickable {
        objectName: "flick"; anchors.fill: parent
        contentWidth: 200; contentHeight: 800
        ScrollBar.vertical: ScrollBar { objectName: "bar" }
        ScrollIndicator.horizontal: ScrollIndicator { objectName: "indicator" }
    }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *flick = child(root, "flick");
    auto *bar = qobject_cast<QQuickItem *>(child(root, "bar"));
    CHECK(bar != nullptr);
    if (!bar) {
        delete root;
        return;
    }
    CHECK(near(prop(bar, "size").toReal(), 0.25));
    CHECK(near(prop(bar, "position").toReal(), 0));
    CHECK(prop(bar, "vertical").toBool());
    // The bar sits along the right edge of the flickable.
    CHECK(bar->parentItem() == flick);
    CHECK(near(bar->x() + bar->width(), 200, 0.5) && near(bar->height(), 200, 0.5));
    flick->setProperty("contentY", 400);
    CHECK(near(prop(bar, "position").toReal(), 0.5));
    bar->setProperty("position", 0.25);
    CHECK(near(prop(flick, "contentY").toReal(), 200));
    CHECK(call(bar, "increase"));
    CHECK(near(prop(flick, "contentY").toReal(), 280));
    // Dragging the handle down by a quarter of the track scrolls by a quarter of the content.
    flick->setProperty("contentY", 0);
    const QPointF handle = bar->mapToScene(QPointF(bar->width() / 2, 20));
    drag(&view, handle, handle + QPointF(0, 49));
    CHECK(near(prop(flick, "contentY").toReal(), 200, 8));
    QObject *indicator = child(root, "indicator");
    CHECK(prop(indicator, "horizontal").toBool());
    CHECK(near(prop(indicator, "size").toReal(), 1));
    delete root;
}

static void testScrollView() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Row {
    width: 400; height: 200
    ScrollView {
        objectName: "view"; width: 200; height: 200
        Column {
            Repeater { model: 20; Rectangle { width: 300; height: 40 } }
        }
    }
    ScrollView {
        objectName: "listView"; width: 200; height: 200
        ListView { objectName: "list"; model: 50; delegate: Text { text: index; height: 20 } }
    }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *scroll = child(root, "view");
    CHECK(near(prop(scroll, "contentHeight").toReal(), 800));
    CHECK(near(prop(scroll, "contentWidth").toReal(), 300));
    auto *flick = qobject_cast<QQuickItem *>(prop(scroll, "contentItem").value<QObject *>());
    CHECK(flick && flick->property("contentHeight").toReal() == 800);
    // The built-in vertical bar follows the content.
    QQuickItem *bar = nullptr;
    for (QQuickItem *item : qobject_cast<QQuickItem *>(scroll)->childItems())
        if (item->property("vertical").toBool() && item->property("size").isValid())
            bar = item;
    CHECK(bar && near(bar->property("size").toReal(), 0.25));
    CHECK(prop(scroll, "effectiveScrollBarWidth").toReal() > 0);
    QObject *listView = child(root, "listView");
    QObject *list = child(root, "list");
    CHECK(prop(listView, "contentItem").value<QObject *>() == list);
    delete root;
}

static void testDelegates() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Column {
    width: 240; height: 300
    property int clicks: 0
    ItemDelegate { objectName: "item"; width: 240; text: "Inbox"; onClicked: clicks++ }
    CheckDelegate { objectName: "check"; width: 240; text: "Sync" }
    RadioDelegate { objectName: "radioA"; width: 240; text: "A"; checked: true }
    RadioDelegate { objectName: "radioB"; width: 240; text: "B" }
    SwitchDelegate { objectName: "switch"; width: 240; text: "Wi-Fi" }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *item = qobject_cast<QQuickItem *>(child(root, "item"));
    CHECK(item && item->height() >= 40);
    click(&view, centre(item));
    CHECK(prop(root, "clicks").toInt() == 1);
    item->setProperty("highlighted", true);
    CHECK(prop(item, "highlighted").toBool());

    auto *check = qobject_cast<QQuickItem *>(child(root, "check"));
    click(&view, centre(check));
    CHECK(prop(check, "checked").toBool());
    CHECK(prop(check, "checkState").toInt() == Qt::Checked);
    // The check box sits at the right-hand end.
    auto *indicator = qobject_cast<QQuickItem *>(prop(check, "indicator").value<QObject *>());
    CHECK(indicator && indicator->x() > 180);

    auto *radioB = qobject_cast<QQuickItem *>(child(root, "radioB"));
    click(&view, centre(radioB));
    CHECK(prop(radioB, "checked").toBool());
    CHECK(!prop(child(root, "radioA"), "checked").toBool());

    auto *sw = qobject_cast<QQuickItem *>(child(root, "switch"));
    click(&view, centre(sw));
    CHECK(prop(sw, "checked").toBool() && near(prop(sw, "position").toReal(), 1));
    delete root;
}

static void testDelayButtonAndSeparators() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Row {
    width: 300; height: 60
    property int activations: 0
    DelayButton { objectName: "delay"; text: "Launch"; delay: 60; onActivated: activations++ }
    ToolSeparator { objectName: "toolSeparator" }
    MenuSeparator { objectName: "menuSeparator" }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *delay = qobject_cast<QQuickItem *>(child(root, "delay"));
    // A short click does not activate it.
    click(&view, centre(delay));
    CHECK(prop(root, "activations").toInt() == 0 && !prop(delay, "checked").toBool());
    CHECK(near(prop(delay, "progress").toReal(), 0));
    const QPointF p = centre(delay);
    QMouseEvent press(QEvent::MouseButtonPress, p, p, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &press);
    wait(150);
    CHECK(near(prop(delay, "progress").toReal(), 1));
    CHECK(prop(root, "activations").toInt() == 1);
    QMouseEvent release(QEvent::MouseButtonRelease, p, p, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &release);
    CHECK(prop(delay, "checked").toBool());
    // A click on the checked button unchecks it.
    click(&view, centre(delay));
    CHECK(!prop(delay, "checked").toBool() && near(prop(delay, "progress").toReal(), 0));

    auto *toolSeparator = qobject_cast<QQuickItem *>(child(root, "toolSeparator"));
    CHECK(toolSeparator && prop(toolSeparator, "vertical").toBool());
    CHECK(toolSeparator->implicitHeight() > toolSeparator->implicitWidth());
    auto *menuSeparator = qobject_cast<QQuickItem *>(child(root, "menuSeparator"));
    CHECK(menuSeparator && menuSeparator->implicitWidth() > menuSeparator->implicitHeight());
    delete root;
}

static void testRangeSliderAndDial() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Column {
    width: 220; height: 200
    property int moves: 0
    RangeSlider {
        objectName: "range"; width: 220; from: 0; to: 100; stepSize: 10; snapMode: RangeSlider.SnapAlways
        first.value: 20; second.value: 80
        first.onMoved: moves++
    }
    Dial { objectName: "dial"; width: 100; height: 100; from: 0; to: 10 }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *range = child(root, "range");
    QObject *first = prop(range, "first").value<QObject *>();
    QObject *second = prop(range, "second").value<QObject *>();
    CHECK(first && second);
    if (!first || !second) {
        delete root;
        return;
    }
    CHECK(near(prop(first, "value").toReal(), 20) && near(prop(second, "value").toReal(), 80));
    CHECK(near(prop(first, "position").toReal(), 0.2));
    // The first value stays below the second.
    first->setProperty("value", 95);
    CHECK(near(prop(first, "value").toReal(), 80));
    CHECK(QMetaObject::invokeMethod(range, "setValues", Q_ARG(qreal, 70), Q_ARG(qreal, 30)));
    CHECK(near(prop(first, "value").toReal(), 30) && near(prop(second, "value").toReal(), 70));
    // Dragging the first handle snaps to the steps.
    auto *handle = qobject_cast<QQuickItem *>(prop(first, "handle").value<QObject *>());
    CHECK(handle != nullptr);
    if (handle) {
        const QPointF from = centre(handle);
        auto *slider = qobject_cast<QQuickItem *>(range);
        const qreal track = slider->width() - 12 - handle->width();
        drag(&view, from, from - QPointF(track * 0.21, 0));
        CHECK(near(prop(first, "value").toReal(), 10));
        CHECK(prop(root, "moves").toInt() > 0);
        CHECK(prop(first, "pressed").toBool() == false);
    }
    CHECK(QMetaObject::invokeMethod(second, "increase"));
    CHECK(near(prop(second, "value").toReal(), 80));

    auto *dial = qobject_cast<QQuickItem *>(child(root, "dial"));
    CHECK(near(prop(dial, "angle").toReal(), -140));
    dial->setProperty("value", 5);
    CHECK(near(prop(dial, "angle").toReal(), 0));
    CHECK(near(prop(dial, "position").toReal(), 0.5));
    // A press at three o'clock turns the dial to 90 degrees.
    click(&view, dial->mapToScene(QPointF(95, 50)));
    CHECK(near(prop(dial, "angle").toReal(), 90, 1));
    CHECK(QMetaObject::invokeMethod(dial, "decrease"));
    CHECK(near(prop(dial, "value").toReal(), 7.21, 0.02));
    delete root;
}

static void testTumbler() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Row {
    width: 200; height: 200
    Tumbler { objectName: "hours"; model: 24; height: 200 }
    Tumbler { objectName: "ampm"; model: ["AM", "PM"]; height: 200; currentIndex: 1 }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *hours = qobject_cast<QQuickItem *>(child(root, "hours"));
    CHECK(prop(hours, "count").toInt() == 24);
    CHECK(prop(hours, "currentIndex").toInt() == 0);
    CHECK(prop(hours, "wrap").toBool());
    QObject *ampm = child(root, "ampm");
    CHECK(prop(ampm, "currentIndex").toInt() == 1);
    CHECK(!prop(ampm, "wrap").toBool());
    // Dragging up by two rows moves two entries on.
    const QPointF middle = centre(hours);
    drag(&view, middle, middle - QPointF(0, 80));
    CHECK(prop(hours, "currentIndex").toInt() == 2);
    // A click on the row above the middle turns back to it.
    click(&view, middle - QPointF(0, 40));
    CHECK(prop(hours, "currentIndex").toInt() == 1);
    hours->forceActiveFocus();
    key(&view, Qt::Key_Up);
    key(&view, Qt::Key_Up);
    CHECK(prop(hours, "currentIndex").toInt() == 23);
    delete root;
}

static void testContainers() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Column {
    width: 300; height: 300
    SwipeView {
        id: swipe; objectName: "swipe"; width: 300; height: 200
        Rectangle { objectName: "page0"; property int where: SwipeView.index; property bool current: SwipeView.isCurrentItem }
        Rectangle { objectName: "page1"; property bool current: SwipeView.isCurrentItem }
        Repeater { model: 2; Rectangle { objectName: "made" + index } }
    }
    PageIndicator {
        objectName: "indicator"; count: swipe.count; currentIndex: swipe.currentIndex; interactive: true
    }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *swipe = child(root, "swipe");
    CHECK(prop(swipe, "count").toInt() == 4);
    CHECK(prop(swipe, "currentIndex").toInt() == 0);
    auto *page0 = qobject_cast<QQuickItem *>(child(root, "page0"));
    auto *page1 = qobject_cast<QQuickItem *>(child(root, "page1"));
    CHECK(page0 && page0->width() == 300 && page0->height() == 200);
    CHECK(prop(page0, "current").toBool() && !prop(page1, "current").toBool());
    CHECK(prop(page0, "where").toInt() == 0);
    // A swipe to the left shows the next page.
    drag(&view, QPointF(250, 100), QPointF(40, 100), 8);
    CHECK(prop(swipe, "currentIndex").toInt() == 1);
    CHECK(prop(page1, "current").toBool() && !prop(page0, "current").toBool());
    CHECK(page1 && near(page1->mapToScene(QPointF()).x(), 0, 0.5));
    // A short drag springs back.
    drag(&view, QPointF(150, 100), QPointF(120, 100), 4);
    CHECK(prop(swipe, "currentIndex").toInt() == 1);
    CHECK(call(swipe, "incrementCurrentIndex"));
    CHECK(prop(swipe, "currentIndex").toInt() == 2);
    QObject *indicator = child(root, "indicator");
    CHECK(prop(indicator, "count").toInt() == 4 && prop(indicator, "currentIndex").toInt() == 2);
    // Taking an item out keeps the current one current.
    QQuickItem *current = prop(swipe, "currentItem").value<QQuickItem *>();
    QQuickItem *taken = nullptr;
    QMetaObject::invokeMethod(swipe, "takeItem", Q_RETURN_ARG(QQuickItem *, taken), Q_ARG(int, 0));
    CHECK(taken == page0);
    CHECK(prop(swipe, "currentIndex").toInt() == 1 && prop(swipe, "currentItem").value<QQuickItem *>() == current);
    delete taken;
    delete root;
}

static void testDialogButtonBox() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 320; height: 60
    property int accepts: 0
    property int rejects: 0
    property int helps: 0
    DialogButtonBox {
        objectName: "box"; width: 320
        standardButtons: DialogButtonBox.Ok | DialogButtonBox.Cancel
        onAccepted: accepts++
        onRejected: rejects++
        onHelpRequested: helps++
        Button { objectName: "custom"; text: "Manual"; DialogButtonBox.buttonRole: DialogButtonBox.HelpRole }
    }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *box = child(root, "box");
    CHECK(prop(box, "count").toInt() == 3);
    QObject *ok = nullptr;
    for (QObject *button : box->findChildren<QObject *>())
        if (button->property("text").toString() == QStringLiteral("OK") && button->property("checkable").isValid())
            ok = button;
    CHECK(ok && prop(ok, "text").toString() == QStringLiteral("OK"));
    auto *okItem = qobject_cast<QQuickItem *>(ok);
    if (okItem) {
        click(&view, centre(okItem));
        CHECK(prop(root, "accepts").toInt() == 1);
        // The buttons share the width.
        CHECK(okItem->width() > 80);
    }
    auto *custom = qobject_cast<QQuickItem *>(child(root, "custom"));
    click(&view, centre(custom));
    CHECK(prop(root, "helps").toInt() == 1);
    delete root;
}

static void testSplitView() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
SplitView {
    width: 406; height: 200
    Rectangle { objectName: "left"; SplitView.preferredWidth: 100; SplitView.minimumWidth: 50 }
    Rectangle { objectName: "middle"; SplitView.fillWidth: true }
    Rectangle { objectName: "right"; implicitWidth: 80 }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *left = qobject_cast<QQuickItem *>(child(root, "left"));
    auto *middle = qobject_cast<QQuickItem *>(child(root, "middle"));
    auto *right = qobject_cast<QQuickItem *>(child(root, "right"));
    CHECK(left && middle && right);
    if (!left || !middle || !right) {
        delete root;
        return;
    }
    CHECK(near(left->width(), 100) && near(right->width(), 80));
    CHECK(near(middle->width(), 406 - 100 - 80 - 12));
    CHECK(near(middle->x(), 106) && left->height() == 200);
    // Dragging the first handle to the right widens the left item; the middle one gives up the room.
    const QPointF handle = root->mapToScene(QPointF(103, 100));
    drag(&view, handle, handle + QPointF(40, 0));
    CHECK(near(left->width(), 140, 1));
    CHECK(near(middle->width(), 406 - 140 - 80 - 12, 1));
    CHECK(!prop(root, "resizing").toBool());
    // The minimum holds.
    drag(&view, handle + QPointF(40, 0), QPointF(5, 100));
    CHECK(near(left->width(), 50, 1));
    // The handle beside the right item, past the middle that fills, resizes the right item.
    const QPointF second = right->mapToScene(QPointF(-3, 100));
    drag(&view, second, second - QPointF(20, 0));
    CHECK(near(right->width(), 100, 1));
    delete root;
}

static void testMenus() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 400; height: 300
    property string last: ""
    property int saves: 0
    property bool addSave: false
    onAddSaveChanged: fileMenu.addAction(saveAction)
    Action { id: saveAction; objectName: "saveAction"; text: "Save"; onTriggered: saves++ }
    MenuBar {
        objectName: "bar"; width: 400
        Menu {
            id: fileMenu; objectName: "fileMenu"; title: "File"
            MenuItem { objectName: "newItem"; text: "New"; onTriggered: last = "new" }
            Action { text: "Open"; onTriggered: last = "open" }
            MenuSeparator {}
            Menu {
                objectName: "recent"; title: "Recent"
                MenuItem { objectName: "recentA"; text: "a.txt"; onTriggered: last = "a" }
            }
        }
        Menu { objectName: "editMenu"; title: "Edit"; MenuItem { text: "Copy" } }
    }
    Menu {
        objectName: "context"
        MenuItem { objectName: "cut"; text: "Cut"; checkable: true }
    }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *bar = child(root, "bar");
    QObject *fileMenu = child(root, "fileMenu");
    CHECK(prop(bar, "count").toInt() == 2);
    // The File menu has New, Open, the separator and Recent.
    CHECK(prop(fileMenu, "count").toInt() == 4);
    QQuickItem *barItem = nullptr;
    QMetaObject::invokeMethod(bar, "itemAt", Q_RETURN_ARG(QQuickItem *, barItem), Q_ARG(int, 0));
    CHECK(barItem && prop(barItem, "text").toString() == QStringLiteral("File"));
    if (!barItem) {
        delete root;
        return;
    }
    click(&view, centre(barItem));
    CHECK(prop(fileMenu, "opened").toBool());
    // The menu is as tall as its items: New, Open, the separator and Recent.
    CHECK(prop(fileMenu, "height").toReal() > 120);
    auto *newItem = qobject_cast<QQuickItem *>(child(root, "newItem"));
    CHECK(newItem && newItem->isVisible());
    // The menu opens below its title.
    CHECK(newItem && newItem->mapToScene(QPointF()).y() >= barItem->height());
    click(&view, centre(newItem));
    CHECK(prop(root, "last").toString() == QStringLiteral("new"));
    CHECK(!prop(fileMenu, "opened").toBool());

    // The keys move through the items and trigger them.
    click(&view, centre(barItem));
    key(&view, Qt::Key_Down);
    key(&view, Qt::Key_Down);
    CHECK(prop(fileMenu, "currentIndex").toInt() == 1);
    key(&view, Qt::Key_Return);
    CHECK(prop(root, "last").toString() == QStringLiteral("open"));
    CHECK(!prop(fileMenu, "opened").toBool());

    // A sub-menu opens beside its item and its items close the whole chain.
    click(&view, centre(barItem));
    QQuickItem *recentItem = nullptr;
    QMetaObject::invokeMethod(fileMenu, "itemAt", Q_RETURN_ARG(QQuickItem *, recentItem), Q_ARG(int, 3));
    QObject *recent = child(root, "recent");
    CHECK(recentItem && prop(recentItem, "subMenu").value<QObject *>() == recent);
    if (recentItem) {
        click(&view, centre(recentItem));
        CHECK(prop(recent, "opened").toBool());
        auto *recentA = qobject_cast<QQuickItem *>(child(root, "recentA"));
        CHECK(recentA && recentA->mapToScene(QPointF()).x() >= recentItem->mapToScene(QPointF()).x() + 100);
        click(&view, centre(recentA));
        CHECK(prop(root, "last").toString() == QStringLiteral("a"));
        CHECK(!prop(recent, "opened").toBool() && !prop(fileMenu, "opened").toBool());
    }

    // addAction() makes an item for the action.
    root->setProperty("addSave", true);
    CHECK(prop(fileMenu, "count").toInt() == 5);
    QQuickItem *saveItem = nullptr;
    QMetaObject::invokeMethod(fileMenu, "itemAt", Q_RETURN_ARG(QQuickItem *, saveItem), Q_ARG(int, 4));
    CHECK(saveItem && prop(saveItem, "text").toString() == QStringLiteral("Save"));
    CHECK(call(saveItem, "click"));
    CHECK(prop(root, "saves").toInt() == 1);

    // A context menu pops up where it is asked to.
    QObject *context = child(root, "context");
    CHECK(QMetaObject::invokeMethod(context, "popup", Q_ARG(QVariant, 50), Q_ARG(QVariant, 60),
                                    Q_ARG(QVariant, QVariant())));
    CHECK(prop(context, "opened").toBool());
    auto *cut = qobject_cast<QQuickItem *>(child(root, "cut"));
    CHECK(cut && near(cut->mapToScene(QPointF()).x(), 50, 1.5));
    click(&view, QPointF(390, 290));
    CHECK(!prop(context, "opened").toBool());
    delete root;
}

static void testToolTipAndDrawer() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 400; height: 300
    Button {
        objectName: "button"; x: 150; y: 150; text: "Help"
        ToolTip.text: "Shows the manual"
        ToolTip.visible: down
    }
    Rectangle { objectName: "plain"; x: 10; y: 10; width: 50; height: 50 }
    ToolTip { objectName: "tip"; text: "Saved"; timeout: 50 }
    Drawer { objectName: "drawer"; width: 120; Rectangle { objectName: "inDrawer"; anchors.fill: parent } }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *button = qobject_cast<QQuickItem *>(child(root, "button"));
    const QPointF p = centre(button);
    QMouseEvent press(QEvent::MouseButtonPress, p, p, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &press);
    QObject *shared = nullptr;
    for (QObject *object : view.engine()->children())
        if (object->objectName() == QStringLiteral("_nt_shared_tooltip"))
            shared = object;
    CHECK(shared && prop(shared, "opened").toBool());
    CHECK(shared && prop(shared, "text").toString() == QStringLiteral("Shows the manual"));
    if (shared) {
        // The tip sits above the button.
        auto *tipItem = qobject_cast<QQuickItem *>(prop(shared, "contentItem").value<QObject *>());
        CHECK(tipItem && tipItem->mapToScene(QPointF()).y() < button->mapToScene(QPointF()).y());
    }
    QMouseEvent release(QEvent::MouseButtonRelease, p, p, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(&view, &release);
    CHECK(shared && !prop(shared, "opened").toBool());

    // A tool tip with a timeout closes by itself.
    QObject *tip = child(root, "tip");
    CHECK(call(tip, "open"));
    CHECK(prop(tip, "opened").toBool());
    wait(120);
    CHECK(!prop(tip, "opened").toBool());

    QObject *drawer = child(root, "drawer");
    CHECK(call(drawer, "open"));
    CHECK(prop(drawer, "opened").toBool() && near(prop(drawer, "position").toReal(), 1));
    auto *inDrawer = qobject_cast<QQuickItem *>(child(root, "inDrawer"));
    CHECK(inDrawer && near(inDrawer->mapToScene(QPointF()).x(), 0) && near(inDrawer->height(), 300));
    // A press beside the open drawer closes it.
    click(&view, QPointF(300, 150));
    CHECK(!prop(drawer, "opened").toBool() && near(prop(drawer, "position").toReal(), 0));
    // Dragging from the left edge pulls it open.
    drag(&view, QPointF(5, 150), QPointF(110, 150), 6);
    CHECK(prop(drawer, "opened").toBool() && near(prop(drawer, "position").toReal(), 1));
    delete root;
}

// The second Controls example in the Nt Quick guide.
static void testGuideExample() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls

Item {
    width: 400; height: 300
    MenuBar {
        width: parent.width
        Menu {
            title: "File"
            Action { text: "Open"; onTriggered: drawer.open() }
            Menu { title: "Recent"; MenuItem { text: "route.gpx" } }
        }
    }
    ListView {
        y: 40; width: parent.width; height: parent.height - 40
        model: 50
        delegate: ItemDelegate { text: "Waypoint " + index; width: ListView.view.width }
        ScrollBar.vertical: ScrollBar {}
    }
    Drawer { id: drawer; width: 160 }
}
)");
    CHECK(root != nullptr);
    delete root;
}

// A label sized to its own text by its control is not elided: the text lays itself out again when the control
// resizes it while it is still laying out.
static void testLabelsFit() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Row {
    width: 300; height: 60
    ToolButton { objectName: "tool"; text: "Menu" }
    MenuBar { objectName: "bar"; Menu { title: "File" } }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *tool = child(root, "tool");
    QObject *label = prop(tool, "contentItem").value<QObject *>();
    CHECK(label && !prop(label, "truncated").toBool());
    QObject *bar = child(root, "bar");
    QQuickItem *title = nullptr;
    QMetaObject::invokeMethod(bar, "itemAt", Q_RETURN_ARG(QQuickItem *, title), Q_ARG(int, 0));
    QObject *titleLabel = title ? prop(title, "contentItem").value<QObject *>() : nullptr;
    CHECK(titleLabel && !prop(titleLabel, "truncated").toBool());
    delete root;
}

// Controls in a popup are measured while it is closed, when nothing in it is visible: their indicators take their room
// all the same. A menu opened from a script shows under its title, its items in line, and a font that goes through a
// script comes back with the letter spacing it had.
static void testPartsOfClosedPopups() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 300; height: 300
    property bool opened: false
    property real spacingOfFont: label.font.letterSpacing
    onOpenedChanged: { file.open(); dialog.open() }
    Label { id: label; text: "Text" }
    CheckBox { id: outside; y: 200; text: "Bold" }
    property real outsideWidth: outside.implicitWidth
    property real insideWidth: inside.implicitWidth
    property real itemOffset: open.contentItem.x - save.contentItem.x
    property real menuY: file.y
    property real titleHeight: bar.itemAt(0).height
    MenuBar {
        id: bar; y: 20
        Menu { id: file; title: "File"; MenuItem { id: open; text: "Open" } MenuItem { id: save; text: "Save" } }
    }
    Dialog { id: dialog; CheckBox { id: inside; text: "Bold" } }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    CHECK(prop(root, "spacingOfFont").toDouble() == 0);
    CHECK(near(prop(root, "insideWidth").toDouble(), prop(root, "outsideWidth").toDouble()));
    root->setProperty("opened", true);
    wait(20);
    CHECK(near(prop(root, "insideWidth").toDouble(), prop(root, "outsideWidth").toDouble()));
    CHECK(near(prop(root, "itemOffset").toDouble(), 0));
    CHECK(prop(root, "titleHeight").toDouble() > 0);
    CHECK(near(prop(root, "menuY").toDouble(), prop(root, "titleHeight").toDouble()));
    delete root;
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testActions();
    testScrollBars();
    testScrollView();
    testDelegates();
    testDelayButtonAndSeparators();
    testRangeSliderAndDial();
    testTumbler();
    testContainers();
    testDialogButtonBox();
    testSplitView();
    testMenus();
    testToolTipAndDrawer();
    testLabelsFit();
    testPartsOfClosedPopups();
    testGuideExample();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Qt Quick Controls tests of the second set passed\n");
    return g_failures ? 1 : 0;
}
