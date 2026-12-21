// MIT License - see LICENSE
#include <QtNetworkAuth/qabstractoauth.h>
#include <QtNetworkAuth/qoauthoobreplyhandler.h>

#include "qoauth_p.h"

#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qrandom.h>
#include <QtNetwork/qnetworkaccessmanager.h>

QByteArray QtOAuthPrivate::encodeParameters(const QMultiMap<QString, QVariant> &parameters) {
    QByteArray out;
    for (auto it = parameters.cbegin(); it != parameters.cend(); ++it) {
        if (!out.isEmpty())
            out += '&';
        out += QUrl::toPercentEncoding(it.key()) + '=' + QUrl::toPercentEncoding(it.value().toString());
    }
    return out;
}

QUrl QtOAuthPrivate::withParameters(const QUrl &url, const QMultiMap<QString, QVariant> &parameters) {
    QUrl out = url;
    QByteArray query = url.query(QUrl::FullyEncoded).toLatin1();
    const QByteArray added = encodeParameters(parameters);
    if (!query.isEmpty() && !added.isEmpty())
        query += '&';
    query += added;
    out.setQuery(QString::fromLatin1(query), QUrl::TolerantMode);
    return out;
}

QVariantMap QtOAuthPrivate::decodeParameters(const QByteArray &text) {
    QVariantMap out;
    for (const QByteArray &pair : text.split('&')) {
        if (pair.isEmpty())
            continue;
        const qsizetype eq = pair.indexOf('=');
        QByteArray name = eq < 0 ? pair : pair.left(eq);
        QByteArray value = eq < 0 ? QByteArray() : pair.mid(eq + 1);
        name.replace('+', ' ');
        value.replace('+', ' ');
        out.insert(QString::fromUtf8(QByteArray::fromPercentEncoding(name)),
                   QString::fromUtf8(QByteArray::fromPercentEncoding(value)));
    }
    return out;
}

QVariantMap QtOAuthPrivate::parseAnswer(const QByteArray &body, const QByteArray &contentType) {
    const QByteArray trimmed = body.trimmed();
    if (contentType.contains("json") || trimmed.startsWith('{')) {
        const QJsonDocument doc = QJsonDocument::fromJson(trimmed);
        return doc.isObject() ? doc.object().toVariantMap() : QVariantMap();
    }
    return decodeParameters(trimmed);
}

/*!
    \module NtNetworkAuth
    \title Nt Network Authorization
    \brief OAuth 2.0: the authorization code flow with PKCE, the device flow, and the handlers of their replies.
    \cmaketarget Nt::NetworkAuth

    Nt Network Authorization lets an application act for a user on a web service without seeing the user's
    password. QOAuth2AuthorizationCodeFlow sends the user to the service's sign-in page in a browser and takes
    the code the service sends back to a QOAuthHttpServerReplyHandler on the loopback address;
    QOAuth2DeviceAuthorizationFlow shows a code for the user to enter on another device, for a device with no
    browser. Both get an access token, refresh it before it expires and add it to requests.

    \sa {Using Nt Network Authorization}
*/

/*!
    \class QAbstractOAuth
    \brief The QAbstractOAuth class is the base of the OAuth flows.

    It keeps what every flow has: the client identifier, the token, the status, the authorization URL, the
    reply handler that receives the answers of the service, and the network access manager that sends the
    requests. Use QOAuth2AuthorizationCodeFlow or QOAuth2DeviceAuthorizationFlow.

    \differences
    There is no OAuth 1 (QOAuth1 and QOAuth1Signature), and none of the deprecated request functions
    (\c head(), \c get(), \c post(), \c put() and \c deleteResource()): send requests with a
    QNetworkAccessManager after prepareRequest().
    \enddifferences

    \sa QAbstractOAuth2
*/

/*!
    \enum QAbstractOAuth::Status
    Where the flow is.
    \value NotAuthenticated There is no token.
    \value TemporaryCredentialsReceived Temporary credentials were received; OAuth 1 only, unused in Nt.
    \value Granted There is a token.
    \value RefreshingToken The token is being refreshed.
*/

/*!
    \enum QAbstractOAuth::Stage
    The step of the flow that a request belongs to, as modifyParametersFunction() and the request modifier
    see it.
    \value RequestingTemporaryCredentials OAuth 1 only, unused in Nt.
    \value RequestingAuthorization Building the URL the user opens in a browser.
    \value RequestingAccessToken Asking for the token.
    \value RefreshingAccessToken Refreshing the token.
*/

/*!
    \enum QAbstractOAuth::Error
    Why a request of the flow failed.
    \value NoError No error.
    \value NetworkError The service could not be reached.
    \value ServerError The service answered with an error.
    \value OAuthTokenNotFoundError The answer had no token.
    \value OAuthTokenSecretNotFoundError OAuth 1 only, unused in Nt.
    \value OAuthCallbackNotVerified The callback did not match the request: its state was not the one sent.
    \value ClientError The flow could not make the request, as when a URL or the refresh token is missing.
    \value ExpiredError The code the user was to enter expired.
*/

/*!
    \enum QAbstractOAuth::ContentType
    How the flow writes the parameters of its requests.
    \value WwwFormUrlEncoded \c application/x-www-form-urlencoded, as OAuth 2.0 asks.
    \value Json \c application/json.
*/

/*!
    \typedef QAbstractOAuth::ModifyParametersFunction
    A function that changes the parameters of a request of the flow before it is sent, given the stage and
    the parameters.
*/

/*!
    Constructs a flow with the given \a parent.
*/
QAbstractOAuth::QAbstractOAuth(QObject *parent) : QObject(parent) {}

/*!
    Destroys the flow.
*/
QAbstractOAuth::~QAbstractOAuth() = default;

/*!
    Returns the client identifier, the identifier the service gave the application.
*/
QString QAbstractOAuth::clientIdentifier() const { return m_clientIdentifier; }

/*!
    Sets the client identifier to \a clientIdentifier.
*/
void QAbstractOAuth::setClientIdentifier(const QString &clientIdentifier) {
    if (m_clientIdentifier == clientIdentifier)
        return;
    m_clientIdentifier = clientIdentifier;
    emit clientIdentifierChanged(clientIdentifier);
}

/*!
    Returns the access token.
*/
QString QAbstractOAuth::token() const { return m_token; }

/*!
    Sets the access token to \a token, as one kept from an earlier run.
*/
void QAbstractOAuth::setToken(const QString &token) {
    if (m_token == token)
        return;
    m_token = token;
    emit tokenChanged(token);
}

/*!
    Returns the status of the flow.
*/
QAbstractOAuth::Status QAbstractOAuth::status() const { return m_status; }

/*!
    Sets the status to \a status.
*/
void QAbstractOAuth::setStatus(Status status) {
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged(status);
}

/*!
    Returns the authorization URL: the sign-in page of the authorization code flow, or the device
    authorization endpoint of the device flow.
*/
QUrl QAbstractOAuth::authorizationUrl() const { return m_authorizationUrl; }

/*!
    Sets the authorization URL to \a url.
*/
void QAbstractOAuth::setAuthorizationUrl(const QUrl &url) {
    if (m_authorizationUrl == url)
        return;
    m_authorizationUrl = url;
    emit authorizationUrlChanged(url);
}

/*!
    Returns the values of the last token answer that the flow does not use itself.
*/
QVariantMap QAbstractOAuth::extraTokens() const { return m_extraTokens; }

/*!
    Sets the extra tokens to \a tokens.
*/
void QAbstractOAuth::setExtraTokens(const QVariantMap &tokens) {
    if (m_extraTokens == tokens)
        return;
    m_extraTokens = tokens;
    emit extraTokensChanged(tokens);
}

/*!
    Returns the reply handler: the one set, or a QOAuthOobReplyHandler of the flow's own.
*/
QAbstractOAuthReplyHandler *QAbstractOAuth::replyHandler() const {
    if (m_replyHandler)
        return m_replyHandler;
    auto *self = const_cast<QAbstractOAuth *>(this); // NOLINT(cppcoreguidelines-pro-type-const-cast): made once
    if (!self->m_defaultReplyHandler)
        self->m_defaultReplyHandler = new QOAuthOobReplyHandler(self);
    return m_defaultReplyHandler;
}

/*!
    Sets the reply handler to \a handler, which receives the callback and the answers of the token endpoint.
    The flow does not own it.
*/
void QAbstractOAuth::setReplyHandler(QAbstractOAuthReplyHandler *handler) { m_replyHandler = handler; }

/*!
    Returns the network access manager that sends the flow's requests.
*/
QNetworkAccessManager *QAbstractOAuth::networkAccessManager() const { return m_manager; }

/*!
    Sets the network access manager to \a networkAccessManager. The flow does not own it.
*/
void QAbstractOAuth::setNetworkAccessManager(QNetworkAccessManager *networkAccessManager) {
    m_manager = networkAccessManager;
}

/*!
    \internal Returns the network access manager, making one owned by the flow if none was set.
*/
QNetworkAccessManager *QAbstractOAuth::manager() {
    if (!m_manager)
        m_manager = new QNetworkAccessManager(this);
    return m_manager;
}

/*!
    Returns the function that changes the parameters of the flow's requests.
*/
QAbstractOAuth::ModifyParametersFunction QAbstractOAuth::modifyParametersFunction() const { return m_modifyParameters; }

/*!
    Sets \a modifyParametersFunction to change the parameters of the flow's requests before they are sent.
*/
void QAbstractOAuth::setModifyParametersFunction(const ModifyParametersFunction &modifyParametersFunction) {
    m_modifyParameters = modifyParametersFunction;
}

/*!
    Returns how the parameters of requests are written.
*/
QAbstractOAuth::ContentType QAbstractOAuth::contentType() const { return m_contentType; }

/*!
    Sets how the parameters of requests are written to \a contentType.
*/
void QAbstractOAuth::setContentType(ContentType contentType) {
    if (m_contentType == contentType)
        return;
    m_contentType = contentType;
    emit contentTypeChanged(contentType);
}

/*!
    \fn void QAbstractOAuth::prepareRequest(QNetworkRequest *request, const QByteArray &verb, const QByteArray &body)
    Adds the flow's credentials to \a request, which is sent with \a verb and \a body.
*/

/*!
    \fn void QAbstractOAuth::grant()
    Starts the flow.
*/

/*!
    Returns the callback URL of the reply handler.
*/
QString QAbstractOAuth::callback() const { return replyHandler()->callback(); }

/*!
    Sends the user to \a url with \a parameters added to its query, by emitting authorizeWithBrowser().
*/
void QAbstractOAuth::resourceOwnerAuthorization(const QUrl &url, const QMultiMap<QString, QVariant> &parameters) {
    emit authorizeWithBrowser(QtOAuthPrivate::withParameters(url, parameters));
}

/*!
    Returns a random string of \a length characters from the unreserved characters of URLs, for states,
    nonces and code verifiers.
*/
QByteArray QAbstractOAuth::generateRandomString(quint8 length) {
    static const char characters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
    QByteArray out;
    out.reserve(length);
    for (quint8 i = 0; i < length; ++i)
        out.append(characters[QRandomGenerator::system()->bounded(static_cast<quint32>(sizeof(characters) - 1))]);
    return out;
}

#include "moc_qabstractoauth.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
