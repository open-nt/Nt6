// MIT License - see LICENSE
#pragma once

#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>

#include <functional>

class QAbstractOAuthReplyHandler;
class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

class QAbstractOAuth : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString clientIdentifier READ clientIdentifier WRITE setClientIdentifier NOTIFY clientIdentifierChanged)
    Q_PROPERTY(QString token READ token WRITE setToken NOTIFY tokenChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QVariantMap extraTokens READ extraTokens NOTIFY extraTokensChanged)
    Q_PROPERTY(QUrl authorizationUrl READ authorizationUrl WRITE setAuthorizationUrl NOTIFY authorizationUrlChanged)
    Q_PROPERTY(ContentType contentType READ contentType WRITE setContentType NOTIFY contentTypeChanged)

public:
    enum class Status { NotAuthenticated, TemporaryCredentialsReceived, Granted, RefreshingToken };
    Q_ENUM(Status)

    enum class Stage {
        RequestingTemporaryCredentials,
        RequestingAuthorization,
        RequestingAccessToken,
        RefreshingAccessToken
    };
    Q_ENUM(Stage)

    enum class Error {
        NoError,
        NetworkError,
        ServerError,
        OAuthTokenNotFoundError,
        OAuthTokenSecretNotFoundError,
        OAuthCallbackNotVerified,
        ClientError,
        ExpiredError
    };
    Q_ENUM(Error)

    enum class ContentType { WwwFormUrlEncoded, Json };
    Q_ENUM(ContentType)

    using ModifyParametersFunction = std::function<void(Stage, QMultiMap<QString, QVariant> *)>;

    ~QAbstractOAuth() override;

    QString clientIdentifier() const;
    void setClientIdentifier(const QString &clientIdentifier);
    QString token() const;
    void setToken(const QString &token);
    Status status() const;
    QUrl authorizationUrl() const;
    void setAuthorizationUrl(const QUrl &url);
    QVariantMap extraTokens() const;

    QAbstractOAuthReplyHandler *replyHandler() const;
    void setReplyHandler(QAbstractOAuthReplyHandler *handler);
    QNetworkAccessManager *networkAccessManager() const;
    void setNetworkAccessManager(QNetworkAccessManager *networkAccessManager);
    ModifyParametersFunction modifyParametersFunction() const;
    void setModifyParametersFunction(const ModifyParametersFunction &modifyParametersFunction);
    ContentType contentType() const;
    void setContentType(ContentType contentType);

    virtual void prepareRequest(QNetworkRequest *request, const QByteArray &verb,
                                const QByteArray &body = QByteArray()) = 0;

public slots:
    virtual void grant() = 0;

signals:
    /*!
        This signal is emitted when the client identifier changes to \a clientIdentifier.
    */
    void clientIdentifierChanged(const QString &clientIdentifier) {
        emitSignal(&QAbstractOAuth::clientIdentifierChanged, clientIdentifier);
    }
    /*!
        This signal is emitted when the token changes to \a token.
    */
    void tokenChanged(const QString &token) { emitSignal(&QAbstractOAuth::tokenChanged, token); }
    /*!
        This signal is emitted when the status changes to \a status.
    */
    void statusChanged(QAbstractOAuth::Status status) { emitSignal(&QAbstractOAuth::statusChanged, status); }
    /*!
        This signal is emitted when the authorization URL changes to \a url.
    */
    void authorizationUrlChanged(const QUrl &url) { emitSignal(&QAbstractOAuth::authorizationUrlChanged, url); }
    /*!
        This signal is emitted when the extra tokens change to \a tokens.
    */
    void extraTokensChanged(const QVariantMap &tokens) { emitSignal(&QAbstractOAuth::extraTokensChanged, tokens); }
    /*!
        This signal is emitted when the content type changes to \a contentType.
    */
    void contentTypeChanged(QAbstractOAuth::ContentType contentType) {
        emitSignal(&QAbstractOAuth::contentTypeChanged, contentType);
    }
    /*!
        This signal is emitted when a request of the flow fails with \a error.
    */
    void requestFailed(QAbstractOAuth::Error error) { emitSignal(&QAbstractOAuth::requestFailed, error); }
    /*!
        This signal is emitted when the user should open \a url in a browser to authorize the application.
        Connect it to QDesktopServices::openUrl().
    */
    void authorizeWithBrowser(const QUrl &url) { emitSignal(&QAbstractOAuth::authorizeWithBrowser, url); }
    /*!
        This signal is emitted when the authorization flow ends with a token.
    */
    void granted() { emitSignal(&QAbstractOAuth::granted); }
    /*!
        This signal is emitted when \a reply, of a request the flow made, finishes.
    */
    void finished(QNetworkReply *reply) { emitSignal(&QAbstractOAuth::finished, reply); }
    /*!
        This signal is emitted with \a data, the body of a reply of the token endpoint.
    */
    void replyDataReceived(const QByteArray &data) { emitSignal(&QAbstractOAuth::replyDataReceived, data); }

protected:
    explicit QAbstractOAuth(QObject *parent = nullptr);

    void setStatus(Status status);
    QString callback() const;
    virtual void resourceOwnerAuthorization(const QUrl &url, const QMultiMap<QString, QVariant> &parameters);
    static QByteArray generateRandomString(quint8 length);
    void setExtraTokens(const QVariantMap &tokens);
    // The manager of the flow: the one set, or one of its own made the first time.
    QNetworkAccessManager *manager();

private:
    QString m_clientIdentifier;
    QString m_token;
    Status m_status = Status::NotAuthenticated;
    QUrl m_authorizationUrl;
    QVariantMap m_extraTokens;
    QPointer<QAbstractOAuthReplyHandler> m_replyHandler;
    QAbstractOAuthReplyHandler *m_defaultReplyHandler = nullptr;
    QPointer<QNetworkAccessManager> m_manager;
    ModifyParametersFunction m_modifyParameters;
    ContentType m_contentType = ContentType::WwwFormUrlEncoded;
};
