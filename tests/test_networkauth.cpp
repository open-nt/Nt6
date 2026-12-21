// MIT License - see LICENSE
//
// Tests for Nt Network Authorization: the authorization code flow with PKCE against a fake OAuth server on the
// loopback address, the redirect taken by QOAuthHttpServerReplyHandler from a simulated browser, refreshing,
// errors, and the device authorization flow.
#include <QtCore/qcoreapplication.h>
#include <QtCore/qcryptographichash.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qtimer.h>
#include <QtCore/qurlquery.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>
#include <QtNetworkAuth/qoauth2authorizationcodeflow.h>
#include <QtNetworkAuth/qoauth2deviceauthorizationflow.h>
#include <QtNetworkAuth/qoauthhttpserverreplyhandler.h>
#include <QtNetworkAuth/qoauthoobreplyhandler.h>

#include <cstdio>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool waitFor(const std::function<bool()> &cond, int timeoutMs = 5000) {
    if (cond())
        return true;
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] {
        if (cond())
            loop.quit();
    });
    poll.start(2);
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    return cond();
}

namespace {

struct Request {
    QByteArray method;
    QByteArray path;
    QMap<QByteArray, QByteArray> headers; // names in lower case
    QByteArray body;
    QVariantMap form() const {
        if (headers.value("content-type") == "application/json")
            return QJsonDocument::fromJson(body).object().toVariantMap();
        QVariantMap values;
        const QUrlQuery query(QString::fromUtf8(body));
        for (const auto &item : query.queryItems(QUrl::FullyDecoded))
            values.insert(item.first, item.second);
        return values;
    }
};

struct Answer {
    int status = 200;
    QByteArray body;
    QByteArray contentType = "application/json";
};

// A tiny HTTP/1.1 server: one request per connection, answered by `handler`.
class FakeServer : public QObject {
public:
    std::function<Answer(const Request &)> handler;
    QList<Request> requests;

    FakeServer() {
        m_server.listen(QHostAddress(QHostAddress::LocalHost), 0);
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
            }
        });
    }
    QUrl url(const char *path) const {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(QLatin1String(path)));
    }
    QList<Request> requestsTo(const QByteArray &path) const {
        QList<Request> found;
        for (const Request &r : requests)
            if (r.path == path)
                found.append(r);
        return found;
    }

private:
    void read(QTcpSocket *socket) {
        QByteArray &data = m_buffers[socket];
        data += socket->readAll();
        const qsizetype end = data.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        Request r;
        const QList<QByteArray> lines = data.left(end).split('\n');
        const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
        r.method = first.value(0);
        r.path = first.value(1);
        for (qsizetype i = 1; i < lines.size(); ++i) {
            const qsizetype colon = lines.at(i).indexOf(':');
            if (colon > 0)
                r.headers.insert(lines.at(i).left(colon).trimmed().toLower(), lines.at(i).mid(colon + 1).trimmed());
        }
        const qsizetype length = r.headers.value("content-length").toLongLong();
        if (data.size() < end + 4 + length)
            return;
        r.body = data.mid(end + 4, length);
        m_buffers.remove(socket);
        requests.append(r);
        const Answer a = handler ? handler(r) : Answer{404, "{}"};
        const QByteArray reason = a.status == 200 ? "OK" : "Error";
        socket->write("HTTP/1.1 " + QByteArray::number(a.status) + ' ' + reason + "\r\nContent-Type: " + a.contentType +
                      "\r\nContent-Length: " + QByteArray::number(a.body.size()) + "\r\nConnection: close\r\n\r\n" +
                      a.body);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
    QMap<QTcpSocket *, QByteArray> m_buffers;
};

QByteArray json(const QVariantMap &values) {
    return QJsonDocument(QJsonObject::fromVariantMap(values)).toJson(QJsonDocument::Compact);
}

QVariantMap queryOf(const QUrl &url) {
    QVariantMap values;
    for (const auto &item : QUrlQuery(url).queryItems(QUrl::FullyDecoded))
        values.insert(item.first, item.second);
    return values;
}

// The browser: opens `url` and returns the status.
int browse(QNetworkAccessManager &manager, const QUrl &url) {
    QNetworkReply *reply = manager.get(QNetworkRequest(url));
    bool done = false;
    QObject::connect(reply, &QNetworkReply::finished, [&] { done = true; });
    waitFor([&] { return done; });
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    reply->deleteLater();
    return status;
}

} // namespace

static void testAuthorizationCodeFlow() {
    FakeServer server;
    QString issuedCode = QStringLiteral("code-123");
    server.handler = [&](const Request &r) -> Answer {
        if (r.path != "/token")
            return {404, "{}"};
        const QVariantMap form = r.form();
        if (form.value("grant_type") == "authorization_code")
            return {200, json({{"access_token", "AT1"},
                               {"token_type", "Bearer"},
                               {"expires_in", 3600},
                               {"refresh_token", "RT1"},
                               {"scope", "openid profile"},
                               {"id_token", "ID1"},
                               {"custom", "x"}})};
        if (form.value("grant_type") == "refresh_token")
            return {200, json({{"access_token", "AT2"}, {"expires_in", 3600}})};
        return {400, json({{"error", "unsupported_grant_type"}})};
    };

    QNetworkAccessManager manager;
    QOAuth2AuthorizationCodeFlow flow(QStringLiteral("client-1"), server.url("/authorize"), server.url("/token"),
                                      &manager);
    flow.setClientIdentifierSharedKey(QStringLiteral("s3cret"));
    flow.setRequestedScopeTokens({"openid", "profile"});
    auto *handler = new QOAuthHttpServerReplyHandler(&flow);
    handler->setCallbackPath(QStringLiteral("/cb"));
    CHECK(handler->isListening() && handler->port() != 0);
    CHECK(handler->callback() == QStringLiteral("http://127.0.0.1:%1/cb").arg(handler->port()));
    flow.setReplyHandler(handler);
    CHECK(flow.accessTokenUrl() == server.url("/token"));

    QUrl opened;
    QObject::connect(&flow, &QAbstractOAuth::authorizeWithBrowser, [&](const QUrl &url) { opened = url; });
    int grantedCount = 0;
    QObject::connect(&flow, &QAbstractOAuth::granted, [&] { ++grantedCount; });
    QVariantMap callbackValues;
    QObject::connect(handler, &QAbstractOAuthReplyHandler::callbackReceived,
                     [&](const QVariantMap &v) { callbackValues = v; });

    flow.grant();
    CHECK(opened.isValid());
    const QVariantMap q = queryOf(opened);
    CHECK(opened.path() == "/authorize");
    CHECK(q.value("response_type") == "code");
    CHECK(q.value("client_id") == "client-1");
    CHECK(q.value("redirect_uri") == handler->callback());
    CHECK(q.value("state").toString() == flow.state() && !flow.state().isEmpty());
    CHECK(q.value("code_challenge_method") == "S256");
    CHECK(q.value("nonce").toString() == flow.nonce() && !flow.nonce().isEmpty()); // openid asks for one
    const QStringList scope = q.value("scope").toString().split(' ');
    CHECK(scope.size() == 2 && scope.contains("openid") && scope.contains("profile"));

    // The browser comes back with the code.
    QUrl redirect(handler->callback());
    redirect.setQuery(QStringLiteral("code=%1&state=%2").arg(issuedCode, flow.state()));
    CHECK(browse(manager, redirect) == 200);
    CHECK(callbackValues.value("code") == issuedCode);
    CHECK(waitFor([&] { return grantedCount == 1; }));
    CHECK(flow.status() == QAbstractOAuth::Status::Granted);
    CHECK(flow.token() == "AT1");
    CHECK(flow.refreshToken() == "RT1");
    CHECK(flow.idToken() == "ID1");
    CHECK(flow.grantedScopeTokens() == (QSet<QByteArray>{"openid", "profile"}));
    CHECK(flow.extraTokens().value("custom") == "x" && !flow.extraTokens().contains("access_token"));
    CHECK(flow.expirationAt().isValid() && QDateTime::currentDateTimeUtc().secsTo(flow.expirationAt()) > 3500);

    // The token request carries the code, the PKCE verifier that matches the challenge, and the secret.
    const QList<Request> tokens = server.requestsTo("/token");
    CHECK(tokens.size() == 1);
    const QVariantMap form = tokens.value(0).form();
    CHECK(tokens.value(0).method == "POST");
    CHECK(tokens.value(0).headers.value("content-type") == "application/x-www-form-urlencoded");
    CHECK(form.value("code") == issuedCode && form.value("client_id") == "client-1" &&
          form.value("client_secret") == "s3cret" && form.value("redirect_uri") == handler->callback());
    const QByteArray verifier = form.value("code_verifier").toString().toLatin1();
    CHECK(verifier.size() == 43);
    CHECK(QCryptographicHash::hash(verifier, QCryptographicHash::Sha256)
              .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals) ==
          q.value("code_challenge").toString().toLatin1());

    // Other paths of the handler are not found.
    QUrl other(handler->callback());
    other.setPath(QStringLiteral("/elsewhere"));
    CHECK(browse(manager, other) == 404);

    // Refreshing keeps the refresh token the server did not replace.
    flow.refreshAccessToken();
    CHECK(flow.status() == QAbstractOAuth::Status::RefreshingToken);
    CHECK(waitFor([&] { return grantedCount == 2; }));
    CHECK(flow.token() == "AT2" && flow.refreshToken() == "RT1");
    CHECK(server.requestsTo("/token").value(1).form().value("refresh_token") == "RT1");

    // Authenticated requests.
    QNetworkRequest request(QUrl(QStringLiteral("https://api.example.com/me")));
    flow.prepareRequest(&request, "GET");
    CHECK(request.rawHeader("Authorization") == "Bearer AT2");
    const QUrl authed = flow.createAuthenticatedUrl(QUrl(QStringLiteral("https://api.example.com/me")), {{"a", "1"}});
    CHECK(queryOf(authed).value("access_token") == "AT2" && queryOf(authed).value("a") == "1");
}

static void testCallbackErrors() {
    FakeServer server;
    QNetworkAccessManager manager;
    QOAuth2AuthorizationCodeFlow flow(QStringLiteral("c"), server.url("/authorize"), server.url("/token"), &manager);
    auto *handler = new QOAuthHttpServerReplyHandler(&flow);
    flow.setReplyHandler(handler);
    QList<QAbstractOAuth::Error> errors;
    QObject::connect(&flow, &QAbstractOAuth::requestFailed, [&](QAbstractOAuth::Error e) { errors.append(e); });
    QString serverError;
    QObject::connect(&flow, &QAbstractOAuth2::serverReportedErrorOccurred,
                     [&](const QString &code, const QString &, const QUrl &) { serverError = code; });

    flow.grant();
    QUrl redirect(handler->callback());
    redirect.setQuery(QStringLiteral("code=abc&state=wrong"));
    CHECK(browse(manager, redirect) == 200);
    CHECK(errors.size() == 1 && errors.value(0) == QAbstractOAuth::Error::OAuthCallbackNotVerified);
    CHECK(server.requestsTo("/token").isEmpty());

    redirect.setQuery(QStringLiteral("error=access_denied&error_description=No&state=") + flow.state());
    CHECK(browse(manager, redirect) == 200);
    CHECK(errors.size() == 2 && errors.value(1) == QAbstractOAuth::Error::ServerError);
    CHECK(serverError == "access_denied");

    redirect.setQuery(QStringLiteral("state=") + flow.state());
    CHECK(browse(manager, redirect) == 200);
    CHECK(errors.size() == 3 && errors.value(2) == QAbstractOAuth::Error::OAuthTokenNotFoundError);

    // A grant without URLs fails at once.
    QOAuth2AuthorizationCodeFlow bare;
    bool failed = false;
    QObject::connect(&bare, &QAbstractOAuth::requestFailed,
                     [&](QAbstractOAuth::Error e) { failed = e == QAbstractOAuth::Error::ClientError; });
    bare.grant();
    CHECK(failed);
}

static void testTokenErrorsAndOptions() {
    FakeServer server;
    server.handler = [](const Request &r) -> Answer {
        const QVariantMap form = r.form();
        if (form.value("code") == "bad")
            return {400, json({{"error", "invalid_grant"}, {"error_description", "Expired code"}})};
        if (form.value("code") == "form")
            return {200, "access_token=FT&token_type=bearer&expires_in=7200", "application/x-www-form-urlencoded"};
        return {200, json({{"token_type", "Bearer"}})};
    };
    QNetworkAccessManager manager;
    QOAuth2AuthorizationCodeFlow flow(QStringLiteral("c"), server.url("/authorize"), server.url("/token"), &manager);
    auto *handler = new QOAuthHttpServerReplyHandler(&flow);
    flow.setReplyHandler(handler);
    flow.setPkceMethod(QOAuth2AuthorizationCodeFlow::PkceMethod::None);
    flow.setNonceMode(QAbstractOAuth2::NonceMode::Disabled);
    flow.setModifyParametersFunction([](QAbstractOAuth::Stage stage, QMultiMap<QString, QVariant> *parameters) {
        if (stage == QAbstractOAuth::Stage::RequestingAuthorization)
            parameters->insert(QStringLiteral("prompt"), QStringLiteral("consent"));
        if (stage == QAbstractOAuth::Stage::RequestingAccessToken)
            parameters->insert(QStringLiteral("audience"), QStringLiteral("api"));
    });
    QByteArray modified;
    flow.setNetworkRequestModifier(&flow, [&](QNetworkRequest &request, QAbstractOAuth::Stage) {
        request.setRawHeader("X-Test", "1");
        modified = "yes";
    });
    QList<QAbstractOAuth::Error> errors;
    QObject::connect(&flow, &QAbstractOAuth::requestFailed, [&](QAbstractOAuth::Error e) { errors.append(e); });
    QUrl opened;
    QObject::connect(&flow, &QAbstractOAuth::authorizeWithBrowser, [&](const QUrl &url) { opened = url; });

    const auto run = [&](const char *code) {
        flow.grant();
        QUrl redirect(handler->callback());
        redirect.setQuery(QStringLiteral("code=%1&state=%2").arg(QLatin1String(code), flow.state()));
        browse(manager, redirect);
    };

    run("bad");
    CHECK(waitFor([&] { return errors.size() == 1; }) && errors.value(0) == QAbstractOAuth::Error::ServerError);
    const QVariantMap q = queryOf(opened);
    CHECK(!q.contains("code_challenge") && !q.contains("nonce") && q.value("prompt") == "consent");
    const Request first = server.requests.value(0);
    CHECK(first.form().value("audience") == "api" && !first.form().contains("code_verifier"));
    CHECK(first.headers.value("x-test") == "1" && modified == "yes");
    CHECK(flow.status() == QAbstractOAuth::Status::NotAuthenticated && flow.token().isEmpty());

    run("missing");
    CHECK(waitFor([&] { return errors.size() == 2; }) &&
          errors.value(1) == QAbstractOAuth::Error::OAuthTokenNotFoundError);

    // A form-encoded answer, and JSON requests.
    bool granted = false;
    QObject::connect(&flow, &QAbstractOAuth::granted, [&] { granted = true; });
    flow.setContentType(QAbstractOAuth::ContentType::Json);
    run("form");
    CHECK(waitFor([&] { return granted; }) && flow.token() == "FT");
    const Request last = server.requests.last();
    CHECK(last.headers.value("content-type") == "application/json");
    CHECK(QJsonDocument::fromJson(last.body).object().value("code").toString() == "form");

    // Refreshing without a refresh token fails.
    errors.clear();
    flow.refreshTokens();
    CHECK(errors.size() == 1 && errors.value(0) == QAbstractOAuth::Error::ClientError);
}

static void testAutoRefresh() {
    FakeServer server;
    int issued = 0;
    server.handler = [&](const Request &r) -> Answer {
        ++issued;
        if (r.form().value("grant_type") == "refresh_token")
            return {200, json({{"access_token", "fresh"}, {"expires_in", 3600}, {"refresh_token", "RT2"}})};
        return {200, json({{"access_token", "short"}, {"expires_in", 2}, {"refresh_token", "RT1"}})};
    };
    QNetworkAccessManager manager;
    QOAuth2AuthorizationCodeFlow flow(QStringLiteral("c"), server.url("/authorize"), server.url("/token"), &manager);
    auto *handler = new QOAuthHttpServerReplyHandler(&flow);
    flow.setReplyHandler(handler);
    flow.setAutoRefresh(true);
    flow.setRefreshLeadTime(std::chrono::seconds(1));
    bool aboutToExpire = false;
    QObject::connect(&flow, &QAbstractOAuth2::accessTokenAboutToExpire, [&] { aboutToExpire = true; });
    flow.grant();
    QUrl redirect(handler->callback());
    redirect.setQuery(QStringLiteral("code=x&state=") + flow.state());
    browse(manager, redirect);
    CHECK(waitFor([&] { return flow.token() == "short"; }));
    CHECK(waitFor([&] { return flow.token() == "fresh"; }, 4000));
    CHECK(aboutToExpire && flow.refreshToken() == "RT2" && issued == 2);
}

static void testOobHandler() {
    QOAuthOobReplyHandler handler;
    CHECK(handler.callback() == "oob");
    QOAuth2AuthorizationCodeFlow flow;
    CHECK(flow.replyHandler() && flow.replyHandler()->callback() == "oob");
}

static void testDeviceFlow() {
    FakeServer server;
    int polls = 0;
    server.handler = [&](const Request &r) -> Answer {
        if (r.path == "/device")
            return {200, json({{"device_code", "DEV"},
                               {"user_code", "WDJB-MJHT"},
                               {"verification_uri", "https://example.com/device"},
                               {"verification_uri_complete", "https://example.com/device?user_code=WDJB-MJHT"},
                               {"expires_in", 600},
                               {"interval", 0}})};
        if (r.form().value("device_code") != "DEV")
            return {400, json({{"error", "invalid_grant"}})};
        if (++polls < 3)
            return {400, json({{"error", "authorization_pending"}})};
        return {200, json({{"access_token", "DT"}, {"expires_in", 3600}})};
    };
    QNetworkAccessManager manager;
    QOAuth2DeviceAuthorizationFlow flow(&manager);
    flow.setAuthorizationUrl(server.url("/device"));
    flow.setTokenUrl(server.url("/token"));
    flow.setClientIdentifier(QStringLiteral("tv"));
    flow.setRequestedScopeTokens({"read"});
    QString shownCode;
    QUrl shownUrl, shownComplete;
    QObject::connect(&flow, &QOAuth2DeviceAuthorizationFlow::authorizeWithUserCode,
                     [&](const QUrl &url, const QString &code, const QUrl &complete) {
                         shownUrl = url;
                         shownCode = code;
                         shownComplete = complete;
                     });
    QList<bool> pollingStates;
    QObject::connect(&flow, &QOAuth2DeviceAuthorizationFlow::pollingChanged,
                     [&](bool polling) { pollingStates.append(polling); });
    bool granted = false;
    QObject::connect(&flow, &QAbstractOAuth::granted, [&] { granted = true; });
    QString serverError;
    QObject::connect(&flow, &QAbstractOAuth2::serverReportedErrorOccurred,
                     [&](const QString &code, const QString &, const QUrl &) { serverError = code; });

    flow.grant();
    CHECK(waitFor([&] { return !shownCode.isEmpty(); }));
    CHECK(shownCode == "WDJB-MJHT" && flow.userCode() == shownCode);
    CHECK(shownUrl == QUrl("https://example.com/device") && flow.verificationUrl() == shownUrl);
    CHECK(shownComplete == flow.completeVerificationUrl() && shownComplete.query().contains("user_code"));
    CHECK(flow.userCodeExpirationAt().isValid());
    const QVariantMap deviceForm = server.requestsTo("/device").value(0).form();
    CHECK(deviceForm.value("client_id") == "tv" && deviceForm.value("scope") == "read");
    CHECK(waitFor([&] { return granted; }));
    CHECK(flow.token() == "DT" && polls == 3 && !flow.isPolling());
    CHECK(pollingStates == (QList<bool>{true, false}));
    CHECK(serverError.isEmpty()); // pending answers are not errors
    const QVariantMap pollForm = server.requestsTo("/token").value(0).form();
    CHECK(pollForm.value("grant_type") == "urn:ietf:params:oauth:grant-type:device_code");

    // A denial stops polling and reports the error.
    server.handler = [](const Request &r) -> Answer {
        if (r.path == "/device")
            return {200, json({{"device_code", "D2"},
                               {"user_code", "AAAA"},
                               {"verification_url", "https://example.com/d"},
                               {"interval", 0}})};
        return {400, json({{"error", "access_denied"}})};
    };
    QList<QAbstractOAuth::Error> errors;
    QObject::connect(&flow, &QAbstractOAuth::requestFailed, [&](QAbstractOAuth::Error e) { errors.append(e); });
    flow.grant();
    CHECK(waitFor([&] { return !errors.isEmpty(); }));
    CHECK(errors.value(0) == QAbstractOAuth::Error::ServerError && serverError == "access_denied");
    CHECK(flow.verificationUrl() == QUrl("https://example.com/d") && flow.completeVerificationUrl().isEmpty());
    CHECK(!flow.isPolling());

    // A device endpoint error.
    server.handler = [](const Request &) -> Answer { return {400, json({{"error", "invalid_client"}})}; };
    errors.clear();
    flow.grant();
    CHECK(waitFor([&] { return !errors.isEmpty(); }) && errors.value(0) == QAbstractOAuth::Error::ServerError);
    CHECK(serverError == "invalid_client");
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testAuthorizationCodeFlow();
    testCallbackErrors();
    testTokenErrorsAndOptions();
    testAutoRefresh();
    testOobHandler();
    testDeviceFlow();
    if (g_failures == 0)
        std::printf("All Nt Network Authorization tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
