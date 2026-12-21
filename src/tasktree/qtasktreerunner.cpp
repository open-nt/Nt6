// MIT License - see LICENSE
#include <QtTaskTree/qtasktreerunner.h>

namespace QtTaskTreePrivate {

std::unique_ptr<QtTaskTree::QTaskTree> newTree(const TreeRecipe &recipe,
                                               const std::function<void(QtTaskTree::QTaskTree *)> &finished,
                                               const std::function<void()> &next) {
    auto owner = std::make_unique<QtTaskTree::QTaskTree>(recipe.recipe);
    QtTaskTree::QTaskTree *tree = owner.get();
    if (recipe.setup)
        recipe.setup(*tree);
    QObject::connect(tree, &QtTaskTree::QTaskTree::done, tree,
                     [tree, finished, next, done = recipe.done, callDone = recipe.callDone](DoneWith result) {
                         finished(tree);
                         tree->deleteLater();
                         if (done && callsDone(callDone, result))
                             done(*tree, result);
                         if (next)
                             next();
                     });
    return owner;
}

} // namespace QtTaskTreePrivate

namespace QtTaskTree {

// Lets go of a tree that has finished, which newTree() has deleted by the event loop.
static void giveUp(std::unique_ptr<QTaskTree> &tree) {
    const QTaskTree *finished = tree.release();
    Q_UNUSED(finished);
}

/*!
    Constructs a runner.
*/
QSingleTaskTreeRunner::QSingleTaskTreeRunner() = default;

/*!
    Destroys the runner and the tree that is running, without calling a handler.
*/
QSingleTaskTreeRunner::~QSingleTaskTreeRunner() = default;

/*!
    Returns \c true if a tree is running.
*/
bool QSingleTaskTreeRunner::isRunning() const { return m_tree != nullptr; }

void QSingleTaskTreeRunner::startTree(const QtTaskTreePrivate::TreeRecipe &recipe) {
    m_tree.reset();
    m_tree = QtTaskTreePrivate::newTree(recipe, [this](QTaskTree *) { giveUp(m_tree); });
    m_tree->start();
}

/*!
    Cancels the tree that is running. Its done handler is called with DoneWith::Cancel.
*/
void QSingleTaskTreeRunner::cancel() {
    if (m_tree)
        m_tree->cancel();
}

/*!
    Destroys the tree that is running without calling a handler.
*/
void QSingleTaskTreeRunner::reset() { m_tree.reset(); }

/*!
    Constructs a runner.
*/
QSequentialTaskTreeRunner::QSequentialTaskTreeRunner() = default;

/*!
    Destroys the runner, the tree that is running and the queue, without calling a handler.
*/
QSequentialTaskTreeRunner::~QSequentialTaskTreeRunner() = default;

/*!
    Returns \c true if a tree is running.
*/
bool QSequentialTaskTreeRunner::isRunning() const { return m_tree != nullptr; }

void QSequentialTaskTreeRunner::enqueueTree(QtTaskTreePrivate::TreeRecipe &&recipe) {
    m_queue.push_back(std::move(recipe));
    startNext();
}

// Starts trees from the queue until one stays running. It does nothing in a done handler, after which it is called.
void QSequentialTaskTreeRunner::startNext() {
    if (m_starting || m_finishing)
        return;
    m_starting = true;
    while (!m_tree && !m_queue.empty()) {
        const QtTaskTreePrivate::TreeRecipe recipe = std::move(m_queue.front());
        m_queue.pop_front();
        m_tree = QtTaskTreePrivate::newTree(
            recipe,
            [this](QTaskTree *) {
                giveUp(m_tree);
                m_finishing = true;
            },
            [this] {
                m_finishing = false;
                startNext();
            });
        m_tree->start();
    }
    m_starting = false;
}

/*!
    Cancels the tree that is running, whose done handler is called with DoneWith::Cancel, and empties the queue.
*/
void QSequentialTaskTreeRunner::cancel() {
    m_queue.clear();
    cancelCurrent();
}

/*!
    Cancels the tree that is running, whose done handler is called with DoneWith::Cancel, and starts the next one.
*/
void QSequentialTaskTreeRunner::cancelCurrent() {
    if (m_tree)
        m_tree->cancel();
}

/*!
    Destroys the tree that is running and empties the queue, without calling a handler.
*/
void QSequentialTaskTreeRunner::reset() {
    m_queue.clear();
    m_tree.reset();
}

/*!
    Destroys the tree that is running without calling a handler, and starts the next one.
*/
void QSequentialTaskTreeRunner::resetCurrent() {
    m_tree.reset();
    startNext();
}

/*!
    Constructs a runner.
*/
QParallelTaskTreeRunner::QParallelTaskTreeRunner() = default;

/*!
    Destroys the runner and the trees that are running, without calling a handler.
*/
QParallelTaskTreeRunner::~QParallelTaskTreeRunner() { reset(); }

/*!
    Returns \c true if a tree is running.
*/
bool QParallelTaskTreeRunner::isRunning() const { return !m_trees.isEmpty(); }

void QParallelTaskTreeRunner::startTree(const QtTaskTreePrivate::TreeRecipe &recipe) {
    QTaskTree *tree =
        QtTaskTreePrivate::newTree(recipe, [this](QTaskTree *finished) { m_trees.removeOne(finished); }).release();
    m_trees.append(tree);
    tree->start();
}

/*!
    Cancels all trees. Their done handlers are called with DoneWith::Cancel.
*/
void QParallelTaskTreeRunner::cancel() {
    const QList<QTaskTree *> trees = m_trees;
    for (QTaskTree *tree : trees) {
        if (m_trees.contains(tree)) // a done handler may have changed the list
            tree->cancel();
    }
}

/*!
    Destroys all trees without calling a handler.
*/
void QParallelTaskTreeRunner::reset() { qDeleteAll(std::exchange(m_trees, {})); }

} // namespace QtTaskTree
