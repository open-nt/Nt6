// MIT License - see LICENSE
//
// Tests for Nt WebChannel: the protocol, spoken by a client in C++; qwebchannel.js running in QJSEngine against a
// QWebChannel; and the QtWebChannel QML module.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtQml/qjsengine.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlengine.h>
#include <QtWebChannel/qwebchannel.h>
#include <QtWebChannel/qwebchannelabstracttransport.h>
#include <QtWebChannelQuick/qqmlwebchannel.h>

#include <cstdio>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool waitFor(const std::function<bool()> &cond, int timeoutMs = 3000) {
    if (cond())
        return true;
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] {
        if (cond())
            loop.quit();
    });
    poll.start(2);
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    return cond();
}

class Child : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString label READ label CONSTANT)
public:
    explicit Child(QObject *parent = nullptr) : QObject(parent) {}
    QString label() const { return QStringLiteral("kid"); }
    Q_INVOKABLE int poke() { return ++m_pokes; }

private:
    int m_pokes = 0;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY renamed)
    Q_PROPERTY(QStringList tags READ tags CONSTANT)
public:
    enum Color { Red, Green = 5 };
    Q_ENUM(Color)

    int value() const { return m_value; }
    QString name() const { return m_name; }
    QStringList tags() const { return {QStringLiteral("a"), QStringLiteral("b")}; }
    void setName(const QString &name) {
        if (m_name == name)
            return;
        m_name = name;
        emit renamed(name);
    }

    Q_INVOKABLE int compute(int a, int b) const { return a * b; }
    Q_INVOKABLE QString greet(const QString &who) const { return QStringLiteral("hello ") + who; }
    Q_INVOKABLE QObject *makeChild() { return m_child = new Child(this); }
    Q_INVOKABLE QString describe(QObject *object) const { return object ? object->metaObject()->className() : "none"; }
    Q_INVOKABLE QVariantMap info() const {
        return {{QStringLiteral("n"), 3}, {QStringLiteral("list"), QVariantList{1, QStringLiteral("x")}}};
    }
    Q_INVOKABLE int colorValue(Color c) const { return static_cast<int>(c); }
    QPointer<Child> m_child;

public slots:
    void setValue(int value) {
        if (m_value == value)
            return;
        m_value = value;
        emit valueChanged(value);
    }

signals:
    void valueChanged(int value) { emitSignal(&Backend::valueChanged, value); }
    void renamed(const QString &name) { emitSignal(&Backend::renamed, name); }
    void pinged(const QString &text, int n) { emitSignal(&Backend::pinged, text, n); }

private:
    int m_value = 1;
    QString m_name = QStringLiteral("first");
};

// A transport whose client is the test: what the channel sends is kept, and the test plays the client's messages.
class TestTransport : public QWebChannelAbstractTransport {
    Q_OBJECT
public:
    QList<QJsonObject> sent;
    void sendMessage(const QJsonObject &message) override {
        sent.append(message);
        emit toClient(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
    }
    void receive(const QJsonObject &message) { emit messageReceived(message, this); }
    Q_INVOKABLE void send(const QString &text) { receive(QJsonDocument::fromJson(text.toUtf8()).object()); }
    QJsonObject last() const { return sent.isEmpty() ? QJsonObject() : sent.last(); }
    QList<QJsonObject> ofType(int type) const {
        QList<QJsonObject> found;
        for (const QJsonObject &m : sent) {
            if (m.value("type").toInt() == type)
                found.append(m);
        }
        return found;
    }

signals:
    void toClient(const QString &text) { emitSignal(&TestTransport::toClient, text); }
};

// The index of the entry named `name` in a list of [name, index] pairs.
static int indexIn(const QJsonArray &list, const QString &name) {
    for (const QJsonValue &v : list) {
        if (v.toArray().at(0).toString() == name)
            return v.toArray().at(1).toInt();
    }
    return -1;
}

static void testProtocol() {
    Backend backend;
    QWebChannel channel;
    channel.setPropertyUpdateInterval(0);
    channel.registerObject(QStringLiteral("backend"), &backend);
    CHECK(channel.registeredObjects().value(QStringLiteral("backend")) == &backend);
    TestTransport transport;
    channel.connectTo(&transport);

    transport.receive({{"type", 3}, {"id", 7}});
    CHECK(transport.sent.size() == 1);
    const QJsonObject init = transport.last();
    CHECK(init.value("type").toInt() == 10 && init.value("id").toInt() == 7);
    const QJsonObject info = init.value("data").toObject().value("backend").toObject();
    const QJsonArray methods = info.value("methods").toArray();
    const QJsonArray signalList = info.value("signals").toArray();
    const int compute = indexIn(methods, "compute");
    CHECK(compute >= 0 && indexIn(methods, "compute(int,int)") == compute);
    CHECK(indexIn(methods, "setValue") >= 0 && indexIn(methods, "deleteLater") == -1);
    const int pinged = indexIn(signalList, "pinged");
    CHECK(pinged >= 0 && indexIn(signalList, "valueChanged") >= 0);
    CHECK(info.value("enums").toObject().value("Color").toObject().value("Green").toInt() == 5);
    int valueIndex = -1;
    int nameIndex = -1;
    for (const QJsonValue &v : info.value("properties").toArray()) {
        const QJsonArray p = v.toArray();
        if (p.at(1).toString() == "value") {
            valueIndex = p.at(0).toInt();
            CHECK(p.at(2).toArray().at(0).toInt() == 1); // "valueChanged" is sent as 1
            CHECK(p.at(3).toInt() == 1);
        } else if (p.at(1).toString() == "name") {
            nameIndex = p.at(0).toInt();
            CHECK(p.at(2).toArray().at(0).toString() == "renamed");
            CHECK(p.at(3).toString() == "first");
        } else if (p.at(1).toString() == "tags") {
            CHECK(p.at(2).toArray().isEmpty() && p.at(3).toArray().size() == 2);
        }
    }
    CHECK(valueIndex >= 0 && nameIndex >= 0);

    // Methods, by index and by name, with their results.
    transport.receive({{"type", 6}, {"id", 8}, {"object", "backend"}, {"method", compute}, {"args", QJsonArray{6, 7}}});
    CHECK(transport.last().value("id").toInt() == 8 && transport.last().value("data").toInt() == 42);
    transport.receive({{"type", 6}, {"id", 9}, {"object", "backend"}, {"method", "greet"}, {"args", QJsonArray{"you"}}});
    CHECK(transport.last().value("data").toString() == "hello you");
    transport.receive({{"type", 6}, {"id", 10}, {"object", "backend"}, {"method", "info"}, {"args", QJsonArray()}});
    const QJsonObject map = transport.last().value("data").toObject();
    CHECK(map.value("n").toInt() == 3 && map.value("list").toArray().at(1).toString() == "x");
    transport.receive({{"type", 6}, {"id", 11}, {"object", "backend"}, {"method", "colorValue"}, {"args", QJsonArray{5}}});
    CHECK(transport.last().value("data").toInt() == 5);
    transport.receive({{"type", 6}, {"id", 12}, {"object", "nobody"}, {"method", 0}, {"args", QJsonArray()}});
    CHECK(transport.last().value("id").toInt() == 12 && !transport.last().contains("data"));

    // Properties: a write from the client, and changes sent once the client is idle.
    transport.receive({{"type", 9}, {"object", "backend"}, {"property", valueIndex}, {"value", 4}});
    CHECK(backend.value() == 4);
    const qsizetype before = transport.sent.size();
    backend.setName(QStringLiteral("second"));
    waitFor([] { return false; }, 30);
    CHECK(transport.ofType(2).isEmpty()); // not idle yet
    transport.receive({{"type", 4}});
    CHECK(transport.sent.size() > before);
    const QList<QJsonObject> updates = transport.ofType(2);
    CHECK(updates.size() == 1);
    const QJsonObject update = updates.value(0).value("data").toArray().at(0).toObject();
    CHECK(update.value("object").toString() == "backend");
    CHECK(update.value("properties").toObject().value(QString::number(nameIndex)).toString() == "second");
    CHECK(update.value("properties").toObject().value(QString::number(valueIndex)).toInt() == 4);
    // The next change waits for the next idle.
    backend.setValue(9);
    waitFor([] { return false; }, 30);
    CHECK(transport.ofType(2).size() == 1);
    transport.receive({{"type", 4}});
    CHECK(transport.ofType(2).size() == 2);

    // Blocked updates are held back until they are unblocked.
    transport.receive({{"type", 4}});
    channel.setBlockUpdates(true);
    backend.setValue(10);
    waitFor([] { return false; }, 30);
    CHECK(transport.ofType(2).size() == 2);
    channel.setBlockUpdates(false);
    CHECK(transport.ofType(2).size() == 3);

    // Signals the client connected to.
    backend.pinged(QStringLiteral("x"), 1);
    CHECK(transport.ofType(1).isEmpty());
    transport.receive({{"type", 7}, {"object", "backend"}, {"signal", pinged}});
    backend.pinged(QStringLiteral("y"), 2);
    CHECK(transport.ofType(1).size() == 1);
    const QJsonObject sig = transport.ofType(1).value(0);
    CHECK(sig.value("signal").toInt() == pinged && sig.value("args").toArray() == (QJsonArray{"y", 2}));
    transport.receive({{"type", 8}, {"object", "backend"}, {"signal", pinged}});
    backend.pinged(QStringLiteral("z"), 3);
    CHECK(transport.ofType(1).size() == 1);

    // A QObject result is published under an id of its own, and can be used and handed back.
    transport.receive({{"type", 6}, {"id", 20}, {"object", "backend"}, {"method", "makeChild"}, {"args", QJsonArray()}});
    const QJsonObject wrapped = transport.last().value("data").toObject();
    CHECK(wrapped.value("__QObject*__").toBool());
    const QString childId = wrapped.value("id").toString();
    CHECK(!childId.isEmpty() && indexIn(wrapped.value("data").toObject().value("methods").toArray(), "poke") >= 0);
    transport.receive({{"type", 6}, {"id", 21}, {"object", childId}, {"method", "poke"}, {"args", QJsonArray()}});
    CHECK(transport.last().value("data").toInt() == 1);
    transport.receive({{"type", 6},
                       {"id", 22},
                       {"object", "backend"},
                       {"method", "describe"},
                       {"args", QJsonArray{QJsonObject{{"id", childId}}}}});
    CHECK(transport.last().value("data").toString() == "Child");
    // When it is destroyed, the client is told.
    const qsizetype signalsBefore = transport.ofType(1).size();
    delete backend.m_child.data();
    CHECK(transport.ofType(1).size() == signalsBefore + 1);
    CHECK(transport.ofType(1).last().value("object").toString() == childId);
    transport.receive({{"type", 6}, {"id", 23}, {"object", childId}, {"method", "poke"}, {"args", QJsonArray()}});
    CHECK(!transport.last().contains("data"));

    // Deregistering tells the client too; a disconnected transport hears nothing more.
    channel.deregisterObject(&backend);
    CHECK(transport.ofType(1).last().value("object").toString() == "backend");
    CHECK(channel.registeredObjects().isEmpty());
    channel.disconnectFrom(&transport);
    const qsizetype total = transport.sent.size();
    transport.receive({{"type", 3}, {"id", 30}});
    CHECK(transport.sent.size() == total);
}

static void testJavaScriptClient() {
    QFile script(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
    Backend backend;
    QWebChannel channel; // registers the resource
    CHECK(script.open(QIODevice::ReadOnly));
    const QString source = QString::fromUtf8(script.readAll());
    CHECK(source.contains("QWebChannel"));
    channel.setPropertyUpdateInterval(0);
    channel.registerObject(QStringLiteral("backend"), &backend);
    TestTransport transport;
    channel.connectTo(&transport);

    QJSEngine engine;
    engine.installExtensions(QJSEngine::ConsoleExtension);
    QJSEngine::setObjectOwnership(&transport, QJSEngine::CppOwnership);
    engine.globalObject().setProperty("bridge", engine.newQObject(&transport));
    QJSValue result = engine.evaluate(source, QStringLiteral("qwebchannel.js"));
    CHECK(!result.isError());
    if (result.isError())
        std::printf("  %s\n", qPrintable(result.toString()));
    result = engine.evaluate(QStringLiteral(R"(
        var log = [];
        var transport = { send: function(text) { bridge.send(text); } };
        bridge.toClient.connect(function(text) { transport.onmessage({ data: text }); });
        var channel = new QWebChannel(transport, function(channel) {
            var b = channel.objects.backend;
            log.push("init " + b.value + " " + b.name + " " + b.Color.Green + " " + b.tags.join(","));
            b.compute(6, 7, function(r) { log.push("compute " + r); });
            b.valueChanged.connect(function(v) { log.push("valueChanged " + v + " " + b.value); });
            b.renamed.connect(function(n) { log.push("renamed " + n); });
            b.pinged.connect(function(s, n) { log.push("pinged " + s + n); });
            b.value = 5;
            b.makeChild(function(c) {
                log.push("child " + c.label);
                c.poke(function(r) { log.push("poke " + r); });
                b.describe(c, function(r) { log.push("describe " + r); });
            });
            b.info(function(i) { log.push("info " + i.n + " " + i.list[1]); });
        });
    )"));
    CHECK(!result.isError());
    if (result.isError())
        std::printf("  %s\n", qPrintable(result.toString()));
    const auto log = [&] { return engine.globalObject().property("log").toVariant().toStringList(); };
    CHECK(waitFor([&] { return log().contains("info 3 x"); }));
    CHECK(log().value(0) == "init 1 first 5 a,b");
    CHECK(log().contains("compute 42") && log().contains("child kid") && log().contains("poke 1"));
    CHECK(log().contains("describe Child"));
    CHECK(backend.value() == 5);
    // The property update from the write comes back with the notify signal.
    CHECK(waitFor([&] { return log().contains("valueChanged 5 5"); }));
    backend.setName(QStringLiteral("third"));
    CHECK(waitFor([&] { return log().contains("renamed third"); }));
    backend.pinged(QStringLiteral("hi"), 3);
    CHECK(log().contains("pinged hi3"));
    // A property read from JavaScript sees the new value.
    CHECK(engine.evaluate("channel.objects.backend.name").toString() == "third");
    // A disconnected callback is not called again.
    engine.evaluate("var f = function() { log.push('extra'); }; channel.objects.backend.pinged.connect(f);"
                    "channel.objects.backend.pinged.disconnect(f);");
    backend.pinged(QStringLiteral("again"), 4);
    CHECK(log().contains("pinged again4") && !log().contains("extra"));
}

static void testQml() {
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQml
        import QtWebChannel

        QtObject {
            id: root
            property QtObject backend: QtObject {
                WebChannel.id: "fromQml"
                property int count: 3
            }
            property var channel: WebChannel {
                registeredObjects: [root.backend]
            }
        }
    )",
                      QUrl(QStringLiteral("memory:webchannel.qml")));
    QObject *root = component.create();
    CHECK(root);
    if (!root) {
        std::printf("  %s\n", qPrintable(component.errorString()));
        return;
    }
    auto *channel = qobject_cast<QQmlWebChannel *>(root->property("channel").value<QObject *>());
    CHECK(channel);
    if (!channel) {
        delete root;
        return;
    }
    auto *backend = root->property("backend").value<QObject *>();
    CHECK(channel->QWebChannel::registeredObjects().value(QStringLiteral("fromQml")) == backend);
    TestTransport transport;
    channel->connectTo(&transport);
    transport.receive({{"type", 3}, {"id", 1}});
    const QJsonObject info = transport.last().value("data").toObject().value("fromQml").toObject();
    int countIndex = -1;
    for (const QJsonValue &v : info.value("properties").toArray()) {
        if (v.toArray().at(1).toString() == "count" && v.toArray().at(3).toInt() == 3)
            countIndex = v.toArray().at(0).toInt();
    }
    CHECK(countIndex >= 0);

    // A change in QML is sent; a write from the client reaches QML.
    channel->setPropertyUpdateInterval(0);
    transport.receive({{"type", 4}});
    backend->setProperty("count", 8);
    CHECK(waitFor([&] { return !transport.ofType(2).isEmpty(); }));
    const QJsonObject update = transport.ofType(2).value(0).value("data").toArray().at(0).toObject();
    CHECK(update.value("properties").toObject().value(QString::number(countIndex)).toInt() == 8);
    transport.receive({{"type", 9}, {"object", "fromQml"}, {"property", countIndex}, {"value", 11}});
    CHECK(backend->property("count").toInt() == 11);
    delete root;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testProtocol();
    testJavaScriptClient();
    testQml();
    if (g_failures == 0)
        std::printf("All Nt WebChannel tests passed\n");
    return g_failures == 0 ? 0 : 1;
}

#include "test_webchannel.moc"
