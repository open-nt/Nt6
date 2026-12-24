// MIT License - see LICENSE
//
// Tests for accessibility with Nt Quick on the offscreen platform: the Accessible attached type, the interfaces of
// items, controls and windows, and the events they send, caught with an update handler.
#include <QtCore/qcoreapplication.h>
#include <QtGui/qaccessible.h>
#include <QtGui/qguiapplication.h>
#include <QtQml/QtQml>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickwindow.h>

#include <cstdio>
#include <memory>
#include <vector>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

struct Seen {
    QAccessible::Event type;
    QObject *object;
    QString text;
    QAccessible::State changed;
    QVariant value;
};

static std::vector<Seen> g_events;

static void record(QAccessibleEvent *event) {
    Seen s{event->type(), event->object(), QString(), {}, {}};
    if (event->type() == QAccessible::StateChanged)
        s.changed = static_cast<QAccessibleStateChangeEvent *>(event)->changedStates();
    else if (event->type() == QAccessible::ValueChanged)
        s.value = static_cast<QAccessibleValueChangeEvent *>(event)->value();
    else if (event->type() == QAccessible::Announcement)
        s.text = static_cast<QAccessibleAnnouncementEvent *>(event)->message();
    else if (event->type() == QAccessible::TextUpdated)
        s.text = static_cast<QAccessibleTextUpdateEvent *>(event)->textInserted();
    else if (QAccessibleInterface *iface = event->accessibleInterface())
        s.text = iface->text(QAccessible::Name);
    g_events.push_back(s);
}

static const Seen *find(QAccessible::Event type, const QObject *object) {
    for (const Seen &s : g_events)
        if (s.type == type && s.object == object)
            return &s;
    return nullptr;
}

static QAccessibleInterface *iface(QObject *o) { return QAccessible::queryAccessibleInterface(o); }

static const char *const kQml = R"(
import QtQuick 2.15
import QtQuick.Controls 2.15
Item {
    id: root
    width: 320; height: 400
    property int clicks: 0
    property int presses: 0
    property string newName: ""
    property bool saved: false

    Column {
        Text { objectName: "title"; text: "Welcome" }
        Button { objectName: "ok"; text: "OK"; onClicked: root.clicks++ }
        CheckBox { objectName: "check"; text: "Wi-Fi" }
        Slider { objectName: "slider"; from: 0; to: 10; value: 4; stepSize: 1 }
        TextField { objectName: "field"; placeholderText: "Name"; text: "Ada" }
        Rectangle {
            id: custom
            objectName: "custom"
            width: 20; height: 20
            Accessible.role: Accessible.Button
            Accessible.name: root.newName === "" ? "Play" : root.newName
            property bool sayIt: root.saved
            onSayItChanged: Accessible.announce("Saved", Accessible.Assertive)
            Accessible.description: "Starts playing"
            Accessible.onPressAction: root.presses++
        }
        Rectangle { objectName: "plain"; width: 10; height: 10 }
        Text { objectName: "hidden"; text: "Secret"; Accessible.ignored: true }
    }
}
)";

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QAccessible::installUpdateHandler(record);
    QAccessible::setActive(true);

    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(QByteArray(kQml), QUrl(QStringLiteral("file:///accessible.qml")));
    std::unique_ptr<QObject> root(component.create());
    if (!root) {
        std::printf("FAIL: %s\n", component.errorString().toUtf8().constData());
        return 1;
    }
    QQuickWindow window;
    window.setTitle(QStringLiteral("Player"));
    window.resize(320, 400);
    auto *rootItem = qobject_cast<QQuickItem *>(root.get());
    rootItem->setParentItem(window.contentItem());
    window.show();

    auto item = [&](const char *name) { return root->findChild<QQuickItem *>(QString::fromLatin1(name)); };

    // The window is a child of the application; the items that say what they are are its children.
    QAccessibleInterface *w = iface(&window);
    CHECK(w && w->role() == QAccessible::Window);
    CHECK(w && w->text(QAccessible::Name) == QLatin1String("Player"));
    CHECK(w && w->parent() == iface(&app));
    CHECK(iface(&app)->indexOfChild(w) >= 0);
    CHECK(w && w->childCount() == 6);
    CHECK(w && w->child(0) == iface(item("title")));
    CHECK(w && w->child(5) == iface(item("custom")));
    CHECK(w && w->indexOfChild(iface(item("slider"))) == 3);

    QAccessibleInterface *title = iface(item("title"));
    CHECK(title && title->role() == QAccessible::StaticText);
    CHECK(title && title->text(QAccessible::Name) == QLatin1String("Welcome"));
    CHECK(title && title->parent() == w);
    CHECK(title && !title->rect().isEmpty());

    // A button: its name, no children of its own, and pressing it.
    QAccessibleInterface *ok = iface(item("ok"));
    CHECK(ok && ok->role() == QAccessible::Button);
    CHECK(ok && ok->text(QAccessible::Name) == QLatin1String("OK"));
    CHECK(ok && ok->childCount() == 0);
    CHECK(ok && ok->actionInterface() &&
          ok->actionInterface()->actionNames().contains(QAccessibleActionInterface::pressAction()));
    if (ok && ok->actionInterface())
        ok->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    CHECK(root->property("clicks").toInt() == 1);

    // A check box toggles and says so.
    QAccessibleInterface *check = iface(item("check"));
    CHECK(check && check->role() == QAccessible::CheckBox && check->state().checkable && !check->state().checked);
    g_events.clear();
    if (check && check->actionInterface())
        check->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
    CHECK(item("check")->property("checked").toBool());
    CHECK(check && check->state().checked);
    const Seen *toggled = find(QAccessible::StateChanged, item("check"));
    CHECK(toggled && toggled->changed.checked);

    // A slider's value and range.
    QAccessibleInterface *slider = iface(item("slider"));
    CHECK(slider && slider->role() == QAccessible::Slider);
    QAccessibleValueInterface *value = slider ? slider->valueInterface() : nullptr;
    CHECK(value && value->currentValue().toDouble() == 4.0);
    CHECK(value && value->maximumValue().toDouble() == 10.0 && value->minimumStepSize().toDouble() == 1.0);
    g_events.clear();
    if (value)
        value->setCurrentValue(6);
    CHECK(item("slider")->property("value").toDouble() == 6.0);
    const Seen *moved = find(QAccessible::ValueChanged, item("slider"));
    CHECK(moved && moved->value.toDouble() == 6.0);
    if (slider && slider->actionInterface())
        slider->actionInterface()->doAction(QAccessibleActionInterface::increaseAction());
    CHECK(item("slider")->property("value").toDouble() == 7.0);

    // A text field: the placeholder names it, its text is its value, and it can be edited.
    QAccessibleInterface *field = iface(item("field"));
    CHECK(field && field->role() == QAccessible::EditableText);
    CHECK(field && field->text(QAccessible::Name) == QLatin1String("Name"));
    CHECK(field && field->text(QAccessible::Value) == QLatin1String("Ada"));
    CHECK(field && field->state().editable && !field->state().readOnly);
    CHECK(field && field->textInterface() && field->textInterface()->characterCount() == 3);
    g_events.clear();
    if (field && field->editableTextInterface())
        field->editableTextInterface()->insertText(3, QStringLiteral(" Lovelace"));
    CHECK(item("field")->property("text").toString() == QLatin1String("Ada Lovelace"));
    CHECK(find(QAccessible::TextUpdated, item("field")));

    // An item that QML made accessible: its role, name, description, and its press action reaching QML.
    QAccessibleInterface *custom = iface(item("custom"));
    CHECK(custom && custom->role() == QAccessible::Button);
    CHECK(custom && custom->text(QAccessible::Name) == QLatin1String("Play"));
    CHECK(custom && custom->text(QAccessible::Description) == QLatin1String("Starts playing"));
    if (custom && custom->actionInterface())
        custom->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    CHECK(root->property("presses").toInt() == 1);

    // Plain items and ignored ones are not in the tree.
    for (int i = 0; w && i < w->childCount(); ++i) {
        QObject *o = w->child(i)->object();
        CHECK(o != item("plain") && o != item("hidden"));
    }

    // Changes made in QML are told as events.
    g_events.clear();
    root->setProperty("newName", QStringLiteral("Pause"));
    const Seen *renamed = find(QAccessible::NameChanged, item("custom"));
    CHECK(renamed && renamed->text == QLatin1String("Pause"));
    g_events.clear();
    root->setProperty("saved", true);
    const Seen *said = find(QAccessible::Announcement, item("custom"));
    CHECK(said && said->text == QLatin1String("Saved"));

    // Focus.
    g_events.clear();
    window.requestActivate();
    item("field")->forceActiveFocus();
    CHECK(find(QAccessible::Focus, item("field")));
    CHECK(w && w->focusChild() == field);
    CHECK(field && field->state().focused);

    QAccessible::installUpdateHandler(nullptr);
    if (g_failures == 0)
        std::printf("All Quick accessibility tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
