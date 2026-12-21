// MIT License - see LICENSE
#include <QtNetworkAuth/qoauth2authorizationcodeflow.h>

#include "qoauth_p.h"

#include <QtCore/qcryptographichash.h>
#include <QtCore/qdebug.h>

#include <algorithm>

/*!
    \class QOAuth2AuthorizationCodeFlow
    \brief The QOAuth2AuthorizationCodeFlow class signs a user in with the OAuth 2.0 authorization code flow.

    grant() sends the user to the service's sign-in page, by emitting authorizeWithBrowser(); the service
    sends the browser back to the reply handler's callback with a code, and the flow trades the code for tokens
    at the token endpoint. A QOAuthHttpServerReplyHandler receives the callback on the loopback address:

    \code
    auto *flow = new QOAuth2AuthorizationCodeFlow(this);
    flow->setAuthorizationUrl(QUrl("https://auth.example.com/authorize"));
    flow->setTokenUrl(QUrl("https://auth.example.com/token"));
    flow->setClientIdentifier("my-app");
    flow->setRequestedScopeTokens({"openid", "profile"});
    flow->setReplyHandler(new QOAuthHttpServerReplyHandler(1234, this));
    connect(flow, &QAbstractOAuth::authorizeWithBrowser, &QDesktopServices::openUrl);
    connect(flow, &QAbstractOAuth::granted, this, [flow] { qDebug() << "signed in" << flow->token(); });
    flow->grant();
    \endcode

    PKCE (RFC 7636) is on, with \c S256, unless setPkceMethod() turns it off. The state sent is checked when
    the callback comes back.

    \differences
    The state is made anew by each grant(). There is no QOAuthUriSchemeReplyHandler for callbacks to
    custom URL schemes.
    \enddifferences

    \sa QOAuthHttpServerReplyHandler, QOAuth2DeviceAuthorizationFlow
*/

/*!
    \enum QOAuth2AuthorizationCodeFlow::PkceMethod
    How the code challenge of PKCE is made from the code verifier.
    \value S256 The SHA-256 hash of the verifier, base64url encoded.
    \value Plain The verifier itself.
    \value None No PKCE.
*/

/*!
    Constructs a flow with the given \a parent.
*/
QOAuth2AuthorizationCodeFlow::QOAuth2AuthorizationCodeFlow(QObject *parent) : QAbstractOAuth2(parent) {}

/*!
    Constructs a flow with the given \a parent that sends its requests with \a manager.
*/
QOAuth2AuthorizationCodeFlow::QOAuth2AuthorizationCodeFlow(QNetworkAccessManager *manager, QObject *parent)
    : QAbstractOAuth2(manager, parent) {}

/*!
    Constructs a flow for the client \a clientIdentifier with the given \a parent that sends its requests with
    \a manager.
*/
QOAuth2AuthorizationCodeFlow::QOAuth2AuthorizationCodeFlow(const QString &clientIdentifier,
                                                           QNetworkAccessManager *manager, QObject *parent)
    : QAbstractOAuth2(manager, parent) {
    setClientIdentifier(clientIdentifier);
}

/*!
    Constructs a flow with the sign-in page \a authorizationUrl and the token endpoint \a accessTokenUrl, with
    the given \a parent, that sends its requests with \a manager.
*/
QOAuth2AuthorizationCodeFlow::QOAuth2AuthorizationCodeFlow(const QUrl &authorizationUrl, const QUrl &accessTokenUrl,
                                                           QNetworkAccessManager *manager, QObject *parent)
    : QAbstractOAuth2(manager, parent) {
    setAuthorizationUrl(authorizationUrl);
    setTokenUrl(accessTokenUrl);
}

/*!
    Constructs a flow for the client \a clientIdentifier with the sign-in page \a authorizationUrl and the
    token endpoint \a accessTokenUrl, with the given \a parent, that sends its requests with \a manager.
*/
QOAuth2AuthorizationCodeFlow::QOAuth2AuthorizationCodeFlow(const QString &clientIdentifier,
                                                           const QUrl &authorizationUrl, const QUrl &accessTokenUrl,
                                                           QNetworkAccessManager *manager, QObject *parent)
    : QOAuth2AuthorizationCodeFlow(authorizationUrl, accessTokenUrl, manager, parent) {
    setClientIdentifier(clientIdentifier);
}

/*!
    Destroys the flow.
*/
QOAuth2AuthorizationCodeFlow::~QOAuth2AuthorizationCodeFlow() = default;

/*!
    Returns the URL of the token endpoint, as tokenUrl() does.
*/
QUrl QOAuth2AuthorizationCodeFlow::accessTokenUrl() const { return tokenUrl(); }

/*!
    Sets the URL of the token endpoint to \a accessTokenUrl, as setTokenUrl() does.
*/
void QOAuth2AuthorizationCodeFlow::setAccessTokenUrl(const QUrl &accessTokenUrl) {
    if (tokenUrl() == accessTokenUrl)
        return;
    setTokenUrl(accessTokenUrl);
    emit accessTokenUrlChanged(accessTokenUrl);
}

/*!
    Sets how PKCE makes the code challenge to \a method, with a code verifier of \a length characters, between
    43 and 128.
*/
void QOAuth2AuthorizationCodeFlow::setPkceMethod(PkceMethod method, quint8 length) {
    m_pkceMethod = method;
    m_pkceLength = std::clamp<quint8>(length, 43, 128);
}

/*!
    Returns how PKCE makes the code challenge.
*/
QOAuth2AuthorizationCodeFlow::PkceMethod QOAuth2AuthorizationCodeFlow::pkceMethod() const { return m_pkceMethod; }

/*!
    Starts the flow: emits authorizeWithBrowser() with the sign-in page.
*/
void QOAuth2AuthorizationCodeFlow::grant() {
    if (authorizationUrl().isEmpty() || tokenUrl().isEmpty()) {
        qWarning("QOAuth2AuthorizationCodeFlow::grant: the authorization URL or the token URL is missing");
        emit requestFailed(Error::ClientError);
        return;
    }
    connectReplyHandler();
    setState(QString::fromLatin1(generateRandomString(16)));
    m_codeVerifier = m_pkceMethod == PkceMethod::None ? QByteArray() : generateRandomString(m_pkceLength);
    resourceOwnerAuthorization(authorizationUrl());
}

/*!
    Refreshes the access token, as refreshTokens() does.
*/
void QOAuth2AuthorizationCodeFlow::refreshAccessToken() { refreshTokens(); }

/*!
    Returns the URL of the sign-in page with the parameters of the request and \a parameters.
*/
QUrl QOAuth2AuthorizationCodeFlow::buildAuthenticateUrl(const QMultiMap<QString, QVariant> &parameters) {
    QMultiMap<QString, QVariant> all;
    all.insert(QStringLiteral("response_type"), responseType());
    all.insert(QStringLiteral("client_id"), clientIdentifier());
    all.insert(QStringLiteral("redirect_uri"), callback());
    if (!requestedScopeTokens().isEmpty())
        all.insert(QStringLiteral("scope"), scopeParameter());
    all.insert(QStringLiteral("state"), state());
    if (m_pkceMethod == PkceMethod::S256) {
        all.insert(QStringLiteral("code_challenge"),
                   QString::fromLatin1(QCryptographicHash::hash(m_codeVerifier, QCryptographicHash::Sha256)
                                           .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
        all.insert(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    } else if (m_pkceMethod == PkceMethod::Plain) {
        all.insert(QStringLiteral("code_challenge"), QString::fromLatin1(m_codeVerifier));
        all.insert(QStringLiteral("code_challenge_method"), QStringLiteral("plain"));
    }
    const QString nonce = nonceForRequest();
    if (!nonce.isEmpty())
        all.insert(QStringLiteral("nonce"), nonce);
    for (auto it = parameters.cbegin(); it != parameters.cend(); ++it)
        all.insert(it.key(), it.value());
    if (const ModifyParametersFunction &modify = modifyParametersFunction())
        modify(Stage::RequestingAuthorization, &all);
    return QtOAuthPrivate::withParameters(authorizationUrl(), all);
}

/*!
    \reimp

    Emits authorizeWithBrowser() with the sign-in page \a url and \a parameters, and the parameters of the
    flow.
*/
void QOAuth2AuthorizationCodeFlow::resourceOwnerAuthorization(const QUrl &url,
                                                              const QMultiMap<QString, QVariant> &parameters) {
    if (url != authorizationUrl())
        qWarning("QOAuth2AuthorizationCodeFlow: the URL is not the authorization URL");
    emit authorizeWithBrowser(buildAuthenticateUrl(parameters));
}

/*!
    \internal Takes the callback \a values: checks the state, then trades the code for tokens.
*/
void QOAuth2AuthorizationCodeFlow::handleCallback(const QVariantMap &values) {
    if (reportServerError(values)) {
        emit requestFailed(Error::ServerError);
        return;
    }
    if (values.value(QStringLiteral("state")).toString() != state()) {
        qWarning("QOAuth2AuthorizationCodeFlow: the state of the callback is not the one sent");
        emit requestFailed(Error::OAuthCallbackNotVerified);
        return;
    }
    const QString code = values.value(QStringLiteral("code")).toString();
    if (code.isEmpty()) {
        emit requestFailed(Error::OAuthTokenNotFoundError);
        return;
    }
    requestAccessToken(code);
}

/*!
    Asks the token endpoint for tokens with the authorization \a code.
*/
void QOAuth2AuthorizationCodeFlow::requestAccessToken(const QString &code) {
    QMultiMap<QString, QVariant> parameters;
    parameters.insert(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    parameters.insert(QStringLiteral("code"), code);
    parameters.insert(QStringLiteral("redirect_uri"), callback());
    parameters.insert(QStringLiteral("client_id"), clientIdentifier());
    if (!clientIdentifierSharedKey().isEmpty())
        parameters.insert(QStringLiteral("client_secret"), clientIdentifierSharedKey());
    if (!m_codeVerifier.isEmpty())
        parameters.insert(QStringLiteral("code_verifier"), QString::fromLatin1(m_codeVerifier));
    requestToken(Stage::RequestingAccessToken, parameters);
}

#include "moc_qoauth2authorizationcodeflow.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
