// MIT License - see LICENSE
#pragma once

#include <QtTaskTree/qtasktree.h>

namespace QtTaskTree {

/*!
    \class QtTaskTree::QBarrier
    \inmodule NtTaskTree
    \brief The QBarrier class is a task that waits until it has been advanced a number of times.

    advance() has to be called limit() times, once unless setLimit() changes that, and the barrier then finishes with
    success. stopWithResult() finishes it at once.

    Most recipes use a QStoredBarrier, which can be advanced by one handler while a barrierAwaiterTask() waits for it:

    \code
    const QStoredBarrier barrier;
    const auto onSetup = [barrier](QProcess &process) {
        process.setProgram("server");
        QObject::connect(&process, &QProcess::readyReadStandardOutput, barrier.activeStorage(), &QBarrier::advance);
    };
    const Group recipe {
        barrier,
        parallel,
        QProcessTask(onSetup),
        Group { barrierAwaiterTask(barrier), clientTask }
    };
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QStartedBarrier, QtTaskTree::When
*/
class QBarrier : public QObject {
    Q_OBJECT
public:
    explicit QBarrier(QObject *parent = nullptr);

    void setLimit(qsizetype value);
    qsizetype limit() const;

    void start();
    void advance();
    void stopWithResult(QtTaskTree::DoneResult result);

    bool isRunning() const;
    qsizetype current() const;
    std::optional<QtTaskTree::DoneResult> result() const;

signals:
    /*!
        This signal is emitted when the barrier has finished with \a result.
    */
    void done(QtTaskTree::DoneResult result) { emitSignal(&QBarrier::done, result); }

private:
    qsizetype m_limit = 1;
    qsizetype m_current = -1;
    std::optional<QtTaskTree::DoneResult> m_result;
};

/*!
    \class QtTaskTree::QStartedBarrier
    \inmodule NtTaskTree
    \brief The QStartedBarrier class is a QBarrier that is running from the start.

    It is what a QStoredBarrier holds, so that a handler can advance it before any task waits for it.

    \differences
    None are known.
    \enddifferences

    \since 6.11
*/
class QStartedBarrier final : public QBarrier {
    Q_OBJECT
public:
    explicit QStartedBarrier(QObject *parent = nullptr);
    explicit QStartedBarrier(qsizetype limit, QObject *parent = nullptr);
};

/*!
    A task that runs a QBarrier.
*/
using QBarrierTask = QCustomTask<QBarrier>;
/*!
    A Storage of a QStartedBarrier, to advance in one handler while barrierAwaiterTask() waits.
*/
using QStoredBarrier = Storage<QStartedBarrier>;
/*!
    The type of the function that makes the first task of a When element. That task has to advance the barrier.
*/
using BarrierKickerGetter = std::function<ExecutableItem(const QStoredBarrier &)>;

/*!
    \fn ExecutableItem QtTaskTree::barrierAwaiterTask(const QStoredBarrier &storedBarrier)

    Returns a task that waits until the barrier in \a storedBarrier has finished, and reports its result. It finishes at
    once if the barrier has.

    \since 6.11
*/
ExecutableItem barrierAwaiterTask(const QStoredBarrier &storedBarrier);

/*!
    \class QtTaskTree::When
    \inmodule NtTaskTree
    \brief The When class delays a Do body until a task that runs beside it gives a sign.

    A task such as a server has to run while others use it, and they have to wait until it is ready:

    \code
    const Group recipe {
        When (QProcessTask(onServerSetup), &QProcess::started) >> Do {
            clientTask
        }
    };
    \endcode

    \differences
    If the first task succeeds without giving the sign, the body waits until something else ends the group. Qt does not
    document this case.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QBarrier, QtTaskTree::Do
*/
class When {
public:
    explicit When(const BarrierKickerGetter &kicker, WorkflowPolicy policy = WorkflowPolicy::StopOnError);
    /*!
        Constructs an element that starts \a customTask, and the body when the task object emits \a signal. The task and
        the body run in a parallel group with \a policy.
    */
    template <typename Task, typename Adapter, typename Deleter, typename Signal>
    explicit When(const QCustomTask<Task, Adapter, Deleter> &customTask, Signal signal,
                  WorkflowPolicy policy = WorkflowPolicy::StopOnError)
        : When(BarrierKickerGetter([customTask, signal](const QStoredBarrier &barrier) -> ExecutableItem {
                   return customTask.prepared([signal, barrier](Task &task) {
                       QObject::connect(&task, signal, barrier.activeStorage(), &QBarrier::advance);
                   });
               }),
               policy) {}

private:
    friend Group operator>>(const When &whenItem, const Do &doItem);

    BarrierKickerGetter m_kicker;
    WorkflowPolicy m_policy;
};

/*!
    \fn Group QtTaskTree::operator>>(const When &whenItem, const Do &doItem)

    Returns the group that runs the task of \a whenItem and, after its sign, the body \a doItem.

    \since 6.11
*/
Group operator>>(const When &whenItem, const Do &doItem);

} // namespace QtTaskTree
