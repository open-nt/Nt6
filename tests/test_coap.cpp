// MIT License - see LICENSE
// Nt CoAP: the wire format and link format, and QCoapClient against a CoAP server written here on 127.0.0.1.

#include "qcoapprotocol_p.h"

#include <QtCoap/QtCoap>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkDatagram>
#include <QtNetwork/QUdpSocket>

#include <cstdio>
#include <cstdlib>
#include <functional>

using namespace QtCoapPrivate;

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

void spin(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QCoreApplication::processEvents();
}

// A CoAP server for the tests: each request goes to `handler`, which answers with reply().
struct Server {
    QUdpSocket socket;
    struct Received {
        QCoapMessage message;
        quint8 code;
        quint16 port;
    };
    QList<Received> received;
    std::function<void(const Received &)> handler;

    Server() {
        socket.bind(QHostAddress(QHostAddress::LocalHost), 0);
        QObject::connect(&socket, &QUdpSocket::readyRead, &socket, [this] {
            while (socket.hasPendingDatagrams()) {
                const QNetworkDatagram d = socket.receiveDatagram();
                Received r;
                CHECK(decode(d.data(), &r.message, &r.code));
                r.port = static_cast<quint16>(d.senderPort());
                received.append(r);
                if (handler)
                    handler(r);
            }
        });
    }
    quint16 port() const { return socket.localPort(); }
    QUrl url(const QString &pathAndQuery) const {
        return QUrl(QStringLiteral("coap://127.0.0.1:%1%2").arg(port()).arg(pathAndQuery));
    }
    void send(const Received &to, QCoapMessage::Type type, quint8 code, const QByteArray &payload,
              const QList<QCoapOption> &options = {}, quint16 messageId = 0, bool withToken = true) {
        QCoapMessage m;
        m.setType(type);
        m.setMessageId(messageId ? messageId : to.message.messageId());
        if (withToken)
            m.setToken(to.message.token());
        for (const QCoapOption &o : options)
            m.addOption(o);
        m.setPayload(payload);
        socket.writeDatagram(encode(m, code), QHostAddress(QHostAddress::LocalHost), to.port);
    }
    // A piggybacked response to a confirmable request, or a non-confirmable response to a non-confirmable one.
    void reply(const Received &to, quint8 code, const QByteArray &payload, const QList<QCoapOption> &options = {}) {
        const bool con = to.message.type() == QCoapMessage::Type::Confirmable;
        send(to, con ? QCoapMessage::Type::Acknowledgment : QCoapMessage::Type::NonConfirmable, code, payload, options,
             con ? to.message.messageId() : static_cast<quint16>(to.message.messageId() + 1000));
    }
    static QStringList path(const QCoapMessage &m) {
        QStringList segments;
        for (const QCoapOption &o : m.options(QCoapOption::UriPath))
            segments.append(o.stringValue());
        return segments;
    }
};

void testWireFormat() {
    QCoapMessage m;
    m.setType(QCoapMessage::Type::Confirmable);
    m.setMessageId(0x1234);
    m.setToken(QByteArray::fromHex("cafe"));
    m.addOption(QCoapOption(QCoapOption::Size1, quint32(70000))); // delta 60 needs an extended byte
    m.addOption(QCoapOption::UriPath, "a");
    m.addOption(QCoapOption::UriPath, QByteArray(300, 'x')); // a length over 268 needs two extended bytes
    m.addOption(QCoapOption::UriHost, "example.org");
    m.setPayload("hello");

    // Options are kept in the order of their numbers, equal numbers in the order they were added.
    CHECK(m.optionAt(0).name() == QCoapOption::UriHost);
    CHECK(m.optionAt(1).opaqueValue() == "a");
    CHECK(m.optionAt(3).name() == QCoapOption::Size1);

    const QByteArray wire = encode(m, CodeGet);
    CHECK(static_cast<quint8>(wire.at(0)) == 0x42); // version 1, confirmable, token length 2
    CHECK(static_cast<quint8>(wire.at(1)) == CodeGet);
    CHECK(wire.mid(2, 2) == QByteArray::fromHex("1234"));

    QCoapMessage back;
    quint8 code = 0;
    CHECK(decode(wire, &back, &code));
    CHECK(code == CodeGet);
    CHECK(back.type() == QCoapMessage::Type::Confirmable);
    CHECK(back.messageId() == 0x1234);
    CHECK(back.token() == QByteArray::fromHex("cafe"));
    CHECK(back.options() == m.options());
    CHECK(back.option(QCoapOption::Size1).uintValue() == 70000);
    CHECK(back.payload() == "hello");

    // The example of RFC 7252 figure 16: a GET for /temperature with token 0x71 and message ID 0x7d34.
    CHECK(decode(QByteArray::fromHex("41017d3471bb74656d7065726174757265"), &back, &code));
    CHECK(back.option(QCoapOption::UriPath).stringValue() == "temperature");

    // Malformed datagrams.
    CHECK(!decode(QByteArray::fromHex("4001"), &back, &code));                 // too short
    CHECK(!decode(QByteArray::fromHex("49010001"), &back, &code));             // token length 9
    CHECK(!decode(QByteArray::fromHex("8001 0001"), &back, &code));            // version 2
    CHECK(!decode(QByteArray::fromHex("40450001ff"), &back, &code));           // a payload marker without payload
    CHECK(!decode(QByteArray::fromHex("40450001f0"), &back, &code));           // delta nibble 15
    CHECK(!decode(QByteArray::fromHex("4045000135ab"), &back, &code));         // an option longer than the datagram
    CHECK(!decode(QByteArray::fromHex("410000017a"), &back, &code));           // an empty message with a token
    CHECK(decode(QByteArray::fromHex("60000001"), &back, &code) && code == 0); // an empty acknowledgment

    // Integer options take as few bytes as they need; zero is empty.
    CHECK(QCoapOption(QCoapOption::Observe, quint32(0)).length() == 0);
    CHECK(QCoapOption(QCoapOption::Observe, quint32(255)).length() == 1);
    CHECK(QCoapOption(QCoapOption::Observe, quint32(256)).opaqueValue() == QByteArray::fromHex("0100"));
    CHECK(QCoapOption(QCoapOption::MaxAge, quint32(0x01020304)).uintValue() == 0x01020304);

    // Block options.
    const QCoapOption block = blockOption(QCoapOption::Block2, 5, true, 2);
    CHECK(block.uintValue() == ((5u << 4) | 0x08 | 2));
    const Block parsed = parseBlock(block);
    CHECK(parsed.number == 5 && parsed.more && parsed.szx == 2 && parsed.size() == 64);
    CHECK(szxForSize(1024) == 6 && szxForSize(16) == 0 && szxForSize(300) == 4);

    // QtCoap helpers.
    CHECK(QtCoap::isError(QtCoap::NotFound) && !QtCoap::isError(QtCoap::Content));
    CHECK(QtCoap::errorForResponseCode(QtCoap::NotFound) == QtCoap::Error::NotFound);
    CHECK(QtCoap::errorForResponseCode(QtCoap::Content) == QtCoap::Error::Ok);
    CHECK(QtCoap::errorForResponseCode(static_cast<QtCoap::ResponseCode>(0x9F)) == QtCoap::Error::Unknown);
}

void testLinkFormat() {
    const QByteArray doc = "</sensors/temp>;rt=\"temperature-c\";if=\"sensor\";obs;ct=\"0 50\";sz=120,"
                           "</sensors/light>;title=\"Light, lux\";rt=light-lux,\n"
                           " <coap://[2001:db8::1]/ext>;ct=41";
    const QList<QCoapResource> resources = parseLinkFormat(doc, QHostAddress(QStringLiteral("10.0.0.7")));
    CHECK(resources.size() == 3);
    if (resources.size() == 3) {
        CHECK(resources[0].path() == "/sensors/temp");
        CHECK(resources[0].resourceType() == "temperature-c");
        CHECK(resources[0].interface() == "sensor");
        CHECK(resources[0].observable());
        CHECK(resources[0].contentFormat() == 0);
        CHECK(resources[0].maximumSize() == 120);
        CHECK(resources[0].host() == QHostAddress(QStringLiteral("10.0.0.7")));
        CHECK(resources[1].title() == "Light, lux"); // a comma inside quotes does not end the link
        CHECK(resources[1].resourceType() == "light-lux");
        CHECK(!resources[1].observable());
        CHECK(resources[1].maximumSize() == -1);
        CHECK(resources[2].path() == "/ext");
        CHECK(resources[2].contentFormat() == 41);
    }
}

void testRequestValues() {
    QCoapRequest request("coap://h/x", QCoapMessage::Type::Confirmable);
    CHECK(request.url() == QUrl("coap://h/x"));
    CHECK(request.type() == QCoapMessage::Type::Confirmable);
    CHECK(request.method() == QtCoap::Method::Invalid);
    CHECK(!request.isObserve());
    request.enableObservation();
    CHECK(request.isObserve());
    request.enableObservation();
    CHECK(request.options(QCoapOption::Observe).size() == 1);
    CHECK(QCoapRequest().type() == QCoapMessage::Type::NonConfirmable);
    QCoapMessage m;
    m.setToken("123456789");
    CHECK(m.tokenLength() == 8);
    m.addOption(QCoapOption::UriQuery, "a=1");
    m.addOption(QCoapOption::UriQuery, "b=2");
    m.removeOption(QCoapOption(QCoapOption::UriQuery, QByteArray("a=1")));
    CHECK(m.optionCount() == 1 && m.option(QCoapOption::UriQuery).opaqueValue() == "b=2");
    m.removeOption(QCoapOption::UriQuery);
    CHECK(m.isOptionsEmpty());
}

void testGet() {
    Server server;
    server.handler = [&](const Server::Received &r) {
        CHECK(r.code == CodeGet);
        CHECK(Server::path(r.message) == QStringList({"sensors", "temp erature"}));
        CHECK(r.message.options(QCoapOption::UriQuery).size() == 2);
        CHECK(!r.message.hasOption(QCoapOption::UriHost)); // an address literal needs no Uri-Host
        CHECK(r.message.tokenLength() == 4);
        server.reply(r, QtCoap::Content, "21.5", {QCoapOption(QCoapOption::ContentFormat, quint32(0))});
    };
    QCoapClient client;
    int clientFinished = 0;
    QObject::connect(&client, &QCoapClient::finished, [&](QCoapReply *) { ++clientFinished; });

    // Confirmable, answered with a piggybacked response.
    QCoapRequest request(server.url("/sensors/temp%20erature?unit=c&precise"), QCoapMessage::Type::Confirmable);
    QCoapReply *reply = client.get(request);
    CHECK(reply);
    int finished = 0;
    QObject::connect(reply, &QCoapReply::finished, [&](QCoapReply *r) {
        CHECK(r == reply);
        ++finished;
    });
    CHECK(waitFor([&] { return finished == 1; }));
    CHECK(reply->isFinished() && !reply->isRunning() && reply->isSuccessful());
    CHECK(reply->responseCode() == QtCoap::Content);
    CHECK(reply->method() == QtCoap::Method::Get);
    CHECK(reply->readAll() == "21.5");
    CHECK(reply->message().option(QCoapOption::ContentFormat).isValid());
    CHECK(server.received.size() == 1 && server.received[0].message.type() == QCoapMessage::Type::Confirmable);
    CHECK(clientFinished == 1);

    // Non-confirmable.
    QCoapReply *non = client.get(server.url("/sensors/temp%20erature?unit=c&precise"));
    CHECK(waitFor([&] { return non->isFinished(); }));
    CHECK(non->isSuccessful() && non->readAll() == "21.5");
    CHECK(server.received.last().message.type() == QCoapMessage::Type::NonConfirmable);

    // A host name gets a Uri-Host option.
    server.handler = [&](const Server::Received &r) {
        CHECK(r.message.option(QCoapOption::UriHost).stringValue() == "localhost");
        server.reply(r, QtCoap::Content, "named");
    };
    QCoapReply *named = client.get(QUrl(QStringLiteral("coap://localhost:%1/x").arg(server.port())));
    CHECK(waitFor([&] { return named->isFinished(); }));
    CHECK(named->isSuccessful() && named->readAll() == "named");

    // Requests the client cannot send.
    CHECK(!client.get(QUrl("http://127.0.0.1/x")));
    CHECK(!client.get(QUrl("coaps://127.0.0.1/x")));
    QCoapClient secure(QtCoap::SecurityMode::PreSharedKey);
    CHECK(!secure.get(server.url("/x")));
}

void testMethodsAndErrors() {
    Server server;
    server.handler = [&](const Server::Received &r) {
        if (r.code == CodePut) {
            CHECK(r.message.payload() == "on");
            server.reply(r, QtCoap::Changed, QByteArray());
        } else if (r.code == CodePost) {
            server.reply(r, QtCoap::Created, QByteArray(), {QCoapOption(QCoapOption::LocationPath, QString("n1"))});
        } else if (r.code == CodeDelete) {
            server.reply(r, QtCoap::Deleted, QByteArray());
        } else {
            server.reply(r, QtCoap::NotFound, "no such thing");
        }
    };
    QCoapClient client;
    QCoapReply *put = client.put(server.url("/light"), "on");
    QCoapReply *post = client.post(QCoapRequest(server.url("/notes"), QCoapMessage::Type::Confirmable), "text");
    QCoapReply *del = client.deleteResource(server.url("/notes/n1"));
    QCoapReply *missing = client.get(server.url("/missing"));
    QtCoap::Error replyError = QtCoap::Error::Ok;
    QtCoap::Error clientError = QtCoap::Error::Ok;
    QObject::connect(missing, &QCoapReply::error, [&](QCoapReply *, QtCoap::Error e) { replyError = e; });
    QObject::connect(&client, &QCoapClient::error, [&](QCoapReply *, QtCoap::Error e) { clientError = e; });
    CHECK(
        waitFor([&] { return put->isFinished() && post->isFinished() && del->isFinished() && missing->isFinished(); }));
    CHECK(put->responseCode() == QtCoap::Changed && put->isSuccessful() && put->method() == QtCoap::Method::Put);
    CHECK(post->responseCode() == QtCoap::Created && post->message().hasOption(QCoapOption::LocationPath));
    CHECK(del->responseCode() == QtCoap::Deleted && del->method() == QtCoap::Method::Delete);
    CHECK(missing->responseCode() == QtCoap::NotFound && !missing->isSuccessful());
    CHECK(missing->errorReceived() == QtCoap::Error::NotFound);
    CHECK(replyError == QtCoap::Error::NotFound && clientError == QtCoap::Error::NotFound);
    CHECK(missing->readAll() == "no such thing");
}

void testReliability() {
    // A separate response: an empty acknowledgment first, then the response as a confirmable message, which the
    // client acknowledges.
    {
        Server server;
        QList<QCoapMessage> acks;
        server.handler = [&](const Server::Received &r) {
            if (r.code == CodeEmpty) {
                acks.append(r.message);
                return;
            }
            server.send(r, QCoapMessage::Type::Acknowledgment, CodeEmpty, QByteArray(), {}, 0, false);
            QTimer::singleShot(50, &server.socket, [&server, r] {
                server.send(r, QCoapMessage::Type::Confirmable, QtCoap::Content, "late", {}, 0x4242);
                // The same response again, as a retransmission: acknowledged, but not delivered twice.
                server.send(r, QCoapMessage::Type::Confirmable, QtCoap::Content, "late", {}, 0x4242);
            });
        };
        QCoapClient client;
        int finished = 0;
        QCoapReply *reply = client.get(QCoapRequest(server.url("/slow"), QCoapMessage::Type::Confirmable));
        QObject::connect(reply, &QCoapReply::finished, [&] { ++finished; });
        CHECK(waitFor([&] { return reply->isFinished() && acks.size() == 2; }));
        CHECK(reply->readAll() == "late");
        CHECK(acks.size() == 2 && acks[0].type() == QCoapMessage::Type::Acknowledgment &&
              acks[0].messageId() == 0x4242);
        spin(50);
        CHECK(finished == 1);
    }
    // Retransmission: the first two copies are lost.
    {
        Server server;
        server.handler = [&](const Server::Received &r) {
            if (server.received.size() >= 3)
                server.reply(r, QtCoap::Content, "third time");
        };
        QCoapClient client;
        client.setAckTimeout(40);
        client.setAckRandomFactor(1.0);
        QCoapReply *reply = client.get(QCoapRequest(server.url("/lossy"), QCoapMessage::Type::Confirmable));
        CHECK(waitFor([&] { return reply->isFinished(); }));
        CHECK(reply->readAll() == "third time");
        CHECK(server.received.size() == 3);
        CHECK(server.received[0].message.messageId() == server.received[2].message.messageId());
    }
    // Time-out: nothing answers.
    {
        Server server;
        QCoapClient client;
        client.setAckTimeout(20);
        client.setMaximumRetransmitCount(2);
        QCoapReply *reply = client.get(QCoapRequest(server.url("/dead"), QCoapMessage::Type::Confirmable));
        QElapsedTimer t;
        t.start();
        CHECK(waitFor([&] { return reply->isFinished(); }));
        CHECK(reply->errorReceived() == QtCoap::Error::TimeOut);
        CHECK(server.received.size() == 3); // the first copy and two retransmissions
        CHECK(t.elapsed() >= 20 + 40 + 80 - 10);
    }
    // A reset rejects the request.
    {
        Server server;
        server.handler = [&](const Server::Received &r) {
            server.send(r, QCoapMessage::Type::Reset, CodeEmpty, QByteArray(), {}, 0, false);
        };
        QCoapClient client;
        QCoapReply *reply = client.get(QCoapRequest(server.url("/x"), QCoapMessage::Type::Confirmable));
        CHECK(waitFor([&] { return reply->isFinished(); }));
        CHECK(reply->errorReceived() == QtCoap::Error::Unknown);
    }
}

void testBlockwise() {
    QByteArray big;
    for (int i = 0; i < 2500; ++i)
        big.append(static_cast<char>('a' + i % 26));

    // Block2: the server sends 512-byte blocks.
    {
        Server server;
        server.handler = [&](const Server::Received &r) {
            quint32 number = 0;
            if (r.message.hasOption(QCoapOption::Block2))
                number = parseBlock(r.message.option(QCoapOption::Block2)).number;
            const QByteArray part = big.mid(static_cast<qsizetype>(number) * 512, 512);
            const bool more = (number + 1) * 512 < static_cast<quint32>(big.size());
            server.reply(r, QtCoap::Content, part, {blockOption(QCoapOption::Block2, number, more, 5)});
        };
        QCoapClient client;
        QCoapReply *reply = client.get(QCoapRequest(server.url("/big"), QCoapMessage::Type::Confirmable));
        CHECK(waitFor([&] { return reply->isFinished(); }));
        CHECK(reply->readAll() == big);
        CHECK(server.received.size() == 5);
        // Each block is fetched with the same path.
        CHECK(Server::path(server.received.last().message) == QStringList({"big"}));
    }
    // Block2 with a smaller block size of the client's own: 64-byte blocks from the start.
    {
        Server server;
        server.handler = [&](const Server::Received &r) {
            const Block asked = parseBlock(r.message.option(QCoapOption::Block2));
            CHECK(asked.szx == 2);
            const QByteArray part = big.mid(static_cast<qsizetype>(asked.number) * 64, 64);
            const bool more = (asked.number + 1) * 64 < 300;
            server.reply(r, QtCoap::Content, part.left(qMax<qsizetype>(0, 300 - asked.number * 64)),
                         {blockOption(QCoapOption::Block2, asked.number, more, 2)});
        };
        QCoapClient client;
        client.setBlockSize(64);
        QCoapReply *reply = client.get(server.url("/big"));
        CHECK(waitFor([&] { return reply->isFinished(); }));
        CHECK(reply->readAll() == big.left(300));
        CHECK(server.received.size() == 5);
    }
    // Block1: the client sends 3000 bytes in 256-byte blocks; the server asks for 128-byte blocks halfway.
    {
        Server server;
        QByteArray assembled;
        server.handler = [&](const Server::Received &r) {
            CHECK(r.code == CodePut);
            const Block block = parseBlock(r.message.option(QCoapOption::Block1));
            if (block.number == 0)
                CHECK(r.message.option(QCoapOption::Size1).uintValue() == 3000);
            CHECK(static_cast<qsizetype>(block.number) * block.size() == assembled.size());
            assembled.append(r.message.payload());
            if (block.more) {
                const int szx = assembled.size() >= 1024 ? 3 : block.szx;
                server.reply(r, QtCoap::Continue, QByteArray(),
                             {blockOption(QCoapOption::Block1, block.number, true, szx)});
            } else {
                server.reply(r, QtCoap::Changed, "stored",
                             {blockOption(QCoapOption::Block1, block.number, false, block.szx)});
            }
        };
        QCoapClient client;
        client.setBlockSize(256);
        QCoapReply *reply =
            client.put(QCoapRequest(server.url("/upload"), QCoapMessage::Type::Confirmable), big + big.left(500));
        CHECK(waitFor([&] { return reply->isFinished(); }));
        CHECK(reply->responseCode() == QtCoap::Changed);
        CHECK(reply->readAll() == "stored");
        CHECK(assembled == big + big.left(500));
        CHECK(server.received.size() == 4 + 16); // 4 x 256 bytes, then 1976 bytes in 128-byte blocks
    }
}

void testObserve() {
    Server server;
    Server::Received registration{};
    QList<QCoapMessage> resets;
    bool cancelled = false;
    server.handler = [&](const Server::Received &r) {
        if (r.code == CodeEmpty) {
            if (r.message.type() == QCoapMessage::Type::Reset)
                resets.append(r.message);
            return;
        }
        const QCoapOption observe = r.message.option(QCoapOption::Observe);
        if (observe.isValid() && observe.uintValue() == 0) {
            registration = r;
            server.reply(r, QtCoap::Content, "20", {QCoapOption(QCoapOption::Observe, quint32(10))});
        } else if (observe.isValid() && observe.uintValue() == 1) {
            CHECK(r.message.token() == registration.message.token());
            cancelled = true;
            server.reply(r, QtCoap::Content, "final");
        }
    };
    QCoapClient client;
    QCoapReply *reply = client.observe(server.url("/temp"));
    QList<QByteArray> notifications;
    int finished = 0;
    QObject::connect(reply, &QCoapReply::notified, [&](QCoapReply *r, const QCoapMessage &m) {
        CHECK(r == reply);
        notifications.append(m.payload());
    });
    QObject::connect(reply, &QCoapReply::finished, [&] { ++finished; });
    CHECK(waitFor([&] { return notifications.size() == 1; }));
    CHECK(reply->isRunning() && !reply->isFinished());
    CHECK(reply->request().isObserve());

    const auto notify = [&](quint32 sequence, const QByteArray &payload, QCoapMessage::Type type, quint16 id) {
        server.send(registration, type, QtCoap::Content, payload, {QCoapOption(QCoapOption::Observe, sequence)}, id);
    };
    notify(11, "21", QCoapMessage::Type::NonConfirmable, 501);
    notify(12, "22", QCoapMessage::Type::Confirmable, 502);
    notify(11, "stale", QCoapMessage::Type::NonConfirmable, 503); // older than 12: dropped
    notify(12, "22", QCoapMessage::Type::Confirmable, 502);       // a duplicate: acknowledged, dropped
    CHECK(waitFor([&] { return notifications.size() == 3; }));
    spin(50);
    CHECK(notifications == QList<QByteArray>({"20", "21", "22"}));
    CHECK(reply->readAll() == "22");
    int acks = 0;
    for (const auto &r : server.received)
        acks += (r.code == CodeEmpty && r.message.type() == QCoapMessage::Type::Acknowledgment &&
                 r.message.messageId() == 502);
    CHECK(acks == 2);

    // A notification in blocks: the rest is fetched with plain GETs.
    QByteArray large(700, 'z');
    server.handler = [&](const Server::Received &r) {
        if (r.code != CodeGet)
            return;
        CHECK(!r.message.hasOption(QCoapOption::Observe));
        const Block block = parseBlock(r.message.option(QCoapOption::Block2));
        server.reply(r, QtCoap::Content, large.mid(block.number * 256, 256),
                     {blockOption(QCoapOption::Block2, block.number, (block.number + 1) * 256 < 700, 4)});
    };
    server.send(registration, QCoapMessage::Type::NonConfirmable, QtCoap::Content, large.left(256),
                {QCoapOption(QCoapOption::Observe, quint32(13)), blockOption(QCoapOption::Block2, 0, true, 4)}, 504);
    CHECK(waitFor([&] { return notifications.size() == 4; }));
    CHECK(notifications.value(3) == large);

    // Cancel.
    server.handler = [&](const Server::Received &r) {
        if (r.code == CodeEmpty) {
            if (r.message.type() == QCoapMessage::Type::Reset)
                resets.append(r.message);
            return;
        }
        const QCoapOption observe = r.message.option(QCoapOption::Observe);
        if (observe.isValid() && observe.uintValue() == 1) {
            CHECK(r.message.token() == registration.message.token());
            cancelled = true;
            server.reply(r, QtCoap::Content, "final");
        }
    };
    client.cancelObserve(reply);
    CHECK(waitFor([&] { return finished == 1; }));
    CHECK(cancelled);
    CHECK(reply->isFinished() && reply->readAll() == "final");

    // A notification after the end is reset.
    notify(14, "23", QCoapMessage::Type::NonConfirmable, 505);
    CHECK(waitFor([&] { return resets.size() == 1; }));
    CHECK(resets.value(0).messageId() == 505);
    CHECK(notifications.size() == 4);

    // cancelObserve(url) and a server that ends the observation with an error.
    server.handler = [&](const Server::Received &r) {
        if (r.code == CodeEmpty)
            return;
        if (r.message.option(QCoapOption::Observe).uintValue() == 0)
            server.reply(r, QtCoap::Content, "a", {QCoapOption(QCoapOption::Observe, quint32(1))});
        else
            server.reply(r, QtCoap::Content, "bye");
    };
    QCoapReply *first = client.observe(server.url("/temp"));
    QCoapReply *second = client.observe(server.url("/temp"));
    CHECK(waitFor([&] { return first->message().payload() == "a" && second->message().payload() == "a"; }));
    client.cancelObserve(server.url("/temp"));
    CHECK(waitFor([&] { return first->isFinished() && second->isFinished(); }));

    QCoapReply *third = client.observe(server.url("/temp"));
    CHECK(waitFor([&] { return third->message().payload() == "a"; }));
    server.send(server.received.last(), QCoapMessage::Type::NonConfirmable, QtCoap::ServiceUnavailable, QByteArray(),
                {}, 600);
    CHECK(waitFor([&] { return third->isFinished(); }));
    CHECK(third->errorReceived() == QtCoap::Error::ServiceUnavailable);
}

void testDiscovery() {
    Server server;
    server.handler = [&](const Server::Received &r) {
        CHECK(Server::path(r.message) == QStringList({".well-known", "core"}));
        CHECK(r.message.option(QCoapOption::UriQuery).stringValue() == "rt=temperature");
        server.reply(r, QtCoap::Content, "</temp>;rt=\"temperature\";obs,</hum>;rt=\"humidity\"",
                     {QCoapOption(QCoapOption::ContentFormat, quint32(40))});
    };
    QCoapClient client;
    QCoapResourceDiscoveryReply *reply =
        client.discover(server.url(QString()), QStringLiteral("/.well-known/core?rt=temperature"));
    QList<QCoapResource> discovered;
    QObject::connect(reply, &QCoapResourceDiscoveryReply::discovered,
                     [&](QCoapResourceDiscoveryReply *, const QList<QCoapResource> &r) { discovered = r; });
    CHECK(waitFor([&] { return reply->isFinished(); }));
    CHECK(discovered.size() == 2);
    CHECK(reply->resources().size() == 2);
    if (reply->resources().size() == 2) {
        CHECK(reply->resources()[0].path() == "/temp" && reply->resources()[0].observable());
        CHECK(reply->resources()[0].host() == QHostAddress(QHostAddress::LocalHost));
        CHECK(reply->resources()[1].resourceType() == "humidity");
    }

    // A multicast discovery collects answers until the response delay is over.
    client.setMaximumServerResponseDelay(100);
    QCoapResourceDiscoveryReply *multicast = client.discover();
    CHECK(multicast);
    CHECK(multicast->request().type() == QCoapMessage::Type::NonConfirmable);
    QElapsedTimer t;
    t.start();
    CHECK(waitFor([&] { return multicast->isFinished(); }));
    CHECK(t.elapsed() >= 90);
    CHECK(multicast->errorReceived() == QtCoap::Error::Ok);
}

void testAbortAndProxy() {
    Server server;
    QList<Server::Received> pending;
    QList<QCoapMessage> resets;
    server.handler = [&](const Server::Received &r) {
        if (r.code == CodeEmpty) {
            resets.append(r.message);
            return;
        }
        pending.append(r);
    };
    QCoapClient client;
    QCoapReply *reply = client.get(server.url("/hang"));
    CHECK(waitFor([&] { return pending.size() == 1; }));
    QCoapToken abortedToken;
    int finished = 0;
    QObject::connect(reply, &QCoapReply::aborted, [&](const QCoapToken &t) { abortedToken = t; });
    QObject::connect(reply, &QCoapReply::finished, [&] { ++finished; });
    reply->abortRequest();
    CHECK(reply->isAborted() && reply->isFinished() && !reply->isSuccessful());
    CHECK(finished == 1 && abortedToken == pending[0].message.token());
    server.reply(pending[0], QtCoap::Content, "too late");
    CHECK(waitFor([&] { return resets.size() == 1; }));

    // Deleting a running reply aborts it.
    QCoapReply *doomed = client.get(server.url("/hang"));
    bool doomedAborted = false;
    QObject::connect(doomed, &QCoapReply::aborted, [&] { doomedAborted = true; });
    CHECK(waitFor([&] { return pending.size() == 2; }));
    delete doomed;
    CHECK(doomedAborted);

    // Through a proxy: the request goes to the proxy, with the target in a Proxy-Uri option.
    server.handler = [&](const Server::Received &r) {
        CHECK(r.message.option(QCoapOption::ProxyUri).stringValue() == "coap://sensor.example:5683/temp");
        CHECK(!r.message.hasOption(QCoapOption::UriPath));
        server.reply(r, QtCoap::Content, "via proxy");
    };
    QCoapRequest proxied(QUrl("coap://sensor.example/temp"), QCoapMessage::Type::Confirmable, server.url(QString()));
    QCoapReply *viaProxy = client.get(proxied);
    CHECK(waitFor([&] { return viaProxy->isFinished(); }));
    CHECK(viaProxy->readAll() == "via proxy");
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testWireFormat();
    testLinkFormat();
    testRequestValues();
    testGet();
    testMethodsAndErrors();
    testReliability();
    testBlockwise();
    testObserve();
    testDiscovery();
    testAbortAndProxy();
    if (failures) {
        std::fprintf(stderr, "%d Nt CoAP checks failed\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("All Nt CoAP tests passed\n");
    return EXIT_SUCCESS;
}
