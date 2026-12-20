// MIT License - see LICENSE
//
// Tests for Qml Network: XMLHttpRequest against a small HTTP server on 127.0.0.1 (GET, POST, JSON, headers,
// errors, timeouts, abort, synchronous requests, local files), documents and XmlListModel sources on the network,
// QQmlNetworkAccessManagerFactory, and the
// NetworkInformation singleton of "import QtNetwork".
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkinformation.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>
#include <QtQml/QtQml>

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static QVariant prop(QObject *o, const char *name) { return o ? o->property(name) : QVariant(); }

static void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

static bool waitFor(const std::function<bool()> &done, int ms = 5000) {
    for (int waited = 0; waited < ms && !done(); waited += 10)
        wait(10);
    return done();
}

// Answers requests by path: /text, /json, /echo (the method, the content type and the body), /missing (404),
// /slow (never). It reads a whole request, with its body, before answering.
class TestServer : public QObject {
public:
    TestServer() {
        m_server.listen(QHostAddress(QStringLiteral("127.0.0.1")), 0);
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                socket->setParent(this);
                connect(socket, &QIODevice::readyRead, this, [this, socket] { read(socket); });
            }
        });
    }
    QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(m_server.serverPort()); }
    int requests = 0;
    QByteArray lastHeaders;

private:
    void read(QTcpSocket *socket) {
        QByteArray &buffer = m_buffers[socket];
        buffer += socket->readAll();
        const qsizetype end = buffer.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        const QByteArray head = buffer.left(end);
        qsizetype length = 0;
        for (const QByteArray &line : head.split('\n'))
            if (line.toLower().startsWith("content-length:"))
                length = line.mid(15).trimmed().toLongLong();
        if (buffer.size() < end + 4 + length)
            return;
        const QByteArray body = buffer.mid(end + 4, length);
        buffer.clear();
        ++requests;
        lastHeaders = head;
        const QList<QByteArray> first = head.split('\n').value(0).trimmed().split(' ');
        const QByteArray method = first.value(0), path = first.value(1);
        QByteArray type;
        for (const QByteArray &line : head.split('\n'))
            if (line.toLower().startsWith("content-type:"))
                type = line.mid(13).trimmed();
        if (path == "/text")
            answer(socket, "200 OK", "text/plain", "hello", "X-Test: 1\r\nX-Test: 2\r\n");
        else if (path == "/json")
            answer(socket, "200 OK", "application/json", R"({"a": 1, "b": [1, 2], "c": "three"})");
        else if (path == "/echo")
            answer(socket, "201 Created", "text/plain", method + "|" + type + "|" + body);
        else if (path == "/missing")
            answer(socket, "404 Not Found", "text/plain", "no such thing");
        else if (path == "/slow")
            return;
        else if (path == "/main.qml")
            answer(socket, "200 OK", "text/plain", R"(
import QtQml
QtObject {
    property string name: "remote"
    property var other: Qt.createComponent("other.qml").createObject(null)
    property string fetched
    function fetch() {
        var xhr = new XMLHttpRequest()
        xhr.onload = function() { fetched = xhr.responseText }
        xhr.open("GET", "text")
        xhr.send()
    }
}
)");
        else if (path == "/feed.xml")
            answer(socket, "200 OK", "application/xml",
                   "<rss><channel><item><title>One</title></item><item><title>Two</title></item></channel></rss>");
        else if (path == "/other.qml")
            answer(socket, "200 OK", "text/plain", "import QtQml\nQtObject { property int answer: 42 }\n");
        else
            answer(socket, "500 Internal Server Error", "text/plain", "?");
    }
    static void answer(QTcpSocket *socket, const QByteArray &status, const QByteArray &type, const QByteArray &body,
                       const QByteArray &extra = QByteArray()) {
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " +
                      QByteArray::number(body.size()) + "\r\n" + extra + "\r\n" + body);
    }

    QTcpServer m_server;
    QHash<QTcpSocket *, QByteArray> m_buffers;
};

// Makes the root object of `qml` and gives scripts of the engine its name "root".
static std::unique_ptr<QObject> load(QQmlEngine &engine, const QByteArray &qml,
                                     const QUrl &url = QUrl(QStringLiteral("file:///xhr.qml"))) {
    QQmlComponent component(&engine);
    component.setData(qml, url);
    std::unique_ptr<QObject> root(component.create());
    if (!root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return root;
    }
    QJSEngine::setObjectOwnership(root.get(), QJSEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("root"), engine.newQObject(root.get()));
    return root;
}

// Runs `code` in the engine, with arguments as JSON text, and returns its value.
static QJSValue js(QQmlEngine &engine, const QString &code) {
    const QJSValue result = engine.evaluate(code);
    if (result.isError())
        std::printf("  %s: %s\n", code.toUtf8().constData(), result.toString().toUtf8().constData());
    return result;
}

static QString str(const QString &text) { return QLatin1Char('"') + text + QLatin1Char('"'); }

static const char *kRequests = R"QML(
import QtQml

QtObject {
    property string log
    property int status: -1
    property string statusText
    property string text
    property var json
    property string header
    property string headers
    property bool finished: false
    property int states: 0

    function request(method, url, body, type, timeout) {
        log = ""; finished = false; status = -1; text = ""; json = undefined; header = ""; states = 0
        var xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function() {
            states = states * 10 + xhr.readyState
            if (xhr.readyState === XMLHttpRequest.HEADERS_RECEIVED)
                header = String(xhr.getResponseHeader("x-test"))
            if (xhr.readyState === xhr.DONE) {
                status = xhr.status
                statusText = xhr.statusText
                text = xhr.responseText
                headers = xhr.getAllResponseHeaders()
                if (xhr.responseType === "json")
                    json = xhr.response
            }
        }
        xhr.onload = function() { log += "load " }
        xhr.onerror = function() { log += "error " }
        xhr.ontimeout = function() { log += "timeout " }
        xhr.onabort = function() { log += "abort " }
        xhr.onloadend = function() { log += "end"; finished = true }
        xhr.open(method, url)
        if (type === "json")
            xhr.responseType = "json"
        else if (type)
            xhr.setRequestHeader("Content-Type", type)
        if (timeout)
            xhr.timeout = timeout
        xhr.send(body)
        return xhr
    }

    property var pending
    function startAndAbort(url) {
        pending = request("GET", url)
        pending.abort()
        return pending.readyState
    }

    function synchronous(url) {
        var xhr = new XMLHttpRequest()
        xhr.open("GET", url, false)
        xhr.send()
        return xhr.status + " " + xhr.responseText
    }
}
)QML";

static void testRequests() {
    TestServer server;
    QQmlEngine engine;
    auto root = load(engine, kRequests);
    CHECK(root);
    if (!root)
        return;
    const QString base = server.base();
    const auto run = [&](const QString &method, const QString &path, const QVariant &body = QVariant(),
                         const QString &type = QString(), int timeout = 0) {
        js(engine, QStringLiteral("root.request(%1, %2, %3, %4, %5)")
                       .arg(str(method), str(base + path), body.isValid() ? str(body.toString()) : QStringLiteral("undefined"),
                            type.isEmpty() ? QStringLiteral("undefined") : str(type), QString::number(timeout)));
        return waitFor([&] { return prop(root.get(), "finished").toBool(); });
    };

    CHECK(run(QStringLiteral("GET"), QStringLiteral("/text")));
    CHECK(prop(root.get(), "status").toInt() == 200);
    CHECK(prop(root.get(), "statusText").toString() == QLatin1String("OK"));
    CHECK(prop(root.get(), "text").toString() == QLatin1String("hello"));
    CHECK(prop(root.get(), "header").toString() == QLatin1String("1, 2"));
    CHECK(prop(root.get(), "headers").toString().contains(QLatin1String("content-type: text/plain\r\n")));
    CHECK(prop(root.get(), "log").toString() == QLatin1String("load end"));
    // OPENED, HEADERS_RECEIVED, LOADING (once or more), DONE.
    const QString states = QString::number(prop(root.get(), "states").toLongLong());
    CHECK(states.startsWith(QLatin1String("123")) && states.endsWith(QLatin1String("34")));

    CHECK(run(QStringLiteral("GET"), QStringLiteral("/json"), QVariant(), QStringLiteral("json")));
    const QVariantMap json = prop(root.get(), "json").toMap();
    CHECK(json.value(QStringLiteral("a")).toInt() == 1);
    CHECK(json.value(QStringLiteral("b")).toList().size() == 2);
    CHECK(json.value(QStringLiteral("c")).toString() == QLatin1String("three"));

    CHECK(run(QStringLiteral("post"), QStringLiteral("/echo"), QStringLiteral("name=nt"),
              QStringLiteral("application/x-www-form-urlencoded")));
    CHECK(prop(root.get(), "status").toInt() == 201);
    CHECK(prop(root.get(), "text").toString() == QLatin1String("POST|application/x-www-form-urlencoded|name=nt"));
    CHECK(run(QStringLiteral("PUT"), QStringLiteral("/echo"), QStringLiteral("plain")));
    CHECK(prop(root.get(), "text").toString() == QLatin1String("PUT|text/plain;charset=UTF-8|plain"));
    CHECK(run(QStringLiteral("PATCH"), QStringLiteral("/echo"), QStringLiteral("p")));
    CHECK(prop(root.get(), "text").toString().startsWith(QLatin1String("PATCH|")));

    // An HTTP error is a response: load, not error.
    CHECK(run(QStringLiteral("GET"), QStringLiteral("/missing")));
    CHECK(prop(root.get(), "status").toInt() == 404);
    CHECK(prop(root.get(), "text").toString() == QLatin1String("no such thing"));
    CHECK(prop(root.get(), "log").toString() == QLatin1String("load end"));

    // A timeout.
    CHECK(run(QStringLiteral("GET"), QStringLiteral("/slow"), QVariant(), QString(), 200));
    CHECK(prop(root.get(), "status").toInt() == 0);
    CHECK(prop(root.get(), "log").toString() == QLatin1String("timeout end"));

    // Abort, which ends in UNSENT.
    CHECK(js(engine, QStringLiteral("root.startAndAbort(%1)").arg(str(base + QStringLiteral("/slow")))).toInt() == 0);
    CHECK(prop(root.get(), "log").toString() == QLatin1String("abort end"));

    // A synchronous request.
    CHECK(js(engine, QStringLiteral("root.synchronous(%1)").arg(str(base + QStringLiteral("/text")))).toString() ==
          QLatin1String("200 hello"));

    // Nothing listens on the port: an error, with status 0.
    QTcpServer closed;
    closed.listen(QHostAddress(QStringLiteral("127.0.0.1")), 0);
    const quint16 port = closed.serverPort();
    closed.close();
    js(engine, QStringLiteral("root.request('GET', 'http://127.0.0.1:%1/')").arg(port));
    CHECK(waitFor([&] { return prop(root.get(), "finished").toBool(); }));
    CHECK(prop(root.get(), "status").toInt() == 0);
    CHECK(prop(root.get(), "log").toString() == QLatin1String("error end"));
}

// The request lives until it ends, also when no script holds it.
static void testKeptAlive() {
    TestServer server;
    QQmlEngine engine;
    auto root = load(engine, R"QML(
import QtQml
QtObject {
    property string text
    function go(url) {
        var xhr = new XMLHttpRequest()
        xhr.onload = function() { text = xhr.responseText }
        xhr.open("GET", url)
        xhr.send()
    }
}
)QML");
    CHECK(root);
    if (!root)
        return;
    js(engine, QStringLiteral("root.go(%1)").arg(str(server.base() + QStringLiteral("/text"))));
    engine.collectGarbage();
    CHECK(waitFor([&] { return prop(root.get(), "text").toString() == QLatin1String("hello"); }));
}

static void testLocalFiles() {
    QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("data.txt")));
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("from a file");
    file.close();
    QQmlEngine engine;
    // Relative to the document.
    auto root = load(engine, R"QML(
import QtQml
QtObject {
    property string text
    property int status: -1
    function go(url) {
        var xhr = new XMLHttpRequest()
        xhr.onloadend = function() { text = xhr.responseText; status = xhr.status }
        xhr.open("GET", url)
        xhr.send()
    }
}
)QML",
                     QUrl::fromLocalFile(dir.filePath(QStringLiteral("main.qml"))));
    CHECK(root);
    if (!root)
        return;
    // Reading local files needs QML_XHR_ALLOW_FILE_READ=1, as in Qt.
    qunsetenv("QML_XHR_ALLOW_FILE_READ");
    js(engine, QStringLiteral("root.go('data.txt')"));
    CHECK(waitFor([&] { return prop(root.get(), "status").toInt() != -1; }));
    CHECK(prop(root.get(), "status").toInt() == 0);
    qputenv("QML_XHR_ALLOW_FILE_READ", "1");
    root->setProperty("status", -1);
    js(engine, QStringLiteral("root.go('data.txt')"));
    CHECK(waitFor([&] { return prop(root.get(), "status").toInt() != -1; }));
    CHECK(prop(root.get(), "status").toInt() == 200);
    CHECK(prop(root.get(), "text").toString() == QLatin1String("from a file"));
    root->setProperty("status", -1);
    js(engine, QStringLiteral("root.go('nothing.txt')"));
    CHECK(waitFor([&] { return prop(root.get(), "status").toInt() != -1; }));
    CHECK(prop(root.get(), "status").toInt() == 404);
    qunsetenv("QML_XHR_ALLOW_FILE_READ");
}

// Documents on the network, with relative URLs resolved against them.
static void testRemoteDocuments() {
    TestServer server;
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl(server.base() + QStringLiteral("/main.qml")));
    CHECK(component.status() == QQmlComponent::Ready);
    std::unique_ptr<QObject> root(component.create());
    CHECK(root);
    if (!root) {
        std::printf("  %s\n", component.errorString().toUtf8().constData());
        return;
    }
    CHECK(prop(root.get(), "name").toString() == QLatin1String("remote"));
    QObject *other = prop(root.get(), "other").value<QObject *>();
    CHECK(other && prop(other, "answer").toInt() == 42);
    QJSEngine::setObjectOwnership(root.get(), QJSEngine::CppOwnership);
    engine.globalObject().setProperty(QStringLiteral("root"), engine.newQObject(root.get()));
    js(engine, QStringLiteral("root.fetch()"));
    CHECK(waitFor([&] { return prop(root.get(), "fetched").toString() == QLatin1String("hello"); }));

    QQmlComponent missing(&engine, QUrl(server.base() + QStringLiteral("/missing.qml")));
    CHECK(missing.status() == QQmlComponent::Error);
    CHECK(missing.errorString().contains(QLatin1String("missing.qml")));
}

// XmlListModel with a source on the network.
static void testXmlListModelSource() {
    TestServer server;
    QQmlEngine engine;
    auto root = load(engine, QByteArray(R"QML(
import QtQml
import QtQml.XmlListModel
XmlListModel {
    query: "/rss/channel/item"
    XmlListModelRole { name: "title"; elementName: "title" }
}
)QML"));
    CHECK(root);
    if (!root)
        return;
    root->setProperty("source", QUrl(server.base() + QStringLiteral("/feed.xml")));
    CHECK(waitFor([&] { return prop(root.get(), "count").toInt() == 2; }));
    CHECK(prop(root.get(), "status").toInt() == 1); // Ready
    CHECK(js(engine, QStringLiteral("root.get(1).title")).toString() == QLatin1String("Two"));
    root->setProperty("source", QUrl(server.base() + QStringLiteral("/missing")));
    CHECK(waitFor([&] { return prop(root.get(), "status").toInt() == 3; })); // Error
}

class CountingFactory : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager *create(QObject *parent) override {
        ++made;
        auto *manager = new QNetworkAccessManager(parent);
        manager->setObjectName(QStringLiteral("fromFactory"));
        return manager;
    }
    int made = 0;
};

static void testFactory() {
    TestServer server;
    CountingFactory factory;
    QQmlEngine engine;
    CHECK(engine.networkAccessManagerFactory() == nullptr);
    engine.setNetworkAccessManagerFactory(&factory);
    CHECK(engine.networkAccessManagerFactory() == &factory);
    auto root = load(engine, kRequests);
    CHECK(root);
    if (!root)
        return;
    js(engine, QStringLiteral("root.request('GET', %1)").arg(str(server.base() + QStringLiteral("/text"))));
    CHECK(waitFor([&] { return prop(root.get(), "finished").toBool(); }));
    CHECK(factory.made == 1);
    CHECK(engine.networkAccessManager() && engine.networkAccessManager()->objectName() == QLatin1String("fromFactory"));
    CHECK(engine.networkAccessManager()->parent() == &engine);
    CHECK(factory.made == 1);

    QQmlEngine plain;
    CHECK(plain.networkAccessManager() != nullptr);
    CHECK(plain.networkAccessManager() == plain.networkAccessManager());
}

static void testNetworkInformation() {
    QQmlEngine engine;
    auto root = load(engine, R"QML(
import QtQml
import QtNetwork

QtObject {
    property int reachability: NetworkInformation.reachability
    property int medium: NetworkInformation.transportMedium
    property bool metered: NetworkInformation.isMetered
    property int online: NetworkInformation.Reachability.Online
    property int onlineUnscoped: NetworkInformation.Online
    property int wifi: NetworkInformation.TransportMedium.WiFi
}
)QML");
    CHECK(root);
    if (!root)
        return;
    CHECK(prop(root.get(), "online").toInt() == 4);
    CHECK(prop(root.get(), "onlineUnscoped").toInt() == 4);
    CHECK(prop(root.get(), "wifi").toInt() == 3);
    CHECK(!prop(root.get(), "metered").toBool());
    if (QNetworkInformation *info = QNetworkInformation::instance()) {
        CHECK(prop(root.get(), "reachability").toInt() == static_cast<int>(info->reachability()));
        CHECK(prop(root.get(), "medium").toInt() == static_cast<int>(info->transportMedium()));
    } else {
        CHECK(prop(root.get(), "reachability").toInt() == 0);
    }
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testRequests();
    testKeptAlive();
    testLocalFiles();
    testRemoteDocuments();
    testXmlListModelSource();
    testFactory();
    testNetworkInformation();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("all Qml Network tests passed\n");
    return EXIT_SUCCESS;
}
