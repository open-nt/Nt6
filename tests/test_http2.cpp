// MIT License - see LICENSE
//
// HTTP/2 in Nt Network: HPACK against the examples of RFC 7541, the connection (frames, flow control, CONTINUATION,
// concurrency limits, resets, GOAWAY, protocol errors) between a client and a server of its own, and
// QNetworkAccessManager over HTTP/2, with prior knowledge and with ALPN over TLS.
#include <QtCore>
#include <QtNetwork>

#include "http2_test_server.h"
#include "qhpack_p.h"
#include "qhttp2connection_p.h"

#ifndef QT_NO_SSL
#include "test_certificates.h"
#endif

#include <cstdio>
#include <memory>

using namespace QtPrivate;

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

// Runs the loop until quit() or the timeout; returns false on timeout.
static bool runLoop(QEventLoop &loop, int timeoutMs = 10000) {
    bool timedOut = false;
    QTimer t;
    t.setSingleShot(true);
    QObject::connect(&t, &QTimer::timeout, [&] {
        timedOut = true;
        loop.quit();
    });
    t.start(timeoutMs);
    loop.exec();
    return !timedOut;
}

// Runs the loop until `done` holds, or the timeout.
static bool waitFor(const std::function<bool()> &done, int timeoutMs = 10000) {
    QElapsedTimer timer;
    timer.start();
    while (!done()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}

static QByteArray hex(const char *text) { return QByteArray::fromHex(QByteArray(text).replace(' ', "")); }

static QByteArray header(const Hpack::HeaderList &headers, const QByteArray &name) {
    return Http2TestServer::value(headers, name);
}

static QByteArray pattern(qsizetype size) {
    QByteArray data(size, Qt::Uninitialized);
    for (qsizetype i = 0; i < size; ++i)
        data[i] = char(quint8((i * 7 + i / 251) & 0xff));
    return data;
}

// --- HPACK -----------------------------------------------------------------------------------------------------------

static void testHuffman() {
    // RFC 7541, C.4.1: "www.example.com".
    QByteArray coded;
    Hpack::huffmanEncode("www.example.com", &coded);
    CHECK(coded == hex("f1e3 c2e5 f23a 6ba0 ab90 f4ff"));
    CHECK(Hpack::huffmanEncodedSize("www.example.com") == 12);
    QByteArray decoded;
    CHECK(Hpack::huffmanDecode(coded, &decoded) && decoded == "www.example.com");
    // Every byte value round trips.
    QByteArray all;
    for (int i = 0; i < 256; ++i)
        all.append(char(i));
    coded.clear();
    decoded.clear();
    Hpack::huffmanEncode(all, &coded);
    CHECK(Hpack::huffmanDecode(coded, &decoded) && decoded == all);
    // Padding longer than seven bits, or not all ones, is an error; so is EOS.
    decoded.clear();
    CHECK(!Hpack::huffmanDecode(hex("f1e3 c2e5 f23a 6ba0 ab90 f4ff ff"), &decoded));
    decoded.clear();
    CHECK(!Hpack::huffmanDecode(hex("fe"), &decoded)); // '0' (00000) is not padding... and 3 more bits of ones
    decoded.clear();
    CHECK(!Hpack::huffmanDecode(hex("ffff ffff"), &decoded)); // EOS
}

static void testHpackDecoder() {
    // RFC 7541, C.2.1: a literal with indexing.
    {
        Hpack::Decoder d;
        Hpack::HeaderList h;
        CHECK(d.decode(hex("400a 6375 7374 6f6d 2d6b 6579 0d63 7573 746f 6d2d 6865 6164 6572"), &h));
        CHECK(h.size() == 1 && h[0].first == "custom-key" && h[0].second == "custom-header");
        CHECK(d.tableSize() == 55 && d.tableEntries() == 1);
    }
    // C.2.2 and C.2.3: without indexing and never indexed; C.2.4: indexed.
    {
        Hpack::Decoder d;
        Hpack::HeaderList h;
        CHECK(d.decode(hex("040c 2f73 616d 706c 652f 7061 7468"), &h));
        CHECK(h.size() == 1 && h[0].first == ":path" && h[0].second == "/sample/path" && d.tableSize() == 0);
        h.clear();
        CHECK(d.decode(hex("1008 7061 7373 776f 7264 0673 6563 7265 74"), &h));
        CHECK(h.size() == 1 && h[0].first == "password" && h[0].second == "secret" && d.tableSize() == 0);
        h.clear();
        CHECK(d.decode(hex("82"), &h) && h.size() == 1 && h[0].first == ":method" && h[0].second == "GET");
    }
    // C.3: three requests without Huffman coding, sharing the dynamic table.
    {
        Hpack::Decoder d;
        Hpack::HeaderList h;
        CHECK(d.decode(hex("8286 8441 0f77 7777 2e65 7861 6d70 6c65 2e63 6f6d"), &h));
        CHECK(h.size() == 4 && h[3].first == ":authority" && h[3].second == "www.example.com");
        CHECK(d.tableSize() == 57);
        h.clear();
        CHECK(d.decode(hex("8286 84be 5808 6e6f 2d63 6163 6865"), &h));
        CHECK(h.size() == 5 && h[3].second == "www.example.com" && h[4].first == "cache-control" &&
              h[4].second == "no-cache");
        CHECK(d.tableSize() == 110);
        h.clear();
        CHECK(d.decode(hex("8287 85bf 400a 6375 7374 6f6d 2d6b 6579 0c63 7573 746f 6d2d 7661 6c75 65"), &h));
        CHECK(h.size() == 5 && h[1].second == "https" && h[2].second == "/index.html" &&
              h[3].second == "www.example.com" && h[4].first == "custom-key" && h[4].second == "custom-value");
        CHECK(d.tableSize() == 164);
    }
    // C.4: the same with Huffman coding.
    {
        Hpack::Decoder d;
        Hpack::HeaderList h;
        CHECK(d.decode(hex("8286 8441 8cf1 e3c2 e5f2 3a6b a0ab 90f4 ff"), &h));
        CHECK(h.size() == 4 && h[3].second == "www.example.com" && d.tableSize() == 57);
        h.clear();
        CHECK(d.decode(hex("8286 84be 5886 a8eb 1064 9cbf"), &h));
        CHECK(h.size() == 5 && h[4].second == "no-cache" && d.tableSize() == 110);
        h.clear();
        CHECK(d.decode(hex("8287 85bf 4088 25a8 49e9 5ba9 7d7f 8925 a849 e95b b8e8 b4bf"), &h));
        CHECK(h.size() == 5 && h[4].first == "custom-key" && h[4].second == "custom-value" && d.tableSize() == 164);
    }
    // C.5: responses with a table of 256 bytes, which evicts entries.
    {
        Hpack::Decoder d(256);
        Hpack::HeaderList h;
        CHECK(d.decode(hex("4803 3330 3258 0770 7269 7661 7465 611d 4d6f 6e2c 2032 3120 4f63 7420 3230 3133 2032 303a "
                           "3133 3a32 3120 474d 546e 1768 7474 7073 3a2f 2f77 7777 2e65 7861 6d70 6c65 2e63 6f6d"),
                       &h));
        CHECK(h.size() == 4 && h[0].first == ":status" && h[0].second == "302" && d.tableSize() == 222);
        h.clear();
        CHECK(d.decode(hex("4803 3330 37c1 c0bf"), &h));
        CHECK(h.size() == 4 && h[0].second == "307" && h[3].first == "location" && d.tableSize() == 222);
    }
    // Errors: an index past the tables, a size update above the limit or after a field, a truncated string.
    {
        Hpack::Decoder d;
        Hpack::HeaderList h;
        CHECK(!d.decode(hex("be"), &h));
        Hpack::Decoder d2(4096);
        CHECK(!d2.decode(hex("3fe2 1f"), &h)); // 4096 + 1 bytes
        Hpack::Decoder d3;
        CHECK(!d3.decode(hex("8220"), &h));
        Hpack::Decoder d4;
        CHECK(!d4.decode(hex("400a 6375 7374"), &h));
        Hpack::Decoder d5;
        CHECK(d5.decode(hex("20"), &h) && d5.tableSize() == 0); // a size update to 0 at the start is fine
        Hpack::Decoder d6;
        h.clear();
        CHECK(!d6.decode(hex("400a 6375 7374 6f6d 2d6b 6579 0d63 7573 746f 6d2d 6865 6164 6572"), &h, 40));
    }
}

static void testHpackEncoder() {
    const Hpack::HeaderList headers = {{":method", "GET"},
                                       {":scheme", "https"},
                                       {":path", "/a/b?c=d"},
                                       {":authority", "www.example.com"},
                                       {"content-type", "application/grpc"},
                                       {"authorization", "Bearer abc"},
                                       {"x-empty", ""},
                                       {"x-binary", QByteArray("\x00\xff\x10", 3)}};
    for (const bool huffman : {true, false}) {
        Hpack::Encoder e;
        e.setHuffman(huffman);
        QByteArray block;
        e.encode(headers, &block);
        Hpack::Decoder d;
        Hpack::HeaderList out;
        CHECK(d.decode(block, &out) && out == headers);
        CHECK(quint8(block[0]) == 0x82); // :method GET from the static table
    }
    // A Huffman-coded block is shorter, and credentials are never indexed (0001xxxx).
    Hpack::Encoder plain;
    plain.setHuffman(false);
    Hpack::Encoder coded;
    QByteArray a, b;
    plain.encode(headers, &a);
    coded.encode(headers, &b);
    CHECK(b.size() < a.size());
    QByteArray auth;
    plain.encode({{"authorization", "x"}}, &auth);
    CHECK(auth == hex("1f08 0178"));
    // A long value needs a multi-byte length.
    const QByteArray big(300, 'v');
    QByteArray longBlock;
    plain.encode({{"x-long", big}}, &longBlock);
    Hpack::Decoder d;
    Hpack::HeaderList out;
    CHECK(d.decode(longBlock, &out) && out.size() == 1 && out[0].second == big);
}

// --- The connection --------------------------------------------------------------------------------------------------

// A client connection to an Http2TestServer, on its own socket.
struct Client {
    QTcpSocket socket;
    Http2Connection *connection = nullptr;
    quint32 closedCode = 0xffffffff;
    QString closedText;

    explicit Client(quint16 port, const QHttp2Configuration &config = QHttp2Configuration()) {
        connection = new Http2Connection(&socket, Http2Connection::Role::Client, config);
        connection->connectionClosed = [this](quint32 code, const QString &text) {
            closedCode = code;
            closedText = text;
        };
        QObject::connect(&socket, &QAbstractSocket::disconnected, connection,
                         [this] { connection->deviceClosed(QString("closed")); });
        QObject::connect(&socket, &QAbstractSocket::connected, connection, [this] { connection->start(); });
        socket.connectToHost(QHostAddress::LocalHost, port);
    }
    ~Client() { delete connection; }
};

// What a client stream received.
struct Received {
    QList<Hpack::HeaderList> headers;
    QByteArray data;
    bool ended = false;
    quint32 error = 0xffffffff;
    QString errorText;
    qint64 written = 0;

    void attach(Http2Stream *s) {
        s->headersReceived = [this](const Hpack::HeaderList &h, bool end) {
            headers.append(h);
            ended = ended || end;
        };
        s->dataReceived = [this](const QByteArray &d, bool end) {
            data.append(d);
            ended = ended || end;
        };
        s->errorOccurred = [this](quint32 code, const QString &text) {
            error = code;
            errorText = text;
        };
        s->dataWritten = [this](qint64 n) { written += n; };
    }
    bool done() const { return ended || error != 0xffffffff; }
};

static Hpack::HeaderList request(const QByteArray &path, const QByteArray &method = "POST") {
    return {{":method", method}, {":scheme", "http"}, {":authority", "localhost"}, {":path", path}};
}

static void testEcho() {
    // The server echoes the request body back in pieces, then sends trailers; bodies larger than every window.
    Http2TestServer server;
    QHttp2Configuration small;
    small.setStreamReceiveWindowSize(65535);
    small.setSessionReceiveWindowSize(65535);
    server.configuration = small;
    QByteArray serverGot;
    server.onHeaders = [&](Http2TestServer::Stream *s, const Hpack::HeaderList &h, bool end, bool first) {
        if (!first)
            return;
        CHECK(header(h, ":path") == "/echo" && header(h, "x-test") == "yes" && !end);
        QPointer<Http2TestServer::Stream> stream(s);
        s->dataReceived = [stream, &serverGot](const QByteArray &d, bool endStream) {
            serverGot.append(d);
            if (!stream)
                return;
            if (serverGot.size() == d.size()) // the first chunk: answer with the headers
                stream->sendHeaders({{":status", "200"}, {"content-type", "application/octet-stream"}}, false);
            stream->sendData(d, false);
            if (endStream)
                stream->sendHeaders({{"x-trailer", "done"}}, true);
        };
    };
    CHECK(server.listen());

    QHttp2Configuration clientConfig;
    clientConfig.setStreamReceiveWindowSize(70000);
    clientConfig.setMaxFrameSize(32768);
    Client client(server.port(), clientConfig);
    CHECK(waitFor([&] { return client.socket.state() == QAbstractSocket::ConnectedState; }));
    Http2Stream *s = client.connection->createStream();
    CHECK(s && s->id() == 0);
    Received r;
    r.attach(s);
    Hpack::HeaderList h = request("/echo");
    h.append(Hpack::HeaderField("x-test", "yes"));
    const QByteArray body = pattern(3 * 1024 * 1024 + 17);
    CHECK(s->sendHeaders(h, false));
    CHECK(s->id() == 1);
    CHECK(s->sendData(body.left(1000), false));
    CHECK(s->sendData(body.mid(1000), true));
    CHECK(!s->sendData("more", false)); // the stream ended on this side
    CHECK(waitFor([&] { return r.done(); }, 30000));
    CHECK(r.error == 0xffffffff);
    CHECK(serverGot == body);
    CHECK(r.data == body);
    CHECK(r.written == body.size());
    CHECK(r.headers.size() == 2 && header(r.headers.value(0), ":status") == "200" &&
          header(r.headers.value(1), "x-trailer") == "done");
    CHECK(client.connection->activeStreamCount() == 0);
    CHECK(client.closedCode == 0xffffffff);
}

static void testLargeHeadersAndConcurrency() {
    // A header block larger than a frame goes out as HEADERS and CONTINUATION; with the server allowing two
    // concurrent streams, the rest wait their turn.
    Http2TestServer server;
    server.configuration.setMaxConcurrentStreams(2);
    int maxOpen = 0;
    int open = 0;
    QList<QPointer<Http2TestServer::Stream>> pending;
    server.onHeaders = [&](Http2TestServer::Stream *s, const Hpack::HeaderList &h, bool end, bool first) {
        CHECK(first && end);
        ++open;
        maxOpen = std::max(maxOpen, open);
        const QByteArray big = header(h, "x-big");
        pending.append(s);
        // Answer later, so that streams overlap.
        QTimer::singleShot(20, s, [s, big, &open] {
            --open;
            s->sendHeaders({{":status", "200"}, {"x-size", QByteArray::number(big.size())}, {"x-echo", big}}, true);
        });
    };
    CHECK(server.listen());
    Client client(server.port());
    CHECK(waitFor([&] { return client.connection->peerMaxConcurrentStreams() == 2; }));
    const QByteArray big(40000, 'b');
    QList<std::shared_ptr<Received>> results;
    for (int i = 0; i < 7; ++i) {
        Http2Stream *s = client.connection->createStream();
        auto r = std::make_shared<Received>();
        r->attach(s);
        results.append(r);
        Hpack::HeaderList h = request("/big", "GET");
        h.append(Hpack::HeaderField("x-big", big));
        CHECK(s->sendHeaders(h, true));
    }
    CHECK(waitFor([&] {
        for (const auto &r : results) {
            if (!r->done())
                return false;
        }
        return true;
    }));
    for (const auto &r : results) {
        CHECK(r->error == 0xffffffff && r->headers.size() == 1);
        CHECK(header(r->headers.value(0), "x-size") == "40000" && header(r->headers.value(0), "x-echo") == big);
    }
    CHECK(maxOpen <= 2);
    CHECK(client.connection->peerMaxConcurrentStreams() == 2);
}

static void testResetAndGoAway() {
    Http2TestServer server;
    QList<QPointer<Http2TestServer::Stream>> streams;
    quint32 serverSawReset = 0;
    server.onHeaders = [&](Http2TestServer::Stream *s, const Hpack::HeaderList &h, bool, bool first) {
        if (!first)
            return;
        streams.append(s);
        s->errorOccurred = [&serverSawReset](quint32 code, const QString &) { serverSawReset = code; };
        if (header(h, ":path") == "/refuse")
            s->reset(Http2::RefusedStream);
    };
    CHECK(server.listen());
    Client client(server.port());

    // The server refuses a stream.
    Http2Stream *a = client.connection->createStream();
    Received ra;
    ra.attach(a);
    a->sendHeaders(request("/refuse", "GET"), true);
    CHECK(waitFor([&] { return ra.done(); }));
    CHECK(ra.error == Http2::RefusedStream);

    // The client cancels a stream: the server hears CANCEL.
    Http2Stream *b = client.connection->createStream();
    QPointer<Http2Stream> bp(b);
    b->sendHeaders(request("/slow"), false);
    CHECK(waitFor([&] { return streams.size() == 2; }));
    b->reset(Http2::Cancel);
    CHECK(waitFor([&] { return serverSawReset == Http2::Cancel; }));
    CHECK(waitFor([&] { return bp.isNull(); })); // deleted later

    // GOAWAY from the server: a stream above its last stream is refused; no new streams can be made.
    Http2Stream *c = client.connection->createStream();
    Received rc;
    rc.attach(c);
    c->sendHeaders(request("/slow"), false);
    CHECK(waitFor([&] { return streams.size() == 3; }));
    Http2Stream *d = client.connection->createStream();
    Received rd;
    rd.attach(d);
    d->sendHeaders(request("/slow"), false);
    CHECK(waitFor([&] { return streams.size() == 4; }));
    // Make the server's GOAWAY name stream c (5) as the last one it processes: it knows of 7 already, so the test
    // sends the frame itself.
    quint32 goAwayCode = 0xffffffff;
    client.connection->goAwayReceived = [&](quint32 code) { goAwayCode = code; };
    QTcpSocket *serverSocket =
        qobject_cast<QTcpSocket *>(server.live.value(0) ? server.live.value(0)->parent() : nullptr);
    CHECK(serverSocket != nullptr);
    if (serverSocket) {
        const QByteArray frame = hex("000008 07 00 00000000 00000005 00000000");
        serverSocket->write(frame);
    }
    CHECK(waitFor([&] { return goAwayCode == 0 && rd.done(); }));
    CHECK(rd.error == Http2::RefusedStream);
    CHECK(!rc.done()); // stream 5 goes on
    CHECK(client.connection->isGoingAway() && client.connection->createStream() == nullptr);
    if (streams.value(2))
        streams.value(2)->sendHeaders({{":status", "204"}}, true);
    CHECK(waitFor([&] { return rc.done(); }));
    CHECK(rc.error == 0xffffffff && header(rc.headers.value(0), ":status") == "204");
}

static void testProtocolErrors() {
    // A server that sends garbage instead of SETTINGS: the client closes the connection with PROTOCOL_ERROR, and
    // its open stream fails.
    QTcpServer raw;
    CHECK(raw.listen(QHostAddress::LocalHost, 0));
    QByteArray rawGot;
    QPointer<QTcpSocket> rawSocket;
    QObject::connect(&raw, &QTcpServer::newConnection, [&] {
        rawSocket = raw.nextPendingConnection();
        QObject::connect(rawSocket.data(), &QIODevice::readyRead, [&] { rawGot += rawSocket->readAll(); });
    });
    {
        Client client(raw.serverPort());
        CHECK(waitFor([&] { return rawSocket && rawGot.size() >= 24; }));
        CHECK(rawGot.startsWith("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"));
        Http2Stream *s = client.connection->createStream();
        Received r;
        r.attach(s);
        s->sendHeaders(request("/", "GET"), true);
        // A PING frame first: not SETTINGS.
        rawSocket->write(hex("000008 06 00 00000000 0102030405060708"));
        CHECK(waitFor([&] { return client.closedCode != 0xffffffff; }));
        CHECK(client.closedCode == Http2::ProtocolError && client.connection->isClosed());
        CHECK(r.error == Http2::ProtocolError);
        // GOAWAY with PROTOCOL_ERROR went to the server.
        CHECK(waitFor([&] { return rawGot.contains(hex("07 00 00000000")); }));
    }
    // A frame larger than the announced maximum; a WINDOW_UPDATE that overflows the window; a server that opens a
    // stream; a bad header block.
    const char *const attacks[] = {
        "004001 00 00 00000001",                  // 16385 bytes of DATA
        "000004 08 00 00000000 7fffffff",         // connection window past 2^31 - 1
        "000001 01 05 00000002 82",               // HEADERS on stream 2, opened by the server
        "000001 01 05 00000001 bf",               // HEADERS with an index past the tables
        "000008 06 00 00000001 0102030405060708", // PING on a stream
        "000003 04 00 00000000 000000",           // SETTINGS of 3 bytes
        "000001 09 04 00000001 82",               // CONTINUATION without HEADERS
    };
    const quint32 expected[] = {Http2::FrameSizeError,   Http2::FlowControlError, Http2::ProtocolError,
                                Http2::CompressionError, Http2::ProtocolError,    Http2::FrameSizeError,
                                Http2::ProtocolError};
    for (size_t i = 0; i < sizeof(attacks) / sizeof(attacks[0]); ++i) {
        rawGot.clear();
        rawSocket = nullptr;
        Client client(raw.serverPort());
        CHECK(waitFor([&] { return rawSocket && rawGot.size() >= 24; }));
        Http2Stream *s = client.connection->createStream();
        s->sendHeaders(request("/", "GET"), false);
        rawSocket->write(hex("000000 04 00 00000000")); // SETTINGS
        rawSocket->write(hex(attacks[i]));
        if (i == 0)
            rawSocket->write(QByteArray(16385, 'x'));
        CHECK(waitFor([&] { return client.closedCode != 0xffffffff; }));
        if (client.closedCode != expected[i])
            std::printf("attack %d: closed with %u (%s)\n", int(i), client.closedCode, qPrintable(client.closedText));
        CHECK(client.closedCode == expected[i]);
    }
}

static void testServerRefusesBadPreface() {
    Http2TestServer server;
    CHECK(server.listen());
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, server.port());
    CHECK(waitFor([&] { return socket.state() == QAbstractSocket::ConnectedState; }));
    QByteArray got;
    QObject::connect(&socket, &QIODevice::readyRead, [&] { got += socket.readAll(); });
    socket.write("GET / HTTP/1.1\r\nHost: x\r\n\r\n");
    // The server answers with its SETTINGS and a GOAWAY with PROTOCOL_ERROR.
    CHECK(waitFor([&] { return got.contains(hex("07 00 00000000 00000000 00000001")); }));
}

static void testPing() {
    QTcpServer raw;
    CHECK(raw.listen(QHostAddress::LocalHost, 0));
    QByteArray rawGot;
    QPointer<QTcpSocket> rawSocket;
    QObject::connect(&raw, &QTcpServer::newConnection, [&] {
        rawSocket = raw.nextPendingConnection();
        QObject::connect(rawSocket.data(), &QIODevice::readyRead, [&] { rawGot += rawSocket->readAll(); });
    });
    Client client(raw.serverPort());
    CHECK(waitFor([&] { return rawSocket && rawGot.size() >= 24; }));
    rawSocket->write(hex("000000 04 00 00000000 000008 06 00 00000000 0102030405060708"));
    // SETTINGS acknowledged and PING answered with the same payload.
    CHECK(waitFor([&] { return rawGot.contains(hex("000008 06 01 00000000 0102030405060708")); }));
    CHECK(rawGot.contains(hex("000000 04 01 00000000")));
}

// --- QNetworkAccessManager over HTTP/2 -------------------------------------------------------------------------------

// Answers GET /hello, POST /upload (with the size of the body), GET /redirect and GET /missing.
static void serveHttp(Http2TestServer &server, QList<Hpack::HeaderList> *requests) {
    server.onHeaders = [requests](Http2TestServer::Stream *s, const Hpack::HeaderList &h, bool end, bool first) {
        if (!first)
            return;
        requests->append(h);
        const QByteArray path = header(h, ":path");
        if (path == "/upload") {
            auto got = std::make_shared<QByteArray>();
            QPointer<Http2TestServer::Stream> stream(s);
            s->dataReceived = [stream, got](const QByteArray &d, bool endStream) {
                got->append(d);
                if (endStream && stream) {
                    stream->sendHeaders({{":status", "201"}}, false);
                    stream->sendData(QByteArray::number(got->size()) + " " +
                                         QCryptographicHash::hash(*got, QCryptographicHash::Sha256).toHex(),
                                     true);
                }
            };
            return;
        }
        CHECK(end);
        if (path == "/hello") {
            s->sendHeaders({{":status", "100"}}, false); // an interim response first
            s->sendHeaders({{":status", "200"},
                            {"content-type", "text/plain"},
                            {"content-length", "13"},
                            {"set-cookie", "a=1"},
                            {"set-cookie", "b=2"}},
                           false);
            s->sendData("Hello, ", false);
            s->sendData("HTTP/2", true);
        } else if (path == "/redirect") {
            s->sendHeaders({{":status", "302"}, {"location", "/hello"}}, true);
        } else if (path == "/big") {
            s->sendHeaders({{":status", "200"}}, false);
            s->sendData(pattern(2 * 1024 * 1024), true);
        } else if (path == "/head") {
            s->sendHeaders({{":status", "200"}, {"content-length", "5"}}, true);
        } else {
            s->sendHeaders({{":status", "404"}}, false);
            s->sendData("nope", true);
        }
    };
}

static QNetworkReply *run(QNetworkReply *reply) {
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    CHECK(runLoop(loop, 30000));
    return reply;
}

static void testNetworkAccessManagerDirect() {
    Http2TestServer server;
    QList<Hpack::HeaderList> requests;
    serveHttp(server, &requests);
    CHECK(server.listen());
    const QString base = QString("http://127.0.0.1:") + QString::number(server.port());
    QNetworkAccessManager manager;

    QNetworkRequest req(QUrl(base + "/hello"));
    req.setAttribute(QNetworkRequest::Http2DirectAttribute, true);
    req.setRawHeader("X-Custom", "Value");
    req.setRawHeader("Connection", "keep-alive"); // not allowed in HTTP/2: dropped
    std::unique_ptr<QNetworkReply> reply(run(manager.get(req)));
    CHECK(reply->error() == QNetworkReply::NoError);
    CHECK(reply->readAll() == "Hello, HTTP/2");
    CHECK(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200);
    CHECK(reply->attribute(QNetworkRequest::Http2WasUsedAttribute).toBool());
    CHECK(reply->rawHeader("Content-Type") == "text/plain");
    CHECK(reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() == 13);
    CHECK(reply->rawHeader("Set-Cookie") == "a=1\nb=2");
    CHECK(requests.size() == 1);
    const Hpack::HeaderList &h = requests.value(0);
    CHECK(header(h, ":method") == "GET" && header(h, ":scheme") == "http" && header(h, ":path") == "/hello");
    CHECK(header(h, ":authority") == "127.0.0.1:" + QByteArray::number(server.port()));
    CHECK(header(h, "x-custom") == "Value" && header(h, "connection").isEmpty() && header(h, "user-agent") == "Nt/6");

    // A POST larger than the windows, with upload progress.
    QNetworkRequest up(QUrl(base + "/upload"));
    up.setAttribute(QNetworkRequest::Http2DirectAttribute, true);
    const QByteArray body = pattern(1024 * 1024 + 3);
    QNetworkReply *postReply = manager.post(up, body);
    qint64 lastSent = 0;
    QObject::connect(postReply, &QNetworkReply::uploadProgress, [&](qint64 sent, qint64) { lastSent = sent; });
    reply.reset(run(postReply));
    CHECK(reply->error() == QNetworkReply::NoError && reply->httpStatusCode() == 201);
    CHECK(reply->readAll() ==
          QByteArray::number(body.size()) + " " + QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex());
    CHECK(lastSent == body.size());
    CHECK(header(requests.last(), "content-length") == QByteArray::number(body.size()));

    // A redirect is followed on a new connection; a 404 is an error with its body; a big download; HEAD.
    QNetworkRequest redirect(QUrl(base + "/redirect"));
    redirect.setAttribute(QNetworkRequest::Http2DirectAttribute, true);
    reply.reset(run(manager.get(redirect)));
    CHECK(reply->error() == QNetworkReply::NoError && reply->readAll() == "Hello, HTTP/2");
    CHECK(reply->url().path() == "/hello");

    QNetworkRequest missing(QUrl(base + "/missing"));
    missing.setAttribute(QNetworkRequest::Http2DirectAttribute, true);
    reply.reset(run(manager.get(missing)));
    CHECK(reply->error() == QNetworkReply::ContentNotFoundError && reply->readAll() == "nope");

    QNetworkRequest big(QUrl(base + "/big"));
    big.setAttribute(QNetworkRequest::Http2DirectAttribute, true);
    QHttp2Configuration config;
    config.setStreamReceiveWindowSize(100000);
    big.setHttp2Configuration(config);
    CHECK(big.http2Configuration() == config);
    reply.reset(run(manager.get(big)));
    CHECK(reply->error() == QNetworkReply::NoError && reply->readAll() == pattern(2 * 1024 * 1024));

    QNetworkRequest head(QUrl(base + "/head"));
    head.setAttribute(QNetworkRequest::Http2DirectAttribute, true);
    reply.reset(run(manager.head(head)));
    CHECK(reply->error() == QNetworkReply::NoError && reply->readAll().isEmpty());

    // Without the attribute the request goes out as HTTP/1.1, which this server does not speak.
    QNetworkRequest plain(QUrl(base + "/hello"));
    reply.reset(run(manager.get(plain)));
    CHECK(reply->error() != QNetworkReply::NoError);
    CHECK(!reply->attribute(QNetworkRequest::Http2WasUsedAttribute).toBool());
}

static void testNetworkAccessManagerAbort() {
    // The server never answers; abort() cancels the stream.
    Http2TestServer server;
    quint32 serverSaw = 0;
    server.onHeaders = [&](Http2TestServer::Stream *s, const Hpack::HeaderList &, bool, bool first) {
        if (first)
            s->errorOccurred = [&serverSaw](quint32 code, const QString &) { serverSaw = code; };
    };
    CHECK(server.listen());
    QNetworkAccessManager manager;
    QNetworkRequest req(QUrl(QString("http://127.0.0.1:") + QString::number(server.port()) + "/wait"));
    req.setAttribute(QNetworkRequest::Http2DirectAttribute, true);
    req.setTransferTimeout(200);
    std::unique_ptr<QNetworkReply> reply(run(manager.get(req)));
    CHECK(reply->error() == QNetworkReply::TimeoutError);
    // The connection was closed under the stream.
    CHECK(waitFor([&] { return serverSaw != 0; }));
}

#ifndef QT_NO_SSL
static void testNetworkAccessManagerAlpn() {
    TestPki pki;
    QSslServer tls;
    QSslConfiguration serverConfig = pki.serverConfiguration();
    serverConfig.setAllowedNextProtocols({"h2", "http/1.1"});
    tls.setSslConfiguration(serverConfig);
    Http2TestServer server(&tls);
    QList<Hpack::HeaderList> requests;
    serveHttp(server, &requests);
    CHECK(server.listen());
    QNetworkAccessManager manager;
    QNetworkRequest req(QUrl(QString("https://localhost:") + QString::number(server.port()) + "/hello"));
    req.setSslConfiguration(pki.clientConfiguration());
    std::unique_ptr<QNetworkReply> reply(run(manager.get(req)));
    CHECK(reply->error() == QNetworkReply::NoError);
    CHECK(reply->readAll() == "Hello, HTTP/2");
    CHECK(reply->attribute(QNetworkRequest::Http2WasUsedAttribute).toBool());
    CHECK(reply->sslConfiguration().nextNegotiatedProtocol() == "h2");
    CHECK(header(requests.value(0), ":scheme") == "https");

    // With HTTP/2 not allowed, only http/1.1 is offered, and this server does not speak it.
    QNetworkRequest no(req);
    no.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    reply.reset(run(manager.get(no)));
    CHECK(!reply->attribute(QNetworkRequest::Http2WasUsedAttribute).toBool());
}
#endif

static void testConfiguration() {
    QHttp2Configuration c;
    CHECK(!c.serverPushEnabled() && c.huffmanCompressionEnabled());
    CHECK(c.maxFrameSize() == 16384 && c.maxConcurrentStreams() == 100);
    CHECK(!c.setMaxFrameSize(100) && !c.setMaxFrameSize(1U << 24) && c.setMaxFrameSize(1U << 20));
    CHECK(!c.setStreamReceiveWindowSize(0) && !c.setSessionReceiveWindowSize(0x80000000U));
    CHECK(c.setStreamReceiveWindowSize(1000) && c.streamReceiveWindowSize() == 1000);
    CHECK(c.setSessionReceiveWindowSize(70000) && c.sessionReceiveWindowSize() == 70000);
    c.setServerPushEnabled(true);
    c.setHuffmanCompressionEnabled(false);
    c.setMaxConcurrentStreams(7);
    QHttp2Configuration d;
    CHECK(c != d);
    d.swap(c);
    CHECK(d.serverPushEnabled() && !d.huffmanCompressionEnabled() && d.maxConcurrentStreams() == 7 &&
          c == QHttp2Configuration());
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testHuffman();
    testHpackDecoder();
    testHpackEncoder();
    testConfiguration();
    testEcho();
    testLargeHeadersAndConcurrency();
    testResetAndGoAway();
    testProtocolErrors();
    testServerRefusesBadPreface();
    testPing();
    testNetworkAccessManagerDirect();
    testNetworkAccessManagerAbort();
#ifndef QT_NO_SSL
    testNetworkAccessManagerAlpn();
#endif
    if (g_failures == 0)
        std::printf("All HTTP/2 tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
