// MIT License - see LICENSE
#include <QtNetworkAuth/qoauth2deviceauthorizationflow.h>

#include "qoauth_p.h"

#include <QtCore/qdebug.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>

#include <algorithm>

/*!
    \class QOAuth2DeviceAuthorizationFlow
    \brief The QOAuth2DeviceAuthorizationFlow class signs a user in on a device without a browser, with the
    OAuth 2.0 device authorization grant.

    The device authorization grant (RFC 8628) suits devices that have no browser or no keyboard, such as a
    television or a panel: grant() asks the device authorization endpoint, authorizationUrl(), for a user code,
    and emits authorizeWithUserCode(). The application shows the code and the verification URL; the user opens
    the URL on a phone or a computer and enters the code, while the flow polls the token endpoint until the
    service hands out the tokens:

    \code
    auto *flow = new QOAuth2DeviceAuthorizationFlow(this);
    flow->setAuthorizationUrl(QUrl("https://auth.example.com/device"));
    flow->setTokenUrl(QUrl("https://auth.example.com/token"));
    flow->setClientIdentifier("my-tv-app");
    connect(flow, &QOAuth2DeviceAuthorizationFlow::authorizeWithUserCode, this,
            [](const QUrl &url, const QString &code) { qDebug() << "Open" << url << "and enter" << code; });
    connect(flow, &QAbstractOAuth::granted, this, [] { qDebug() << "signed in"; });
    flow->grant();
    \endcode

    Polling waits the interval the server asks for, five seconds if it names none, and slows down by five
    seconds each time the server answers \c slow_down. It stops when the tokens come, when the server reports
    an error, or when the user code expires, with QAbstractOAuth::Error::ExpiredError.

    \differences
    Polling uses the interval of the server and has no setter for it.
    \enddifferences

    \sa QOAuth2AuthorizationCodeFlow
*/

/*!
    Constructs a flow with the given \a parent.
*/
QOAuth2DeviceAuthorizationFlow::QOAuth2DeviceAuthorizationFlow(QObject *parent)
    : QOAuth2DeviceAuthorizationFlow(nullptr, parent) {}

/*!
    Constructs a flow with the given \a parent that sends its requests with \a manager.
*/
QOAuth2DeviceAuthorizationFlow::QOAuth2DeviceAuthorizationFlow(QNetworkAccessManager *manager, QObject *parent)
    : QAbstractOAuth2(manager, parent) {
    m_pollTimer.setSingleShot(true);
    connect(&m_pollTimer, &QTimer::timeout, this, &QOAuth2DeviceAuthorizationFlow::poll);
}

/*!
    Destroys the flow.
*/
QOAuth2DeviceAuthorizationFlow::~QOAuth2DeviceAuthorizationFlow() = default;

/*!
    Returns the code the user enters at the verification URL.
*/
QString QOAuth2DeviceAuthorizationFlow::userCode() const { return m_userCode; }

/*!
    Returns the URL where the user enters the user code.
*/
QUrl QOAuth2DeviceAuthorizationFlow::verificationUrl() const { return m_verificationUrl; }

/*!
    Returns the verification URL with the user code in it, if the server gave one; otherwise an empty URL.
*/
QUrl QOAuth2DeviceAuthorizationFlow::completeVerificationUrl() const { return m_completeVerificationUrl; }

/*!
    Returns \c true while the flow polls the token endpoint.
*/
bool QOAuth2DeviceAuthorizationFlow::isPolling() const { return m_polling; }

/*!
    Returns when the user code expires.
*/
QDateTime QOAuth2DeviceAuthorizationFlow::userCodeExpirationAt() const { return m_userCodeExpiration; }

/*!
    Starts the flow: asks the device authorization endpoint for a user code.
*/
void QOAuth2DeviceAuthorizationFlow::grant() {
    if (authorizationUrl().isEmpty() || tokenUrl().isEmpty()) {
        qWarning("QOAuth2DeviceAuthorizationFlow::grant: the authorization URL or the token URL is missing");
        emit requestFailed(Error::ClientError);
        return;
    }
    stopTokenPolling();
    connectReplyHandler();
    QMultiMap<QString, QVariant> parameters;
    parameters.insert(QStringLiteral("client_id"), clientIdentifier());
    if (!requestedScopeTokens().isEmpty())
        parameters.insert(QStringLiteral("scope"), scopeParameter());
    const QString nonce = nonceForRequest();
    if (!nonce.isEmpty())
        parameters.insert(QStringLiteral("nonce"), nonce);
    if (const ModifyParametersFunction &modify = modifyParametersFunction())
        modify(Stage::RequestingAuthorization, &parameters);
    QNetworkRequest request(authorizationUrl());
    request.setRawHeader("Content-Type", "application/x-www-form-urlencoded");
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", userAgent().toUtf8());
    modifyRequest(request, Stage::RequestingAuthorization);
    QNetworkReply *reply = manager()->post(request, QtOAuthPrivate::encodeParameters(parameters));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        authorizationReplyFinished(reply);
        reply->deleteLater();
    });
}

void QOAuth2DeviceAuthorizationFlow::authorizationReplyFinished(QNetworkReply *reply) {
    const QByteArray body = reply->readAll();
    const QVariantMap values = QtOAuthPrivate::parseAnswer(body, reply->rawHeader("Content-Type"));
    if (reportServerError(values)) {
        emit requestFailed(Error::ServerError);
        return;
    }
    if (reply->error() != QNetworkReply::NoError && values.isEmpty()) {
        qWarning() << "QOAuth2DeviceAuthorizationFlow: the device authorization request failed:"
                   << reply->errorString();
        emit requestFailed(Error::NetworkError);
        return;
    }
    const QString userCode = values.value(QStringLiteral("user_code")).toString();
    const QByteArray deviceCode = values.value(QStringLiteral("device_code")).toString().toUtf8();
    QUrl verification(values.value(QStringLiteral("verification_uri")).toString());
    if (verification.isEmpty())
        verification = QUrl(values.value(QStringLiteral("verification_url")).toString());
    if (userCode.isEmpty() || deviceCode.isEmpty() || verification.isEmpty()) {
        qWarning("QOAuth2DeviceAuthorizationFlow: the answer has no user_code, device_code or verification_uri");
        emit requestFailed(Error::ServerError);
        return;
    }
    const QUrl complete(values.value(QStringLiteral("verification_uri_complete")).toString());
    bool ok = false;
    const qint64 expiresIn = values.value(QStringLiteral("expires_in")).toLongLong(&ok);
    const QDateTime expiration = ok && expiresIn > 0 ? QDateTime::currentDateTimeUtc().addSecs(expiresIn) : QDateTime();
    const int interval = values.value(QStringLiteral("interval")).toInt(&ok);
    m_interval = ok && interval >= 0 ? interval : 5;
    m_deviceCode = deviceCode;
    if (userCode != m_userCode) {
        m_userCode = userCode;
        emit userCodeChanged(userCode);
    }
    if (verification != m_verificationUrl) {
        m_verificationUrl = verification;
        emit verificationUrlChanged(verification);
    }
    if (complete != m_completeVerificationUrl) {
        m_completeVerificationUrl = complete;
        emit completeVerificationUrlChanged(complete);
    }
    if (expiration != m_userCodeExpiration) {
        m_userCodeExpiration = expiration;
        emit userCodeExpirationAtChanged(expiration);
    }
    emit authorizeWithUserCode(verification, userCode, complete);
    startTokenPolling();
}

/*!
    Starts polling the token endpoint for the tokens. Returns \c false if there is no device code to poll
    with, or if the user code has expired; otherwise returns \c true. grant() starts polling itself.

    \sa stopTokenPolling()
*/
bool QOAuth2DeviceAuthorizationFlow::startTokenPolling() {
    if (m_deviceCode.isEmpty() || tokenUrl().isEmpty()) {
        qWarning("QOAuth2DeviceAuthorizationFlow::startTokenPolling: there is no device code");
        return false;
    }
    if (m_userCodeExpiration.isValid() && QDateTime::currentDateTimeUtc() >= m_userCodeExpiration) {
        qWarning("QOAuth2DeviceAuthorizationFlow::startTokenPolling: the user code has expired");
        return false;
    }
    if (!m_polling) {
        setPolling(true);
        m_pollTimer.start(std::chrono::seconds(m_interval));
    }
    return true;
}

/*!
    Stops polling the token endpoint.

    \sa startTokenPolling()
*/
void QOAuth2DeviceAuthorizationFlow::stopTokenPolling() {
    m_pollTimer.stop();
    setPolling(false);
}

void QOAuth2DeviceAuthorizationFlow::poll() {
    if (!m_polling)
        return;
    if (m_userCodeExpiration.isValid() && QDateTime::currentDateTimeUtc() >= m_userCodeExpiration) {
        stopTokenPolling();
        emit requestFailed(Error::ExpiredError);
        return;
    }
    QMultiMap<QString, QVariant> parameters;
    parameters.insert(QStringLiteral("grant_type"), QStringLiteral("urn:ietf:params:oauth:grant-type:device_code"));
    parameters.insert(QStringLiteral("device_code"), QString::fromUtf8(m_deviceCode));
    parameters.insert(QStringLiteral("client_id"), clientIdentifier());
    if (!clientIdentifierSharedKey().isEmpty())
        parameters.insert(QStringLiteral("client_secret"), clientIdentifierSharedKey());
    requestToken(Stage::RequestingAccessToken, parameters);
}

void QOAuth2DeviceAuthorizationFlow::setPolling(bool polling) {
    if (m_polling == polling)
        return;
    m_polling = polling;
    emit pollingChanged(polling);
}

/*!
    \reimp

    While polling, an answer of \c authorization_pending or \c slow_down in \a tokens polls again; other
    answers stop polling and are handled as by QAbstractOAuth2.
*/
void QOAuth2DeviceAuthorizationFlow::handleTokens(const QVariantMap &tokens) {
    if (m_polling) {
        const QString code = tokens.value(QStringLiteral("error")).toString();
        if (code == QLatin1String("authorization_pending") || code == QLatin1String("slow_down")) {
            if (code == QLatin1String("slow_down"))
                m_interval += 5;
            m_pollTimer.start(std::chrono::seconds(m_interval));
            return;
        }
        stopTokenPolling();
        if (code == QLatin1String("expired_token")) {
            reportServerError(tokens);
            emit requestFailed(Error::ExpiredError);
            return;
        }
    }
    QAbstractOAuth2::handleTokens(tokens);
}

#include "moc_qoauth2deviceauthorizationflow.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
