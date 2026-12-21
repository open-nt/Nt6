// MIT License - see LICENSE
#include "qtasktree_p.h"

#include <QtCore/qdatetime.h>
#include <QtCore/qdebug.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfuturewatcher.h>
#include <QtCore/qthread.h>
#include <QtCore/qtimer.h>

#include <algorithm>

/*!
    \module NtTaskTree
    \title Nt TaskTree
    \brief Recipes of asynchronous tasks and the trees that run them.
    \cmaketarget Nt::TaskTree

    Nt TaskTree describes asynchronous work, such as processes, network requests, thread functions and timeouts, as a
    recipe: a QtTaskTree::Group of tasks that run one after the other or in parallel, with loops, conditions and shared
    data. A QtTaskTree::QTaskTree runs the recipe without blocking, and takes care of errors, cancellation and progress.
    See \l{nt-tasktree.html}{Using Nt TaskTree} for a guide.
*/

namespace QtTaskTreePrivate {

namespace {

// A storage or an iterator that the running handler can reach.
struct Active {
    const void *key;
    const void *value; // the instance of a storage, the Range of an iterator
    qsizetype index;
};

thread_local std::vector<Active> activeStack;
// Where the entries for the running handler begin: a handler of a tree that was started by a handler of another tree
// does not see what belongs to the other one.
thread_local std::size_t activeBase = 0;
thread_local const Engine *activeEngine = nullptr;

// Lets a handler reach the storages and iterators of `scope` and of the groups around it.
class Activation {
public:
    // For the handlers of the child of `scope` in `iteration`, or, with no iteration, of the group itself.
    Activation(const Engine *engine, const Scope *scope, std::optional<qsizetype> iteration)
        : m_size(activeStack.size()), m_base(activeBase), m_engine(activeEngine) {
        activeBase = m_size;
        activeEngine = engine;
        push(scope, iteration);
    }
    ~Activation() {
        activeStack.erase(activeStack.begin() + static_cast<std::ptrdiff_t>(m_size), activeStack.end());
        activeBase = m_base;
        activeEngine = m_engine;
    }
    Q_DISABLE_COPY_MOVE(Activation)

private:
    static void push(const Scope *scope, std::optional<qsizetype> iteration) {
        if (!scope)
            return;
        if (scope->job)
            push(scope->job->parent, scope->job->iteration);
        for (std::size_t i = 0; i < scope->storages.size(); ++i)
            activeStack.push_back({scope->def->storages[i].get(), scope->storages[i], 0});
        if (scope->def->iterator && iteration)
            activeStack.push_back({scope->def->iterator.get(), &scope->range, *iteration});
    }

    std::size_t m_size;
    std::size_t m_base;
    const Engine *m_engine;
};

const Active *findActive(const void *key) {
    for (std::size_t i = activeStack.size(); i > activeBase; --i) {
        if (activeStack[i - 1].key == key)
            return &activeStack[i - 1];
    }
    return nullptr;
}

std::shared_ptr<Item> newItem(Item::Type type) {
    auto item = std::make_shared<Item>();
    item->type = type;
    return item;
}

ItemPtr itemWithChildren(Item::Type type, const GroupItems &children) {
    auto item = newItem(type);
    item->children = children;
    return item;
}

const char *name(DoneWith result) {
    switch (result) {
    case DoneWith::Success:
        return "success";
    case DoneWith::Error:
        return "error";
    case DoneWith::Cancel:
        return "cancel";
    }
    return "";
}

// A task that has nothing but a connection.
QtTaskTree::ExecutableItem connector(const Connector &connect) {
    auto item = newItem(Item::Task);
    item->task.create = []() -> void * { return nullptr; };
    item->task.destroy = [](void *) {};
    item->task.start = [connect](void *, QTaskInterface *iface) {
        if (!connect(iface)) {
            qWarning("QTaskTree: There is no signal to wait for");
            iface->reportDone(DoneResult::Error);
        }
    };
    return Engine::executableItem(item);
}

} // namespace

ItemPtr taskItem(const TaskHandler &handler) {
    auto item = newItem(Item::Task);
    item->task = handler;
    return item;
}

void *activeStorage(const StorageData *data) {
    const Active *active = findActive(data);
    if (!active) {
        qWarning("QtTaskTree::Storage: The storage is not reachable; use it in the handlers of the group it is in");
        return nullptr;
    }
    return const_cast<void *>(active->value);
}

qsizetype activeIteration(const IteratorData *data) {
    const Active *active = findActive(data);
    if (!active) {
        qWarning("QtTaskTree::Iterator: The iterator is not reachable; use it in the handlers of its Do body");
        return -1;
    }
    return active->index;
}

const void *activeElement(const IteratorData *data) {
    const Active *active = findActive(data);
    if (!active) {
        qWarning("QtTaskTree::ListIterator: The iterator is not reachable; use it in the handlers of its Do body");
        return nullptr;
    }
    return static_cast<const Range *>(active->value)->at(active->index);
}

TaskHolder::~TaskHolder() {
    // The interface first: it is the context of the connections from the task, which must not report any more.
    m_interface.reset();
    m_destroy(m_task);
}

// Destroys the task, at once or when control is back in the event loop. Its reports do not count from now on.
void TaskHolder::release(bool later) {
    m_job = nullptr;
    if (later)
        deleteLater();
    else
        delete this;
}

Job::~Job() {
    if (holder)
        holder->release(false);
}

Scope::~Scope() {
    running.clear();
    for (std::size_t i = storages.size(); i > 0; --i)
        def->storages[i - 1]->destroy(storages[i - 1]);
}

std::unique_ptr<Container> Engine::compile(const Item &group) {
    auto container = std::make_unique<Container>();
    compileInto(*container, group.children);
    qsizetype count = 0;
    for (const Node &node : container->children)
        count += node.taskCount;
    container->taskCount = container->iterator ? count * container->iterator->count.value_or(1) : count;
    return container;
}

void Engine::compileInto(Container &container, const GroupItems &items) {
    for (const GroupItem &groupItem : items) {
        const Item *child = item(groupItem).get();
        if (!child) // moved from
            continue;
        switch (child->type) {
        case Item::List:
            compileInto(container, child->children);
            break;
        case Item::Group: {
            Node node;
            node.container = compile(*child);
            node.taskCount = node.container->taskCount;
            container.children.push_back(std::move(node));
            break;
        }
        case Item::Task: {
            Node node;
            node.task = &child->task;
            container.children.push_back(std::move(node));
            break;
        }
        case Item::StorageItem:
            Q_ASSERT_X(std::find(container.storages.begin(), container.storages.end(), child->storage) ==
                           container.storages.end(),
                       "QTaskTree", "The same storage is in a group twice");
            container.storages.push_back(child->storage);
            break;
        case Item::IteratorItem:
            container.iterator = child->iterator;
            break;
        case Item::Mode:
            container.limit = child->limit;
            break;
        case Item::Policy:
            container.policy = child->policy;
            break;
        case Item::GroupSetup:
            Q_ASSERT_X(!container.setup, "QTaskTree", "A group has two onGroupSetup() elements");
            container.setup = child->groupSetup;
            break;
        case Item::GroupDone:
            Q_ASSERT_X(!container.done, "QTaskTree", "A group has two onGroupDone() elements");
            container.done = child->groupDone;
            container.callDone = child->callDone;
            break;
        }
    }
}

void Engine::start() {
    running = true;
    busy = true;
    cancelRequested = false;
    asyncCount = 0;
    progress = 0;
    emit q->started();
    emit q->asyncCountChanged(0);
    emit q->progressValueChanged(0);
    scope = std::make_unique<Scope>(root.get(), nullptr, true);
    process(enter(*scope));
}

void Engine::cancel() {
    if (!running)
        return;
    cancelRequested = true;
    if (!busy) {
        busy = true;
        process(std::nullopt);
    }
}

// Works off the jobs that have finished until there are none, or until the tree has finished, with `result` if that
// is set. Called with `busy` set.
void Engine::process(std::optional<DoneWith> result) {
    while (!result) {
        if (cancelRequested) {
            cancelChildren(*scope);
            result = leave(*scope, DoneWith::Cancel);
        } else if (!pending.empty()) {
            Job *job = pending.front();
            pending.erase(pending.begin());
            result = finishJob(job);
        } else {
            ++asyncCount;
            emit q->asyncCountChanged(asyncCount);
            if (pending.empty() && !cancelRequested) {
                busy = false;
                return;
            }
        }
    }
    scope.reset();
    pending.clear();
    running = false;
    busy = false;
    emit q->done(*result);
}

// Finishes a task that has reported, and the groups around it as far as they are finished by that.
std::optional<DoneWith> Engine::finishJob(Job *job) {
    DoneWith result = finishTask(*job, toDoneWith(job->reported.value_or(DoneResult::Error)), true);
    while (true) {
        Scope &s = *job->parent;
        apply(s, *job, result);
        s.running.remove_if([job](const std::unique_ptr<Job> &other) { return other.get() == job; });
        const std::optional<DoneWith> left = advance(s);
        if (!left || !s.job)
            return left;
        job = s.job;
        result = *left;
    }
}

void Engine::report(Job *job, DoneResult result) {
    if (!job || job->reported)
        return;
    job->reported = result;
    if (job->starting)
        return;
    pending.push_back(job);
    if (!busy) {
        busy = true;
        process(std::nullopt);
    }
}

std::optional<DoneWith> Engine::enter(Scope &s) {
    for (const std::shared_ptr<const StorageData> &storage : s.def->storages) {
        s.storages.push_back(storage->create());
        const auto it = storageHandlers.find(storage);
        if (it != storageHandlers.end() && it->second.setup) {
            const Activation activation(this, &s, std::nullopt);
            it->second.setup(s.storages.back());
        }
    }
    s.success = s.def->policy == WorkflowPolicy::StopOnError || s.def->policy == WorkflowPolicy::ContinueOnError ||
                s.def->policy == WorkflowPolicy::FinishAllAndSuccess;
    {
        const Activation activation(this, &s, std::nullopt);
        const SetupResult setup = s.def->setup ? s.def->setup() : SetupResult::Continue;
        if (setup == SetupResult::Continue && s.def->iterator && s.def->iterator->range)
            s.range = s.def->iterator->range();
        if (setup != SetupResult::Continue) {
            s.exhausted = true;
            s.success = setup == SetupResult::StopWithSuccess;
        }
    }
    return advance(s);
}

bool Engine::hasIteration(const Scope &s) const {
    const IteratorData *iterator = s.def->iterator.get();
    if (!iterator)
        return s.iteration == 0;
    if (iterator->range)
        return s.iteration < s.range.size;
    if (iterator->count)
        return s.iteration < *iterator->count;
    if (iterator->condition) {
        const Activation activation(this, &s, s.iteration);
        return iterator->condition(s.iteration);
    }
    return true;
}

// Starts children of the group as far as its mode allows, and leaves it if there is nothing more to do.
std::optional<DoneWith> Engine::advance(Scope &s) {
    while (!s.stopped) {
        if (cancelRequested) // process() cancels the tree
            return std::nullopt;
        if (s.def->limit > 0 && s.running.size() >= static_cast<std::size_t>(s.def->limit))
            return std::nullopt;
        if (!s.exhausted && s.child == 0)
            s.exhausted = s.def->children.empty() || !hasIteration(s);
        if (s.exhausted)
            break;
        s.running.push_back(std::make_unique<Job>(&s.def->children[s.child], &s, s.iteration));
        const auto job = std::prev(s.running.end());
        if (++s.child == s.def->children.size()) {
            s.child = 0;
            ++s.iteration;
        }
        if (const std::optional<DoneWith> result = startJob(**job)) {
            apply(s, **job, *result);
            s.running.erase(job);
        }
    }
    if (s.stopped)
        cancelChildren(s);
    else if (!s.running.empty())
        return std::nullopt;
    return leave(s, s.success ? DoneWith::Success : DoneWith::Error);
}

// Whether the tasks of `iteration` are among those that Container::taskCount counts.
static bool countsIteration(const Scope &s, qsizetype iteration) {
    return s.counts && (!s.def->iterator || iteration < s.def->iterator->count.value_or(1));
}

// Returns the result if the child has finished already.
std::optional<DoneWith> Engine::startJob(Job &job) {
    if (job.node->container) {
        job.scope =
            std::make_unique<Scope>(job.node->container.get(), &job, countsIteration(*job.parent, job.iteration));
        return enter(*job.scope);
    }
    const TaskHandler &handler = *job.node->task;
    {
        const Activation activation(this, job.parent, job.iteration);
        job.holder = new TaskHolder(q, handler.create(), handler.destroy, &job);
        const SetupResult setup = handler.setup ? handler.setup(job.holder->task()) : SetupResult::Continue;
        if (setup != SetupResult::Continue) {
            job.holder->release(false);
            job.holder = nullptr;
            if (countsIteration(*job.parent, job.iteration))
                addProgress(1);
            return setup == SetupResult::StopWithSuccess ? DoneWith::Success : DoneWith::Error;
        }
        TaskHolder *holder = job.holder;
        QObject::connect(holder->interface(), &QTaskInterface::done, holder,
                         [this, holder](DoneResult result) { report(holder->job(), result); });
        job.starting = true;
        handler.start(holder->task(), holder->interface());
        job.starting = false;
    }
    if (!job.reported)
        return std::nullopt;
    return finishTask(job, toDoneWith(*job.reported), false);
}

// Calls the done handler of a task and destroys it; `later` if it may be emitting the signal that finished it.
DoneWith Engine::finishTask(Job &job, DoneWith result, bool later) {
    const TaskHandler &handler = *job.node->task;
    if (handler.done && callsDone(handler.callDone, result)) {
        const Activation activation(this, job.parent, job.iteration);
        const DoneResult tweaked = handler.done(job.holder->task(), result);
        if (result != DoneWith::Cancel)
            result = toDoneWith(tweaked);
    }
    job.holder->release(later);
    job.holder = nullptr;
    if (countsIteration(*job.parent, job.iteration))
        addProgress(1);
    return result;
}

// Calls the done handler of a group whose children have all finished, and destroys its storages.
DoneWith Engine::leave(Scope &s, DoneWith result) {
    if (s.def->done && callsDone(s.def->callDone, result)) {
        const Activation activation(this, &s, std::nullopt);
        const DoneResult tweaked = s.def->done(result);
        if (result != DoneWith::Cancel)
            result = toDoneWith(tweaked);
    }
    for (std::size_t i = s.storages.size(); i > 0; --i) {
        const std::shared_ptr<const StorageData> &storage = s.def->storages[i - 1];
        const auto it = storageHandlers.find(storage);
        if (it != storageHandlers.end() && it->second.done) {
            const Activation activation(this, &s, std::nullopt);
            it->second.done(s.storages.back());
        }
        void *instance = s.storages.back();
        s.storages.pop_back();
        storage->destroy(instance);
    }
    if (s.counts)
        addProgress(s.def->taskCount - s.counted);
    return result;
}

void Engine::cancelChildren(Scope &s) {
    while (!s.running.empty()) {
        cancelJob(*s.running.front());
        s.running.pop_front();
    }
}

void Engine::cancelJob(Job &job) {
    if (job.scope) {
        cancelChildren(*job.scope);
        leave(*job.scope, DoneWith::Cancel);
    } else if (job.holder) {
        finishTask(job, DoneWith::Cancel, job.reported.has_value());
        pending.erase(std::remove(pending.begin(), pending.end(), &job), pending.end());
    }
    if (countsIteration(*job.parent, job.iteration))
        job.parent->counted += job.node->taskCount;
}

// Takes the result of a child into account.
void Engine::apply(Scope &s, const Job &job, DoneWith result) {
    if (countsIteration(s, job.iteration))
        s.counted += job.node->taskCount;
    const bool success = result == DoneWith::Success;
    switch (s.def->policy) {
    case WorkflowPolicy::StopOnError:
        s.success = success;
        s.stopped = !success;
        break;
    case WorkflowPolicy::ContinueOnError:
        s.success = s.success && success;
        break;
    case WorkflowPolicy::StopOnSuccess:
        s.success = success;
        s.stopped = success;
        break;
    case WorkflowPolicy::ContinueOnSuccess:
        s.success = s.success || success;
        break;
    case WorkflowPolicy::StopOnSuccessOrError:
        s.success = success;
        s.stopped = true;
        break;
    case WorkflowPolicy::FinishAllAndSuccess:
    case WorkflowPolicy::FinishAllAndError:
        break;
    }
}

void Engine::addProgress(qsizetype count) {
    if (count <= 0)
        return;
    progress += count;
    emit q->progressValueChanged(progress);
}

} // namespace QtTaskTreePrivate

namespace QtTaskTree {

using namespace QtTaskTreePrivate;

/*!
    Constructs an interface. QTaskTree does this for each task it starts.
*/
QTaskInterface::QTaskInterface() = default;

/*!
    Destroys the interface.
*/
QTaskInterface::~QTaskInterface() = default;

/*!
    Tells the task tree that the task has finished with \a result.
*/
void QTaskInterface::reportDone(QtTaskTree::DoneResult result) { emit done(result); }

GroupItem::GroupItem(ItemPtr item) : m_item(std::move(item)) {}

GroupItem::GroupItem(const std::shared_ptr<const StorageData> &storage) {
    auto item = newItem(Item::StorageItem);
    item->storage = storage;
    m_item = std::move(item);
}

/*!
    Constructs an item that stands for all \a children: the group around it takes them as its own. This is the
    difference to a Group, which is one task to the group around it.
*/
GroupItem::GroupItem(const QtTaskTree::GroupItems &children) : m_item(itemWithChildren(Item::List, children)) {}

/*!
    \overload
*/
GroupItem::GroupItem(std::initializer_list<GroupItem> children) : GroupItem(GroupItems(children)) {}

ExecutableItem::ExecutableItem(ItemPtr item) : GroupItem(std::move(item)) {}

/*!
    Returns this item with a time limit. If it has not finished after \a timeout, \a handler is called, if there is
    one, the item is canceled, and the returned group reports an error. The limit counts as a task in
    QTaskTree::taskCount().

    \sa QtTaskTree::timeoutTask()
*/
Group ExecutableItem::withTimeout(std::chrono::milliseconds timeout, const std::function<void()> &handler) const {
    return Group{parallel, stopOnSuccessOrError,
                 QTimeoutTask([timeout](std::chrono::milliseconds &time) { time = timeout; },
                              [handler] {
                                  if (handler)
                                      handler();
                                  return DoneResult::Error;
                              },
                              CallDoneFlag::OnSuccess),
                 *this};
}

/*!
    Returns this item with debug output, marked with \a logName, when it starts and when it has finished. The second
    message says how the item ended, whether it did so without going back to the event loop, and how long it took.
*/
Group ExecutableItem::withLog(const QString &logName) const {
    struct Log {
        QElapsedTimer timer;
        qsizetype asyncCount = 0;
    };
    const auto header = [logName] {
        return QStringLiteral("TASK TREE LOG [%1] \"%2\"")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), logName);
    };
    const auto asyncCount = [] { return activeEngine ? activeEngine->asyncCount : 0; };
    const Storage<Log> storage;
    return Group{storage, onGroupSetup([storage, header, asyncCount] {
                     storage->timer.start();
                     storage->asyncCount = asyncCount();
                     qDebug().noquote() << header() << "started.";
                 }),
                 *this, onGroupDone([storage, header, asyncCount](DoneWith result) {
                     qDebug().noquote() << header() << "finished"
                                        << (asyncCount() == storage->asyncCount ? "synchronously" : "asynchronously")
                                        << "with" << name(result) << "after" << storage->timer.elapsed() << "ms.";
                 })};
}

/*!
    \fn template <typename ObjectSignalGetter> Group QtTaskTree::ExecutableItem::withCancel(ObjectSignalGetter &&getter, std::initializer_list<GroupItem> postCancelRecipe = {}) const

    Returns this item with a signal that cancels it. \a getter is called when the item is about to start and returns
    the signal as made by makeObjectSignal(). If the signal is emitted while the item runs, the item is canceled,
    \a postCancelRecipe runs, and the returned group reports an error.

    \code
    task.withCancel([button] { return makeObjectSignal(button, &QPushButton::clicked); })
    \endcode

    \sa withAccept()
*/
Group ExecutableItem::cancelOn(const Connector &connect, const GroupItems &postCancelRecipe) const {
    const Storage<bool> canceled(false);
    const auto onCancel = [canceled] {
        *canceled = true;
        return DoneResult::Error;
    };
    const auto onPostSetup = [canceled] { return *canceled ? SetupResult::Continue : SetupResult::StopWithError; };
    return Group{canceled, stopOnSuccess,
                 Group{parallel, stopOnSuccessOrError,
                       Group{connector(connect), onGroupDone(onCancel, CallDoneFlag::OnSuccess)}, *this},
                 Group{onGroupSetup(onPostSetup), finishAllAndError, Group(postCancelRecipe)}};
}

/*!
    \fn template <typename ObjectSignalGetter> Group QtTaskTree::ExecutableItem::withAccept(ObjectSignalGetter &&getter) const

    Returns this item with a signal that has to be emitted before the returned group reports success. \a getter is
    called when the item is about to start and returns the signal as made by makeObjectSignal(). If the item fails, the
    group reports an error without waiting for the signal.

    \sa withCancel()
*/
Group ExecutableItem::acceptOn(const Connector &connect) const { return Group{parallel, connector(connect), *this}; }

/*!
    Constructs a group of \a children.
*/
Group::Group(const QtTaskTree::GroupItems &children) : ExecutableItem(itemWithChildren(Item::Group, children)) {}

/*!
    \overload
*/
Group::Group(std::initializer_list<QtTaskTree::GroupItem> children) : Group(GroupItems(children)) {}

static ItemPtr modeItem(int limit) {
    auto item = newItem(Item::Mode);
    item->limit = std::max(limit, 0);
    return item;
}

ExecutionMode::ExecutionMode(int limit) : GroupItem(modeItem(limit)) {}

ExecutionMode executionMode(int limit) { return ParallelLimit(limit); }

int idealParallelLimit() { return std::max(QThread::idealThreadCount() - 1, 1); }

// A group that is never entered further than its setup handler.
ItemPtr QSyncTask::syncItem(const std::function<SetupResult()> &handler) {
    return itemWithChildren(Item::Group, {groupSetupItem(handler)});
}

GroupItem workflowPolicy(WorkflowPolicy policy) {
    auto item = newItem(Item::Policy);
    item->policy = policy;
    return Engine::groupItem(item);
}

GroupItem groupSetupItem(const GroupItem::GroupSetupHandler &handler) {
    auto item = newItem(Item::GroupSetup);
    item->groupSetup = handler;
    return Engine::groupItem(item);
}

GroupItem groupDoneItem(const GroupItem::GroupDoneHandler &handler, CallDone callDone) {
    auto item = newItem(Item::GroupDone);
    item->groupDone = handler;
    item->callDone = callDone;
    return Engine::groupItem(item);
}

ExecutableItem timeoutTask(const std::chrono::milliseconds &timeout, DoneResult result) {
    return QTimeoutTask([timeout](std::chrono::milliseconds &time) { time = timeout; }, result);
}

ExecutableItem connectorTask(const Connector &connect) { return connector(connect); }

Group operator!(const ExecutableItem &item) {
    return Group{item, onGroupDone([](DoneWith result) {
                     return result == DoneWith::Error ? DoneResult::Success : DoneResult::Error;
                 })};
}

Group operator&&(const ExecutableItem &first, const ExecutableItem &second) {
    return Group{stopOnError, first, second};
}

Group operator&&(const ExecutableItem &item, DoneResult result) {
    return Group{result == DoneResult::Success ? stopOnError : finishAllAndError, item};
}

Group operator||(const ExecutableItem &first, const ExecutableItem &second) {
    return Group{stopOnSuccess, first, second};
}

Group operator||(const ExecutableItem &item, DoneResult result) {
    return Group{result == DoneResult::Error ? stopOnError : finishAllAndSuccess, item};
}

Iterator::Iterator(IteratorData &&data) : m_data(std::make_shared<const IteratorData>(std::move(data))) {}

/*!
    Returns the index, from 0, of the iteration that the running handler belongs to. Call it only in the handlers in
    the Do body of the loop over this iterator.
*/
qsizetype Iterator::iteration() const { return activeIteration(m_data.get()); }

static IteratorData repeatData(qsizetype count) {
    IteratorData data;
    data.count = std::max<qsizetype>(count, 0);
    return data;
}

static IteratorData conditionData(const Iterator::Condition &condition) {
    IteratorData data;
    data.condition = condition;
    return data;
}

/*!
    Constructs an iterator for \a count iterations.
*/
RepeatIterator::RepeatIterator(qsizetype count) : Iterator(repeatData(count)) {}

/*!
    Constructs an iterator that never ends.
*/
ForeverIterator::ForeverIterator() : Iterator(IteratorData()) {}

/*!
    Constructs an iterator that calls \a condition with the index of each iteration before it starts, and ends the loop
    when that returns \c false. \a condition can use the storages of the groups around the loop.
*/
UntilIterator::UntilIterator(const QtTaskTree::Iterator::Condition &condition) : Iterator(conditionData(condition)) {}

/*!
    Constructs a body of \a children.
*/
Do::Do(const GroupItems &children) : m_children(children) {}

/*!
    \overload
*/
Do::Do(std::initializer_list<GroupItem> children) : m_children(children) {}

/*!
    Constructs a loop over \a iterator.
*/
For::For(const Iterator &iterator) : m_iterator(iterator) {}

/*!
    Constructs a loop of \a count iterations, as \c{For (RepeatIterator(count))} does.
*/
For::For(qsizetype count) : m_iterator(RepeatIterator(count)) {}

static GroupItem iteratorItem(const Iterator &iterator) {
    auto item = newItem(Item::IteratorItem);
    item->iterator = Engine::data(iterator);
    return Engine::groupItem(item);
}

Group operator>>(const For &forItem, const Do &doItem) {
    return Group{iteratorItem(forItem.m_iterator), GroupItem(doItem.m_children)};
}

static ItemPtr foreverItem(const GroupItems &children) {
    return itemWithChildren(Item::Group, {iteratorItem(ForeverIterator()), GroupItem(children)});
}

/*!
    Constructs a loop without an end over \a children.
*/
Forever::Forever(const GroupItems &children) : ExecutableItem(foreverItem(children)) {}

/*!
    \overload
*/
Forever::Forever(std::initializer_list<GroupItem> children) : Forever(GroupItems(children)) {}

/*!
    Constructs a task tree with the given \a parent and no recipe.

    \sa setRecipe()
*/
QTaskTree::QTaskTree(QObject *parent) : QObject(parent), d(std::make_unique<Engine>(this)) {}

/*!
    Constructs a task tree for \a recipe, with the given \a parent.
*/
QTaskTree::QTaskTree(const QtTaskTree::Group &recipe, QObject *parent) : QTaskTree(parent) { setRecipe(recipe); }

/*!
    Destroys the task tree. If it is running, its tasks are canceled; no handler is called and no signal emitted.
*/
QTaskTree::~QTaskTree() = default;

/*!
    Sets the \a recipe that start() runs. It does nothing while the tree is running.
*/
void QTaskTree::setRecipe(const QtTaskTree::Group &recipe) {
    if (d->running) {
        qWarning("QTaskTree::setRecipe: The tree is running");
        return;
    }
    d->root = Engine::compile(*Engine::item(recipe));
    d->recipe.emplace(recipe);
}

/*!
    Starts the tree. It does nothing but print a warning if the tree is running or has no recipe.

    The tree may finish before this function returns, if none of its tasks needs the event loop, so connect to done()
    first.

    \sa cancel(), isRunning(), runBlocking()
*/
void QTaskTree::start() {
    if (d->running) {
        qWarning("QTaskTree::start: The tree is running already");
        return;
    }
    if (!d->root) {
        qWarning("QTaskTree::start: The tree has no recipe");
        return;
    }
    d->start();
}

/*!
    Cancels the tree if it is running. The done handlers of its running tasks and groups are called with
    DoneWith::Cancel, and done() is emitted with it, before the function returns.

    From a handler of the recipe, or a slot connected to a signal of the tree, the tree is canceled when that returns.
*/
void QTaskTree::cancel() { d->cancel(); }

/*!
    Returns \c true if the tree is running.
*/
bool QTaskTree::isRunning() const { return d->running; }

/*!
    Starts the tree, waits in an event loop of its own until it has finished, and returns DoneWith::Success if it
    succeeded and DoneWith::Error otherwise, also when it was canceled.

    This is for tests and for threads without a user interface; use start() in the main thread.
*/
DoneWith QTaskTree::runBlocking() {
    if (d->running) {
        qWarning("QTaskTree::runBlocking: The tree is running already");
        return DoneWith::Error;
    }
    DoneWith result = DoneWith::Error;
    QEventLoop loop;
    connect(this, &QTaskTree::done, &loop, [&result, &loop](DoneWith with) {
        result = with;
        loop.quit();
    });
    start();
    if (d->running)
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    return result == DoneWith::Success ? DoneWith::Success : DoneWith::Error;
}

/*!
    \overload
    Cancels the tree when \a future is canceled, and \a future when the tree is. If \a future is canceled already, the
    tree is not started.
*/
DoneWith QTaskTree::runBlocking(const QFuture<void> &future) {
    if (future.isCanceled())
        return DoneWith::Error;
    QFutureWatcher<void> watcher;
    connect(&watcher, &QFutureWatcherBase::canceled, this, &QTaskTree::cancel);
    connect(this, &QTaskTree::done, &watcher, [canceled = QFuture<void>(future)](DoneWith result) mutable {
        if (result == DoneWith::Cancel)
            canceled.cancel();
    });
    watcher.setFuture(future);
    return runBlocking();
}

/*!
    \overload
    Runs \a recipe in a tree of its own.
*/
DoneWith QTaskTree::runBlocking(const QtTaskTree::Group &recipe) {
    QTaskTree tree(recipe);
    return tree.runBlocking();
}

/*!
    \overload
    Runs \a recipe in a tree of its own, which is canceled when \a future is.
*/
DoneWith QTaskTree::runBlocking(const QtTaskTree::Group &recipe, const QFuture<void> &future) {
    QTaskTree tree(recipe);
    return tree.runBlocking(future);
}

/*!
    Returns how often the running tree has given control back to the event loop. It is 0 when the tree starts, and
    stays 0 if the tree finishes in start().

    \sa asyncCountChanged()
*/
qsizetype QTaskTree::asyncCount() const { return d->asyncCount; }

/*!
    Returns the number of asynchronous tasks in the recipe. Groups and QSyncTask do not count, a tree in the recipe
    counts as one task, and ExecutableItem::withTimeout() adds one.
*/
qsizetype QTaskTree::taskCount() const { return d->root ? d->root->taskCount : 0; }

/*!
    Returns the value that progressValue() has when the tree has finished, which is taskCount().
*/
qsizetype QTaskTree::progressMaximum() const { return taskCount(); }

/*!
    Returns the number of tasks that have finished, were canceled or were skipped in this run.

    \sa progressValueChanged(), progressMaximum()
*/
qsizetype QTaskTree::progressValue() const { return d->progress; }

void QTaskTree::setStorageHandler(const std::shared_ptr<const StorageData> &storage,
                                  std::function<void(void *)> &&handler, bool setup) {
    Engine::StorageHandlers &handlers = d->storageHandlers[storage];
    (setup ? handlers.setup : handlers.done) = std::move(handler);
}

void QDefaultTaskAdapter<QTaskTree>::operator()(QTaskTree *task, QTaskInterface *iface) {
    QObject::connect(task, &QTaskTree::done, iface,
                     [iface](DoneWith result) { iface->reportDone(toDoneResult(result)); });
    task->start();
    if (!task->isRunning())
        iface->reportDone(DoneResult::Error); // it has no recipe; otherwise it has reported
}

void QDefaultTaskAdapter<std::chrono::milliseconds>::operator()(const std::chrono::milliseconds *task,
                                                                QTaskInterface *iface) {
    QTimer::singleShot(*task, iface, [iface] { iface->reportDone(DoneResult::Success); });
}

} // namespace QtTaskTree

#include "moc_qtasktree.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
