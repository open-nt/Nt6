// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslconfiguration.h>
#endif
#include <QtRestconf/qrestconfrequest.h>

class QNetworkAccessManager;
class QNetworkRequest;
class QRestconfEventStream;
class QRestconfReply;
class QRestconfYangPatch;
class QYangContext;

class QRestconfClient : public QObject {
    Q_OBJECT
public:
    explicit QRestconfClient(QObject *parent = nullptr);
    explicit QRestconfClient(const QUrl &serverUrl, QObject *parent = nullptr);
    ~QRestconfClient() override;

    QUrl serverUrl() const { return m_serverUrl; }
    void setServerUrl(const QUrl &url);
    QString rootPath() const { return m_rootPath; }
    void setRootPath(const QString &path);
    QString userName() const { return m_user; }
    void setCredentials(const QString &userName, const QString &password);
#ifndef QT_NO_SSL
    QSslConfiguration sslConfiguration() const { return m_sslConfiguration; }
    void setSslConfiguration(const QSslConfiguration &configuration) { m_sslConfiguration = configuration; }
#endif
    QtRestconf::Encoding encoding() const { return m_encoding; }
    void setEncoding(QtRestconf::Encoding encoding) { m_encoding = encoding; }
    const QYangContext *schema() const { return m_schema; }
    void setSchema(const QYangContext *schema) { m_schema = schema; }
    int transferTimeout() const { return m_transferTimeout; }
    void setTransferTimeout(int timeout) { m_transferTimeout = timeout; }
    QNetworkAccessManager *networkAccessManager() const { return m_manager; }

    QRestconfReply *discover();

    QRestconfReply *get(const QRestconfRequest &request);
    QRestconfReply *post(const QRestconfRequest &request, const QByteArray &data);
    QRestconfReply *post(const QRestconfRequest &request, const QJsonObject &data);
    QRestconfReply *put(const QRestconfRequest &request, const QByteArray &data);
    QRestconfReply *put(const QRestconfRequest &request, const QJsonObject &data);
    QRestconfReply *patch(const QRestconfRequest &request, const QByteArray &data);
    QRestconfReply *patch(const QRestconfRequest &request, const QJsonObject &data);
    QRestconfReply *patch(const QRestconfRequest &request, const QRestconfYangPatch &patch);
    QRestconfReply *deleteResource(const QRestconfRequest &request);
    QRestconfReply *invoke(const QString &operation, const QJsonObject &input = QJsonObject());

    QRestconfEventStream *subscribe(const QString &streamName, const QDateTime &startTime = QDateTime(),
                                    const QDateTime &stopTime = QDateTime());
    QRestconfEventStream *subscribe(const QUrl &location, const QDateTime &startTime = QDateTime(),
                                    const QDateTime &stopTime = QDateTime());

private:
    QUrl resourceUrl(const QString &path, const QString &query = QString()) const;
    bool isOwnServer(const QUrl &url) const;
    QNetworkRequest networkRequest(const QUrl &url, const QByteArray &accept) const;
    // A body to send, or why there is none.
    struct Body {
        QByteArray bytes;
        QString error;
        QByteArray type;
    };
    QByteArray mediaType() const;
    Body encode(const QJsonObject &data, const QString &path) const;
    QRestconfReply *send(const QByteArray &verb, const QRestconfRequest &request, const Body &body = Body(),
                         bool raw = false);
    QRestconfReply *track(QNetworkRequest request, const QByteArray &verb, const Body &body, const QString &path,
                          bool raw);
    void openStream(QRestconfEventStream *stream, const QUrl &location, const QDateTime &startTime,
                    const QDateTime &stopTime);

    QNetworkAccessManager *m_manager = nullptr;
    QUrl m_serverUrl;
    QString m_rootPath = QStringLiteral("/restconf");
    QString m_user;
    QString m_password;
#ifndef QT_NO_SSL
    QSslConfiguration m_sslConfiguration = QSslConfiguration::defaultConfiguration();
#endif
    const QYangContext *m_schema = nullptr;
    QtRestconf::Encoding m_encoding = QtRestconf::Encoding::Json;
    int m_transferTimeout = 30000;
};
