// MIT License - see LICENSE
//
// What Nt Core does differently on Windows. Run it on Windows, or under Wine (see CMakeLists.txt); it prints PASS.
#include <winsock2.h>
#include <windows.h>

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
        QTimer::singleShot(
            50, [&] { sendto(sender, "one", 3, 0, reinterpret_cast<sockaddr *>(&address), sizeof address); });
        QTimer::singleShot(
            150, [&] { sendto(sender, "two", 3, 0, reinterpret_cast<sockaddr *>(&address), sizeof address); });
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
        using Tick = unsigned long(__stdcall *)();
        const auto tick = reinterpret_cast<Tick>(kernel.resolve("GetTickCount"));
        CHECK(tick && tick() > 0);
        CHECK(!kernel.resolve("NtHasNoSuchFunction") && !kernel.errorString().isEmpty());
        QLibrary missing("nt-has-no-such-library");
        CHECK(!missing.load() && !missing.errorString().isEmpty());
        std::printf("library error: %s\n", qPrintable(missing.errorString()));
    }
    {
        // the system locale is the user's locale of Windows, with the formats of the regional settings
        auto wide = [](const wchar_t *w) { return QString::fromUtf16(reinterpret_cast<const char16_t *>(w)); };
        auto info = [&](LCTYPE type) {
            wchar_t buffer[128] = {};
            GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, type, buffer, 128);
            return wide(buffer);
        };
        wchar_t buffer[128] = {};
        GetUserDefaultLocaleName(buffer, 128);
        const QString windowsName = wide(buffer).replace(QChar(u'-'), QChar(u'_'));
        const QLocale sys = QLocale::system();
        std::printf("locale: name=%s windows=%s bcp47=%s ui=%s\n", qPrintable(sys.name()), qPrintable(windowsName),
                    qPrintable(sys.bcp47Name()), qPrintable(sys.uiLanguages().join(QChar(u','))));
        CHECK(sys.name() != "C");
        CHECK(sys.name() == windowsName);
        CHECK(sys == QLocale::system() && QLocale() == sys);
        CHECK(!sys.uiLanguages().isEmpty() && sys.uiLanguages().first() != "C");
        std::printf("locale: decimal='%s' group='%s' number=%s currency=%s first day=%d metric=%d\n",
                    qPrintable(sys.decimalPoint()), qPrintable(sys.groupSeparator()),
                    qPrintable(sys.toString(1234567.25, 'f', 2)), qPrintable(sys.toCurrencyString(1234.5)),
                    int(sys.firstDayOfWeek()), int(sys.measurementSystem() == QLocale::MetricSystem));
        CHECK(sys.decimalPoint() == info(LOCALE_SDECIMAL));
        CHECK(sys.groupSeparator() == info(LOCALE_STHOUSAND));
        CHECK(sys.currencySymbol() == info(LOCALE_SCURRENCY));
        CHECK(sys.amText() == info(LOCALE_S1159) && sys.pmText() == info(LOCALE_S2359));
        DWORD firstDay = 0;
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER,
                        reinterpret_cast<wchar_t *>(&firstDay), sizeof(firstDay) / sizeof(wchar_t));
        CHECK(int(sys.firstDayOfWeek()) == int(firstDay) + 1);

        // dates and times come out as Windows itself writes them
        SYSTEMTIME st = {};
        st.wYear = 2026, st.wMonth = 3, st.wDay = 7, st.wDayOfWeek = 6, st.wHour = 15, st.wMinute = 4, st.wSecond = 9;
        const QDate date(2026, 3, 7);
        const QTime time(15, 4, 9);
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, buffer, 128, nullptr);
        std::printf("locale: short date %s (%s) windows %s\n", qPrintable(sys.toString(date, QLocale::ShortFormat)),
                    qPrintable(sys.dateFormat(QLocale::ShortFormat)), qPrintable(wide(buffer)));
        CHECK(sys.toString(date, QLocale::ShortFormat) == wide(buffer));
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &st, nullptr, buffer, 128, nullptr);
        std::printf("locale: long date %s (%s) windows %s\n", qPrintable(sys.toString(date, QLocale::LongFormat)),
                    qPrintable(sys.dateFormat(QLocale::LongFormat)), qPrintable(wide(buffer)));
        CHECK(sys.toString(date, QLocale::LongFormat) == wide(buffer));
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, buffer, 128);
        std::printf("locale: short time %s (%s) windows %s\n", qPrintable(sys.toString(time, QLocale::ShortFormat)),
                    qPrintable(sys.timeFormat(QLocale::ShortFormat)), qPrintable(wide(buffer)));
        CHECK(sys.toString(time, QLocale::ShortFormat) == wide(buffer));
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, nullptr, buffer, 128);
        std::printf("locale: long time %s (%s) windows %s\n", qPrintable(sys.toString(time, QLocale::LongFormat)),
                    qPrintable(sys.timeFormat(QLocale::LongFormat)), qPrintable(wide(buffer)));
        CHECK(sys.toString(time, QLocale::LongFormat) == wide(buffer));
        // what was written is read back
        CHECK(sys.toDate(sys.toString(date, QLocale::ShortFormat), QLocale::ShortFormat) == date);
        CHECK(sys.toDouble(sys.toString(1234567.25, 'f', 2)) == 1234567.25);
    }
    // The name of the program, not its path: it is a directory of QStandardPaths.
    CHECK(QCoreApplication::applicationName() == "nt_windows_core_tests");
    CHECK(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).endsWith("/nt_windows_core_tests"));
    std::printf("temp=%s home=%s data=%s root=%s\nos=%s %s kernel=%s\n", qPrintable(QDir::tempPath()),
                qPrintable(QDir::homePath()),
                qPrintable(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)),
                qPrintable(QDir::rootPath()), qPrintable(QSysInfo::prettyProductName()),
                qPrintable(QSysInfo::productVersion()), qPrintable(QSysInfo::kernelVersion()));
    std::printf("%s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
