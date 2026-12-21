// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtTaskTree/qtasktree.h>

#include <deque>

namespace QtTaskTree {

/*!
    The type of the handler that a runner calls before it starts a tree. The argument may be left out.
*/
using TreeSetupHandler = std::function<void(QTaskTree &)>;
/*!
    The type of the handler that a runner calls when a tree is done. Either argument, or both, may be left out.
*/
using TreeDoneHandler = std::function<void(const QTaskTree &, DoneWith)>;

} // namespace QtTaskTree

// What the runners share. Not part of the API.
namespace QtTaskTreePrivate {

using QtTaskTree::TreeDoneHandler;
using QtTaskTree::TreeSetupHandler;

template <typename Handler> TreeSetupHandler treeSetup(Handler &&handler) {
    using H = std::decay_t<Handler>;
    if constexpr (std::is_same_v<H, TreeSetupHandler>) {
        return std::forward<Handler>(handler);
    } else if constexpr (std::is_invocable_v<H &, QtTaskTree::QTaskTree &>) {
        return std::forward<Handler>(handler);
    } else {
        static_assert(std::is_invocable_v<H &>, "The setup handler takes a QTaskTree &, or nothing");
        return [handler = std::forward<Handler>(handler)](QtTaskTree::QTaskTree &) mutable { std::invoke(handler); };
    }
}

template <typename Handler> TreeDoneHandler treeDone(Handler &&handler) {
    using H = std::decay_t<Handler>;
    using Tree = QtTaskTree::QTaskTree;
    if constexpr (std::is_invocable_v<H &, const Tree &, DoneWith>) {
        return std::forward<Handler>(handler);
    } else if constexpr (std::is_invocable_v<H &, const Tree &>) {
        return [handler = std::forward<Handler>(handler)](const Tree &tree, DoneWith) mutable {
            std::invoke(handler, tree);
        };
    } else if constexpr (std::is_invocable_v<H &, DoneWith>) {
        return [handler = std::forward<Handler>(handler)](const Tree &, DoneWith result) mutable {
            std::invoke(handler, result);
        };
    } else {
        static_assert(std::is_invocable_v<H &>, "The done handler takes a const QTaskTree & and a DoneWith, or less");
        return [handler = std::forward<Handler>(handler)](const Tree &, DoneWith) mutable { std::invoke(handler); };
    }
}

// What a runner was asked to run.
struct TreeRecipe {
    QtTaskTree::Group recipe;
    TreeSetupHandler setup;
    TreeDoneHandler done;
    CallDone callDone;
};

// Returns a tree for `recipe` that is ready to start. When it is done, it calls `finished`, which gives it up, then
// the done handler, then `next`, if there is one, and is deleted by the event loop.
std::unique_ptr<QtTaskTree::QTaskTree> newTree(const TreeRecipe &recipe,
                                               const std::function<void(QtTaskTree::QTaskTree *)> &finished,
                                               const std::function<void()> &next = {});

} // namespace QtTaskTreePrivate

namespace QtTaskTree {

/*!
    \class QtTaskTree::QSingleTaskTreeRunner
    \inmodule NtTaskTree
    \brief The QSingleTaskTreeRunner class runs one task tree at a time, and a new one in place of the old.

    \code
    class Search : public QObject {
        void setText(const QString &text) {
            // a search that is still running is dropped
            m_runner.start(searchRecipe(text), {}, [this](DoneWith result) { show(result); });
        }
        QSingleTaskTreeRunner m_runner;
    };
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QSequentialTaskTreeRunner, QtTaskTree::QParallelTaskTreeRunner, QtTaskTree::QMappedTaskTreeRunner
*/
class QSingleTaskTreeRunner {
public:
    QSingleTaskTreeRunner();
    ~QSingleTaskTreeRunner();
    Q_DISABLE_COPY_MOVE(QSingleTaskTreeRunner)

    bool isRunning() const;

    /*!
        Drops the tree that is running, if there is one, as reset() does, and starts \a recipe in a new one.

        \a setupHandler is called with the new tree before it starts, and \a doneHandler with the tree and how it ended,
        if \a callDone includes that. Both may leave out their arguments.
    */
    template <typename SetupHandler = TreeSetupHandler, typename DoneHandler = TreeDoneHandler>
    void start(const QtTaskTree::Group &recipe, SetupHandler &&setupHandler = {}, DoneHandler &&doneHandler = {},
               QtTaskTree::CallDone callDone = QtTaskTree::CallDoneFlag::Always) {
        startTree({recipe, QtTaskTreePrivate::treeSetup(std::forward<SetupHandler>(setupHandler)),
                   QtTaskTreePrivate::treeDone(std::forward<DoneHandler>(doneHandler)), callDone});
    }
    void cancel();
    void reset();

private:
    void startTree(const QtTaskTreePrivate::TreeRecipe &recipe);

    std::unique_ptr<QTaskTree> m_tree;
};

/*!
    \class QtTaskTree::QSequentialTaskTreeRunner
    \inmodule NtTaskTree
    \brief The QSequentialTaskTreeRunner class runs task trees one after the other.

    \code
    m_runner.enqueue(copyRecipe(first));
    m_runner.enqueue(copyRecipe(second)); // starts when the first one has finished
    \endcode

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QSingleTaskTreeRunner
*/
class QSequentialTaskTreeRunner {
public:
    QSequentialTaskTreeRunner();
    ~QSequentialTaskTreeRunner();
    Q_DISABLE_COPY_MOVE(QSequentialTaskTreeRunner)

    bool isRunning() const;

    /*!
        Starts \a recipe if nothing is running, and otherwise puts it at the end of the queue.

        \a setupHandler is called with the new tree before it starts, and \a doneHandler with the tree and how it ended,
        if \a callDone includes that. Both may leave out their arguments.
    */
    template <typename SetupHandler = TreeSetupHandler, typename DoneHandler = TreeDoneHandler>
    void enqueue(const QtTaskTree::Group &recipe, SetupHandler &&setupHandler = {}, DoneHandler &&doneHandler = {},
                 QtTaskTree::CallDone callDone = QtTaskTree::CallDoneFlag::Always) {
        enqueueTree({recipe, QtTaskTreePrivate::treeSetup(std::forward<SetupHandler>(setupHandler)),
                     QtTaskTreePrivate::treeDone(std::forward<DoneHandler>(doneHandler)), callDone});
    }
    void cancel();
    void cancelCurrent();
    void reset();
    void resetCurrent();

private:
    void enqueueTree(QtTaskTreePrivate::TreeRecipe &&recipe);
    void startNext();

    std::unique_ptr<QTaskTree> m_tree;
    std::deque<QtTaskTreePrivate::TreeRecipe> m_queue;
    bool m_starting = false;
    bool m_finishing = false;
};

/*!
    \class QtTaskTree::QParallelTaskTreeRunner
    \inmodule NtTaskTree
    \brief The QParallelTaskTreeRunner class runs any number of task trees at the same time.

    It owns the trees that it starts, so that they can be started and forgotten.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QSingleTaskTreeRunner
*/
class QParallelTaskTreeRunner {
public:
    QParallelTaskTreeRunner();
    ~QParallelTaskTreeRunner();
    Q_DISABLE_COPY_MOVE(QParallelTaskTreeRunner)

    bool isRunning() const;

    /*!
        Starts \a recipe in a new tree.

        \a setupHandler is called with the new tree before it starts, and \a doneHandler with the tree and how it ended,
        if \a callDone includes that. Both may leave out their arguments.
    */
    template <typename SetupHandler = TreeSetupHandler, typename DoneHandler = TreeDoneHandler>
    void start(const QtTaskTree::Group &recipe, SetupHandler &&setupHandler = {}, DoneHandler &&doneHandler = {},
               QtTaskTree::CallDone callDone = QtTaskTree::CallDoneFlag::Always) {
        startTree({recipe, QtTaskTreePrivate::treeSetup(std::forward<SetupHandler>(setupHandler)),
                   QtTaskTreePrivate::treeDone(std::forward<DoneHandler>(doneHandler)), callDone});
    }
    void cancel();
    void reset();

private:
    void startTree(const QtTaskTreePrivate::TreeRecipe &recipe);

    QList<QTaskTree *> m_trees;
};

/*!
    \class QtTaskTree::QMappedTaskTreeRunner
    \inmodule NtTaskTree
    \brief The QMappedTaskTreeRunner class runs one task tree at a time for each key.

    \code
    QMappedTaskTreeRunner<QString> runner;
    runner.start(path, thumbnailRecipe(path)); // drops an older one for the same path only
    \endcode

    \a Key has to be usable as the key of a QHash.

    \differences
    None are known.
    \enddifferences

    \since 6.11
    \sa QtTaskTree::QSingleTaskTreeRunner
*/
template <typename Key> class QMappedTaskTreeRunner {
public:
    /*!
        Constructs a runner.
    */
    QMappedTaskTreeRunner() = default;
    /*!
        Destroys the runner and the trees that are running, without calling a handler.
    */
    ~QMappedTaskTreeRunner() { reset(); }
    Q_DISABLE_COPY_MOVE(QMappedTaskTreeRunner)

    /*!
        Returns \c true if a tree is running.
    */
    bool isRunning() const { return !m_trees.isEmpty(); }
    /*!
        Returns \c true if a tree is running for \a key.
    */
    bool isKeyRunning(const Key &key) const { return m_trees.contains(key); }

    /*!
        Drops the tree that is running for \a key, if there is one, as resetKey() does, and starts \a recipe in a new
        one.

        \a setupHandler is called with the new tree before it starts, and \a doneHandler with the tree and how it ended,
        if \a callDone includes that. Both may leave out their arguments.
    */
    template <typename SetupHandler = TreeSetupHandler, typename DoneHandler = TreeDoneHandler>
    void start(const Key &key, const QtTaskTree::Group &recipe, SetupHandler &&setupHandler = {},
               DoneHandler &&doneHandler = {}, QtTaskTree::CallDone callDone = QtTaskTree::CallDoneFlag::Always) {
        resetKey(key);
        QTaskTree *tree =
            QtTaskTreePrivate::newTree({recipe, QtTaskTreePrivate::treeSetup(std::forward<SetupHandler>(setupHandler)),
                                        QtTaskTreePrivate::treeDone(std::forward<DoneHandler>(doneHandler)), callDone},
                                       [this, key](QTaskTree *) { m_trees.remove(key); })
                .release();
        m_trees.insert(key, tree);
        tree->start();
    }
    /*!
        Cancels all trees. Their done handlers are called with DoneWith::Cancel, in no particular order.
    */
    void cancel() {
        const QList<Key> keys = m_trees.keys();
        for (const Key &key : keys)
            cancelKey(key);
    }
    /*!
        Cancels the tree that is running for \a key. Its done handler is called with DoneWith::Cancel.
    */
    void cancelKey(const Key &key) {
        if (QTaskTree *tree = m_trees.value(key))
            tree->cancel();
    }
    /*!
        Destroys all trees without calling a handler.
    */
    void reset() {
        const QHash<Key, QTaskTree *> trees = std::exchange(m_trees, {});
        qDeleteAll(trees);
    }
    /*!
        Destroys the tree that is running for \a key without calling a handler.
    */
    void resetKey(const Key &key) { delete m_trees.take(key); }

private:
    QHash<Key, QTaskTree *> m_trees;
};

} // namespace QtTaskTree
