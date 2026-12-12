// MIT License - see LICENSE
//
// What Nt Core does differently on Windows. Run it on Windows, or under Wine (see CMakeLists.txt); it prints PASS.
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
    {
        // QFileSystemWatcher polls on Windows: a changed file and a new file in a folder are noticed.
        const QString watched = tmp.path() + "/watched.txt";
        QFile(watched).open(QIODevice::WriteOnly);
        QFileSystemWatcher watcher;
        CHECK(watcher.addPath(watched) && watcher.addPath(tmp.path()));
        int fileSignals = 0, dirSignals = 0;
        QObject::connect(&watcher, &QFileSystemWatcher::fileChanged, [&] { ++fileSignals; });
        QObject::connect(&watcher, &QFileSystemWatcher::directoryChanged, [&] { ++dirSignals; });
        QThread::msleep(50);
        {
            QFile f(watched);
            CHECK(f.open(QIODevice::WriteOnly));
            f.write("changed");
        }
        QFile(tmp.path() + "/new.txt").open(QIODevice::WriteOnly);
        QEventLoop loop;
        QTimer::singleShot(1000, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(fileSignals >= 1);
        CHECK(dirSignals >= 1);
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
    std::printf("temp=%s home=%s data=%s root=%s\nos=%s %s kernel=%s\n", qPrintable(QDir::tempPath()),
                qPrintable(QDir::homePath()),
                qPrintable(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)),
                qPrintable(QDir::rootPath()), qPrintable(QSysInfo::prettyProductName()),
                qPrintable(QSysInfo::productVersion()), qPrintable(QSysInfo::kernelVersion()));
    std::printf("%s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
