// MIT License - see LICENSE
#include <QtNetworkAuth/qabstractoauth2.h>
#include <QtNetworkAuth/qabstractoauthreplyhandler.h>

#include "qoauth_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>

#include <algorithm>
#include <climits>

/*!
    \class QAbstractOAuth2
    \brief The QAbstractOAuth2 class is the base of the OAuth 2.0 flows.

    It asks the token endpoint (tokenUrl()) for tokens and keeps what comes back: the access token, its
    expiration, the refresh token, the scope the service granted and an OpenID Connect ID token. With
    autoRefresh() on, it refreshes the access token refreshLeadTime() before it expires. prepareRequest() adds
    the access token to a request as a bearer token:

    \code
    QNetworkRequest request(QUrl("https://api.example.com/me"));
    flow->prepareRequest(&request, "GET");
    QNetworkReply *reply = manager->get(request);
    \endcode

    \differences
    \c requestedScopeTokens, \c grantedScopeTokens and \c refreshLeadTime are not Q_PROPERTYs, and there is no
    \c sslConfiguration. setNetworkRequestModifier() takes a callable, not a member function. The client
    secret is sent in the body of token requests (\c client_secret_post), never with HTTP Basic
    authentication. ID tokens are kept but not verified.
    \enddifferences

    \sa QOAuth2AuthorizationCodeFlow, QOAuth2DeviceAuthorizationFlow
*/

/*!
    \enum QAbstractOAuth2::NonceMode
    When the flow sends a nonce, which an OpenID Connect ID token repeats.
    \value Automatic When the requested scope has \c openid.
    \value Enabled Always.
    \value Disabled Never.
*/

namespace {

using Parameters = QMultiMap<QString, QVariant>;

QSet<QByteArray> scopeTokens(const QString &scope) {
    QSet<QByteArray> out;
    for (const QString &token : scope.split(QLatin1Char(' '), Qt::SkipEmptyParts))
        out.insert(token.toUtf8());
    return out;
}

} // namespace

/*!
    Constructs a flow with the given \a parent.
*/
QAbstractOAuth2::QAbstractOAuth2(QObject *parent) : QAbstractOAuth(parent) {
    m_refreshTimer.setSingleShot(true);
    connect(&m_refreshTimer, &QTimer::timeout, this, [this] {
        emit accessTokenAboutToExpire();
        if (m_autoRefresh && !m_refreshToken.isEmpty())
            refreshTokens();
    });
}

/*!
    Constructs a flow with the given \a parent that sends its requests with \a manager.
*/
QAbstractOAuth2::QAbstractOAuth2(QNetworkAccessManager *manager, QObject *parent) : QAbstractOAuth2(parent) {
    setNetworkAccessManager(manager);
}

/*!
    Destroys the flow.
*/
QAbstractOAuth2::~QAbstractOAuth2() = default;

/*!
    Returns \a url with the access token and \a parameters added to its query, for services that take the
    token there.
*/
QUrl QAbstractOAuth2::createAuthenticatedUrl(const QUrl &url, const QVariantMap &parameters) {
    if (token().isEmpty())
        qWarning("QAbstractOAuth2::createAuthenticatedUrl: there is no token");
    Parameters all;
    all.insert(QStringLiteral("access_token"), token());
    for (auto it = parameters.cbegin(); it != parameters.cend(); ++it)
        all.insert(it.key(), it.value());
    return QtOAuthPrivate::withParameters(url, all);
}

/*!
    Returns the requested scope as one string, its tokens separated by spaces.

    \sa requestedScopeTokens()
*/
QString QAbstractOAuth2::scope() const { return scopeParameter(); }

/*!
    Sets the requested scope to \a scope, tokens separated by spaces.
*/
void QAbstractOAuth2::setScope(const QString &scope) { setRequestedScopeTokens(scopeTokens(scope)); }

/*!
    Returns the scope tokens the flow asks for.
*/
QSet<QByteArray> QAbstractOAuth2::requestedScopeTokens() const { return m_requestedScope; }

/*!
    Sets the scope tokens the flow asks for to \a tokens.
*/
void QAbstractOAuth2::setRequestedScopeTokens(const QSet<QByteArray> &tokens) {
    if (m_requestedScope == tokens)
        return;
    m_requestedScope = tokens;
    emit requestedScopeTokensChanged(tokens);
    emit scopeChanged(scopeParameter());
}

/*!
    Returns the scope tokens the service granted: those of its answer, or the requested ones if it named none.
*/
QSet<QByteArray> QAbstractOAuth2::grantedScopeTokens() const { return m_grantedScope; }

/*!
    Returns the \c User-Agent of the flow's requests.
*/
QString QAbstractOAuth2::userAgent() const { return m_userAgent; }

/*!
    Sets the \c User-Agent of the flow's requests to \a userAgent.
*/
void QAbstractOAuth2::setUserAgent(const QString &userAgent) {
    if (m_userAgent == userAgent)
        return;
    m_userAgent = userAgent;
    emit userAgentChanged(userAgent);
}

/*!
    Returns the client secret.
*/
QString QAbstractOAuth2::clientIdentifierSharedKey() const { return m_clientSecret; }

/*!
    Sets the client secret to \a clientIdentifierSharedKey. Applications that run on the user's device cannot
    keep a secret: leave it empty and use PKCE.
*/
void QAbstractOAuth2::setClientIdentifierSharedKey(const QString &clientIdentifierSharedKey) {
    if (m_clientSecret == clientIdentifierSharedKey)
        return;
    m_clientSecret = clientIdentifierSharedKey;
    emit clientIdentifierSharedKeyChanged(clientIdentifierSharedKey);
}

/*!
    Returns the state, the random value the authorization code flow sends and expects back.
*/
QString QAbstractOAuth2::state() const { return m_state; }

/*!
    Sets the state to \a state.
*/
void QAbstractOAuth2::setState(const QString &state) {
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged(state);
}

/*!
    Returns when the access token expires, or an invalid date if the service did not say.
*/
QDateTime QAbstractOAuth2::expirationAt() const { return m_expiration; }

/*!
    Returns the refresh token.
*/
QString QAbstractOAuth2::refreshToken() const { return m_refreshToken; }

/*!
    Sets the refresh token to \a refreshToken, as one kept from an earlier run.
*/
void QAbstractOAuth2::setRefreshToken(const QString &refreshToken) {
    if (m_refreshToken == refreshToken)
        return;
    m_refreshToken = refreshToken;
    emit refreshTokenChanged(refreshToken);
}

/*!
    Returns the URL of the token endpoint.
*/
QUrl QAbstractOAuth2::tokenUrl() const { return m_tokenUrl; }

/*!
    Sets the URL of the token endpoint to \a tokenUrl.
*/
void QAbstractOAuth2::setTokenUrl(const QUrl &tokenUrl) {
    if (m_tokenUrl == tokenUrl)
        return;
    m_tokenUrl = tokenUrl;
    emit tokenUrlChanged(tokenUrl);
}

/*!
    Returns \c true if the flow refreshes the access token before it expires.
*/
bool QAbstractOAuth2::autoRefresh() const { return m_autoRefresh; }

/*!
    Turns refreshing the access token before it expires on or off, as \a enable tells. It needs a refresh
    token.
*/
void QAbstractOAuth2::setAutoRefresh(bool enable) {
    if (m_autoRefresh == enable)
        return;
    m_autoRefresh = enable;
    emit autoRefreshChanged(enable);
}

/*!
    Returns how long before the access token expires accessTokenAboutToExpire() is emitted and, with
    autoRefresh(), the token refreshed. Negative means the flow chooses: 30 seconds for tokens that live more
    than a minute, a tenth of their life for shorter ones.
*/
std::chrono::seconds QAbstractOAuth2::refreshLeadTime() const { return m_leadTime; }

/*!
    Sets the refresh lead time to \a leadTime.
*/
void QAbstractOAuth2::setRefreshLeadTime(std::chrono::seconds leadTime) {
    if (m_leadTime == leadTime)
        return;
    m_leadTime = leadTime;
    emit refreshLeadTimeChanged(leadTime);
    scheduleRefresh();
}

/*!
    Returns when the flow sends a nonce.
*/
QAbstractOAuth2::NonceMode QAbstractOAuth2::nonceMode() const { return m_nonceMode; }

/*!
    Sets when the flow sends a nonce to \a mode.
*/
void QAbstractOAuth2::setNonceMode(NonceMode mode) {
    if (m_nonceMode == mode)
        return;
    m_nonceMode = mode;
    emit nonceModeChanged(mode);
}

/*!
    Returns the nonce of the last authorization request.
*/
QString QAbstractOAuth2::nonce() const { return m_nonce; }

/*!
    Sets the nonce to \a nonce; the flow makes one when it is empty.
*/
void QAbstractOAuth2::setNonce(const QString &nonce) {
    if (m_nonce == nonce)
        return;
    m_nonce = nonce;
    emit nonceChanged(nonce);
}

/*!
    Returns the OpenID Connect ID token of the last answer, not verified.
*/
QString QAbstractOAuth2::idToken() const { return m_idToken; }

/*!
    \reimp

    Adds the access token to \a request as \c{Authorization: Bearer}, and the user agent; \a verb and
    \a body are not used.
*/
void QAbstractOAuth2::prepareRequest(QNetworkRequest *request, const QByteArray &verb, const QByteArray &body) {
    (void)verb;
    (void)body;
    if (!request)
        return;
    request->setRawHeader("Authorization", "Bearer " + token().toUtf8());
    request->setRawHeader("User-Agent", m_userAgent.toUtf8());
}

/*!
    \fn template <typename Functor> void QAbstractOAuth2::setNetworkRequestModifier(const QObject *context, Functor &&callback)

    Calls \a callback with each request the flow sends to the token endpoint, and the stage, while
    \a context lives, to add headers such as those of client authentication.
*/

/*!
    Removes the request modifier.
*/
void QAbstractOAuth2::clearNetworkRequestModifier() {
    m_requestContext = nullptr;
    m_requestModifier = nullptr;
}

/*!
    \internal Applies the request modifier to \a request at \a stage.
*/
void QAbstractOAuth2::modifyRequest(QNetworkRequest &request, Stage stage) {
    if (m_requestModifier && m_requestContext)
        m_requestModifier(request, stage);
}

/*!
    Asks the token endpoint for a new access token with the refresh token.
*/
void QAbstractOAuth2::refreshTokens() {
    if (m_refreshToken.isEmpty() || m_tokenUrl.isEmpty()) {
        qWarning("QAbstractOAuth2::refreshTokens: %s",
                 m_refreshToken.isEmpty() ? "there is no refresh token" : "there is no token URL");
        emit requestFailed(Error::ClientError);
        return;
    }
    setStatus(Status::RefreshingToken);
    Parameters parameters;
    parameters.insert(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    parameters.insert(QStringLiteral("refresh_token"), m_refreshToken);
    parameters.insert(QStringLiteral("client_id"), clientIdentifier());
    if (!m_clientSecret.isEmpty())
        parameters.insert(QStringLiteral("client_secret"), m_clientSecret);
    if (!m_requestedScope.isEmpty())
        parameters.insert(QStringLiteral("scope"), scopeParameter());
    requestToken(Stage::RefreshingAccessToken, parameters);
}

/*!
    \internal Returns the type of response the authorization request asks for: \c code.
*/
QString QAbstractOAuth2::responseType() const { return QStringLiteral("code"); }

/*!
    \internal Posts \a parameters, of \a stage, to the token endpoint.
*/
void QAbstractOAuth2::requestToken(Stage stage, QMultiMap<QString, QVariant> parameters) {
    if (const ModifyParametersFunction &modify = modifyParametersFunction())
        modify(stage, &parameters);
    connectReplyHandler();
    m_tokenStage = stage;
    QNetworkRequest request(m_tokenUrl);
    QByteArray body;
    if (contentType() == ContentType::Json) {
        QJsonObject object;
        for (auto it = parameters.cbegin(); it != parameters.cend(); ++it)
            object.insert(it.key(), QJsonValue::fromVariant(it.value()));
        body = QJsonDocument(object).toJson(QJsonDocument::Compact);
        request.setRawHeader("Content-Type", "application/json");
    } else {
        body = QtOAuthPrivate::encodeParameters(parameters);
        request.setRawHeader("Content-Type", "application/x-www-form-urlencoded");
    }
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", m_userAgent.toUtf8());
    modifyRequest(request, stage);
    QNetworkReply *reply = manager()->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        emit finished(reply);
        if (QAbstractOAuthReplyHandler *handler = replyHandler())
            handler->networkReplyFinished(reply);
        reply->deleteLater();
    });
}

// Connects the reply handler, once.
void QAbstractOAuth2::connectReplyHandler() {
    QAbstractOAuthReplyHandler *handler = replyHandler();
    if (m_connectedHandler == handler)
        return;
    if (m_connectedHandler)
        disconnect(m_connectedHandler, nullptr, this, nullptr);
    m_connectedHandler = handler;
    connect(handler, &QAbstractOAuthReplyHandler::tokensReceived, this,
            [this](const QVariantMap &tokens) { handleTokens(tokens); });
    connect(handler, &QAbstractOAuthReplyHandler::tokenRequestErrorOccurred, this,
            [this](Error e, const QString &text) { handleTokenError(e, text); });
    connect(handler, &QAbstractOAuthReplyHandler::callbackReceived, this,
            [this](const QVariantMap &values) { handleCallback(values); });
    connect(handler, &QAbstractOAuthReplyHandler::replyDataReceived, this,
            [this](const QByteArray &data) { emit replyDataReceived(data); });
}

/*!
    \internal Does nothing: the authorization code flow takes the callback.
*/
void QAbstractOAuth2::handleCallback(const QVariantMap &values) { (void)values; }

/*!
    \internal Reports an error that the service put in \a values; returns \c false if there is none.
*/
bool QAbstractOAuth2::reportServerError(const QVariantMap &values) {
    if (!values.contains(QStringLiteral("error")))
        return false;
    const QString code = values.value(QStringLiteral("error")).toString();
    const QString description = values.value(QStringLiteral("error_description")).toString();
    const QUrl uri(values.value(QStringLiteral("error_uri")).toString());
    emit serverReportedErrorOccurred(code, description, uri);
    emit error(code, description, uri);
    return true;
}

/*!
    \internal Takes \a tokens, the answer of the token endpoint.
*/
void QAbstractOAuth2::handleTokens(const QVariantMap &tokens) {
    const auto fail = [this](Error e) {
        if (status() == Status::RefreshingToken)
            setStatus(token().isEmpty() ? Status::NotAuthenticated : Status::Granted);
        emit requestFailed(e);
    };
    if (reportServerError(tokens)) {
        fail(Error::ServerError);
        return;
    }
    const QString accessToken = tokens.value(QStringLiteral("access_token")).toString();
    if (accessToken.isEmpty()) {
        qWarning("QAbstractOAuth2: the answer of the token endpoint has no access_token");
        fail(Error::OAuthTokenNotFoundError);
        return;
    }
    setToken(accessToken);
    bool ok = false;
    const qint64 expiresIn = tokens.value(QStringLiteral("expires_in")).toLongLong(&ok);
    const QDateTime expiration = ok && expiresIn > 0 ? QDateTime::currentDateTimeUtc().addSecs(expiresIn) : QDateTime();
    if (expiration != m_expiration) {
        m_expiration = expiration;
        emit expirationAtChanged(expiration);
    }
    if (tokens.contains(QStringLiteral("refresh_token")))
        setRefreshToken(tokens.value(QStringLiteral("refresh_token")).toString());
    const QSet<QByteArray> grantedScope = tokens.contains(QStringLiteral("scope"))
                                              ? scopeTokens(tokens.value(QStringLiteral("scope")).toString())
                                              : m_requestedScope;
    if (grantedScope != m_grantedScope) {
        m_grantedScope = grantedScope;
        emit grantedScopeTokensChanged(grantedScope);
    }
    const QString idToken = tokens.value(QStringLiteral("id_token")).toString();
    if (idToken != m_idToken) {
        m_idToken = idToken;
        emit idTokenChanged(idToken);
    }
    QVariantMap extra = tokens;
    for (const char *known : {"access_token", "token_type", "expires_in", "refresh_token", "scope", "id_token"})
        extra.remove(QLatin1String(known));
    setExtraTokens(extra);
    setStatus(Status::Granted);
    scheduleRefresh();
    emit granted();
}

/*!
    \internal Reports \a error of a request to the token endpoint, described by \a errorString.
*/
void QAbstractOAuth2::handleTokenError(Error error, const QString &errorString) {
    qWarning("QAbstractOAuth2: the token request failed: %s", errorString.toUtf8().constData());
    if (status() == Status::RefreshingToken)
        setStatus(token().isEmpty() ? Status::NotAuthenticated : Status::Granted);
    emit requestFailed(error);
}

/*!
    \internal Returns the requested scope as the scope parameter writes it.
*/
QString QAbstractOAuth2::scopeParameter() const {
    QList<QByteArray> tokens(m_requestedScope.cbegin(), m_requestedScope.cend());
    std::sort(tokens.begin(), tokens.end());
    return QString::fromUtf8(tokens.join(' '));
}

/*!
    \internal Returns the nonce of an authorization request, made if the mode asks for one, or an empty string.
*/
QString QAbstractOAuth2::nonceForRequest() {
    const bool wanted = m_nonceMode == NonceMode::Enabled ||
                        (m_nonceMode == NonceMode::Automatic && m_requestedScope.contains("openid"));
    if (!wanted)
        return QString();
    if (m_nonce.isEmpty())
        setNonce(QString::fromLatin1(generateRandomString(22)));
    return m_nonce;
}

void QAbstractOAuth2::scheduleRefresh() {
    m_refreshTimer.stop();
    if (!m_expiration.isValid())
        return;
    const qint64 lifeMs = QDateTime::currentDateTimeUtc().msecsTo(m_expiration);
    qint64 leadMs = 0;
    if (m_leadTime.count() >= 0)
        leadMs = static_cast<qint64>(m_leadTime.count()) * 1000;
    else
        leadMs = lifeMs > 60000 ? 30000 : lifeMs / 10;
    const qint64 wait = std::clamp<qint64>(lifeMs - leadMs, 0, INT_MAX);
    m_refreshTimer.start(static_cast<int>(wait));
}

#include "moc_qabstractoauth2.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
