// MIT License - see LICENSE
//
// WorkerScript, of the QtQml.WorkerScript module: a script run by an engine of its own in a thread of its own.
#include "qqmlworkerscript_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qfile.h>
#include <QtCore/qthread.h>
#include <QtQml/qjsengine.h>
#include <QtQml/qjsvalue.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>

#include <memory>
#include <utility>

namespace QtQmlPrivate {

struct WorkerScriptEngine::Private {
    std::unique_ptr<QJSEngine> engine;
};

WorkerScriptEngine::WorkerScriptEngine(QObject *parent) : QObject(parent), d(std::make_unique<Private>()) {}

WorkerScriptEngine::~WorkerScriptEngine() = default;

void WorkerScriptEngine::load(const QString &code, const QUrl &url) {
    d->engine = std::make_unique<QJSEngine>();
    d->engine->installExtensions(QJSEngine::ConsoleExtension);
    // The script's WorkerScript: sendMessage() reaches reply(), and onMessage is what the script sets.
    QJSEngine::setObjectOwnership(this, QJSEngine::CppOwnership);
    d->engine->globalObject().setProperty(QStringLiteral("__ntWorker"), d->engine->newQObject(this));
    d->engine->evaluate(QStringLiteral("var WorkerScript = { onMessage: null, sendMessage: function (message) { "
                                       "__ntWorker.reply(message); } };"));
    const QJSValue result = d->engine->evaluate(code, url.toString());
    if (result.isError()) {
        qWarning().noquote() << url.toString() << ":" << result.property(QStringLiteral("lineNumber")).toInt() << ":"
                             << result.toString();
        emit loaded(false);
        return;
    }
    emit loaded(true);
}

void WorkerScriptEngine::shutdown() { d->engine.reset(); }

void WorkerScriptEngine::post(const QVariant &message) {
    if (!d->engine)
        return;
    const QJSValue handler =
        d->engine->globalObject().property(QStringLiteral("WorkerScript")).property(QStringLiteral("onMessage"));
    if (!handler.isCallable())
        return;
    const QJSValue result = handler.call({d->engine->toScriptValue(message)});
    if (result.isError())
        qWarning().noquote() << "WorkerScript:" << result.property(QStringLiteral("lineNumber")).toInt() << ":"
                             << result.toString();
}

} // namespace QtQmlPrivate

/*
    WorkerScript runs a script in a thread of its own. Messages, values that JSON could hold, go to it with
    sendMessage() and come back through onMessage:

    WorkerScript {
        id: worker
        source: "sum.js"
        onMessage: (messageObject) => console.log(messageObject.total)
    }
    // sum.js
    WorkerScript.onMessage = function (message) {
        WorkerScript.sendMessage({ total: message.values.reduce((a, b) => a + b, 0) })
    }
*/

QQmlWorkerScript::QQmlWorkerScript(QObject *parent) : QObject(parent) {}

QQmlWorkerScript::~QQmlWorkerScript() {
    if (m_thread) {
        // The script's engine goes in its own thread, then the thread stops.
        if (m_engine)
            QMetaObject::invokeMethod(m_engine, "shutdown", Qt::BlockingQueuedConnection);
        m_thread->quit();
        m_thread->wait();
        // The thread has stopped: its engine can go from here.
        delete m_engine.data();
        delete m_thread;
    }
}

void QQmlWorkerScript::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    if (m_complete)
        load();
}

void QQmlWorkerScript::componentComplete() {
    m_complete = true;
    load();
}

void QQmlWorkerScript::setReady(bool ready) {
    if (m_ready == ready)
        return;
    m_ready = ready;
    emit readyChanged();
}

void QQmlWorkerScript::load() {
    setReady(false);
    if (m_source.isEmpty())
        return;
    const QQmlContext *context = qmlContext(this);
    const QUrl url = context ? context->resolvedUrl(m_source) : m_source;
    QString path;
    if (url.isLocalFile())
        path = url.toLocalFile();
    else if (url.scheme() == QLatin1String("qrc"))
        path = QLatin1Char(':') + url.path();
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        qWarning().noquote() << "WorkerScript: cannot open" << url.toString();
        return;
    }
    const QString code = QString::fromUtf8(file.readAll());
    if (!m_thread) {
        m_thread = new QThread;
        m_thread->setObjectName(QStringLiteral("WorkerScript"));
        auto *engine = new QtQmlPrivate::WorkerScriptEngine;
        engine->moveToThread(m_thread);
        connect(engine, &QtQmlPrivate::WorkerScriptEngine::loaded, this, [this](bool ok) { setReady(ok); });
        connect(engine, &QtQmlPrivate::WorkerScriptEngine::replied, this,
                [this](const QVariant &reply) { emit message(reply); });
        m_engine = engine;
        m_thread->start();
    }
    QMetaObject::invokeMethod(m_engine, "load", Qt::QueuedConnection, Q_ARG(QString, code), Q_ARG(QUrl, url));
    for (const QVariant &message : std::exchange(m_pending, {}))
        QMetaObject::invokeMethod(m_engine, "post", Qt::QueuedConnection, Q_ARG(QVariant, message));
}

void QQmlWorkerScript::sendMessage(const QVariant &message) {
    if (!m_engine) {
        // Sent when the script is loaded.
        m_pending.append(message);
        return;
    }
    QMetaObject::invokeMethod(m_engine, "post", Qt::QueuedConnection, Q_ARG(QVariant, message));
}

#include "moc_qqmlworkerscript_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
