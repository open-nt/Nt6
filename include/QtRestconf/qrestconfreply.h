// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtRestconf/qrestconferror.h>
#include <QtRestconf/qrestconfnamespace.h>

class QYangContext;

class QRestconfReply : public QObject {
    Q_OBJECT
public:
    ~QRestconfReply() override;

    QUrl url() const { return m_url; }
    bool isFinished() const { return m_finished; }
    bool isSuccessful() const { return m_finished && m_error == QtRestconf::Error::NoError; }

    QtRestconf::Error error() const { return m_error; }
    QString errorString() const { return m_errorString; }
    QList<QRestconfError> errors() const { return m_errors; }
    QNetworkReply::NetworkError networkError() const { return m_networkError; }
    int httpStatusCode() const { return m_status; }

    QJsonObject data() const { return m_data; }
    QJsonObject output() const;
    QByteArray body() const { return m_body; }
    QByteArray entityTag() const { return m_entityTag; }
    QDateTime lastModified() const { return m_lastModified; }
    QUrl location() const { return m_location; }

public Q_SLOTS:
    void abort();

Q_SIGNALS:
    /*!
        This signal is emitted once, when the server has answered or the request has failed. The reply stays valid
        until you delete it; use deleteLater() from a slot.
    */
    void finished() { emitSignal(&QRestconfReply::finished); }

private:
    friend class QRestconfClient;
    // How to turn the body of a successful answer into data.
    enum Decoding { Raw, FromJson, FromXml };
    QRestconfReply(QNetworkReply *network, QObject *parent);
    void readResponse(Decoding decoding, const QYangContext *schema = nullptr, const QString &path = QString());
    void fail(QtRestconf::Error error, const QString &text);
    void finish();

    QPointer<QNetworkReply> m_network;
    QUrl m_url;
    QUrl m_location;
    QByteArray m_body;
    QByteArray m_entityTag;
    QDateTime m_lastModified;
    QJsonObject m_data;
    QList<QRestconfError> m_errors;
    QString m_errorString;
    QtRestconf::Error m_error = QtRestconf::Error::NoError;
    QNetworkReply::NetworkError m_networkError = QNetworkReply::NoError;
    int m_status = 0;
    bool m_finished = false;
};
