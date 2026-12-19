// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmlparserstatus.h>

#include <memory>

class QThread;

namespace QtQmlPrivate {

// The side of a WorkerScript that lives in its thread: a JavaScript engine of its own that runs the script, and
// the WorkerScript object of the script, whose onMessage it calls and whose sendMessage() it answers.
class WorkerScriptEngine : public QObject {
    Q_OBJECT

public:
    explicit WorkerScriptEngine(QObject *parent = nullptr);
    ~WorkerScriptEngine() override;

    // Runs `code`, read from `url`, in a new engine.
    Q_INVOKABLE void load(const QString &code, const QUrl &url);
    // Calls WorkerScript.onMessage of the script with `message`.
    Q_INVOKABLE void post(const QVariant &message);
    // Called by the script's WorkerScript.sendMessage().
    Q_INVOKABLE void reply(const QVariant &message) { emit replied(message); }
    // Deletes the engine, in the thread that made it.
    Q_INVOKABLE void shutdown();

signals:
    void loaded(bool ok) { emitSignal(&WorkerScriptEngine::loaded, ok); }
    void replied(const QVariant &message) { emitSignal(&WorkerScriptEngine::replied, message); }

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace QtQmlPrivate

// WorkerScript: runs a script in a thread of its own, and passes messages to it and back.
class QQmlWorkerScript : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    explicit QQmlWorkerScript(QObject *parent = nullptr);
    ~QQmlWorkerScript() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    bool ready() const { return m_ready; }

    Q_INVOKABLE void sendMessage(const QVariant &message);

    void classBegin() override {}
    void componentComplete() override;

signals:
    void sourceChanged() { emitSignal(&QQmlWorkerScript::sourceChanged); }
    void readyChanged() { emitSignal(&QQmlWorkerScript::readyChanged); }
    void message(const QVariant &messageObject) { emitSignal(&QQmlWorkerScript::message, messageObject); }

private:
    void load();
    void setReady(bool ready);

    QUrl m_source;
    QThread *m_thread = nullptr;
    QPointer<QtQmlPrivate::WorkerScriptEngine> m_engine;
    QVariantList m_pending; // messages sent before the script was loaded
    bool m_ready = false;
    bool m_complete = false;
};
