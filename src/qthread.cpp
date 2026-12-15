// MIT License - see LICENSE
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <unistd.h>

#include <QtCore/qthread.h>

#include "qabstracteventdispatcher_p.h"
#include "qobject_p.h"
#include "threaddata_p.h"

#include <QtCore/qabstracteventdispatcher.h>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qeventloop.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <climits>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <limits.h>
#ifndef PTHREAD_STACK_MIN
#define PTHREAD_STACK_MIN 65536
#endif
#endif

/*!
    \class QThread
    \brief The QThread class provides a platform-independent way to manage threads.

    A QThread object manages one thread of control. By default the thread runs an event loop
    from run(), so objects that were moved to it with QObject::moveToThread() receive timers,
    posted events and queued signals there:

    \code
    QThread thread;
    auto *worker = new Worker;
    worker->moveToThread(&thread);
    QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    QObject::connect(&producer, &Producer::ready, worker, &Worker::process);
    thread.start();
    // ...
    thread.quit();
    thread.wait();
    \endcode

    Reimplement run() instead to run your own code in the thread, or use create() to run a
    function. The thread that creates a QThread owns the object, and the object lives in the
    creating thread, not in the thread it manages. Destroying a QThread that is still running
    prints a message and aborts the process, as in Qt.

    Every thread has a QThread object. Threads that were not started by QThread, such as the
    main thread, get one when they first use Nt; currentThread() returns it.

    \differences
    terminate() cancels the thread at its next cancellation point (a sleep, a wait or a blocking read), as Qt
    does on Linux; destructors run as the stack unwinds. serviceLevel() is stored but has no effect on Linux.
    eventDispatcher() returns a handle onto Nt's own dispatcher, even before the thread has started, unless
    setEventDispatcher() installed another one. Priorities are stored and
    returned by priority(), but are applied only for \c IdlePriority (as \c SCHED_IDLE) and,
    if the process has a real-time scheduling policy, as a scaled real-time priority. The
    \c started() and \c finished() signals have no \c QPrivateSignal argument, and an adopted
    thread does not emit finished(). A thread that has finished keeps its objects, timers and
    posted events; they run again if the thread is restarted, except the timers and socket notifiers that an
    installed event dispatcher held, which end with it. \c currentThreadId() is the
    \c pthread_t cast to a pointer.

    On Zephyr the stack of a thread has \c CONFIG_NT_THREAD_STACK_SIZE bytes, taken from the kernel heap,
    unless setStackSize() asked for another size, and idealThreadCount() is 1. The C++ library there has no
    thread support, so objects that are shared between threads are not safe yet; talk to a thread with queued
    signals. See \l{Nt on Zephyr}.
    \enddifferences

    \sa QObject::moveToThread(), QThreadPool, QThreadStorage, {Thread Support in Nt}, {Signals and Slots}
*/

namespace QtPrivate {
namespace {

void applyPriority(pthread_t handle, QThread::Priority priority) {
#ifdef __EMSCRIPTEN__
    // The web has no scheduling policies or priorities.
    (void)handle;
    (void)priority;
#else
    if (priority == QThread::InheritPriority)
        return;
    int policy = 0;
    sched_param param{};
    if (pthread_getschedparam(handle, &policy, &param) != 0)
        return;
    if (priority == QThread::IdlePriority) {
#ifdef SCHED_IDLE
        policy = SCHED_IDLE;
        param.sched_priority = 0;
#endif
    } else {
#ifdef SCHED_IDLE
        if (policy == SCHED_IDLE)
            policy = SCHED_OTHER;
#endif
        const int lo = sched_get_priority_min(policy);
        const int hi = sched_get_priority_max(policy);
        if (hi > lo)
            param.sched_priority = lo + (hi - lo) * (priority - QThread::LowestPriority) /
                                            (QThread::TimeCriticalPriority - QThread::LowestPriority);
    }
    pthread_setschedparam(handle, policy, &param); // best effort: real-time policies need privileges
#endif
}

// Zephyr allocates the stack of a thread from the kernel heap, and its default is far too small for a
// thread that runs an event loop, so every thread gets a size: CONFIG_NT_THREAD_STACK_SIZE unless
// QThread::setStackSize() asked for another.
void applyStackSize(pthread_attr_t *attr, std::size_t stackSize) {
#ifdef CONFIG_NT_THREAD_STACK_SIZE
    if (stackSize == 0)
        stackSize = CONFIG_NT_THREAD_STACK_SIZE;
#endif
    if (stackSize > 0)
        pthread_attr_setstacksize(attr, std::max<std::size_t>(stackSize, static_cast<std::size_t>(PTHREAD_STACK_MIN)));
}

void *detachedMain(void *p) {
    const std::unique_ptr<std::function<void()>> body(static_cast<std::function<void()> *>(p));
    (*body)();
    return nullptr;
}

// The attributes a thread was created with. Zephyr's pthread_create() runs the thread on the stack that its
// pthread_attr_t holds, and pthread_attr_destroy() frees that stack, so there the attributes may only be destroyed
// once the thread has exited and been joined. Zephyr cannot detach such a thread either, so the threads of
// startDetachedThread() are joinable there and reaped by the next start of a thread, which also returns their slot
// in Zephyr's fixed pool of threads. Elsewhere the attributes are destroyed at once, as POSIX allows.
#ifdef __ZEPHYR__
struct KeptAttributes {
    pthread_t handle;
    pthread_attr_t *attr;
    bool detached;
};

std::mutex &keptAttributesMutex() {
    static std::mutex mutex;
    return mutex;
}

std::vector<KeptAttributes> &keptAttributes() {
    static std::vector<KeptAttributes> kept;
    return kept;
}
#endif

void keepAttributes(pthread_t handle, pthread_attr_t *attr, bool detached) {
#ifdef __ZEPHYR__
    const std::lock_guard<std::mutex> lock(keptAttributesMutex());
    keptAttributes().push_back({handle, attr, detached});
#else
    (void)handle;
    (void)detached;
    pthread_attr_destroy(attr);
    delete attr;
#endif
}

// Called once the thread has been joined.
void releaseAttributes(pthread_t handle) {
#ifdef __ZEPHYR__
    const std::lock_guard<std::mutex> lock(keptAttributesMutex());
    auto &kept = keptAttributes();
    for (auto it = kept.begin(); it != kept.end(); ++it) {
        if (pthread_equal(it->handle, handle)) {
            pthread_attr_destroy(it->attr);
            delete it->attr;
            kept.erase(it);
            return;
        }
    }
#else
    (void)handle;
#endif
}

// Joins the threads of startDetachedThread() that have finished.
void reapDetachedThreads() {
#ifdef __ZEPHYR__
    const std::lock_guard<std::mutex> lock(keptAttributesMutex());
    auto &kept = keptAttributes();
    for (auto it = kept.begin(); it != kept.end();) {
        if (it->detached && pthread_tryjoin_np(it->handle, nullptr) == 0) {
            pthread_attr_destroy(it->attr);
            delete it->attr;
            it = kept.erase(it);
        } else {
            ++it;
        }
    }
#endif
}

} // namespace

bool startDetachedThread(std::function<void()> body) {
    reapDetachedThreads();
    // Owned by the thread once it has started; detachedMain() deletes it.
    auto *owned = new std::function<void()>(std::move(body));
    auto *attr = new pthread_attr_t;
    pthread_attr_init(attr);
#ifndef __ZEPHYR__
    pthread_attr_setdetachstate(attr, PTHREAD_CREATE_DETACHED);
#endif
    applyStackSize(attr, 0);
    pthread_t handle{};
    const int err = pthread_create(&handle, attr, &detachedMain, owned);
    if (err != 0) {
        pthread_attr_destroy(attr);
        delete attr;
        delete owned;
        return false;
    }
    keepAttributes(handle, attr, true);
    return true;
}
} // namespace QtPrivate

struct QThread::Data {
    std::mutex mutex;
    std::condition_variable cond;
    bool running = false;
    bool finished = false;
    bool inFinish = false;
    bool exited = false;
    bool joinable = false;
    bool adopted = false;
    int returnCode = 0;
    Priority priority = InheritPriority;
    std::atomic<QualityOfService> serviceLevel{QualityOfService::Auto};
    uint stackSize = 0;
    std::atomic<bool> interruption{false};
    pthread_t handle{};
    QtPrivate::ThreadData *td = nullptr;
};

namespace QtPrivate {

QThread *ThreadAccess::adopt(ThreadData *td) { return new QThread(td, 0); }

void ThreadAccess::destroyAdopted(QThread *thread) { delete thread; }

ThreadData *ThreadAccess::data(const QThread *thread) { return thread->m_d->td; }

void ThreadAccess::adoptedThreadExited(QThread *thread) {
    auto &d = *thread->m_d;
    {
        std::lock_guard<std::mutex> lk(d.mutex);
        d.running = false;
        d.finished = true;
    }
    d.cond.notify_all();
}

// The QThread cannot be destroyed while the thread runs, so `self` stays valid until the end.
void *ThreadAccess::threadMain(void *p) {
    auto *self = static_cast<QThread *>(p);
    const std::shared_ptr<QThread::Data> d = self->m_d;
    ThreadData *td = d->td;
    ThreadData::bindCurrent(td);
    applyPriority(pthread_self(), d->priority);

    // Finishes the thread when run() returns, and also when terminate() cancels it: the C++ library unwinds the
    // stack of a cancelled thread, which runs this destructor.
    struct Finish {
        QThread *self;
        const std::shared_ptr<QThread::Data> &d;
        ThreadData *td;
        ~Finish() {
            {
                std::lock_guard<std::mutex> lk(d->mutex);
                d->inFinish = true;
            }
            self->finished();
            // Objects scheduled with deleteLater() die with the thread.
            td->dispatcher.sendPosted(nullptr, QEvent::DeferredDelete);
            eventDispatcherFinished(td);
            td->clearStorage();
            ThreadData::bindCurrent(nullptr);
            {
                std::lock_guard<std::mutex> lk(d->mutex);
                d->running = false;
                d->finished = true;
                d->inFinish = false;
            }
            d->cond.notify_all();
        }
    } finish{self, d, td};

    eventDispatcherStarting(td);
    self->started();
    self->run();
    return nullptr;
}

} // namespace QtPrivate

namespace {

class FunctorThread : public QThread {
public:
    explicit FunctorThread(std::function<void()> body) : m_body(std::move(body)) {}

protected:
    void run() override { m_body(); }

private:
    std::function<void()> m_body;
};

} // namespace

/*!
    Constructs a thread object with the given \a parent. The thread is not started; call
    start().
*/
QThread::QThread(QObject *parent) : QObject(parent), m_d(std::make_shared<Data>()) {
    m_d->td = new QtPrivate::ThreadData;
    m_d->td->thread.store(this);
}

QThread::QThread(QtPrivate::ThreadData *adopted, int) : QObject(nullptr), m_d(std::make_shared<Data>()) {
    m_d->td = adopted;
    m_d->adopted = true;
    m_d->running = true;
    // The thread data owns this object, so the object holds no reference to it.
    QtPrivate::Access::d(this).ownsThreadRef = false;
    adopted->release();
}

/*!
    Destroys the thread object. If the thread is still running, this prints a message and
    aborts the process, so call quit() or exit() and wait() first. A thread that is in
    the middle of finishing is waited for.
*/
QThread::~QThread() {
    Data &d = *m_d;
    if (d.adopted)
        return;
    std::unique_lock<std::mutex> lk(d.mutex);
    if (d.inFinish && d.td != QtPrivate::ThreadData::current())
        d.cond.wait(lk, [&d] { return !d.running; });
    if (d.running) {
        lk.unlock();
        qFatal("QThread: Destroyed while thread is still running");
    }
    const bool join = d.joinable;
    d.joinable = false;
    lk.unlock();
    if (join) {
        pthread_join(d.handle, nullptr);
        QtPrivate::releaseAttributes(d.handle);
    }
    d.td->thread.store(nullptr);
    d.td->release();
}

/*!
    Returns the thread handle of the calling thread, an opaque value that identifies the
    thread. On Linux it is the \c pthread_t.

    \sa currentThread()
*/
Qt::HANDLE QThread::currentThreadId() noexcept {
    // Qt::HANDLE is a pointer type, as in Qt, so the thread id has to be cast.
    return reinterpret_cast<Qt::HANDLE>(pthread_self()); // NOLINT(performance-no-int-to-ptr)
}

/*!
    Returns the QThread object that stands for the calling thread. For a thread that was not
    started by QThread, the object is created the first time the thread uses Nt.

    \sa currentThreadId(), isMainThread()
*/
QThread *QThread::currentThread() { return QtPrivate::ThreadData::current()->thread.load(); }

/*!
    Returns the number of threads the machine can run at the same time: the number of
    processors the process may use. Returns 1 if that cannot be determined.
*/
int QThread::idealThreadCount() noexcept {
    int n = 0;
#ifdef __linux__
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof set, &set) == 0)
        n = CPU_COUNT(&set);
#endif
    if (n < 1)
        n = static_cast<int>(std::thread::hardware_concurrency());
    return std::max(n, 1);
}

/*!
    Yields execution of the current thread to another runnable thread, if any.
*/
void QThread::yieldCurrentThread() { sched_yield(); }

/*!
    Returns \c true if the calling thread is the main thread: the thread of the QCoreApplication
    object, or, without one, the first thread that used Nt.

    \since 6.4
*/
bool QThread::isMainThread() {
    if (QCoreApplication *app = QCoreApplication::instance())
        return app->thread() == currentThread();
    return QtPrivate::ThreadData::current() == QtPrivate::ThreadData::mainThread();
}

/*!
    Returns \c true if this object stands for the calling thread; otherwise returns \c false.

    \since 6.8
    \sa currentThread()
*/
bool QThread::isCurrentThread() const noexcept { return QThread::currentThread() == this; }

/*!
    Sets the priority of the running thread to \a priority. It does nothing and prints a
    warning if the thread is not running, and \c InheritPriority is ignored.

    \sa priority(), start()
*/
void QThread::setPriority(Priority priority) {
    if (priority == InheritPriority) {
        qWarning("QThread::setPriority: Argument cannot be InheritPriority");
        return;
    }
    Data &d = *m_d;
    std::lock_guard<std::mutex> lk(d.mutex);
    if (!d.running) {
        qWarning("QThread::setPriority: Cannot set priority, thread is not running");
        return;
    }
    d.priority = priority;
    if (!d.adopted)
        QtPrivate::applyPriority(d.handle, priority);
}

/*!
    Returns the priority the thread was started with or last given by setPriority(), which is
    \c InheritPriority for a thread that was started without one.

    \sa setPriority(), start()
*/
QThread::Priority QThread::priority() const {
    std::lock_guard<std::mutex> lk(m_d->mutex);
    return m_d->priority;
}

/*!
    \since 6.9
    Sets the service level of the thread to \a serviceLevel, which tells the system what the thread is for.

    \sa serviceLevel()
*/
void QThread::setServiceLevel(QualityOfService serviceLevel) { m_d->serviceLevel.store(serviceLevel); }

/*!
    \since 6.9
    Returns the service level of the thread, \c QualityOfService::Auto unless setServiceLevel() changed it.
*/
QThread::QualityOfService QThread::serviceLevel() const { return m_d->serviceLevel.load(); }

/*!
    Ends the thread at once, or at its next cancellation point if termination is enabled: a sleep, a wait on a
    condition or a blocking read. The thread does not get to finish its work, so locks may stay locked and data
    half written; use it only when nothing else works, and prefer requestInterruption() or quit(). Call wait()
    afterward. A thread that was not started by QThread is not ended.

    \sa setTerminationEnabled(), wait()
*/
void QThread::terminate() {
#if defined(__ZEPHYR__) || defined(__ANDROID__) || defined(_WIN32)
    // winpthreads cannot cancel a thread that is blocked in a call of Windows.
    qWarning("QThread::terminate: not supported on this platform");
#else
    std::lock_guard<std::mutex> lk(m_d->mutex);
    if (!m_d->running || m_d->adopted || m_d->inFinish)
        return;
    pthread_cancel(m_d->handle);
#endif
}

/*!
    Enables or disables terminate() for the calling thread as \a enabled says. While it is disabled, a request to
    terminate waits until it is enabled again. Call it from the thread itself, around work that must not be cut
    short.

    \sa terminate()
*/
void QThread::setTerminationEnabled(bool enabled) {
#if !defined(__ZEPHYR__) && !defined(__ANDROID__)
    pthread_setcancelstate(enabled ? PTHREAD_CANCEL_ENABLE : PTHREAD_CANCEL_DISABLE, nullptr);
#else
    (void)enabled;
#endif
}

/*!
    Returns \c true if the thread has finished, that is, it ran and has completed. A thread
    that was never started, and a thread that is running, is not finished.

    \sa isRunning()
*/
bool QThread::isFinished() const {
    std::lock_guard<std::mutex> lk(m_d->mutex);
    return m_d->finished;
}

/*!
    Returns \c true if the thread is running, including while it is finishing.

    \sa isFinished()
*/
bool QThread::isRunning() const {
    std::lock_guard<std::mutex> lk(m_d->mutex);
    return m_d->running;
}

/*!
    Requests that the thread stop what it is doing. Nothing happens unless the thread's code
    polls isInterruptionRequested() and returns. The request is cleared when the thread is
    started again. It is safe to call from any thread.

    \sa isInterruptionRequested()
*/
void QThread::requestInterruption() {
    std::lock_guard<std::mutex> lk(m_d->mutex);
    if (!m_d->running || m_d->finished || m_d->inFinish)
        return;
    m_d->interruption.store(true);
}

/*!
    Returns \c true if requestInterruption() was called for this thread since it started.
    Long-running code in the thread should poll this and return soon after it becomes true.

    \sa requestInterruption()
*/
bool QThread::isInterruptionRequested() const { return m_d->interruption.load(); }

/*!
    Sets the maximum stack size of the thread to \a stackSize bytes, if that is not 0. The
    size is used the next time the thread is started; a running thread is not affected. A
    value below the system minimum is raised to it.

    \sa stackSize()
*/
void QThread::setStackSize(uint stackSize) {
    std::lock_guard<std::mutex> lk(m_d->mutex);
    m_d->stackSize = stackSize;
}

/*!
    Returns the stack size set with setStackSize(), or 0 for the system default.

    \sa setStackSize()
*/
uint QThread::stackSize() const {
    std::lock_guard<std::mutex> lk(m_d->mutex);
    return m_d->stackSize;
}

/*!
    Returns the number of event loops that are running in the thread, counting nested ones.
    It is 0 when the thread is not in an event loop.

    \sa exec(), QEventLoop::exec()
*/
int QThread::loopLevel() const { return m_d->td->dispatcher.loopLevel(); }

/*!
    Returns the event dispatcher of the thread: the one that setEventDispatcher() installed, or else a handle onto
    Nt's own dispatcher, which is created on first use and lives as long as the thread data does, so it can be
    asked for before the thread is started.

    \since 6.0
    \sa QAbstractEventDispatcher::instance()
*/
QAbstractEventDispatcher *QThread::eventDispatcher() const {
    return QAbstractEventDispatcher::instance(const_cast<QThread *>(this));
}

/*!
    \since 5.0
    Installs \a eventDispatcher as the event dispatcher of the thread, which then owns it. It is only installed
    while the thread is not running and has no event dispatcher yet, such as one that eventDispatcher() created;
    the dispatcher is moved to the thread, so it must not have a parent.

    The thread calls its QAbstractEventDispatcher::startingUp() when it starts, and its
    QAbstractEventDispatcher::closingDown() when it finishes, before it deletes it. A thread that is started
    again uses Nt's own event dispatcher unless another one is installed.

    \sa eventDispatcher(), QCoreApplication::setEventDispatcher()
*/
void QThread::setEventDispatcher(QAbstractEventDispatcher *eventDispatcher) {
    if (isRunning()) {
        qWarning("QThread::setEventDispatcher: An event dispatcher has already been created for this thread");
        return;
    }
    QtPrivate::installEventDispatcher(this, m_d->td, eventDispatcher, "QThread::setEventDispatcher");
}

QThread *QThread::createImpl(std::function<void()> body) { return new FunctorThread(std::move(body)); }

/*!
    Begins execution of the thread by calling run(), with the given \a priority, which defaults
    to inheriting the priority of the creating thread. The started() signal is emitted from
    the new thread first. Does nothing if the thread is already running. A thread that has
    finished can be started again.

    \sa run(), wait(), setPriority()
*/
void QThread::start(Priority priority) {
    Data &d = *m_d;
    std::unique_lock<std::mutex> lk(d.mutex);
    if (d.adopted)
        return;
    if (d.inFinish) {
        if (d.td == QtPrivate::ThreadData::current())
            return;
        d.cond.wait(lk, [&d] { return !d.running; });
    }
    if (d.running)
        return;
    if (d.joinable) {
        const pthread_t old = d.handle;
        d.joinable = false;
        lk.unlock();
        pthread_join(old, nullptr);
        QtPrivate::releaseAttributes(old);
        lk.lock();
        if (d.running)
            return;
    }

    d.running = true;
    d.finished = false;
    d.exited = false;
    d.returnCode = 0;
    d.priority = priority;
    d.interruption.store(false);
    d.td->quitNow.store(false);

    QtPrivate::reapDetachedThreads();
    auto *attr = new pthread_attr_t;
    pthread_attr_init(attr);
    QtPrivate::applyStackSize(attr, d.stackSize);
    const int err = pthread_create(&d.handle, attr, &QtPrivate::ThreadAccess::threadMain, this);
    if (err == 0) {
        QtPrivate::keepAttributes(d.handle, attr, false);
    } else {
        pthread_attr_destroy(attr);
        delete attr;
    }
    if (err != 0) {
        d.running = false;
        lk.unlock();
        qWarning("QThread::start: Thread creation error: %s", std::strerror(err));
        return;
    }
    d.joinable = true;
}

/*!
    The starting point of the thread. After start() calls it, the thread runs exec() and so
    handles the events of the objects that live in it. Reimplement it to run other code; when
    it returns, the thread ends.

    \sa exec(), start()
*/
void QThread::run() { exec(); }

/*!
    Enters the thread's event loop and waits until exit() or quit() is called, then returns the
    code passed to exit(). If exit() was called before exec(), it returns at once. Call it
    from run() only.

    \sa quit(), exit(), loopLevel()
*/
int QThread::exec() {
    Data &d = *m_d;
    {
        std::lock_guard<std::mutex> lk(d.mutex);
        d.td->quitNow.store(false);
        if (d.exited) {
            d.exited = false;
            return d.returnCode;
        }
    }
    QEventLoop loop;
    int code = loop.exec();
    std::lock_guard<std::mutex> lk(d.mutex);
    if (d.exited)
        code = d.returnCode;
    d.exited = false;
    return code;
}

/*!
    Tells the thread's event loops to exit with the return code \a retcode, so that exec()
    returns it. After that run() usually returns and the thread finishes. Does nothing if the
    thread is not running. A call that arrives before the thread has entered exec() makes
    exec() return at once, so it is safe to call right after start().

    \sa quit(), exec()
*/
void QThread::exit(int retcode) {
    Data &d = *m_d;
    std::lock_guard<std::mutex> lk(d.mutex);
    if (!d.running)
        return;
    d.exited = true;
    d.returnCode = retcode;
    d.td->quitNow.store(true);
    d.td->dispatcher.exitAll(retcode);
}

/*!
    Tells the thread's event loop to exit with return code 0. This is the same as calling
    exit(0).

    \sa exit()
*/
void QThread::quit() { exit(0); }

/*!
    Blocks the calling thread until the thread has finished, or until \a deadline has passed.
    Returns \c true if the thread finished or was never started, and \c false if the deadline
    expired. Returns \c false at once, with a warning, if a thread waits for itself. A thread
    that has finished has already emitted finished() when this returns.

    \sa isFinished(), start()
*/
bool QThread::wait(QDeadlineTimer deadline) {
    Data &d = *m_d;
    std::unique_lock<std::mutex> lk(d.mutex);
    if (d.running && d.td == QtPrivate::ThreadData::current()) {
        qWarning("QThread::wait: Thread tried to wait on itself");
        return false;
    }
    while (d.running) {
        if (deadline.isForever()) {
            d.cond.wait(lk);
        } else {
            if (deadline.hasExpired())
                return false;
            d.cond.wait_until(lk, deadline.timePoint());
        }
    }
    return true;
}

/*!
    \overload
    Waits for at most \a time milliseconds. A value of \c ULONG_MAX waits until the thread
    finishes.
*/
bool QThread::wait(unsigned long time) {
    if (time == ULONG_MAX)
        return wait(QDeadlineTimer(QDeadlineTimer::Forever));
    return wait(QDeadlineTimer(static_cast<qint64>(time)));
}

/*!
    Blocks the calling thread for \a secs seconds.

    \sa msleep(), usleep()
*/
void QThread::sleep(unsigned long secs) { sleep(std::chrono::seconds(static_cast<std::chrono::seconds::rep>(secs))); }

/*!
    Blocks the calling thread for \a msecs milliseconds.

    \sa sleep(), usleep()
*/
void QThread::msleep(unsigned long msecs) {
    sleep(std::chrono::milliseconds(static_cast<std::chrono::milliseconds::rep>(msecs)));
}

/*!
    Blocks the calling thread for \a usecs microseconds.

    \sa sleep(), msleep()
*/
void QThread::usleep(unsigned long usecs) {
    sleep(std::chrono::microseconds(static_cast<std::chrono::microseconds::rep>(usecs)));
}

/*!
    \overload
    Blocks the calling thread for \a nsecs nanoseconds.

    \since 6.6
*/
void QThread::sleep(std::chrono::nanoseconds nsecs) {
    if (nsecs.count() <= 0)
        return;
    const auto secs = std::chrono::duration_cast<std::chrono::seconds>(nsecs);
    timespec ts{};
    ts.tv_sec = static_cast<time_t>(secs.count());
    ts.tv_nsec = static_cast<long>((nsecs - secs).count());
    timespec rest{};
    while (nanosleep(&ts, &rest) == -1 && errno == EINTR)
        ts = rest;
}

#include "moc_qthread.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
