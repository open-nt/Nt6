// MIT License - see LICENSE
//
// What Nt Core and Nt Network do differently on macOS. Run it on a Mac (see CMakeLists.txt); it prints PASS.
#include <QtCore>
#include <QtNetwork>
#include <cstdio>
static int bad = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);                                                           \
            ++bad;                                                                                                     \
        }                                                                                                              \
    } while (0)
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    std::printf("applicationFilePath: %s\n", qPrintable(QCoreApplication::applicationFilePath()));
    CHECK(QCoreApplication::applicationFilePath().endsWith("/nt_macos_core_tests"));
    CHECK(QFileInfo(QCoreApplication::applicationFilePath()).isExecutable());
    CHECK(QSysInfo::productType() == "macos");
    std::printf("prettyProductName: %s\n", qPrintable(QSysInfo::prettyProductName()));
    CHECK(QSysInfo::prettyProductName().startsWith("macOS "));
    CHECK(QOperatingSystemVersion::current().type() == QOperatingSystemVersion::MacOS);
    CHECK(QOperatingSystemVersion::current().majorVersion() >= 11);
    const QString home = QDir::homePath();
    CHECK(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) == home + "/Library/Preferences");
    CHECK(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) == home + "/Library/Caches");
    CHECK(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) ==
          home + "/Library/Application Support");
    CHECK(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) == home + "/Movies");

    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    const QString name = tmp.path() + "/\xc3\xa9 name.txt";
    {
        QFile f(name);
        CHECK(f.open(QIODevice::WriteOnly));
        CHECK(f.write("a\nb\n") == 4);
    }
    CHECK(QFileInfo(name).size() == 4);
    CHECK(QFileInfo(name).lastModified().isValid());
    {
        QSaveFile s(name);
        CHECK(s.open(QIODevice::WriteOnly));
        s.write("replaced");
        CHECK(s.commit());
    }
    {
        QLockFile a(tmp.path() + "/l"), b(tmp.path() + "/l");
        CHECK(a.tryLock(10));
        CHECK(!b.tryLock(10));
        qint64 pid = 0;
        QString host, appName;
        CHECK(b.getLockInfo(&pid, &host, &appName) && pid == QCoreApplication::applicationPid());
        a.unlock();
        CHECK(b.tryLock(10));
    }
    {
        QProcess p;
        p.start("/bin/echo", {"hello"});
        CHECK(p.waitForFinished(5000));
        CHECK(p.readAllStandardOutput() == "hello\n");
        CHECK(p.exitCode() == 0);
    }
    {
        // A timer and a queued call run in the event loop.
        int ticks = 0;
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, [&] { ++ticks; });
        timer.start(10);
        QEventLoop loop;
        QTimer::singleShot(200, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(ticks >= 5);
    }
    CHECK(QRandomGenerator::system()->generate() != QRandomGenerator::system()->generate() ||
          QRandomGenerator::system()->generate() != QRandomGenerator::system()->generate());
    {
        // TCP over the loopback: a server, a client and an answer.
        QTcpServer server;
        CHECK(server.listen(QHostAddress::LocalHost));
        QTcpSocket client;
        client.connectToHost(QHostAddress::LocalHost, server.serverPort());
        CHECK(client.waitForConnected(3000));
        CHECK(server.waitForNewConnection(3000));
        QTcpSocket *peer = server.nextPendingConnection();
        CHECK(peer);
        if (peer) {
            client.write("ping");
            CHECK(client.waitForBytesWritten(3000));
            CHECK(peer->waitForReadyRead(3000));
            CHECK(peer->readAll() == "ping");
            // Writing to a socket whose peer is gone must not kill the program with SIGPIPE.
            peer->close();
            QThread::msleep(50);
            for (int i = 0; i < 4; ++i) {
                client.write(QByteArray(65536, 'x'));
                client.waitForBytesWritten(200);
            }
        }
    }
    {
        // A local socket.
        QLocalServer server;
        const QString socketName = tmp.path() + "/s";
        CHECK(server.listen(socketName));
        QLocalSocket client;
        client.connectToServer(socketName);
        CHECK(client.waitForConnected(3000));
        CHECK(server.waitForNewConnection(3000));
        QLocalSocket *peer = server.nextPendingConnection();
        CHECK(peer);
        if (peer) {
            client.write("local");
            CHECK(client.waitForBytesWritten(3000));
            CHECK(peer->waitForReadyRead(3000));
            CHECK(peer->readAll() == "local");
        }
    }
    {
        bool loopback = false;
        for (const QNetworkInterface &i : QNetworkInterface::allInterfaces())
            if (i.flags() & QNetworkInterface::IsLoopBack)
                loopback = true;
        CHECK(loopback);
    }
    std::printf(bad ? "FAILED %d\n" : "PASS\n", bad);
    return bad ? 1 : 0;
}
