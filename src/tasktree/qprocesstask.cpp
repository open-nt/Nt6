// MIT License - see LICENSE
#include <QtTaskTree/qprocesstask.h>

#include <QtCore/qcoreapplication.h>
#include <QtCore/qmutex.h>
#include <QtCore/qthread.h>

namespace QtTaskTree {

namespace {

// A thread that ends the processes given to it, one after the other.
struct Reaper {
    QThread thread;
    QObject context;

    Reaper() {
        context.moveToThread(&thread);
        thread.start();
    }
    ~Reaper() {
        // After the calls that are queued already.
        QMetaObject::invokeMethod(&context, [this] { thread.quit(); }, Qt::QueuedConnection);
        thread.wait();
    }
    Q_DISABLE_COPY_MOVE(Reaper)

    void end(QProcess *process) {
        process->setParent(nullptr);
        process->moveToThread(&thread);
        QMetaObject::invokeMethod(
            &context,
            [process] {
                process->terminate();
                if (!process->waitForFinished(500)) {
                    process->kill();
                    process->waitForFinished(-1);
                }
                delete process;
            },
            Qt::QueuedConnection);
    }
};

QMutex reaperMutex;
Reaper *reaper = nullptr;

} // namespace

/*!
    Destroys \a process, in another thread if it is running.
*/
void QProcessTaskDeleter::operator()(QProcess *process) const {
    if (process->state() == QProcess::NotRunning) {
        delete process;
        return;
    }
    process->disconnect();
    const QMutexLocker locker(&reaperMutex);
    if (!reaper) {
        reaper = new Reaper;
        static const bool registered = [] {
            qAddPostRoutine(&QProcessTaskDeleter::syncAll);
            return true;
        }();
        Q_UNUSED(registered);
    }
    reaper->end(process);
}

/*!
    Waits until all processes that were canceled have ended and are destroyed.
*/
void QProcessTaskDeleter::syncAll() {
    const QMutexLocker locker(&reaperMutex);
    delete std::exchange(reaper, nullptr);
}

void QDefaultTaskAdapter<QProcess>::operator()(QProcess *task, QTaskInterface *iface) {
    QObject::connect(task, &QProcess::finished, iface, [iface](int exitCode, QProcess::ExitStatus status) {
        iface->reportDone(status == QProcess::NormalExit && exitCode == 0 ? DoneResult::Success : DoneResult::Error);
    });
    QObject::connect(task, &QProcess::errorOccurred, iface, [iface](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) // finished() follows the other errors that end a process
            iface->reportDone(DoneResult::Error);
    });
    task->start();
}

} // namespace QtTaskTree
