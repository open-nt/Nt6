// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qobject.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstringlist.h>
#include <QtNetwork/qauthenticator.h>
#include <QtNetwork/qhstspolicy.h>
#include <QtNetwork/qnetworkproxy.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>

#include <memory>

class QIODevice;
class QAbstractNetworkCache;
class QHttpMultiPart;
class QNetworkCookieJar;

class QNetworkAccessManager : public QObject {
    Q_OBJECT
public:
    enum Operation {
        HeadOperation = 1,
        GetOperation,
        PutOperation,
        PostOperation,
        DeleteOperation,
        CustomOperation,
        UnknownOperation = 0
    };

    explicit QNetworkAccessManager(QObject *parent = nullptr);
    ~QNetworkAccessManager() override;

    QNetworkReply *head(const QNetworkRequest &request);
    QNetworkReply *get(const QNetworkRequest &request);
    QNetworkReply *post(const QNetworkRequest &request, const QByteArray &data);
    QNetworkReply *post(const QNetworkRequest &request, QIODevice *data);
    QNetworkReply *put(const QNetworkRequest &request, const QByteArray &data);
    QNetworkReply *put(const QNetworkRequest &request, QIODevice *data);
    QNetworkReply *post(const QNetworkRequest &request, QHttpMultiPart *multiPart);
    QNetworkReply *put(const QNetworkRequest &request, QHttpMultiPart *multiPart);
    QNetworkReply *deleteResource(const QNetworkRequest &request);
    QNetworkReply *sendCustomRequest(const QNetworkRequest &request, const QByteArray &verb,
                                     const QByteArray &data = QByteArray());
    QNetworkReply *sendCustomRequest(const QNetworkRequest &request, const QByteArray &verb, QIODevice *data);
    QNetworkReply *sendCustomRequest(const QNetworkRequest &request, const QByteArray &verb, QHttpMultiPart *multiPart);

    QNetworkProxy proxy() const;
    void setProxy(const QNetworkProxy &proxy);
    QNetworkProxyFactory *proxyFactory() const;
    void setProxyFactory(QNetworkProxyFactory *factory);

    QAbstractNetworkCache *cache() const;
    void setCache(QAbstractNetworkCache *cache);

    QNetworkCookieJar *cookieJar() const;
    void setCookieJar(QNetworkCookieJar *cookieJar);

    QStringList supportedSchemes() const;
    void clearAccessCache();
    void clearConnectionCache();

    QNetworkRequest::RedirectPolicy redirectPolicy() const;
    void setRedirectPolicy(QNetworkRequest::RedirectPolicy policy);
    bool autoDeleteReplies() const;
    void setAutoDeleteReplies(bool autoDelete);

    void setStrictTransportSecurityEnabled(bool enabled);
    bool isStrictTransportSecurityEnabled() const;
    void addStrictTransportSecurityHosts(const QList<QHstsPolicy> &knownHosts);
    QList<QHstsPolicy> strictTransportSecurityHosts() const;

    int transferTimeout() const;
    void setTransferTimeout(int timeout);
    std::chrono::milliseconds transferTimeoutAsDuration() const;
    void setTransferTimeout(std::chrono::milliseconds duration = QNetworkRequest::DefaultTransferTimeout);

signals:
    /*!
        This signal is emitted whenever \a reply finishes. The reply stays
        valid until you delete it; use deleteLater() from a slot.
    */
    void finished(QNetworkReply *reply) { emitSignal(&QNetworkAccessManager::finished, reply); }
    /*!
        This signal is emitted when the server of \a reply asks for credentials (HTTP status 401). A slot fills in
        the user name and the password of \a authenticator, and the request is sent again with them; if it leaves
        them empty, or gives the ones that failed already, the reply finishes with
        QNetworkReply::AuthenticationRequiredError. Credentials that worked are used again for the same server and
        realm without asking.

        \sa QAuthenticator
    */
    void authenticationRequired(QNetworkReply *reply, QAuthenticator *authenticator) {
        emitSignal(&QNetworkAccessManager::authenticationRequired, reply, authenticator);
    }

    /*!
        This signal is emitted when \a proxy asks for credentials (HTTP status 407, or a SOCKS 5 proxy that wants a
        user name). A slot fills in the user name and the password of \a authenticator, and the connection is made
        again with them; if it leaves them empty, or gives the ones that failed already, the reply finishes with
        QNetworkReply::ProxyAuthenticationRequiredError. Credentials that worked are used again for the same
        proxy without asking.

        \sa setProxy(), QNetworkProxy::setUser()
    */
    void proxyAuthenticationRequired(const QNetworkProxy &proxy, QAuthenticator *authenticator) {
        emitSignal(&QNetworkAccessManager::proxyAuthenticationRequired, proxy, authenticator);
    }

#ifndef QT_NO_SSL
    /*!
        This signal is emitted when the TLS handshake of \a reply has finished.
    */
    void encrypted(QNetworkReply *reply) { emitSignal(&QNetworkAccessManager::encrypted, reply); }
    /*!
        This signal is emitted if verifying the server of \a reply found
        \a errors. Unless a connected slot calls
        QNetworkReply::ignoreSslErrors(), the reply fails.
    */
    void sslErrors(QNetworkReply *reply, const QList<QSslError> &errors) {
        emitSignal(&QNetworkAccessManager::sslErrors, reply, errors);
    }
#endif

private:
    friend class QtPrivate::HttpReply;
    struct Credentials {
        QString origin;
        QString realm;
        QString user;
        QString password;
    };
    QNetworkReply *start(const QNetworkRequest &request, const QByteArray &verb, const QByteArray &body);
    QNetworkReply *startMultiPart(const QNetworkRequest &request, const QByteArray &verb, QHttpMultiPart *multiPart);
    QList<QNetworkProxy> proxiesFor(const QUrl &url) const;
    QUrl upgradedForHsts(const QUrl &url) const;
    void storeHstsHeader(const QUrl &url, const QByteArray &value);

    int m_timeout = 0;
    QList<Credentials> m_credentials;      // that worked, by server and realm
    QList<Credentials> m_proxyCredentials; // that worked, by proxy ("host:port" as the origin)
    QNetworkProxy m_proxy;
    std::unique_ptr<QNetworkProxyFactory> m_proxyFactory;
    QPointer<QAbstractNetworkCache> m_cache;
    mutable QPointer<QNetworkCookieJar> m_cookieJar;
    QNetworkRequest::RedirectPolicy m_redirectPolicy = QNetworkRequest::NoLessSafeRedirectPolicy;
    bool m_autoDelete = false;
    bool m_hstsEnabled = false;
    QList<QHstsPolicy> m_hsts; // one policy per host, possibly expired
};
