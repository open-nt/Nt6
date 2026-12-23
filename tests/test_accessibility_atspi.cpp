// MIT License - see LICENSE
//
// Tests for the AT-SPI2 bridge of accessibility on a private bus: stand-ins for the accessibility bus launcher
// (org.a11y.Bus) and the registry (org.a11y.atspi.Registry), and a client in the place of a screen reader that walks
// the tree, reads roles, names, states, text and values, triggers actions and listens to the event signals.
#include <QtCore>
#include <QtDBus/QtDBus>
#include <QtGui/qaccessible.h>
#include <QtTest/qtest.h>
#include <QtWidgets/qapplication.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qcheckbox.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qlineedit.h>
#include <QtWidgets/qpushbutton.h>
#include <QtWidgets/qslider.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool waitFor(const std::function<bool()> &done, int ms = 5000) { return QTest::qWaitFor(done, ms); }

// An AT-SPI2 object reference, (so).
struct Ref {
    QString service;
    QDBusObjectPath path;
};

static QDBusArgument &operator<<(QDBusArgument &argument, const Ref &ref) {
    argument.beginStructure();
    argument << ref.service << ref.path;
    argument.endStructure();
    return argument;
}

static const QDBusArgument &operator>>(const QDBusArgument &argument, Ref &ref) {
    argument.beginStructure();
    argument >> ref.service >> ref.path;
    argument.endStructure();
    return argument;
}

// Starts a private dbus-daemon before the application exists, as the session bus of the test.
struct Daemon {
    QString address;
    long pid = 0;
    char dir[64] = "/tmp/nt-atspi-XXXXXX";

    bool start() {
#ifndef NT_DBUS_DAEMON
        return false;
#else
        if (!mkdtemp(dir))
            return false;
        const QString config = QString::fromLatin1(dir) + "/bus.conf";
        QFile f(config);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        f.write(QStringLiteral("<busconfig><type>session</type><listen>unix:dir=%1</listen>"
                               "<auth>EXTERNAL</auth><policy context=\"default\">"
                               "<allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/>"
                               "<allow own=\"*\"/></policy></busconfig>")
                    .arg(QString::fromLatin1(dir))
                    .toUtf8());
        f.close();
        const QByteArray command = QByteArray(NT_DBUS_DAEMON) + " --fork --print-address=1 --print-pid=1 " +
                                   "--config-file=" + config.toLocal8Bit();
        FILE *out = popen(command.constData(), "r");
        if (!out)
            return false;
        char line[512];
        if (std::fgets(line, sizeof line, out))
            address = QString::fromLocal8Bit(line).trimmed();
        if (std::fgets(line, sizeof line, out))
            pid = std::strtol(line, nullptr, 10);
        pclose(out);
        return !address.isEmpty() && pid > 0;
#endif
    }
    ~Daemon() {
        if (pid > 0)
            kill(static_cast<pid_t>(pid), SIGTERM);
    }
};

// org.a11y.Bus: says whether an assistive technology runs, and where the accessibility bus is.
class FakeLauncher : public QDBusVirtualObject {
public:
    QString address;
    bool enabled = true;

    QString introspect(const QString &) const override { return QString(); }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override {
        if (message.member() == QLatin1String("GetAll")) {
            QVariantMap status{{QStringLiteral("IsEnabled"), enabled}, {QStringLiteral("ScreenReaderEnabled"), false}};
            return connection.send(message.createReply(QVariant(status)));
        }
        if (message.member() == QLatin1String("GetAddress"))
            return connection.send(message.createReply(address));
        return connection.send(message.createReply());
    }
};

// org.a11y.atspi.Registry: takes the root of the application.
class FakeRegistry : public QDBusVirtualObject {
public:
    QString embedded; // the bus name of the application, once Embed came
    int unembeds = 0;

    QString introspect(const QString &) const override { return QString(); }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override {
        if (message.member() == QLatin1String("Embed")) {
            const Ref ref = qdbus_cast<Ref>(message.arguments().value(0).value<QDBusArgument>());
            embedded = ref.service;
            const Ref registry{QStringLiteral("org.a11y.atspi.Registry"),
                               QDBusObjectPath(QStringLiteral("/org/a11y/atspi/accessible/root"))};
            return connection.send(message.createReply(QVariant::fromValue(registry)));
        }
        if (message.member() == QLatin1String("Unembed"))
            ++unembeds;
        return connection.send(message.createReply());
    }
};

// Hears the event signals of the bridge.
class Listener : public QObject {
    Q_OBJECT
public:
    QStringList states;     // "detail=detail1"
    QStringList properties; // "detail"
    QStringList texts;      // "detail:position:text"
    QStringList announcements;

public slots:
    void stateChanged(const QString &detail, int detail1, int, const QDBusVariant &, const QVariantMap &) {
        states.append(detail + QLatin1Char('=') + QString::number(detail1));
    }
    void propertyChange(const QString &detail, int, int, const QDBusVariant &, const QVariantMap &) {
        properties.append(detail);
    }
    void textChanged(const QString &detail, int detail1, int, const QDBusVariant &value, const QVariantMap &) {
        texts.append(detail + QLatin1Char(':') + QString::number(detail1) + QLatin1Char(':') +
                     value.variant().toString());
    }
    void announcement(const QString &, int, int, const QDBusVariant &value, const QVariantMap &) {
        announcements.append(value.variant().toString());
    }
};

static QString g_app;

static QDBusMessage call(const QString &path, const char *interface, const char *member,
                         const QVariantList &args = {}) {
    QDBusMessage m =
        QDBusMessage::createMethodCall(g_app, path, QString::fromLatin1(interface), QString::fromLatin1(member));
    m.setArguments(args);
    return QDBusConnection::sessionBus().call(m, QDBus::BlockWithGui, 5000);
}

static QVariant first(const QDBusMessage &reply) { return reply.arguments().value(0); }

static QVariant get(const QString &path, const char *interface, const char *name) {
    QVariant v = first(call(path, "org.freedesktop.DBus.Properties", "Get",
                            {QString::fromLatin1(interface), QString::fromLatin1(name)}));
    while (v.canConvert<QDBusVariant>())
        v = v.value<QDBusVariant>().variant();
    return v;
}

static QList<Ref> children(const QString &path) {
    return qdbus_cast<QList<Ref>>(first(call(path, "org.a11y.atspi.Accessible", "GetChildren")).value<QDBusArgument>());
}

static uint role(const QString &path) { return first(call(path, "org.a11y.atspi.Accessible", "GetRole")).toUInt(); }

static QString name(const QString &path) { return get(path, "org.a11y.atspi.Accessible", "Name").toString(); }

static bool hasState(const QString &path, uint state) {
    const QList<uint> bits =
        qdbus_cast<QList<uint>>(first(call(path, "org.a11y.atspi.Accessible", "GetState")).value<QDBusArgument>());
    if (bits.size() != 2)
        return false;
    return state < 32 ? (bits.at(0) >> state) & 1u : (bits.at(1) >> (state - 32)) & 1u;
}

// The child of `path` whose name is `wanted`.
static QString childNamed(const QString &path, const QString &wanted) {
    for (const Ref &r : children(path))
        if (name(r.path.path()) == wanted)
            return r.path.path();
    return QString();
}

int main(int argc, char **argv) {
    Daemon daemon;
    if (!daemon.start()) {
        std::printf("SKIP the AT-SPI tests: they need dbus-daemon\n");
        return 0;
    }
    qputenv("DBUS_SESSION_BUS_ADDRESS", daemon.address.toLocal8Bit());
    qputenv("NT_ACCESSIBILITY_OFFSCREEN", "1");
    qunsetenv("AT_SPI_BUS_ADDRESS");
    qunsetenv("NO_AT_BRIDGE");
    qunsetenv("QT_LINUX_ACCESSIBILITY_ALWAYS_ON");
    qDBusRegisterMetaType<Ref>();
    qDBusRegisterMetaType<QList<Ref>>();

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("atspi-test"));
    QDBusConnection bus = QDBusConnection::sessionBus();
    CHECK(bus.isConnected());
    FakeLauncher launcher;
    launcher.address = daemon.address;
    FakeRegistry registry;
    CHECK(bus.registerService(QStringLiteral("org.a11y.Bus")));
    CHECK(bus.registerVirtualObject(QStringLiteral("/org/a11y/bus"), &launcher));
    CHECK(bus.registerService(QStringLiteral("org.a11y.atspi.Registry")));
    CHECK(bus.registerVirtualObject(QStringLiteral("/org/a11y/atspi/accessible/root"), &registry));

    // The bridge asks the launcher, connects to the accessibility bus and gives its root to the registry.
    CHECK(waitFor([&] { return !registry.embedded.isEmpty(); }));
    CHECK(QAccessible::isActive());
    g_app = registry.embedded;
    if (g_app.isEmpty()) {
        std::printf("FAIL: the bridge never registered\n");
        return 1;
    }

    Listener listener;
    for (const char *member : {"StateChanged", "PropertyChange", "TextChanged", "Announcement"}) {
        const QString slot =
            QStringLiteral("1%1(QString,int,int,QDBusVariant,QVariantMap)")
                .arg(QString::fromLatin1(member) == QLatin1String("StateChanged")     ? "stateChanged"
                     : QString::fromLatin1(member) == QLatin1String("PropertyChange") ? "propertyChange"
                     : QString::fromLatin1(member) == QLatin1String("TextChanged")    ? "textChanged"
                                                                                      : "announcement");
        CHECK(bus.connect(g_app, QString(), QStringLiteral("org.a11y.atspi.Event.Object"), QString::fromLatin1(member),
                          &listener, slot.toLatin1().constData()));
    }

    QWidget window;
    window.setWindowTitle(QStringLiteral("Settings"));
    auto *layout = new QVBoxLayout(&window);
    auto *label = new QLabel(QStringLiteral("&Name:"));
    auto *edit = new QLineEdit(QStringLiteral("hello"));
    label->setBuddy(edit);
    auto *save = new QPushButton(QStringLiteral("Save"));
    auto *wifi = new QCheckBox(QStringLiteral("Wi-Fi"));
    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 10);
    slider->setValue(3);
    for (QWidget *w : std::initializer_list<QWidget *>{label, edit, save, wifi, slider})
        layout->addWidget(w);
    int clicks = 0;
    QObject::connect(save, &QPushButton::clicked, save, [&clicks] { ++clicks; });
    window.show();

    // The root is the application: its toolkit, and the window as its child.
    const QString root = QStringLiteral("/org/a11y/atspi/accessible/root");
    CHECK(role(root) == 75); // application
    CHECK(name(root) == QLatin1String("atspi-test"));
    CHECK(get(root, "org.a11y.atspi.Application", "ToolkitName").toString() == QLatin1String("Qt"));
    QDBusMessage setId = call(
        root, "org.freedesktop.DBus.Properties", "Set",
        {QStringLiteral("org.a11y.atspi.Application"), QStringLiteral("Id"), QVariant::fromValue(QDBusVariant(42))});
    CHECK(setId.type() == QDBusMessage::ReplyMessage);
    CHECK(get(root, "org.a11y.atspi.Application", "Id").toInt() == 42);
    const QString win = childNamed(root, QStringLiteral("Settings"));
    CHECK(!win.isEmpty());
    CHECK(role(win) == 23); // frame
    CHECK(get(win, "org.a11y.atspi.Accessible", "ChildCount").toInt() == 5);
    const Ref winParent = qdbus_cast<Ref>(get(win, "org.a11y.atspi.Accessible", "Parent").value<QDBusArgument>());
    CHECK(winParent.path.path() == root);

    // A button: role, states, actions, and pressing it.
    const QString button = childNamed(win, QStringLiteral("Save"));
    CHECK(!button.isEmpty());
    CHECK(role(button) == 43); // push button
    CHECK(first(call(button, "org.a11y.atspi.Accessible", "GetRoleName")).toString() == QLatin1String("push button"));
    CHECK(hasState(button, 8) && hasState(button, 24) && hasState(button, 30)); // enabled, sensitive, visible
    const QStringList ifaces = first(call(button, "org.a11y.atspi.Accessible", "GetInterfaces")).toStringList();
    CHECK(ifaces.contains(QLatin1String("org.a11y.atspi.Action")));
    CHECK(ifaces.contains(QLatin1String("org.a11y.atspi.Component")));
    CHECK(get(button, "org.a11y.atspi.Action", "NActions").toInt() >= 1);
    CHECK(first(call(button, "org.a11y.atspi.Action", "GetName", {0})).toString() == QLatin1String("Press"));
    CHECK(first(call(button, "org.a11y.atspi.Accessible", "GetIndexInParent")).toInt() == 2);
    call(button, "org.a11y.atspi.Action", "DoAction", {0});
    CHECK(waitFor([&] { return clicks == 1; }));
    const QDBusMessage extents = call(button, "org.a11y.atspi.Component", "GetExtents", {0u});
    CHECK(extents.type() == QDBusMessage::ReplyMessage);
    CHECK(extents.signature() == QLatin1String("(iiii)"));

    // A check box toggled from the screen reader, and the state change it hears.
    const QString check = childNamed(win, QStringLiteral("Wi-Fi"));
    CHECK(role(check) == 7); // check box
    CHECK(!hasState(check, 4));
    CHECK(call(check, "org.a11y.atspi.Action", "GetActions").signature() == QLatin1String("a(sss)"));
    call(check, "org.a11y.atspi.Action", "DoAction", {0});
    CHECK(waitFor([&] { return wifi->isChecked(); }));
    CHECK(hasState(check, 4)); // checked
    CHECK(waitFor([&] { return listener.states.contains(QLatin1String("checked=1")); }));

    // A line edit: its label, its text, and editing it.
    const QString field = childNamed(win, QStringLiteral("Name:"));
    QString text;
    for (const Ref &r : children(win))
        if (role(r.path.path()) == 79) // entry
            text = r.path.path();
    CHECK(!text.isEmpty());
    CHECK(name(text) == QLatin1String("Name:"));
    CHECK(!field.isEmpty()); // the label (29) or the entry, by name
    CHECK(first(call(text, "org.a11y.atspi.Text", "GetText", {0, -1})).toString() == QLatin1String("hello"));
    CHECK(get(text, "org.a11y.atspi.Text", "CharacterCount").toInt() == 5);
    const QDBusMessage word = call(text, "org.a11y.atspi.Text", "GetStringAtOffset", {1, 1u});
    CHECK(word.arguments().size() == 3 && word.arguments().at(0).toString() == QLatin1String("hello") &&
          word.arguments().at(1).toInt() == 0 && word.arguments().at(2).toInt() == 5);
    CHECK(hasState(text, 7) && hasState(text, 26)); // editable, single line
    call(text, "org.a11y.atspi.EditableText", "InsertText", {5, QStringLiteral(" world"), 6});
    CHECK(edit->text() == QLatin1String("hello world"));
    CHECK(waitFor([&] { return listener.texts.contains(QLatin1String("insert:5: world")); }));
    const QDBusMessage relations = call(text, "org.a11y.atspi.Accessible", "GetRelationSet");
    CHECK(relations.signature() == QLatin1String("a(ua(so))"));

    // Focus is told as a state change.
    listener.states.clear();
    window.activateWindow();
    save->setFocus();
    edit->setFocus();
    CHECK(waitFor([&] { return listener.states.contains(QLatin1String("focused=1")); }));
    CHECK(hasState(text, 12)); // focused

    // A slider's value, read and set.
    QString value;
    for (const Ref &r : children(win))
        if (role(r.path.path()) == 51) // slider
            value = r.path.path();
    CHECK(!value.isEmpty());
    CHECK(get(value, "org.a11y.atspi.Value", "CurrentValue").toDouble() == 3.0);
    CHECK(get(value, "org.a11y.atspi.Value", "MaximumValue").toDouble() == 10.0);
    call(value, "org.freedesktop.DBus.Properties", "Set",
         {QStringLiteral("org.a11y.atspi.Value"), QStringLiteral("CurrentValue"),
          QVariant::fromValue(QDBusVariant(7.0))});
    CHECK(slider->value() == 7);
    CHECK(waitFor([&] { return listener.properties.contains(QLatin1String("accessible-value")); }));

    // Names, and announcements.
    save->setAccessibleName(QStringLiteral("Store"));
    CHECK(waitFor([&] { return listener.properties.contains(QLatin1String("accessible-name")); }));
    CHECK(name(button) == QLatin1String("Store"));
    QAccessibleAnnouncementEvent announcement(&window, QStringLiteral("Saved"));
    QAccessible::updateAccessibility(&announcement);
    CHECK(waitFor([&] { return listener.announcements.contains(QLatin1String("Saved")); }));

    // An object that is gone is an error, not a crash.
    const QDBusMessage gone =
        call(QStringLiteral("/org/a11y/atspi/accessible/999999"), "org.a11y.atspi.Accessible", "GetRole");
    CHECK(gone.type() == QDBusMessage::ErrorMessage);

    // When the desktop says no assistive technology runs any more, the bridge leaves.
    launcher.enabled = false;
    QDBusMessage changed =
        QDBusMessage::createSignal(QStringLiteral("/org/a11y/bus"), QStringLiteral("org.freedesktop.DBus.Properties"),
                                   QStringLiteral("PropertiesChanged"));
    changed.setArguments({QStringLiteral("org.a11y.Status"),
                          QVariantMap{{QStringLiteral("IsEnabled"), QVariant::fromValue(QDBusVariant(false))}},
                          QStringList()});
    bus.send(changed);
    CHECK(waitFor([&] { return !QAccessible::isActive(); }));
    CHECK(waitFor([&] { return registry.unembeds == 1; }));

    if (g_failures == 0)
        std::printf("All AT-SPI tests passed\n");
    return g_failures == 0 ? 0 : 1;
}

#include "test_accessibility_atspi.moc"
