// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstringlist.h>
#include <QtNetconf/qnetconfnamespace.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslconfiguration.h>
#endif

#include <memory>

class QIODevice;
class QNetconfReply;
class QTemporaryDir;
class QTimer;
namespace QtNetconfPrivate {
class MessageReader;
struct Message;
} // namespace QtNetconfPrivate

class QNetconfFilter {
public:
    QNetconfFilter() = default;
    QNetconfFilter(const QByteArray &subtree) : m_subtree(subtree) {}
    static QNetconfFilter xpath(const QString &expression, const QMap<QString, QString> &namespaces = {});

    bool isEmpty() const { return m_subtree.isEmpty() && m_xpath.isEmpty(); }
    QByteArray toXml() const;

private:
    QByteArray m_subtree;
    QString m_xpath;
    QMap<QString, QString> m_namespaces;
};

class QNetconfClient : public QObject {
    Q_OBJECT
public:
    explicit QNetconfClient(QObject *parent = nullptr);
    ~QNetconfClient() override;

    QString userName() const { return m_user; }
    void setUserName(const QString &userName) { m_user = userName; }
    void setPassword(const QString &password) { m_password = password; }
    QString sshProgram() const { return m_sshProgram; }
    void setSshProgram(const QString &program) { m_sshProgram = program; }
    QStringList sshArguments() const { return m_sshArguments; }
    void setSshArguments(const QStringList &arguments) { m_sshArguments = arguments; }
#ifndef QT_NO_SSL
    QSslConfiguration sslConfiguration() const { return m_sslConfiguration; }
    void setSslConfiguration(const QSslConfiguration &configuration) { m_sslConfiguration = configuration; }
#endif
    int replyTimeout() const { return m_replyTimeout; }
    void setReplyTimeout(int timeout) { m_replyTimeout = timeout; }

    void connectToHost(const QString &host, quint16 port = 830);
#ifndef QT_NO_SSL
    void connectToHostEncrypted(const QString &host, quint16 port = 6513);
#endif
    void connectToDevice(QIODevice *device);
    void close();
    void abort();

    QtNetconf::State state() const { return m_state; }
    QtNetconf::Error error() const { return m_error; }
    QString errorString() const { return m_errorString; }
    quint32 sessionId() const { return m_sessionId; }
    QStringList capabilities() const { return m_capabilities; }
    bool hasCapability(const QString &capability) const;

    QNetconfReply *rpc(const QByteArray &operation);
    QNetconfReply *get(const QNetconfFilter &filter = QNetconfFilter());
    QNetconfReply *getConfig(QtNetconf::Datastore source, const QNetconfFilter &filter = QNetconfFilter());
    QNetconfReply *editConfig(QtNetconf::Datastore target, const QByteArray &config,
                              QtNetconf::DefaultOperation operation = QtNetconf::DefaultOperation::Merge,
                              QtNetconf::ErrorOption option = QtNetconf::ErrorOption::StopOnError);
    QNetconfReply *copyConfig(QtNetconf::Datastore source, QtNetconf::Datastore target);
    QNetconfReply *deleteConfig(QtNetconf::Datastore target);
    QNetconfReply *lock(QtNetconf::Datastore target);
    QNetconfReply *unlock(QtNetconf::Datastore target);
    QNetconfReply *validate(QtNetconf::Datastore source);
    QNetconfReply *commit(const QString &persistId = QString());
    QNetconfReply *confirmedCommit(int timeout = 600, const QString &persist = QString(),
                                   const QString &persistId = QString());
    QNetconfReply *cancelCommit(const QString &persistId = QString());
    QNetconfReply *discardChanges();
    QNetconfReply *killSession(quint32 sessionId);
    QNetconfReply *getSchema(const QString &module, const QString &revision = QString());
    QNetconfReply *subscribe(const QString &stream = QString(), const QNetconfFilter &filter = QNetconfFilter(),
                             const QDateTime &startTime = QDateTime(), const QDateTime &stopTime = QDateTime());

Q_SIGNALS:
    /*!
        This signal is emitted when the session is ready for requests. capabilities() and sessionId() are known then.
    */
    void connected() { emitSignal(&QNetconfClient::connected); }
    /*!
        This signal is emitted when a session has ended, after errorOccurred() if it failed.
    */
    void disconnected() { emitSignal(&QNetconfClient::disconnected); }
    /*!
        This signal is emitted when the connection cannot be made or the session fails with \a error. errorString()
        says more.
    */
    void errorOccurred(QtNetconf::Error error) { emitSignal(&QNetconfClient::errorOccurred, error); }
    /*!
        This signal is emitted for each notification after subscribe(). \a event is the XML element of the event,
        which happened at \a eventTime.
    */
    void notificationReceived(const QByteArray &event, const QDateTime &eventTime) {
        emitSignal(&QNetconfClient::notificationReceived, event, eventTime);
    }
    /*!
        This signal is emitted when \a message is sent: the whole XML document of a greeting or a request, without the
        marks that separate messages, for example for a log. Configuration in it can hold secrets of the device; the
        password for SSH is never in it. Do not end the session or delete the client in a slot.

        \sa messageReceived()
    */
    void messageSent(const QByteArray &message) { emitSignal(&QNetconfClient::messageSent, message); }
    /*!
        This signal is emitted when \a message has arrived, before the client acts on it: the whole XML document of a
        greeting, an answer or a notification, as the server sent it. It need not be valid.

        \sa messageSent()
    */
    void messageReceived(const QByteArray &message) { emitSignal(&QNetconfClient::messageReceived, message); }

private:
    friend class QNetconfReply;
    bool begin();
    void attach(QIODevice *device, bool owned);
    void sendHello();
    bool readMessages();
    QNetconfReply *request(const QByteArray &operation, const QByteArray &fragment, bool closing);
    void handle(const QtNetconfPrivate::Message &message);
    void send(const QByteArray &message);
    void end(QtNetconf::Error error, const QString &text);
    void dropDevice();
    QString connectionError() const;

    QPointer<QIODevice> m_device;
    std::unique_ptr<QtNetconfPrivate::MessageReader> m_reader;
    std::unique_ptr<QTemporaryDir> m_askPass;
    QTimer *m_helloTimer = nullptr;
    QList<QNetconfReply *> m_pending;
    QString m_user;
    QString m_password;
    QString m_sshProgram = QStringLiteral("ssh");
    QStringList m_sshArguments;
#ifndef QT_NO_SSL
    QSslConfiguration m_sslConfiguration = QSslConfiguration::defaultConfiguration();
#endif
    QByteArray m_diagnostics; // what ssh wrote to its standard error
    QString m_errorString;
    QStringList m_capabilities;
    quint64 m_nextId = 1;
    quint32 m_sessionId = 0;
    int m_replyTimeout = 60000;
    QtNetconf::State m_state = QtNetconf::State::Unconnected;
    QtNetconf::Error m_error = QtNetconf::Error::NoError;
    bool m_deviceOwned = false;
};
