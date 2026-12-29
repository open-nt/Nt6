// MIT License - see LICENSE
// Nt Restconf: the messages of RFC 8040, and QRestconfClient against an HTTP server written here on 127.0.0.1.

#include "qrestconfprotocol_p.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QTimeZone>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtRestconf/QtRestconf>
#include <QtYang/QtYang>
#ifdef NT_TEST_TLS
#include "test_certificates.h"
#include <QtNetwork/QSslServer>
#endif

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

namespace {

int failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);                              \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (false)

bool waitFor(const std::function<bool()> &condition, int ms = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > ms)
            return false;
        QCoreApplication::processEvents();
    }
    return true;
}

// An HTTP server for the tests: each request goes to `handler`, which returns the whole response. With `keepOpen`
// the connection stays open after it, in `sockets`.
struct Server {
    struct Request {
        QByteArray verb;
        QByteArray target;
        QByteArray head;
        QByteArray body;

        QByteArray header(const QByteArray &name) const {
            for (const QByteArray &line : head.split('\n')) {
                const qsizetype colon = line.indexOf(':');
                if (colon > 0 && line.left(colon).toLower() == name.toLower())
                    return line.mid(colon + 1).trimmed();
            }
            return QByteArray();
        }
    };
    std::unique_ptr<QTcpServer> server;
    QList<Request> requests;
    QList<QTcpSocket *> sockets;
    std::function<QByteArray(const Request &)> handler;
    bool keepOpen = false;

    explicit Server(QTcpServer *tcp = new QTcpServer) : server(tcp) {
        server->listen(QHostAddress(QHostAddress::LocalHost), 0);
        QObject::connect(server.get(), &QTcpServer::newConnection, server.get(), [this] {
            while (QTcpSocket *socket = server->nextPendingConnection()) {
                auto data = std::make_shared<QByteArray>();
                const auto read = [this, socket, data] {
                    data->append(socket->readAll());
                    const qsizetype end = data->indexOf("\r\n\r\n");
                    if (end < 0)
                        return;
                    Request r;
                    r.head = data->left(end);
                    r.body = data->mid(end + 4);
                    if (r.body.size() < r.header("Content-Length").toLongLong())
                        return;
                    const QList<QByteArray> start = r.head.split('\r').first().split(' ');
                    r.verb = start.value(0);
                    r.target = start.value(1);
                    data->clear();
                    requests.append(r);
                    socket->write(handler ? handler(r) : QByteArray());
                    if (keepOpen)
                        sockets.append(socket);
                    else
                        socket->disconnectFromHost();
                };
                QObject::connect(socket, &QTcpSocket::readyRead, socket, read);
                read();
            }
        });
    }
    QUrl url(const QString &path = QString(), const QString &scheme = QStringLiteral("http")) const {
        return QUrl(QStringLiteral("%1://127.0.0.1:%2%3").arg(scheme).arg(server->serverPort()).arg(path));
    }
};

QByteArray response(const QByteArray &status, const QByteArray &body = QByteArray(),
                    const QByteArray &headers = QByteArray(), const QByteArray &type = "application/yang-data+json") {
    return "HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n" +
           (body.isEmpty() ? QByteArray() : "Content-Type: " + type + "\r\n") + headers + "\r\n" + body;
}

bool finish(const QRestconfReply *reply) {
    return waitFor([reply] { return reply->isFinished(); });
}

const char ErrorBody[] = R"({"ietf-restconf:errors": {"error": [
    {"error-type": "protocol", "error-tag": "invalid-value", "error-app-tag": "range",
     "error-path": "/ietf-interfaces:interfaces", "error-message": "no such interface", "error-info": {"a": 1}},
    {"error-type": "application", "error-tag": "operation-failed"}]}})";

void testErrorsAndLinks() {
    const QList<QRestconfError> errors = QtRestconfPrivate::parseErrors(ErrorBody);
    CHECK(errors.size() == 2);
    CHECK(errors.value(0).type() == QLatin1String("protocol"));
    CHECK(errors.value(0).tag() == QLatin1String("invalid-value"));
    CHECK(errors.value(0).appTag() == QLatin1String("range"));
    CHECK(errors.value(0).path() == QLatin1String("/ietf-interfaces:interfaces"));
    CHECK(errors.value(0).message() == QLatin1String("no such interface"));
    CHECK(errors.value(0).info().value(QLatin1String("a")).toInt() == 1);
    CHECK(errors.value(1).tag() == QLatin1String("operation-failed") && errors.value(1).message().isEmpty());
    CHECK(QtRestconfPrivate::parseErrors(R"({"errors": {"error": {"error-tag": "in-use"}}})").size() == 1);
    CHECK(QtRestconfPrivate::parseErrors("<errors/>").isEmpty());
    CHECK(QtRestconfPrivate::parseErrors("<errors><error><error-tag>in-use</error-tag></error><error><err").size() == 1);

    using QtRestconfPrivate::restconfLink;
    CHECK(restconfLink("<XRD xmlns='http://docs.oasis-open.org/ns/xri/xrd-1.0'><Link rel='lrdd' href='/x'/>"
                       "<Link rel='restconf' href='/top/restconf'/></XRD>") == QLatin1String("/top/restconf"));
    CHECK(restconfLink("<XRD><Link rel='lrdd' href='/x'/></XRD>").isNull());
    CHECK(restconfLink("not xml").isNull());
}

void testEventParser() {
    using QtRestconfPrivate::EventParser;
    // The same events whatever ends the lines and however the bytes arrive.
    for (const QByteArray &eol : {QByteArray("\n"), QByteArray("\r\n"), QByteArray("\r")}) {
        QByteArray text =
            ": comment\nevent: x\ndata: one\ndata:two\ndata\n\nid: 4\n\ndata:  three\n\ndata: unfinished\n";
        text.replace("\n", eol);
        for (qsizetype step : {qsizetype(1), qsizetype(7), text.size()}) {
            EventParser parser;
            QList<QByteArray> events;
            for (qsizetype i = 0; i < text.size(); i += step)
                events += parser.feed(text.mid(i, step));
            CHECK((events == QList<QByteArray>{"one\ntwo\n", " three"}));
        }
    }
    EventParser parser;
    CHECK(parser.feed("data: " + QByteArray(EventParser::MaximumEventSize, 'x') + "\n\n").isEmpty());
    CHECK(parser.overflowed());
}

void testRequestValues() {
    CHECK(QRestconfRequest::listEntry(QStringLiteral("interface"), {QStringLiteral("ge-0/0/1")}) ==
          QLatin1String("interface=ge-0%2F0%2F1"));
    CHECK(QRestconfRequest::listEntry(QStringLiteral("m:l"), {QStringLiteral("a,b"), QString(), QStringLiteral("é")}) ==
          QLatin1String("m:l=a%2Cb,,%C3%A9"));
    QRestconfRequest request;
    request.setDepth(-1);
    CHECK(request.depth() == 0);
    request.setDepth(100000);
    CHECK(request.depth() == 65535);

    QRestconfClient client(QUrl(QStringLiteral("https://user:pw@switch.example:8443/top/rest%20conf/")));
    CHECK(client.serverUrl() == QUrl(QStringLiteral("https://switch.example:8443")));
    CHECK(client.rootPath() == QLatin1String("/top/rest%20conf"));
    CHECK(client.userName() == QLatin1String("user"));
    client.setRootPath(QStringLiteral("/"));
    CHECK(client.rootPath().isEmpty());
    // The same server keeps the credentials, another forgets them and the root path.
    client.setServerUrl(QUrl(QStringLiteral("https://switch.example:8443")));
    CHECK(client.userName() == QLatin1String("user") && client.rootPath().isEmpty());
    client.setServerUrl(QUrl(QStringLiteral("https://other.example:8443")));
    CHECK(client.userName().isEmpty() && client.rootPath() == QLatin1String("/restconf"));
    QRestconfClient later;
    later.setCredentials(QStringLiteral("admin"), QStringLiteral("secret"));
    later.setServerUrl(QUrl(QStringLiteral("https://switch.example")));
    CHECK(later.userName() == QLatin1String("admin"));
    CHECK(QRestconfClient().rootPath() == QLatin1String("/restconf"));
}

void testGet() {
    Server server;
    server.handler = [](const Server::Request &) {
        return response("200 OK", R"({"ietf-interfaces:interface": [{"name": "ge-0/0/1", "speed": "10000000000"}]})",
                        "ETag: \"a1\"\r\nLast-Modified: Tue, 29 Dec 2026 01:02:03 GMT\r\n");
    };
    QRestconfClient client(server.url());
    QRestconfRequest request(QLatin1String("/ietf-interfaces:interfaces/") +
                             QRestconfRequest::listEntry(QStringLiteral("interface"), {QStringLiteral("ge-0/0/1")}));
    request.setContent(QtRestconf::Content::NonConfig);
    request.setDepth(3);
    request.setFields(QStringLiteral("name;statistics(in-octets)"));
    request.setWithDefaults(QtRestconf::WithDefaults::ReportAllTagged);
    request.setInsert(QtRestconf::Insert::First); // does not apply to GET
    int emitted = 0;
    QRestconfReply *reply = client.get(request);
    QObject::connect(reply, &QRestconfReply::finished, reply, [&emitted] { ++emitted; });
    CHECK(!reply->isFinished() && !reply->isSuccessful());
    CHECK(finish(reply));
    CHECK(emitted == 1 && reply->isSuccessful() && reply->httpStatusCode() == 200);
    CHECK(reply->entityTag() == "\"a1\"");
    CHECK(reply->lastModified().toUTC() ==
          QDateTime::fromString(QStringLiteral("2026-12-29T01:02:03Z"), Qt::ISODate).toUTC());
    CHECK(reply->data()
              .value(QLatin1String("ietf-interfaces:interface"))
              .toArray()
              .at(0)
              .toObject()
              .value(QLatin1String("name"))
              .toString() == QLatin1String("ge-0/0/1"));
    CHECK(server.requests.size() == 1);
    const Server::Request sent = server.requests.value(0);
    CHECK(sent.verb == "GET");
    CHECK(sent.target == "/restconf/data/ietf-interfaces:interfaces/interface=ge-0%2F0%2F1?content=nonconfig&depth=3&"
                         "fields=name%3Bstatistics%28in-octets%29&with-defaults=report-all-tagged");
    CHECK(sent.header("Accept") == "application/yang-data+json");
    CHECK(sent.header("Content-Type").isEmpty() && sent.header("Authorization").isEmpty());

    // The whole datastore, conditionally.
    server.requests.clear();
    server.handler = [](const Server::Request &) { return QByteArray("HTTP/1.1 304 Not Modified\r\n\r\n"); };
    QRestconfRequest conditional;
    conditional.setIfNoneMatch("\"a1\"");
    reply = client.get(conditional);
    CHECK(finish(reply));
    CHECK(reply->isSuccessful() && reply->httpStatusCode() == 304 && reply->data().isEmpty());
    CHECK(server.requests.value(0).target == "/restconf/data");
    CHECK(server.requests.value(0).header("If-None-Match") == "\"a1\"");
}

void testChanges() {
    Server server;
    server.handler = [](const Server::Request &r) {
        if (r.verb == "POST")
            return response("201 Created", QByteArray(), "Location: /restconf/data/m:top/l=a%2Fb\r\n");
        return QByteArray("HTTP/1.1 204 No Content\r\n\r\n");
    };
    QRestconfClient client(server.url());
    const QJsonObject data{{QStringLiteral("m:l"), 1}};
    QRestconfRequest request(QStringLiteral("m:top"));
    request.setInsert(QtRestconf::Insert::After, QStringLiteral("m:top/l=x%2Fy"));
    request.setDepth(2); // does not apply
    request.setIfMatch("\"a1\"");

    QRestconfReply *reply = client.post(request, data);
    CHECK(finish(reply) && reply->isSuccessful() && reply->httpStatusCode() == 201);
    CHECK(reply->location() == server.url(QStringLiteral("/restconf/data/m:top/l=a%2Fb")));
    Server::Request sent = server.requests.takeFirst();
    CHECK(sent.verb == "POST" && sent.target == "/restconf/data/m:top?insert=after&point=%2Fm%3Atop%2Fl%3Dx%252Fy");
    CHECK(sent.header("Content-Type") == "application/yang-data+json" && sent.header("If-Match") == "\"a1\"");
    CHECK(sent.body == "{\"m:l\":1}");

    reply = client.put(request, QByteArray("{\"m:top\": {}}"));
    CHECK(finish(reply) && reply->isSuccessful() && reply->httpStatusCode() == 204);
    sent = server.requests.takeFirst();
    CHECK(sent.verb == "PUT" && sent.target.contains("insert=after") && sent.body == "{\"m:top\": {}}");

    reply = client.patch(request, data);
    CHECK(finish(reply) && reply->isSuccessful());
    sent = server.requests.takeFirst();
    CHECK(sent.verb == "PATCH" && sent.target == "/restconf/data/m:top" && sent.body == "{\"m:l\":1}");
    CHECK(sent.header("Content-Type") == "application/yang-data+json");

    reply = client.deleteResource(request);
    CHECK(finish(reply) && reply->isSuccessful());
    sent = server.requests.takeFirst();
    CHECK(sent.verb == "DELETE" && sent.target == "/restconf/data/m:top" && sent.body.isEmpty());
}

void testInvoke() {
    Server server;
    server.handler = [](const Server::Request &) { return response("200 OK", R"({"m:output": {"result": "ok"}})"); };
    QRestconfClient client(server.url());
    QRestconfReply *reply = client.invoke(QStringLiteral("m:reset"), {{QStringLiteral("delay"), 5}});
    CHECK(finish(reply) && reply->isSuccessful());
    CHECK(reply->output().value(QLatin1String("result")).toString() == QLatin1String("ok"));
    CHECK(server.requests.value(0).verb == "POST" && server.requests.value(0).target == "/restconf/operations/m:reset");
    CHECK(server.requests.value(0).body == "{\"m:input\":{\"delay\":5}}");
    reply = client.invoke(QStringLiteral("m:reset"));
    CHECK(finish(reply) && reply->isSuccessful());
    CHECK(server.requests.value(1).body.isEmpty());
    CHECK(server.requests.value(1).header("Content-Type") == "application/yang-data+json"); // some servers insist
}

void testFailures() {
    Server server;
    QByteArray answer = response("404 Not Found", ErrorBody);
    server.handler = [&answer](const Server::Request &) { return answer; };
    QRestconfClient client(server.url());
    const QRestconfRequest request(QStringLiteral("m:top"));

    QRestconfReply *reply = client.get(request);
    CHECK(finish(reply) && !reply->isSuccessful());
    CHECK(reply->error() == QtRestconf::Error::ServerError && reply->httpStatusCode() == 404);
    CHECK(reply->errors().size() == 2 && reply->errorString() == QLatin1String("no such interface"));
    CHECK(reply->data().isEmpty() && reply->body() == ErrorBody);

    answer = response("503 Busy", "<html/>", QByteArray(), "text/html");
    reply = client.get(request);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::ServerError && reply->errors().isEmpty());
    CHECK(reply->errorString().contains(QLatin1String("503 Busy")));

    for (const QByteArray &body : {QByteArray("<data/>"), QByteArray("[1]")}) {
        answer = response("200 OK", body);
        reply = client.get(request);
        CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidResponseError);
        CHECK(!reply->errorString().isEmpty() && reply->body() == body);
    }

    // A body that ends early.
    answer = "HTTP/1.1 200 OK\r\nContent-Length: 100\r\n\r\n{}";
    reply = client.get(request);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::TransportError);

    // Another server is not followed to.
    Server other;
    answer = response("307 Temporary Redirect", QByteArray(), "Location: " + other.url().toEncoded() + "/x\r\n");
    reply = client.get(request);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::TransportError);
    CHECK(reply->networkError() == QNetworkReply::InsecureRedirectError && other.requests.isEmpty());

    // No answer: an abort, a timeout, and a reply deleted while it runs.
    server.keepOpen = true;
    answer.clear();
    reply = client.get(request);
    CHECK(waitFor([&server] { return !server.sockets.isEmpty(); }));
    reply->abort();
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::OperationCanceledError);
    client.setTransferTimeout(50);
    reply = client.get(request);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::TransportError);
    CHECK(reply->networkError() == QNetworkReply::TimeoutError);
    delete client.get(request);
    client.get(request); // goes with the client

    QRestconfClient none;
    reply = none.get(request);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::TransportError);
}

void testDiscovery() {
    Server server;
    QByteArray href = "/top/restconf/";
    server.handler = [&href](const Server::Request &) {
        return response("200 OK", "<XRD><Link rel='restconf' href='" + href + "'/></XRD>", QByteArray(),
                        "application/xrd+xml");
    };
    QRestconfClient client(server.url());
    QRestconfReply *reply = client.discover();
    CHECK(finish(reply) && reply->isSuccessful() && client.rootPath() == QLatin1String("/top/restconf"));
    CHECK(server.requests.value(0).target == "/.well-known/host-meta");
    CHECK(server.requests.value(0).header("Accept") == "application/xrd+xml");

    href = "http://other.example/restconf";
    reply = client.discover();
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidResponseError);
    CHECK(client.rootPath() == QLatin1String("/top/restconf"));

    server.handler = [](const Server::Request &) { return response("200 OK", "<XRD/>"); };
    reply = client.discover();
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidResponseError);
}

void testCredentials() {
    const QByteArray basic = "Basic " + QByteArray("admin:secret").toBase64();
    Server server;
    server.handler = [&basic](const Server::Request &r) {
        return r.header("Authorization") == basic
                   ? response("200 OK", "{}")
                   : response("401 Unauthorized", ErrorBody, "WWW-Authenticate: Basic realm=\"r\"\r\n");
    };
    // Over HTTP the password waits for the question.
    {
        QRestconfClient client(server.url());
        client.setCredentials(QStringLiteral("admin"), QStringLiteral("secret"));
        QRestconfReply *reply = client.get(QRestconfRequest());
        CHECK(finish(reply) && reply->isSuccessful() && server.requests.size() == 2);
        CHECK(server.requests.value(0).header("Authorization").isEmpty());
    }
    // A wrong password is tried once.
    {
        server.requests.clear();
        QRestconfClient client(server.url());
        client.setCredentials(QStringLiteral("admin"), QStringLiteral("wrong"));
        QRestconfReply *reply = client.get(QRestconfRequest());
        CHECK(finish(reply) && reply->error() == QtRestconf::Error::ServerError && reply->httpStatusCode() == 401);
        CHECK(server.requests.size() == 2 && reply->errors().size() == 2);
    }
#ifdef NT_TEST_TLS
    // Over HTTPS it goes with the first request, and a wrong one is not repeated.
    const TestPki pki;
    auto *tls = new QSslServer;
    tls->setSslConfiguration(TestPki::serverConfiguration(pki.server));
    Server secure(tls);
    secure.handler = server.handler;
    QRestconfClient client(secure.url(QString(), QStringLiteral("https")));
    client.setCredentials(QStringLiteral("admin"), QStringLiteral("secret"));
    QRestconfReply *reply = client.get(QRestconfRequest());
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::TransportError); // an unknown authority
    CHECK(reply->networkError() == QNetworkReply::SslHandshakeFailedError && secure.requests.isEmpty());
    client.setSslConfiguration(pki.clientConfiguration());
    reply = client.get(QRestconfRequest());
    CHECK(finish(reply) && reply->isSuccessful() && secure.requests.size() == 1);
    client.setCredentials(QStringLiteral("admin"), QStringLiteral("wrong"));
    secure.requests.clear();
    reply = client.get(QRestconfRequest());
    CHECK(finish(reply) && reply->httpStatusCode() == 401 && secure.requests.size() == 1);

    // Digest takes the place of Basic.
    client.setCredentials(QStringLiteral("admin"), QStringLiteral("secret"));
    secure.requests.clear();
    secure.handler = [](const Server::Request &r) {
        return r.header("Authorization").startsWith("Digest username=\"admin\"")
                   ? response("200 OK", "{}")
                   : response("401 Unauthorized", QByteArray(),
                              "WWW-Authenticate: Digest realm=\"r\", nonce=\"n\", qop=\"auth\"\r\n");
    };
    reply = client.get(QRestconfRequest());
    CHECK(finish(reply) && reply->isSuccessful() && secure.requests.size() == 2);

    // An event stream on another server does not get the password.
    server.requests.clear();
    server.handler = [](const Server::Request &) { return response("403 Forbidden"); };
    QRestconfEventStream *stream = client.subscribe(server.url(QStringLiteral("/stream")));
    CHECK(waitFor([stream] { return stream->isFinished(); }));
    CHECK(server.requests.value(0).header("Authorization").isEmpty());
#endif
}

QByteArray event(int number) {
    return "data: {\"ietf-restconf:notification\": {\ndata: \"eventTime\": \"2026-12-29T01:02:03.5Z\",\ndata: "
           "\"m:event\": {\"n\": " +
           QByteArray::number(number) + "}}}\n\n";
}

void testEventStream() {
    Server server;
    server.keepOpen = true;
    server.handler = [&server](const Server::Request &r) {
        if (r.target.startsWith("/restconf/data/"))
            return response("200 OK", "{\"ietf-restconf-monitoring:location\": \"" + server.url().toEncoded() +
                                          "/streams/NETCONF?a=b\"}");
        return "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\n\r\n: hello\n\n" + event(1);
    };
    QRestconfClient client(server.url());
    client.setTransferTimeout(100); // must not end the idle stream
    const QDateTime start = QDateTime::fromString(QStringLiteral("2026-12-29T11:00:00+10:00"), Qt::ISODate);
    QRestconfEventStream *stream = client.subscribe(QStringLiteral("NETCONF"), start);
    QList<int> numbers;
    QDateTime time;
    int opened = 0, finished = 0;
    QObject::connect(stream, &QRestconfEventStream::opened, stream, [&opened] { ++opened; });
    QObject::connect(stream, &QRestconfEventStream::finished, stream, [&finished] { ++finished; });
    QObject::connect(stream, &QRestconfEventStream::notificationReceived, stream,
                     [&](const QJsonObject &notification, const QDateTime &eventTime) {
                         numbers.append(
                             notification.value(QLatin1String("m:event")).toObject().value(QLatin1String("n")).toInt());
                         time = eventTime;
                     });
    CHECK(waitFor([&numbers] { return numbers.size() == 1; }));
    CHECK(opened == 1 && stream->isOpen() && numbers.value(0) == 1);
    CHECK(time.toUTC().toString(Qt::ISODateWithMs) == QLatin1String("2026-12-29T01:02:03.500Z"));
    CHECK(server.requests.value(0).target ==
          "/restconf/data/ietf-restconf-monitoring:restconf-state/streams/stream=NETCONF/access=json/location");
    CHECK(server.requests.value(1).target == "/streams/NETCONF?a=b&start-time=2026-12-29T01%3A00%3A00.000Z");
    CHECK(server.requests.value(1).header("Accept") == "text/event-stream");
    CHECK(!waitFor([stream] { return stream->isFinished(); }, 300));
    QTcpSocket *socket = server.sockets.value(server.sockets.size() - 1);
    socket->write(event(2) + event(3).left(20));
    CHECK(waitFor([&numbers] { return numbers.size() == 2; }));
    socket->write(event(3).mid(20));
    CHECK(waitFor([&numbers] { return numbers.size() == 3; }));
    socket->disconnectFromHost(); // the server ends the stream
    CHECK(waitFor([&finished] { return finished == 1; }));
    CHECK(!stream->isOpen() && stream->error() == QtRestconf::Error::NoError);

    // close() from a slot, with another event waiting.
    server.handler = [](const Server::Request &) {
        return "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n" + event(1) + event(2);
    };
    const QUrl location = server.url(QStringLiteral("/s"));
    int received = 0;
    QRestconfEventStream *closing = client.subscribe(location);
    QObject::connect(closing, &QRestconfEventStream::notificationReceived, closing,
                     [closing, &received](const QJsonObject &, const QDateTime &) {
                         ++received;
                         closing->close();
                     });
    CHECK(waitFor([closing] { return closing->isFinished(); }));
    CHECK(received == 1 && closing->error() == QtRestconf::Error::NoError);
    // Deleting it there is allowed too.
    received = 0;
    QPointer<QRestconfEventStream> deleted = client.subscribe(location);
    QObject::connect(deleted.data(), &QRestconfEventStream::notificationReceived, &client,
                     [&deleted, &received](const QJsonObject &, const QDateTime &) {
                         ++received;
                         delete deleted.data();
                     });
    CHECK(waitFor([&deleted] { return deleted.isNull(); }));
    CHECK(received == 1);

    const auto failsWith = [&](const QByteArray &answer, QtRestconf::Error error) {
        server.keepOpen = false;
        server.handler = [answer](const Server::Request &) { return answer; };
        QRestconfEventStream *failing = client.subscribe(location);
        CHECK(waitFor([failing] { return failing->isFinished(); }));
        CHECK(failing->error() == error && !failing->errorString().isEmpty());
        return failing;
    };
    failsWith(response("200 OK", "{}"), QtRestconf::Error::InvalidResponseError);
    failsWith("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\ndata: <xml/>\n\n",
              QtRestconf::Error::InvalidResponseError);
    CHECK(failsWith(response("404 Not Found", ErrorBody), QtRestconf::Error::ServerError)->errors().size() == 2);
    // The lookup of the location fails.
    QRestconfEventStream *unknown = client.subscribe(QStringLiteral("none"));
    CHECK(waitFor([unknown] { return unknown->isFinished(); }));
    CHECK(unknown->error() == QtRestconf::Error::ServerError && unknown->httpStatusCode() == 404);
    CHECK(unknown->errors().size() == 2);
    // Closed before anything arrived.
    QRestconfEventStream *early = client.subscribe(QStringLiteral("none"));
    early->close();
    CHECK(early->isFinished() && early->error() == QtRestconf::Error::NoError);
}

const char Model[] = R"(module m {
  yang-version 1.1; namespace "urn:m"; prefix m;
  container top {
    leaf n { type uint32; }
    list l { key id; ordered-by user; leaf id { type string; } leaf big { type uint64; } }
  }
  rpc reset { input { leaf delay { type uint8; } } output { leaf result { type string; } } }
  notification event { leaf n { type uint32; } }
})";
const char XmlType[] = "application/yang-data+xml";

QJsonObject json(const char *text) { return QJsonDocument::fromJson(text).object(); }

void testXml() {
    QYangContext yang;
    CHECK(yang.addModule(Model) && yang.resolve());
    Server server;
    QByteArray answer = response("200 OK", "<l xmlns=\"urn:m\"><id>a</id><big>5</big></l>", QByteArray(), XmlType);
    server.handler = [&answer](const Server::Request &) { return answer; };
    QRestconfClient client(server.url());
    client.setEncoding(QtRestconf::Encoding::Xml);
    const QRestconfRequest entry(QStringLiteral("m:top/l=a"));
    const QJsonObject data = json(R"({"m:l": [{"id": "a", "big": "5"}]})");

    // Without a schema the body is there, but data cannot be converted.
    QRestconfReply *reply = client.get(entry);
    CHECK(finish(reply) && reply->isSuccessful() && reply->data().isEmpty() && reply->body().startsWith("<l "));
    server.requests.clear();
    reply = client.put(entry, data);
    CHECK(!reply->isFinished()); // the caller can still connect to finished()
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidRequestError && server.requests.isEmpty());

    client.setSchema(&yang);
    reply = client.get(entry);
    CHECK(finish(reply) && reply->isSuccessful() && reply->data() == data);
    CHECK(server.requests.value(0).header("Accept") == XmlType);
    reply = client.put(entry, data);
    CHECK(finish(reply) && server.requests.value(1).header("Content-Type") == XmlType);
    CHECK(server.requests.value(1).body == "<l xmlns=\"urn:m\"><id>a</id><big>5</big></l>");
    reply = client.post(QRestconfRequest(QStringLiteral("m:top")), data); // the data is in the resource
    CHECK(finish(reply) && server.requests.value(2).body == server.requests.value(1).body);
    reply = client.put(entry, json(R"({"m:l": [{"id": "a", "none": 1}]})"));
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidRequestError);
    CHECK(reply->errorString().contains(QLatin1String("none")) && server.requests.size() == 3);

    // An operation.
    answer = response("200 OK", "<output xmlns=\"urn:m\"><result>ok</result></output>", QByteArray(), XmlType);
    reply = client.invoke(QStringLiteral("m:reset"), {{QStringLiteral("delay"), 5}});
    CHECK(finish(reply) && reply->output().value(QLatin1String("result")).toString() == QLatin1String("ok"));
    CHECK(server.requests.value(3).body == "<input xmlns=\"urn:m\"><delay>5</delay></input>");

    // Errors, and data that does not fit.
    answer =
        response("409 Conflict",
                 "<errors xmlns=\"urn:ietf:params:xml:ns:yang:ietf-restconf\"><error><error-type>protocol</error-type>"
                 "<error-tag>data-exists</error-tag><error-message>there &amp; back</error-message></error></errors>",
                 QByteArray(), XmlType);
    reply = client.get(entry);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::ServerError && reply->errors().size() == 1);
    CHECK(reply->errors().value(0).tag() == QLatin1String("data-exists"));
    CHECK(reply->errorString() == QLatin1String("there & back"));
    for (const char *body : {"<l xmlns=\"urn:m\"><id>a</id><big>many</big></l>", "<l xmlns=\"urn:m\">", "<l/>"}) {
        answer = response("200 OK", body, QByteArray(), XmlType);
        reply = client.get(entry);
        CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidResponseError && reply->data().isEmpty());
    }

    // A server that answers in the other format than the one asked for.
    answer = response("200 OK", R"({"m:l": [{"id": "a", "big": "5"}]})");
    reply = client.get(entry);
    CHECK(finish(reply) && reply->isSuccessful() && reply->data() == data);
    client.setEncoding(QtRestconf::Encoding::Json);
    answer = response("200 OK", "<l xmlns=\"urn:m\"><id>a</id><big>5</big></l>", QByteArray(), XmlType);
    reply = client.get(entry);
    CHECK(finish(reply) && reply->isSuccessful() && reply->data() == data);
    client.setSchema(nullptr);
    reply = client.get(entry);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidResponseError);
}

void testYangPatch() {
    QYangContext yang;
    CHECK(yang.addModule(Model) && yang.resolve());
    Server server;
    QByteArray answer =
        response("200 OK", R"({"ietf-yang-patch:yang-patch-status": {"patch-id": "p1", "ok": [null]}})");
    server.handler = [&answer](const Server::Request &) { return answer; };
    QRestconfClient client(server.url());
    const QRestconfRequest top(QStringLiteral("m:top"));

    QRestconfYangPatch patch(QStringLiteral("p1"));
    patch.merge(QStringLiteral("/n"), {{QStringLiteral("m:n"), 5}});
    patch.insert(QStringLiteral("l=b"), json(R"({"m:l": [{"id": "b"}]})"), QtRestconf::Insert::Before,
                 QStringLiteral("l=a"));
    patch.move(QStringLiteral("/l=c"), QtRestconf::Insert::First);
    patch.remove(QStringLiteral("/l=d"));
    QRestconfReply *reply = client.patch(top, patch);
    CHECK(finish(reply) && reply->isSuccessful());
    const Server::Request sent = server.requests.value(0);
    CHECK(sent.verb == "PATCH" && sent.target == "/restconf/data/m:top");
    CHECK(sent.header("Content-Type") == "application/yang-patch+json");
    CHECK(QJsonDocument::fromJson(sent.body).object() ==
          json(R"({"ietf-yang-patch:yang-patch": {"patch-id": "p1", "edit": [
        {"edit-id": "edit1", "operation": "merge", "target": "/n", "value": {"m:n": 5}},
        {"edit-id": "edit2", "operation": "insert", "target": "/l=b", "where": "before", "point": "/l=a",
         "value": {"m:l": [{"id": "b"}]}},
        {"edit-id": "edit3", "operation": "move", "target": "/l=c", "where": "first"},
        {"edit-id": "edit4", "operation": "remove", "target": "/l=d"}]}})"));

    // An edit that fails is told in the status, not in ietf-restconf:errors.
    answer =
        response("409 Conflict", R"({"ietf-yang-patch:yang-patch-status": {"patch-id": "p1", "edit-status": {"edit": [
        {"edit-id": "edit1", "ietf-restconf:errors": {"error": [{"error-type": "application",
         "error-tag": "data-exists", "error-message": "it exists"}]}}]}}})");
    reply = client.patch(top, patch);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::ServerError);
    CHECK(reply->errors().value(0).tag() == QLatin1String("data-exists"));
    CHECK(reply->errorString() == QLatin1String("it exists"));

    // In XML.
    client.setEncoding(QtRestconf::Encoding::Xml);
    client.setSchema(&yang);
    answer = response("200 OK");
    reply = client.patch(top, patch);
    CHECK(finish(reply) && reply->isSuccessful());
    CHECK(server.requests.value(2).header("Content-Type") == "application/yang-patch+xml");
    CHECK(server.requests.value(2).body ==
          "<yang-patch xmlns=\"urn:ietf:params:xml:ns:yang:ietf-yang-patch\"><patch-id>p1</patch-id>"
          "<edit><edit-id>edit1</edit-id><operation>merge</operation><target>/n</target>"
          "<value><n xmlns=\"urn:m\">5</n></value></edit>"
          "<edit><edit-id>edit2</edit-id><operation>insert</operation><target>/l=b</target><point>/l=a</point>"
          "<where>before</where><value><l xmlns=\"urn:m\"><id>b</id></l></value></edit>"
          "<edit><edit-id>edit3</edit-id><operation>move</operation><target>/l=c</target><where>first</where></edit>"
          "<edit><edit-id>edit4</edit-id><operation>remove</operation><target>/l=d</target></edit></yang-patch>");
    patch.merge(QStringLiteral("/n"), {{QStringLiteral("m:none"), 5}});
    reply = client.patch(top, patch);
    CHECK(finish(reply) && reply->error() == QtRestconf::Error::InvalidRequestError && server.requests.size() == 3);
}

void testDatastore() {
    Server server;
    server.handler = [](const Server::Request &) { return response("200 OK", "{}"); };
    QRestconfClient client(server.url());
    QRestconfRequest request(QStringLiteral("m:top"));
    request.setDatastore(QStringLiteral("ietf-datastores:operational"));
    CHECK(finish(client.get(request)));
    CHECK(server.requests.value(0).target == "/restconf/ds/ietf-datastores:operational/m:top");
    request.setPath(QString());
    CHECK(finish(client.get(request)));
    CHECK(server.requests.value(1).target == "/restconf/ds/ietf-datastores:operational");
}

void testXmlEventStream() {
    QYangContext yang;
    CHECK(yang.addModule(Model) && yang.resolve());
    Server server;
    server.keepOpen = true;
    server.handler = [&server](const Server::Request &r) {
        if (r.target.startsWith("/restconf/data/"))
            return response("200 OK",
                            "<location xmlns=\"urn:ietf:params:xml:ns:yang:ietf-restconf-monitoring\">" +
                                server.url().toEncoded() + "/stream</location>",
                            QByteArray(), XmlType);
        return QByteArray("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n"
                          "data: <notification xmlns=\"urn:ietf:params:xml:ns:netconf:notification:1.0\">\n"
                          "data: <eventTime>2026-12-29T01:02:03Z</eventTime><event "
                          "xmlns=\"urn:m\"><n>7</n></event></notification>\n\n");
    };
    QRestconfClient client(server.url());
    client.setEncoding(QtRestconf::Encoding::Xml);
    client.setSchema(&yang);
    QRestconfEventStream *stream = client.subscribe(QStringLiteral("NETCONF"));
    QJsonObject received;
    QDateTime time;
    QObject::connect(stream, &QRestconfEventStream::notificationReceived, stream,
                     [&](const QJsonObject &notification, const QDateTime &eventTime) {
                         received = notification;
                         time = eventTime;
                     });
    CHECK(waitFor([&] { return !received.isEmpty() || stream->isFinished(); }));
    CHECK(received.value(QLatin1String("m:event")).toObject().value(QLatin1String("n")).toInt() == 7);
    CHECK(time.toUTC().toString(Qt::ISODate) == QLatin1String("2026-12-29T01:02:03Z"));
    CHECK(server.requests.value(0).target.endsWith("/access=xml/location"));
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testErrorsAndLinks();
    testEventParser();
    testRequestValues();
    testGet();
    testChanges();
    testInvoke();
    testFailures();
    testDiscovery();
    testCredentials();
    testEventStream();
    testXml();
    testYangPatch();
    testDatastore();
    testXmlEventStream();
    if (failures) {
        std::fprintf(stderr, "%d Nt Restconf checks failed\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("All Nt Restconf tests passed\n");
    return EXIT_SUCCESS;
}
