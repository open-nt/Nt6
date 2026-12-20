// MIT License - see LICENSE
//
// Qml Network: XMLHttpRequest over the engine's QNetworkAccessManager, and "import QtNetwork" with the
// NetworkInformation singleton.
#include "qqmlnetwork_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkinformation.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>

namespace {

using QtJSPrivate::Function;
using QtJSPrivate::Object;
using QtJSPrivate::Runtime;
using QtJSPrivate::Throw;
using QtJSPrivate::Value;
using QtJSPrivate::Values;

bool isLocal(const QUrl &url) {
    return url.isLocalFile() || url.scheme() == QLatin1String("qrc") || url.scheme().isEmpty();
}

QString localPath(const QUrl &url) {
    if (url.scheme() == QLatin1String("qrc"))
        return QLatin1Char(':') + url.path();
    return url.isLocalFile() ? url.toLocalFile() : url.path();
}

} // namespace

// QQmlXMLHttpRequest

QQmlXMLHttpRequest::QQmlXMLHttpRequest(QtQmlPrivate::EngineData *data, QObject *parent)
    : QObject(parent), m_data(data), m_engine(data->engine), m_location(data->rt->currentFile + QLatin1Char(':') + QString::number(data->rt->currentLine)) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_reply) {
            QNetworkReply *reply = m_reply;
            m_reply = nullptr;
            disconnect(reply, nullptr, this, nullptr);
            reply->abort();
            reply->deleteLater();
        }
        fail("ontimeout", QString());
    });
}

QQmlXMLHttpRequest::~QQmlXMLHttpRequest() {
    // The runtime may be going: leave it alone, and only stop the transfer.
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
    }
}

void QQmlXMLHttpRequest::setResponseType(const QString &type) {
    if (type.isEmpty() || type == QLatin1String("text") || type == QLatin1String("json")) {
        m_responseType = type;
        return;
    }
    if (m_engine)
        m_data->warn(m_location, QStringLiteral("XMLHttpRequest: the response type \"%1\" is not supported").arg(type));
}

QString QQmlXMLHttpRequest::responseText() const {
    if (m_state < Loading)
        return QString();
    return QString::fromUtf8(m_body);
}

QVariant QQmlXMLHttpRequest::response() const {
    if (m_responseType == QLatin1String("json")) {
        if (m_state != Done)
            return QVariant::fromValue(nullptr);
        const QJsonDocument doc = QJsonDocument::fromJson(m_body);
        if (doc.isNull())
            return QVariant::fromValue(nullptr);
        return doc.toVariant();
    }
    return responseText();
}

void QQmlXMLHttpRequest::open(const QString &method, const QString &url) { open(method, url, true, QString(), QString()); }

void QQmlXMLHttpRequest::open(const QString &method, const QString &url, bool async) {
    open(method, url, async, QString(), QString());
}

void QQmlXMLHttpRequest::open(const QString &method, const QString &url, bool async, const QString &user) {
    open(method, url, async, user, QString());
}

void QQmlXMLHttpRequest::open(const QString &method, const QString &url, bool async, const QString &user,
                              const QString &password) {
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    m_timer.stop();
    reset();
    // The standard methods in upper case, others as they are written.
    const QString upper = method.toUpper();
    static const QStringList standard = {QStringLiteral("DELETE"), QStringLiteral("GET"),  QStringLiteral("HEAD"),
                                         QStringLiteral("OPTIONS"), QStringLiteral("POST"), QStringLiteral("PUT"),
                                         QStringLiteral("PATCH")};
    m_method = standard.contains(upper) ? upper : method;
    // Relative to the document of the calling script.
    const QUrl base(m_data->rt->currentFile);
    m_url = m_data->resolve(base.scheme().isEmpty() ? QUrl() : base, QUrl(url));
    if (!user.isEmpty())
        m_url.setUserName(user);
    if (!password.isEmpty())
        m_url.setPassword(password);
    m_user = user;
    m_password = password;
    m_async = async;
    m_sent = false;
    m_requestHeaders.clear();
    setState(Opened);
}

void QQmlXMLHttpRequest::setRequestHeader(const QString &name, const QString &value) {
    if (m_state != Opened || m_sent) {
        if (m_engine)
            m_engine->throwError(QStringLiteral("XMLHttpRequest.setRequestHeader(): the request is not open"));
        return;
    }
    const QByteArray key = name.toLatin1();
    for (auto &h : m_requestHeaders) {
        if (h.first.compare(key, Qt::CaseInsensitive) == 0) {
            h.second += ", " + value.toUtf8();
            return;
        }
    }
    m_requestHeaders.append({key, value.toUtf8()});
}

void QQmlXMLHttpRequest::send() { send(QVariant()); }

void QQmlXMLHttpRequest::send(const QVariant &body) {
    if (m_state != Opened || m_sent) {
        if (m_engine)
            m_engine->throwError(QStringLiteral("XMLHttpRequest.send(): the request is not open"));
        return;
    }
    if (!m_engine)
        return;
    m_sent = true;
    QByteArray data;
    QByteArray contentType;
    switch (body.typeId()) {
    case QMetaType::UnknownType:
    case QMetaType::Nullptr:
        break;
    case QMetaType::QByteArray:
        data = body.toByteArray();
        break;
    case QMetaType::QVariantMap:
    case QMetaType::QVariantList:
        data = QJsonDocument::fromVariant(body).toJson(QJsonDocument::Compact);
        contentType = "application/json";
        break;
    default:
        data = body.toString().toUtf8();
        contentType = "text/plain;charset=UTF-8";
        break;
    }
    keepAlive(true);
    if (isLocal(m_url)) {
        if (m_async)
            QTimer::singleShot(0, this, [this] { sendLocal(); });
        else
            sendLocal();
        return;
    }
    QNetworkRequest request(m_url);
    bool hasType = false;
    for (const auto &h : std::as_const(m_requestHeaders)) {
        request.setRawHeader(h.first, h.second);
        hasType = hasType || h.first.compare("content-type", Qt::CaseInsensitive) == 0;
    }
    if (!data.isEmpty() && !hasType && !contentType.isEmpty())
        request.setRawHeader("Content-Type", contentType);
    QNetworkAccessManager *manager = m_engine->networkAccessManager();
    QNetworkReply *reply = nullptr;
    if (m_method == QLatin1String("GET"))
        reply = manager->get(request);
    else if (m_method == QLatin1String("HEAD"))
        reply = manager->head(request);
    else if (m_method == QLatin1String("POST"))
        reply = manager->post(request, data);
    else if (m_method == QLatin1String("PUT"))
        reply = manager->put(request, data);
    else if (m_method == QLatin1String("DELETE") && data.isEmpty())
        reply = manager->deleteResource(request);
    else
        reply = manager->sendCustomRequest(request, m_method.toLatin1(), data);
    m_reply = reply;
    if (!reply) {
        fail("onerror", QStringLiteral("XMLHttpRequest: cannot send to %1").arg(m_url.toString()));
        return;
    }
    connect(reply, &QIODevice::readyRead, this, [this] { readReply(); });
    connect(reply, &QNetworkReply::finished, this, [this] { finishReply(); });
    if (m_timeout > 0)
        m_timer.start(m_timeout);
    if (!m_async) {
        QPointer<QQmlXMLHttpRequest> guard = this;
        while (guard && m_state != Done && m_sent)
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
    }
}

void QQmlXMLHttpRequest::sendLocal() {
    if (m_state != Opened || !m_sent)
        return; // aborted meanwhile
    if (m_url.isLocalFile() && qEnvironmentVariableIntValue("QML_XHR_ALLOW_FILE_READ") != 1) {
        fail("onerror", QStringLiteral("XMLHttpRequest: reading the local file %1 needs QML_XHR_ALLOW_FILE_READ=1")
                            .arg(m_url.toString()));
        return;
    }
    if (m_method != QLatin1String("GET") && m_method != QLatin1String("HEAD")) {
        fail("onerror", QStringLiteral("XMLHttpRequest: %1 is not supported on %2").arg(m_method, m_url.toString()));
        return;
    }
    QFile file(localPath(m_url));
    m_responseUrl = m_url;
    if (!file.open(QIODevice::ReadOnly)) {
        m_status = 404;
        m_statusText = QStringLiteral("Not Found");
    } else {
        m_status = 200;
        m_statusText = QStringLiteral("OK");
        if (m_method == QLatin1String("GET"))
            m_body = file.readAll();
        m_responseHeaders.append({QByteArray("content-length"), QByteArray::number(m_body.size())});
    }
    setState(HeadersReceived);
    if (m_state != HeadersReceived)
        return; // a handler opened or aborted it
    setState(Loading);
    if (m_state != Loading)
        return;
    complete("onload");
}

void QQmlXMLHttpRequest::readReply() {
    if (!m_reply)
        return;
    if (m_state < HeadersReceived) {
        const QVariant code = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        m_status = code.isValid() ? code.toInt() : 0;
        m_statusText = m_reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        m_responseHeaders = m_reply->rawHeaderPairs();
        m_responseUrl = m_reply->url();
        setState(HeadersReceived);
        if (m_state != HeadersReceived || !m_reply)
            return;
    }
    m_body += m_reply->readAll();
    setState(Loading);
    dispatch("onprogress");
}

void QQmlXMLHttpRequest::finishReply() {
    QNetworkReply *reply = m_reply;
    if (!reply)
        return;
    m_timer.stop();
    const QVariant code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    if (!code.isValid()) {
        // No HTTP response: the connection failed.
        // As on the web, the script learns of it from the status and onerror; nothing is printed.
        m_reply = nullptr;
        disconnect(reply, nullptr, this, nullptr);
        reply->deleteLater();
        fail("onerror", QString());
        return;
    }
    if (m_state < HeadersReceived) {
        m_status = code.toInt();
        m_statusText = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        m_responseHeaders = reply->rawHeaderPairs();
        m_responseUrl = reply->url();
        setState(HeadersReceived);
        if (m_reply != reply)
            return;
    }
    m_body += reply->readAll();
    m_reply = nullptr;
    disconnect(reply, nullptr, this, nullptr);
    reply->deleteLater();
    if (m_state < Loading) {
        setState(Loading);
        if (m_state != Loading)
            return;
    }
    complete("onload");
}

void QQmlXMLHttpRequest::complete(const char *handler) {
    m_sent = false;
    setState(Done);
    dispatch(handler);
    dispatch("onloadend");
    keepAlive(false);
}

void QQmlXMLHttpRequest::fail(const char *handler, const QString &warning) {
    if (!warning.isEmpty() && m_engine)
        m_data->warn(m_location, warning);
    m_status = 0;
    m_statusText.clear();
    m_body.clear();
    m_responseHeaders.clear();
    complete(handler);
}

void QQmlXMLHttpRequest::abort() {
    m_timer.stop();
    const bool active = m_sent && (m_state == Opened || m_state == HeadersReceived || m_state == Loading);
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
    if (active) {
        m_status = 0;
        m_statusText.clear();
        m_body.clear();
        m_responseHeaders.clear();
        m_sent = false;
        setState(Done);
        dispatch("onabort");
        dispatch("onloadend");
    }
    m_state = Unsent;
    m_sent = false;
    keepAlive(false);
}

QVariant QQmlXMLHttpRequest::getResponseHeader(const QString &name) const {
    if (m_state < HeadersReceived)
        return QVariant::fromValue(nullptr);
    const QByteArray key = name.toLatin1();
    QByteArray value;
    bool found = false;
    for (const auto &h : m_responseHeaders) {
        if (h.first.compare(key, Qt::CaseInsensitive) != 0)
            continue;
        value += found ? ", " + h.second : h.second;
        found = true;
    }
    return found ? QVariant(QString::fromUtf8(value)) : QVariant::fromValue(nullptr);
}

QString QQmlXMLHttpRequest::getAllResponseHeaders() const {
    if (m_state < HeadersReceived)
        return QString();
    QString all;
    for (const auto &h : m_responseHeaders)
        all += QString::fromLatin1(h.first.toLower()) + QStringLiteral(": ") + QString::fromUtf8(h.second) +
               QStringLiteral("\r\n");
    return all;
}

void QQmlXMLHttpRequest::reset() {
    m_status = 0;
    m_statusText.clear();
    m_body.clear();
    m_responseHeaders.clear();
    m_responseUrl = QUrl();
}

void QQmlXMLHttpRequest::setState(State state) {
    m_state = state;
    dispatch("onreadystatechange");
}

void QQmlXMLHttpRequest::dispatch(const char *handler) {
    if (!m_engine)
        return;
    Runtime *rt = m_data->rt;
    Object *wrapper = rt->wrappers.value(this);
    if (!wrapper)
        return;
    QPointer<QQmlXMLHttpRequest> guard = this;
    try {
        const Value self = Value::object(wrapper);
        const Value fn = rt->getFromObject(wrapper, QString::fromLatin1(handler), self);
        if (fn.asFunction())
            rt->call(fn, self, {});
    } catch (const Throw &t) {
        if (guard && m_engine)
            m_data->warn(QString(), m_data->errorText(t.value));
    }
}

void QQmlXMLHttpRequest::keepAlive(bool on) {
    if (on == m_kept || !m_engine)
        return;
    Runtime *rt = m_data->rt;
    Object *wrapper = rt->wrappers.value(this);
    if (!wrapper)
        return;
    m_kept = on;
    if (on) {
        ++rt->persistent[wrapper];
    } else if (--rt->persistent[wrapper] <= 0) {
        rt->persistent.remove(wrapper);
    }
}

// QQmlNetworkInformation

QQmlNetworkInformation::QQmlNetworkInformation(QObject *parent) : QObject(parent) {
    if (!QNetworkInformation::loadDefaultBackend())
        return;
    QNetworkInformation *info = QNetworkInformation::instance();
    connect(info, &QNetworkInformation::reachabilityChanged, this, [this] { emit reachabilityChanged(); });
    connect(info, &QNetworkInformation::transportMediumChanged, this, [this] { emit transportMediumChanged(); });
    connect(info, &QNetworkInformation::isBehindCaptivePortalChanged, this,
            [this] { emit isBehindCaptivePortalChanged(); });
    connect(info, &QNetworkInformation::isMeteredChanged, this, [this] { emit isMeteredChanged(); });
}

QQmlNetworkInformation::~QQmlNetworkInformation() = default;

QQmlNetworkInformation::Reachability QQmlNetworkInformation::reachability() const {
    const QNetworkInformation *info = QNetworkInformation::instance();
    return info ? static_cast<Reachability>(info->reachability()) : Reachability::Unknown;
}

bool QQmlNetworkInformation::isBehindCaptivePortal() const {
    const QNetworkInformation *info = QNetworkInformation::instance();
    return info && info->isBehindCaptivePortal();
}

QQmlNetworkInformation::TransportMedium QQmlNetworkInformation::transportMedium() const {
    const QNetworkInformation *info = QNetworkInformation::instance();
    return info ? static_cast<TransportMedium>(info->transportMedium()) : TransportMedium::Unknown;
}

bool QQmlNetworkInformation::isMetered() const {
    const QNetworkInformation *info = QNetworkInformation::instance();
    return info && info->isMetered();
}

QString QQmlNetworkInformation::backendName() const {
    const QNetworkInformation *info = QNetworkInformation::instance();
    return info ? info->backendName() : QString();
}

// Installation

void QtQmlPrivate::installXmlHttpRequest(EngineData *data) {
    Runtime *rt = data->rt;
    Function *ctor = rt->newNative(
        QStringLiteral("XMLHttpRequest"), 0,
        [data](Runtime &r, const Value &, const Values &, Object *) {
            auto *request = new QQmlXMLHttpRequest(data);
            r.scriptOwned.insert(request, true);
            return r.wrapQObject(request);
        },
        true);
    const char *const names[] = {"UNSENT", "OPENED", "HEADERS_RECEIVED", "LOADING", "DONE"};
    for (int i = 0; i < 5; ++i)
        ctor->setOwn(QString::fromLatin1(names[i]), Value::number(i), false);
    rt->global->setOwn(QStringLiteral("XMLHttpRequest"), Value::object(ctor), false);
}

void QtQmlPrivate::registerNetworkModule(TypeRegistry *registry) {
    TypeInfo info;
    info.module = QStringLiteral("QtNetwork");
    info.major = 6;
    info.minor = 0;
    info.name = QStringLiteral("NetworkInformation");
    info.metaObject = &QQmlNetworkInformation::staticMetaObject;
    info.singleton = true;
    info.singletonFactory = [](QQmlEngine *engine, QJSEngine *) -> QObject * {
        return new QQmlNetworkInformation(engine);
    };
    registry->add(info);
}

#include "moc_qqmlnetwork_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
