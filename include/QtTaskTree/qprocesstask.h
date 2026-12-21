// MIT License - see LICENSE
#pragma once

#include <QtCore/qprocess.h>
#include <QtTaskTree/qtasktree.h>

namespace QtTaskTree {

/*!
    \class QtTaskTree::QProcessTaskDeleter
    \inmodule NtTaskTree
    \brief The QProcessTaskDeleter class destroys the process of a QProcessTask without blocking.

    Destroying a QProcess that runs waits for its end. When a QProcessTask is canceled, this class hands the process to
    a thread, which terminates it, kills it if it is still running after 500 ms, and destroys it.

    \differences
    syncAll() is called by the destructor of QCoreApplication, so there is no need to.
    \enddifferences

    \since 6.11
*/
class QProcessTaskDeleter {
public:
    void operator()(QProcess *process) const;
    static void syncAll();
};

/*!
    \internal
    Success is a normal exit with the exit code 0.
*/
template <> class QDefaultTaskAdapter<QProcess> {
public:
    void operator()(QProcess *task, QTaskInterface *iface);
};

/*!
    A task that runs a QProcess. It succeeds if the process exits normally with the exit code 0.
*/
using QProcessTask = QCustomTask<QProcess, QDefaultTaskAdapter<QProcess>, QProcessTaskDeleter>;

} // namespace QtTaskTree
