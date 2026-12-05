// MIT License - see LICENSE
//
// Nt Core on the web: the event loop of QCoreApplication::exec() and QEventLoop, which wait with Asyncify, with timers,
// posted events and queued signals. Run it with Node (see CMakeLists.txt); it prints PASS and returns 0.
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

    // A nested loop that a timer ends, and the time it took.
    QElapsedTimer clock;
    clock.start();
    {
        QEventLoop loop;
        QTimer::singleShot(120, &loop, &QEventLoop::quit);
        loop.exec();
    }
    CHECK(clock.elapsed() >= 100);

    // Repeating timers, a queued call and a posted event, then quit from the main loop.
    int ticks = 0;
    bool queued = false;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &app, [&] {
        if (++ticks == 5) {
            timer.stop();
            QMetaObject::invokeMethod(&app, [&] { queued = true; }, Qt::QueuedConnection);
            QTimer::singleShot(0, &app, [] { QCoreApplication::exit(7); });
        }
    });
    timer.start(10);
    const int code = app.exec();
    CHECK(code == 7);
    CHECK(ticks == 5);
    CHECK(queued);

    // Files live in the memory file system of Emscripten.
    QFile file(QStringLiteral("/tmp/nt.txt"));
    CHECK(file.open(QIODevice::WriteOnly));
    CHECK(file.write("kellys") == 6);
    file.close();
    CHECK(file.open(QIODevice::ReadOnly));
    CHECK(file.readAll() == QByteArray("kellys"));

    std::printf("Nt wasm core: %s\n", bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
