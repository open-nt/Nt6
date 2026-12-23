// MIT License - see LICENSE
//
// Tests for the QML engine of Nt Qml: documents, bindings and their dependencies, ids, declared properties,
// signals and functions, aliases, enumerations, C++ types, types written in QML, modules, components,
// Timer, Connections, singletons, contexts and errors, attached properties, value sources, QQmlProperty, the QtCore
// module (Settings, StandardPaths, permissions) and WorkerScript.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qpointer.h>
#include <QtCore/qsettings.h>
#include <QtCore/qstandardpaths.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtCore/qtranslator.h>
#include <QtQml/QtQml>

#include "qml_classes.h"

#include <cstdio>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

// Makes the root object of `qml`; prints the errors if it cannot.
static QObject *make(QQmlEngine &engine, const char *qml, const QUrl &url = QUrl(QStringLiteral("file:///test.qml"))) {
    QQmlComponent component(&engine);
    component.setData(QByteArray(qml), url);
    QObject *o = component.create();
    if (!o)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    return o;
}

static QVariant prop(QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// Translates every text to "[context|source|disambiguation|n]", except "keep".
class EchoTranslator : public QTranslator {
public:
    QString translate(const char *context, const char *source, const char *disambiguation, int n) const override {
        if (QByteArray(source) == "keep")
            return QString();
        return QStringLiteral("[%1|%2|%3|%4]")
            .arg(QString::fromUtf8(context), QString::fromUtf8(source), QString::fromUtf8(disambiguation))
            .arg(n);
    }
    bool isEmpty() const override { return false; }
};

// Declared properties are seen from C++ from the start, also with no value or one equal to the default.
static void testDeclaredDefaults() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml 2.15
        QtObject {
            property real zero: 0
            property int none
            property bool off: false
            property string empty: ""
        }
    )QML"));
    CHECK(root);
    if (!root)
        return;
    CHECK(prop(root.get(), "zero").isValid() && prop(root.get(), "zero").toDouble() == 0.0);
    CHECK(prop(root.get(), "none").isValid() && prop(root.get(), "none").toInt() == 0);
    CHECK(prop(root.get(), "off").isValid() && !prop(root.get(), "off").toBool());
    CHECK(prop(root.get(), "empty").isValid() && prop(root.get(), "empty").toString().isEmpty());
    CHECK(QQmlProperty(root.get(), QStringLiteral("zero")).isValid());
    CHECK(QQmlProperty::write(root.get(), QStringLiteral("zero"), 2.5));
    CHECK(prop(root.get(), "zero").toDouble() == 2.5);
}

static void testRetranslate() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml 2.15
        QtObject {
            property int count: 2
            property string label: qsTr("Hi")
            property string files: qsTranslate("Files", "Some", "", count)
            property string plain: "Hi"
        }
    )QML"));
    CHECK(root && prop(root.get(), "label").toString() == "Hi");
    EchoTranslator translator;
    QCoreApplication::installTranslator(&translator);
    CHECK(prop(root.get(), "label").toString() == "Hi"); // until retranslate()
    engine.retranslate();
    CHECK(prop(root.get(), "label").toString() == "[test|Hi||-1]" &&
          prop(root.get(), "files").toString() == "[Files|Some||2]" && prop(root.get(), "plain").toString() == "Hi");
    root->setProperty("count", 5);
    CHECK(prop(root.get(), "files").toString() == "[Files|Some||5]");
    QCoreApplication::removeTranslator(&translator);
    engine.retranslate();
    CHECK(prop(root.get(), "label").toString() == "Hi" && prop(root.get(), "files").toString() == "Some");
}

static void testBindings() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml 2.15
        QtObject {
            id: root
            property int width: 10
            property int height: width * 2
            property string text: "w=" + width
            property var list: [1, 2, 3]
            property real ratio: helper.factor * width
            property bool big: width > 50
            readonly property int twice: width * 2
            property QtObject helper: QtObject {
                id: helper
                property real factor: 0.5
            }
            function grow(by) { width += by; return width }
        }
    )QML"));
    QObject *o = root.get();
    CHECK(o);
    if (!o)
        return;
    CHECK(prop(o, "width").toInt() == 10);
    CHECK(prop(o, "height").toInt() == 20);
    CHECK(prop(o, "text").toString() == "w=10");
    CHECK(prop(o, "ratio").toDouble() == 5.0);
    CHECK(prop(o, "list").toList().size() == 3);
    CHECK(!prop(o, "big").toBool());

    // Changing a property updates the bindings that read it.
    QQmlEngine::contextForObject(o)->engine()->evaluate(QString()); // engine is alive
    QJSValue self = engine.newQObject(o);
    self.setProperty("width", 60);
    CHECK(prop(o, "height").toInt() == 120);
    CHECK(prop(o, "text").toString() == "w=60");
    CHECK(prop(o, "big").toBool());
    CHECK(prop(o, "twice").toInt() == 120);
    CHECK(self.property("grow").call({QJSValue(5)}).toInt() == 65);
    CHECK(prop(o, "height").toInt() == 130);

    // C++ reads and writes the declared properties too.
    o->setProperty("width", 1);
    CHECK(prop(o, "height").toInt() == 2);

    // An assignment replaces a binding.
    self.setProperty("height", 7);
    self.setProperty("width", 100);
    CHECK(prop(o, "height").toInt() == 7);
    // Qt.binding() makes a new one.
    engine.globalObject().setProperty("root", self);
    engine.evaluate("root.height = Qt.binding(function() { return root.width + 1 })");
    CHECK(prop(o, "height").toInt() == 101);
    self.setProperty("width", 3);
    CHECK(prop(o, "height").toInt() == 4);

    // A read-only property cannot be assigned.
    CHECK(engine.evaluate("try { root.twice = 3; 'no' } catch (e) { e.name }").toString() == "TypeError");
}

static void testSignalsAndHandlers() {
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml
        QtObject {
            id: root
            signal ping(int count, string who)
            property int pings: 0
            property string last
            property int changes: 0
            property int value: 1
            onPing: (count, who) => { root.pings += count; root.last = who }
            onValueChanged: changes++
            // Statements as handlers, as Qt allows.
            property int fnPings: 0
            property int kind: 0
            onLastChanged: if (last === "fn") fnPings++; else fnPings += 100
            onPingsChanged: switch (pings) { case 5: kind = 5; break; default: break }
            property var log: []
            Component.onCompleted: log.push("completed " + value)
            function fire() { ping(2, "fn") }
        }
    )QML"));
    QObject *o = root.get();
    CHECK(o);
    if (!o)
        return;
    QJSValue self = engine.newQObject(o);
    self.property("ping").call({3, QStringLiteral("cpp")});
    CHECK(prop(o, "pings").toInt() == 3 && prop(o, "last").toString() == "cpp");
    self.property("fire").call();
    CHECK(prop(o, "pings").toInt() == 5 && prop(o, "last").toString() == "fn");
    CHECK(prop(o, "fnPings").toInt() == 101);
    CHECK(prop(o, "kind").toInt() == 5);
    self.setProperty("value", 4);
    self.setProperty("value", 4);
    self.setProperty("value", 5);
    CHECK(prop(o, "changes").toInt() == 2);
    CHECK(self.property("log").property(0).toString() == "completed 1");
    // connect() from scripts.
    engine.globalObject().setProperty("root", self);
    engine.evaluate("var got = 0; root.ping.connect(function(n) { got += n }); root.ping(10, 'x')");
    CHECK(engine.evaluate("got").toInt() == 10);
    CHECK(prop(o, "pings").toInt() == 15);
}

static void testCppTypes() {
    qmlRegisterType<Gauge>("Test.Gauges", 1, 0, "Gauge");
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import Test.Gauges 1.0
        Gauge {
            id: main
            value: 21.5
            label: "temp " + value
            unit: "Fahrenheit"
            next: Gauge { id: second; value: main.value + 1 }
            property int alarms: 0
            property string reason
            onAlarm: function(level, reason) { main.alarms += level; main.reason = reason }
            property double viaMethod: doubled()
            property string described: describe("text") + " " + describe(7)
            property int unitValue: Gauge.Fahrenheit
            Gauge { objectName: "child"; value: 3 }
            Gauge { objectName: "child2" }
        }
    )QML"));
    auto *g = qobject_cast<Gauge *>(root.get());
    CHECK(g);
    if (!g)
        return;
    CHECK(g->value() == 21.5);
    CHECK(g->label() == "temp 21.5");
    CHECK(g->unit() == Gauge::Fahrenheit);
    CHECK(g->next() && g->next()->value() == 22.5);
    CHECK(g->m_parts.size() == 2 && g->m_parts.at(0)->objectName() == "child");
    CHECK(g->m_parts.at(0)->parent() == g);
    CHECK(g->begun == 1 && g->completedWithValue == 21.5);
    CHECK(prop(g, "viaMethod").toDouble() == 43.0);
    // A QVariant parameter receives the variant of the argument.
    CHECK(prop(g, "described").toString() == QLatin1String("QString:text double:7"));
    CHECK(prop(g, "unitValue").toInt() == Gauge::Fahrenheit);
    // C++ property changes update the bindings that read them.
    g->setValue(30);
    CHECK(g->label() == "temp 30");
    CHECK(g->next()->value() == 31);
    CHECK(prop(g, "viaMethod").toDouble() == 43.0); // method calls are not dependencies
    emit g->alarm(2, QStringLiteral("hot"));
    CHECK(prop(g, "alarms").toInt() == 2 && prop(g, "reason").toString() == "hot");
    CHECK(QQmlEngine::contextForObject(g) != nullptr);
    CHECK(qmlEngine(g) == &engine);
    CHECK(qmlContext(g)->objectForName("second") == g->next());
}

static void testDocumentsAndModules() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto write = [&](const QString &name, const char *text) {
        QDir().mkpath(QFileInfo(dir.filePath(name)).absolutePath());
        QFile f(dir.filePath(name));
        CHECK(f.open(QIODevice::WriteOnly));
        f.write(text);
    };
    write("Badge.qml", R"QML(
        import QtQml
        QtObject {
            id: badge
            property string title: "badge"
            property int size: 2
            property alias caption: inner.text
            readonly property int area: size * size
            enum Kind { Small, Large = 5 }
            property QtObject inner: QtObject { id: inner; property string text: badge.title + "!" }
        }
    )QML");
    write("lib/Widgets/qmldir", "module Widgets\nPanel 1.0 Panel.qml\nsingleton Style 1.0 Style.qml\n");
    write("lib/Widgets/Panel.qml", "import QtQml\nQtObject { property string kind: \"panel \" + Style.accent }\n");
    write("lib/Widgets/Style.qml", "pragma Singleton\nimport QtQml\nQtObject { property string accent: \"blue\" }\n");
    write("main.qml", R"QML(
        import QtQml
        import Widgets 1.0
        import "." as Local
        QtObject {
            id: root
            property Badge badge: Badge { size: 3; title: "main" }
            property Local.Badge other: Local.Badge {}
            property Panel panel: Panel {}
            property int kind: Badge.Large
            component Pair: QtObject { property int a: 1; property int b: a + 1 }
            property Pair pair: Pair { a: 10 }
            property string caption: badge.caption
            property string accent: Style.accent
        }
    )QML");
    QQmlEngine engine;
    engine.addImportPath(dir.filePath("lib"));
    QQmlComponent component(&engine, QUrl::fromLocalFile(dir.filePath("main.qml")));
    CHECK(component.isReady());
    std::unique_ptr<QObject> root(component.create());
    if (!root)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    CHECK(root);
    if (!root)
        return;
    QObject *badge = prop(root.get(), "badge").value<QObject *>();
    CHECK(badge && prop(badge, "size").toInt() == 3 && prop(badge, "area").toInt() == 9);
    CHECK(prop(badge, "title").toString() == "main");
    CHECK(prop(badge, "caption").toString() == "main!");
    CHECK(prop(root.get(), "caption").toString() == "main!");
    QObject *other = prop(root.get(), "other").value<QObject *>();
    CHECK(other && prop(other, "title").toString() == "badge");
    QObject *panel = prop(root.get(), "panel").value<QObject *>();
    CHECK(panel && prop(panel, "kind").toString() == "panel blue");
    CHECK(prop(root.get(), "kind").toInt() == 5);
    QObject *pair = prop(root.get(), "pair").value<QObject *>();
    CHECK(pair && prop(pair, "b").toInt() == 11);
    CHECK(prop(root.get(), "accent").toString() == "blue");
    // Writing an alias writes its target, and the change reaches bindings on the alias.
    QJSValue b = engine.newQObject(badge);
    b.setProperty("caption", QStringLiteral("changed"));
    CHECK(prop(root.get(), "caption").toString() == "changed");

    // QQmlApplicationEngine loads a file and keeps its root object.
    QQmlApplicationEngine app;
    app.addImportPath(dir.filePath("lib"));
    QObject *created = nullptr;
    QObject::connect(&app, &QQmlApplicationEngine::objectCreated, [&](QObject *o, const QUrl &) { created = o; });
    app.load(dir.filePath("main.qml"));
    CHECK(app.rootObjects().size() == 1 && created == app.rootObjects().first());
}

// A collection while a component is being made must not free what the creator still holds: the scope of an
// object's declaration, which its handlers look names up in until they are installed, and the handlers of
// Connections objects. Here the collection follows a handler that a component in a file of its own installed
// when it was completed, called when the value set where it is declared reaches it.
static void testCollectionDuringCreation() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto write = [&](const QString &name, const char *text) {
        QFile f(dir.filePath(name));
        CHECK(f.open(QIODevice::WriteOnly));
        f.write(text);
    };
    // Enough garbage for the engine to collect when the handler returns.
    write("Button.qml", R"QML(
        import QtQml
        QtObject {
            property int level: 0
            property int made: 0
            onLevelChanged: { var a = []; for (var i = 0; i < 30000; i++) a.push({ n: i }); made = a.length }
        }
    )QML");
    write("main.qml", R"QML(
        import QtQml
        QtObject {
            id: root
            property int handled: 0
            property int connected: 0
            property QtObject sibling: QtObject { id: sibling; property int value: 41 }
            property Button button: Button { level: 1; onObjectNameChanged: root.handled = sibling.value + 1 }
            property QtObject source: QtObject { id: source }
            property Connections connections: Connections {
                target: source
                function onObjectNameChanged() { root.connected = sibling.value + 2 }
            }
        }
    )QML");
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl::fromLocalFile(dir.filePath("main.qml")));
    CHECK(component.isReady());
    std::unique_ptr<QObject> root(component.create());
    if (!root)
        std::printf("  %s\n", component.errorString().toUtf8().constData());
    CHECK(root);
    if (!root)
        return;
    QObject *button = prop(root.get(), "button").value<QObject *>();
    QObject *source = prop(root.get(), "source").value<QObject *>();
    CHECK(button && prop(button, "made").toInt() == 30000);
    CHECK(source);
    if (!button || !source)
        return;
    // Collect again, with new cells made in between where freed ones were.
    for (int i = 0; i < 3; ++i) {
        engine.evaluate(QStringLiteral("(function () { var a = []; for (var i = 0; i < 20000; i++) a.push({ n: i }); "
                                       "return a.length })()"));
        engine.collectGarbage();
    }
    button->setObjectName(QStringLiteral("pressed"));
    CHECK(prop(root.get(), "handled").toInt() == 42);
    source->setObjectName(QStringLiteral("changed"));
    CHECK(prop(root.get(), "connected").toInt() == 43);
}

static void testComponentsTimersConnections() {
    qmlRegisterType<Gauge>("Test.Gauges", 1, 0, "Gauge");
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml
        import Test.Gauges 1.0
        QtObject {
            id: root
            property int ticks: 0
            property int made: 0
            property var children: []
            property Component maker: Component {
                QtObject { property int n: root.made * 10 }
            }
            property Timer timer: Timer {
                interval: 5; repeat: true; running: true
                onTriggered: { root.ticks++; if (root.ticks >= 3) stop() }
            }
            property Gauge gauge: Gauge { id: gauge }
            property int heard: 0
            property Connections watch: Connections {
                target: gauge
                function onValueChanged() { root.heard++ }
            }
            function makeOne() { made++; var o = maker.createObject(root, { objectName: "made" + made }); children.push(o); return o.n }
        }
    )QML"));
    QObject *o = root.get();
    CHECK(o);
    if (!o)
        return;
    QJSValue self = engine.newQObject(o);
    CHECK(self.property("makeOne").call().toInt() == 10);
    CHECK(self.property("makeOne").call().toInt() == 20);
    CHECK(o->findChild<QObject *>("made2") != nullptr);
    for (int i = 0; i < 100 && prop(o, "ticks").toInt() < 3; ++i)
        wait(10);
    CHECK(prop(o, "ticks").toInt() == 3);
    wait(30);
    CHECK(prop(o, "ticks").toInt() == 3);
    auto *g = prop(o, "gauge").value<Gauge *>();
    CHECK(g);
    if (g) {
        g->setValue(1);
        g->setValue(2);
    }
    CHECK(prop(o, "heard").toInt() == 2);
}

// The enumerations of a C++ singleton are read through its name, as in Qt.
static void testSingletonEnums() {
    Gauge *instance = new Gauge;
    qmlRegisterSingletonInstance("Test.Singletons", 1, 0, "TheGauge", instance);
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml
        import Test.Singletons
        QtObject {
            property int unit: TheGauge.Fahrenheit
            property bool missing: TheGauge.NoSuchKey === undefined
        }
    )QML"));
    CHECK(root && prop(root.get(), "unit").toInt() == Gauge::Fahrenheit);
    CHECK(root && prop(root.get(), "missing").toBool());
    delete instance;
}

// A QObject without a parent that an invokable returns belongs to the engine, as in Qt.
static void testReturnedObjectOwnership() {
    qmlRegisterType<Spawner>("Test.Spawner", 1, 0, "Spawner");
    QObject *kept = nullptr;
    {
        QQmlEngine engine;
        std::unique_ptr<QObject> root(make(engine, R"QML(
            import QtQml
            import Test.Spawner
            QtObject {
                property Spawner spawner: Spawner {}
                property bool made: spawner.spawn() !== null && spawner.spawn() !== null
                property QtObject kept: spawner.spawnKept()
            }
        )QML"));
        CHECK(root && prop(root.get(), "made").toBool());
        CHECK(Spawner::alive == 3);
        kept = prop(root.get(), "kept").value<QObject *>();
    }
    CHECK(Spawner::alive == 1); // the engine deleted the two it owned
    delete kept;
    CHECK(Spawner::alive == 0);
}

static void testContextsAndErrors() {
    QQmlEngine engine;
    engine.setOutputWarningsToStandardError(false);
    Settings settings;
    engine.rootContext()->setContextProperty("settings", &settings);
    engine.rootContext()->setContextProperty("appName", QStringLiteral("Demo"));
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml
        QtObject {
            property string title: appName + " (" + settings.theme + ")"
            property int count: 0
        }
    )QML"));
    CHECK(root && prop(root.get(), "title").toString() == "Demo (light)");
    settings.setTheme(QStringLiteral("dark"));
    CHECK(prop(root.get(), "title").toString() == "Demo (dark)");
    engine.rootContext()->setContextProperty("appName", QStringLiteral("Other"));
    CHECK(prop(root.get(), "title").toString() == "Other (dark)");

    // Initial properties win over the bindings of the document.
    QQmlComponent component(&engine);
    component.setData("import QtQml\nQtObject { property int count: 5; property int twice: count * 2 }",
                      QUrl(QStringLiteral("file:///init.qml")));
    std::unique_ptr<QObject> init(component.createWithInitialProperties({{"count", 21}}));
    CHECK(init && prop(init.get(), "count").toInt() == 21 && prop(init.get(), "twice").toInt() == 42);

    // Errors.
    QQmlComponent bad(&engine);
    bad.setData("import QtQml\nQtObject {\n  property int x: \n}", QUrl(QStringLiteral("file:///bad.qml")));
    CHECK(bad.isError() && bad.errors().size() == 1 && bad.errors().first().line() == 4);
    QQmlComponent unknown(&engine);
    unknown.setData("import QtQml\nQtObject { Rectangle {} }", QUrl(QStringLiteral("file:///unknown.qml")));
    CHECK(unknown.isReady() && !unknown.create());
    CHECK(unknown.errorString().contains("Rectangle is not a type"));
    QQmlComponent noModule(&engine);
    noModule.setData("import NoSuchModule 1.0\nQtObject {}", QUrl(QStringLiteral("file:///nomodule.qml")));
    CHECK(!noModule.create() && noModule.errorString().contains("is not installed"));
    QQmlComponent noProperty(&engine);
    noProperty.setData("import QtQml\nQtObject { nonsense: 3 }", QUrl(QStringLiteral("file:///noprop.qml")));
    std::unique_ptr<QObject> np(noProperty.create());
    CHECK(noProperty.errorString().contains("non-existent property"));

    // A binding that throws is a warning, not a crash.
    QList<QQmlError> warnings;
    QObject::connect(&engine, &QQmlEngine::warnings, [&](const QList<QQmlError> &w) { warnings += w; });
    std::unique_ptr<QObject> throwing(make(engine, "import QtQml\nQtObject { property int x: undefinedName.y }"));
    CHECK(throwing && !warnings.isEmpty());
    CHECK(!warnings.isEmpty() && warnings.first().description().contains("undefinedName"));
    // A binding loop is detected.
    warnings.clear();
    std::unique_ptr<QObject> loop(
        make(engine, "import QtQml\nQtObject { property int a: b + 1; property int b: a + 1 }"));
    CHECK(loop);
    bool sawLoop = false;
    for (const QQmlError &w : warnings)
        sawLoop = sawLoop || w.description().contains("binding loop");
    CHECK(sawLoop);
}

// An object that outlives its engine keeps its context, which knows that the engine is gone.
static void testObjectOutlivesEngine() {
    std::unique_ptr<QObject> object;
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQml\nQtObject { objectName: 'left'; Component.onDestruction: missing() }",
                          QUrl(QStringLiteral("file:///outlives.qml")));
        object.reset(component.create());
        CHECK(object != nullptr);
        CHECK(qmlContext(object.get()) && qmlContext(object.get())->isValid());
        CHECK(qmlEngine(object.get()) == &engine);
    }
    CHECK(object && object->objectName() == QLatin1String("left"));
    QQmlContext *context = object ? qmlContext(object.get()) : nullptr;
    CHECK(!context || !context->isValid());
    CHECK(object && qmlEngine(object.get()) == nullptr);
}

static void testAttachedAndValueSources() {
    qmlRegisterUncreatableType<Tag>("Test.Extras", 1, 0, "Tag", QStringLiteral("attached only"));
    qmlRegisterType<Doubler>("Test.Extras", 1, 0, "Doubler");
    qmlRegisterType<Shape>("Test.Extras", 1, 0, "Shape");
    qmlRegisterType<Gauge>("Test.Extras", 1, 0, "Gauge");
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, R"QML(
        import QtQml
        import Test.Extras 1.0
        Gauge {
            id: main
            property int pings: 0
            Tag.label: "main " + value
            Tag.weight: 3
            Tag.onPinged: function(times) { main.pings += times }
            value: 2
            Doubler on value { factor: 21 }
            next: Gauge { Tag.label: "next" }
        }
    )QML"));
    auto *g = qobject_cast<Gauge *>(root.get());
    CHECK(g);
    if (!g)
        return;
    auto *tag = qobject_cast<TagAttached *>(qmlAttachedPropertiesObject<Tag>(g, false));
    CHECK(tag);
    if (!tag)
        return;
    CHECK(tag->parent() == g);
    CHECK(tag->weight() == 3);
    // The value source wrote after the value was set, and the attached binding follows it.
    CHECK(g->value() == 42);
    CHECK(tag->label() == "main 42");
    g->setValue(5);
    CHECK(tag->label() == "main 5");
    emit tag->pinged(4);
    CHECK(prop(g, "pings").toInt() == 4);
    auto *nextTag = qobject_cast<TagAttached *>(qmlAttachedPropertiesObject<Tag>(g->next(), false));
    CHECK(nextTag && nextTag->label() == "next");
    CHECK(qmlAttachedPropertiesObject<Tag>(g, true) == tag);
    CHECK(!qmlAttachedPropertiesObject<Tag>(&engine, false));

    // Fields of points and rectangles are written one at a time.
    std::unique_ptr<QObject> shape(make(engine, R"QML(
        import Test.Extras 1.0
        Shape {
            property real side: 4
            origin.x: 1
            origin.y: side * 2
            bounds.width: side
            bounds.height: 3
        }
    )QML"));
    auto *s = qobject_cast<Shape *>(shape.get());
    CHECK(s && s->origin() == QPointF(1, 8) && s->bounds() == QRectF(0, 0, 4, 3));
    if (s) {
        s->setProperty("side", 10);
        CHECK(s->origin() == QPointF(1, 20) && s->bounds().width() == 10);
    }

    // QQmlProperty names properties, grouped properties and signals.
    QQmlProperty value(g, QStringLiteral("value"));
    CHECK(value.isValid() && value.isProperty() && value.isWritable() && value.hasNotifySignal());
    CHECK(value.propertyMetaType().id() == QMetaType::Double && value.propertyTypeCategory() == QQmlProperty::Normal);
    CHECK(value.write(7) && g->value() == 7);
    CHECK(value.read().toDouble() == 7 && QQmlProperty::read(g, QStringLiteral("value")).toDouble() == 7);
    QQmlProperty nextValue(g, QStringLiteral("next.value"));
    CHECK(nextValue.isValid() && nextValue.object() == g->next() && nextValue.name() == "value");
    CHECK(QQmlProperty(g, QStringLiteral("next")).propertyTypeCategory() == QQmlProperty::Object);
    CHECK(QQmlProperty(g, QStringLiteral("parts")).propertyTypeCategory() == QQmlProperty::List);
    QQmlProperty alarm(g, QStringLiteral("onAlarm"));
    CHECK(alarm.isSignalProperty() && alarm.method().name() == "alarm");
    CHECK(!QQmlProperty(g, QStringLiteral("nothing")).isValid());
    CHECK(QQmlProperty(g, QStringLiteral("pings")).read().toInt() == 4);
    CHECK(QQmlProperty(g, QStringLiteral("parts")) == QQmlProperty(g, QStringLiteral("parts")));

    // An attached type that has no attached properties is an error.
    QQmlComponent bad(&engine);
    bad.setData("import Test.Extras 1.0\nGauge { Shape.x: 1 }", QUrl(QStringLiteral("file:///bad.qml")));
    std::unique_ptr<QObject> b(bad.create());
    CHECK(bad.errorString().contains("no attached properties"));
}

// The QtCore module: Settings keeps its declared properties, StandardPaths and the permission types.
static void testQtCoreModule() {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("app.ini"));
    const QByteArray qml = QStringLiteral(R"(
import QtCore
import QtQml
QtObject {
    id: root
    property int zoom: 3
    property Settings settings: Settings {
        location: "%1"
        property alias zoom: root.zoom
        category: "window"
        property int width: 640
        property string title: "Untitled"
        property bool maximized: false
    }
    property url temp: StandardPaths.writableLocation(StandardPaths.TempLocation)
    property url home: StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
    property CameraPermission camera: CameraPermission {}
    property bool granted: camera.status === Qt.Granted
}
)")
                               .arg(QUrl::fromLocalFile(file).toString())
                               .toUtf8();
    {
        QQmlEngine engine;
        std::unique_ptr<QObject> root(make(engine, qml.constData()));
        CHECK(root != nullptr);
        if (!root)
            return;
        QObject *settings = prop(root.get(), "settings").value<QObject *>();
        CHECK(prop(settings, "width").toInt() == 640);
        settings->setProperty("width", 1024);
        settings->setProperty("title", QStringLiteral("Report"));
        settings->setProperty("maximized", true);
        root->setProperty("zoom", 7);
        CHECK(prop(settings, "width").toInt() == 1024);
        QMetaObject::invokeMethod(settings, "setValue", Q_ARG(QString, QStringLiteral("extra")),
                                  Q_ARG(QVariant, QStringLiteral("kept")));
        QMetaObject::invokeMethod(settings, "sync");
        CHECK(prop(root.get(), "temp").toUrl() ==
              QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::TempLocation)));
        CHECK(prop(root.get(), "home").toUrl() == QUrl::fromLocalFile(QDir::homePath()));
        CHECK(prop(root.get(), "granted").toBool());
    }
    QSettings ini(file, QSettings::IniFormat);
    CHECK(ini.value(QStringLiteral("window/width")).toInt() == 1024);
    CHECK(ini.value(QStringLiteral("window/title")).toString() == QLatin1String("Report"));
    {
        // A new engine reads the values back, with the types of the properties.
        QQmlEngine engine;
        std::unique_ptr<QObject> root(make(engine, qml.constData()));
        QObject *settings = root ? prop(root.get(), "settings").value<QObject *>() : nullptr;
        CHECK(prop(settings, "width").toInt() == 1024);
        CHECK(prop(settings, "title").toString() == QLatin1String("Report"));
        CHECK(prop(root.get(), "zoom").toInt() == 7);
        CHECK(prop(settings, "maximized").metaType().id() == QMetaType::Bool && prop(settings, "maximized").toBool());
        QVariant extra;
        if (settings)
            QMetaObject::invokeMethod(settings, "value", Q_RETURN_ARG(QVariant, extra),
                                      Q_ARG(QString, QStringLiteral("extra")), Q_ARG(QVariant, QVariant()));
        CHECK(extra.toString() == QLatin1String("kept"));
    }
}

// WorkerScript runs its script in a thread of its own and passes messages both ways.
static void testWorkerScript() {
    QTemporaryDir dir;
    QFile script(dir.filePath(QStringLiteral("sum.js")));
    CHECK(script.open(QIODevice::WriteOnly));
    script.write(R"(
WorkerScript.onMessage = function (message) {
    var total = 0;
    for (var i = 0; i < message.values.length; ++i)
        total += message.values[i];
    WorkerScript.sendMessage({ total: total, name: message.name });
}
)");
    script.close();
    const QByteArray qml = QStringLiteral(R"(
import QtQml
import QtQml.WorkerScript
QtObject {
    property int total: 0
    property string name
    property WorkerScript worker: WorkerScript {
        source: "%1"
        onMessage: (messageObject) => { total = messageObject.total; name = messageObject.name }
    }
    Component.onCompleted: worker.sendMessage({ values: [1, 2, 3, 4], name: "sum" })
}
)")
                               .arg(QUrl::fromLocalFile(script.fileName()).toString())
                               .toUtf8();
    QQmlEngine engine;
    std::unique_ptr<QObject> root(make(engine, qml.constData()));
    CHECK(root != nullptr);
    if (!root)
        return;
    for (int i = 0; i < 100 && prop(root.get(), "total").toInt() == 0; ++i)
        wait(10);
    CHECK(prop(root.get(), "total").toInt() == 10);
    CHECK(prop(root.get(), "name").toString() == QLatin1String("sum"));
    QObject *worker = prop(root.get(), "worker").value<QObject *>();
    CHECK(prop(worker, "ready").toBool());
}

// XmlListModel: rows from the elements that a path selects, in a file or in text, and the errors.
static void testXmlListModel() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("feed.xml"));
    {
        QFile file(path);
        CHECK(file.open(QIODevice::WriteOnly));
        file.write(R"(<?xml version="1.0"?>
<rss xmlns:media="http://search.yahoo.com/mrss/">
  <channel>
    <title>Nuts</title>
    <item id="a1"><title>Acorn</title><link>https://example.org/acorn</link>
      <media:thumbnail url="acorn.png"/><author><name>Oak</name></author></item>
    <item id="b2"><title>Beech <b>nut</b></title><link>https://example.org/beech</link>
      <author><name>Beech</name></author></item>
  </channel>
</rss>
)");
    }
    QQmlEngine engine;
    const QByteArray qml = QByteArray(R"QML(
        import QtQml.XmlListModel
        XmlListModel {
            source: "@URL@"
            query: "/rss/channel/item"
            XmlListModelRole { name: "title"; elementName: "title" }
            XmlListModelRole { name: "link"; elementName: "link" }
            XmlListModelRole { name: "thumbnail"; elementName: "media:thumbnail"; attributeName: "url" }
            XmlListModelRole { name: "author"; elementName: "author/name" }
            XmlListModelRole { name: "itemId"; attributeName: "id" }
        }
    )QML")
                               .replace("@URL@", QUrl::fromLocalFile(path).toString().toUtf8());
    std::unique_ptr<QObject> root(make(engine, qml.constData()));
    auto *model = qobject_cast<QAbstractItemModel *>(root.get());
    CHECK(model != nullptr);
    if (!model)
        return;
    CHECK(prop(model, "status").toInt() == 1); // Ready
    CHECK(prop(model, "count").toInt() == 2);
    CHECK(model->rowCount() == 2);
    const QHash<int, QByteArray> roles = model->roleNames();
    CHECK(roles.value(Qt::UserRole) == "title");
    CHECK(roles.value(Qt::UserRole + 4) == "itemId");
    CHECK(model->data(model->index(0, 0), Qt::UserRole).toString() == QStringLiteral("Acorn"));
    CHECK(model->data(model->index(1, 0), Qt::UserRole).toString() == QStringLiteral("Beech nut"));
    CHECK(model->data(model->index(0, 0), Qt::UserRole + 2).toString() == QStringLiteral("acorn.png"));
    CHECK(model->data(model->index(1, 0), Qt::UserRole + 2).toString().isEmpty());
    CHECK(model->data(model->index(1, 0), Qt::UserRole + 3).toString() == QStringLiteral("Beech"));
    QVariantMap row;
    QMetaObject::invokeMethod(model, "get", Q_RETURN_ARG(QVariantMap, row), Q_ARG(int, 0));
    CHECK(row.value(QStringLiteral("link")).toString() == QStringLiteral("https://example.org/acorn"));
    CHECK(row.value(QStringLiteral("itemId")).toString() == QStringLiteral("a1"));

    // Text in `xml`, read again when it changes.
    std::unique_ptr<QObject> inlineRoot(make(engine, R"QML(
        import QtQml.XmlListModel
        XmlListModel {
            xml: "<list><n v='1'>one</n><n v='2'>two</n><n v='3'>three</n></list>"
            query: "/list/n"
            XmlListModelRole { name: "value"; attributeName: "v" }
            XmlListModelRole { name: "text"; elementName: "" }
        }
    )QML"));
    auto *inlineModel = qobject_cast<QAbstractItemModel *>(inlineRoot.get());
    CHECK(inlineModel && inlineModel->rowCount() == 3);
    if (inlineModel) {
        CHECK(inlineModel->data(inlineModel->index(2, 0), Qt::UserRole + 1).toString() == QStringLiteral("three"));
        int resets = 0;
        QObject::connect(inlineModel, &QAbstractItemModel::modelReset, inlineModel, [&resets] { ++resets; });
        inlineModel->setProperty("xml", QStringLiteral("<list><n v='9'>nine</n></list>"));
        wait(20);
        CHECK(inlineModel->rowCount() == 1);
        CHECK(resets == 1);
        CHECK(inlineModel->data(inlineModel->index(0, 0), Qt::UserRole).toString() == QStringLiteral("9"));
        // A query that is not an absolute path, and text that is not XML.
        inlineModel->setProperty("query", QStringLiteral("list/n"));
        wait(20);
        CHECK(prop(inlineModel, "status").toInt() == 3); // Error
        CHECK(inlineModel->rowCount() == 0);
        inlineModel->setProperty("query", QStringLiteral("/list/n"));
        inlineModel->setProperty("xml", QStringLiteral("<list><n>broken</list>"));
        wait(20);
        CHECK(prop(inlineModel, "status").toInt() == 3);
        QString error;
        QMetaObject::invokeMethod(inlineModel, "errorString", Q_RETURN_ARG(QString, error));
        CHECK(!error.isEmpty());
    }
}

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    testBindings();
    testDeclaredDefaults();
    testRetranslate();
    testSignalsAndHandlers();
    testCppTypes();
    testDocumentsAndModules();
    testComponentsTimersConnections();
    testCollectionDuringCreation();
    testSingletonEnums();
    testReturnedObjectOwnership();
    testContextsAndErrors();
    testObjectOutlivesEngine();
    testAttachedAndValueSources();
    testQtCoreModule();
    testWorkerScript();
    testXmlListModel();
    if (g_failures)
        std::printf("%d failure(s)\n", g_failures);
    else
        std::printf("all QML tests passed\n");
    return g_failures ? 1 : 0;
}
