// MIT License - see LICENSE
// Nt Netconf: the messages of RFC 6241 and their framing, and QNetconfClient against a server written here, over TCP,
// over TLS and through this program itself in the place of ssh.

#include "qnetconfprotocol_p.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QPointer>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QXmlStreamReader>
#include <QtNetconf/QtNetconf>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtYang/QYangContext>
#ifndef QT_NO_PROCESS
#include <QtCore/QProcess>
#endif
#ifdef NT_TEST_TLS
#include "test_certificates.h"
#include <QtNetwork/QSslServer>
#include <QtNetwork/QSslSocket>
#endif

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

using namespace QtNetconf;
using QtNetconfPrivate::Message;
using QtNetconfPrivate::MessageReader;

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

bool finish(const QNetconfReply *reply) {
    return waitFor([reply] { return reply->isFinished(); });
}

const char Base[] = "urn:ietf:params:xml:ns:netconf:base:1.0";

QByteArray hello(bool version10, bool version11, const QByteArray &session = "<session-id>42</session-id>") {
    return QByteArray("<hello xmlns=\"") + Base + "\"><capabilities>\n" +
           (version10 ? "<capability> urn:ietf:params:netconf:base:1.0 </capability>" : "") +
           (version11 ? "<capability>urn:ietf:params:netconf:base:1.1</capability>" : "") +
           "<capability>urn:ietf:params:netconf:capability:candidate:1.0</capability>"
           "<capability>urn:example:thing?module=thing&amp;revision=2026-01-01</capability></capabilities>" +
           session + "</hello>";
}

// The other side of a session: answers each request with what `handler` returns, in the framing that both sides have.
struct Peer {
    MessageReader reader;
    QByteArray greeting = hello(true, true);
    bool chunked = false;
    bool greeted = false;
    QList<QByteArray> requests; // without the rpc element
    std::function<QByteArray(const QByteArray &)> handler = [](const QByteArray &) { return QByteArray("<ok/>"); };

    QByteArray feed(const QByteArray &bytes) {
        reader.append(bytes);
        QByteArray out, message;
        while (reader.next(&message)) {
            if (!greeted) {
                greeted = true;
                CHECK(message.contains("urn:ietf:params:netconf:base:1.0<") &&
                      message.contains("urn:ietf:params:netconf:base:1.1<"));
                chunked = greeting.contains("base:1.1");
                reader.setChunked(chunked);
                continue;
            }
            QXmlStreamReader xml(message);
            xml.readNextStartElement();
            const QByteArray id = xml.attributes().value(QLatin1String("message-id")).toString().toUtf8();
            CHECK(xml.name() == QLatin1String("rpc") && xml.namespaceUri() == QLatin1String(Base) && !id.isEmpty());
            const qsizetype begin = message.indexOf('>') + 1;
            requests.append(message.mid(begin, message.lastIndexOf("</rpc>") - begin));
            const QByteArray content = handler(requests.last());
            if (!content.isNull())
                out += reply(content, id);
        }
        CHECK(reader.error().isEmpty());
        return out;
    }
    QByteArray reply(const QByteArray &content, const QByteArray &id) const {
        return QtNetconfPrivate::frame(QByteArray("<rpc-reply xmlns=\"") + Base + "\" message-id=\"" + id + "\">" +
                                           content + "</rpc-reply>",
                                       chunked);
    }
};

struct Server {
    std::unique_ptr<QTcpServer> tcp;
    Peer peer;
    QPointer<QTcpSocket> socket;

    explicit Server(QTcpServer *server = new QTcpServer) : tcp(server) {
        tcp->listen(QHostAddress(QHostAddress::LocalHost), 0);
        QObject::connect(tcp.get(), &QTcpServer::newConnection, tcp.get(), [this] {
            socket = tcp->nextPendingConnection();
            const QByteArray greeting = peer.greeting;
            peer.greeted = peer.chunked = false;
            peer.reader = MessageReader();
            socket->write(QtNetconfPrivate::frame(greeting, false));
            const auto read = [this, s = socket.data()] {
                const QByteArray out = peer.feed(s->readAll());
                if (!out.isEmpty())
                    s->write(out);
            };
            QObject::connect(socket.data(), &QTcpSocket::readyRead, socket.data(), read);
            read();
        });
    }
};

// A client on a TCP connection, as on a channel that a program has made itself.
struct Session {
    Server server;
    QTcpSocket socket;
    QNetconfClient client;
    int connected = 0, disconnected = 0;
    QList<Error> errors;

    Session() {
        QObject::connect(&client, &QNetconfClient::connected, &client, [this] { ++connected; });
        QObject::connect(&client, &QNetconfClient::disconnected, &client, [this] { ++disconnected; });
        QObject::connect(&client, &QNetconfClient::errorOccurred, &client, [this](Error e) { errors.append(e); });
    }
    bool open() {
        socket.connectToHost(QHostAddress(QHostAddress::LocalHost), server.tcp->serverPort());
        CHECK(socket.waitForConnected(5000));
        client.connectToDevice(&socket);
        return waitFor([this] { return client.state() != State::Connecting; }) && client.state() == State::Connected;
    }
};

void testFraming() {
    // The example of RFC 6242, section 4.2, whole and byte by byte.
    const QByteArray chunks =
        "\n#4\n<rpc\n#18\n message-id=\"102\"\n\n#79\n     xmlns=\"urn:ietf:params:xml:ns:netconf:base:"
        "1.0\">\n  <close-session/>\n</rpc>\n##\n";
    const QByteArray expected = "<rpc message-id=\"102\"\n     xmlns=\"urn:ietf:params:xml:ns:netconf:base:1.0\">\n  "
                                "<close-session/>\n</rpc>";
    for (const qsizetype step : {chunks.size(), qsizetype(1), qsizetype(7)}) {
        MessageReader reader;
        reader.setChunked(true);
        QList<QByteArray> messages;
        QByteArray message;
        const QByteArray twice = chunks + chunks;
        for (qsizetype i = 0; i < twice.size(); i += step) {
            reader.append(twice.mid(i, step));
            while (reader.next(&message))
                messages.append(message);
        }
        CHECK(reader.error().isEmpty() && messages == QList<QByteArray>({expected, expected}));
    }
    for (const char *wrong : {"x", "\nx", "\n#0\n", "\n#04\nabcd", "\n#-1\n", "\n#a\n", "\n##\n", "\n#4294967296\n",
                              "\n#4\nabcdefgh", "\n#12345678901234", "\n#4294967295\n"}) {
        MessageReader reader;
        reader.setChunked(true);
        reader.append(wrong);
        QByteArray message;
        CHECK(!reader.next(&message) && !reader.error().isEmpty());
        reader.append(chunks);
        CHECK(!reader.next(&message)); // there is no way back
    }
    MessageReader marked;
    QByteArray message;
    QList<QByteArray> messages;
    for (const char c : QByteArray("<a>]]>]]</a>]]>]]><b/>]]>]]>")) {
        marked.append(QByteArray(1, c));
        while (marked.next(&message))
            messages.append(message);
    }
    CHECK(messages == QList<QByteArray>({"<a>]]>]]</a>", "<b/>"}));
    // The framing changes between two messages that arrived together.
    marked.append("<hello/>]]>]]>" + chunks);
    CHECK(marked.next(&message) && message == "<hello/>");
    marked.setChunked(true);
    CHECK(marked.next(&message) && message == expected);

    CHECK(QtNetconfPrivate::frame("<\xc3\xa9/>", true) == "\n#5\n<\xc3\xa9/>\n##\n"); // bytes, not characters
    CHECK(QtNetconfPrivate::frame("<a/>", false) == "<a/>]]>]]>");
}

void testMessages() {
    Message m = Message::parse(hello(true, true));
    CHECK(m.kind == Message::Hello && m.sessionId == 42 && m.capabilities.size() == 4);
    CHECK(m.capabilities.value(0) == QLatin1String("urn:ietf:params:netconf:base:1.0"));

    m = Message::parse(
        "<nc:rpc-reply xmlns:nc=\"urn:ietf:params:xml:ns:netconf:base:1.0\" xmlns:p=\"urn:p\" "
        "message-id=\"7\"><nc:data a=\"&lt;&quot;\"><p:x>p:id &amp; more</p:x></nc:data></nc:rpc-reply>");
    CHECK(m.kind == Message::Reply && m.hasMessageId && m.messageId == QLatin1String("7"));
    CHECK(m.content.contains("xmlns:p=\"urn:p\"") && m.text == QLatin1String("p:id & more"));
    CHECK(QtNetconfPrivate::wellFormedError(m.content).isEmpty()); // it stands on its own
    CHECK(m.content.contains("a=\"&lt;&quot;\"") && m.content.contains("p:id &amp; more"));

    m = Message::parse(
        "<rpc-reply xmlns=\"urn:ietf:params:xml:ns:netconf:base:1.0\"><rpc-error>"
        "<error-type>application</error-type><error-tag>lock-denied</error-tag>"
        "<error-severity>error</error-severity><error-app-tag>t</error-app-tag>"
        "<error-path xmlns:t=\"urn:t\">/t:a</error-path><error-message xml:lang=\"en\"> Held </error-message>"
        "<error-info><session-id>454</session-id></error-info></rpc-error>"
        "<rpc-error><error-tag>x</error-tag><error-severity>warning</error-severity></rpc-error><ok/>"
        "</rpc-reply>");
    CHECK(m.kind == Message::Reply && !m.hasMessageId && m.errors.size() == 2 && m.content.isEmpty());
    const QNetconfError error = m.errors.value(0);
    CHECK(error.type() == QLatin1String("application") && error.tag() == QLatin1String("lock-denied"));
    CHECK(error.severity() == QLatin1String("error") && error.appTag() == QLatin1String("t") && !error.isWarning());
    CHECK(error.path() == QLatin1String("/t:a") && error.message() == QLatin1String("Held"));
    CHECK(error.info().contains("<session-id>454</session-id>") && m.errors.value(1).isWarning());

    m = Message::parse("<notification xmlns=\"urn:ietf:params:xml:ns:netconf:notification:1.0\"><eventTime>"
                       "2026-12-29T11:02:03.5+10:00</eventTime><link-down xmlns=\"urn:x\"><name>a</name></link-down>"
                       "</notification>");
    CHECK(m.kind == Message::Notification);
    CHECK(m.eventTime.toUTC().toString(Qt::ISODateWithMs) == QLatin1String("2026-12-29T01:02:03.500Z"));
    CHECK(m.content == "<link-down xmlns=\"urn:x\"><name>a</name></link-down>");

    for (const char *wrong :
         {"", "text", "<rpc-reply>", "<rpc-reply/><rpc-reply/>", "<rpc/>", "<rpc-reply><a></b></rpc-reply>",
          "<!DOCTYPE a [<!ENTITY e \"x\">]><rpc-reply><data>&e;</data></rpc-reply>"}) {
        m = Message::parse(wrong);
        CHECK(m.kind == Message::Invalid && !m.error.isEmpty());
    }
}

void testMessageSignals() {
    for (const bool chunked : {false, true}) {
        Session s;
        s.server.peer.greeting = hello(true, chunked);
        QList<QByteArray> sent, received;
        State then = State::Unconnected;
        QObject::connect(&s.client, &QNetconfClient::messageSent, &s.client,
                         [&](const QByteArray &m) { sent.append(m); });
        QObject::connect(&s.client, &QNetconfClient::messageReceived, &s.client, [&](const QByteArray &m) {
            received.append(m);
            then = s.client.state();
        });
        CHECK(s.open());
        CHECK(sent.size() == 1 && sent.value(0).contains("<hello") && sent.value(0).endsWith("</hello>"));
        CHECK(received == QList<QByteArray>({s.server.peer.greeting}) && then == State::Connecting);

        s.server.peer.handler = [](const QByteArray &) { return QByteArray("<data><a xmlns=\"urn:a\"/></data>"); };
        QNetconfReply *reply = s.client.get();
        CHECK(sent.size() == 2 && sent.last().startsWith("<rpc ") && sent.last().endsWith("<get/></rpc>"));
        CHECK(finish(reply) && received.size() == 2 && received.last().startsWith("<rpc-reply "));
        CHECK(received.last().endsWith("<data><a xmlns=\"urn:a\"/></data></rpc-reply>"));

        // What is not sent is not reported, and what cannot be understood is.
        CHECK(finish(s.client.rpc("<a>")) && sent.size() == 2);
        s.server.socket->write(QtNetconfPrivate::frame("<nonsense/>", chunked));
        CHECK(waitFor([&s] { return s.disconnected == 1; }) && received.last() == "<nonsense/>");
    }
    // A slot may end the session, or the client with it, before the message is handled.
    Session s;
    QObject::connect(&s.client, &QNetconfClient::messageReceived, &s.client,
                     [&s](const QByteArray &) { s.client.abort(); });
    CHECK(!s.open() && s.connected == 0 && s.errors.isEmpty());

    Server server;
    QTcpSocket socket;
    socket.connectToHost(QHostAddress(QHostAddress::LocalHost), server.tcp->serverPort());
    CHECK(socket.waitForConnected(5000));
    QPointer<QNetconfClient> client = new QNetconfClient;
    QObject::connect(client.data(), &QNetconfClient::messageReceived, &socket, [&client] { delete client.data(); });
    client->connectToDevice(&socket);
    CHECK(waitFor([&client] { return client.isNull(); }));

    // A slot of messageSent() may delete the client as the session begins, or end the session as it closes.
    {
        QTcpSocket socket2;
        socket2.connectToHost(QHostAddress(QHostAddress::LocalHost), server.tcp->serverPort());
        CHECK(socket2.waitForConnected(5000));
        QPointer<QNetconfClient> doomed = new QNetconfClient;
        QObject::connect(doomed.data(), &QNetconfClient::messageSent, &socket2, [&doomed] { delete doomed.data(); });
        doomed->connectToDevice(&socket2);
        CHECK(doomed.isNull());
    }
    {
        Session c;
        CHECK(c.open());
        QObject::connect(&c.client, &QNetconfClient::messageSent, &c.client, [&c] { c.client.abort(); });
        c.client.close();
        CHECK(c.client.state() == State::Unconnected && c.disconnected == 1);
    }
    // The server answers and goes away at once, and a slot of the answer deletes the client.
    {
        Server last;
        last.peer.handler = [](const QByteArray &) { return QByteArray("<ok/>"); };
        QTcpSocket socket3;
        socket3.connectToHost(QHostAddress(QHostAddress::LocalHost), last.tcp->serverPort());
        CHECK(socket3.waitForConnected(5000));
        QPointer<QNetconfClient> gone = new QNetconfClient;
        gone->connectToDevice(&socket3);
        CHECK(waitFor([&gone] { return gone->state() == State::Connected; }));
        QObject::connect(last.socket.data(), &QTcpSocket::readyRead, last.socket.data(),
                         [&last] { last.socket->disconnectFromHost(); }); // after the answer is written
        QNetconfReply *reply = gone->rpc("<a/>");
        QObject::connect(reply, &QNetconfReply::finished, &socket3, [&gone] { delete gone.data(); });
        CHECK(waitFor([&gone] { return gone.isNull(); }));
    }
}

void testOperations(bool version10, bool version11) {
    Session s;
    s.server.peer.greeting = hello(version10, version11);
    CHECK(s.client.state() == State::Unconnected);
    CHECK(s.open());
    CHECK(s.connected == 1 && s.client.sessionId() == 42 &&
          s.client.capabilities().size() == (version10 && version11 ? 4 : 3));
    CHECK(s.client.hasCapability(QStringLiteral(":candidate")) &&
          s.client.hasCapability(QStringLiteral(":candidate:1.0")));
    CHECK(!s.client.hasCapability(QStringLiteral(":cand")) &&
          !s.client.hasCapability(QStringLiteral(":candidate:1.1")));
    CHECK(s.client.hasCapability(QStringLiteral("urn:example:thing")) &&
          !s.client.hasCapability(QStringLiteral("urn:example")));

    const auto sent = [&s](QNetconfReply *reply) {
        CHECK(finish(reply) && reply->isSuccessful() && reply->data().isEmpty() && reply->errorString().isEmpty());
        delete reply;
        return s.server.peer.requests.isEmpty() ? QByteArray() : s.server.peer.requests.takeLast();
    };
    QNetconfClient &c = s.client;
    CHECK(sent(c.get()) == "<get/>");
    CHECK(sent(c.get(QByteArray("<a xmlns=\"urn:a\"/>"))) ==
          "<get><filter type=\"subtree\"><a xmlns=\"urn:a\"/></filter></get>");
    CHECK(sent(c.getConfig(Datastore::Running, QNetconfFilter::xpath(QStringLiteral("/p:a[b='1']"),
                                                                     {{QStringLiteral("p"), QStringLiteral("urn:p")}})))
              .startsWith(
                  "<get-config><source><running/></source><filter type=\"xpath\" xmlns:p=\"urn:p\" select=\"/p:a[b="));
    CHECK(sent(c.editConfig(Datastore::Candidate, "<a xmlns=\"urn:a\"/>")) ==
          "<edit-config><target><candidate/></target><config><a xmlns=\"urn:a\"/></config></edit-config>");
    CHECK(sent(c.editConfig(Datastore::Running, "<a/>", DefaultOperation::None, ErrorOption::RollbackOnError)) ==
          "<edit-config><target><running/></target><default-operation>none</default-operation>"
          "<error-option>rollback-on-error</error-option><config><a/></config></edit-config>");
    CHECK(sent(c.copyConfig(Datastore::Running, Datastore::Startup)) ==
          "<copy-config><target><startup/></target><source><running/></source></copy-config>");
    CHECK(sent(c.deleteConfig(Datastore::Startup)) == "<delete-config><target><startup/></target></delete-config>");
    CHECK(sent(c.lock(Datastore::Candidate)) == "<lock><target><candidate/></target></lock>");
    CHECK(sent(c.unlock(Datastore::Candidate)) == "<unlock><target><candidate/></target></unlock>");
    CHECK(sent(c.validate(Datastore::Candidate)) == "<validate><source><candidate/></source></validate>");
    CHECK(sent(c.commit()) == "<commit/>");
    CHECK(sent(c.commit(QStringLiteral("a&b"))) == "<commit><persist-id>a&amp;b</persist-id></commit>");
    CHECK(sent(c.confirmedCommit(60, QStringLiteral("x"))) ==
          "<commit><confirmed/><confirm-timeout>60</confirm-timeout><persist>x</persist></commit>");
    CHECK(sent(c.cancelCommit()) == "<cancel-commit/>" && sent(c.discardChanges()) == "<discard-changes/>");
    CHECK(sent(c.killSession(7)) == "<kill-session><session-id>7</session-id></kill-session>");
    CHECK(sent(c.rpc("<reboot xmlns=\"urn:ops\"/>")) == "<reboot xmlns=\"urn:ops\"/>");
    const QByteArray subscription =
        sent(c.subscribe(QStringLiteral("NETCONF"), QNetconfFilter(),
                         QDateTime::fromString(QStringLiteral("2026-12-29T11:00:00+10:00"), Qt::ISODate)));
    CHECK(subscription.contains("<stream>NETCONF</stream><startTime>2026-12-29T01:00:00.000Z</startTime>"));

    // Data, and a message larger than a segment.
    const QByteArray big(300000, 'x');
    s.server.peer.handler = [&big](const QByteArray &) { return "<data><a xmlns=\"urn:a\">" + big + "</a></data>"; };
    QNetconfReply *reply = c.get();
    CHECK(finish(reply) && reply->text().size() == big.size() && reply->data().startsWith("<data xmlns=\""));
    CHECK(QtNetconfPrivate::wellFormedError(reply->data()).isEmpty());

    // Requests that cannot be sent do not disturb the session.
    s.server.peer.requests.clear();
    for (const char *wrong : {"<a>", "<a/></rpc><rpc message-id=\"1\"><b/>", "<a>&nope;</a>"}) {
        reply = c.rpc(wrong);
        CHECK(!reply->isFinished());
        CHECK(finish(reply) && reply->error() == Error::RequestError && !reply->errorString().isEmpty());
    }
    // A filter or a configuration cannot end the elements around it, nor a prefix add attributes.
    const QByteArray escape = "</filter></get><delete-config><target><startup/></target></delete-config><get><filter>";
    for (QNetconfReply *wrong :
         {c.get(escape), c.getConfig(Datastore::Running, escape),
          c.editConfig(Datastore::Running, "</config></edit-config><delete-config><target><startup/></target>"
                                           "</delete-config><edit-config><config>"),
          c.subscribe(QString(), QNetconfFilter(escape))}) {
        CHECK(finish(wrong) && wrong->error() == Error::RequestError);
        delete wrong;
    }
    CHECK(s.server.peer.requests.isEmpty());
    CHECK(QNetconfFilter::xpath(QStringLiteral("/p:a"), {{QStringLiteral("p=\"urn:p\" q"), QStringLiteral("urn:q")},
                                                         {QStringLiteral("q.1"), QStringLiteral("urn:q")}})
              .toXml() == "<filter type=\"xpath\" xmlns:q.1=\"urn:q\" select=\"/p:a\"/>");
    reply = c.rpc("<a><![CDATA[]]]]><![CDATA[>]]]]><![CDATA[>]]></a>");
    CHECK(finish(reply) && reply->isSuccessful());
    reply = c.rpc("<a b=']]>]]>'/>"); // the mark of NETCONF 1.0 in the data
    CHECK(finish(reply) && reply->isSuccessful() == version11);
    CHECK(s.server.peer.requests.size() == (version11 ? 2 : 1) && s.errors.isEmpty());

    s.server.peer.handler = [](const QByteArray &) { return QByteArray("<ok/>"); };
    c.close();
    CHECK(c.state() == State::Closing);
    CHECK(waitFor([&s] { return s.disconnected == 1; }));
    CHECK(s.server.peer.requests.last() == "<close-session/>" && c.state() == State::Unconnected);
    CHECK(c.error() == Error::NoError && s.errors.isEmpty() && s.socket.isOpen()); // the device is not the client's
    reply = c.get();
    CHECK(finish(reply) && reply->error() == Error::RequestError);
}

void testAnswers() {
    Session s;
    CHECK(s.open());
    Peer &peer = s.server.peer;
    peer.handler = [](const QByteArray &) {
        return QByteArray("<rpc-error><error-tag>in-use</error-tag><error-severity>error</error-severity></rpc-error>");
    };
    QNetconfReply *reply = s.client.commit();
    CHECK(finish(reply) && reply->error() == Error::ServerError && reply->errorString() == QLatin1String("in-use"));
    peer.handler = [](const QByteArray &) {
        return QByteArray("<rpc-error><error-tag>w</error-tag><error-severity>warning</error-severity></rpc-error>"
                          "<data/>");
    };
    reply = s.client.get();
    CHECK(finish(reply) && reply->isSuccessful() && reply->errors().size() == 1 && !reply->data().isEmpty());

    // Answers out of order, one to nothing, and a request that was abandoned or deleted.
    peer.handler = [](const QByteArray &) { return QByteArray(); };
    QNetconfReply *first = s.client.rpc("<one/>");
    QNetconfReply *second = s.client.rpc("<two/>");
    QNetconfReply *third = s.client.rpc("<three/>");
    delete s.client.rpc("<four/>");
    CHECK(waitFor([&peer] { return peer.requests.size() == 6; }));
    third->abort();
    CHECK(third->isFinished() && third->error() == Error::OperationCanceledError);
    s.server.socket->write(peer.reply("<b/>", "4") + peer.reply("<x/>", "99") + peer.reply("<c/>", "5") +
                           peer.reply("<d/>", "6") + peer.reply("<a/>", "3"));
    CHECK(finish(first) && finish(second) && first->data().startsWith("<a") && second->data().startsWith("<b"));
    CHECK(third->data().isEmpty() && s.errors.isEmpty());

    // An error that names no request is about the oldest one.
    first = s.client.rpc("<one/>");
    second = s.client.rpc("<two/>");
    CHECK(waitFor([&peer] { return peer.requests.size() == 8; }));
    s.server.socket->write(QtNetconfPrivate::frame(
        "<rpc-reply><rpc-error><error-tag>malformed-message</error-tag></rpc-error></rpc-reply>", true));
    CHECK(finish(first) && first->error() == Error::ServerError && !second->isFinished());

    // No answer in time.
    s.client.setReplyTimeout(50);
    reply = s.client.get();
    CHECK(finish(reply) && reply->error() == Error::TimeoutError && s.client.state() == State::Connected);

    // The server goes away: what waits fails, once.
    int finished = 0;
    QObject::connect(second, &QNetconfReply::finished, second, [&finished] { ++finished; });
    s.server.socket->abort();
    CHECK(waitFor([&s] { return s.disconnected == 1; }));
    CHECK(finished == 1 && second->error() == Error::ConnectionError && !second->errorString().isEmpty());
    CHECK(s.errors == QList<Error>({Error::ConnectionError}) && !s.client.errorString().isEmpty());

    // A client may be deleted from the slots of its signals.
    for (const bool onReply : {true, false}) {
        Server server;
        QTcpSocket socket;
        socket.connectToHost(QHostAddress(QHostAddress::LocalHost), server.tcp->serverPort());
        QPointer<QNetconfClient> client = new QNetconfClient;
        QObject::connect(client.data(), &QNetconfClient::connected, &socket, [&client, onReply] {
            if (!onReply) {
                delete client.data();
                return;
            }
            QObject::connect(client->get(), &QNetconfReply::finished, qApp, [&client] { delete client.data(); });
        });
        CHECK(socket.waitForConnected(5000));
        client->connectToDevice(&socket);
        CHECK(waitFor([&client] { return client.isNull(); }));
    }
}

void testNotifications() {
    Session s;
    QList<QByteArray> events;
    QObject::connect(&s.client, &QNetconfClient::notificationReceived, &s.client,
                     [&](const QByteArray &event, const QDateTime &time) {
                         events.append(event);
                         CHECK(time.isValid());
                         if (events.size() == 3)
                             s.client.abort();
                     });
    CHECK(s.open());
    const auto notification = [](const QByteArray &name) {
        return QtNetconfPrivate::frame("<notification xmlns=\"urn:ietf:params:xml:ns:netconf:notification:1.0\">"
                                       "<eventTime>2026-12-29T01:02:03Z</eventTime><" +
                                           name + " xmlns=\"urn:x\"/></notification>",
                                       true);
    };
    QNetconfReply *reply = s.client.subscribe();
    CHECK(finish(reply) && reply->isSuccessful());
    s.server.socket->write(notification("one") + notification("two"));
    CHECK(waitFor([&events] { return events.size() == 2; }));
    CHECK(events.value(1) == "<two xmlns=\"urn:x\"></two>");
    // The slot ends the session at the third; the fourth is not delivered.
    s.server.socket->write(notification("three") + notification("four"));
    CHECK(waitFor([&s] { return s.disconnected == 1; }));
    QCoreApplication::processEvents();
    CHECK(events.size() == 3 && s.errors.isEmpty());
}

void testGreetings() {
    const auto refused = [](const QByteArray &greeting, Error error) {
        Session s;
        s.server.peer.greeting = greeting;
        s.client.setReplyTimeout(100);
        CHECK(!s.open());
        CHECK(s.errors == QList<Error>({error}) && s.connected == 0 && s.disconnected == 0);
        CHECK(s.client.error() == error && !s.client.errorString().isEmpty());
    };
    refused(hello(false, false), Error::ProtocolError);
    refused(hello(true, true, QByteArray()), Error::ProtocolError);
    refused("<rpc-reply/>", Error::ProtocolError);
    refused("SSH-2.0-nothing", Error::ProtocolError);

    // Silence.
    QTcpServer silent;
    silent.listen(QHostAddress(QHostAddress::LocalHost), 0);
    QTcpSocket socket;
    socket.connectToHost(QHostAddress(QHostAddress::LocalHost), silent.serverPort());
    CHECK(socket.waitForConnected(5000));
    QNetconfClient client;
    client.setReplyTimeout(50);
    client.connectToDevice(&socket);
    client.connectToDevice(&socket); // is refused; the first goes on
    CHECK(waitFor([&client] { return client.state() == State::Unconnected; }));
    CHECK(client.error() == Error::TimeoutError);

    // A second hello, and nonsense in a session.
    for (const QByteArray &message : {hello(true, true), QByteArray("<rpc-reply>")}) {
        Session s;
        CHECK(s.open());
        QNetconfReply *reply = nullptr;
        s.server.peer.handler = [](const QByteArray &) { return QByteArray(); };
        reply = s.client.get();
        s.server.socket->write(QtNetconfPrivate::frame(message, true));
        CHECK(finish(reply) && reply->error() == Error::ProtocolError && s.disconnected == 1);
        // The same client can connect again.
        s.socket.abort();
        CHECK(s.open() && s.connected == 2 && s.client.error() == Error::NoError);
    }
}

const char Library[] = "module lib { namespace \"urn:lib\"; prefix l; include lib-sub; typedef t { type string; } }";
const char LibrarySub[] = "submodule lib-sub { belongs-to lib { prefix l; } typedef s { type string; } }";
const char Device[] =
    "module device { namespace \"urn:dev\"; prefix d; import lib { prefix l; } import std { prefix s; } "
    "container top { leaf a { type l:t; } leaf b { type s:t; } leaf c { type string { pattern '<&>'; } } } "
    "revision 2026-01-01; }";
const char Standard[] = "module std { namespace \"urn:std\"; prefix s; typedef t { type int8; } }";

void testSchemaLoader() {
    Session s;
    CHECK(s.open());
    s.server.peer.handler = [](const QByteArray &request) {
        const auto schema = [](const QByteArray &name, const QByteArray &version, const QByteArray &format = "yang") {
            return "<schema><identifier>" + name + "</identifier><version>" + version +
                   "</version><format xmlns:m=\"urn:m\">m:" + format +
                   "</format><namespace>urn:x</namespace><location>NETCONF</location></schema>";
        };
        if (request.contains("netconf-state"))
            return "<data><netconf-state xmlns=\"urn:ietf:params:xml:ns:yang:ietf-netconf-monitoring\"><schemas>" +
                   schema("device", "2025-01-01") + schema("device", "2026-01-01") + schema("lib", "") +
                   schema("device", "2027-01-01", "yin") + "</schemas></netconf-state></data>";
        const auto text = [](const char *yang) {
            return "<data xmlns=\"urn:ietf:params:xml:ns:yang:ietf-netconf-monitoring\">" +
                   QString::fromLatin1(yang).toHtmlEscaped().toLatin1() + "</data>";
        };
        if (request.contains("<identifier>device</identifier><version>2026-01-01</version>"))
            return text(Device);
        if (request.contains("<identifier>lib</identifier></get-schema>"))
            return text(Library);
        if (request.contains("<identifier>lib-sub</identifier>"))
            return text(LibrarySub);
        return QByteArray("<rpc-error><error-tag>invalid-value</error-tag><error-message>no such schema</error-message>"
                          "</rpc-error>");
    };
    QNetconfReply *reply = s.client.getSchema(QStringLiteral("device"), QStringLiteral("2026-01-01"));
    CHECK(finish(reply) && reply->text() == QLatin1String(Device));

    QYangContext yang;
    QNetconfSchemaLoader loader(&s.client, &yang);
    QStringList received;
    QList<bool> finished;
    QObject::connect(&loader, &QNetconfSchemaLoader::moduleReceived, &loader,
                     [&received](const QString &name, const QString &revision, const QByteArray &text) {
                         received.append(name + QLatin1Char('@') + revision);
                         CHECK(text.contains("prefix"));
                     });
    QObject::connect(&loader, &QNetconfSchemaLoader::finished, &loader,
                     [&finished](bool all) { finished.append(all); });
    // The device does not give out what its module imports.
    loader.load();
    CHECK(loader.isRunning());
    CHECK(waitFor([&finished] { return finished.size() == 1; }));
    CHECK(!finished.value(0) && !loader.isRunning() && loader.failedModules() == QStringList(QStringLiteral("std")));
    CHECK(loader.errorString().contains(QLatin1String("no such schema")));
    CHECK(received.size() == 3 && received.contains(QLatin1String("device@2026-01-01")));
    CHECK(loader.availableModules().value(QStringLiteral("device")) == QLatin1String("2026-01-01"));

    // Its place is a search path, and what is there already is not asked for again.
    const QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("std.yang")));
    CHECK(file.open(QIODevice::WriteOnly) && file.write(Standard) > 0);
    file.close();
    yang.addSearchPath(dir.path());
    s.server.peer.requests.clear();
    loader.load({QStringLiteral("device"), QStringLiteral("lib")});
    CHECK(waitFor([&finished] { return finished.size() == 2; }));
    CHECK(finished.value(1) && loader.failedModules().isEmpty() && loader.errorString().isEmpty());
    CHECK(received.size() == 3 && yang.contains(QStringLiteral("device:top/b")));
    for (const QByteArray &request : std::as_const(s.server.peer.requests))
        CHECK(!request.contains("<identifier>device") && !request.contains("<identifier>lib<"));
    // One that a fresh context gets by the way.
    QYangContext other;
    other.addSearchPath(dir.path());
    QNetconfSchemaLoader again(&s.client, &other);
    QObject::connect(&again, &QNetconfSchemaLoader::finished, &again, [&finished](bool all) { finished.append(all); });
    again.load({QStringLiteral("device")});
    CHECK(waitFor([&finished] { return finished.size() == 3; }));
    CHECK(finished.value(2) && other.modules().size() == 3);

    // The session ends while it runs.
    QYangContext third;
    QNetconfSchemaLoader broken(&s.client, &third);
    QObject::connect(&broken, &QNetconfSchemaLoader::finished, &broken,
                     [&finished](bool all) { finished.append(all); });
    broken.load();
    s.client.abort();
    CHECK(waitFor([&finished] { return finished.size() == 4; }));
    CHECK(!finished.value(3) && !broken.errorString().isEmpty());
}

#ifndef QT_NO_PROCESS
// This program as ssh: checks what it was started with and is the server.
int runAsSsh(const QStringList &arguments) {
    const QString host = arguments.value(arguments.size() - 2);
    const auto has = [&arguments](const char *text) { return arguments.contains(QLatin1String(text)); };
    const auto complain = [](const char *text) {
        std::fprintf(stderr, "%s\n", text);
        return 255;
    };
    if (arguments.value(arguments.size() - 3) != QLatin1String("--") || !has("-s") || !has("ClearAllForwardings=yes"))
        return complain("wrong arguments");
    if (host == QLatin1String("refused"))
        return complain("Permission denied (publickey).");
    if (host == QLatin1String("stubborn")) {
#ifndef _WIN32
        std::signal(SIGTERM, SIG_IGN);
#endif
    }
    if (host == QLatin1String("password")) {
        // What ssh does for a password.
        QProcess ask;
        ask.start(qEnvironmentVariable("SSH_ASKPASS"), {QStringLiteral("password: ")});
        if (!ask.waitForFinished() || ask.readAllStandardOutput() != "s3cret \"$x\n" || has("BatchMode=yes") ||
            !has("StrictHostKeyChecking=yes") || arguments.join(QLatin1Char(' ')).contains(QLatin1String("s3cret")))
            return complain("wrong password");
    } else if (!has("BatchMode=yes") || qEnvironmentVariableIsSet("NT_NETCONF_PASSWORD")) {
        return complain("a password was not to be given");
    }
    if (arguments.value(0) != QLatin1String("-i") || !has("me") || !has("2830"))
        return complain("missing arguments");
    QFile in, out;
    if (!in.open(stdin, QIODevice::ReadOnly | QIODevice::Unbuffered) || !out.open(stdout, QIODevice::WriteOnly))
        return complain("no streams");
    Peer peer;
    out.write(QtNetconfPrivate::frame(peer.greeting, false));
    out.flush();
    for (;;) {
        const QByteArray bytes = in.read(1);
        if (bytes.isEmpty()) {
            while (host == QLatin1String("stubborn"))
                QThread::msleep(100);
            return failures > 0 ? 1 : 0;
        }
        const QByteArray answer = peer.feed(bytes);
        out.write(answer);
        out.flush();
        if (!peer.requests.isEmpty() && peer.requests.last() == "<die/>")
            return complain("connection reset");
    }
}

void testSsh(const QString &program) {
    const auto prepare = [&program](QNetconfClient *client) {
        client->setSshProgram(program);
        client->setSshArguments({QStringLiteral("-i"), QStringLiteral("key file")});
        client->setUserName(QStringLiteral("me"));
    };
    const auto settled = [](const QNetconfClient &client) {
        return waitFor([&client] { return client.state() != State::Connecting; }, 20000);
    };
    QNetconfClient client;
    prepare(&client);
    client.connectToHost(QStringLiteral("switch"), 2830);
    CHECK(settled(client) && client.state() == State::Connected);
    QNetconfReply *reply = client.get();
    CHECK(finish(reply) && reply->isSuccessful());
    reply = client.rpc("<die/>");
    CHECK(waitFor([&client] { return client.state() == State::Unconnected; }));
    CHECK(client.error() == Error::ConnectionError && client.errorString() == QLatin1String("connection reset"));

    client.setPassword(QStringLiteral("s3cret \"$x"));
    client.connectToHost(QStringLiteral("password"), 2830);
    CHECK(settled(client) && client.state() == State::Connected);
    client.close();
    CHECK(waitFor([&client] { return client.state() == State::Unconnected; }) && client.error() == Error::NoError);
    client.setPassword(QString());

    client.connectToHost(QStringLiteral("refused"), 2830);
    CHECK(settled(client) && client.error() == Error::ConnectionError);
    CHECK(client.errorString() == QLatin1String("Permission denied (publickey)."));

    client.setSshProgram(QStringLiteral("/nonexistent/ssh"));
    client.connectToHost(QStringLiteral("switch"), 2830);
    CHECK(settled(client) && client.error() == Error::ConnectionError);
    CHECK(client.errorString().contains(QLatin1String("/nonexistent/ssh")));

    // A client that goes takes its ssh along, one that does not listen too.
    QElapsedTimer timer;
    timer.start();
    {
        QNetconfClient stubborn;
        prepare(&stubborn);
        stubborn.connectToHost(QStringLiteral("stubborn"), 2830);
        CHECK(settled(stubborn) && stubborn.state() == State::Connected);
        timer.restart();
    }
    CHECK(timer.elapsed() < 3000);
}
#endif

#ifdef NT_TEST_TLS
void testTls() {
    const TestPki pki;
    Identity ca = makeIdentity("Client CA", nullptr, nullptr, -1, 3650, true);
    const Identity user = makeIdentity("operator", nullptr, &ca, -1, 365);
    auto *tls = new QSslServer;
    QSslConfiguration configuration = TestPki::serverConfiguration(pki.server);
    configuration.setPeerVerifyMode(QSslSocket::VerifyPeer);
    configuration.setCaCertificates({ca.certificate});
    tls->setSslConfiguration(configuration);
    Server server(tls);
    const auto connectTo = [&](QNetconfClient *client) {
        client->connectToHostEncrypted(QStringLiteral("127.0.0.1"), server.tcp->serverPort());
        return waitFor([client] { return client->state() != State::Connecting; }) &&
               client->state() == State::Connected;
    };
    QNetconfClient client;
    CHECK(!connectTo(&client)); // an unknown authority
    CHECK(client.error() == Error::ConnectionError && !client.errorString().isEmpty() && !server.socket);

    // A client without a certificate: TLS 1.3 may tell only when the first bytes are read.
    client.setSslConfiguration(pki.clientConfiguration());
    CHECK(!connectTo(&client) && client.error() == Error::ConnectionError);

    configuration = pki.clientConfiguration();
    configuration.setLocalCertificate(user.certificate);
    configuration.setPrivateKey(user.key);
    client.setSslConfiguration(configuration);
    for (const bool version11 : {true, false}) {
        server.peer.greeting = hello(true, version11);
        CHECK(connectTo(&client));
        const auto *socket = qobject_cast<QSslSocket *>(server.socket.data());
        CHECK(socket && socket->peerCertificate() == user.certificate);
        QNetconfReply *reply = client.lock(Datastore::Running);
        CHECK(finish(reply) && reply->isSuccessful());
        client.close();
        CHECK(waitFor([&client] { return client.state() == State::Unconnected; }) && client.error() == Error::NoError);
    }
}
#endif

} // namespace

int main(int argc, char **argv) {
    const QCoreApplication app(argc, argv);
#ifndef QT_NO_PROCESS
    if (argc > 3 && QByteArray(argv[argc - 1]) == "netconf")
        return runAsSsh(QCoreApplication::arguments().mid(1));
#endif
    testFraming();
    testMessages();
    testMessageSignals();
    testOperations(true, true);
    testOperations(true, false);
    testOperations(false, true);
    testAnswers();
    testNotifications();
    testGreetings();
    testSchemaLoader();
#ifndef QT_NO_PROCESS
    testSsh(QCoreApplication::applicationFilePath());
#endif
#ifdef NT_TEST_TLS
    testTls();
#endif
    if (failures > 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::puts("All Nt Netconf tests passed");
    return EXIT_SUCCESS;
}
