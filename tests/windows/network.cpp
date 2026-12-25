// MIT License - see LICENSE
//
// Nt Network on Windows: TCP, UDP, local sockets, names and interfaces, all on this machine. Run it on Windows, or
// under Wine (see CMakeLists.txt); it prints PASS.
#include <QtCore>
#include <QtNetwork>
#include <QtWebSockets>
#include <cstdio>
static int bad = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);                                                           \
            ++bad;                                                                                                     \
        }                                                                                                              \
    } while (0)

// Runs the event loop until `done` says so, or for `ms` at most.
template <typename Done> static bool waitFor(Done done, int ms = 5000) {
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
    return done();
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    {
        // addresses
        QHostAddress a("192.168.1.20");
        CHECK(a.protocol() == QAbstractSocket::IPv4Protocol && a.toString() == "192.168.1.20");
        CHECK(a.toIPv4Address() == 0xc0a80114u);
        QHostAddress six("fe80::1");
        CHECK(six.protocol() == QAbstractSocket::IPv6Protocol && six.toString() == "fe80::1");
        CHECK(QHostAddress(QHostAddress::LocalHost).isLoopback() && QHostAddress("::1").isLoopback());
        CHECK(QHostAddress("not an address").isNull());
    }
    {
        // TCP with readySignals: connect, echo both ways, disconnect
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost, 0));
        CHECK(server.serverPort() != 0);
        QTcpSocket *accepted = nullptr;
        QByteArray atServer, atClient;
        QObject::connect(&server, &QTcpServer::newConnection, [&] {
            accepted = server.nextPendingConnection();
            QObject::connect(accepted, &QTcpSocket::readyRead, [&] {
                const QByteArray got = accepted->readAll();
                atServer += got;
                accepted->write(got.toUpper());
            });
        });
        QTcpSocket client;
        bool connected = false, disconnected = false;
        QObject::connect(&client, &QTcpSocket::connected, [&] {
            connected = true;
            client.write("hello nt\n");
        });
        QObject::connect(&client, &QTcpSocket::readyRead, [&] { atClient += client.readAll(); });
        QObject::connect(&client, &QTcpSocket::disconnected, [&] { disconnected = true; });
        client.connectToHost(QHostAddress::LocalHost, server.serverPort());
        CHECK(waitFor([&] { return atClient.size() == 9; }));
        std::printf("tcp: connected=%d server got '%s' client got '%s'\n", connected, atServer.trimmed().constData(),
                    atClient.trimmed().constData());
        CHECK(connected && atServer == "hello nt\n" && atClient == "HELLO NT\n");
        CHECK(client.state() == QAbstractSocket::ConnectedState);
        CHECK(client.peerPort() == server.serverPort() && client.peerAddress().isLoopback());
        // more than one buffer of the system, so that writing has to wait for the socket
        const QByteArray large(4 * 1024 * 1024, 'x');
        atClient.clear();
        atServer.clear();
        client.write(large);
        CHECK(waitFor([&] { return atClient.size() == large.size(); }, 20000));
        CHECK(atServer.size() == large.size());
        // the server closes: the client is told
        if (accepted)
            accepted->disconnectFromHost();
        CHECK(waitFor([&] { return disconnected; }));
        CHECK(client.state() == QAbstractSocket::UnconnectedState);
    }
    {
        // TCP with the waiting functions
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost, 0));
        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, server.serverPort());
        CHECK(client.waitForConnected(5000));
        CHECK(server.waitForNewConnection(5000));
        QTcpSocket *peer = server.nextPendingConnection();
        CHECK(peer);
        if (peer) {
            client.write("ping");
            CHECK(client.waitForBytesWritten(5000));
            CHECK(peer->waitForReadyRead(5000));
            CHECK(peer->readAll() == "ping");
            peer->write("pong");
            peer->waitForBytesWritten(5000);
            CHECK(client.waitForReadyRead(5000));
            CHECK(client.readAll() == "pong");
        }
    }
    {
        // nothing listens: the connection is refused
        quint16 freePort = 0;
        {
            QTcpServer probe;
            CHECK(probe.listen(QHostAddress::LocalHost, 0));
            freePort = probe.serverPort();
        }
        QTcpSocket client;
        bool failed = false;
        QObject::connect(&client, &QTcpSocket::errorOccurred, [&](QAbstractSocket::SocketError) { failed = true; });
        client.connectToHost(QHostAddress::LocalHost, freePort);
        CHECK(waitFor([&] { return failed; }, 10000));
        std::printf("refused: error %d '%s'\n", static_cast<int>(client.error()), qPrintable(client.errorString()));
        CHECK(client.error() == QAbstractSocket::ConnectionRefusedError);
        CHECK(client.state() == QAbstractSocket::UnconnectedState);
    }
    {
        // a name
        QTcpServer server;
        CHECK(server.listen(QHostAddress::Any, 0));
        QTcpSocket client;
        client.connectToHost("localhost", server.serverPort());
        CHECK(client.waitForConnected(5000));
        const QHostInfo info = QHostInfo::fromName("localhost");
        CHECK(info.error() == QHostInfo::NoError && !info.addresses().isEmpty());
        bool loopback = false;
        for (const QHostAddress &address : info.addresses())
            loopback = loopback || address.isLoopback();
        CHECK(loopback);
        CHECK(QHostInfo::fromName("no-such-host.invalid").error() == QHostInfo::HostNotFound);
        CHECK(!QHostInfo::localHostName().isEmpty());
        std::printf("host: %s\n", qPrintable(QHostInfo::localHostName()));
    }
    {
        // UDP
        QUdpSocket receiver, sender;
        CHECK(receiver.bind(QHostAddress::LocalHost, 0));
        CHECK(receiver.localPort() != 0);
        CHECK(!receiver.hasPendingDatagrams() && receiver.pendingDatagramSize() == -1);
        int readySignals = 0;
        QObject::connect(&receiver, &QUdpSocket::readyRead, [&] { ++readySignals; });
        CHECK(sender.writeDatagram(QByteArray("first datagram"), QHostAddress::LocalHost, receiver.localPort()) == 14);
        CHECK(sender.writeDatagram(QByteArray("second"), QHostAddress::LocalHost, receiver.localPort()) == 6);
        CHECK(sender.writeDatagram(QByteArray(), QHostAddress::LocalHost, receiver.localPort()) == 0);
        CHECK(waitFor([&] { return readySignals > 0; }));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
        CHECK(receiver.hasPendingDatagrams());
        CHECK(receiver.pendingDatagramSize() == 14);
        char buffer[64];
        QHostAddress from;
        quint16 fromPort = 0;
        CHECK(receiver.readDatagram(buffer, sizeof buffer, &from, &fromPort) == 14);
        CHECK(QByteArray(buffer, 14) == "first datagram" && from.isLoopback() && fromPort == sender.localPort());
        CHECK(receiver.pendingDatagramSize() == 6);
        // a buffer that is too short takes the start of the datagram
        CHECK(receiver.readDatagram(buffer, 3) == 3 && QByteArray(buffer, 3) == "sec");
        CHECK(receiver.pendingDatagramSize() == 0); // the empty one
        CHECK(receiver.readDatagram(buffer, sizeof buffer) == 0);
        CHECK(!receiver.hasPendingDatagrams());
    }
    {
        // the interfaces of the machine
        const QList<QNetworkInterface> all = QNetworkInterface::allInterfaces();
        CHECK(!all.isEmpty());
        bool loopback = false;
        for (const QNetworkInterface &i : all) {
            std::printf("interface %d %s type %d flags %x mtu %d mac %s:", i.index(), qPrintable(i.name()),
                        static_cast<int>(i.type()), static_cast<unsigned>(i.flags().toInt()),
                        i.maximumTransmissionUnit(), qPrintable(i.hardwareAddress()));
            for (const QNetworkAddressEntry &e : i.addressEntries())
                std::printf(" %s/%d", qPrintable(e.ip().toString()), e.prefixLength());
            std::printf("\n");
            if (i.flags().testFlag(QNetworkInterface::IsLoopBack)) {
                loopback = true;
                CHECK(i.type() == QNetworkInterface::Loopback);
                CHECK(QNetworkInterface::interfaceFromIndex(i.index()).name() == i.name());
                CHECK(QNetworkInterface::interfaceIndexFromName(i.name()) == i.index());
                CHECK(QNetworkInterface::interfaceNameFromIndex(i.index()) == i.name());
            }
        }
        CHECK(loopback);
        bool local = false;
        for (const QHostAddress &address : QNetworkInterface::allAddresses())
            local = local || address == QHostAddress(QHostAddress::LocalHost);
        CHECK(local);
    }
#ifndef QT_NO_LOCALSOCKET
    {
        // a local socket: a socket of the AF_UNIX family, at a path in the temporary directory
        const QString name = QString("nt-windows-test-%1").arg(QCoreApplication::applicationPid());
        QLocalServer::removeServer(name);
        QLocalServer server;
        CHECK(server.listen(name));
        std::printf("local server: %s\n", qPrintable(server.fullServerName()));
        QLocalSocket *accepted = nullptr;
        QObject::connect(&server, &QLocalServer::newConnection, [&] {
            accepted = server.nextPendingConnection();
            QObject::connect(accepted, &QLocalSocket::readyRead,
                             [&] { accepted->write(accepted->readAll().toUpper()); });
        });
        QLocalSocket client;
        QByteArray reply;
        QObject::connect(&client, &QLocalSocket::readyRead, [&] { reply += client.readAll(); });
        client.connectToServer(name);
        CHECK(client.waitForConnected(5000));
        client.write("local\n");
        CHECK(waitFor([&] { return reply.size() == 6; }));
        CHECK(reply == "LOCAL\n");
        bool gone = false;
        QObject::connect(&client, &QLocalSocket::disconnected, [&] { gone = true; });
        if (accepted)
            accepted->disconnectFromServer();
        CHECK(waitFor([&] { return gone; }));
        server.close();
        CHECK(!QFileInfo::exists(server.fullServerName()) || QLocalServer::removeServer(name));
        // no server: the name is not found
        QLocalSocket nobody;
        nobody.connectToServer(name + "-absent");
        CHECK(!nobody.waitForConnected(1000));
        CHECK(nobody.error() == QLocalSocket::ServerNotFoundError);
    }
#endif
    {
        // a WebSocket, which is Nt WebSockets on the TCP sockets above
        QWebSocketServer server("nt test", QWebSocketServer::NonSecureMode);
        CHECK(server.listen(QHostAddress::LocalHost, 0));
        QWebSocket *accepted = nullptr;
        QObject::connect(&server, &QWebSocketServer::newConnection, [&] {
            accepted = server.nextPendingConnection();
            QObject::connect(accepted, &QWebSocket::textMessageReceived,
                             [&](const QString &message) { accepted->sendTextMessage(message.toUpper()); });
        });
        QWebSocket client;
        QString reply;
        QObject::connect(&client, &QWebSocket::connected, [&] { client.sendTextMessage("web socket"); });
        QObject::connect(&client, &QWebSocket::textMessageReceived, [&](const QString &message) { reply = message; });
        client.open(QUrl(QString("ws://127.0.0.1:%1/").arg(server.serverPort())));
        CHECK(waitFor([&] { return !reply.isEmpty(); }));
        std::printf("websocket: '%s'\n", qPrintable(reply));
        CHECK(reply == "WEB SOCKET");
        client.close();
        delete accepted;
    }
    std::printf("%s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
