// MIT License - see LICENSE
#pragma once

#include <QtConcurrent/qtconcurrentrun.h>
#include <QtCore/qfuturewatcher.h>
#include <QtCore/qpointer.h>
#include <QtCore/qthreadpool.h>
#include <QtTaskTree/qtasktree.h>

namespace QtTaskTree {

/*!
    \class QtTaskTree::QThreadFunctionBase
    \inmodule NtTaskTree
    \brief The QThreadFunctionBase class is the base of QThreadFunction.

    \differences
    syncAll() is called by the destructor of QCoreApplication, so there is no need to.
    \enddifferences

    \since 6.11
*/
class QThreadFunctionBase : public QObject {
    Q_OBJECT
public:
    static void syncAll();

signals:
    /*!
        This signal is emitted when the function has finished: with the \a result DoneResult::Error if its future was
        canceled or it threw an exception, and otherwise with success.
    */
    void done(QtTaskTree::DoneResult result) { emitSignal(&QThreadFunctionBase::done, result); }

protected:
    /*!
        \internal
    */
    explicit QThreadFunctionBase(QObject *parent);
    /*!
        \internal
        Waits for \a future now, or in syncAll() if \a later and this is the main thread.
    */
    static void finalize(const QFuture<void> &future, bool later);
};

/*!
    \class QtTaskTree::QThreadFunction
    \inmodule NtTaskTree
    \brief The QThreadFunction class runs a function in a thread pool as a task.

    \code
    const auto onSetup = [](QThreadFunction<int> &task) { task.setThreadFunctionData(countLines, "file.txt"); };
    const auto onDone = [](const QThreadFunction<int> &task) { qDebug() << task.result(); };
    const Group recipe { QThreadFunctionTask<int>(onSetup, onDone) };
    \endcode

    The function runs with QtConcurrent::run(). It may take a \c{QPromise<ResultType> &} first, to report several
    results, to find out that the task was canceled, and to fail, with \c{promise.future().cancel()}.

    If the object is destroyed while the function runs, the future is canceled. A function cannot be stopped from
    outside, so it goes on in the background until it returns.

    \differences
    The functions that give results are absent for a \a ResultType of \c void.
    \enddifferences

    \since 6.11
*/
template <typename ResultType> class QThreadFunction : public QThreadFunctionBase {
public:
    /*!
        Constructs an object with the given \a parent and no function.
    */
    explicit QThreadFunction(QObject *parent = nullptr) : QThreadFunctionBase(parent) {
        connect(&m_watcher, &QFutureWatcherBase::finished, this, [this] {
            m_done = true;
            emit done(m_watcher.isCanceled() ? DoneResult::Error : DoneResult::Success);
        });
    }
    /*!
        Destroys the object. If its function is running, its future is canceled; see setAutoDelayedSync() for whether
        the destructor waits.
    */
    ~QThreadFunction() override {
        if (!m_started || m_done || m_watcher.isFinished())
            return;
        m_watcher.cancel();
        finalize(QFuture<void>(m_watcher.future()), m_autoDelayedSync);
    }

    /*!
        Sets the \a function that start() runs, with copies of \a args.
    */
    template <typename Function, typename... Args> void setThreadFunctionData(Function &&function, Args &&...args) {
        m_run = [function = std::decay_t<Function>(std::forward<Function>(function)),
                 arguments = std::tuple<std::decay_t<Args>...>(std::forward<Args>(args)...)](QThreadPool *pool) {
            return std::apply([&](const auto &...a) { return QtConcurrent::run(pool, function, a...); }, arguments);
        };
    }

    /*!
        Sets the \a pool that the function runs in. \c nullptr, the default, is the global pool.
    */
    void setThreadPool(QThreadPool *pool) { m_pool = pool; }
    /*!
        Returns the pool that the function runs in, or \c nullptr for the global one.
    */
    QThreadPool *threadPool() const { return m_pool; }

    /*!
        Sets whether the destructor leaves a running function alone, to be waited for by syncAll(), if \a on is \c true,
        or waits itself. It is \c true by default, and has no effect outside of the main thread, where the destructor
        waits.
    */
    void setAutoDelayedSync(bool on) { m_autoDelayedSync = on; }
    /*!
        Returns whether the destructor leaves a running function alone.
    */
    bool isAutoDelayedSync() const { return m_autoDelayedSync; }

    /*!
        Starts the function. It does nothing but print a warning if the function runs already, and reports an error if
        there is none.
    */
    void start() {
        if (m_started && !m_done) {
            qWarning("QThreadFunction::start: The function is running already");
            return;
        }
        m_done = false;
        m_started = static_cast<bool>(m_run);
        if (m_started) {
            m_watcher.setFuture(m_run(m_pool));
        } else {
            qWarning("QThreadFunction::start: There is no function to run");
            emit done(DoneResult::Error);
        }
    }

    /*!
        Returns \c true if the function has finished.
    */
    bool isDone() const { return m_done; }
    /*!
        Returns \c true if there is a result.
    */
    bool isResultAvailable() const { return m_watcher.future().isValid() && m_watcher.future().resultCount() > 0; }

    /*!
        Returns the future of the function.
    */
    QFuture<ResultType> future() const { return m_watcher.future(); }
    /*!
        Returns the watcher of the function, for its progress signals.
    */
    QFutureWatcher<ResultType> *futureWatcher() { return &m_watcher; }
    /*!
        \overload
    */
    const QFutureWatcher<ResultType> *futureWatcher() const { return &m_watcher; }

    /*!
        Returns the first result, waiting for it if necessary.

        \sa isResultAvailable()
    */
    template <typename T = ResultType, typename = std::enable_if_t<!std::is_void_v<T>>> T result() const {
        return m_watcher.future().result();
    }
    /*!
        Returns the result at \a index, waiting for it if necessary.
    */
    template <typename T = ResultType, typename = std::enable_if_t<!std::is_void_v<T>>> T resultAt(int index) const {
        return m_watcher.future().resultAt(index);
    }
    /*!
        Returns all results, waiting for them if necessary.
    */
    template <typename T = ResultType, typename = std::enable_if_t<!std::is_void_v<T>>> QList<T> results() const {
        return m_watcher.future().results();
    }
    /*!
        Moves the first result out of the future and returns it.
    */
    template <typename T = ResultType, typename = std::enable_if_t<!std::is_void_v<T>>> T takeResult() const {
        return m_watcher.future().takeResult();
    }

private:
    QFutureWatcher<ResultType> m_watcher;
    std::function<QFuture<ResultType>(QThreadPool *)> m_run;
    QThreadPool *m_pool = nullptr;
    bool m_autoDelayedSync = true;
    bool m_started = false;
    bool m_done = false;
};

/*!
    A task that runs a function in a thread pool.
*/
template <typename ResultType> using QThreadFunctionTask = QCustomTask<QThreadFunction<ResultType>>;

} // namespace QtTaskTree
