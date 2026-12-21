// MIT License - see LICENSE
//
// Tests for the second set of Qt Quick Controls on the offscreen platform: Action and ActionGroup, scroll bars,
// scroll indicators and ScrollView, item delegates, DelayButton, separators, RangeSlider, Dial, Tumbler,
// Container, SwipeView, PageIndicator, DialogButtonBox, SplitView, Menu, MenuBar, ToolTip and Drawer.
#include "qquickpopup_p.h"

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
static void testCenteredPopup() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    id: root
    width: 400; height: 300
    property int moves: 0
    property bool parents: a.parent === box && d.parent === b.contentItem && Overlay.overlay !== null
    Item {
        id: box
        objectName: "box"; x: 100; y: 50; width: 200; height: 100
        Popup { id: a; objectName: "centered"; x: 7; y: 9; width: 80; height: 40; anchors.centerIn: parent; onXChanged: root.moves++ }
        Popup { id: b; objectName: "inOverlay"; width: 80; height: 40; anchors.centerIn: Overlay.overlay; Popup { id: d } }
        Popup { id: c; objectName: "wrong"; width: 80; height: 40; anchors.centerIn: other }
    }
    Item { id: other; x: 10; y: 200; width: 50; height: 50 }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    const auto popup = [root](const char *name) { return qobject_cast<QQuickPopup *>(child(root, name)); };
    QQuickPopup *a = popup("centered");
    QQuickPopup *b = popup("inOverlay");
    QQuickPopup *c = popup("wrong");
    CHECK(a && b && c);
    if (!a || !b || !c)
        return;
    const auto at = [](QQuickPopup *p) { return p->popupItem()->position(); };
    a->open();
    b->open();
    CHECK(prop(root, "parents").toBool());
    c->open(); // Warns: neither the parent nor the overlay.
    CHECK(a->x() == 60 && a->y() == 30 && at(a) == QPointF(160, 80));
    CHECK(b->x() == 160 && b->y() == 130 && at(b) == QPointF(160, 130));
    CHECK(at(c) == QPointF(0, 0));
    // It stays in the center as either changes size, or the item moves.
    QQuickItem *box = qobject_cast<QQuickItem *>(child(root, "box"));
    const int moves = prop(root, "moves").toInt();
    box->setWidth(300);
    a->setHeight(60);
    CHECK(a->x() == 110 && a->y() == 20 && at(a) == QPointF(210, 70));
    CHECK(prop(root, "moves").toInt() == moves + 1);
    box->setX(120);
    CHECK(at(a) == QPointF(230, 70));
    // A position has no effect until the popup is released.
    a->setX(3);
    CHECK(a->x() == 110 && at(a) == QPointF(230, 70));
    a->anchors()->resetCenterIn();
    CHECK(a->x() == 3 && a->y() == 9 && at(a) == QPointF(123, 59));
    delete root;
}

// An open popup goes with its parent when that or any ancestor moves, and reads as where its margins put it.
static void testPopupFollowsParent() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 400; height: 300
    property int moves: 0
    Item {
        objectName: "outer"; x: 5; y: 5; width: 50; height: 50
        Item {
            objectName: "inner"; width: 40; height: 40
            Popup { objectName: "plain"; x: 3; y: 4; width: 10; height: 10 }
            Popup { objectName: "centered"; anchors.centerIn: parent; width: 10; height: 10 }
            Popup { objectName: "kept"; x: -30; y: 4; margins: 0; width: 10; height: 10; onXChanged: moves++ }
        }
    }
    Item { objectName: "other"; x: 200; y: 100; width: 10; height: 10 }
}
)");
    CHECK(root != nullptr);
    if (!root)
        return;
    const auto item = [root](const char *name) { return qobject_cast<QQuickItem *>(child(root, name)); };
    const auto popup = [root](const char *name) { return qobject_cast<QQuickPopup *>(child(root, name)); };
    const auto at = [](QQuickPopup *p) { return p->popupItem()->position(); };
    QQuickPopup *plain = popup("plain");
    QQuickPopup *centered = popup("centered");
    QQuickPopup *kept = popup("kept");
    QQuickItem *outer = item("outer");
    QQuickItem *inner = item("inner");
    CHECK(plain && centered && kept && outer && inner);
    if (!plain || !centered || !kept || !outer || !inner)
        return;
    CHECK(kept->x() == -30);
    plain->open();
    centered->open();
    kept->open();
    // The numbers are those of Qt 6.10.
    CHECK(plain->x() == 3 && plain->y() == 4 && at(plain) == QPointF(8, 9));
    CHECK(centered->x() == 15 && at(centered) == QPointF(20, 20));
    const int moves = prop(root, "moves").toInt();
    CHECK(kept->x() == -5 && kept->y() == 4 && at(kept) == QPointF(0, 9));
    outer->setX(100);
    CHECK(plain->x() == 3 && at(plain) == QPointF(103, 9));
    CHECK(centered->x() == 15 && at(centered) == QPointF(115, 20));
    CHECK(kept->x() == -30 && at(kept) == QPointF(70, 9));
    CHECK(prop(root, "moves").toInt() == moves + 1);
    inner->setY(50);
    inner->setWidth(60);
    CHECK(at(plain) == QPointF(103, 59) && at(centered) == QPointF(125, 70) && at(kept) == QPointF(70, 59));
    // The center line is rounded, and not the position.
    inner->setWidth(61);
    CHECK(centered->x() == 26);
    inner->setWidth(60);
    centered->setWidth(11);
    CHECK(centered->x() == 24.5);
    // The ancestors can change, and go.
    inner->setParentItem(item("other"));
    CHECK(at(plain) == QPointF(203, 154));
    item("other")->setX(210);
    CHECK(at(plain) == QPointF(213, 154));
    outer->setX(0);
    CHECK(at(plain) == QPointF(213, 154));
    // A closed popup stays where it was, and one whose parent goes does not follow it.
    plain->close();
    item("other")->setX(220);
    CHECK(at(plain) == QPointF(213, 154));
    plain->open();
    CHECK(at(plain) == QPointF(223, 154));
    std::unique_ptr<QQuickItem> gone(new QQuickItem(root));
    plain->setParentItem(gone.get());
    CHECK(at(plain) == QPointF(3, 4));
    gone.reset();
    root->setX(1);
    delete root;
}

// A popup made in a page or an application window is placed in its content, between the header and the footer.
static void testPopupInContainer() {
    QQuickView view;
    QQuickItem *root = showIn(view, R"(
import QtQuick
import QtQuick.Controls
Item {
    width: 400; height: 400
    Page {
        id: page
        x: 10; y: 20; width: 200; height: 200; padding: 10
        header: Rectangle { implicitHeight: 40 }
        footer: Rectangle { implicitHeight: 20 }
        Popup { objectName: "popup"; width: 50; height: 30; anchors.centerIn: parent }
    }
}
)");
    auto *popup = qobject_cast<QQuickPopup *>(child(root, "popup"));
    CHECK(popup != nullptr);
    if (popup) {
        popup->open();
        CHECK(popup->x() == 65 && popup->y() == 45);
        CHECK(popup->popupItem()->position() == QPointF(85, 115));
    }
    delete root;

    QQmlEngine engine;
    std::unique_ptr<QObject> object(make(engine, R"(
import QtQuick
import QtQuick.Controls
ApplicationWindow {
    width: 300; height: 200; visible: true
    header: Rectangle { implicitHeight: 40 }
    Dialog { objectName: "dialog"; width: 60; height: 60; anchors.centerIn: parent }
}
)"));
    auto *dialog = qobject_cast<QQuickPopup *>(child(object.get(), "dialog"));
    CHECK(dialog != nullptr);
    if (!dialog)
        return;
    wait(50);
    dialog->open();
    CHECK(dialog->x() == 120 && dialog->y() == 50);
    CHECK(dialog->popupItem()->position() == QPointF(120, 90));
}

// Bindings do not run as the tree they are in comes apart, and Component.onDestruction sees it whole.
static void testDestruction() {
    QQmlEngine engine;
    engine.setOutputWarningsToStandardError(false);
    QStringList warnings;
    QObject::connect(&engine, &QQmlEngine::warnings, &engine, [&](const QList<QQmlError> &errors) {
        for (const QQmlError &e : errors)
            warnings.append(e.toString());
    });
    QObject log;
    engine.rootContext()->setContextProperty(QStringLiteral("log"), &log);
    const auto seen = [&log] {
        const QString text = log.objectName();
        log.setObjectName(QString());
        return text;
    };
    QQmlComponent component(&engine);
    component.setData(R"(
import QtQuick
import QtQuick.Controls
Page {
    id: page
    width: 200; height: 200
    property bool loaded: true
    property int copies: 1
    footer: ToolBar { Label { anchors.verticalCenter: parent.verticalCenter; text: "Ready" } }
    Pane { Label { id: label; text: "inner"; width: parent.width } }
    Popup { Label { width: parent.width } }
    Loader {
        active: page.loaded
        sourceComponent: Label {
            text: "loaded"; width: parent.width
            Item { id: part; width: parent.width; height: 5 }
            Component.onDestruction: log.objectName += text + part.height + (parent ? "+" : "-")
        }
    }
    Repeater {
        model: page.copies
        Label { text: "copy"; width: parent.width; Component.onDestruction: log.objectName += text }
    }
    Component { id: maker; Label { text: "made"; width: parent.width; Component.onDestruction: log.objectName += text } }
    function make() { maker.createObject(page).destroy() }
    Component.onCompleted: make()
    Component.onDestruction: log.objectName += "page " + label.text
}
)",
                      QUrl(QStringLiteral("file:///destruction.qml")));
    std::unique_ptr<QObject> root(component.create());
    CHECK(root != nullptr);
    if (!root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return;
    }
    wait(50);
    CHECK(seen() == QLatin1String("made"));
    root->setProperty("loaded", false);
    CHECK(seen() == QLatin1String("loaded5+"));
    root->setProperty("copies", 0);
    CHECK(seen() == QLatin1String("copy"));
    root.reset();
    CHECK(seen() == QLatin1String("page inner"));
    for (const QString &w : std::as_const(warnings))
        std::printf("  %s\n", w.toUtf8().constData());
    CHECK(warnings.isEmpty());
}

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
    testCenteredPopup();
    testPopupFollowsParent();
    testPopupInContainer();
    testDestruction();
    testPartsOfClosedPopups();
    testGuideExample();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Qt Quick Controls tests of the second set passed\n");
    return g_failures ? 1 : 0;
}
