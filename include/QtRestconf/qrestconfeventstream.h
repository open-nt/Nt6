// MIT License - see LICENSE
#pragma once

#include <QtCore/qdatetime.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtRestconf/qrestconferror.h>
#include <QtRestconf/qrestconfnamespace.h>

#include <memory>

class QRestconfReply;
class QYangContext;
namespace QtRestconfPrivate {
class EventParser;
}

class QRestconfEventStream : public QObject {
    Q_OBJECT
public:
    ~QRestconfEventStream() override;

    bool isOpen() const { return m_open && !m_finished; }
    bool isFinished() const { return m_finished; }
    QtRestconf::Error error() const { return m_error; }
    QString errorString() const { return m_errorString; }
    QList<QRestconfError> errors() const { return m_errors; }
    int httpStatusCode() const { return m_status; }

public Q_SLOTS:
    void close();

Q_SIGNALS:
    /*!
        This signal is emitted when the server has accepted the subscription.
    */
    void opened() { emitSignal(&QRestconfEventStream::opened); }
    /*!
        This signal is emitted for each \a notification of the server, which happened at \a eventTime. The object
        holds the content of \c ietf-restconf:notification: \c eventTime and the event itself, by its name, such as
        \c ietf-netconf-notifications:netconf-config-change.
    */
    void notificationReceived(const QJsonObject &notification, const QDateTime &eventTime) {
        emitSignal(&QRestconfEventStream::notificationReceived, notification, eventTime);
    }
    /*!
        This signal is emitted once, when the stream has ended: after close(), when the server ended it, or when it
        failed, which error() tells.
    */
    void finished() { emitSignal(&QRestconfEventStream::finished); }

private:
    friend class QRestconfClient;
    explicit QRestconfEventStream(QObject *parent);
    void setNetworkReply(QNetworkReply *network);
    void setLookup(QRestconfReply *lookup);
    void readHeaders();
    void readEvents();
    bool parseEvent(const QByteArray &event, QJsonObject *content, QString *error) const;
    void readEnd();
    void end(QtRestconf::Error error, const QString &text);
    void drop();

    QPointer<QNetworkReply> m_network;
    QPointer<QRestconfReply> m_lookup;
    std::unique_ptr<QtRestconfPrivate::EventParser> m_parser;
    QList<QRestconfError> m_errors;
    QString m_errorString;
    const QYangContext *m_schema = nullptr; // to read notifications in XML
    bool m_xml = false;
    QtRestconf::Error m_error = QtRestconf::Error::NoError;
    int m_status = 0;
    bool m_open = false;
    bool m_finished = false;
};
