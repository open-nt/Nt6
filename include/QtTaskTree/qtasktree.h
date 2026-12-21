// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qfuture.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

#include <chrono>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

/*!
    \namespace QtTaskTree
    \inmodule NtTaskTree
    \brief The QtTaskTree namespace holds the classes, elements and functions of Nt TaskTree.

    A recipe is a Group of elements: tasks such as QProcessTask or QTimeoutTask, nested groups, and elements that say
    how the group runs them. A QTaskTree runs a recipe. See \l{nt-tasktree.html}{Using Nt TaskTree} for a guide.

    \code
    using namespace QtTaskTree;

    const Group recipe {
        parallel,
        QProcessTask([](QProcess &process) { process.setProgram("make"); }),
        timeoutTask(std::chrono::seconds(1), DoneResult::Success)
    };
    \endcode

    \differences
    The module is a technology preview in Qt 6.11, so its API may still change there.
    \enddifferences

    \sa QtTaskTree::QTaskTree, QtTaskTree::Group
*/
namespace QtTaskTree {
Q_NAMESPACE

/*!
    \enum QtTaskTree::WorkflowPolicy

    This enum says how a Group reacts to the results of its children, and what it reports itself. When a group stops,
    its running children are canceled and those that have not started are skipped.

    \value StopOnError The first error stops the group, which reports an error. Otherwise, and when it is empty, it
           reports success. This is the default.
    \value ContinueOnError All children run. The group reports an error if any of them failed, otherwise, and when it
           is empty, success.
    \value StopOnSuccess The first success stops the group, which reports success. Otherwise, and when it is empty, it
           reports an error.
    \value ContinueOnSuccess All children run. The group reports success if any of them succeeded, otherwise, and when
           it is empty, an error.
    \value StopOnSuccessOrError The first child that finishes stops the group, which reports the result of that child.
           An empty group reports an error.
    \value FinishAllAndSuccess All children run, and the group reports success whatever their results.
    \value FinishAllAndError All children run, and the group reports an error whatever their results.
*/
enum class WorkflowPolicy {
    StopOnError,
    ContinueOnError,
    StopOnSuccess,
    ContinueOnSuccess,
    StopOnSuccessOrError,
    FinishAllAndSuccess,
    FinishAllAndError
};
Q_ENUM_NS(WorkflowPolicy)

/*!
    \enum QtTaskTree::SetupResult

    This enum is what a setup handler returns. A handler that returns nothing means \c Continue.

    \value Continue The task or group starts.
    \value StopWithSuccess The task, or the children of the group, are skipped, and it reports success.
    \value StopWithError The task, or the children of the group, are skipped, and it reports an error.
*/
enum class SetupResult { Continue, StopWithSuccess, StopWithError };
Q_ENUM_NS(SetupResult)

/*!
    \enum QtTaskTree::DoneResult

    This enum is the result that a task reports, and that a done handler may return to replace it.

    \value Success The task succeeded.
    \value Error The task failed.
*/
enum class DoneResult { Success, Error };
Q_ENUM_NS(DoneResult)

/*!
    \enum QtTaskTree::DoneWith

    This enum tells a done handler, and those connected to QTaskTree::done(), how the task, group or tree ended.

    \value Success It succeeded.
    \value Error It failed.
    \value Cancel It was canceled, by QTaskTree::cancel() or because a group around it stopped.
*/
enum class DoneWith { Success, Error, Cancel };
Q_ENUM_NS(DoneWith)

/*!
    \enum QtTaskTree::CallDoneFlag

    This enum says for which ends a done handler is called.

    \value Never The handler is never called.
    \value OnSuccess The handler is called after success.
    \value OnError The handler is called after an error.
    \value OnCancel The handler is called when the task or group is canceled.
    \value Always The handler is called in all three cases.
*/
enum class CallDoneFlag { Never = 0, OnSuccess = 1 << 0, OnError = 1 << 1, OnCancel = 1 << 2, Always = 7 };
Q_DECLARE_FLAGS(CallDone, CallDoneFlag)
Q_FLAG_NS(CallDone)
Q_DECLARE_OPERATORS_FOR_FLAGS(CallDone)

class Do;
class ExecutableItem;
class For;
class Group;
class GroupItem;
class Iterator;
class QTaskInterface;
class QTaskTree;
class When;
template <typename StorageStruct> class Storage;

/*!
    A list of the elements of a group.
*/
using GroupItems = QList<GroupItem>;

} // namespace QtTaskTree

// What the templates below share with the library. Not part of the API.
namespace QtTaskTreePrivate {

using QtTaskTree::CallDone;
using QtTaskTree::CallDoneFlag;
using QtTaskTree::DoneResult;
using QtTaskTree::DoneWith;
using QtTaskTree::SetupResult;

struct Engine;
struct Item;
using ItemPtr = std::shared_ptr<const Item>;

struct StorageData {
    std::function<void *()> create;
    void (*destroy)(void *) = nullptr;
};

// The elements of one run of a list iterator.
struct Range {
    qsizetype size = 0;
    std::function<const void *(qsizetype)> at;
};

struct IteratorData {
    // The number of iterations, if the recipe alone tells.
    std::optional<qsizetype> count;
    // At most one of these; without a count or either of them the iteration never ends.
    std::function<bool(qsizetype)> condition;
    std::function<Range()> range;
};

struct TaskHandler {
    std::function<void *()> create;
    void (*destroy)(void *) = nullptr;
    std::function<SetupResult(void *)> setup;
    std::function<void(void *, QtTaskTree::QTaskInterface *)> start;
    std::function<DoneResult(const void *, DoneWith)> done;
    CallDone callDone = CallDoneFlag::Always;
};

ItemPtr taskItem(const TaskHandler &handler);

// The instance of the storage or the iterator that belongs to the handler which runs now.
void *activeStorage(const StorageData *data);
qsizetype activeIteration(const IteratorData *data);
const void *activeElement(const IteratorData *data);

constexpr DoneResult toDoneResult(DoneWith result) {
    return result == DoneWith::Success ? DoneResult::Success : DoneResult::Error;
}
constexpr DoneWith toDoneWith(DoneResult result) {
    return result == DoneResult::Success ? DoneWith::Success : DoneWith::Error;
}
inline bool callsDone(CallDone callDone, DoneWith result) {
    return callDone.testFlag(result == DoneWith::Success ? CallDoneFlag::OnSuccess
                             : result == DoneWith::Error ? CallDoneFlag::OnError
                                                         : CallDoneFlag::OnCancel);
}

template <typename> inline constexpr bool alwaysFalse = false;

template <typename Handler, typename... Args> SetupResult callSetup(Handler &handler, Args &&...args) {
    using Result = std::invoke_result_t<Handler &, Args...>;
    static_assert(std::is_void_v<Result> || std::is_same_v<Result, SetupResult>,
                  "A setup handler returns void or QtTaskTree::SetupResult");
    if constexpr (std::is_void_v<Result>) {
        std::invoke(handler, std::forward<Args>(args)...);
        return SetupResult::Continue;
    } else {
        return std::invoke(handler, std::forward<Args>(args)...);
    }
}

template <typename Handler, typename... Args>
DoneResult callDoneWith(DoneWith result, Handler &handler, Args &&...args) {
    using Result = std::invoke_result_t<Handler &, Args...>;
    static_assert(std::is_void_v<Result> || std::is_same_v<Result, DoneResult>,
                  "A done handler returns void or QtTaskTree::DoneResult");
    if constexpr (std::is_void_v<Result>) {
        std::invoke(handler, std::forward<Args>(args)...);
        return toDoneResult(result);
    } else {
        return std::invoke(handler, std::forward<Args>(args)...);
    }
}

template <typename Handler> std::function<SetupResult()> groupSetup(Handler &&handler) {
    static_assert(std::is_invocable_v<std::decay_t<Handler> &>, "A group setup handler takes no arguments");
    return [handler = std::forward<Handler>(handler)]() mutable { return callSetup(handler); };
}

template <typename Handler> std::function<DoneResult(DoneWith)> groupDone(Handler &&handler) {
    using H = std::decay_t<Handler>;
    if constexpr (std::is_same_v<H, DoneResult>) {
        return [handler](DoneWith) { return handler; };
    } else if constexpr (std::is_invocable_v<H &, DoneWith>) {
        return [handler = std::forward<Handler>(handler)](DoneWith result) mutable {
            return callDoneWith(result, handler, result);
        };
    } else {
        static_assert(std::is_invocable_v<H &>, "A group done handler takes a QtTaskTree::DoneWith, or nothing");
        return [handler = std::forward<Handler>(handler)](DoneWith result) mutable {
            return callDoneWith(result, handler);
        };
    }
}

// The class that a signal, a pointer to a member function, belongs to.
template <typename Signal> struct SignalObject;
template <typename Class, typename Result, typename... Args> struct SignalObject<Result (Class::*)(Args...)> {
    using Object = Class;
};

// Connects what a task waits for to the interface; false if that cannot be.
using Connector = std::function<bool(QtTaskTree::QTaskInterface *)>;

} // namespace QtTaskTreePrivate

namespace QtTaskTree {

/*!
    \class QtTaskTree::QTaskInterface
    \inmodule NtTaskTree
    \brief The QTaskInterface class is what a task adapter reports the end of its task to.

    An adapter, the second template argument of QCustomTask, gets the task and a QTaskInterface. It starts the task and
    calls reportDone() when the task has finished:

    \code
    class TimerAdapter {
    public:
        void operator()(QTimer *task, QTaskInterface *iface) {
            QObject::connect(task, &QTimer::timeout, iface, [iface] { iface->reportDone(DoneResult::Success); });
            task->start();
        }
    };
    using TimerTask = QCustomTask<QTimer, TimerAdapter>;
    \endcode

    \differences
    Only the first call of reportDone() counts. In Nt the call may come from the adapter itself, before it returns.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QCustomTask, QtTaskTree::QDefaultTaskAdapter
*/
class QTaskInterface : public QObject {
    Q_OBJECT
public:
    QTaskInterface();
    ~QTaskInterface() override;

    void reportDone(QtTaskTree::DoneResult result);

signals:
    /*!
        This signal is emitted by reportDone() with its \a result.
    */
    void done(QtTaskTree::DoneResult result) { emitSignal(&QTaskInterface::done, result); }
};

/*!
    \class QtTaskTree::QDefaultTaskAdapter
    \inmodule NtTaskTree
    \brief The QDefaultTaskAdapter class starts the tasks of classes with a start() function and a done() signal.

    QCustomTask uses it unless it is given another adapter. The class \a Task has to be a QObject with a public
    \c start() and a signal \c done(DoneResult) or \c done(bool).

    \code
    class Worker : public QObject {
        Q_OBJECT
    public:
        void start();
    signals:
        void done(bool success);
    };
    using WorkerTask = QtTaskTree::QCustomTask<Worker>;
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QCustomTask, QtTaskTree::QTaskInterface
*/
template <typename Task> class QDefaultTaskAdapter {
public:
    /*!
        Starts \a task and lets its \c done() signal report to \a iface.
    */
    void operator()(Task *task, QTaskInterface *iface) {
        connectDone(task, &Task::done, iface);
        task->start();
    }

private:
    template <typename Class, typename Result, typename... Args>
    static void connectDone(Task *task, void (Class::*signal)(Result, Args...), QTaskInterface *iface) {
        static_assert(std::is_same_v<Result, bool> || std::is_same_v<Result, DoneResult>,
                      "The done() signal of a task has a bool or a QtTaskTree::DoneResult");
        QObject::connect(static_cast<const Class *>(task), signal, iface, [iface](Result result) {
            if constexpr (std::is_same_v<Result, bool>)
                iface->reportDone(result ? DoneResult::Success : DoneResult::Error);
            else
                iface->reportDone(result);
        });
    }
};

/*!
    \class QtTaskTree::GroupItem
    \inmodule NtTaskTree
    \brief The GroupItem class is the base of everything that can be in a Group.

    A group item is one of a task (QCustomTask, QSyncTask), a nested Group, a Storage, or an element that says how the
    group works: an ExecutionMode, a workflowPolicy(), or a handler made with onGroupSetup() or onGroupDone(). It is a
    cheap copy of a description: the same item can be in many recipes.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::Group, QtTaskTree::ExecutableItem
*/
class GroupItem {
public:
    /*!
        The type of the handler for onGroupSetup(). The result may also be \c void, which means
        SetupResult::Continue.
    */
    using GroupSetupHandler = std::function<SetupResult()>;
    /*!
        The type of the handler for onGroupDone(). The argument may be left out and the result may be \c void.
    */
    using GroupDoneHandler = std::function<DoneResult(DoneWith)>;

    GroupItem(const QtTaskTree::GroupItems &children);
    GroupItem(std::initializer_list<GroupItem> children);
    /*!
        Constructs an item that gives the group around it an instance of \a storage while it runs.
    */
    template <typename StorageStruct> GroupItem(const Storage<StorageStruct> &storage) : GroupItem(storage.m_data) {}

protected:
    /*!
        \internal
    */
    explicit GroupItem(QtTaskTreePrivate::ItemPtr item);

private:
    friend struct QtTaskTreePrivate::Engine;
    explicit GroupItem(const std::shared_ptr<const QtTaskTreePrivate::StorageData> &storage);

    QtTaskTreePrivate::ItemPtr m_item;
};

/*!
    \class QtTaskTree::ObjectSignal
    \inmodule NtTaskTree
    \brief The ObjectSignal class holds an object and one of its signals.

    makeObjectSignal() makes one, for ExecutableItem::withCancel() and ExecutableItem::withAccept().

    \differences
    The members are public.
    \enddifferences

    \since 6.11
*/
template <typename Signal> struct ObjectSignal {
    /*!
        The object that emits the signal.
    */
    typename QtTaskTreePrivate::SignalObject<Signal>::Object *object = nullptr;
    /*!
        The signal, a pointer to a member function.
    */
    Signal signal = nullptr;
};

/*!
    \fn template <typename Signal> ObjectSignal<std::decay_t<Signal>> QtTaskTree::makeObjectSignal(typename QtTaskTreePrivate::SignalObject<std::decay_t<Signal>>::Object *object, Signal &&signal)

    Returns the \a signal of \a object as a pair for ExecutableItem::withCancel() and ExecutableItem::withAccept().

    \since 6.11
*/
template <typename Signal>
ObjectSignal<std::decay_t<Signal>>
makeObjectSignal(typename QtTaskTreePrivate::SignalObject<std::decay_t<Signal>>::Object *object, Signal &&signal) {
    return {object, std::forward<Signal>(signal)};
}

/*!
    \class QtTaskTree::ExecutableItem
    \inmodule NtTaskTree
    \brief The ExecutableItem class is the base of the items that run: tasks and groups.

    Its functions return the item wrapped in a Group that adds something to it, and its operators combine items as
    conditions:

    \code
    const Group recipe {
        downloadTask.withTimeout(std::chrono::seconds(30)),
        (compileTask || downloadBinaryTask) && !lockedTask
    };
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::Group, QtTaskTree::QCustomTask, QtTaskTree::QSyncTask
*/
class ExecutableItem : public GroupItem {
public:
    Group withTimeout(std::chrono::milliseconds timeout, const std::function<void()> &handler = {}) const;
    Group withLog(const QString &logName) const;
    template <typename ObjectSignalGetter>
    Group withCancel(ObjectSignalGetter &&getter, std::initializer_list<GroupItem> postCancelRecipe = {}) const;
    template <typename ObjectSignalGetter> Group withAccept(ObjectSignalGetter &&getter) const;

protected:
    /*!
        \internal
    */
    explicit ExecutableItem(QtTaskTreePrivate::ItemPtr item);

private:
    friend struct QtTaskTreePrivate::Engine;
    Group cancelOn(const QtTaskTreePrivate::Connector &connector, const GroupItems &postCancelRecipe) const;
    Group acceptOn(const QtTaskTreePrivate::Connector &connector) const;
};

/*!
    \class QtTaskTree::Group
    \inmodule NtTaskTree
    \brief The Group class is a group of tasks, and a recipe for a QTaskTree.

    The tasks and groups in a group run in the order in which they are given, one after the other, or at the same time
    if the group has the element \c parallel or a ParallelLimit. Its workflowPolicy(), StopOnError unless it is given,
    decides how it goes on after each of them. A group in a group has its own mode and policy; to the group around it, it
    is one task.

    \code
    const Group group {
        parallel,
        continueOnError,
        QNetworkReplyWrapperTask(onFirstSetup),
        QNetworkReplyWrapperTask(onSecondSetup)
    };
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QTaskTree, QtTaskTree::Storage, QtTaskTree::onGroupSetup(), QtTaskTree::onGroupDone()
*/
class Group : public ExecutableItem {
public:
    Group(const QtTaskTree::GroupItems &children);
    Group(std::initializer_list<QtTaskTree::GroupItem> children);
};

/*!
    \class QtTaskTree::ExecutionMode
    \inmodule NtTaskTree
    \brief The ExecutionMode class is the element that says how many children of a Group run at the same time.

    Use the elements \c sequential, which is the default, \c parallel and \c parallelIdealThreadCountLimit, or a
    ParallelLimit. The children start in their order in every mode.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::ParallelLimit
*/
class ExecutionMode : public GroupItem {
protected:
    /*!
        \internal
    */
    explicit ExecutionMode(int limit);
};

/*!
    \class QtTaskTree::ParallelLimit
    \inmodule NtTaskTree
    \brief The ParallelLimit class is the element that lets a limited number of children of a Group run at once.

    When one of them finishes, the next one starts.

    \code
    const Group recipe { ParallelLimit(2), task1, task2, task3 };
    \endcode

    \differences
    A negative limit means no limit, as 0 does.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::ExecutionMode
*/
class ParallelLimit : public ExecutionMode {
public:
    /*!
        Constructs an element that lets \a limit children run at the same time. 1 is the same as \c sequential, and 0
        means no limit, the same as \c parallel.
    */
    explicit ParallelLimit(int limit) : ExecutionMode(limit) {}
};

/*!
    \class QtTaskTree::QSyncTask
    \inmodule NtTaskTree
    \brief The QSyncTask class runs a function between other tasks.

    The function runs in the thread of the task tree, and returns a DoneResult or nothing, which means success.

    \code
    const Group recipe {
        QProcessTask(onSetup),
        QSyncTask([] { qDebug() << "The process has finished"; })
    };
    \endcode

    A synchronous task is not counted by QTaskTree::taskCount().

    \differences
    None are known.
    \enddifferences

    \since 6.11
*/
class QSyncTask : public ExecutableItem {
public:
    /*!
        Constructs a task that calls \a handler.
    */
    template <typename Handler, std::enable_if_t<!std::is_same_v<std::decay_t<Handler>, QSyncTask>, bool> = true>
    explicit QSyncTask(Handler &&handler) : ExecutableItem(syncItem(wrap(std::forward<Handler>(handler)))) {}

private:
    template <typename Handler> static std::function<SetupResult()> wrap(Handler &&handler) {
        static_assert(std::is_invocable_v<std::decay_t<Handler> &>, "The handler of a QSyncTask takes no arguments");
        return [handler = std::forward<Handler>(handler)]() mutable {
            return QtTaskTreePrivate::callDoneWith(DoneWith::Success, handler) == DoneResult::Success
                       ? SetupResult::StopWithSuccess
                       : SetupResult::StopWithError;
        };
    }
    static QtTaskTreePrivate::ItemPtr syncItem(const std::function<SetupResult()> &handler);
};

/*!
    \class QtTaskTree::QCustomTask
    \inmodule NtTaskTree
    \brief The QCustomTask class makes a recipe element out of a class that does something asynchronous.

    \a Task is created when the element's turn comes, prepared by a setup handler, started by \a Adapter, read by a done
    handler and destroyed with \a Deleter. The handlers belong to the recipe; the task object does not exist outside of
    a run.

    \code
    const auto onSetup = [](QProcess &process) { process.setProgram("ls"); };
    const auto onDone = [](const QProcess &process, DoneWith result) {
        if (result == DoneWith::Success)
            qDebug() << process.readAllStandardOutput();
    };
    const Group recipe { QProcessTask(onSetup, onDone) };
    \endcode

    The aliases QProcessTask, QThreadFunctionTask, QNetworkReplyWrapperTask, QTcpSocketWrapperTask, QBarrierTask,
    QTimeoutTask and QTaskTreeTask are ready to use. For a class of your own see QDefaultTaskAdapter and QTaskInterface.

    \differences
    A setup handler may also have no parameter.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QSyncTask, QtTaskTree::Group
*/
template <typename Task, typename Adapter = QDefaultTaskAdapter<Task>, typename Deleter = std::default_delete<Task>>
class QCustomTask : public ExecutableItem {
    static_assert(std::is_default_constructible_v<Task>, "A task has to be default constructible");

public:
    /*!
        The type of the setup handler. The result may also be \c void, which means SetupResult::Continue.
    */
    using TaskSetupHandler = std::function<SetupResult(Task &)>;
    /*!
        The type of the done handler. Either argument, or both, may be left out, and the result may be \c void.
    */
    using TaskDoneHandler = std::function<DoneResult(const Task &, DoneWith)>;

    /*!
        Constructs a task element.

        \a setup is called with the new task before it is started, and must not start it. If it returns
        SetupResult::StopWithSuccess or SetupResult::StopWithError, the task is not started, \a done is not called, and
        the element reports that result.

        \a done is called when the task has finished, with the task and how it ended, if \a callDone includes that end.
        If it returns a DoneResult, that is the result which the element reports, except when it was canceled. A
        DoneResult in place of a handler is reported always.
    */
    template <typename SetupHandler = TaskSetupHandler, typename DoneHandler = TaskDoneHandler,
              std::enable_if_t<!std::is_same_v<std::decay_t<SetupHandler>, QCustomTask>, bool> = true>
    explicit QCustomTask(SetupHandler &&setup = TaskSetupHandler(), DoneHandler &&done = TaskDoneHandler(),
                         QtTaskTree::CallDone callDone = QtTaskTree::CallDoneFlag::Always)
        : QCustomTask(QtTaskTreePrivate::TaskHandler{[]() -> void * { return new Instance; },
                                                     [](void *instance) { delete static_cast<Instance *>(instance); },
                                                     wrapSetup(std::forward<SetupHandler>(setup)),
                                                     [](void *instance, QTaskInterface *iface) {
                                                         auto *i = static_cast<Instance *>(instance);
                                                         i->adapter(i->task.get(), iface);
                                                     },
                                                     wrapDone(std::forward<DoneHandler>(done)), callDone}) {}

private:
    friend class When;

    struct Instance {
        std::unique_ptr<Task, Deleter> task{new Task()};
        Adapter adapter;
    };

    explicit QCustomTask(QtTaskTreePrivate::TaskHandler &&handler)
        : ExecutableItem(QtTaskTreePrivate::taskItem(handler)),
          m_handler(std::make_shared<const QtTaskTreePrivate::TaskHandler>(std::move(handler))) {}

    // This task with `prepare` called after the setup handler, if the task is going to start.
    QCustomTask prepared(const std::function<void(Task &)> &prepare) const {
        QtTaskTreePrivate::TaskHandler handler = *m_handler;
        handler.setup = [setup = m_handler->setup, prepare](void *instance) {
            const SetupResult result = setup ? setup(instance) : SetupResult::Continue;
            if (result == SetupResult::Continue)
                prepare(*static_cast<Instance *>(instance)->task);
            return result;
        };
        return QCustomTask(std::move(handler));
    }

    template <typename Handler> static std::function<SetupResult(void *)> wrapSetup(Handler &&handler) {
        using H = std::decay_t<Handler>;
        if constexpr (std::is_same_v<H, TaskSetupHandler>) {
            if (!handler)
                return {};
        }
        if constexpr (std::is_invocable_v<H &, Task &>) {
            return [handler = std::forward<Handler>(handler)](void *instance) mutable {
                return QtTaskTreePrivate::callSetup(handler, *static_cast<Instance *>(instance)->task);
            };
        } else {
            static_assert(std::is_invocable_v<H &>, "The setup handler of a task takes a reference to the task");
            return [handler = std::forward<Handler>(handler)](void *) mutable {
                return QtTaskTreePrivate::callSetup(handler);
            };
        }
    }

    template <typename Handler> static std::function<DoneResult(const void *, DoneWith)> wrapDone(Handler &&handler) {
        using H = std::decay_t<Handler>;
        if constexpr (std::is_same_v<H, TaskDoneHandler>) {
            if (!handler)
                return {};
        }
        if constexpr (std::is_same_v<H, DoneResult>) {
            return [handler](const void *, DoneWith) { return handler; };
        } else {
            return [handler = std::forward<Handler>(handler)](const void *instance, DoneWith result) mutable {
                const Task &task = *static_cast<const Instance *>(instance)->task;
                if constexpr (std::is_invocable_v<H &, const Task &, DoneWith>)
                    return QtTaskTreePrivate::callDoneWith(result, handler, task, result);
                else if constexpr (std::is_invocable_v<H &, const Task &>)
                    return QtTaskTreePrivate::callDoneWith(result, handler, task);
                else if constexpr (std::is_invocable_v<H &, DoneWith>)
                    return QtTaskTreePrivate::callDoneWith(result, handler, result);
                else if constexpr (std::is_invocable_v<H &>)
                    return QtTaskTreePrivate::callDoneWith(result, handler);
                else
                    static_assert(QtTaskTreePrivate::alwaysFalse<H>,
                                  "The done handler of a task takes a const reference to it and a DoneWith, or less");
            };
        }
    }

    std::shared_ptr<const QtTaskTreePrivate::TaskHandler> m_handler;
};

/*!
    \class QtTaskTree::Storage
    \inmodule NtTaskTree
    \brief The Storage class lets the handlers of a recipe share data.

    Put a storage into a Group, and capture it in the handlers of that group and of what is in it. Each run of the
    group creates a \a StorageStruct when it is entered and destroys it after its done handler, and the handlers reach
    it with the operators:

    \code
    const Storage<QByteArray> storage;

    const Group recipe {
        storage,
        QProcessTask(onSetup, [storage](const QProcess &process) { *storage = process.readAllStandardOutput(); }),
        QSyncTask([storage] { qDebug() << storage->size(); })
    };
    \endcode

    The copies of a storage are the same storage. It must be in a group only once; if it is in a nested group too, the
    handlers there see the inner instance.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QTaskTree::onStorageSetup(), QtTaskTree::QTaskTree::onStorageDone()
*/
template <typename StorageStruct> class Storage {
public:
    /*!
        Constructs a storage whose instances are default constructed.
    */
    Storage() : Storage(std::function<void *()>([]() -> void * { return new StorageStruct(); }), Tag()) {}
    /*!
        Constructs a storage whose instances are constructed from copies of \a firstArg and \a args.
    */
    template <typename FirstArg, typename... Args>
    explicit Storage(const FirstArg &firstArg, const Args &...args)
        : Storage(std::function<void *()>([arguments = std::make_tuple(firstArg, args...)]() -> void * {
                      return std::apply(
                          [](const auto &...a) {
                              if constexpr (std::is_constructible_v<StorageStruct, const decltype(a) &...>)
                                  return new StorageStruct(a...);
                              else
                                  return new StorageStruct{a...}; // an aggregate
                          },
                          arguments);
                  }),
                  Tag()) {}

    /*!
        Returns the instance that belongs to the handler which is running. Outside of a handler, or if the storage is in
        no group around the handler, it prints a warning and returns \c nullptr.
    */
    StorageStruct *activeStorage() const {
        return static_cast<StorageStruct *>(QtTaskTreePrivate::activeStorage(m_data.get()));
    }
    /*!
        Returns a reference to activeStorage(), which must not be null.
    */
    StorageStruct &operator*() const noexcept { return *activeStorage(); }
    /*!
        Returns activeStorage(), to use a member of the instance.
    */
    StorageStruct *operator->() const noexcept { return activeStorage(); }

private:
    friend class GroupItem;
    friend class QTaskTree;
    struct Tag {};
    Storage(std::function<void *()> &&create, Tag)
        : m_data(std::make_shared<const QtTaskTreePrivate::StorageData>(QtTaskTreePrivate::StorageData{
              std::move(create), [](void *instance) { delete static_cast<StorageStruct *>(instance); }})) {}

    std::shared_ptr<const QtTaskTreePrivate::StorageData> m_data;
};

/*!
    \fn GroupItem QtTaskTree::workflowPolicy(WorkflowPolicy policy)

    Returns an element that gives the group around it the \a policy.

    \since 6.11
    \sa QtTaskTree::WorkflowPolicy
*/
GroupItem workflowPolicy(WorkflowPolicy policy);

/*!
    \internal
*/
GroupItem groupSetupItem(const GroupItem::GroupSetupHandler &handler);
/*!
    \internal
*/
GroupItem groupDoneItem(const GroupItem::GroupDoneHandler &handler, CallDone callDone);

/*!
    \fn template <typename Handler> GroupItem QtTaskTree::onGroupSetup(Handler &&handler)

    Returns an element that calls \a handler when the group around it is entered, after its storages were created and
    before its first child starts. The handler takes no arguments. It may return a SetupResult to skip the children; the
    done handler of the group is called all the same.

    \since 6.11
    \sa QtTaskTree::onGroupDone()
*/
template <typename Handler> GroupItem onGroupSetup(Handler &&handler) {
    return groupSetupItem(QtTaskTreePrivate::groupSetup(std::forward<Handler>(handler)));
}

/*!
    \fn template <typename Handler> GroupItem QtTaskTree::onGroupDone(Handler &&handler, CallDone callDone = CallDoneFlag::Always)

    Returns an element that calls \a handler when the group around it has finished, before its storages are destroyed,
    if \a callDone includes the way it ended. The handler may take a DoneWith, and may return a DoneResult, which the
    group then reports in place of what its policy says, unless it was canceled. \a handler may also be a DoneResult.

    \since 6.11
    \sa QtTaskTree::onGroupSetup()
*/
template <typename Handler> GroupItem onGroupDone(Handler &&handler, CallDone callDone = CallDoneFlag::Always) {
    return groupDoneItem(QtTaskTreePrivate::groupDone(std::forward<Handler>(handler)), callDone);
}

/*!
    \fn ExecutableItem QtTaskTree::timeoutTask(const std::chrono::milliseconds &timeout, DoneResult result = DoneResult::Error)

    Returns a task that waits for \a timeout and then reports \a result.

    \since 6.11
    \sa QtTaskTree::ExecutableItem::withTimeout()
*/
ExecutableItem timeoutTask(const std::chrono::milliseconds &timeout, DoneResult result = DoneResult::Error);

/*!
    \internal
*/
ExecutableItem connectorTask(const QtTaskTreePrivate::Connector &connector);

/*!
    \fn template <typename Signal> ExecutableItem QtTaskTree::signalAwaiterTask(const typename QtTaskTreePrivate::SignalObject<Signal>::Object *sender, Signal signal)

    Returns a task that waits until \a sender emits \a signal, and then reports success. What \a sender emitted before
    the task started does not count. \a sender must live as long as the recipe is used; if it is destroyed while the
    task runs, the task goes on waiting.

    \since 6.11
*/
template <typename Signal>
ExecutableItem signalAwaiterTask(const typename QtTaskTreePrivate::SignalObject<Signal>::Object *sender,
                                 Signal signal) {
    return connectorTask([sender, signal](QTaskInterface *iface) {
        return sender && QObject::connect(sender, signal, iface, [iface] { iface->reportDone(DoneResult::Success); });
    });
}

template <typename ObjectSignalGetter>
Group ExecutableItem::withCancel(ObjectSignalGetter &&getter, std::initializer_list<GroupItem> postCancelRecipe) const {
    return cancelOn(
        [getter = std::forward<ObjectSignalGetter>(getter)](QTaskInterface *iface) mutable {
            const auto source = std::invoke(getter);
            return source.object && QObject::connect(source.object, source.signal, iface,
                                                     [iface] { iface->reportDone(DoneResult::Success); });
        },
        GroupItems(postCancelRecipe));
}

template <typename ObjectSignalGetter> Group QtTaskTree::ExecutableItem::withAccept(ObjectSignalGetter &&getter) const {
    return acceptOn([getter = std::forward<ObjectSignalGetter>(getter)](QTaskInterface *iface) mutable {
        const auto source = std::invoke(getter);
        return source.object && QObject::connect(source.object, source.signal, iface,
                                                 [iface] { iface->reportDone(DoneResult::Success); });
    });
}

/*!
    \fn Group QtTaskTree::operator!(const ExecutableItem &item)

    Returns \a item with success and error swapped.

    \since 6.11
*/
Group operator!(const ExecutableItem &item);
/*!
    \fn Group QtTaskTree::operator&&(const ExecutableItem &first, const ExecutableItem &second)

    Returns a group that runs \a first and, if it succeeded, \a second, and reports success if both succeeded.

    \since 6.11
*/
Group operator&&(const ExecutableItem &first, const ExecutableItem &second);
/*!
    \fn Group QtTaskTree::operator&&(const ExecutableItem &item, DoneResult result)

    \overload
    Returns \a item as it is if \a result is DoneResult::Success, and otherwise with its result replaced by an error.

    \since 6.11
*/
Group operator&&(const ExecutableItem &item, DoneResult result);
/*!
    \fn Group QtTaskTree::operator||(const ExecutableItem &first, const ExecutableItem &second)

    Returns a group that runs \a first and, if it failed, \a second, and reports success if one of them succeeded.

    \since 6.11
*/
Group operator||(const ExecutableItem &first, const ExecutableItem &second);
/*!
    \fn Group QtTaskTree::operator||(const ExecutableItem &item, DoneResult result)

    \overload
    Returns \a item as it is if \a result is DoneResult::Error, and otherwise with its result replaced by success.

    \since 6.11
*/
Group operator||(const ExecutableItem &item, DoneResult result);

/*!
    \class QtTaskTree::Iterator
    \inmodule NtTaskTree
    \brief The Iterator class is the base of the iterators that a For loop runs over.

    Give an iterator to For, and capture it in the handlers of the Do body to find out which iteration they belong to:

    \code
    const ListIterator iterator(QStringList{"one", "two"});
    const auto onSetup = [iterator](QProcess &process) {
        qDebug() << "iteration" << iterator.iteration();
        process.setProgram(*iterator);
    };
    const Group recipe { For (iterator) >> Do { QProcessTask(onSetup) } };
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::For, QtTaskTree::ListIterator, QtTaskTree::RepeatIterator, QtTaskTree::UntilIterator, QtTaskTree::ForeverIterator
*/
class Iterator {
public:
    /*!
        The type of the function that UntilIterator asks before each iteration, with its index.
    */
    using Condition = std::function<bool(qsizetype)>;

    qsizetype iteration() const;

protected:
    /*!
        \internal
    */
    explicit Iterator(QtTaskTreePrivate::IteratorData &&data);
    /*!
        \internal
    */
    const void *element() const { return QtTaskTreePrivate::activeElement(m_data.get()); }

private:
    friend struct QtTaskTreePrivate::Engine;

    std::shared_ptr<const QtTaskTreePrivate::IteratorData> m_data;
};

/*!
    \class QtTaskTree::RepeatIterator
    \inmodule NtTaskTree
    \brief The RepeatIterator class repeats the body of a loop a number of times.

    \code
    For (RepeatIterator(5)) >> Do { task }
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::For
*/
class RepeatIterator : public Iterator {
public:
    explicit RepeatIterator(qsizetype count);
};

/*!
    \class QtTaskTree::ForeverIterator
    \inmodule NtTaskTree
    \brief The ForeverIterator class repeats the body of a loop until its workflow policy stops it.

    Do not make the body \c parallel: the loop would start tasks without end.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::Forever
*/
class ForeverIterator : public Iterator {
public:
    ForeverIterator();
};

/*!
    \class QtTaskTree::UntilIterator
    \inmodule NtTaskTree
    \brief The UntilIterator class repeats the body of a loop as long as a condition returns \c true.

    \code
    const UntilIterator iterator([](qsizetype iteration) { return iteration < 3; });
    const Group recipe { For (iterator) >> Do { task } };
    \endcode

    \differences
    The prose of Qt's documentation says that the loop runs until the condition returns \c true, and its example runs
    as long as it does. Nt follows the example.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::For
*/
class UntilIterator : public Iterator {
public:
    explicit UntilIterator(const QtTaskTree::Iterator::Condition &condition);
};

/*!
    \class QtTaskTree::ListIterator
    \inmodule NtTaskTree
    \brief The ListIterator class repeats the body of a loop for each element of a list.

    The handlers in the body reach the element with the operators. The list can also come from a function, which is
    called when the loop starts, so that a task before it, or a loop around it, can make the list:

    \code
    const ListIterator outer(QStringList{"12", "34"});
    const ListIterator inner([outer] { return *outer; });
    const Group recipe {
        For (outer) >> Do {
            For (inner) >> Do {
                QSyncTask([inner] { qDebug() << *inner; }) // '1', '2', '3', '4'
            }
        }
    };
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::For
*/
template <typename T> class ListIterator : public Iterator {
public:
    /*!
        Constructs an iterator over \a list.
    */
    explicit ListIterator(const QList<T> &list) : Iterator(fromList(list)) {}
    /*!
        Constructs an iterator over the contiguous range that \a rangeGetter returns each time the loop starts.
    */
    template <typename RangeGetter, typename RangeType = std::invoke_result_t<std::decay_t<RangeGetter> &>,
              std::enable_if_t<std::is_same_v<std::decay_t<decltype(*std::data(std::declval<const RangeType &>()))>, T>,
                               bool> = true>
    explicit ListIterator(RangeGetter &&rangeGetter) : Iterator(fromGetter(std::forward<RangeGetter>(rangeGetter))) {}

    /*!
        Returns the element of the iteration that the running handler belongs to.
    */
    const T &operator*() const { return *static_cast<const T *>(element()); }
    /*!
        Returns a pointer to the element, to use a member of it.
    */
    const T *operator->() const { return static_cast<const T *>(element()); }

private:
    template <typename RangeType> static QtTaskTreePrivate::Range makeRange(const RangeType &range) {
        auto shared = std::make_shared<const std::decay_t<RangeType>>(range);
        const auto size = static_cast<qsizetype>(std::size(*shared));
        return {size, [shared](qsizetype index) -> const void * { return std::data(*shared) + index; }};
    }
    static QtTaskTreePrivate::IteratorData fromList(const QList<T> &list) {
        QtTaskTreePrivate::IteratorData data;
        data.count = list.size();
        data.range = [list] { return makeRange(list); };
        return data;
    }
    template <typename RangeGetter> static QtTaskTreePrivate::IteratorData fromGetter(RangeGetter &&getter) {
        QtTaskTreePrivate::IteratorData data;
        data.range = [getter = std::forward<RangeGetter>(getter)]() mutable { return makeRange(std::invoke(getter)); };
        return data;
    }
};

/*!
    \internal
*/
template <typename T> ListIterator(const QList<T> &) -> ListIterator<T>;
/*!
    \internal
*/
template <typename RangeGetter, typename RangeType = std::invoke_result_t<std::decay_t<RangeGetter> &>>
ListIterator(RangeGetter &&) -> ListIterator<std::decay_t<decltype(*std::data(std::declval<const RangeType &>()))>>;

/*!
    \class QtTaskTree::Do
    \inmodule NtTaskTree
    \brief The Do class is the body of a For loop or of a When element.

    A body is a group: it can have a mode, a policy, storages and handlers. In a loop these belong to the loop as a
    whole. For handlers or storages of each iteration put a Group into the body.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::For, QtTaskTree::When
*/
class Do {
public:
    explicit Do(const GroupItems &children);
    explicit Do(std::initializer_list<GroupItem> children);

private:
    friend Group operator>>(const For &forItem, const Do &doItem);
    friend Group operator>>(const When &whenItem, const Do &doItem);

    GroupItems m_children;
};

/*!
    \class QtTaskTree::For
    \inmodule NtTaskTree
    \brief The For class repeats the tasks of a Do body.

    \code
    const Group recipe {
        For (RepeatIterator(5)) >> Do {
            task1,
            task2
        }
    };
    \endcode

    The iterations run one after the other. If the body is \c parallel, all iterations start at once; a ParallelLimit
    counts the tasks of all iterations together.

    \differences
    The tasks of a loop count for QTaskTree::taskCount() as often as they run if the recipe tells how often that is,
    with RepeatIterator or a ListIterator over a fixed list. In the other loops they count once. Qt does not document
    this.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::Do, QtTaskTree::Forever, QtTaskTree::Iterator
*/
class For {
public:
    explicit For(const Iterator &iterator);
    explicit For(qsizetype count);

private:
    friend Group operator>>(const For &forItem, const Do &doItem);

    Iterator m_iterator;
};

/*!
    \fn Group QtTaskTree::operator>>(const For &forItem, const Do &doItem)

    Returns the loop that runs the body \a doItem for each iteration of \a forItem.

    \since 6.11
*/
Group operator>>(const For &forItem, const Do &doItem);

/*!
    \class QtTaskTree::Forever
    \inmodule NtTaskTree
    \brief The Forever class repeats its tasks until its workflow policy stops it.

    That is the first error, unless the body has another policy.

    \code
    const Group recipe { Forever { pollTask, timeoutTask(std::chrono::seconds(1), DoneResult::Success) } };
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::For, QtTaskTree::ForeverIterator
*/
class Forever : public ExecutableItem {
public:
    explicit Forever(const GroupItems &children);
    explicit Forever(std::initializer_list<GroupItem> children);
};

/*!
    \class QtTaskTree::QTaskTree
    \inmodule NtTaskTree
    \brief The QTaskTree class runs a recipe of asynchronous tasks.

    \code
    using namespace QtTaskTree;

    const Group recipe { QProcessTask(onSetup, onDone), QNetworkReplyWrapperTask(onUploadSetup) };

    auto *taskTree = new QTaskTree(recipe, this);
    connect(taskTree, &QTaskTree::done, this, [taskTree](DoneWith result) {
        qDebug() << "finished with" << result;
        taskTree->deleteLater();
    });
    taskTree->start();
    \endcode

    A tree needs an event loop, and all its handlers run in the thread the tree lives in. Destroying a running tree
    cancels its tasks without calling a handler. Do not destroy a tree in one of its handlers or slots; use
    deleteLater() there.

    A tree is a task itself: QTaskTreeTask runs one in another tree. For trees that one part of a program starts now
    and then, see QSingleTaskTreeRunner and the other runners.

    \differences
    cancel() may be called from a handler or a slot; the tree is then canceled when that returns. In the same way a
    task that a handler finishes, by advancing a QBarrier for example, counts after the result of the task or group
    that the handler belongs to, which Qt does not document.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::Group, QtTaskTree::QCustomTask
*/
class QTaskTree : public QObject {
    Q_OBJECT
public:
    explicit QTaskTree(QObject *parent = nullptr);
    explicit QTaskTree(const QtTaskTree::Group &recipe, QObject *parent = nullptr);
    ~QTaskTree() override;

    void setRecipe(const QtTaskTree::Group &recipe);

    void start();
    void cancel();
    bool isRunning() const;

    QtTaskTree::DoneWith runBlocking();
    QtTaskTree::DoneWith runBlocking(const QFuture<void> &future);
    static QtTaskTree::DoneWith runBlocking(const QtTaskTree::Group &recipe);
    static QtTaskTree::DoneWith runBlocking(const QtTaskTree::Group &recipe, const QFuture<void> &future);

    qsizetype asyncCount() const;
    qsizetype taskCount() const;
    qsizetype progressMaximum() const;
    qsizetype progressValue() const;

    /*!
        Calls \a handler with a reference to each instance of \a storage that the tree creates, before any handler of
        the recipe can see it. This is the way to pass data into a recipe.

        \sa onStorageDone()
    */
    template <typename StorageStruct, typename Handler>
    void onStorageSetup(const QtTaskTree::Storage<StorageStruct> &storage, Handler &&handler) {
        static_assert(std::is_invocable_v<std::decay_t<Handler> &, StorageStruct &>,
                      "The handler takes a reference to the storage");
        setStorageHandler(
            storage.m_data,
            [handler = std::forward<Handler>(handler)](void *instance) mutable {
                std::invoke(handler, *static_cast<StorageStruct *>(instance));
            },
            true);
    }
    /*!
        Calls \a handler with a const reference to each instance of \a storage that the tree is about to destroy, after
        the last handler of the recipe has seen it, and also when the tree is canceled. This is the way to get data out
        of a recipe. It is not called when the tree is destroyed while it runs.

        \sa onStorageSetup()
    */
    template <typename StorageStruct, typename Handler>
    void onStorageDone(const QtTaskTree::Storage<StorageStruct> &storage, Handler &&handler) {
        static_assert(std::is_invocable_v<std::decay_t<Handler> &, const StorageStruct &>,
                      "The handler takes a const reference to the storage");
        setStorageHandler(
            storage.m_data,
            [handler = std::forward<Handler>(handler)](void *instance) mutable {
                std::invoke(handler, *static_cast<const StorageStruct *>(instance));
            },
            false);
    }

signals:
    /*!
        This signal is emitted when the tree starts, before anything of the recipe runs.
    */
    void started() { emitSignal(&QTaskTree::started); }
    /*!
        This signal is emitted once when the tree has finished with \a result. No handler is called after it.
    */
    void done(QtTaskTree::DoneWith result) { emitSignal(&QTaskTree::done, result); }
    /*!
        This signal is emitted when asyncCount() changes to \a count, and with 0 when the tree starts.
    */
    void asyncCountChanged(qsizetype count) { emitSignal(&QTaskTree::asyncCountChanged, count); }
    /*!
        This signal is emitted when progressValue() changes to \a value, and with 0 when the tree starts.
    */
    void progressValueChanged(qsizetype value) { emitSignal(&QTaskTree::progressValueChanged, value); }

private:
    friend struct QtTaskTreePrivate::Engine;
    void setStorageHandler(const std::shared_ptr<const QtTaskTreePrivate::StorageData> &storage,
                           std::function<void(void *)> &&handler, bool setup);

    std::unique_ptr<QtTaskTreePrivate::Engine> d;
};

/*!
    \internal
    Reports success or an error as the nested tree does; a nested tree that was canceled from outside is an error.
*/
template <> class QDefaultTaskAdapter<QTaskTree> {
public:
    void operator()(QTaskTree *task, QTaskInterface *iface);
};

/*!
    \internal
    Waits for the time.
*/
template <> class QDefaultTaskAdapter<std::chrono::milliseconds> {
public:
    void operator()(const std::chrono::milliseconds *task, QTaskInterface *iface);
};

/*!
    A task that runs a QTaskTree, whose recipe the setup handler sets with QTaskTree::setRecipe().
*/
using QTaskTreeTask = QCustomTask<QTaskTree>;
/*!
    A task that waits. The setup handler sets the time, which is 0 by default.
*/
using QTimeoutTask = QCustomTask<std::chrono::milliseconds>;

/*!
    \internal
*/
ExecutionMode executionMode(int limit);
/*!
    \internal
*/
int idealParallelLimit();

/*!
    \variable QtTaskTree::sequential
    The element that makes a group run its children one after the other. This is the default.
*/
inline const ExecutionMode sequential = executionMode(1);
/*!
    \variable QtTaskTree::parallel
    The element that makes a group start all its children at once.
*/
inline const ExecutionMode parallel = executionMode(0);
/*!
    \variable QtTaskTree::parallelIdealThreadCountLimit
    The element that lets one child less than QThread::idealThreadCount() run at once, and at least one.
*/
inline const ExecutionMode parallelIdealThreadCountLimit = executionMode(idealParallelLimit());

/*!
    \variable QtTaskTree::stopOnError
    The element for WorkflowPolicy::StopOnError.
*/
inline const GroupItem stopOnError = workflowPolicy(WorkflowPolicy::StopOnError);
/*!
    \variable QtTaskTree::continueOnError
    The element for WorkflowPolicy::ContinueOnError.
*/
inline const GroupItem continueOnError = workflowPolicy(WorkflowPolicy::ContinueOnError);
/*!
    \variable QtTaskTree::stopOnSuccess
    The element for WorkflowPolicy::StopOnSuccess.
*/
inline const GroupItem stopOnSuccess = workflowPolicy(WorkflowPolicy::StopOnSuccess);
/*!
    \variable QtTaskTree::continueOnSuccess
    The element for WorkflowPolicy::ContinueOnSuccess.
*/
inline const GroupItem continueOnSuccess = workflowPolicy(WorkflowPolicy::ContinueOnSuccess);
/*!
    \variable QtTaskTree::stopOnSuccessOrError
    The element for WorkflowPolicy::StopOnSuccessOrError.
*/
inline const GroupItem stopOnSuccessOrError = workflowPolicy(WorkflowPolicy::StopOnSuccessOrError);
/*!
    \variable QtTaskTree::finishAllAndSuccess
    The element for WorkflowPolicy::FinishAllAndSuccess.
*/
inline const GroupItem finishAllAndSuccess = workflowPolicy(WorkflowPolicy::FinishAllAndSuccess);
/*!
    \variable QtTaskTree::finishAllAndError
    The element for WorkflowPolicy::FinishAllAndError.
*/
inline const GroupItem finishAllAndError = workflowPolicy(WorkflowPolicy::FinishAllAndError);

/*!
    \variable QtTaskTree::nullItem
    An element that does nothing, for a recipe with optional parts.
*/
inline const GroupItem nullItem = GroupItem(GroupItems());
/*!
    \variable QtTaskTree::successItem
    A synchronous task that does nothing and succeeds.
*/
inline const ExecutableItem successItem = Group({workflowPolicy(WorkflowPolicy::FinishAllAndSuccess)});
/*!
    \variable QtTaskTree::errorItem
    A synchronous task that does nothing and fails.
*/
inline const ExecutableItem errorItem = Group({workflowPolicy(WorkflowPolicy::FinishAllAndError)});

} // namespace QtTaskTree
