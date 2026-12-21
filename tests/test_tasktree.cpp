// MIT License - see LICENSE
// Nt TaskTree: what recipes report for each policy, in which order handlers are called, storages, loops, conditions,
// cancellation, progress, the ready-made tasks and the runners.

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPromise>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtNetwork/QTcpServer>
#include <QtTaskTree/QtTaskTree>

#include <atomic>
#include <cstdio>

using namespace QtTaskTree;
using namespace std::chrono_literals;

namespace {

int failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);                              \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (false)

#define COMPARE(actual, expected)                                                                                      \
    do {                                                                                                               \
        const QString a = actual;                                                                                      \
        const QString e = expected;                                                                                    \
        if (a != e) {                                                                                                  \
            std::fprintf(stderr, "%s:%d: got \"%s\", expected \"%s\"\n", __FILE__, __LINE__, qPrintable(a),            \
                         qPrintable(e));                                                                               \
            ++failures;                                                                                                \
        }                                                                                                              \
    } while (false)

QStringList events;

void note(const QString &event) { events.append(event); }
QString taken() {
    const QString text = events.join(QLatin1Char(' '));
    events.clear();
    return text;
}

QString mark(DoneWith result) {
    return result == DoneWith::Success ? QStringLiteral("+")
           : result == DoneWith::Error ? QStringLiteral("-")
                                       : QStringLiteral("x");
}

bool waitFor(const std::function<bool()> &condition, int ms = 10000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > ms)
            return false;
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 10);
    }
    return true;
}

// Runs the recipe; the events it noted, then its result.
QString run(const Group &recipe) {
    events.clear();
    const DoneWith result = QTaskTree::runBlocking(recipe);
    note(mark(result));
    return taken();
}

// A task that notes its start and its end.
ExecutableItem task(const QString &name, std::chrono::milliseconds time = 0ms,
                    DoneResult result = DoneResult::Success) {
    return QTimeoutTask(
        [name, time](std::chrono::milliseconds &timeout) {
            note(name);
            timeout = time;
        },
        [name, result](DoneWith with) {
            if (with == DoneWith::Cancel)
                note(name + QLatin1Char('x'));
            else
                note(name + (result == DoneResult::Success ? QLatin1Char('+') : QLatin1Char('-')));
            return result;
        });
}

ExecutableItem failing(const QString &name, std::chrono::milliseconds time = 0ms) {
    return task(name, time, DoneResult::Error);
}

GroupItem noteDone(const QString &name) {
    return onGroupDone([name](DoneWith result) { note(name + mark(result)); });
}

QSyncTask sync(const QString &name, DoneResult result = DoneResult::Success) {
    return QSyncTask([name, result] {
        note(name);
        return result;
    });
}

void testPolicies() {
    const GroupItem ok = sync("a");
    const GroupItem bad = sync("b", DoneResult::Error);
    const GroupItem last = sync("c");
    const GroupItem lastBad = sync("d", DoneResult::Error);

    COMPARE(run({ok, bad, last}), "a b -");
    COMPARE(run({ok, last}), "a c +");
    COMPARE(run({continueOnError, bad, ok, last}), "b a c -");
    COMPARE(run({continueOnError, ok, last}), "a c +");
    COMPARE(run({stopOnSuccess, bad, ok, last}), "b a +");
    COMPARE(run({stopOnSuccess, bad, lastBad}), "b d -");
    COMPARE(run({continueOnSuccess, ok, bad, lastBad}), "a b d +");
    COMPARE(run({continueOnSuccess, bad, lastBad}), "b d -");
    COMPARE(run({stopOnSuccessOrError, bad, ok}), "b -");
    COMPARE(run({stopOnSuccessOrError, ok, bad}), "a +");
    COMPARE(run({finishAllAndSuccess, bad, ok}), "b a +");
    COMPARE(run({finishAllAndError, ok, last}), "a c -");

    // Empty groups.
    COMPARE(run({}), "+");
    COMPARE(run({stopOnError}), "+");
    COMPARE(run({continueOnError}), "+");
    COMPARE(run({stopOnSuccess}), "-");
    COMPARE(run({continueOnSuccess}), "-");
    COMPARE(run({stopOnSuccessOrError}), "-");
    COMPARE(run({finishAllAndSuccess}), "+");
    COMPARE(run({finishAllAndError}), "-");
    COMPARE(run({nullItem, successItem}), "+");
    COMPARE(run({nullItem, errorItem}), "-");
    COMPARE(run({workflowPolicy(WorkflowPolicy::FinishAllAndError)}), "-");

    // The policy of a nested group is its own.
    COMPARE(run({Group{finishAllAndSuccess, bad, ok}, last}), "b a c +");
    // A list of items belongs to the group it is in.
    COMPARE(run({GroupItem{finishAllAndSuccess, bad, ok}, last}), "b a c +");
}

void testModes() {
    COMPARE(run({task("a", 20ms), task("b")}), "a a+ b b+ +");
    COMPARE(run({parallel, task("a", 60ms), task("b")}), "a b b+ a+ +");
    COMPARE(run({ParallelLimit(2), task("a", 80ms), task("b"), task("c")}), "a b b+ c c+ a+ +");
    COMPARE(run({ParallelLimit(1), task("a"), task("b")}), "a a+ b b+ +");
    COMPARE(run({ParallelLimit(0), task("a", 60ms), task("b")}), "a b b+ a+ +");
    COMPARE(run({parallelIdealThreadCountLimit, task("a")}), "a a+ +");

    // A policy that stops the group cancels what runs and skips the rest.
    COMPARE(run({parallel, noteDone("g"), task("a", 10s), failing("b"), task("c", 10s)}), "a b c b- ax cx g- -");
    COMPARE(run({parallel, stopOnSuccess, task("a", 10s), task("b")}), "a b b+ ax +");
    COMPARE(run({parallel, stopOnSuccessOrError, failing("a", 5ms), task("b", 10s)}), "a b a- bx -");
    COMPARE(run({parallel, task("a", 10s), sync("b", DoneResult::Error), task("c")}), "a b ax -");
    COMPARE(run({parallel, Group{noteDone("g"), task("a", 10s)}, failing("b")}), "a b b- ax gx -");
}

void testHandlers() {
    // Setup results.
    const auto stop = [](SetupResult result) { return [result](std::chrono::milliseconds &) { return result; }; };
    const auto notDone = [] { note("done"); };
    COMPARE(run({QTimeoutTask(stop(SetupResult::StopWithSuccess), notDone), sync("a")}), "a +");
    COMPARE(run({QTimeoutTask(stop(SetupResult::StopWithError), notDone), sync("a")}), "-");
    COMPARE(run({QTimeoutTask(stop(SetupResult::Continue), notDone), sync("a")}), "done a +");
    const auto groupStop = [](SetupResult result) { return onGroupSetup([result] { return result; }); };
    COMPARE(run({groupStop(SetupResult::StopWithSuccess), noteDone("g"), sync("a")}), "g+ +");
    COMPARE(run({groupStop(SetupResult::StopWithError), finishAllAndSuccess, noteDone("g"), sync("a")}), "g- -");
    COMPARE(run({onGroupSetup([] { note("s"); }), noteDone("g"), sync("a")}), "s a g+ +");

    // The forms of a done handler.
    COMPARE(run({QTimeoutTask({},
                              [](const std::chrono::milliseconds &t, DoneWith r) {
                                  note(mark(r));
                                  CHECK(t == 0ms);
                              })}),
            "+ +");
    COMPARE(run({QTimeoutTask({}, [](const std::chrono::milliseconds &) { return DoneResult::Error; })}), "-");
    COMPARE(run({QTimeoutTask({}, DoneResult::Error)}), "-");
    COMPARE(run({QTimeoutTask()}), "+");
    COMPARE(run({errorItem, onGroupDone(DoneResult::Success)}), "+");
    COMPARE(run({errorItem, onGroupDone([] { return DoneResult::Success; })}), "+");

    // Which ends call it.
    const auto count = [](CallDone callDone) {
        return Group{finishAllAndSuccess, Group{successItem, onGroupDone([](DoneWith r) { note(mark(r)); }, callDone)},
                     Group{errorItem, onGroupDone([](DoneWith r) { note(mark(r)); }, callDone)},
                     Group{parallel,
                           Group{QTimeoutTask([](std::chrono::milliseconds &t) { t = 10s; }),
                                 onGroupDone([](DoneWith r) { note(mark(r)); }, callDone)},
                           errorItem}};
    };
    COMPARE(run(count(CallDoneFlag::Always)), "+ - x +");
    COMPARE(run(count(CallDoneFlag::OnSuccess)), "+ +");
    COMPARE(run(count(CallDoneFlag::OnError)), "- +");
    COMPARE(run(count(CallDoneFlag::OnCancel)), "x +");
    COMPARE(run(count(CallDoneFlag::OnSuccess | CallDoneFlag::OnCancel)), "+ x +");
    COMPARE(run(count(CallDoneFlag::Never)), "+");
}

struct Counted {
    explicit Counted(int v = 0) : value(v) { ++alive; }
    Counted(const Counted &) = delete;
    Counted &operator=(const Counted &) = delete;
    ~Counted() { --alive; }
    int value;
    static int alive;
};
int Counted::alive = 0;

void testStorage() {
    const Storage<Counted> storage(5);
    const auto add = [storage](int n) {
        return QSyncTask([storage, n] {
            storage->value += n;
            note(QString::number((*storage).value));
        });
    };
    COMPARE(run({storage, add(1), add(2), Group{add(3)}}), "6 8 11 +");
    CHECK(Counted::alive == 0);
    // An inner instance hides the outer one.
    COMPARE(run({storage, add(1), Group{storage, add(1)}, add(1)}), "6 6 7 +");
    // Each run of a group has its own.
    COMPARE(run({For(2) >> Do{Group{storage, add(1)}}}), "6 6 +");

    // Data in and out, and the order of it.
    QTaskTree tree(Group{storage, onGroupSetup([storage] { note("setup" + QString::number(storage->value)); }), add(1),
                         onGroupDone([storage] { note("done" + QString::number(storage->value)); })});
    tree.onStorageSetup(storage, [](Counted &c) {
        note("in");
        c.value = 40;
    });
    tree.onStorageDone(storage, [](const Counted &c) { note("out" + QString::number(c.value)); });
    CHECK(tree.runBlocking() == DoneWith::Success);
    COMPARE(taken(), "in setup40 41 done41 out41");

    // An aggregate, and a storage that cannot be reached.
    struct Pair {
        int a;
        QString b;
    };
    const Storage<Pair> pair(3, QStringLiteral("x"));
    COMPARE(run({pair, QSyncTask([pair] { note(pair->b + QString::number(pair->a)); })}), "x3 +");
    COMPARE(run({QSyncTask([pair] { CHECK(pair.activeStorage() == nullptr); })}), "+");
    CHECK(pair.activeStorage() == nullptr);

    // Destroying a running tree calls no handler but frees the storage.
    {
        QTaskTree running(Group{storage, noteDone("g"), task("a", 10s)});
        running.onStorageDone(storage, [](const Counted &) { note("out"); });
        running.start();
        CHECK(running.isRunning());
        CHECK(Counted::alive == 1);
    }
    CHECK(Counted::alive == 0);
    COMPARE(taken(), "a");
}

void testLoops() {
    const RepeatIterator repeat(3);
    const auto index = [](const Iterator &it) { return QSyncTask([it] { note(QString::number(it.iteration())); }); };
    COMPARE(run({For(repeat) >> Do{onGroupSetup([] { note("s"); }), index(repeat), noteDone("g")}}), "s 0 1 2 g+ +");
    COMPARE(run({For(2) >> Do{sync("a"), sync("b")}}), "a b a b +");
    COMPARE(run({For(0) >> Do{sync("a")}}), "+");
    COMPARE(run({For(0) >> Do{stopOnSuccess, sync("a")}}), "-");
    COMPARE(run({For(3) >> Do{sync("a"), sync("b", DoneResult::Error)}}), "a b -");

    const UntilIterator until([](qsizetype i) { return i < 2; });
    COMPARE(run({For(until) >> Do{index(until)}}), "0 1 +");

    const ListIterator outer(QStringList{"12", "34"});
    const ListIterator inner([outer] { return *outer; });
    const Group nested{For(outer) >> Do{For(inner) >> Do{QSyncTask([inner] { note(QString(*inner)); })}}};
    COMPARE(run(nested), "1 2 3 4 +");
    COMPARE(run({For(outer) >> Do{QSyncTask([outer] { note(QString::number(outer->size())); })}}), "2 2 +");

    // The handlers of a parallel loop still know their iteration.
    const ListIterator times(QList<std::chrono::milliseconds>{120ms, 1ms, 60ms});
    COMPARE(run({For(times) >> Do{parallel, QTimeoutTask(
                                                [times](std::chrono::milliseconds &t) {
                                                    note("s" + QString::number(times.iteration()));
                                                    t = *times;
                                                },
                                                [times](const std::chrono::milliseconds &t) {
                                                    CHECK(t == *times);
                                                    note("d" + QString::number(times.iteration()));
                                                })}}),
            "s0 s1 s2 d1 d2 d0 +");
    COMPARE(run({For(3) >> Do{ParallelLimit(2), task("a", 1ms)}}), "a a a+ a a+ a+ +");

    // An endless loop does not use up the stack.
    const Storage<int> storage(0);
    int last = 0;
    const Group endless{storage, Forever{QSyncTask([storage, &last] {
                            last = ++*storage;
                            return last < 200000 ? DoneResult::Success : DoneResult::Error;
                        })}};
    COMPARE(run(endless), "-");
    CHECK(last == 200000);
    COMPARE(run({Forever{task("a", 5ms)}.withTimeout(1ms, [] { note("t"); })}), "a t ax -");
}

void testConditions() {
    const auto cond = [](DoneResult result) {
        return [result] {
            note("?");
            return result;
        };
    };
    const auto yes = cond(DoneResult::Success);
    const auto no = cond(DoneResult::Error);
    COMPARE(run({If(yes) >> Then{sync("a")} >> Else{sync("b")}, sync("c")}), "? a c +");
    COMPARE(run({If(no) >> Then{sync("a")} >> Else{sync("b")}, sync("c")}), "? b c +");
    // The body decides about the result, and a body that fails does not run the other one.
    COMPARE(run({If(yes) >> Then{sync("a", DoneResult::Error)} >> Else{sync("b")}, sync("c")}), "? a -");
    COMPARE(run({If(no) >> Then{sync("a")} >> Else{sync("b", DoneResult::Error)}}), "? b -");
    COMPARE(run({If(no) >> Then{sync("a")}, sync("c")}), "? c +");
    COMPARE(run({If(yes) >> Then{}, sync("c")}), "? c +");
    COMPARE(run({If(no) >> Then{sync("a")} >> ElseIf(yes) >> Then{sync("b")} >> Else{sync("c")}}), "? ? b +");
    COMPARE(run({If(no) >> Then{sync("a")} >> ElseIf(no) >> Then{sync("b")} >> Else{sync("c")}}), "? ? c +");
    COMPARE(run({If(no) >> Then{sync("a")} >> ElseIf(no) >> Then{sync("b")}}), "? ? +");
    COMPARE(run({If(task("a") && !failing("b")) >> Then{task("c")}}), "a a+ b b- c c+ +");

    COMPARE(run({sync("a") && sync("b", DoneResult::Error)}), "a b -");
    COMPARE(run({sync("a", DoneResult::Error) && sync("b")}), "a -");
    COMPARE(run({sync("a", DoneResult::Error) || sync("b")}), "a b +");
    COMPARE(run({sync("a") || sync("b")}), "a +");
    COMPARE(run({!sync("a")}), "a -");
    COMPARE(run({!sync("a", DoneResult::Error)}), "a +");
    COMPARE(run({sync("a") && DoneResult::Error}), "a -");
    COMPARE(run({sync("a") && DoneResult::Success}), "a +");
    COMPARE(run({sync("a", DoneResult::Error) || DoneResult::Success}), "a +");
    COMPARE(run({sync("a", DoneResult::Error) || DoneResult::Error}), "a -");
}

class Emitter : public QObject {
    Q_OBJECT
signals:
    void go(int value) { emitSignal(&Emitter::go, value); }
};

void testWrappers() {
    COMPARE(run({task("a").withTimeout(10s, [] { note("t"); })}), "a a+ +");
    COMPARE(run({failing("a").withTimeout(10s)}), "a a- -");
    COMPARE(run({task("a", 10s).withTimeout(1ms, [] { note("t"); })}), "a t ax -");
    COMPARE(run({task("a", 10s).withTimeout(1ms)}), "a ax -");
    COMPARE(run({timeoutTask(1ms)}), "-");
    COMPARE(run({timeoutTask(1ms, DoneResult::Success)}), "+");
    COMPARE(run({task("a").withLog("log")}), "a a+ +");

    Emitter emitter;
    const auto getter = [&emitter] { return makeObjectSignal(&emitter, &Emitter::go); };
    const auto fire = [&emitter] { return QSyncTask([&emitter] { emit emitter.go(1); }); };
    COMPARE(run({parallel, task("a", 10s).withCancel(getter, {sync("post")}), fire()}), "a ax post -");
    COMPARE(run({parallel, task("a").withCancel(getter, {sync("post")})}), "a a+ +");
    COMPARE(run({failing("a").withCancel(getter, {sync("post")})}), "a a- -");
    COMPARE(run({parallel, task("a", 1ms).withAccept(getter), fire()}), "a a+ +");
    COMPARE(run({parallel, task("a", 1ms).withAccept(getter), Group{task("b", 60ms), fire()}}), "a b a+ b+ +");
    COMPARE(run({failing("a").withAccept(getter)}), "a a- -");
    COMPARE(run({parallel, Group{signalAwaiterTask(&emitter, &Emitter::go), sync("s")}, task("b"),
                 Group{task("c", 30ms), fire()}}),
            "b c b+ c+ s +");
    COMPARE(run({signalAwaiterTask(static_cast<Emitter *>(nullptr), &Emitter::go)}), "-");
}

void testBarriers() {
    const QStoredBarrier barrier;
    const auto advance = [barrier] { return QSyncTask([barrier] { barrier->advance(); }); };
    COMPARE(
        run({barrier, parallel, Group{barrierAwaiterTask(barrier), sync("b")}, Group{task("a"), advance(), sync("c")}}),
        "a a+ c b +");
    COMPARE(run({barrier, advance(), barrierAwaiterTask(barrier), sync("b")}), "b +");
    COMPARE(run({barrier, parallel, Group{barrierAwaiterTask(barrier), sync("b")},
                 QSyncTask([barrier] { barrier->stopWithResult(DoneResult::Error); })}),
            "-");

    // A handler that finishes a task of a group which it then stops itself: its own result comes first.
    COMPARE(run({barrier, parallel, Group{barrierAwaiterTask(barrier), noteDone("g")},
                 QTimeoutTask({},
                              [barrier] {
                                  barrier->advance();
                                  return DoneResult::Error;
                              })}),
            "gx -");

    QBarrier plain;
    CHECK(!plain.isRunning() && plain.current() == -1 && !plain.result());
    int done = 0;
    QObject::connect(&plain, &QBarrier::done, &plain, [&done] { ++done; });
    plain.setLimit(2);
    plain.advance();
    plain.start();
    plain.advance();
    CHECK(plain.isRunning() && plain.current() == 1 && plain.limit() == 2 && done == 0);
    plain.advance();
    plain.advance();
    CHECK(!plain.isRunning() && plain.current() == 2 && done == 1 && plain.result() == DoneResult::Success);

    COMPARE(run({QBarrierTask([](QBarrier &b) { QTimer::singleShot(1, &b, &QBarrier::advance); })}), "+");

    const auto kicker = [](const QStoredBarrier &b) -> ExecutableItem {
        return Group{task("k"), QSyncTask([b] { b->advance(); }), task("l", 30ms)};
    };
    COMPARE(run({When(kicker) >> Do{task("a")}}), "k k+ l a a+ l+ +");
    COMPARE(run({When([](const QStoredBarrier &) { return failing("k"); }) >> Do{sync("a")}}), "k k- -");
}

void testProcess() {
    const auto shell = [](const QString &script) {
        return [script](QProcess &process) {
            process.setProgram("/bin/sh");
            process.setArguments({"-c", script});
        };
    };
    COMPARE(run({QProcessTask(
                shell("echo hello"),
                [](const QProcess &process, DoneWith result) {
                    note(mark(result));
                    note(QString::fromUtf8(const_cast<QProcess &>(process).readAllStandardOutput()).trimmed());
                })}),
            "+ hello +");
    COMPARE(run({QProcessTask(shell("exit 3"),
                              [](const QProcess &process) { note(QString::number(process.exitCode())); })}),
            "3 -");
    COMPARE(run({QProcessTask(shell("kill -9 $$"))}), "-");
    COMPARE(run({QProcessTask([](QProcess &process) { process.setProgram("/nonexistent/program"); })}), "-");

    // Canceling a process does not wait for it.
    QElapsedTimer timer;
    timer.start();
    COMPARE(run({QProcessTask(shell("trap '' TERM; sleep 5 & wait; sleep 5")).withTimeout(100ms)}), "-");
    CHECK(timer.elapsed() < 450);
    QProcessTaskDeleter::syncAll();
    CHECK(timer.elapsed() < 4000);

    // The body runs while the process does, and its success ends both.
    const When ready(QProcessTask(shell("sleep 10")), &QProcess::started, WorkflowPolicy::StopOnSuccess);
    COMPARE(run((ready >> Do{sync("ready")}).withTimeout(5s)), "ready +");
}

void testThreadFunction() {
    const auto square = [](int n) { return n * n; };
    COMPARE(
        run({QThreadFunctionTask<int>([square](QThreadFunction<int> &task) { task.setThreadFunctionData(square, 7); },
                                      [](const QThreadFunction<int> &task) {
                                          CHECK(task.isDone() && task.isResultAvailable());
                                          note(QString::number(task.result()));
                                      })}),
        "49 +");
    const auto several = [](QPromise<int> &promise, int n) {
        for (int i = 0; i < n; ++i)
            promise.addResult(i);
        if (n > 2)
            promise.future().cancel();
    };
    const auto results = [several](int n) {
        return QThreadFunctionTask<int>(
            [several, n](QThreadFunction<int> &task) { task.setThreadFunctionData(several, n); },
            [](const QThreadFunction<int> &task, DoneWith result) {
                note(mark(result) + QString::number(task.results().size()));
            },
            CallDoneFlag::OnSuccess);
    };
    COMPARE(run({results(2)}), "+2 +");
    COMPARE(run({results(3)}), "-");
    COMPARE(run({QThreadFunctionTask<void>()}), "-");

    // A function that is canceled goes on in the background.
    static std::atomic<bool> stopped{false};
    const auto endless = [](QPromise<void> &promise) {
        while (!promise.isCanceled())
            QThread::msleep(1);
        stopped = true;
    };
    COMPARE(run({QThreadFunctionTask<void>([endless](QThreadFunction<void> &task) {
                     task.setThreadFunctionData(endless);
                 }).withTimeout(10ms)}),
            "-");
    QThreadFunctionBase::syncAll();
    CHECK(stopped);
}

void testNetwork() {
    QTcpServer server;
    CHECK(server.listen(QHostAddress::LocalHost));
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&server] {
        QTcpSocket *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket] {
            const QByteArray request = socket->readAll();
            if (request.startsWith("GET /ok") || request.startsWith("POST /ok"))
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nhi");
            else if (request.startsWith("GET"))
                socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            else
                socket->write("echo " + request);
            socket->disconnectFromHost();
        });
    });
    QNetworkAccessManager manager;
    const QString base = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    const auto request = [&](const QString &path, QNetworkAccessManager::Operation operation) {
        return QNetworkReplyWrapperTask(
            [&manager, url = base + path, operation](QNetworkReplyWrapper &wrapper) {
                wrapper.setNetworkAccessManager(&manager);
                wrapper.setOperation(operation);
                wrapper.setRequest(QNetworkRequest(QUrl(url)));
                wrapper.setData("data");
                CHECK(!wrapper.reply());
                QObject::connect(&wrapper, &QNetworkReplyWrapper::started, &wrapper, [&wrapper] {
                    CHECK(wrapper.reply());
                    note("started");
                });
            },
            [](const QNetworkReplyWrapper &wrapper, DoneWith result) {
                note(mark(result) + QString::fromUtf8(wrapper.reply()->readAll()));
            });
    };
    COMPARE(run({request("/ok", QNetworkAccessManager::GetOperation)}), "started +hi +");
    COMPARE(run({request("/ok", QNetworkAccessManager::PostOperation)}), "started +hi +");
    COMPARE(run({request("/missing", QNetworkAccessManager::GetOperation)}), "started - -");
    COMPARE(run({QNetworkReplyWrapperTask()}), "-");

    const auto socketTask = [](quint16 port) {
        return QTcpSocketWrapperTask(
            [port](QTcpSocketWrapper &wrapper) {
                wrapper.setAddress(QHostAddress(QHostAddress::LocalHost));
                wrapper.setPort(port);
                wrapper.setData("hello");
            },
            [](const QTcpSocketWrapper &wrapper) { note(QString::fromUtf8(wrapper.socket()->readAll())); },
            CallDoneFlag::OnSuccess);
    };
    COMPARE(run({socketTask(server.serverPort())}), "echo hello +");
    const quint16 port = server.serverPort();
    server.close();
    COMPARE(run({socketTask(port)}), "-");
}

void testTree() {
    // Signals, progress and counts.
    const Group recipe{task("a"), sync("s"), Group{task("b").withTimeout(10s)}, For(3) >> Do{task("c")}};
    QTaskTree tree(recipe);
    CHECK(tree.taskCount() == 6 && tree.progressMaximum() == 6);
    QList<qsizetype> progress;
    QList<qsizetype> async;
    QObject::connect(&tree, &QTaskTree::started, &tree, [] { note("started"); });
    QObject::connect(&tree, &QTaskTree::done, &tree, [](DoneWith result) { note("done" + mark(result)); });
    QObject::connect(&tree, &QTaskTree::progressValueChanged, &tree, [&](qsizetype value) { progress.append(value); });
    QObject::connect(&tree, &QTaskTree::asyncCountChanged, &tree, [&](qsizetype count) { async.append(count); });
    CHECK(tree.runBlocking() == DoneWith::Success);
    COMPARE(taken(), "started a a+ s b b+ c c+ c c+ c c+ done+");
    CHECK((progress == QList<qsizetype>{0, 1, 2, 3, 4, 5, 6}));
    CHECK((async == QList<qsizetype>{0, 1, 2, 3, 4, 5}));
    CHECK(tree.progressValue() == 6);

    // What is skipped or canceled counts, whatever ends the tree.
    for (const Group &other :
         {Group{failing("a"), task("b"), Group{task("c"), task("d")}},
          Group{parallel, task("a", 10s), Group{task("b", 10s), task("c")}, failing("d")},
          Group{onGroupSetup([] { return SetupResult::StopWithError; }), task("a"), task("b")},
          Group{Group{QTimeoutTask([](std::chrono::milliseconds &) { return SetupResult::StopWithError; }), task("b")}},
          Group{parallel, For(3) >> Do{task("a"), failing("b")}, task("c", 10s)}}) {
        progress.clear();
        tree.setRecipe(other);
        CHECK(tree.runBlocking() == DoneWith::Error);
        CHECK(!progress.isEmpty() && progress.first() == 0 && progress.last() == tree.progressMaximum());
        CHECK(tree.progressValue() == tree.progressMaximum());
    }
    // A loop whose length the recipe does not tell counts once.
    tree.setRecipe({For(UntilIterator([](qsizetype i) { return i < 4; })) >> Do{task("a")}});
    progress.clear();
    CHECK(tree.taskCount() == 1);
    CHECK(tree.runBlocking() == DoneWith::Success);
    CHECK((progress == QList<qsizetype>{0, 1}));
    events.clear();

    // A tree without anything asynchronous is done in start().
    async.clear();
    tree.setRecipe({sync("a")});
    tree.start();
    CHECK(!tree.isRunning() && tree.asyncCount() == 0 && async == QList<qsizetype>{0});
    COMPARE(taken(), "started a done+");

    // Cancel.
    const Storage<int> storage(1);
    tree.setRecipe({storage, parallel, noteDone("g"), task("a", 10s), Group{noteDone("h"), task("b", 10s), task("c")}});
    tree.onStorageDone(storage, [](int value) { note("out" + QString::number(value)); });
    tree.start();
    tree.start(); // ignored
    tree.setRecipe({});
    CHECK(tree.isRunning());
    tree.cancel();
    CHECK(!tree.isRunning());
    COMPARE(taken(), "started a b ax bx hx gx out1 donex");
    CHECK(tree.progressValue() == 3);
    tree.cancel();
    COMPARE(taken(), "");

    // Cancel from a handler.
    tree.setRecipe({noteDone("g"), QSyncTask([&tree] { tree.cancel(); }), task("a")});
    CHECK(tree.runBlocking() == DoneWith::Error);
    COMPARE(taken(), "started gx donex");

    // No recipe.
    QTaskTree empty;
    empty.start();
    CHECK(!empty.isRunning() && empty.taskCount() == 0);
    CHECK(empty.runBlocking() == DoneWith::Error);

    // The future of runBlocking().
    QPromise<void> promise;
    promise.start();
    QObject context;
    QTimer::singleShot(10, &context, [&promise] { promise.future().cancel(); });
    CHECK(QTaskTree::runBlocking(Group{task("a", 10s)}, promise.future()) == DoneWith::Error);
    COMPARE(taken(), "a ax");

    // A tree in another thread.
    std::atomic<int> result{-1};
    QThread *thread = QThread::create([&result] {
        result = static_cast<int>(QTaskTree::runBlocking(
            Group{parallel, timeoutTask(1ms, DoneResult::Success), timeoutTask(2ms, DoneResult::Success)}));
    });
    thread->start();
    CHECK(thread->wait(10000));
    delete thread;
    CHECK(result == static_cast<int>(DoneWith::Success));

    // A tree in a tree.
    const auto nested = [](const Group &inner) { return QTaskTreeTask([inner](QTaskTree &t) { t.setRecipe(inner); }); };
    COMPARE(run({nested({task("a")}), nested({sync("b")}), nested({failing("c")}), sync("d")}), "a a+ b c c- -");
    COMPARE(run({nested({noteDone("g"), task("a", 10s)}).withTimeout(1ms)}), "a -");
    COMPARE(run({QTaskTreeTask()}), "-");
    // Its handlers do not reach what belongs to the outer tree.
    COMPARE(run({storage, nested({QSyncTask([storage] { CHECK(!storage.activeStorage()); })})}), "+");
}

class Worker : public QObject {
    Q_OBJECT
public:
    void start() {
        QTimer::singleShot(1, this, [this] { emit done(m_good); });
    }
    void setGood(bool good) { m_good = good; }
signals:
    void done(bool success) { emitSignal(&Worker::done, success); }

private:
    bool m_good = false;
};

class TimerAdapter {
public:
    void operator()(QTimer *task, QTaskInterface *iface) {
        QObject::connect(task, &QTimer::timeout, iface, [iface] {
            iface->reportDone(DoneResult::Success);
            iface->reportDone(DoneResult::Error); // too late
        });
        task->start();
    }
};

void testCustomTasks() {
    using WorkerTask = QCustomTask<Worker>;
    using TimerTask = QCustomTask<QTimer, TimerAdapter>;
    COMPARE(run({WorkerTask([](Worker &worker) { worker.setGood(true); })}), "+");
    COMPARE(run({WorkerTask()}), "-");
    COMPARE(run({TimerTask([](QTimer &timer) { timer.setInterval(1); }), sync("a")}), "a +");
}

void testRunners() {
    const auto done = [](const QString &name) { return [name](DoneWith result) { note(name + mark(result)); }; };
    {
        QSingleTaskTreeRunner runner;
        runner.start({task("a", 10s)}, {}, done("A"));
        CHECK(runner.isRunning());
        runner.start(
            {task("b")}, [](QTaskTree &tree) { note("setup" + QString::number(tree.taskCount())); }, done("B"));
        CHECK(waitFor([&] { return !runner.isRunning(); }));
        COMPARE(taken(), "a setup1 b b+ B+");
        runner.start({task("a", 10s)}, [] { note("setup"); }, done("A"));
        runner.cancel();
        CHECK(!runner.isRunning());
        COMPARE(taken(), "setup a ax Ax");
        runner.start({task("a", 10s)}, {}, done("A"), CallDoneFlag::OnSuccess);
        runner.cancel();
        COMPARE(taken(), "a ax");
        // A done handler that starts the next one.
        runner.start({task("a")}, {}, [&runner, done](const QTaskTree &tree) {
            CHECK(tree.progressValue() == 1);
            runner.start({task("b")}, {}, done("B"));
        });
        CHECK(waitFor([&] { return !runner.isRunning(); }));
        COMPARE(taken(), "a a+ b b+ B+");
        runner.start({task("a", 10s)}, {}, done("A"));
        runner.reset();
        CHECK(!runner.isRunning());
        runner.start({task("a", 10s)}, {}, done("A"));
    }
    COMPARE(taken(), "a a");
    {
        QSequentialTaskTreeRunner runner;
        runner.enqueue({task("a")}, {}, [&runner, done](DoneWith) {
            note("A");
            runner.enqueue({sync("d")}, {}, done("D"));
        });
        runner.enqueue({sync("b")}, {}, done("B"));
        runner.enqueue({task("c")}, {}, done("C"));
        CHECK(waitFor([&] { return !runner.isRunning(); }));
        COMPARE(taken(), "a a+ A b B+ c c+ C+ d D+");
        const auto fill = [&] {
            for (const QString &name : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")})
                runner.enqueue({task(name, 10s)}, {}, done(name.toUpper()));
        };
        fill();
        runner.cancelCurrent();
        COMPARE(taken(), "a ax Ax b");
        runner.resetCurrent();
        COMPARE(taken(), "c");
        runner.reset();
        CHECK(!runner.isRunning());
        fill();
        runner.cancel();
        CHECK(!runner.isRunning());
        COMPARE(taken(), "a ax Ax");
    }
    {
        QParallelTaskTreeRunner runner;
        runner.start({task("a", 40ms)}, {}, done("A"));
        runner.start({task("b")}, {}, done("B"));
        CHECK(waitFor([&] { return !runner.isRunning(); }));
        COMPARE(taken(), "a b b+ B+ a+ A+");
        runner.start({task("a", 10s)}, {}, done("A"));
        runner.start({task("b", 10s)}, {}, done("B"));
        runner.cancel();
        CHECK(!runner.isRunning());
        COMPARE(taken(), "a b ax Ax bx Bx");
        runner.start({task("a", 10s)}, {}, done("A"));
    }
    COMPARE(taken(), "a");
    {
        QMappedTaskTreeRunner<QString> runner;
        runner.start("1", {task("a", 10s)}, {}, done("A"));
        runner.start("2", {task("b", 10s)}, {}, done("B"));
        runner.start("1", {task("c")}, {}, done("C"));
        CHECK(waitFor([&] { return !runner.isKeyRunning("1"); }));
        COMPARE(taken(), "a b c c+ C+");
        CHECK(runner.isRunning() && runner.isKeyRunning("2"));
        runner.cancelKey("2");
        CHECK(!runner.isRunning());
        COMPARE(taken(), "bx Bx");
        runner.start("1", {task("a", 10s)}, {}, done("A"));
        runner.resetKey("1");
        runner.start("1", {task("a", 10s)}, {}, done("A"));
        runner.cancel();
        COMPARE(taken(), "a a ax Ax");
        runner.start("1", {task("a", 10s)}, {}, done("A"));
    }
    COMPARE(taken(), "a");
}

} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    testPolicies();
    testModes();
    testHandlers();
    testStorage();
    testLoops();
    testConditions();
    testWrappers();
    testBarriers();
    testProcess();
    testThreadFunction();
    testNetwork();
    testTree();
    testCustomTasks();
    testRunners();
    if (failures == 0)
        std::puts("All task tree tests passed");
    return failures == 0 ? 0 : 1;
}

#include "test_tasktree.moc"
