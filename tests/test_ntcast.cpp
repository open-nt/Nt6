// MIT License - see LICENSE
//
// ntcast's test card: the colours of the SMPTE bars where each one is, the PNG it is sent as, and the HTTP server
// that hands it to a device, on 127.0.0.1. No network or Cast device is needed.
#include "testcard.h"

#include <QtCore>
#include <QtGui>
#include <QtNetwork>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

void testBars() {
    const QImage card = NtCastTool::smpteBars();
    CHECK(card.size() == QSize(1920, 1080));
    const auto at = [&](double sevenths, int y) { return card.pixelColor(static_cast<int>(sevenths * 1920 / 7.0), y); };
    // The middle of each of the seven bars, then the castellations under them.
    const QColor top[7] = {{192, 192, 192}, {192, 192, 0}, {0, 192, 192}, {0, 192, 0},
                           {192, 0, 192},   {192, 0, 0},   {0, 0, 192}};
    const QColor black(19, 19, 19);
    const QColor middle[7] = {{0, 0, 192}, black, {192, 0, 192}, black, {0, 192, 192}, black, {192, 192, 192}};
    for (int i = 0; i < 7; ++i) {
        CHECK(at(i + 0.5, 300) == top[i]);
        CHECK(at(i + 0.5, 760) == middle[i]);
    }
    CHECK(at(0.6, 1000) == QColor(0, 33, 76));     // -I
    CHECK(at(1.9, 1000) == QColor(255, 255, 255)); // white
    CHECK(at(3.1, 1000) == QColor(50, 0, 106));    // +Q
    CHECK(at(4.4, 1000) == black);
    CHECK(at(5 + 1.0 / 6, 1000) == QColor(9, 9, 9));    // PLUGE: below black,
    CHECK(at(5.5, 1000) == black);                      // black,
    CHECK(at(5 + 5.0 / 6, 1000) == QColor(29, 29, 29)); // and above black
    CHECK(at(6.5, 1000) == black);
    // Where the parts meet: two thirds and three quarters of the height.
    CHECK(at(0.5, 719) == top[0] && at(0.5, 720) == middle[0]);
    CHECK(at(0.5, 809) == middle[0] && at(0.5, 810) == QColor(0, 33, 76));

    const QByteArray png = NtCastTool::png(card);
    CHECK(png.startsWith("\x89PNG"));
    const QImage back = QImage::fromData(png);
    CHECK(back.size() == card.size() && back.pixelColor(100, 300) == top[0] && back.pixelColor(1800, 1000) == black);
}

QByteArray request(quint16 port, const QByteArray &text) {
    QTcpSocket socket;
    socket.connectToHost(QHostAddress(QHostAddress::LocalHost), port);
    if (!socket.waitForConnected(3000))
        return {};
    socket.write(text);
    QByteArray reply;
    QElapsedTimer timer;
    timer.start();
    while (socket.state() == QAbstractSocket::ConnectedState && timer.elapsed() < 3000) {
        socket.waitForReadyRead(50);
        reply += socket.readAll();
    }
    return reply + socket.readAll();
}

void testServer() {
    NtCastTool::FileServer server("the body", "image/png");
    CHECK(server.listen(QHostAddress(QHostAddress::LocalHost)));
    // The requests run on a thread of their own, as a device's would, so the server answers from the event loop.
    QByteArray get, head, post, split;
    QThread *client = QThread::create([&] {
        const quint16 port = server.serverPort();
        get = request(port, "GET /smpte-bars.png HTTP/1.1\r\nHost: x\r\n\r\n");
        head = request(port, "HEAD /smpte-bars.png HTTP/1.1\r\n\r\n");
        post = request(port, "POST / HTTP/1.1\r\nContent-Length: 0\r\n\r\n");
        split = request(port, "GET / HTTP/1.1\r\n");
    });
    client->start();
    QElapsedTimer timer;
    timer.start();
    while (!client->isFinished() && timer.elapsed() < 20000)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    client->wait();
    delete client;
    CHECK(get.startsWith("HTTP/1.1 200 OK\r\n") && get.endsWith("\r\n\r\nthe body"));
    CHECK(get.contains("Content-Type: image/png\r\n") && get.contains("Content-Length: 8\r\n"));
    CHECK(head.startsWith("HTTP/1.1 200 OK\r\n") && head.contains("Content-Length: 8\r\n") &&
          head.endsWith("\r\n\r\n"));
    CHECK(post.startsWith("HTTP/1.1 405"));
    CHECK(split.isEmpty()); // a request that never ends is not answered
    CHECK(server.fetches() == 1);
}

} // namespace

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    testBars();
    testServer();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("all ntcast tests passed\n");
    return 0;
}
