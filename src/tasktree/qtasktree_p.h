// MIT License - see LICENSE
#pragma once

#include <QtTaskTree/qtasktree.h>

#include <list>
#include <map>
#include <vector>

// How a recipe is stored and how it runs.
//
// A GroupItem points to an Item, which never changes. QTaskTree::setRecipe() turns the items into Containers and
// Nodes, one per group and task, with the elements of each group sorted out. A run makes a Scope for each group it
// enters and a Job for each child it starts.
//
// All of it happens in process(): a task that finishes only queues its job, so a task that is finished by a handler of
// another one, as barriers are, never changes a group that is being worked on.

namespace QtTaskTreePrivate {

using QtTaskTree::GroupItem;
using QtTaskTree::GroupItems;
using QtTaskTree::QTaskInterface;
using QtTaskTree::QTaskTree;
using QtTaskTree::WorkflowPolicy;

struct Item {
    enum Type { List, Group, Task, StorageItem, IteratorItem, Mode, Policy, GroupSetup, GroupDone };
    Type type = List;
    GroupItems children;                          // List, Group
    TaskHandler task;                             // Task
    std::shared_ptr<const StorageData> storage;   // StorageItem
    std::shared_ptr<const IteratorData> iterator; // IteratorItem
    int limit = 1;                                // Mode
    WorkflowPolicy policy = WorkflowPolicy::StopOnError;
    std::function<SetupResult()> groupSetup;
    std::function<DoneResult(DoneWith)> groupDone;
    CallDone callDone = CallDoneFlag::Always;
};

struct Container;

// A child of a group: a task or another group.
struct Node {
    const TaskHandler *task = nullptr;
    std::unique_ptr<Container> container;
    qsizetype taskCount = 1;
};

struct Container {
    std::function<SetupResult()> setup;
    std::function<DoneResult(DoneWith)> done;
    CallDone callDone = CallDoneFlag::Always;
    WorkflowPolicy policy = WorkflowPolicy::StopOnError;
    int limit = 1; // 0 is no limit
    std::vector<std::shared_ptr<const StorageData>> storages;
    std::shared_ptr<const IteratorData> iterator;
    std::vector<Node> children;
    qsizetype taskCount = 0;
};

struct Job;

// Owns a task that was started. It is a child of the tree and outlives its job when the task may still be in the
// middle of emitting the signal that finished it.
class TaskHolder : public QObject {
public:
    TaskHolder(QObject *parent, void *task, void (*destroy)(void *), Job *job)
        : QObject(parent), m_task(task), m_destroy(destroy), m_interface(new QTaskInterface), m_job(job) {}
    ~TaskHolder() override;
    Q_DISABLE_COPY_MOVE(TaskHolder)

    void *task() const { return m_task; }
    QTaskInterface *interface() const { return m_interface.get(); }
    Job *job() const { return m_job; }
    void release(bool later);

private:
    void *m_task;
    void (*m_destroy)(void *);
    std::unique_ptr<QTaskInterface> m_interface;
    Job *m_job;
};

struct Scope;

// A child of a group that is running.
struct Job {
    const Node *node = nullptr;
    Scope *parent = nullptr;
    qsizetype iteration = 0;
    bool starting = false;
    std::optional<DoneResult> reported;
    TaskHolder *holder = nullptr;
    std::unique_ptr<Scope> scope;

    Job(const Node *n, Scope *p, qsizetype i) : node(n), parent(p), iteration(i) {}
    ~Job();
    Q_DISABLE_COPY_MOVE(Job)
};

// A group that is running.
struct Scope {
    const Container *def;
    Job *job;    // the job of this group in the group around it, or null for the root
    bool counts; // whether its tasks count for the progress
    std::vector<void *> storages;
    Range range;
    qsizetype iteration = 0;
    std::size_t child = 0;
    bool exhausted = false;
    bool stopped = false;
    bool success = true;
    qsizetype counted = 0;
    std::list<std::unique_ptr<Job>> running;

    Scope(const Container *d, Job *j, bool c) : def(d), job(j), counts(c) {}
    ~Scope();
    Q_DISABLE_COPY_MOVE(Scope)
};

struct Engine {
    explicit Engine(QTaskTree *tree) : q(tree) {}

    struct StorageHandlers {
        std::function<void(void *)> setup;
        std::function<void(void *)> done;
    };

    QTaskTree *q;
    std::optional<QtTaskTree::GroupItem> recipe; // keeps what `root` points to
    std::unique_ptr<Container> root;
    std::map<std::shared_ptr<const StorageData>, StorageHandlers> storageHandlers;

    std::unique_ptr<Scope> scope;
    std::vector<Job *> pending;
    bool running = false;
    bool busy = false;
    bool cancelRequested = false;
    qsizetype asyncCount = 0;
    qsizetype progress = 0;

    static const ItemPtr &item(const GroupItem &groupItem) { return groupItem.m_item; }
    static GroupItem groupItem(const std::shared_ptr<const Item> &item) { return GroupItem(item); }
    static QtTaskTree::ExecutableItem executableItem(const ItemPtr &item) { return QtTaskTree::ExecutableItem(item); }
    static const std::shared_ptr<const IteratorData> &data(const QtTaskTree::Iterator &it) { return it.m_data; }

    static std::unique_ptr<Container> compile(const Item &group);
    static void compileInto(Container &container, const GroupItems &items);

    void start();
    void cancel();
    void process(std::optional<DoneWith> result);
    std::optional<DoneWith> finishJob(Job *job);
    void report(Job *job, DoneResult result);

    std::optional<DoneWith> enter(Scope &s);
    std::optional<DoneWith> advance(Scope &s);
    std::optional<DoneWith> startJob(Job &job);
    DoneWith leave(Scope &s, DoneWith result);
    DoneWith finishTask(Job &job, DoneWith result, bool later);
    void cancelChildren(Scope &s);
    void cancelJob(Job &job);
    bool hasIteration(const Scope &s) const;
    static void apply(Scope &s, const Job &job, DoneWith result);
    void addProgress(qsizetype count);
};

} // namespace QtTaskTreePrivate
