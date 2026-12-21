// MIT License - see LICENSE
#pragma once

#include <QtCore/qdatetime.h>
#include <QtCore/qset.h>
#include <QtCore/qtimer.h>
#include <QtNetworkAuth/qabstractoauth.h>

#include <chrono>
#include <functional>

class QNetworkRequest;

class QAbstractOAuth2 : public QAbstractOAuth {
    Q_OBJECT
    Q_PROPERTY(QString scope READ scope WRITE setScope NOTIFY scopeChanged)
    Q_PROPERTY(QString userAgent READ userAgent WRITE setUserAgent NOTIFY userAgentChanged)
    Q_PROPERTY(QString clientIdentifierSharedKey READ clientIdentifierSharedKey WRITE setClientIdentifierSharedKey
                   NOTIFY clientIdentifierSharedKeyChanged)
    Q_PROPERTY(QString state READ state WRITE setState NOTIFY stateChanged)
    Q_PROPERTY(QDateTime expiration READ expirationAt NOTIFY expirationAtChanged)
    Q_PROPERTY(QString refreshToken READ refreshToken WRITE setRefreshToken NOTIFY refreshTokenChanged)
    Q_PROPERTY(QUrl tokenUrl READ tokenUrl WRITE setTokenUrl NOTIFY tokenUrlChanged)
    Q_PROPERTY(bool autoRefresh READ autoRefresh WRITE setAutoRefresh NOTIFY autoRefreshChanged)
    Q_PROPERTY(NonceMode nonceMode READ nonceMode WRITE setNonceMode NOTIFY nonceModeChanged)
    Q_PROPERTY(QString nonce READ nonce WRITE setNonce NOTIFY nonceChanged)
    Q_PROPERTY(QString idToken READ idToken NOTIFY idTokenChanged)

public:
    enum class NonceMode { Automatic, Enabled, Disabled };
    Q_ENUM(NonceMode)

    explicit QAbstractOAuth2(QObject *parent = nullptr);
    explicit QAbstractOAuth2(QNetworkAccessManager *manager, QObject *parent = nullptr);
    ~QAbstractOAuth2() override;

    Q_INVOKABLE QUrl createAuthenticatedUrl(const QUrl &url, const QVariantMap &parameters = QVariantMap());

    QString scope() const;
    void setScope(const QString &scope);
    QSet<QByteArray> requestedScopeTokens() const;
    void setRequestedScopeTokens(const QSet<QByteArray> &tokens);
    QSet<QByteArray> grantedScopeTokens() const;
    QString userAgent() const;
    void setUserAgent(const QString &userAgent);
    QString clientIdentifierSharedKey() const;
    void setClientIdentifierSharedKey(const QString &clientIdentifierSharedKey);
    QString state() const;
    void setState(const QString &state);
    QDateTime expirationAt() const;
    QString refreshToken() const;
    void setRefreshToken(const QString &refreshToken);
    QUrl tokenUrl() const;
    void setTokenUrl(const QUrl &tokenUrl);
    bool autoRefresh() const;
    void setAutoRefresh(bool enable);
    std::chrono::seconds refreshLeadTime() const;
    void setRefreshLeadTime(std::chrono::seconds leadTime);
    NonceMode nonceMode() const;
    void setNonceMode(NonceMode mode);
    QString nonce() const;
    void setNonce(const QString &nonce);
    QString idToken() const;

    void prepareRequest(QNetworkRequest *request, const QByteArray &verb,
                        const QByteArray &body = QByteArray()) override;

    // Calls `callback` with each request the flow is about to send, while `context` lives.
    template <typename Functor> void setNetworkRequestModifier(const QObject *context, Functor &&callback) {
        m_requestContext = const_cast<QObject *>(context); // NOLINT(cppcoreguidelines-pro-type-const-cast)
        m_requestModifier = std::forward<Functor>(callback);
    }
    void clearNetworkRequestModifier();

public slots:
    void refreshTokens();

signals:
    /*!
        This signal is emitted when the requested scope changes to \a scope.
    */
    void scopeChanged(const QString &scope) { emitSignal(&QAbstractOAuth2::scopeChanged, scope); }
    /*!
        This signal is emitted when the requested scope tokens change to \a tokens.
    */
    void requestedScopeTokensChanged(const QSet<QByteArray> &tokens) {
        emitSignal(&QAbstractOAuth2::requestedScopeTokensChanged, tokens);
    }
    /*!
        This signal is emitted when the scope tokens the server granted change to \a tokens.
    */
    void grantedScopeTokensChanged(const QSet<QByteArray> &tokens) {
        emitSignal(&QAbstractOAuth2::grantedScopeTokensChanged, tokens);
    }
    /*!
        This signal is emitted when the user agent changes to \a userAgent.
    */
    void userAgentChanged(const QString &userAgent) { emitSignal(&QAbstractOAuth2::userAgentChanged, userAgent); }
    /*!
        This signal is emitted when the client secret changes to \a clientIdentifierSharedKey.
    */
    void clientIdentifierSharedKeyChanged(const QString &clientIdentifierSharedKey) {
        emitSignal(&QAbstractOAuth2::clientIdentifierSharedKeyChanged, clientIdentifierSharedKey);
    }
    /*!
        This signal is emitted when the state changes to \a state.
    */
    void stateChanged(const QString &state) { emitSignal(&QAbstractOAuth2::stateChanged, state); }
    /*!
        This signal is emitted when the expiration of the access token changes to \a expiration.
    */
    void expirationAtChanged(const QDateTime &expiration) {
        emitSignal(&QAbstractOAuth2::expirationAtChanged, expiration);
    }
    /*!
        This signal is emitted when the refresh token changes to \a refreshToken.
    */
    void refreshTokenChanged(const QString &refreshToken) {
        emitSignal(&QAbstractOAuth2::refreshTokenChanged, refreshToken);
    }
    /*!
        This signal is emitted when the token URL changes to \a tokenUrl.
    */
    void tokenUrlChanged(const QUrl &tokenUrl) { emitSignal(&QAbstractOAuth2::tokenUrlChanged, tokenUrl); }
    /*!
        This signal is emitted when automatic refreshing is turned on or off, as \a enable tells.
    */
    void autoRefreshChanged(bool enable) { emitSignal(&QAbstractOAuth2::autoRefreshChanged, enable); }
    /*!
        This signal is emitted when the refresh lead time changes to \a leadTime seconds.
    */
    void refreshLeadTimeChanged(std::chrono::seconds leadTime) {
        emitSignal(&QAbstractOAuth2::refreshLeadTimeChanged, leadTime);
    }
    /*!
        This signal is emitted when the nonce mode changes to \a mode.
    */
    void nonceModeChanged(QAbstractOAuth2::NonceMode mode) { emitSignal(&QAbstractOAuth2::nonceModeChanged, mode); }
    /*!
        This signal is emitted when the nonce changes to \a nonce.
    */
    void nonceChanged(const QString &nonce) { emitSignal(&QAbstractOAuth2::nonceChanged, nonce); }
    /*!
        This signal is emitted when the ID token changes to \a idToken.
    */
    void idTokenChanged(const QString &idToken) { emitSignal(&QAbstractOAuth2::idTokenChanged, idToken); }
    /*!
        This signal is emitted when the access token is about to expire, the refresh lead time before it does.
    */
    void accessTokenAboutToExpire() { emitSignal(&QAbstractOAuth2::accessTokenAboutToExpire); }
    /*!
        This signal is emitted when the server reports an error: \a error is its code, \a errorDescription its
        text and \a uri a page about it.
    */
    void serverReportedErrorOccurred(const QString &error, const QString &errorDescription, const QUrl &uri) {
        emitSignal(&QAbstractOAuth2::serverReportedErrorOccurred, error, errorDescription, uri);
    }
    /*!
        This signal is emitted with \a error, \a errorDescription and \a uri when the server reports an error.
        It is deprecated: use serverReportedErrorOccurred().
    */
    void error(const QString &error, const QString &errorDescription, const QUrl &uri) {
        emitSignal(&QAbstractOAuth2::error, error, errorDescription, uri);
    }

protected:
    virtual QString responseType() const;
    // Posts `parameters` to the token URL; the reply handler reads the answer.
    void requestToken(Stage stage, QMultiMap<QString, QVariant> parameters);
    // Takes the tokens of a reply of the token URL.
    virtual void handleTokens(const QVariantMap &tokens);
    // Takes the values the reply handler's callback received (the authorization code flow's redirect).
    virtual void handleCallback(const QVariantMap &values);
    // Reports an error of the token URL.
    void handleTokenError(Error error, const QString &errorString);
    // Applies the request modifier, if any, to `request` at `stage`.
    void modifyRequest(QNetworkRequest &request, Stage stage);
    // Reports an error that the server put in `values`; returns false if there is none.
    bool reportServerError(const QVariantMap &values);
    // The requested scope, as the scope parameter writes it.
    QString scopeParameter() const;
    // Makes the nonce, if the mode and the scope ask for one.
    QString nonceForRequest();

private:
    void scheduleRefresh();
    void connectReplyHandler();

    QSet<QByteArray> m_requestedScope;
    QSet<QByteArray> m_grantedScope;
    QString m_userAgent = QStringLiteral("QtOAuth/1.0 (+https://www.qt.io)");
    QString m_clientSecret;
    QString m_state;
    QDateTime m_expiration;
    QString m_refreshToken;
    QUrl m_tokenUrl;
    bool m_autoRefresh = false;
    std::chrono::seconds m_leadTime{-1};
    NonceMode m_nonceMode = NonceMode::Automatic;
    QString m_nonce;
    QString m_idToken;
    QTimer m_refreshTimer;
    QPointer<QObject> m_requestContext;
    std::function<void(QNetworkRequest &, Stage)> m_requestModifier;
    QPointer<QAbstractOAuthReplyHandler> m_connectedHandler;
    Stage m_tokenStage = Stage::RequestingAccessToken;
    friend class QOAuth2AuthorizationCodeFlow;
    friend class QOAuth2DeviceAuthorizationFlow;
};
