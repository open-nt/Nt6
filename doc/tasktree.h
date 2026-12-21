// MIT License - see LICENSE
//
// Overview page about Nt TaskTree for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-tasktree.html
    \title Using Nt TaskTree
    \ingroup guides
    \brief Describing asynchronous work as a recipe: processes, network requests, thread functions and timeouts, one
    after the other or in parallel, with errors, cancellation and progress taken care of.

    A program that starts a process, then sends what it wrote to a server, then waits for an answer, is soon a net of
    slots and flags. Nt TaskTree describes the whole as a recipe, and a QTaskTree runs it without blocking. Link with
    \c Nt::TaskTree (or \c Qt6::TaskTree) and include \c{<QtTaskTree/QtTaskTree>}. Everything is in the namespace
    QtTaskTree.

    \section1 A recipe

    A recipe is a Group of tasks. Each task has a setup handler, which prepares the object that does the work, and a done
    handler, which reads the result from it. Neither starts the object; the tree does:

    \code
    using namespace QtTaskTree;

    const Storage<QByteArray> log;

    const auto onGitSetup = [](QProcess &process) {
        process.setProgram("git");
        process.setArguments({"log", "--oneline"});
    };
    const auto onGitDone = [log](const QProcess &process) { *log = output(process); };

    const auto onUploadSetup = [this, log](QNetworkReplyWrapper &wrapper) {
        wrapper.setNetworkAccessManager(&m_manager);
        wrapper.setOperation(QNetworkAccessManager::PostOperation);
        wrapper.setRequest(QNetworkRequest(QUrl("https://example.com/log")));
        wrapper.setData(*log);
    };

    const Group recipe {
        log,
        QProcessTask(onGitSetup, onGitDone),
        QNetworkReplyWrapperTask(onUploadSetup).withTimeout(std::chrono::seconds(30))
    };

    auto *tree = new QTaskTree(recipe, this);
    connect(tree, &QTaskTree::done, this, [tree](DoneWith result) {
        qDebug() << "finished with" << result;
        tree->deleteLater();
    });
    tree->start();
    \endcode

    The recipe is only a description. It can be stored, copied, put into other recipes and run by several trees.

    \section1 Tasks

    \table
    \header \li Task \li Runs
    \row \li \c QProcessTask \li A QProcess. A normal exit with the code 0 is a success.
    \row \li \c{QThreadFunctionTask<T>} \li A function in a thread pool, with QThreadFunction.
    \row \li \c QNetworkReplyWrapperTask \li A network request, with QNetworkReplyWrapper.
    \row \li \c QTcpSocketWrapperTask \li A TCP connection, with QTcpSocketWrapper.
    \row \li \c QTimeoutTask, timeoutTask() \li A wait.
    \row \li \c QBarrierTask, barrierAwaiterTask(), signalAwaiterTask() \li A wait for something else: a QBarrier, or
             a signal.
    \row \li \c QTaskTreeTask \li Another task tree.
    \row \li QSyncTask \li A function, called at once.
    \endtable

    A class of your own becomes a task with QCustomTask if it has a \c start() function and a \c done() signal, or with
    a small adapter if not.

    \section1 Groups

    The children of a group run one after the other. The element \c parallel starts them all at once, and
    \c{ParallelLimit(4)} at most four. A WorkflowPolicy, such as \c stopOnError, which is the default, \c continueOnError
    or \c stopOnSuccess, says what the group makes of their results. When a group stops, it cancels what still runs in
    it. Groups can be nested, each with its own mode and policy, and onGroupSetup() and onGroupDone() add handlers.

    \code
    const Group recipe {
        Group {                // the first mirror that answers wins, the others are canceled
            parallel,
            stopOnSuccess,
            downloadTask(mirror1),
            downloadTask(mirror2)
        },
        unpackTask
    };
    \endcode

    \section1 Data

    A Storage in a group is a variable that lives as long as the group runs, and that its handlers share by capturing the
    storage. QTaskTree::onStorageSetup() and QTaskTree::onStorageDone() bring data in and out.

    \section1 Loops and conditions

    For repeats a Do body, over a number, a list or a condition, and Forever until something stops it. If, Then, ElseIf
    and Else choose between bodies, and tasks can be combined with \c{!}, \c{&&} and \c{||}:

    \code
    const ListIterator iterator(files);
    const auto onSetup = [iterator](QProcess &process) {
        process.setProgram("gzip");
        process.setArguments({*iterator});
    };
    const Group recipe {
        If (toolIsInstalledTask) >> Then {
            For (iterator) >> Do { parallelIdealThreadCountLimit, QProcessTask(onSetup) }
        } >> Else {
            QSyncTask([] { qWarning("gzip is missing"); }),
            errorItem
        }
    };
    \endcode

    When starts a body as soon as a task beside it is ready, such as a server that a client needs.

    \section1 Running recipes

    A QTaskTree reports its progress with QTaskTree::progressValueChanged() and is canceled with QTaskTree::cancel(). In
    a thread without an event loop, and in tests, QTaskTree::runBlocking() waits for the end.

    An object that runs recipes now and then can keep a runner in place of the trees: QSingleTaskTreeRunner replaces
    what runs, QSequentialTaskTreeRunner queues, QParallelTaskTreeRunner runs all at once and QMappedTaskTreeRunner runs
    one for each key.

    \section1 Limits

    Qt TaskTree is a technology preview, and its interface may still change. Nt TaskTree is not part of the builds for
    Windows, macOS, WebAssembly and Zephyr yet.
*/
