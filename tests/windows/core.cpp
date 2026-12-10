// MIT License - see LICENSE
//
// What Nt Core does differently on Windows. Run it on Windows, or under Wine (see CMakeLists.txt); it prints PASS.
#include <winsock2.h>

#include <QtCore>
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
    QTemporaryDir tmp;
    CHECK(tmp.isValid());
    const QString name = tmp.path() + "/\xc3\xa9\xe2\x82\xac name.txt";
    {
        QFile f(name);
        CHECK(f.open(QIODevice::WriteOnly));
        CHECK(f.write("a\nb\n") == 4);
    }
    CHECK(QFileInfo(name).size() == 4); // binary, not text mode
    CHECK(QFileInfo(name).isAbsolute());
    CHECK(QFileInfo(name).canonicalFilePath().endsWith("name.txt"));
    CHECK(QDir(tmp.path()).entryList(QDir::Files).size() == 1);
    {
        QFile f(name);
        CHECK(f.open(QIODevice::ReadOnly));
        uchar *m = f.map(0, 4);
        CHECK(m && m[2] == 'b');
        CHECK(f.unmap(m));
    }
    {
        QSaveFile s(name);
        CHECK(s.open(QIODevice::WriteOnly));
        s.write("replaced");
        CHECK(s.commit());
    }
    {
        QFile f(name);
        CHECK(f.open(QIODevice::ReadOnly));
        CHECK(f.readAll() == "replaced");
    }
    CHECK(QDir().mkpath(tmp.path() + "/x/y/z"));
    CHECK(QFileInfo(tmp.path() + "/x/y/z").isDir());
    CHECK(QDir(tmp.path() + "/x").removeRecursively());
    CHECK(QDir::cleanPath("C:\\a\\.\\b\\..\\c") == "C:/a/c");
    CHECK(QDir::cleanPath("C:/..") == "C:/");
    CHECK(QDir::cleanPath("//server/share/./x") == "//server/share/x");
    CHECK(QDir::isAbsolutePath("d:/x"));
    CHECK(!QDir::isAbsolutePath("x/y"));
    {
        QLockFile a(tmp.path() + "/l"), b(tmp.path() + "/l");
        CHECK(a.tryLock(10));
        CHECK(!b.tryLock(10));
        a.unlock();
        CHECK(b.tryLock(10));
    }
    CHECK(!QCoreApplication::applicationFilePath().isEmpty());
    CHECK(QFileInfo::exists(QCoreApplication::applicationFilePath()));
    CHECK(QDateTime(QDate(2026, 6, 1), QTime(12, 0)).toUTC().isValid());
    CHECK(QRandomGenerator::system()->generate() != QRandomGenerator::system()->generate());
    int ticks = 0;
    bool posted = false;
    QElapsedTimer clock;
    clock.start();
    QTimer t;
    QObject::connect(&t, &QTimer::timeout, [&] {
        if (++ticks == 3)
            app.quit();
    });
    t.start(20);
    QThread *worker = QThread::create([&] {
        QThread::msleep(5);
        QMetaObject::invokeMethod(&app, [&] { posted = true; }, Qt::QueuedConnection);
    });
    worker->start();
    QTimer::singleShot(5000, &app, [] { QCoreApplication::exit(2); });
    CHECK(app.exec() == 0);
    CHECK(ticks == 3);
    CHECK(posted);
    CHECK(clock.elapsed() >= 55 && clock.elapsed() < 2000);
    CHECK(worker->wait(2000));
    delete worker;
    {
        // a socket notifier tells when a socket of Winsock can be read, and when it can be written
        WSADATA wsa;
        CHECK(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
        const SOCKET receiver = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        const SOCKET sender = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        CHECK(bind(receiver, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0);
        int length = sizeof address;
        CHECK(getsockname(receiver, reinterpret_cast<sockaddr *>(&address), &length) == 0);
        int reads = 0, writes = 0;
        QByteArray got;
        QSocketNotifier readable(static_cast<qintptr>(receiver), QSocketNotifier::Read);
        QEventLoop loop;
        QObject::connect(&readable, &QSocketNotifier::activated, [&] {
            char buffer[64];
            const int n = recv(receiver, buffer, sizeof buffer, 0);
            if (n > 0)
                got.append(buffer, n);
            if (++reads == 2)
                loop.quit();
        });
        QSocketNotifier writable(static_cast<qintptr>(sender), QSocketNotifier::Write);
        QObject::connect(&writable, &QSocketNotifier::activated, [&] {
            ++writes;
            writable.setEnabled(false);
        });
        QTimer::singleShot(50, [&] {
            sendto(sender, "one", 3, 0, reinterpret_cast<sockaddr *>(&address), sizeof address);
        });
        QTimer::singleShot(150, [&] {
            sendto(sender, "two", 3, 0, reinterpret_cast<sockaddr *>(&address), sizeof address);
        });
        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        loop.exec();
        std::printf("socket notifier: %d reads '%s', %d writes\n", reads, got.constData(), writes);
        CHECK(reads == 2 && got == "onetwo");
        CHECK(writes == 1);
        // a notifier that is not read stays ready: the loop comes back to it
        readable.setEnabled(false);
        int pending = 0;
        QSocketNotifier level(static_cast<qintptr>(receiver), QSocketNotifier::Read);
        QObject::connect(&level, &QSocketNotifier::activated, [&] {
            if (++pending == 3) {
                char buffer[64];
                recv(receiver, buffer, sizeof buffer, 0);
                loop.quit();
            }
        });
        sendto(sender, "three", 5, 0, reinterpret_cast<sockaddr *>(&address), sizeof address);
        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(pending == 3);
        level.setEnabled(false);
        closesocket(receiver);
        closesocket(sender);
    }
    {
        // the folders of the user are those of Windows
        const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
        std::printf("documents=%s downloads=%s desktop=%s\n", qPrintable(documents), qPrintable(downloads),
                    qPrintable(desktop));
        CHECK(QDir::isAbsolutePath(documents) && QFileInfo(documents).isDir());
        CHECK(QDir::isAbsolutePath(downloads) && QFileInfo(downloads).isDir());
        CHECK(QDir::isAbsolutePath(desktop) && !desktop.contains(QChar(u'\\')));
    }
    {
        // the trash is the Recycle Bin
        const QString doomed = tmp.path() + "/doomed.txt";
        {
            QFile f(doomed);
            CHECK(f.open(QIODevice::WriteOnly) && f.write("x") == 1);
        }
        CHECK(QFile::moveToTrash(doomed));
        CHECK(!QFileInfo::exists(doomed));
        CHECK(!QFile::moveToTrash(tmp.path() + "/never-there.txt"));
    }
    {
        // libraries load, and their functions are found
        QLibrary kernel("kernel32");
        CHECK(kernel.load());
        CHECK(QLibrary::isLibrary("kernel32.DLL") && !QLibrary::isLibrary("kernel32.txt"));
        using Tick = unsigned long (__stdcall *)();
        const auto tick = reinterpret_cast<Tick>(kernel.resolve("GetTickCount"));
        CHECK(tick && tick() > 0);
        CHECK(!kernel.resolve("NtHasNoSuchFunction") && !kernel.errorString().isEmpty());
        QLibrary missing("nt-has-no-such-library");
        CHECK(!missing.load() && !missing.errorString().isEmpty());
        std::printf("library error: %s\n", qPrintable(missing.errorString()));
    }
    std::printf("temp=%s home=%s data=%s root=%s\nos=%s %s kernel=%s\n", qPrintable(QDir::tempPath()),
                qPrintable(QDir::homePath()),
                qPrintable(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)),
                qPrintable(QDir::rootPath()), qPrintable(QSysInfo::prettyProductName()),
                qPrintable(QSysInfo::productVersion()), qPrintable(QSysInfo::kernelVersion()));
    std::printf("%s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
