// MIT License - see LICENSE
#pragma once

#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstringlist.h>

class QNetconfClient;
class QNetconfReply;
class QYangContext;

class QNetconfSchemaLoader : public QObject {
    Q_OBJECT
public:
    explicit QNetconfSchemaLoader(QNetconfClient *client, QYangContext *context, QObject *parent = nullptr);
    ~QNetconfSchemaLoader() override;

    void load(const QStringList &modules = QStringList());
    bool isRunning() const { return m_running; }
    QMap<QString, QString> availableModules() const { return m_available; }
    QStringList failedModules() const { return m_failed; }
    QString errorString() const { return m_errorString; }

Q_SIGNALS:
    /*!
        This signal is emitted for each module or submodule that has arrived, with its \a name, its \a revision, which
        may be empty, and its text \a yang, for example to keep it in a file.
    */
    void moduleReceived(const QString &name, const QString &revision, const QByteArray &yang) {
        emitSignal(&QNetconfSchemaLoader::moduleReceived, name, revision, yang);
    }
    /*!
        This signal is emitted when all modules have arrived or failed. \a complete is \c true if every one is there and
        the context has a schema; otherwise errorString() says what is wrong.
    */
    void finished(bool complete) { emitSignal(&QNetconfSchemaLoader::finished, complete); }

private:
    void readList(QNetconfReply *reply, const QStringList &wanted);
    void request(const QStringList &names);
    void readModule(QNetconfReply *reply, const QString &name);
    void finish();

    QPointer<QNetconfClient> m_client;
    QYangContext *m_context;
    QMap<QString, QString> m_available;
    QStringList m_requested;
    QStringList m_failed;
    QString m_errorString;
    int m_open = 0;
    bool m_running = false;
};
