// MIT License - see LICENSE
//
// Tests for Qt Quick Controls on the offscreen platform: buttons and their groups, check boxes and switches,
// sliders, spin boxes, text fields, tab bars, combo boxes, popups and dialogs, StackView, ApplicationWindow,
// and clicks and keys sent to controls in a window.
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

static void testButtons() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
Column {
    property int clicks: 0
    property int toggles: 0
    Button { objectName: "button"; text: "OK"; onClicked: clicks++ }
    CheckBox { objectName: "check"; text: "Wi-Fi"; onToggled: toggles++ }
    Switch { objectName: "switch"; checked: true }
    ButtonGroup { id: group; objectName: "group" }
    RadioButton { objectName: "r1"; text: "One"; ButtonGroup.group: group; checked: true }
    RadioButton { objectName: "r2"; text: "Two"; ButtonGroup.group: group }
    CheckBox { objectName: "tri"; tristate: true; checkState: Qt.PartiallyChecked }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *button = child(root.get(), "button");
    CHECK(button && prop(button, "text").toString() == QLatin1String("OK"));
    CHECK(button && qobject_cast<QQuickItem *>(button)->implicitWidth() > 0);
    CHECK(call(button, "click"));
    CHECK(prop(root.get(), "clicks").toInt() == 1);

    QObject *check = child(root.get(), "check");
    CHECK(check && !prop(check, "checked").toBool());
    CHECK(call(check, "toggle"));
    CHECK(prop(check, "checked").toBool());
    CHECK(prop(check, "checkState").toInt() == Qt::Checked);

    QObject *sw = child(root.get(), "switch");
    CHECK(prop(sw, "checked").toBool());

    QObject *r1 = child(root.get(), "r1");
    QObject *r2 = child(root.get(), "r2");
    QObject *group = child(root.get(), "group");
    CHECK(prop(r1, "checked").toBool() && !prop(r2, "checked").toBool());
    CHECK(call(r2, "click"));
    CHECK(!prop(r1, "checked").toBool() && prop(r2, "checked").toBool());
    CHECK(prop(group, "checkedButton").value<QObject *>() == r2);

    QObject *tri = child(root.get(), "tri");
    CHECK(prop(tri, "checkState").toInt() == Qt::PartiallyChecked);
}

static void testRanges() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
Column {
    Slider { objectName: "slider"; from: 0; to: 10; stepSize: 1; value: 4; width: 200 }
    ProgressBar { objectName: "progress"; value: 0.25 }
    SpinBox { objectName: "spin"; from: 0; to: 5; value: 5 }
    TextField { objectName: "field"; placeholderText: "Name"; text: "Ada" }
    BusyIndicator { objectName: "busy" }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *slider = child(root.get(), "slider");
    CHECK(prop(slider, "value").toReal() == 4);
    CHECK(qFuzzyCompare(prop(slider, "position").toReal(), 0.4));
    CHECK(call(slider, "increase"));
    CHECK(prop(slider, "value").toReal() == 5);
    slider->setProperty("value", 20);
    CHECK(prop(slider, "value").toReal() == 10);

    QObject *progress = child(root.get(), "progress");
    CHECK(qFuzzyCompare(prop(progress, "position").toReal(), 0.25));

    QObject *spin = child(root.get(), "spin");
    CHECK(call(spin, "increase"));
    CHECK(prop(spin, "value").toInt() == 5);
    CHECK(call(spin, "decrease"));
    CHECK(prop(spin, "value").toInt() == 4);

    QObject *field = child(root.get(), "field");
    CHECK(prop(field, "text").toString() == QLatin1String("Ada"));
    CHECK(prop(field, "placeholderText").toString() == QLatin1String("Name"));
    CHECK(prop(child(root.get(), "busy"), "running").toBool());
}

static void testTabBarAndContainers() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
Page {
    objectName: "page"; width: 300; height: 200
    header: TabBar {
        id: bar; objectName: "bar"
        TabButton { text: "One" }
        TabButton { text: "Two" }
        TabButton { text: "Three" }
    }
    StackLayout {
        objectName: "stack"; anchors.fill: parent; currentIndex: bar.currentIndex
        Label { text: "first" }
        Label { text: "second" }
        Label { text: "third" }
    }
    footer: ToolBar { objectName: "tools"; ToolButton { text: "Go" } }
    GroupBox { objectName: "box"; title: "Box" }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *bar = child(root.get(), "bar");
    CHECK(prop(bar, "count").toInt() == 3);
    CHECK(prop(bar, "currentIndex").toInt() == 0);
    CHECK(call(bar, "incrementCurrentIndex"));
    CHECK(prop(bar, "currentIndex").toInt() == 1);
    CHECK(prop(child(root.get(), "stack"), "currentIndex").toInt() == 1);
    auto *barItem = qobject_cast<QQuickItem *>(bar);
    auto *tools = qobject_cast<QQuickItem *>(child(root.get(), "tools"));
    CHECK(barItem && barItem->y() == 0 && barItem->width() == 300);
    CHECK(tools && tools->y() + tools->height() == 200);
    CHECK(prop(child(root.get(), "box"), "title").toString() == QLatin1String("Box"));
}

static void testComboBox() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
Item {
    ComboBox { objectName: "names"; model: ["Red", "Green", "Blue"] }
    ComboBox {
        objectName: "objects"; textRole: "name"; valueRole: "code"
        model: [{ name: "Australia", code: "AU" }, { name: "Japan", code: "JP" }]
        currentIndex: 1
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *names = child(root.get(), "names");
    CHECK(prop(names, "count").toInt() == 3);
    CHECK(prop(names, "currentIndex").toInt() == 0);
    CHECK(prop(names, "currentText").toString() == QLatin1String("Red"));
    CHECK(call(names, "incrementCurrentIndex"));
    CHECK(prop(names, "currentText").toString() == QLatin1String("Green"));
    int found = -1;
    QMetaObject::invokeMethod(names, "find", Q_RETURN_ARG(int, found), Q_ARG(QString, QStringLiteral("Blue")));
    CHECK(found == 2);

    QObject *objects = child(root.get(), "objects");
    CHECK(prop(objects, "currentText").toString() == QLatin1String("Japan"));
    CHECK(prop(objects, "currentValue").toString() == QLatin1String("JP"));
}

static void testStackView() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
Item {
    width: 200; height: 100
    property int depthAfterPush: 0
    property string topAfterPop
    property bool go: false
    onGoChanged: run()
    Component { id: page; Rectangle { property string name } }
    StackView {
        id: stack; objectName: "stack"; anchors.fill: parent
        initialItem: Rectangle { objectName: "first"; property string name: "first" }
    }
    function run() {
        stack.push(page, { name: "second" })
        depthAfterPush = stack.depth
        stack.pop()
        topAfterPop = stack.currentItem.name
    }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    QObject *stack = child(root.get(), "stack");
    CHECK(prop(stack, "depth").toInt() == 1);
    auto *first = qobject_cast<QQuickItem *>(child(root.get(), "first"));
    CHECK(first && first->width() == 200 && first->height() == 100);
    root->setProperty("go", true);
    CHECK(prop(root.get(), "depthAfterPush").toInt() == 2);
    CHECK(prop(root.get(), "topAfterPop").toString() == QLatin1String("first"));
    CHECK(prop(stack, "depth").toInt() == 1);
}

static void testInWindow() {
    QQuickView view;
    view.resize(240, 160);
    QQmlComponent component(view.engine());
    component.setData(QByteArray(R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
Item {
    width: 240; height: 160
    property int clicks: 0
    property int acceptCount: 0
    Button { objectName: "button"; x: 10; y: 10; text: "Press"; onClicked: clicks++ }
    CheckBox { objectName: "check"; x: 10; y: 60; text: "Check" }
    Dialog {
        objectName: "dialog"; title: "Save?"; standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: acceptCount++
    }
    Popup { objectName: "popup"; x: 20; y: 20; width: 100; height: 50; focus: true }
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
    view.show();
    wait(20);

    auto *button = qobject_cast<QQuickItem *>(child(root, "button"));
    CHECK(button != nullptr);
    if (button) {
        click(&view, centre(button));
        CHECK(prop(root, "clicks").toInt() == 1);
        // A press and hold that leaves the button before release does not click.
        const QPointF inside = centre(button);
        QMouseEvent press(QEvent::MouseButtonPress, inside, inside, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view, &press);
        CHECK(prop(button, "pressed").toBool());
        const QPointF outside(230, 150);
        QMouseEvent release(QEvent::MouseButtonRelease, outside, outside, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view, &release);
        CHECK(prop(root, "clicks").toInt() == 1);
        CHECK(!prop(button, "pressed").toBool());
    }

    auto *check = qobject_cast<QQuickItem *>(child(root, "check"));
    if (check) {
        click(&view, centre(check));
        CHECK(prop(check, "checked").toBool());
        check->forceActiveFocus();
        key(&view, Qt::Key_Space);
        CHECK(!prop(check, "checked").toBool());
    }

    // The window draws the controls: the button's background is not the window's colour.
    const QImage image = view.grabWindow();
    CHECK(!image.isNull());
    if (!image.isNull() && button) {
        const QPointF p = button->mapToScene(QPointF(4, button->height() / 2));
        CHECK(image.pixelColor(p.toPoint()) != image.pixelColor(235, 155));
    }

    QObject *popup = child(root, "popup");
    CHECK(popup && !prop(popup, "visible").toBool());
    CHECK(call(popup, "open"));
    CHECK(prop(popup, "opened").toBool());
    key(&view, Qt::Key_Escape);
    CHECK(!prop(popup, "visible").toBool());
    CHECK(call(popup, "open"));
    click(&view, QPointF(230, 150));
    CHECK(!prop(popup, "visible").toBool());

    QObject *dialog = child(root, "dialog");
    CHECK(call(dialog, "open"));
    CHECK(prop(dialog, "visible").toBool());
    CHECK(call(dialog, "accept"));
    CHECK(prop(root, "acceptCount").toInt() == 1);
    CHECK(!prop(dialog, "visible").toBool());
    CHECK(prop(dialog, "result").toInt() == 1);
    delete root;
}

static void testApplicationWindow() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
ApplicationWindow {
    width: 300; height: 200
    header: ToolBar { objectName: "header"; implicitHeight: 40 }
    footer: Label { objectName: "footer"; text: "Ready" }
    Rectangle { objectName: "body"; anchors.fill: parent }
}
)"));
    CHECK(root != nullptr);
    if (!root)
        return;
    auto *window = qobject_cast<QQuickWindow *>(root.get());
    CHECK(window != nullptr);
    auto *header = qobject_cast<QQuickItem *>(child(root.get(), "header"));
    auto *footer = qobject_cast<QQuickItem *>(child(root.get(), "footer"));
    auto *body = qobject_cast<QQuickItem *>(child(root.get(), "body"));
    CHECK(header && header->height() == 40 && header->width() == 300);
    CHECK(footer && body);
    if (header && footer && body) {
        // The content sits between the header and the footer.
        const QPointF top = body->mapToScene(QPointF(0, 0));
        CHECK(top.y() == 40);
        CHECK(top.y() + body->height() == footer->mapToScene(QPointF(0, 0)).y());
    }
}

// The example in the Controls section of the Nt Quick guide.
static void testGuideExample() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"(
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    width: 360; height: 240; visible: true
    header: ToolBar { Label { text: "Settings"; anchors.centerIn: parent } }
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 12
        Switch { id: wifi; text: "Wi-Fi" }
        Slider { Layout.fillWidth: true; enabled: wifi.checked }
        ComboBox { model: ["Low", "Medium", "High"] }
        Button { text: "Apply"; onClicked: confirm.open() }
    }
    Dialog { id: confirm; title: "Apply?"; standardButtons: Dialog.Ok | Dialog.Cancel; modal: true }
}
)"));
    CHECK(root != nullptr);
    wait(20);
}

int main(int argc, char **argv) {
    ::setenv("QT_QPA_PLATFORM", "offscreen", 1);
    QGuiApplication app(argc, argv);
    testButtons();
    testRanges();
    testTabBarAndContainers();
    testComboBox();
    testStackView();
    testInWindow();
    testApplicationWindow();
    testGuideExample();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all Qt Quick Controls tests passed\n");
    return g_failures ? 1 : 0;
}
