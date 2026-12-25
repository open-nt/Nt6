// MIT License - see LICENSE
#include <QtCore>
#include <QDebug>
#include <QSet>
#include <QSocketNotifier>

#include <unistd.h>

#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

static int g_failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);          \
            ++g_failures;                                                        \
        }                                                                        \
    } while (0)

static void testString() {
    QString s("héllo wörld");
    CHECK(s.size() == 11);
    CHECK(s.toUtf8().size() == 13);
    CHECK(QString::fromUtf8(s.toUtf8()) == s);
    CHECK(s.toUpper() == QString("HÉLLO WÖRLD"));
    CHECK(QString("  a  b  ").simplified() == "a b");
    CHECK(QString("  a  ").trimmed() == "a");
    CHECK(QString("a,b,,c").split(',').size() == 4);
    CHECK(QString("a,b,,c").split(',', Qt::SkipEmptyParts).size() == 3);
    CHECK(QString("a,b,c").split(',').join("-") == "a-b-c");
    CHECK(QString("%1 + %2").arg(1).arg(2) == "1 + 2");
    CHECK(QString("%1").arg(3.5) == "3.5");
    CHECK(QString("%1").arg(7, 3, 10, QChar('0')) == "007");
    CHECK(QString("%2 %1").arg("a", "b") == "b a");
    CHECK(QString("x").arg(1) == "x 1");
    CHECK(QString::number(255, 16) == "ff");
    CHECK(QString::number(1.5, 'f', 2) == "1.50");
    bool ok = false;
    CHECK(QString(" 42 ").toInt(&ok) == 42 && ok);
    QString(" 4 2").toInt(&ok);
    CHECK(!ok);
    CHECK(QString("0x1f").toInt(&ok, 16) == 31 && ok);
    CHECK(QString("1e3").toDouble(&ok) == 1000.0 && ok);
    CHECK(QString("abc").toInt(&ok) == 0 && !ok);
    CHECK(QString("hello").mid(1, 3) == "ell");
    CHECK(QString("hello").left(2) == "he" && QString("hello").right(2) == "lo");
    CHECK(QString("Hello").startsWith("he", Qt::CaseInsensitive));
    CHECK(QString("Hello").indexOf("LL", 0, Qt::CaseInsensitive) == 2);
    CHECK(QString("aXbXc").replace("X", "--") == "a--b--c");
    CHECK(QString("abc").compare("ABC", Qt::CaseInsensitive) == 0);
    CHECK(QString().isNull() && QString("").isEmpty() && !QString("").isNull());
    CHECK((QString("a") + 'b' + QChar('c') + "d") == "abcd");
    CHECK(QStringLiteral("lit").size() == 3);
    CHECK(QString("𝄞").size() == 2);
    CHECK(QString("𝄞").toUtf8().size() == 4);
    CHECK(QString("x").repeated(3) == "xxx");
    CHECK(QString("7").rightJustified(3, '0') == "007");
    CHECK(QString("a/b/c").section('/', 1, 1) == "b");
    QStringList l;
    l << "b" << "a" << "b";
    l.removeDuplicates();
    l.sort();
    CHECK(l.join(",") == "a,b");
    using namespace Qt::Literals::StringLiterals;
    CHECK(u"abc"_s == "abc");
}

static void testByteArray() {
    QByteArray b("hello");
    CHECK(b.size() == 5 && b.toUpper() == "HELLO");
    CHECK(b.toHex() == "68656c6c6f");
    CHECK(QByteArray::fromHex("68656c6c6f") == b);
    CHECK(b.toBase64() == "aGVsbG8=");
    CHECK(QByteArray::fromBase64("aGVsbG8=") == b);
    CHECK(b.toBase64(QByteArray::OmitTrailingEquals) == "aGVsbG8");
    CHECK(QByteArray("a,b").split(',').size() == 2);
    CHECK(QByteArray::number(42) == "42" && QByteArray("42").toInt() == 42);
    CHECK(QByteArray("a b").toPercentEncoding() == "a%20b");
    CHECK(QByteArray::fromPercentEncoding("a%20b") == "a b");
    CHECK(b.indexOf("ll") == 2 && b.contains('e') && b.startsWith("he") && b.endsWith("lo"));
    b.replace("l", "L");
    CHECK(b == "heLLo");
    CHECK(QByteArray().isNull() && !QByteArray("").isNull());
}

static void testContainers() {
    QList<int> l{3, 1, 2};
    l.append(5);
    l.prepend(0);
    CHECK(l.size() == 5 && l.first() == 0 && l.last() == 5 && l.indexOf(2) == 3);
    std::sort(l.begin(), l.end());
    CHECK((l == QList<int>{0, 1, 2, 3, 5}));
    CHECK(l.takeFirst() == 0 && l.mid(1, 2) == (QList<int>{2, 3}));
    l.removeAll(2);
    CHECK(!l.contains(2) && l.value(99, -1) == -1);

    QMap<QString, int> m;
    m["b"] = 2;
    m.insert("a", 1);
    m.insert("a", 10);
    CHECK(m.size() == 2 && m.value("a") == 10 && m.value("zz", 7) == 7);
    CHECK(m.keys() == (QList<QString>{"a", "b"}));
    int sum = 0;
    for (int v : m)
        sum += v;
    CHECK(sum == 12);
    for (auto it = m.begin(); it != m.end(); ++it)
        it.value() += 1;
    CHECK(m["a"] == 11 && m.firstKey() == "a" && m.take("b") == 3 && !m.contains("b"));

    QMultiMap<int, QString> mm;
    mm.insert(1, "x");
    mm.insert(1, "y");
    CHECK(mm.size() == 2 && mm.values(1).size() == 2 && mm.count(1) == 2);

    QHash<QString, int> h;
    h["one"] = 1;
    h.insert("two", 2);
    CHECK(h.value("two") == 2 && h.contains("one") && h.remove("one") == 1 && h.size() == 1);
    QHash<int, QString> h2;
    h2[5] = "five";
    CHECK(h2.value(5) == "five");

    QSet<QString> s;
    s << "a" << "b" << "a";
    CHECK(s.size() == 2 && s.contains("a"));
    QSet<int> a{1, 2, 3}, b{2, 3, 4};
    CHECK((a & b).size() == 2 && (a | b).size() == 4 && (a - b).size() == 1);

    QQueue<int> q;
    q.enqueue(1);
    q.enqueue(2);
    CHECK(q.dequeue() == 1 && q.head() == 2);
    QStack<int> st;
    st.push(1);
    st.push(2);
    CHECK(st.pop() == 2 && st.top() == 1);
}

class Tracked : public QObject {
public:
    explicit Tracked(QObject *parent = nullptr) : QObject(parent) {}
};

struct Payload : QSharedData {
    int v = 0;
};

// A QPointer member may name a class that is only declared, as in Qt.
class LaterDefined;
struct HoldsLater {
    QPointer<LaterDefined> later;
};
class LaterDefined : public QObject {};

static void testPointers() {
    {
        HoldsLater holder;
        CHECK(holder.later.isNull());
        auto *object = new LaterDefined;
        holder.later = object;
        CHECK(holder.later.data() == object);
        QList<QObject *> owned{object, new QObject};
        qDeleteAll(owned); // from <QList>, as Qt code expects
        CHECK(holder.later.isNull());
    }
    QPointer<Tracked> p;
    {
        auto *t = new Tracked;
        p = t;
        CHECK(!p.isNull() && p.data() == t);
        delete t;
    }
    CHECK(p.isNull() && p == nullptr);

    QScopedPointer<int> sp(new int(5));
    CHECK(*sp == 5 && !sp.isNull());
    int *raw = sp.take();
    CHECK(sp.isNull());
    delete raw;

    auto shared = QSharedPointer<int>::create(7);
    QWeakPointer<int> weak = shared;
    CHECK(*shared == 7 && !weak.isNull() && weak.toStrongRef().data() == shared.data());
    shared.clear();
    CHECK(weak.isNull());

    QSharedDataPointer<Payload> a(new Payload), b;
    b = a;
    a->v = 3;
    CHECK(a->v == 3 && b->v == 0);

    Tracked parent;
    auto *c = new Tracked(&parent);
    c->setObjectName("kid");
    CHECK(parent.findChild<Tracked *>("kid") == c && parent.findChildren<Tracked *>().size() == 1);
    CHECK(parent.findChild<Tracked *>("nope") == nullptr);

    bool ran = false;
    {
        auto guard = qScopeGuard([&] { ran = true; });
    }
    CHECK(ran);
    QSignalBlocker blocker(&parent);
    CHECK(parent.signalsBlocked());
}

static void testSync() {
    QMutex mutex;
    int counter = 0;
    std::thread t1([&] { for (int i = 0; i < 1000; ++i) { QMutexLocker<QMutex> l(&mutex); ++counter; } });
    std::thread t2([&] { for (int i = 0; i < 1000; ++i) { QMutexLocker<QMutex> l(&mutex); ++counter; } });
    t1.join();
    t2.join();
    CHECK(counter == 2000);

    QSemaphore sem;
    std::thread t3([&] { sem.release(2); });
    sem.acquire(2);
    t3.join();
    CHECK(sem.available() == 0 && !sem.tryAcquire(1, 5));

    QWaitCondition cond;
    bool ready = false;
    std::thread t4([&] { QMutexLocker<QMutex> l(&mutex); ready = true; cond.wakeAll(); });
    {
        QMutexLocker<QMutex> l(&mutex);
        while (!ready)
            cond.wait(&mutex);
    }
    t4.join();
    CHECK(ready);

    QReadWriteLock rw;
    rw.lockForRead();
    CHECK(rw.tryLockForRead() && !rw.tryLockForWrite(5));
    rw.unlock();
    rw.unlock();
    rw.lockForWrite();
    rw.unlock();

    QAtomicInt ai(1);
    CHECK(ai.ref() && ++ai == 3);

    QElapsedTimer et;
    et.start();
    QDeadlineTimer dl(20);
    CHECK(!dl.hasExpired() && dl.remainingTime() > 0);
    while (!dl.hasExpired()) {
    }
    CHECK(et.elapsed() >= 19 && dl.remainingTime() == 0 && QDeadlineTimer(QDeadlineTimer::Forever).isForever());
}

static QList<QString> g_messages;
static void captureHandler(QtMsgType, const QMessageLogContext &, const QString &msg) { g_messages.append(msg); }

static void testDebug() {
    qInstallMessageHandler(captureHandler);
    qDebug() << "a" << 1 << QString("q") << QList<int>{1, 2} << true;
    qWarning("printf %d", 7);
    qInstallMessageHandler(nullptr);
    CHECK(g_messages.size() == 2);
    CHECK(g_messages.value(0) == "a 1 \"q\" (1, 2) true");
    CHECK(g_messages.value(1) == "printf 7");
}

static void testIO() {
    QBuffer buf;
    CHECK(buf.open(QIODevice::ReadWrite));
    buf.write("line1\nline2\nrest");
    buf.seek(0);
    CHECK(buf.canReadLine());
    CHECK(buf.readLine() == "line1\n");
    CHECK(buf.peek(3) == "lin" && buf.pos() == 6);
    CHECK(buf.readLine() == "line2\n");
    CHECK(buf.readAll() == "rest" && buf.atEnd());
    char c;
    buf.seek(2);
    CHECK(buf.getChar(&c) && c == 'n');
    buf.ungetChar('n');
    CHECK(buf.pos() == 2);

    const QString path = QString::fromStdString("/tmp/nt_core_test_" + std::to_string(getpid()) + ".txt");
    {
        QFile f(path);
        CHECK(!f.exists());
        CHECK(f.open(QIODevice::WriteOnly));
        CHECK(f.write("alpha\nbeta\ngamma\n") == 17);
        f.close();
    }
    {
        QFile f(path);
        CHECK(f.exists() && f.size() == 17);
        CHECK(f.open(QIODevice::ReadOnly));
        CHECK(f.readLine() == "alpha\n");
        CHECK(f.pos() == 6);
        CHECK(f.readLine() == "beta\n" && f.readAll() == "gamma\n" && f.atEnd());
        CHECK(!f.open(QIODevice::ReadOnly));
        f.close();
        CHECK(!f.open(QIODevice::ReadOnly | QIODevice::WriteOnly | QIODevice::NewOnly));
        CHECK(f.open(QIODevice::Append));
        f.write("delta\n");
        f.close();
        CHECK(f.size() == 23);
    }
    CHECK(QFile::copy(path, path + ".copy") && QFile::exists(path + ".copy"));
    CHECK(QFile::remove(path) && QFile::remove(path + ".copy") && !QFile::exists(path));
    QFile missing("/nonexistent/dir/file");
    CHECK(!missing.open(QIODevice::ReadOnly) && missing.error() == QFileDevice::OpenError);
}

static void testSocketNotifier() {
    int fds[2];
    CHECK(pipe(fds) == 0);
    QSocketNotifier n(fds[0], QSocketNotifier::Read);
    int hits = 0;
    QEventLoop loop;
    QObject::connect(&n, &QSocketNotifier::activated, [&](QSocketDescriptor sd, QSocketNotifier::Type t) {
        char b[8];
        CHECK(sd == fds[0] && t == QSocketNotifier::Read);
        CHECK(read(fds[0], b, sizeof b) == 1);
        ++hits;
        loop.quit();
    });
    QTimer::singleShot(5, [&] { CHECK(write(fds[1], "x", 1) == 1); });
    QTimer::singleShot(2000, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK(hits == 1);

    n.setEnabled(false);
    CHECK(write(fds[1], "y", 1) == 1);
    QCoreApplication::processEvents();
    CHECK(hits == 1);
    close(fds[0]);
    close(fds[1]);
}

namespace {
struct Counter : QObject {
    int hits = 0;
    void hit() { ++hits; }
    int value() const { return 1; }
    int value() { return 2; }
};
} // namespace

// Many connections to one sender, removed in any order: the rest keep the order they were made in, across the
// compaction of the emptied entries, and new ones go last. Children leave their parent's list in the same way.
static void testManyConnections() {
    auto *source = new QTimer;
    std::vector<int> order;
    std::vector<QObject *> receivers;
    std::vector<QMetaObject::Connection> handles;
    for (int i = 0; i < 200; ++i) {
        receivers.push_back(new QObject);
        handles.push_back(
            QObject::connect(source, &QTimer::timeout, receivers.back(), [&order, i] { order.push_back(i); }));
    }
    auto expect = [&](const std::vector<int> &wanted) {
        order.clear();
        source->timeout();
        return order == wanted;
    };
    std::vector<int> wanted;
    for (int i = 0; i < 200; ++i)
        wanted.push_back(i);
    CHECK(expect(wanted));

    // Disconnect every even one, last to first and first to last.
    for (int i = 198; i >= 100; i -= 2)
        CHECK(QObject::disconnect(handles[static_cast<std::size_t>(i)]));
    for (int i = 0; i < 100; i += 2)
        CHECK(QObject::disconnect(handles[static_cast<std::size_t>(i)]));
    CHECK(!QObject::disconnect(handles[0])); // already gone
    wanted.clear();
    for (int i = 1; i < 200; i += 2)
        wanted.push_back(i);
    CHECK(expect(wanted));

    // Destroying receivers removes their connections too.
    std::vector<int> left;
    for (int i : wanted) {
        if (i % 3 == 0) {
            delete receivers[static_cast<std::size_t>(i)];
            receivers[static_cast<std::size_t>(i)] = nullptr;
        } else {
            left.push_back(i);
        }
    }
    CHECK(expect(left));

    // A new connection goes last; a whole-receiver disconnect takes only that receiver's connection.
    QObject late;
    QObject::connect(source, &QTimer::timeout, &late, [&order] { order.push_back(1000); });
    left.push_back(1000);
    CHECK(expect(left));
    CHECK(QObject::disconnect(source, nullptr, receivers[1], nullptr));
    left.erase(left.begin());
    CHECK(expect(left));

    // The sender goes first; the receivers are destroyed afterwards with nothing left to unlink.
    delete source;
    for (QObject *r : receivers)
        delete r;

    // Children: removed from the middle, the front and the back, the rest keep their order.
    QObject parent;
    std::vector<QObject *> kids;
    for (int i = 0; i < 100; ++i)
        kids.push_back(new QObject(&parent));
    delete kids[50];
    kids[0]->setParent(nullptr);
    delete kids[0];
    delete kids[99];
    CHECK(parent.children().size() == 97);
    CHECK(parent.children().at(0) == kids[1] && parent.children().at(48) == kids[49] &&
          parent.children().at(49) == kids[51] && parent.children().at(96) == kids[98]);
}

static void testConnectionFlags() {
    QTimer source;
    Counter counter;
    // A member function slot connected twice with UniqueConnection is called once.
    const QMetaObject::Connection first =
        QObject::connect(&source, &QTimer::timeout, &counter, &Counter::hit, Qt::UniqueConnection);
    const QMetaObject::Connection second =
        QObject::connect(&source, &QTimer::timeout, &counter, &Counter::hit, Qt::UniqueConnection);
    CHECK(bool(first) && !bool(second));
    const bool connected = first; // initializes a bool as in Qt, through the restricted conversion
    const bool duplicate = second;
    CHECK(connected && !duplicate);
    source.timeout();
    CHECK(counter.hits == 1);
    // Without the flag a duplicate is allowed.
    CHECK(bool(QObject::connect(&source, &QTimer::timeout, &counter, &Counter::hit)));
    source.timeout();
    CHECK(counter.hits == 3);
    QObject::disconnect(&source, &QTimer::timeout, &counter, nullptr);

    // The same for slots named by string.
    QTimer other;
    CHECK(bool(QObject::connect(&source, SIGNAL(timeout()), &other, SLOT(stop()), Qt::UniqueConnection)));
    CHECK(!bool(QObject::connect(&source, SIGNAL(timeout()), &other, SLOT(stop()), Qt::UniqueConnection)));
    QObject::disconnect(&source, nullptr, &other, nullptr);

    // A single-shot connection runs once and is then gone.
    int shots = 0;
    const QMetaObject::Connection once =
        QObject::connect(&source, &QTimer::timeout, &counter, [&shots] { ++shots; }, Qt::SingleShotConnection);
    source.timeout();
    source.timeout();
    CHECK(shots == 1);
    CHECK(!QObject::disconnect(once));

    // Queued and single-shot: one delivery even after two emissions.
    shots = 0;
    QObject::connect(
        &source, &QTimer::timeout, &counter, [&shots] { ++shots; },
        static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection));
    source.timeout();
    source.timeout();
    CHECK(shots == 0);
    QCoreApplication::processEvents();
    CHECK(shots == 1);

    // A move-only functor, which owns the sender: the slot runs once and its removal deletes the sender, as in
    // the pattern of Qt GRPC's documentation.
    {
        auto owned = std::make_unique<QTimer>();
        QTimer *sender = owned.get();
        QPointer<QTimer> watch(sender);
        int calls = 0;
        QObject::connect(
            sender, &QTimer::timeout, sender, [owned = std::move(owned), &calls] { calls += owned ? 1 : 0; },
            Qt::SingleShotConnection);
        sender->timeout();
        CHECK(calls == 1 && watch.isNull());
        auto value = std::make_unique<int>(41);
        QTimer plain;
        QObject::connect(&plain, &QTimer::timeout, [v = std::move(value)] { ++*v; });
        plain.timeout();
        plain.timeout();
    }

    // qConstOverload and qNonConstOverload pick by constness.
    auto constValue = qConstOverload<>(&Counter::value);
    auto mutableValue = qNonConstOverload<>(&Counter::value);
    const Counter &asConst = counter;
    CHECK((asConst.*constValue)() == 1 && (counter.*mutableValue)() == 2);
}

static void testTimerExtras() {
    QTimer timer;
    CHECK(timer.remainingTime() == -1);
    CHECK(timer.timerType() == Qt::CoarseTimer);
    timer.setTimerType(Qt::PreciseTimer);
    CHECK(timer.timerType() == Qt::PreciseTimer);
    timer.start(10000);
    const int left = timer.remainingTime();
    CHECK(left > 9000 && left <= 10000);
    CHECK(timer.remainingTimeAsDuration().count() > 9000);
    timer.stop();
    CHECK(timer.remainingTime() == -1);

    int fired = 0;
    QEventLoop loop;
    timer.setSingleShot(true);
    timer.callOnTimeout([&fired] { ++fired; });
    timer.callOnTimeout(&loop, &QEventLoop::quit);
    timer.start(std::chrono::milliseconds(5));
    loop.exec();
    CHECK(fired == 1);

    bool chronoShot = false;
    QTimer::singleShot(std::chrono::milliseconds(1), &loop, [&] {
        chronoShot = true;
        loop.quit();
    });
    loop.exec();
    CHECK(chronoShot);

    // A slot named with SLOT(), as code written for Qt 5 calls it.
    QPointer<QObject> doomed = new QObject;
    QTimer::singleShot(2, doomed.data(), SLOT(deleteLater()));
    QTimer::singleShot(30, &loop, SLOT(quit()));
    loop.exec();
    CHECK(doomed.isNull());
    QTimer target;
    target.setInterval(100000);
    QTimer::singleShot(1, Qt::PreciseTimer, &target, SLOT(start()));
    QTimer::singleShot(std::chrono::milliseconds(20), &loop, SLOT(quit()));
    loop.exec();
    CHECK(target.isActive());
    {
        QObject gone; // destroyed before its timer fires: nothing is called
        QTimer::singleShot(1, &gone, SLOT(deleteLater()));
    }
    QTimer::singleShot(10, &loop, SLOT(quit()));
    loop.exec();
}

static void testApplicationInfo() {
    const QString path = QCoreApplication::applicationFilePath();
    CHECK(QFileInfo(path).isAbsolute() && QFileInfo(path).isExecutable());
    CHECK(path.endsWith(u"nt_core_tests"));
    CHECK(QCoreApplication::applicationDirPath() == QFileInfo(path).absolutePath());
    CHECK(QCoreApplication::applicationPid() == static_cast<qint64>(::getpid()));
}

static void testAtomicOrders() {
    QAtomicInt i(5);
    int current = 0;
    CHECK(!i.testAndSetAcquire(4, 9, current) && current == 5);
    CHECK(i.testAndSetRelease(5, 6) && i.loadRelaxed() == 6);
    CHECK(i.fetchAndStoreAcquire(1) == 6 && i.fetchAndAddRelease(2) == 1);
    CHECK(i.fetchAndSubRelaxed(1) == 3 && i.fetchAndOrAcquire(8) == 2 && i.fetchAndAndRelease(0xc) == 10);
    CHECK(i.fetchAndXorRelaxed(0xf) == 8 && i.loadRelaxed() == 7);
    CHECK((i |= 8) == 15 && (i &= 6) == 6 && (i ^= 2) == 4);
    CHECK(QAtomicInt::isTestAndSetNative());

    int values[3] = {1, 2, 3};
    QAtomicPointer<int> p(values);
    QAtomicPointer<int> copy(p);
    CHECK(copy.loadRelaxed() == values);
    int *seen = nullptr;
    CHECK(!p.testAndSetRelaxed(values + 1, values + 2, seen) && seen == values);
    CHECK(p.fetchAndAddAcquire(2) == values && p.loadRelaxed() == values + 2);
    CHECK(p.fetchAndSubOrdered(1) == values + 2 && p.fetchAndStoreRelease(values) == values + 1);
}

static void testRandomExtras() {
    QRandomGenerator a(42), b(42);
    CHECK(a == b);
    a.generate();
    CHECK(a != b);
    b.generate();
    CHECK(a == b);
    CHECK(*QRandomGenerator::system() == *QRandomGenerator::system());
    CHECK(!(a == *QRandomGenerator::system()));
    std::seed_seq seq{1u, 2u, 3u};
    std::seed_seq seq2{1u, 2u, 3u};
    QRandomGenerator s1(seq), s2(seq2);
    CHECK(s1.generate() == s2.generate());
    for (int k = 0; k < 100; ++k) {
        const quint64 v = a.bounded(quint64(1) << 40, (quint64(1) << 40) + 10);
        CHECK(v >= (quint64(1) << 40) && v < (quint64(1) << 40) + 10);
    }
}

static void testLibraryPaths() {
    const QString appDir = QCoreApplication::applicationDirPath();
    CHECK(QCoreApplication::libraryPaths() == QStringList({appDir}));
    QCoreApplication::addLibraryPath("/opt/plugins/");
    CHECK(QCoreApplication::libraryPaths() == QStringList({"/opt/plugins", appDir}));
    QCoreApplication::addLibraryPath("/opt/plugins");
    CHECK(QCoreApplication::libraryPaths().size() == 2);
    QCoreApplication::removeLibraryPath(appDir);
    CHECK(QCoreApplication::libraryPaths() == QStringList({"/opt/plugins"}));
    QCoreApplication::setLibraryPaths({"/a", "/b"});
    CHECK(QCoreApplication::libraryPaths() == QStringList({"/a", "/b"}));
}

static void testProcessEventsTimeout() {
    int ran = 0;
    QObject target;
    for (int i = 0; i < 5; ++i)
        QMetaObject::invokeMethod(&target, [&ran] { ++ran; }, Qt::QueuedConnection);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 1000);
    CHECK(ran == 5);
    QElapsedTimer t;
    t.start();
    QEventLoop loop;
    loop.processEvents(QEventLoop::WaitForMoreEvents, 50); // nothing pending: returns at once
    CHECK(t.elapsed() < 40);
    QMetaObject::invokeMethod(&target, [&ran] { ++ran; }, Qt::QueuedConnection);
    loop.processEvents(QEventLoop::AllEvents, QDeadlineTimer(1000));
    CHECK(ran == 6);
}

static void testEventClone() {
    QTimerEvent timer(42);
    timer.ignore();
    std::unique_ptr<QEvent> copy(timer.clone());
    CHECK(copy->type() == QEvent::Timer && static_cast<QTimerEvent *>(copy.get())->timerId() == 42);
    CHECK(!copy->isAccepted()); // the accept flag is copied too
    QDynamicPropertyChangeEvent prop("name");
    std::unique_ptr<QEvent> propCopy(static_cast<const QEvent &>(prop).clone());
    CHECK(static_cast<QDynamicPropertyChangeEvent *>(propCopy.get())->propertyName() == "name");
    QEvent user(QEvent::User);
    std::unique_ptr<QEvent> userCopy(user.clone());
    CHECK(userCopy->type() == QEvent::User && !user.spontaneous());
    CHECK(QEvent(QEvent::KeyPress).isInputEvent() && !QEvent(QEvent::KeyPress).isPointerEvent());
    CHECK(QEvent(QEvent::MouseMove).isPointerEvent() && QEvent(QEvent::Wheel).isSinglePointEvent());
    CHECK(QEvent(QEvent::MouseButtonPress).isInputEvent() && !QEvent(QEvent::Timer).isInputEvent());
}

// Invalid UTF-8 decodes as Qt decodes it: one U+FFFD for each byte of an overlong, surrogate or out of range
// sequence, and for each byte of a sequence cut short.
static void testUtf8Replacement() {
    const auto units = [](const char *bytes) {
        QString out;
        for (const QChar c : QString::fromUtf8(bytes))
            out += c == QChar(0xfffd) ? QChar(u'?') : c;
        return out;
    };
    CHECK(units("\xed\xa0\xbd") == QLatin1String("???"));      // a surrogate
    CHECK(units("\xc0\x80") == QLatin1String("??"));           // overlong
    CHECK(units("\xe0\x80\x80") == QLatin1String("???"));      // overlong
    CHECK(units("\xf4\x90\x80\x80") == QLatin1String("????")); // above U+10FFFF
    CHECK(units("\xf0\x9f\x98\x41") == QLatin1String("???A")); // cut short: \x41 is 'A'
    CHECK(units("\xe2\x82") == QLatin1String("??"));
    CHECK(units("\xff\x80") == QLatin1String("??"));
    const QString valid = QString::fromUtf8("\xed\x9f\xbf\xee\x80\x80"); // U+D7FF and U+E000 are fine
    CHECK(valid.size() == 2 && valid.at(0) == QChar(0xd7ff) && valid.at(1) == QChar(0xe000));
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testString();
    testUtf8Replacement();
    testEventClone();
    testByteArray();
    testContainers();
    testPointers();
    testSync();
    testDebug();
    testIO();
    testSocketNotifier();
    testConnectionFlags();
    testManyConnections();
    testTimerExtras();
    testApplicationInfo();
    testAtomicOrders();
    testRandomExtras();
    testLibraryPaths();
    testProcessEventsTimeout();
    if (g_failures == 0)
        std::puts("all core tests passed");
    return g_failures == 0 ? 0 : 1;
}
