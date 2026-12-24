// MIT License - see LICENSE
#include <QtCore/qcryptographichash.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qabstractnetworkcache.h>
#include <QtNetwork/qhostinfo.h>
#include <QtNetwork/qhttpmultipart.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkcookie.h>
#include <QtNetwork/qnetworkcookiejar.h>
#include <QtNetwork/qtcpsocket.h>

#include "qhttp2connection_p.h"
#include "qnetworkheaders_p.h"

#ifndef QT_NO_SSL
#include <QtNetwork/qsslsocket.h>
#endif

#include <cstdio>
#include <cstring>
#include <limits>
#include <random>

namespace {

constexpr qint64 kMaxHeaderBytes = 1024 * 1024;

QByteArray headerName(QNetworkRequest::KnownHeaders h) {
    switch (h) {
    case QNetworkRequest::ContentTypeHeader:
        return "Content-Type";
    case QNetworkRequest::ContentLengthHeader:
        return "Content-Length";
    case QNetworkRequest::LocationHeader:
        return "Location";
    case QNetworkRequest::LastModifiedHeader:
        return "Last-Modified";
    case QNetworkRequest::CookieHeader:
        return "Cookie";
    case QNetworkRequest::SetCookieHeader:
        return "Set-Cookie";
    case QNetworkRequest::ContentDispositionHeader:
        return "Content-Disposition";
    case QNetworkRequest::UserAgentHeader:
        return "User-Agent";
    case QNetworkRequest::ServerHeader:
        return "Server";
    case QNetworkRequest::IfModifiedSinceHeader:
        return "If-Modified-Since";
    case QNetworkRequest::ETagHeader:
        return "ETag";
    case QNetworkRequest::IfMatchHeader:
        return "If-Match";
    case QNetworkRequest::IfNoneMatchHeader:
        return "If-None-Match";
    }
    return QByteArray();
}

bool sameName(const QByteArray &a, const QByteArray &b) { return a.toLower() == b.toLower(); }

// A token per RFC 9110, which keeps a name or verb from breaking the request.
bool isToken(const QByteArray &s) {
    if (s.isEmpty())
        return false;
    for (char c : s) {
        const bool alnum = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!alnum && !std::strchr("!#$%&'*+-.^_`|~", c))
            return false;
    }
    return !std::memchr(s.constData(), 0, static_cast<std::size_t>(s.size()));
}

bool safeValue(const QByteArray &s) {
    for (char c : s)
        if (c == '\r' || c == '\n' || c == '\0')
            return false;
    return true;
}

// All digits, without overflowing. Rejects signs, spaces and empty input.
bool parseLength(const QByteArray &text, qint64 *out) {
    const QByteArray t = text.trimmed();
    if (t.isEmpty())
        return false;
    qint64 v = 0;
    for (char c : t) {
        if (c < '0' || c > '9' || v > (std::numeric_limits<qint64>::max() - 9) / 10)
            return false;
        v = v * 10 + (c - '0');
    }
    *out = v;
    return true;
}

bool parseChunkSize(const QByteArray &line, qint64 *out) {
    const qsizetype semi = line.indexOf(';');
    const QByteArray t = (semi >= 0 ? line.left(semi) : line).trimmed();
    if (t.isEmpty())
        return false;
    qint64 v = 0;
    for (char c : t) {
        int d;
        if (c >= '0' && c <= '9')
            d = c - '0';
        else if (c >= 'a' && c <= 'f')
            d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            d = c - 'A' + 10;
        else
            return false;
        if (v > (std::numeric_limits<qint64>::max() >> 4))
            return false;
        v = v << 4 | d;
    }
    *out = v;
    return true;
}

int defaultPort(const QUrl &u) { return u.scheme() == QString("https") ? 443 : 80; }

QString originOf(const QUrl &u) {
    return u.scheme() + QChar(u'|') + u.host() + QChar(u'|') + QString::number(u.port(defaultPort(u)));
}

bool supportedScheme(const QUrl &u) {
#ifndef QT_NO_SSL
    if (u.scheme() == QString("https"))
        return true;
#endif
    return u.scheme() == QString("http");
}

const char *const kDays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// An HTTP date (RFC 9110, IMF-fixdate): "Sun, 06 Nov 1994 08:49:37 GMT".
QByteArray httpDate(const QDateTime &dateTime) {
    const QDateTime utc = dateTime.toTimeSpec(Qt::UTC);
    const QDate d = utc.date();
    const QTime t = utc.time();
    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%s, %02d %s %04d %02d:%02d:%02d GMT", kDays[d.dayOfWeek() - 1], d.day(),
                  kMonths[d.month() - 1], d.year(), t.hour(), t.minute(), t.second());
    return QByteArray(buffer);
}

int monthOf(const QByteArray &name) {
    for (int i = 0; i < 12; ++i) {
        if (name.compare(kMonths[i], Qt::CaseInsensitive) == 0)
            return i + 1;
    }
    return 0;
}

// Parses an HTTP date in any of the three forms that RFC 9110 asks a recipient to accept: IMF-fixdate, the obsolete
// RFC 850 form and asctime(). Returns an invalid date for anything else.
QDateTime parseHttpDate(const QByteArray &text) {
    QList<QByteArray> parts;
    for (const QByteArray &p : text.simplified().replace(',', ' ').split(' ')) {
        if (!p.isEmpty())
            parts.append(p);
    }
    int day = 0, month = 0, year = 0;
    QByteArray clock;
    if (parts.size() >= 5 && monthOf(parts.at(2))) { // Sun, 06 Nov 1994 08:49:37 GMT
        day = parts.at(1).toInt();
        month = monthOf(parts.at(2));
        year = parts.at(3).toInt();
        clock = parts.at(4);
    } else if (parts.size() >= 3 && parts.at(1).count('-') == 2) { // Sunday, 06-Nov-94 08:49:37 GMT
        const QList<QByteArray> date = parts.at(1).split('-');
        day = date.at(0).toInt();
        month = monthOf(date.at(1));
        year = date.at(2).toInt();
        if (date.at(2).size() == 2)
            year += year < 70 ? 2000 : 1900;
        clock = parts.at(2);
    } else if (parts.size() >= 5 && monthOf(parts.at(1))) { // Sun Nov  6 08:49:37 1994
        month = monthOf(parts.at(1));
        day = parts.at(2).toInt();
        clock = parts.at(3);
        year = parts.at(4).toInt();
    }
    const QList<QByteArray> hms = clock.split(':');
    if (month == 0 || hms.size() != 3)
        return QDateTime();
    const QDate date(year, month, day);
    const QTime time(hms.at(0).toInt(), hms.at(1).toInt(), hms.at(2).toInt());
    if (!date.isValid() || !time.isValid())
        return QDateTime();
    return QDateTime(date, time, Qt::UTC);
}

// The value of a known header as Qt 6 types it: text as QString, lengths as qint64, locations as QUrl, dates as
// QDateTime, the entity tags of If-Match as a QStringList and cookies as a QList<QNetworkCookie>.
QVariant headerValue(QNetworkRequest::KnownHeaders header, const QByteArray &raw) {
    switch (header) {
    case QNetworkRequest::ContentLengthHeader: {
        qint64 length = 0;
        return parseLength(raw, &length) ? QVariant(length) : QVariant();
    }
    case QNetworkRequest::LocationHeader:
        return QVariant::fromValue(QUrl(QString::fromUtf8(raw)));
    case QNetworkRequest::LastModifiedHeader:
    case QNetworkRequest::IfModifiedSinceHeader: {
        const QDateTime date = parseHttpDate(raw);
        return date.isValid() ? QVariant(date) : QVariant();
    }
    case QNetworkRequest::IfMatchHeader:
    case QNetworkRequest::IfNoneMatchHeader: {
        QStringList tags;
        for (const QByteArray &tag : raw.split(','))
            tags.append(QString::fromLatin1(tag.trimmed()));
        return tags;
    }
    case QNetworkRequest::CookieHeader: {
        QList<QNetworkCookie> cookies;
        for (const QByteArray &pair : raw.split(';')) {
            const qsizetype eq = pair.indexOf('=');
            if (eq > 0)
                cookies.append(QNetworkCookie(pair.left(eq).trimmed(), pair.mid(eq + 1).trimmed()));
        }
        return QVariant::fromValue(cookies);
    }
    case QNetworkRequest::SetCookieHeader:
        return QVariant::fromValue(QNetworkCookie::parseCookies(raw));
    case QNetworkRequest::ContentTypeHeader:
    case QNetworkRequest::ContentDispositionHeader:
    case QNetworkRequest::UserAgentHeader:
    case QNetworkRequest::ServerHeader:
    case QNetworkRequest::ETagHeader:
        break;
    }
    return QString::fromLatin1(raw);
}

// The bytes of a known header for a value of the types that headerValue() returns, or of any type that converts to
// a string.
QByteArray headerBytes(QNetworkRequest::KnownHeaders header, const QVariant &value) {
    if (!value.isValid())
        return QByteArray();
    const bool cookie = header == QNetworkRequest::CookieHeader || header == QNetworkRequest::SetCookieHeader;
    if (cookie && (value.metaType() == QMetaType::fromType<QList<QNetworkCookie>>() ||
                   value.metaType() == QMetaType::fromType<QNetworkCookie>())) {
        const QList<QNetworkCookie> cookies = value.metaType() == QMetaType::fromType<QNetworkCookie>()
                                                  ? QList<QNetworkCookie>{value.value<QNetworkCookie>()}
                                                  : value.value<QList<QNetworkCookie>>();
        QByteArray out;
        for (const QNetworkCookie &c : cookies) {
            if (!out.isEmpty())
                out += header == QNetworkRequest::CookieHeader ? "; " : ", ";
            out += c.toRawForm(header == QNetworkRequest::CookieHeader ? QNetworkCookie::NameAndValueOnly
                                                                       : QNetworkCookie::Full);
        }
        return out;
    }
    switch (value.typeId()) {
    case QMetaType::QUrl:
        return value.toUrl().toEncoded();
    case QMetaType::QDateTime:
        return httpDate(value.toDateTime());
    case QMetaType::QStringList:
        return value.toStringList().join(QStringLiteral(", ")).toLatin1();
    case QMetaType::QByteArray:
        return value.toByteArray();
    default:
        break;
    }
    if (header == QNetworkRequest::ContentLengthHeader)
        return QByteArray::number(value.toLongLong());
    return value.toString().toUtf8();
}

// One challenge of a WWW-Authenticate header: the scheme, in lower case, and its parameters.
struct Challenge {
    QByteArray scheme;
    QHash<QByteArray, QByteArray> params;
};

// Parses `Digest realm="cam", nonce="abc", qop="auth"`: the scheme, then name=value pairs, values quoted or not.
Challenge parseChallenge(const QByteArray &header) {
    Challenge c;
    const QByteArray text = header.trimmed();
    qsizetype i = text.indexOf(' ');
    c.scheme = (i < 0 ? text : text.left(i)).toLower();
    if (i < 0)
        return c;
    const qsizetype n = text.size();
    while (i < n) {
        while (i < n && (text[i] == ' ' || text[i] == ','))
            ++i;
        const qsizetype eq = text.indexOf('=', i);
        if (eq < 0)
            break;
        const QByteArray name = text.mid(i, eq - i).trimmed().toLower();
        i = eq + 1;
        QByteArray value;
        if (i < n && text[i] == '"') {
            for (++i; i < n && text[i] != '"'; ++i) {
                if (text[i] == '\\' && i + 1 < n)
                    ++i;
                value += text[i];
            }
            ++i; // the closing quote
        } else {
            const qsizetype comma = text.indexOf(',', i);
            value = text.mid(i, (comma < 0 ? n : comma) - i).trimmed();
            i = comma < 0 ? n : comma;
        }
        c.params.insert(name, value);
    }
    return c;
}

QByteArray md5Hex(const QByteArray &data) { return QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex(); }

// A client nonce for Digest: 16 random bytes in hex.
QByteArray clientNonce() {
    std::random_device device;
    QByteArray bytes;
    for (int i = 0; i < 4; ++i) {
        const quint32 v = device();
        bytes.append(reinterpret_cast<const char *>(&v), sizeof(v));
    }
    return bytes.toHex();
}

QByteArray quoted(const QByteArray &value) {
    QByteArray out = "\"";
    for (char c : value) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + '"';
}

QNetworkReply::NetworkError errorForStatus(int status) {
    switch (status) {
    case 401:
        return QNetworkReply::AuthenticationRequiredError;
    case 403:
        return QNetworkReply::ContentAccessDenied;
    case 404:
        return QNetworkReply::ContentNotFoundError;
    case 405:
        return QNetworkReply::ContentOperationNotPermittedError;
    case 409:
        return QNetworkReply::ContentConflictError;
    case 410:
        return QNetworkReply::ContentGoneError;
    case 500:
        return QNetworkReply::InternalServerError;
    case 501:
        return QNetworkReply::OperationNotImplementedError;
    case 503:
        return QNetworkReply::ServiceUnavailableError;
    default:
        break;
    }
    if (status >= 400 && status < 500)
        return QNetworkReply::UnknownContentError;
    if (status >= 500)
        return QNetworkReply::UnknownServerError;
    return QNetworkReply::NoError;
}

} // namespace

namespace QtPrivate {

QByteArray networkHeaderName(QNetworkRequest::KnownHeaders header) { return headerName(header); }
QByteArray networkHeaderBytes(QNetworkRequest::KnownHeaders header, const QVariant &value) {
    return headerBytes(header, value);
}
QVariant networkHeaderValue(QNetworkRequest::KnownHeaders header, const QByteArray &raw) {
    return headerValue(header, raw);
}
QByteArray networkHttpDate(const QDateTime &dateTime) { return httpDate(dateTime); }
QDateTime networkParseHttpDate(const QByteArray &text) { return parseHttpDate(text); }
bool networkSameHeaderName(const QByteArray &a, const QByteArray &b) { return sameName(a, b); }

// One HTTP/1.1 exchange per connection, plus any redirects it follows.
class HttpReply : public QNetworkReply {
public:
    HttpReply(QNetworkAccessManager *manager, const QNetworkRequest &request, const QByteArray &verb,
              const QByteArray &body, int defaultTimeout)
        : QNetworkReply(manager), m_verb(verb), m_upload(body) {
        m_manager = manager;
        m_request = request;
        m_url = manager ? manager->upgradedForHsts(request.url()) : request.url();
        m_timeoutMs = request.transferTimeout() > 0 ? request.transferTimeout() : defaultTimeout;
        const QVariant policy = request.attribute(QNetworkRequest::RedirectPolicyAttribute);
        if (policy.isValid())
            m_policy = static_cast<QNetworkRequest::RedirectPolicy>(policy.toInt());
        else if (request.m_policySet || !manager)
            m_policy = request.redirectPolicy();
        else
            m_policy = manager->m_redirectPolicy;
        const QVariant autoDelete = request.attribute(QNetworkRequest::AutoDeleteReplyOnFinishAttribute);
        m_autoDelete = autoDelete.isValid() ? autoDelete.toBool() : (manager && manager->m_autoDelete);
        if (manager)
            m_cache = manager->m_cache;
        QIODevice::open(ReadOnly | Unbuffered);
        QTimer::singleShot(0, this, [this] { begin(); }); // signals never fire inside get()
    }

    ~HttpReply() override { dropCacheDevice(); }

    void abort() override { finish(OperationCanceledError, QString("Operation canceled")); }

    // Makes the reply fail as soon as it starts, for a request that cannot be sent.
    void failOnStart(NetworkError error, const QString &text) {
        m_startError = error;
        m_startErrorText = text;
    }

#ifndef QT_NO_SSL
    void ignoreSslErrors() override { m_ignoreAll = true; }
    void ignoreSslErrors(const QList<QSslError> &errors) override { m_ignoreList = errors; }
#endif

    void emitFinished() {
        QPointer<QNetworkReply> guard(this);
        if (m_error != NoError)
            errorOccurred(m_error);
        if (guard)
            readChannelFinished();
        if (guard)
            finished();
        if (guard && m_manager)
            m_manager->finished(this);
        if (guard && m_autoDelete)
            deleteLater();
    }

private:
    enum Phase { StatusLine, Headers, FixedBody, ChunkSize, ChunkData, ChunkEnd, Trailers, CloseBody, Done };

    void begin() {
        if (m_finished)
            return;
        if (m_startError != NoError) {
            finish(m_startError, m_startErrorText);
            return;
        }
        if (!m_url.isValid() || m_url.host().isEmpty()) {
            finish(ProtocolUnknownError, QString("Invalid URL"));
            return;
        }
        if (!supportedScheme(m_url)) {
            finish(ProtocolUnknownError, QString("Protocol \"") + m_url.scheme() + QString("\" is unknown"));
            return;
        }
        if (!isToken(m_verb)) {
            finish(ProtocolInvalidOperationError, QString("Invalid request method"));
            return;
        }
        for (const QByteArray &name : m_request.rawHeaderList()) {
            if (!isToken(name) || !safeValue(m_request.rawHeader(name))) {
                finish(ProtocolInvalidOperationError, QString("Invalid request header"));
                return;
            }
        }
        if (loadFromCache())
            return;
        if (!chooseProxy())
            return;
        armTimeout();
        const QString host = m_route == Direct ? m_url.host() : m_proxy.hostName();
        const QHostAddress literal(host);
        if (!literal.isNull()) {
            m_addresses = {literal};
            connectNext();
            return;
        }
        m_lookup = QHostInfo::lookupHost(host, this, [this, host](const QHostInfo &info) {
            m_lookup = -1;
            if (m_finished)
                return;
            if (info.error() != QHostInfo::NoError) {
                if (m_route == Direct)
                    finish(HostNotFoundError, QString("Host ") + host + QString(" not found"));
                else
                    finish(ProxyNotFoundError, QString("Proxy ") + host + QString(" not found"));
                return;
            }
            m_addresses = info.addresses();
            connectNext();
        });
    }

    void connectNext() {
        dropSocket();
        if (m_addresses.isEmpty()) {
            finish(m_lastConnectError, m_lastConnectText);
            return;
        }
        const QHostAddress address = m_addresses.takeFirst();
#ifndef QT_NO_SSL
        if (m_url.scheme() == QString("https")) {
            auto *secure = new QSslSocket(this);
            QSslConfiguration configuration = m_request.sslConfiguration();
            if (configuration.allowedNextProtocols().isEmpty()) {
                if (http2Direct())
                    configuration.setAllowedNextProtocols({QByteArray("h2")});
                else if (http2Allowed())
                    configuration.setAllowedNextProtocols({QByteArray("h2"), QByteArray("http/1.1")});
            }
            secure->setSslConfiguration(configuration);
            secure->setPeerVerifyName(m_url.host());
            secure->ignoreSslErrors(m_ignoreList);
            QObject::connect(secure, &QAbstractSocket::connected, this, [this, secure] {
                if (m_route == Direct)
                    secure->startClientEncryption();
                else
                    startTunnel();
            });
            QObject::connect(secure, &QSslSocket::sslErrors, this,
                             [this, secure](const QList<QSslError> &errors) { onSslErrors(secure, errors); });
            QObject::connect(secure, &QSslSocket::encrypted, this, [this, secure] { onEncrypted(secure); });
            m_socket = secure;
        } else
#endif
        {
            m_socket = new QTcpSocket(this);
            QObject::connect(m_socket, &QAbstractSocket::connected, this, [this] {
                if (m_route == HttpTunnel || m_route == Socks)
                    startTunnel();
                else if (http2Direct())
                    startHttp2();
                else
                    sendRequest();
            });
        }
        QObject::connect(m_socket, &QIODevice::readyRead, this, [this] { onData(); });
        QObject::connect(m_socket, &QIODevice::bytesWritten, this, [this](qint64 n) { onWritten(n); });
        QObject::connect(m_socket, &QAbstractSocket::disconnected, this, [this] { onClosed(); });
        QObject::connect(m_socket, &QAbstractSocket::errorOccurred, this,
                         [this](QAbstractSocket::SocketError e) { onSocketError(e); });
        const int port = m_route == Direct ? m_url.port(defaultPort(m_url)) : int(m_proxy.port());
        m_socket->connectToHost(address, static_cast<quint16>(port));
    }

#ifndef QT_NO_SSL
    void onSslErrors(QSslSocket *socket, const QList<QSslError> &errors) {
        QPointer<QNetworkReply> guard(this);
        sslErrors(errors);
        if (guard && m_manager)
            m_manager->sslErrors(this, errors);
        if (guard && m_ignoreAll)
            socket->ignoreSslErrors();
    }

    void onEncrypted(QSslSocket *socket) {
        m_sslConfiguration = socket->sslConfiguration();
        QPointer<QNetworkReply> guard(this);
        encrypted();
        if (guard && m_manager)
            m_manager->encrypted(this);
        if (!guard || m_finished)
            return;
        const QByteArray protocol = m_sslConfiguration.nextNegotiatedProtocol();
        if (protocol == "h2" || (protocol.isEmpty() && http2Direct()))
            startHttp2();
        else if (http2Direct())
            finish(ProtocolFailure, QString("The server did not accept HTTP/2"));
        else
            sendRequest();
    }
#endif

    bool http2Allowed() const { return m_request.attribute(QNetworkRequest::Http2AllowedAttribute, true).toBool(); }
    bool http2Direct() const { return m_request.attribute(QNetworkRequest::Http2DirectAttribute, false).toBool(); }

    // Sends the request on an HTTP/2 connection over m_socket, as its only stream.
    void startHttp2() {
        m_http2 = true;
        m_h2Final = false;
        m_h2 = new Http2Connection(m_socket, Http2Connection::Role::Client, m_request.http2Configuration(), this);
        m_h2->start();
        m_h2Stream = m_h2->createStream();
        m_h2Stream->headersReceived = [this](const Hpack::HeaderList &headers, bool end) {
            onHttp2Headers(headers, end);
        };
        m_h2Stream->dataReceived = [this](const QByteArray &data, bool end) { onHttp2Data(data, end); };
        m_h2Stream->errorOccurred = [this](quint32 code, const QString &text) {
            if (m_finished || m_phase == Done)
                return;
            if (code == Http2::ConnectError)
                finish(RemoteHostClosedError, QString("Connection closed before the response was complete"));
            else
                finish(ProtocolFailure, text);
        };
        m_h2Stream->dataWritten = [this](qint64 n) {
            armTimeout();
            m_uploaded += n;
            uploadProgress(m_uploaded, m_upload.size());
        };

        QByteArray authority = m_url.host(QUrl::FullyEncoded).toUtf8();
        if (authority.contains(':'))
            authority = '[' + authority + ']';
        if (m_url.port() >= 0 && m_url.port() != defaultPort(m_url))
            authority += ':' + QByteArray::number(m_url.port());
        Hpack::HeaderList headers = {{":method", m_verb},
                                     {":scheme", m_url.scheme().toLatin1()},
                                     {":authority", authority},
                                     {":path", requestTarget()}};
        if (!m_request.hasRawHeader("User-Agent"))
            headers.append(Hpack::HeaderField("user-agent", "Nt/6"));
        if (!m_request.hasRawHeader("Accept"))
            headers.append(Hpack::HeaderField("accept", "*/*"));
        if (!m_url.userName().isEmpty() && !m_request.hasRawHeader("Authorization")) {
            const QByteArray credentials = (m_url.userName() + QChar(u':') + m_url.password()).toUtf8();
            headers.append(Hpack::HeaderField("authorization", "Basic " + credentials.toBase64()));
        }
        const bool hasBody = !m_upload.isEmpty() || m_verb == "POST" || m_verb == "PUT";
        if (hasBody)
            headers.append(Hpack::HeaderField("content-length", QByteArray::number(m_upload.size())));
        const QByteArray jarCookies = cookieHeader();
        if (!jarCookies.isEmpty())
            headers.append(Hpack::HeaderField("cookie", jarCookies));
        for (const QByteArray &name : m_request.rawHeaderList()) {
            const QByteArray lower = name.toLower();
            // Connection-specific fields have no place in HTTP/2 (RFC 9113, 8.2.2).
            if (lower == "host" || lower == "content-length" || lower == "connection" || lower == "keep-alive" ||
                lower == "proxy-connection" || lower == "transfer-encoding" || lower == "upgrade")
                continue;
            const QByteArray value = m_request.rawHeader(name);
            if (lower == "te" && value.trimmed().toLower() != "trailers")
                continue;
            headers.append(Hpack::HeaderField(lower, value));
        }
        m_uploaded = 0;
        m_h2Stream->sendHeaders(headers, !hasBody);
        if (hasBody)
            m_h2Stream->sendData(m_upload, true);
    }

    void onHttp2Headers(const Hpack::HeaderList &headers, bool endStream) {
        if (m_finished || m_phase == Done)
            return;
        armTimeout();
        m_receivedAny = true;
        if (m_h2Final) { // trailers
            if (endStream)
                complete();
            return;
        }
        int status = -1;
        QList<std::pair<QByteArray, QByteArray>> fields;
        for (const auto &h : headers) {
            if (h.first == ":status") {
                bool ok = false;
                status = h.second.size() == 3 ? h.second.toInt(&ok) : -1;
                if (!ok)
                    status = -1;
            } else if (!h.first.startsWith(':')) {
                fields.append(h);
            }
        }
        if (status < 100) {
            protocolError(QString("Invalid :status"));
            return;
        }
        if (status < 200) { // interim response
            if (endStream)
                protocolError(QString("The stream ended with an interim response"));
            return;
        }
        m_status = status;
        m_reason.clear();
        m_headers = fields;
        m_h2Final = true;
        storeCookies();
        if (revalidated())
            return;
        qint64 total = -1;
        for (const auto &h : m_headers) {
            if (sameName(h.first, "Content-Length") && !parseLength(h.second, &total))
                total = -1;
        }
        const bool noBody = m_verb == "HEAD" || m_status == 204 || m_status == 304;
        m_expected = noBody ? 0 : total;
        if (followsRedirect()) {
            redirect();
            return;
        }
        if (m_status == 401 && authenticate())
            return;
        prepareCacheDevice();
        QPointer<QNetworkReply> guard(this);
        metaDataChanged();
        if (!guard || m_finished)
            return;
        if (endStream || noBody)
            complete();
    }

    void onHttp2Data(const QByteArray &data, bool endStream) {
        if (m_finished || m_phase == Done)
            return;
        armTimeout();
        if (!m_h2Final) {
            protocolError(QString("Data before the response headers"));
            return;
        }
        QPointer<QNetworkReply> guard(this);
        deliverBytes(data.constData(), data.size());
        if (guard && !m_finished && endStream)
            complete();
    }

    void dropSocket() {
        if (m_h2) {
            if (m_h2Stream) {
                m_h2Stream->headersReceived = nullptr;
                m_h2Stream->dataReceived = nullptr;
                m_h2Stream->errorOccurred = nullptr;
                m_h2Stream->dataWritten = nullptr;
            }
            m_h2Stream = nullptr;
            m_h2->connectionClosed = nullptr;
            m_h2->deleteLater();
            m_h2 = nullptr;
        }
        if (!m_socket)
            return;
        QTcpSocket *s = m_socket;
        m_socket = nullptr;
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }

    void sendRequest() {
        const QByteArray target = m_route == HttpForward ? absoluteTarget() : requestTarget();

        QByteArray host = m_url.host(QUrl::FullyEncoded).toUtf8();
        if (m_url.port() >= 0 && m_url.port() != defaultPort(m_url))
            host += ':' + QByteArray::number(m_url.port());

        QByteArray out = m_verb + ' ' + target + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n";
        const auto addDefault = [&](const QByteArray &name, const QByteArray &value) {
            if (!m_request.hasRawHeader(name))
                out += name + ": " + value + "\r\n";
        };
        addDefault("User-Agent", "Nt/6");
        addDefault("Accept", "*/*");
        if (!m_url.userName().isEmpty() && !m_request.hasRawHeader("Authorization")) {
            const QByteArray credentials = (m_url.userName() + QChar(u':') + m_url.password()).toUtf8();
            out += "Authorization: Basic " + credentials.toBase64() + "\r\n";
        }
        if (!m_upload.isEmpty() || m_verb == "POST" || m_verb == "PUT")
            out += "Content-Length: " + QByteArray::number(m_upload.size()) + "\r\n";
        for (const QByteArray &name : m_request.rawHeaderList()) {
            if (!sameName(name, "Content-Length") && !sameName(name, "Host"))
                out += name + ": " + m_request.rawHeader(name) + "\r\n";
        }
        const QByteArray jarCookies = cookieHeader();
        if (!jarCookies.isEmpty())
            out += "Cookie: " + jarCookies + "\r\n";
        if (m_route == HttpForward)
            out += proxyHeaders();
        out += "\r\n";
        m_headerBytesLeft = out.size();
        m_uploaded = 0;
        m_socket->write(out + m_upload);
    }

    void onWritten(qint64 n) {
        armTimeout();
        if (m_h2)
            return; // HTTP/2 counts the body itself, without the frames around it
        const qint64 forHeaders = qMin(n, m_headerBytesLeft);
        m_headerBytesLeft -= forHeaders;
        const qint64 forBody = n - forHeaders;
        if (forBody > 0) {
            m_uploaded += forBody;
            uploadProgress(m_uploaded, m_upload.size());
        }
    }

    void onSocketError(QAbstractSocket::SocketError e) {
        if (m_finished || m_phase == Done)
            return;
        if (e == QAbstractSocket::RemoteHostClosedError)
            return; // onClosed() decides whether this was premature
        if (m_socket && m_socket->state() != QAbstractSocket::ConnectedState && !m_receivedAny &&
            !m_addresses.isEmpty()) {
            QTimer::singleShot(0, this, [this] { connectNext(); });
            return;
        }
        const QString text = m_socket ? m_socket->errorString() : QString();
        if (m_route != Direct && (m_tunnelling || (m_socket && m_socket->state() != QAbstractSocket::ConnectedState))) {
            if (e == QAbstractSocket::ConnectionRefusedError)
                finish(ProxyConnectionRefusedError, text);
            else if (e == QAbstractSocket::SocketTimeoutError)
                finish(ProxyTimeoutError, text);
            else
                finish(UnknownProxyError, text);
            return;
        }
        if (e == QAbstractSocket::SslHandshakeFailedError || e == QAbstractSocket::SslInvalidUserDataError ||
            e == QAbstractSocket::SslInternalError) {
            finish(SslHandshakeFailedError, text);
        } else if (e == QAbstractSocket::ConnectionRefusedError) {
            m_lastConnectError = ConnectionRefusedError;
            finish(ConnectionRefusedError, text);
        } else if (e == QAbstractSocket::SocketTimeoutError) {
            finish(TimeoutError, text);
        } else {
            finish(UnknownNetworkError, text);
        }
    }

    void onClosed() {
        if (m_finished || m_phase == Done)
            return;
        if (m_tunnelling) {
            finish(ProxyConnectionClosedError, QString("The proxy closed the connection"));
            return;
        }
        if (m_h2) {
            m_h2->deviceClosed(QString("Connection closed"));
            if (!m_finished && m_phase != Done)
                finish(RemoteHostClosedError, QString("Connection closed before the response was complete"));
            return;
        }
        if (m_socket)
            m_in += m_socket->readAll();
        parse();
        if (m_finished || m_phase == Done)
            return;
        if (m_phase == CloseBody)
            complete();
        else
            finish(RemoteHostClosedError, QString("Connection closed before the response was complete"));
    }

    void onData() {
        if (m_finished || !m_socket || m_h2) // an HTTP/2 connection reads the socket itself
            return;
        if (m_tunnelling) {
            tunnelData();
            return;
        }
        m_in += m_socket->readAll();
        m_receivedAny = true;
        armTimeout();
        parse();
    }

    // Returns the next line without its terminator, or false if incomplete.
    bool takeLine(QByteArray *line) {
        const qsizetype nl = m_in.indexOf('\n', m_inPos);
        if (nl < 0)
            return false;
        qsizetype end = nl;
        if (end > m_inPos && m_in[end - 1] == '\r')
            --end;
        *line = m_in.mid(m_inPos, end - m_inPos);
        m_inPos = nl + 1;
        return true;
    }

    void parse() {
        QPointer<QNetworkReply> guard(this);
        while (guard && !m_finished && m_phase != Done) {
            QByteArray line;
            switch (m_phase) {
            case StatusLine:
                if (!takeLine(&line)) {
                    if (!checkHeaderLimit())
                        return;
                    compact();
                    return;
                }
                if (!parseStatusLine(line))
                    return;
                m_phase = Headers;
                break;
            case Headers:
                if (!takeLine(&line)) {
                    if (!checkHeaderLimit())
                        return;
                    compact();
                    return;
                }
                if (!line.isEmpty()) {
                    if (!addHeader(line))
                        return;
                } else if (!headersDone()) {
                    return;
                }
                break;
            case FixedBody: {
                const qint64 n = qMin(m_remaining, m_in.size() - m_inPos);
                deliver(n);
                if (!guard || m_finished)
                    return;
                m_remaining -= n;
                if (m_remaining == 0)
                    complete();
                else {
                    compact();
                    return;
                }
                break;
            }
            case CloseBody:
                deliver(m_in.size() - m_inPos);
                compact();
                return;
            case ChunkSize:
                if (!takeLine(&line)) {
                    if (m_in.size() - m_inPos > 1024)
                        protocolError(QString("Chunk size line is too long"));
                    return;
                }
                if (!parseChunkSize(line, &m_remaining)) {
                    protocolError(QString("Invalid chunk size"));
                    return;
                }
                m_phase = m_remaining == 0 ? Trailers : ChunkData;
                break;
            case ChunkData: {
                const qint64 n = qMin(m_remaining, m_in.size() - m_inPos);
                deliver(n);
                if (!guard || m_finished)
                    return;
                m_remaining -= n;
                if (m_remaining > 0) {
                    compact();
                    return;
                }
                m_phase = ChunkEnd;
                break;
            }
            case ChunkEnd:
                if (!takeLine(&line))
                    return;
                if (!line.isEmpty()) {
                    protocolError(QString("Missing chunk terminator"));
                    return;
                }
                m_phase = ChunkSize;
                break;
            case Trailers:
                if (!takeLine(&line))
                    return;
                if (line.isEmpty())
                    complete();
                break;
            case Done:
                break;
            }
        }
    }

    void compact() {
        m_in = m_in.mid(m_inPos);
        m_inPos = 0;
    }

    bool checkHeaderLimit() {
        if (m_in.size() - m_inPos > kMaxHeaderBytes) {
            protocolError(QString("Response headers are too large"));
            return false;
        }
        return true;
    }

    void protocolError(const QString &text) { finish(ProtocolFailure, text); }

    bool parseStatusLine(const QByteArray &line) {
        const bool version = line.startsWith("HTTP/1.1 ") || line.startsWith("HTTP/1.0 ");
        if (!version || line.size() < 12) {
            protocolError(QString("Invalid status line"));
            return false;
        }
        int code = 0;
        for (int i = 9; i < 12; ++i) {
            if (line[i] < '0' || line[i] > '9') {
                protocolError(QString("Invalid status code"));
                return false;
            }
            code = code * 10 + (line[i] - '0');
        }
        if (line.size() > 12 && line[12] != ' ') {
            protocolError(QString("Invalid status line"));
            return false;
        }
        m_status = code;
        m_reason = line.mid(13);
        m_headers.clear();
        m_headerTotal = line.size();
        return true;
    }

    bool addHeader(const QByteArray &line) {
        m_headerTotal += line.size();
        if (m_headerTotal > kMaxHeaderBytes) {
            protocolError(QString("Response headers are too large"));
            return false;
        }
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0 || !isToken(line.left(colon))) {
            protocolError(QString("Invalid response header"));
            return false;
        }
        m_headers.append({line.left(colon), line.mid(colon + 1).trimmed()});
        return true;
    }

    bool headersDone() {
        if (m_status >= 100 && m_status < 200) { // interim response
            m_phase = StatusLine;
            return true;
        }

        qint64 total = -1;
        bool chunked = false;
        for (const auto &h : m_headers) {
            if (sameName(h.first, "Transfer-Encoding")) {
                if (h.second.toLower().contains("chunked"))
                    chunked = true;
            } else if (sameName(h.first, "Content-Length")) {
                qint64 v = 0;
                if (!parseLength(h.second, &v) || (total >= 0 && total != v)) {
                    protocolError(QString("Invalid Content-Length"));
                    return false;
                }
                total = v;
            }
        }
        const bool noBody = m_verb == "HEAD" || m_status == 204 || m_status == 304;
        m_expected = chunked || noBody ? (noBody ? 0 : -1) : total;

        if (m_status == 407 && m_route == HttpForward) {
            if (!proxyAuthenticate())
                finish(ProxyAuthenticationRequiredError, QString("Proxy requires authentication"));
            return false;
        }
        storeCookies();
        if (revalidated())
            return false;
        if (followsRedirect())
            return redirect();
        if (m_status == 401 && authenticate())
            return false;

        prepareCacheDevice();
        QPointer<QNetworkReply> guard(this);
        metaDataChanged();
        if (!guard || m_finished)
            return false;
        if (noBody) {
            complete();
        } else if (chunked) {
            m_phase = ChunkSize;
        } else if (total >= 0) {
            m_remaining = total;
            m_phase = FixedBody;
            if (total == 0)
                complete();
        } else {
            m_phase = CloseBody;
        }
        return !m_finished;
    }

    bool followsRedirect() const {
        const bool redirectStatus =
            m_status == 301 || m_status == 302 || m_status == 303 || m_status == 307 || m_status == 308;
        return redirectStatus && m_policy != QNetworkRequest::ManualRedirectPolicy && hasRawHeader("Location");
    }

    bool redirect() {
        if (++m_redirects > m_request.maximumRedirectsAllowed()) {
            finish(TooManyRedirectsError, QString("Too many redirects"));
            return false;
        }
        QUrl target = m_url.resolved(QUrl(QString::fromUtf8(rawHeader("Location"))));
        if (m_manager)
            target = m_manager->upgradedForHsts(target);
        if (!target.isValid()) {
            protocolError(QString("Invalid redirect location"));
            return false;
        }
        const bool sameOrigin = originOf(target) == originOf(m_url);
        if (m_policy == QNetworkRequest::SameOriginRedirectPolicy && !sameOrigin) {
            finish(InsecureRedirectError, QString("Redirect leaves the origin"));
            return false;
        }
        if (!supportedScheme(target)) {
            finish(InsecureRedirectError, QString("Redirect to an unsupported scheme"));
            return false;
        }
        if (m_policy == QNetworkRequest::NoLessSafeRedirectPolicy && m_url.scheme() == QString("https") &&
            target.scheme() != QString("https")) {
            finish(InsecureRedirectError, QString("Redirect from https to http"));
            return false;
        }
        // Credentials belong to the origin they were given for.
        if (!sameOrigin) {
            m_request.setRawHeader("Authorization", QByteArray());
            m_request.setRawHeader("Cookie", QByteArray());
#ifndef QT_NO_SSL
            // Accepting one server's bad certificate says nothing about another.
            m_ignoreAll = false;
            m_ignoreList.clear();
#endif
        }
        // Only 307 and 308 promise to repeat the method and body.
        if (m_status == 303 || ((m_status == 301 || m_status == 302) && m_verb == "POST")) {
            if (m_verb != "HEAD")
                m_verb = "GET";
            m_upload.clear();
            m_request.setRawHeader("Content-Type", QByteArray());
        }
        m_url = target;
        QPointer<QNetworkReply> guard(this);
        redirected(target);
        if (guard && !m_finished)
            restart();
        return false;
    }

    // The request target of the URL: its path and query.
    QByteArray requestTarget() const {
        QByteArray target = m_url.path(QUrl::FullyEncoded).toUtf8();
        if (target.isEmpty())
            target = "/";
        if (m_url.hasQuery())
            target += '?' + m_url.query(QUrl::FullyEncoded).toUtf8();
        return target;
    }

    // The value of the Authorization header that answers `challenge` with `user` and `password`.
    QByteArray authorization(const Challenge &challenge, const QString &user, const QString &password) const {
        if (challenge.scheme == "basic")
            return "Basic " + (user + QChar(u':') + password).toUtf8().toBase64();
        const QByteArray realm = challenge.params.value("realm");
        const QByteArray nonce = challenge.params.value("nonce");
        const QByteArray uri = requestTarget();
        const QByteArray cnonce = clientNonce();
        const QByteArray nc = "00000001";
        QByteArray ha1 = md5Hex(user.toUtf8() + ':' + realm + ':' + password.toUtf8());
        if (challenge.params.value("algorithm").toLower() == "md5-sess")
            ha1 = md5Hex(ha1 + ':' + nonce + ':' + cnonce);
        const QByteArray ha2 = md5Hex(m_verb + ':' + uri);
        bool qopAuth = false;
        for (const QByteArray &q : challenge.params.value("qop").split(','))
            qopAuth = qopAuth || q.trimmed().toLower() == "auth";
        const QByteArray response = qopAuth ? md5Hex(ha1 + ':' + nonce + ':' + nc + ':' + cnonce + ":auth:" + ha2)
                                            : md5Hex(ha1 + ':' + nonce + ':' + ha2);
        QByteArray header = "Digest username=" + quoted(user.toUtf8()) + ", realm=" + quoted(realm) +
                            ", nonce=" + quoted(nonce) + ", uri=" + quoted(uri) + ", response=" + quoted(response);
        if (challenge.params.contains("algorithm"))
            header += ", algorithm=" + challenge.params.value("algorithm");
        if (qopAuth)
            header += ", qop=auth, nc=" + nc + ", cnonce=" + quoted(cnonce);
        if (challenge.params.contains("opaque"))
            header += ", opaque=" + quoted(challenge.params.value("opaque"));
        return header;
    }

    // The challenge to answer: Digest with MD5 if the server offers it, else Basic. False if there is neither.
    bool pickChallenge(Challenge *picked) const {
        bool found = false;
        for (const auto &h : m_headers) {
            if (!sameName(h.first, "WWW-Authenticate"))
                continue;
            const Challenge c = parseChallenge(h.second);
            const QByteArray algorithm = c.params.value("algorithm").toLower();
            const bool digest =
                c.scheme == "digest" && (algorithm.isEmpty() || algorithm == "md5" || algorithm == "md5-sess");
            if (digest) {
                *picked = c;
                return true;
            }
            if (c.scheme == "basic" && !found) {
                *picked = c;
                found = true;
            }
        }
        return found;
    }

    // Answers a 401: finds credentials (those of the URL, those that worked before, or those that a slot of
    // authenticationRequired() gives) and sends the request again with them. Returns false if there are none, and
    // the 401 response is the result.
    bool authenticate() {
        Challenge challenge;
        if (!pickChallenge(&challenge) || ++m_authAttempts > 8)
            return false;
        const QString realm = QString::fromUtf8(challenge.params.value("realm"));
        const QString origin = originOf(m_url);
        QString user, password;
        bool have = false;
        // The credentials of the URL went out with the first request as Basic; Digest still needs them.
        if (!m_triedUrl && !m_url.userName().isEmpty()) {
            m_triedUrl = true;
            if (challenge.scheme == "digest") {
                user = m_url.userName();
                password = m_url.password();
                have = true;
            }
        }
        if (!have && !m_triedCache && m_manager) {
            m_triedCache = true;
            for (const auto &c : m_manager->m_credentials) {
                if (c.origin == origin && c.realm == realm) {
                    user = c.user;
                    password = c.password;
                    have = true;
                    break;
                }
            }
        }
        if (!have) {
            QAuthenticator authenticator;
            authenticator.setRealm(realm);
            for (auto it = challenge.params.cbegin(); it != challenge.params.cend(); ++it)
                authenticator.setOption(QString::fromLatin1(it.key()), QString::fromUtf8(it.value()));
            QPointer<QNetworkReply> guard(this);
            if (m_manager)
                m_manager->authenticationRequired(this, &authenticator);
            if (!guard)
                return true; // deleted by a slot: nothing more to do
            if (m_finished || authenticator.user().isEmpty())
                return false;
            if (m_asked && authenticator.user() == m_authUser && authenticator.password() == m_authPassword)
                return false; // the same credentials failed already
            m_asked = true;
            user = authenticator.user();
            password = authenticator.password();
        }
        m_authUser = user;
        m_authPassword = password;
        m_authRealm = realm;
        m_request.setRawHeader("Authorization", authorization(challenge, user, password));
        restart();
        return true;
    }

    // Remembers credentials that worked, for the next request to the same server and realm.
    void rememberCredentials() {
        if (!m_manager || m_authUser.isEmpty())
            return;
        const QString origin = originOf(m_url);
        for (auto &c : m_manager->m_credentials) {
            if (c.origin == origin && c.realm == m_authRealm) {
                c.user = m_authUser;
                c.password = m_authPassword;
                return;
            }
        }
        m_manager->m_credentials.append({origin, m_authRealm, m_authUser, m_authPassword});
    }

    // Sends the request again on a new connection: after a redirect, or with credentials.
    void restart() {
        for (const QByteArray &name : std::as_const(m_addedConditionals))
            m_request.setRawHeader(name, QByteArray());
        m_addedConditionals.clear();
        m_revalidating = false;
        m_tunnelling = false;
        m_tunnelIn.clear();
        m_in.clear();
        m_inPos = 0;
        m_phase = StatusLine;
        m_status = 0;
        m_headers.clear();
        m_receivedAny = false;
        dropSocket();
        QTimer::singleShot(0, this, [this] {
            if (!m_finished)
                begin();
        });
    }

    void deliver(qint64 n) {
        if (n <= 0)
            return;
        const qint64 at = m_inPos;
        m_inPos += n;
        deliverBytes(m_in.constData() + at, n);
    }

    void deliverBytes(const char *data, qint64 n) {
        if (n <= 0)
            return;
        m_body.append(data, qsizetype(n));
        m_downloaded += n;
        if (m_cacheDevice)
            m_cacheDevice->write(data, n);
        QPointer<QNetworkReply> guard(this);
        downloadProgress(m_downloaded, m_expected);
        if (guard && !m_finished) {
            readyRead();
            if (guard)
                channelReadyRead(0);
        }
    }

    void complete() {
        m_phase = Done;
        if (m_status != 401)
            rememberCredentials();
        rememberProxyCredentials();
        const NetworkError e = errorForStatus(m_status);
        if (m_cacheDevice && m_cache) {
            QIODevice *device = m_cacheDevice;
            m_cacheDevice = nullptr;
            if (e == NoError)
                m_cache->insert(device);
            else
                m_cache->remove(m_url);
        }
        finish(e, e == NoError ? QString() : QString("Server replied: ") + QString::fromUtf8(m_reason));
    }

    void finish(NetworkError error, const QString &text) {
        if (m_finished)
            return;
        m_finished = true;
        m_error = error;
        if (!text.isEmpty())
            setErrorString(text);
        m_phase = Done;
        m_timer.stop();
        dropCacheDevice();
        if (m_lookup >= 0) {
            QHostInfo::abortHostLookup(m_lookup);
            m_lookup = -1;
        }
        dropSocket();
        // abort() and early failures may be called from inside a slot.
        QTimer::singleShot(0, this, [this] { emitFinished(); });
    }

    void armTimeout() {
        if (m_timeoutMs <= 0)
            return;
        if (m_timer.interval() != m_timeoutMs) {
            m_timer.setSingleShot(true);
            QObject::connect(&m_timer, &QTimer::timeout, this, [this] {
                if (m_tunnelling)
                    finish(ProxyTimeoutError, QString("The proxy did not answer in time"));
                else
                    finish(TimeoutError, QString("Operation timed out"));
            });
        }
        m_timer.start(m_timeoutMs);
    }

    // ---- Cookies

    // The Cookie header from the cookie jar, unless the request sets its own or CookieLoadControlAttribute is Manual.
    QByteArray cookieHeader() const {
        if (!m_manager || m_request.hasRawHeader("Cookie"))
            return QByteArray();
        if (m_request.attribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Automatic).toInt() ==
            QNetworkRequest::Manual)
            return QByteArray();
        QByteArray out;
        for (const QNetworkCookie &cookie : m_manager->cookieJar()->cookiesForUrl(m_url)) {
            if (!out.isEmpty())
                out += "; ";
            out += cookie.toRawForm(QNetworkCookie::NameAndValueOnly);
        }
        return safeValue(out) ? out : QByteArray();
    }

    // Stores the cookies that the response sets in the cookie jar, unless CookieSaveControlAttribute is Manual.
    void storeCookies() {
        storeHsts();
        if (!m_manager ||
            m_request.attribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Automatic).toInt() ==
                QNetworkRequest::Manual)
            return;
        QList<QNetworkCookie> cookies;
        for (const auto &h : std::as_const(m_headers)) {
            if (sameName(h.first, "Set-Cookie"))
                cookies += QNetworkCookie::parseCookies(h.second);
        }
        if (!cookies.isEmpty())
            m_manager->cookieJar()->setCookiesFromUrl(cookies, m_url);
    }

    // Passes the first Strict-Transport-Security header of an https response to the manager, unless certificate
    // errors were ignored on the way (RFC 6797, section 8.1).
    void storeHsts() {
        if (!m_manager || !m_manager->m_hstsEnabled || m_url.scheme() != QString("https"))
            return;
#ifndef QT_NO_SSL
        if (m_ignoreAll || !m_ignoreList.isEmpty())
            return;
#endif
        for (const auto &h : std::as_const(m_headers)) {
            if (sameName(h.first, "Strict-Transport-Security")) {
                m_manager->storeHstsHeader(m_url, h.second);
                return;
            }
        }
    }

    // ---- Cache

    bool cacheApplies() const { return m_cache && m_verb == "GET"; }

    // Answers the request from the cache if CacheLoadControlAttribute and the freshness of the stored response
    // allow it, and otherwise adds the validators of a stale response, so that a 304 can be answered from it.
    // Returns true if the reply is answered (or failed) without the network.
    bool loadFromCache() {
        if (!cacheApplies())
            return false;
        const int control =
            m_request.attribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferNetwork).toInt();
        if (control == QNetworkRequest::AlwaysNetwork)
            return false;
        const QNetworkCacheMetaData meta = m_cache->metaData(m_url);
        if (!meta.isValid()) {
            if (control != QNetworkRequest::AlwaysCache)
                return false;
            finish(ContentNotFoundError, QString("Item not found in the cache"));
            return true;
        }
        const bool fresh = meta.expirationDate().isValid() && meta.expirationDate() > QDateTime::currentDateTimeUtc();
        if (control == QNetworkRequest::PreferCache || control == QNetworkRequest::AlwaysCache || fresh) {
            if (serveFromCache(meta))
                return true;
            if (control == QNetworkRequest::AlwaysCache) {
                finish(ContentNotFoundError, QString("Item not found in the cache"));
                return true;
            }
            return false;
        }
        if (m_request.hasRawHeader("If-None-Match") || m_request.hasRawHeader("If-Modified-Since"))
            return false; // the application validates itself
        for (const auto &h : meta.rawHeaders()) {
            if (sameName(h.first, "ETag") && !h.second.isEmpty()) {
                m_request.setRawHeader("If-None-Match", h.second);
                m_addedConditionals.append("If-None-Match");
            } else if (sameName(h.first, "Last-Modified") && !h.second.isEmpty()) {
                m_request.setRawHeader("If-Modified-Since", h.second);
                m_addedConditionals.append("If-Modified-Since");
            }
        }
        m_revalidating = !m_addedConditionals.isEmpty();
        m_staleMeta = meta;
        return false;
    }

    // Finishes the reply with the response stored for `meta`. False if the cache has no body for it.
    bool serveFromCache(const QNetworkCacheMetaData &meta) {
        QIODevice *device = m_cache ? m_cache->data(meta.url()) : nullptr;
        if (!device)
            return false;
        const QByteArray body = device->readAll();
        delete device;
        dropSocket();
        const QNetworkCacheMetaData::AttributesMap attributes = meta.attributes();
        m_status = attributes.value(QNetworkRequest::HttpStatusCodeAttribute, 200).toInt();
        m_reason = attributes.value(QNetworkRequest::HttpReasonPhraseAttribute).toByteArray();
        m_headers = meta.rawHeaders();
        m_fromCache = true;
        m_expected = body.size();
        m_phase = Done;
        QPointer<QNetworkReply> guard(this);
        metaDataChanged();
        if (!guard || m_finished)
            return true;
        deliverBytes(body.constData(), body.size());
        if (!guard || m_finished)
            return true;
        complete();
        return true;
    }

    // Answers a 304 to a revalidation from the cache, with the stored metadata updated. False if this was not one.
    bool revalidated() {
        if (!m_revalidating || m_status != 304 || !m_cache)
            return false;
        m_revalidating = false;
        QNetworkCacheMetaData::RawHeaderList merged = m_staleMeta.rawHeaders();
        for (const auto &h : std::as_const(m_headers)) {
            if (!storableHeader(h.first) || sameName(h.first, "Content-Length"))
                continue;
            merged.removeIf([&](const QNetworkCacheMetaData::RawHeader &old) { return sameName(old.first, h.first); });
        }
        for (const auto &h : std::as_const(m_headers)) {
            if (storableHeader(h.first) && !sameName(h.first, "Content-Length"))
                merged.append(h);
        }
        QNetworkCacheMetaData meta = m_staleMeta;
        meta.setRawHeaders(merged);
        fillFreshness(&meta, merged);
        m_cache->updateMetaData(meta);
        return serveFromCache(meta);
    }

    static bool storableHeader(const QByteArray &name) {
        static const char *const dropped[] = {"connection", "keep-alive", "proxy-authenticate", "proxy-authorization",
                                              "te",         "trailer",    "transfer-encoding",  "upgrade",
                                              "set-cookie", "set-cookie2"};
        const QByteArray lower = name.toLower();
        for (const char *d : dropped) {
            if (lower == d)
                return false;
        }
        return true;
    }

    // Sets the last-modified and expiration dates of `meta` from `headers` (RFC 9111, 4.2): max-age, else Expires,
    // else a tenth of the time since the last modification. no-cache leaves no expiration, so the response is
    // always revalidated.
    static void fillFreshness(QNetworkCacheMetaData *meta, const QNetworkCacheMetaData::RawHeaderList &headers) {
        QByteArray cacheControl, pragma, expires, date, lastModified;
        for (const auto &h : headers) {
            if (sameName(h.first, "Cache-Control"))
                cacheControl += (cacheControl.isEmpty() ? "" : ",") + h.second.toLower();
            else if (sameName(h.first, "Pragma"))
                pragma += h.second.toLower();
            else if (sameName(h.first, "Expires"))
                expires = h.second;
            else if (sameName(h.first, "Date"))
                date = h.second;
            else if (sameName(h.first, "Last-Modified"))
                lastModified = h.second;
        }
        const QDateTime now = QDateTime::currentDateTimeUtc();
        meta->setLastModified(parseHttpDate(lastModified));
        bool noCache = pragma.contains("no-cache");
        qint64 maxAge = -1;
        for (const QByteArray &directive : cacheControl.split(',')) {
            const QByteArray d = directive.trimmed();
            if (d == "no-cache" || d.startsWith("no-cache="))
                noCache = true;
            if (d == "no-store")
                meta->setSaveToDisk(false);
            if (d.startsWith("max-age=")) {
                bool ok = false;
                const qint64 v = d.mid(8).trimmed().replace("\"", "").toLongLong(&ok);
                if (ok)
                    maxAge = qMax<qint64>(0, v);
            }
        }
        QDateTime expiration; // invalid: revalidate every time
        if (noCache) {
            // stays invalid
        } else if (maxAge >= 0) {
            expiration = now.addSecs(maxAge);
        } else if (!expires.isEmpty()) {
            const QDateTime e = parseHttpDate(expires);
            const QDateTime d = parseHttpDate(date);
            if (!e.isValid())
                expiration = now; // an invalid date means already expired
            else if (d.isValid())
                expiration = now.addSecs(d.secsTo(e));
            else
                expiration = e;
        } else if (meta->lastModified().isValid() && meta->lastModified() < now) {
            expiration = now.addSecs(meta->lastModified().secsTo(now) / 10);
        }
        meta->setExpirationDate(expiration);
    }

    // Opens the cache device that the body of a 200 response to a GET is written to, if it may be stored.
    void prepareCacheDevice() {
        if (!cacheApplies() || m_status != 200 || m_cacheDevice)
            return;
        if (!m_request.attribute(QNetworkRequest::CacheSaveControlAttribute, true).toBool())
            return;
        QNetworkCacheMetaData meta;
        meta.setUrl(m_url);
        QNetworkCacheMetaData::RawHeaderList headers;
        for (const auto &h : std::as_const(m_headers)) {
            if (storableHeader(h.first))
                headers.append(h);
        }
        meta.setRawHeaders(headers);
        fillFreshness(&meta, headers);
        QNetworkCacheMetaData::AttributesMap attributes;
        attributes.insert(QNetworkRequest::HttpStatusCodeAttribute, m_status);
        if (!m_reason.isEmpty())
            attributes.insert(QNetworkRequest::HttpReasonPhraseAttribute, m_reason);
        meta.setAttributes(attributes);
        m_cacheDevice = m_cache->prepare(meta);
    }

    void dropCacheDevice() {
        if (!m_cacheDevice)
            return;
        m_cacheDevice = nullptr;
        if (m_cache)
            m_cache->remove(m_url);
    }

    // ---- Proxies

    // Picks the first proxy of the manager's list that can carry the request, and the route through it. False,
    // with the reply failed, if there is none.
    bool chooseProxy() {
        const QList<QNetworkProxy> proxies =
            m_manager ? m_manager->proxiesFor(m_url) : QNetworkProxyFactory::proxyForQuery(QNetworkProxyQuery(m_url));
        const bool secure = m_url.scheme() == QString("https");
        for (QNetworkProxy proxy : proxies) {
            if (proxy.type() == QNetworkProxy::DefaultProxy)
                proxy = QNetworkProxy::applicationProxy();
            switch (proxy.type()) {
            case QNetworkProxy::DefaultProxy:
            case QNetworkProxy::NoProxy:
                m_route = Direct;
                m_proxy = QNetworkProxy(QNetworkProxy::NoProxy);
                return true;
            case QNetworkProxy::HttpProxy:
            case QNetworkProxy::HttpCachingProxy: {
                const bool tunnel = secure || http2Direct();
                if (proxy.hostName().isEmpty() ||
                    (tunnel && !proxy.capabilities().testFlag(QNetworkProxy::TunnelingCapability)))
                    continue;
                m_route = tunnel ? HttpTunnel : HttpForward;
                break;
            }
            case QNetworkProxy::Socks5Proxy:
                if (proxy.hostName().isEmpty())
                    continue;
                m_route = Socks;
                break;
            case QNetworkProxy::FtpCachingProxy:
                continue;
            }
            const bool sameProxy = m_proxy.hostName() == proxy.hostName() && m_proxy.port() == proxy.port();
            m_proxy = proxy;
            if (!sameProxy || m_proxyUser.isEmpty()) {
                m_proxyUser = proxy.user();
                m_proxyPassword = proxy.password();
            }
            if (m_proxyUser.isEmpty() && m_manager) {
                for (const auto &c : std::as_const(m_manager->m_proxyCredentials)) {
                    if (c.origin == proxyKey()) {
                        m_proxyUser = c.user;
                        m_proxyPassword = c.password;
                        m_proxyTriedCache = true;
                        break;
                    }
                }
            }
            return true;
        }
        finish(ProxyNotFoundError, QString("No proxy can carry this request"));
        return false;
    }

    QString proxyKey() const { return m_proxy.hostName().toLower() + QChar(u':') + QString::number(m_proxy.port()); }

    QByteArray authority() const {
        QByteArray host = m_url.host(QUrl::FullyEncoded).toUtf8();
        if (host.contains(':'))
            host = '[' + host + ']';
        return host + ':' + QByteArray::number(m_url.port(defaultPort(m_url)));
    }

    // The request target in absolute form, for a request forwarded by an HTTP proxy.
    QByteArray absoluteTarget() const {
        QByteArray host = m_url.host(QUrl::FullyEncoded).toUtf8();
        if (host.contains(':'))
            host = '[' + host + ']';
        if (m_url.port() >= 0 && m_url.port() != defaultPort(m_url))
            host += ':' + QByteArray::number(m_url.port());
        return m_url.scheme().toLatin1() + "://" + host + requestTarget();
    }

    // The headers for an HTTP proxy: its credentials and the headers set on the QNetworkProxy.
    QByteArray proxyHeaders() const {
        QByteArray out;
        if (!m_proxyUser.isEmpty())
            out += "Proxy-Authorization: Basic " + (m_proxyUser + QChar(u':') + m_proxyPassword).toUtf8().toBase64() +
                   "\r\n";
        for (const QByteArray &name : m_proxy.rawHeaderList()) {
            const QByteArray value = m_proxy.rawHeader(name);
            if (isToken(name) && safeValue(value) && !sameName(name, "Proxy-Authorization"))
                out += name + ": " + value + "\r\n";
        }
        return out;
    }

    // Opens the tunnel to the server through the proxy, once connected to the proxy.
    void startTunnel() {
        m_tunnelling = true;
        m_tunnelIn.clear();
        m_tunnelStep = 0;
        armTimeout();
        if (m_route == HttpTunnel) {
            QByteArray out = "CONNECT " + authority() + " HTTP/1.1\r\nHost: " + authority() + "\r\n";
            if (!m_proxy.hasRawHeader("User-Agent"))
                out += "User-Agent: Nt/6\r\n";
            out += proxyHeaders() + "\r\n";
            m_socket->write(out);
            return;
        }
        // SOCKS 5 (RFC 1928): offer no authentication, and user name and password (RFC 1929) if there are some.
        QByteArray greeting("\x05", 1);
        if (m_proxyUser.isEmpty())
            greeting += QByteArray("\x01\x00", 2);
        else
            greeting += QByteArray("\x02\x00\x02", 3);
        m_socket->write(greeting);
    }

    void tunnelData() {
        m_tunnelIn += m_socket->readAll();
        armTimeout();
        if (m_route == HttpTunnel)
            httpTunnelData();
        else
            socksData();
    }

    void httpTunnelData() {
        const qsizetype end = m_tunnelIn.indexOf("\r\n\r\n");
        if (end < 0) {
            if (m_tunnelIn.size() > kMaxHeaderBytes)
                finish(UnknownProxyError, QString("The proxy's response is too large"));
            return;
        }
        const QList<QByteArray> lines = m_tunnelIn.left(end).split('\n');
        const QByteArray status = lines.first().trimmed();
        if (!status.startsWith("HTTP/1.") || status.size() < 12) {
            finish(UnknownProxyError, QString("Invalid response from the proxy"));
            return;
        }
        const int code = status.mid(9, 3).toInt();
        const QByteArray rest = m_tunnelIn.mid(end + 4);
        if (code >= 200 && code < 300) {
            tunnelUp(rest);
            return;
        }
        if (code == 407) {
            m_headers.clear();
            for (qsizetype i = 1; i < lines.size(); ++i) {
                const QByteArray line = lines.at(i).trimmed();
                const qsizetype colon = line.indexOf(':');
                if (colon > 0)
                    m_headers.append({line.left(colon), line.mid(colon + 1).trimmed()});
            }
            if (!proxyAuthenticate())
                finish(ProxyAuthenticationRequiredError, QString("Proxy requires authentication"));
            return;
        }
        if (code == 403 || code == 405)
            finish(ProxyConnectionRefusedError, QString("The proxy refused the tunnel: ") + QString::fromUtf8(status));
        else
            finish(UnknownProxyError, QString("The proxy could not open the tunnel: ") + QString::fromUtf8(status));
    }

    void socksData() {
        const auto byte = [this](qsizetype i) { return quint8(m_tunnelIn.at(i)); };
        if (m_tunnelStep == 0) { // the method the proxy chose
            if (m_tunnelIn.size() < 2)
                return;
            if (byte(0) != 5) {
                finish(UnknownProxyError, QString("The proxy is not a SOCKS 5 proxy"));
                return;
            }
            const quint8 method = byte(1);
            m_tunnelIn.remove(0, 2);
            if (method == 0) {
                socksConnect();
            } else if (method == 2 && !m_proxyUser.isEmpty()) {
                const QByteArray user = m_proxyUser.toUtf8().left(255);
                const QByteArray password = m_proxyPassword.toUtf8().left(255);
                QByteArray out("\x01", 1);
                out += char(user.size());
                out += user;
                out += char(password.size());
                out += password;
                m_tunnelStep = 1;
                m_socket->write(out);
            } else if (!proxyAuthenticate()) {
                finish(ProxyAuthenticationRequiredError, QString("The SOCKS proxy requires authentication"));
            }
            return;
        }
        if (m_tunnelStep == 1) { // the result of the authentication
            if (m_tunnelIn.size() < 2)
                return;
            const bool accepted = byte(1) == 0;
            m_tunnelIn.remove(0, 2);
            if (accepted)
                socksConnect();
            else if (!proxyAuthenticate())
                finish(ProxyAuthenticationRequiredError, QString("The SOCKS proxy refused the credentials"));
            return;
        }
        // The reply to CONNECT: version, reply, reserved, address type, address, port.
        if (m_tunnelIn.size() < 5)
            return;
        if (byte(0) != 5) {
            finish(UnknownProxyError, QString("Invalid reply from the SOCKS proxy"));
            return;
        }
        const quint8 reply = byte(1);
        if (reply != 0) {
            switch (reply) {
            case 2:
                finish(ProxyConnectionRefusedError, QString("The SOCKS proxy does not allow the connection"));
                break;
            case 3:
            case 4:
                finish(HostNotFoundError, QString("The SOCKS proxy could not reach the host"));
                break;
            case 5:
                finish(ConnectionRefusedError, QString("The server refused the connection"));
                break;
            case 6:
                finish(TimeoutError, QString("The SOCKS proxy timed out connecting to the host"));
                break;
            default:
                finish(UnknownProxyError, QString("The SOCKS proxy failed to connect"));
                break;
            }
            return;
        }
        qsizetype length = 0;
        switch (byte(3)) {
        case 1:
            length = 4 + 4 + 2;
            break;
        case 4:
            length = 4 + 16 + 2;
            break;
        case 3:
            length = 4 + 1 + byte(4) + 2;
            break;
        default:
            finish(UnknownProxyError, QString("Invalid reply from the SOCKS proxy"));
            return;
        }
        if (m_tunnelIn.size() < length)
            return;
        tunnelUp(m_tunnelIn.mid(length));
    }

    void socksConnect() {
        QByteArray out("\x05\x01\x00", 3);
        const QString host = m_url.host();
        const QHostAddress literal(host);
        if (!literal.isNull() && literal.protocol() == QAbstractSocket::IPv4Protocol) {
            out += '\x01';
            const quint32 ip = literal.toIPv4Address();
            out += char(ip >> 24);
            out += char((ip >> 16) & 0xff);
            out += char((ip >> 8) & 0xff);
            out += char(ip & 0xff);
        } else if (!literal.isNull()) {
            out += '\x04';
            const Q_IPV6ADDR ip = literal.toIPv6Address();
            out += QByteArray(reinterpret_cast<const char *>(&ip), 16);
        } else {
            const QByteArray name = m_url.host(QUrl::FullyEncoded).toUtf8();
            if (name.size() > 255) {
                finish(HostNotFoundError, QString("Host name too long for SOCKS"));
                return;
            }
            out += '\x03';
            out += char(name.size());
            out += name;
        }
        const int port = m_url.port(defaultPort(m_url));
        out += char((port >> 8) & 0xff);
        out += char(port & 0xff);
        m_tunnelStep = 2;
        m_socket->write(out);
    }

    // The tunnel is open: speak to the server through it, with TLS for https.
    void tunnelUp(const QByteArray &rest) {
        m_tunnelling = false;
        m_tunnelIn.clear();
        m_proxyWorked = true;
        m_in = rest;
        m_inPos = 0;
#ifndef QT_NO_SSL
        if (m_url.scheme() == QString("https")) {
            static_cast<QSslSocket *>(m_socket)->startClientEncryption();
            return;
        }
#endif
        if (http2Direct())
            startHttp2();
        else
            sendRequest();
    }

    // Answers a proxy that asks for credentials: those that worked before for it, or those that a slot of
    // proxyAuthenticationRequired() gives, then connects again. False if there are none.
    bool proxyAuthenticate() {
        if (!m_manager || ++m_proxyAuthAttempts > 8)
            return false;
        bool have = false;
        if (!m_proxyTriedCache) {
            m_proxyTriedCache = true;
            for (const auto &c : std::as_const(m_manager->m_proxyCredentials)) {
                if (c.origin == proxyKey() && (c.user != m_proxyUser || c.password != m_proxyPassword)) {
                    m_proxyUser = c.user;
                    m_proxyPassword = c.password;
                    have = true;
                    break;
                }
            }
        }
        if (!have) {
            QAuthenticator authenticator;
            for (const auto &h : std::as_const(m_headers)) {
                if (sameName(h.first, "Proxy-Authenticate")) {
                    const Challenge c = parseChallenge(h.second);
                    authenticator.setRealm(QString::fromUtf8(c.params.value("realm")));
                    for (auto it = c.params.cbegin(); it != c.params.cend(); ++it)
                        authenticator.setOption(QString::fromLatin1(it.key()), QString::fromUtf8(it.value()));
                }
            }
            const QString failedUser = m_proxyUser;
            const QString failedPassword = m_proxyPassword;
            QPointer<QNetworkReply> guard(this);
            m_manager->proxyAuthenticationRequired(m_proxy, &authenticator);
            if (!guard)
                return true; // deleted by a slot
            if (m_finished || authenticator.user().isEmpty())
                return false;
            if (authenticator.user() == failedUser && authenticator.password() == failedPassword)
                return false;
            m_proxyUser = authenticator.user();
            m_proxyPassword = authenticator.password();
        }
        m_headers.clear();
        m_status = 0;
        restart();
        return true;
    }

    void rememberProxyCredentials() {
        if (!m_manager || (!m_proxyWorked && m_route != HttpForward) || m_route == Direct || m_proxyUser.isEmpty())
            return;
        const QString key = proxyKey();
        for (auto &c : m_manager->m_proxyCredentials) {
            if (c.origin == key) {
                c.user = m_proxyUser;
                c.password = m_proxyPassword;
                return;
            }
        }
        m_manager->m_proxyCredentials.append({key, QString(), m_proxyUser, m_proxyPassword});
    }

    enum Route { Direct, HttpForward, HttpTunnel, Socks };

    QByteArray m_verb;
    QByteArray m_upload;
    QList<QHostAddress> m_addresses;
    QTcpSocket *m_socket = nullptr;
    Http2Connection *m_h2 = nullptr;
    QPointer<Http2Stream> m_h2Stream;
    bool m_h2Final = false; // the final response headers arrived
    QTimer m_timer;
    int m_timeoutMs = 0;
    int m_lookup = -1;
    int m_redirects = 0;
    Phase m_phase = StatusLine;
    QByteArray m_in;
    qint64 m_inPos = 0;
    qint64 m_remaining = 0;
    qint64 m_expected = -1;
    qint64 m_downloaded = 0;
    qint64 m_uploaded = 0;
    qint64 m_headerBytesLeft = 0;
    qint64 m_headerTotal = 0;
    bool m_receivedAny = false;
    int m_authAttempts = 0;
    bool m_triedUrl = false;
    bool m_triedCache = false;
    bool m_asked = false;
    QString m_authUser;
    QString m_authPassword;
    QString m_authRealm;
    NetworkError m_lastConnectError = ConnectionRefusedError;
    QString m_lastConnectText = QString("Could not connect");
    QNetworkRequest::RedirectPolicy m_policy = QNetworkRequest::NoLessSafeRedirectPolicy;
    bool m_autoDelete = false;
    NetworkError m_startError = NoError;
    QString m_startErrorText;
    // Cache
    QPointer<QAbstractNetworkCache> m_cache;
    QIODevice *m_cacheDevice = nullptr; // owned by the cache
    bool m_revalidating = false;
    QNetworkCacheMetaData m_staleMeta;
    QList<QByteArray> m_addedConditionals;
    // Proxy
    Route m_route = Direct;
    QNetworkProxy m_proxy{QNetworkProxy::NoProxy};
    QString m_proxyUser;
    QString m_proxyPassword;
    bool m_proxyTriedCache = false;
    bool m_proxyWorked = false;
    int m_proxyAuthAttempts = 0;
    bool m_tunnelling = false;
    int m_tunnelStep = 0;
    QByteArray m_tunnelIn;
#ifndef QT_NO_SSL
    bool m_ignoreAll = false;
    QList<QSslError> m_ignoreList;
#endif
};

} // namespace QtPrivate

/*!
    \class QNetworkRequest
    \brief The QNetworkRequest class describes a network request: a URL plus
    headers and transfer settings.

    \differences
    The attributes that change how a request is sent are those of HTTP/2, of the cache, of cookies, the redirect
    policy and AutoDeleteReplyOnFinishAttribute; the others are stored and returned only. There is no priority
    setting and no
    \c UserVerifiedRedirectPolicy. HTTP/2 over plain \c http is used only with \c Http2DirectAttribute: the
    \c{Upgrade: h2c} of \c Http2CleartextAllowedAttribute is not sent.
    \enddifferences

    \sa QNetworkAccessManager, QNetworkReply
*/

/*!
    \enum QNetworkRequest::KnownHeaders

    Common HTTP headers.

    \value ContentTypeHeader \c Content-Type
    \value ContentLengthHeader \c Content-Length
    \value LocationHeader \c Location
    \value LastModifiedHeader \c Last-Modified
    \value CookieHeader \c Cookie
    \value SetCookieHeader \c Set-Cookie
    \value ContentDispositionHeader \c Content-Disposition
    \value UserAgentHeader \c User-Agent
    \value ServerHeader \c Server
    \value IfModifiedSinceHeader \c If-Modified-Since
    \value ETagHeader \c ETag
    \value IfMatchHeader \c If-Match
    \value IfNoneMatchHeader \c If-None-Match
*/

/*!
    \enum QNetworkRequest::TransferTimeoutConstant
    \since 6.7

    The default transfer timeout as an \c int number of milliseconds.

    \value DefaultTransferTimeoutConstant 30000 milliseconds, the timeout that setTransferTimeout()
    sets when it is called without an argument.

    \sa DefaultTransferTimeout
*/

/*!
    \variable QNetworkRequest::DefaultTransferTimeout
    \since 6.7

    The default transfer timeout, 30 seconds, as a \c std::chrono::milliseconds.

    \sa setTransferTimeout()
*/

/*!
    \enum QNetworkRequest::CacheLoadControl

    The values of \c CacheLoadControlAttribute: whether a \c GET request may be answered from the cache of the
    manager (QNetworkAccessManager::setCache()).

    \value AlwaysNetwork Always from the network. The response is still stored.
    \value PreferNetwork From the cache if the stored response is fresh, else from the network, asking the server
    whether the stored response is still good when it has a validator (\c ETag or \c Last-Modified). The
    default.
    \value PreferCache From the cache if it has the response, else from the network.
    \value AlwaysCache Only from the cache.
*/

/*!
    \enum QNetworkRequest::LoadControl

    The values of \c CookieLoadControlAttribute, \c CookieSaveControlAttribute and
    \c AuthenticationReuseAttribute.

    \value Automatic What the manager does by default.
    \value Manual Only what the application sets.
*/

/*!
    \enum QNetworkRequest::RedirectPolicy

    Selects what happens when the server redirects a request.

    \value ManualRedirectPolicy Redirects are not followed; the 3xx reply is returned.
    \value NoLessSafeRedirectPolicy Redirects are followed, but not to a less secure scheme.
    \value SameOriginRedirectPolicy Only redirects to the same scheme, host and port are followed.
*/

/*!
    \fn QNetworkRequest::QNetworkRequest()

    Constructs a request with no URL.
*/

/*!
    Constructs a request for \a url.
*/
QNetworkRequest::QNetworkRequest(const QUrl &url) : m_url(url) {}

/*!
    Returns the URL.

    \sa setUrl()
*/
QUrl QNetworkRequest::url() const { return m_url; }

/*!
    Sets the URL to \a url.

    \sa url()
*/
void QNetworkRequest::setUrl(const QUrl &url) { m_url = url; }

/*!
    Returns the value of the known \a header, typed as in Qt: a QString for text such as the content type, a
    \c qint64 for the content length, a QUrl for the location, a QDateTime for dates and a QStringList for the entity
    tags of \c If-Match. It is an invalid QVariant if the header is unset or cannot be read as that type.

    \sa setHeader(), rawHeader()
*/
QVariant QNetworkRequest::header(KnownHeaders header) const {
    const QByteArray name = headerName(header);
    return hasRawHeader(name) ? headerValue(header, rawHeader(name)) : QVariant();
}

/*!
    Sets the known \a header to \a value, written as HTTP writes it: a QDateTime as an HTTP date, a QUrl encoded, a
    number as digits and anything else as text. An invalid \a value removes the header.

    \sa header()
*/
void QNetworkRequest::setHeader(KnownHeaders header, const QVariant &value) {
    setRawHeader(headerName(header), headerBytes(header, value));
}

/*!
    Returns \c true if the header \a headerName is set. Names are not case
    sensitive.

    \sa rawHeader()
*/
bool QNetworkRequest::hasRawHeader(const QByteArray &headerName) const {
    for (const auto &h : m_headers)
        if (sameName(h.first, headerName))
            return true;
    return false;
}

/*!
    Returns the names of the headers that are set.
*/
QList<QByteArray> QNetworkRequest::rawHeaderList() const {
    QList<QByteArray> r;
    for (const auto &h : m_headers)
        r.append(h.first);
    return r;
}

/*!
    Returns the value of the header \a headerName, or an empty array if it is
    unset.

    \sa setRawHeader()
*/
QByteArray QNetworkRequest::rawHeader(const QByteArray &headerName) const {
    for (const auto &h : m_headers)
        if (sameName(h.first, headerName))
            return h.second;
    return QByteArray();
}

/*!
    Sets the header \a headerName to \a headerValue, replacing any previous
    value. An empty value removes the header. A name or value containing line
    breaks makes the request fail with ProtocolInvalidOperationError, as it
    could otherwise inject extra headers.

    \sa rawHeader()
*/
void QNetworkRequest::setRawHeader(const QByteArray &headerName, const QByteArray &headerValue) {
    for (qsizetype i = 0; i < m_headers.size(); ++i) {
        if (sameName(m_headers.at(i).first, headerName)) {
            m_headers.removeAt(i);
            break;
        }
    }
    if (!headerValue.isEmpty())
        m_headers.append({headerName, headerValue});
}

/*!
    \enum QNetworkRequest::Attribute

    Keys for the values attached to a request with setAttribute() or reported
    on a reply with QNetworkReply::attribute(). Only the first group is
    produced by a reply; of the rest, those described as stored only have no effect.

    \value HttpStatusCodeAttribute The HTTP status code, as an \c int. Reply only.
    \value HttpReasonPhraseAttribute The HTTP reason phrase, as a QByteArray. Reply only.
    \value RedirectionTargetAttribute The \c Location of a redirect that was not followed, as a QUrl, possibly relative. Reply only.
    \value ConnectionEncryptedAttribute \c true if the reply came over TLS. Reply only.
    \value SourceIsFromCacheAttribute \c true if the reply came from the cache of the manager. Reply only.
    \value HttpPipeliningWasUsedAttribute Always \c false. Reply only.
    \value Http2WasUsedAttribute \c true if the reply came over HTTP/2. Reply only.
    \value CacheLoadControlAttribute A CacheLoadControl, as an \c int: whether the reply may come from the cache.
    PreferNetwork if unset.
    \value CacheSaveControlAttribute If \c false, the response is not stored in the cache. \c true if unset.
    \value DoNotBufferUploadDataAttribute Stored only.
    \value HttpPipeliningAllowedAttribute Stored only.
    \value CustomVerbAttribute Stored only.
    \value CookieLoadControlAttribute A LoadControl, as an \c int: with Manual, the cookies of the cookie jar are
    not sent. Automatic if unset.
    \value AuthenticationReuseAttribute Stored only.
    \value CookieSaveControlAttribute A LoadControl, as an \c int: with Manual, the cookies of the response are
    not stored in the cookie jar. Automatic if unset.
    \value MaximumDownloadBufferSizeAttribute Stored only.
    \value DownloadBufferAttribute Stored only.
    \value SynchronousRequestAttribute Stored only.
    \value BackgroundRequestAttribute Stored only.
    \value EmitAllUploadProgressSignalsAttribute Stored only.
    \value Http2AllowedAttribute Whether an \c https request offers HTTP/2 in the TLS handshake (ALPN); the
    server chooses it or HTTP/1.1. \c true unless set to \c false.
    \value OriginalContentLengthAttribute Stored only.
    \value RedirectPolicyAttribute A RedirectPolicy, as an \c int, that overrides setRedirectPolicy() and the
    manager's policy.
    \value Http2DirectAttribute If \c true, the request is sent with HTTP/2 without asking the server first:
    over \c http with the connection preface of HTTP/2 (prior knowledge), and over \c https with only HTTP/2
    offered in the TLS handshake.
    \value ResourceTypeAttribute Stored only.
    \value AutoDeleteReplyOnFinishAttribute If \c true, the reply deletes itself with deleteLater() once it has
    emitted finished(); if unset, QNetworkAccessManager::autoDeleteReplies() decides.
    \value ConnectionCacheExpiryTimeoutSecondsAttribute Stored only.
    \value Http2CleartextAllowedAttribute Stored only; use \c Http2DirectAttribute for HTTP/2 over \c http.
    \value UseCredentialsAttribute Stored only.
    \value User The first code reserved for applications.
    \value UserMax The last code reserved for applications.
*/

/*!
    Returns the value stored for \a code, or \a defaultValue if none is set.

    \sa setAttribute()
*/
QVariant QNetworkRequest::attribute(Attribute code, const QVariant &defaultValue) const {
    for (const auto &a : m_attributes)
        if (a.first == static_cast<int>(code))
            return a.second;
    return defaultValue;
}

/*!
    Stores \a value for \a code, replacing any previous value. An invalid
    QVariant removes the attribute.

    \sa attribute()
*/
void QNetworkRequest::setAttribute(Attribute code, const QVariant &value) {
    for (qsizetype i = 0; i < m_attributes.size(); ++i) {
        if (m_attributes.at(i).first == static_cast<int>(code)) {
            m_attributes.removeAt(i);
            break;
        }
    }
    if (value.isValid())
        m_attributes.append({static_cast<int>(code), value});
}

/*!
    Returns the redirect policy. The default is NoLessSafeRedirectPolicy. Unless setRedirectPolicy() or the
    RedirectPolicyAttribute was set, the request follows QNetworkAccessManager::redirectPolicy() instead.

    \sa setRedirectPolicy()
*/
QNetworkRequest::RedirectPolicy QNetworkRequest::redirectPolicy() const { return m_policy; }

/*!
    Sets the redirect policy to \a policy.

    \sa redirectPolicy()
*/
void QNetworkRequest::setRedirectPolicy(RedirectPolicy policy) {
    m_policy = policy;
    m_policySet = true;
}

/*!
    Returns the most redirects that are followed. The default is \c 50.

    \sa setMaximumRedirectsAllowed()
*/
int QNetworkRequest::maximumRedirectsAllowed() const { return m_maxRedirects; }

/*!
    Sets the most redirects that are followed to \a maximumRedirectsAllowed.

    \sa maximumRedirectsAllowed()
*/
void QNetworkRequest::setMaximumRedirectsAllowed(int maximumRedirectsAllowed) {
    m_maxRedirects = maximumRedirectsAllowed;
}

/*!
    Returns the inactivity timeout in milliseconds; \c 0 uses the manager's.

    \sa setTransferTimeout()
*/
int QNetworkRequest::transferTimeout() const { return m_timeout; }

/*!
    Fails the request with TimeoutError if no data moves for \a timeout
    milliseconds.

    \sa transferTimeout()
*/
void QNetworkRequest::setTransferTimeout(int timeout) { m_timeout = timeout; }

namespace {
// A duration as the int number of milliseconds that the timeouts are stored in, saturated.
int timeoutMilliseconds(std::chrono::milliseconds duration) {
    const auto count = duration.count();
    if (count > std::numeric_limits<int>::max())
        return std::numeric_limits<int>::max();
    if (count < std::numeric_limits<int>::min())
        return std::numeric_limits<int>::min();
    return static_cast<int>(count);
}
} // namespace

/*!
    \since 6.7
    Returns the inactivity timeout as a duration; zero uses the manager's.

    \sa setTransferTimeout(), transferTimeout()
*/
std::chrono::milliseconds QNetworkRequest::transferTimeoutAsDuration() const {
    return std::chrono::milliseconds(m_timeout);
}

/*!
    \since 6.7
    \overload
    Fails the request with TimeoutError if no data moves for \a duration. Zero uses the manager's
    timeout. Without an argument, the timeout is DefaultTransferTimeout (30 seconds).

    \code
    QNetworkRequest request(url);
    request.setTransferTimeout(std::chrono::seconds(10));
    \endcode

    \sa transferTimeoutAsDuration()
*/
void QNetworkRequest::setTransferTimeout(std::chrono::milliseconds duration) {
    m_timeout = timeoutMilliseconds(duration);
}

#ifndef QT_NO_SSL
/*!
    Returns the TLS settings for this request.

    \sa setSslConfiguration()
*/
QSslConfiguration QNetworkRequest::sslConfiguration() const { return m_sslConfiguration; }

/*!
    Sets the TLS settings for this request to \a configuration, for example to
    trust a private CA.

    \sa sslConfiguration()
*/
void QNetworkRequest::setSslConfiguration(const QSslConfiguration &configuration) {
    m_sslConfiguration = configuration;
}
#endif

/*!
    \since 6.5

    Returns the HTTP/1 parameters of the request.

    \sa setHttp1Configuration(), QHttp1Configuration
*/
QHttp1Configuration QNetworkRequest::http1Configuration() const { return m_http1Configuration; }

/*!
    \since 6.5

    Sets the HTTP/1 parameters of the request to \a configuration.

    \sa http1Configuration()
*/
void QNetworkRequest::setHttp1Configuration(const QHttp1Configuration &configuration) {
    m_http1Configuration = configuration;
}

/*!
    \since 6.5

    Returns the HTTP/2 parameters used if the request is sent with HTTP/2.

    \sa setHttp2Configuration(), QHttp2Configuration
*/
QHttp2Configuration QNetworkRequest::http2Configuration() const { return m_http2Configuration; }

/*!
    \since 6.5

    Sets the HTTP/2 parameters used if the request is sent with HTTP/2 to \a configuration.

    \sa http2Configuration()
*/
void QNetworkRequest::setHttp2Configuration(const QHttp2Configuration &configuration) {
    m_http2Configuration = configuration;
}

/*!
    \class QNetworkReply
    \brief The QNetworkReply class holds the response to a QNetworkAccessManager
    request.

    A reply is a sequential QIODevice. Data becomes readable as it arrives, and
    finished() is emitted once at the end, on success or failure. An HTTP error
    status such as 404 sets error(), and its body stays readable.

    \differences
    Only the attributes listed under QNetworkRequest::Attribute as reply
    attributes are produced; the others read back what the request stored.
    header() returns
    QByteArray. Unlike Qt, the whole response stays buffered until read, with
    no read buffer limit. There are no proxy errors, as proxies do not exist
    yet.
    \enddifferences

    \sa QNetworkAccessManager, QNetworkRequest
*/

/*!
    \enum QNetworkReply::NetworkError

    Describes how a reply failed.

    \value NoError The request succeeded.
    \value ConnectionRefusedError The server refused the connection.
    \value RemoteHostClosedError The server closed the connection before the reply was complete.
    \value HostNotFoundError The host name could not be resolved.
    \value TimeoutError The transfer timed out.
    \value OperationCanceledError abort() was called.
    \value SslHandshakeFailedError The TLS handshake failed, or the server could not be verified.
    \value TemporaryNetworkFailureError Not used.
    \value NetworkSessionFailedError Not used.
    \value BackgroundRequestNotAllowedError Not used.
    \value TooManyRedirectsError The redirect limit was reached.
    \value InsecureRedirectError The redirect policy refused a redirect.
    \value UnknownNetworkError Another network error occurred.
    \value ProxyConnectionRefusedError The proxy refused the connection.
    \value ProxyConnectionClosedError The proxy closed the connection before the tunnel or the reply was complete.
    \value ProxyNotFoundError The host name of the proxy could not be resolved, or no proxy that can carry the
           request was given.
    \value ProxyTimeoutError The proxy did not answer in time.
    \value ProxyAuthenticationRequiredError The proxy asked for credentials that were not given or not accepted.
    \value UnknownProxyError The proxy refused the connection to the server, or answered with something
           unexpected.
    \value ContentAccessDenied The server replied 403.
    \value ContentOperationNotPermittedError The server replied 405.
    \value ContentNotFoundError The server replied 404.
    \value AuthenticationRequiredError The server replied 401.
    \value ContentReSendError Not used.
    \value ContentConflictError The server replied 409.
    \value ContentGoneError The server replied 410.
    \value UnknownContentError The server replied with another 4xx status.
    \value ProtocolUnknownError The URL's scheme is not supported, or the URL is invalid.
    \value ProtocolInvalidOperationError The request itself is malformed.
    \value ProtocolFailure The server sent an invalid response.
    \value InternalServerError The server replied 500.
    \value OperationNotImplementedError The server replied 501.
    \value ServiceUnavailableError The server replied 503.
    \value UnknownServerError The server replied with another 5xx status.
*/

/*!
    Constructs a reply with the given \a parent.
*/
QNetworkReply::QNetworkReply(QObject *parent) : QIODevice(parent) {}

/*!
    Destroys the reply, abandoning the transfer if it is still running.
*/
QNetworkReply::~QNetworkReply() = default;

/*!
    Returns the URL of the content that was fetched, which differs from the
    request's URL after a redirect.

    \sa request()
*/
QUrl QNetworkReply::url() const { return m_url; }

/*!
    Returns the request this reply answers.
*/
QNetworkRequest QNetworkReply::request() const { return m_request; }

/*!
    Returns the manager that created the reply.
*/
QNetworkAccessManager *QNetworkReply::manager() const { return m_manager; }

/*!
    Returns the error, or NoError if there has been none.

    \sa errorOccurred()
*/
QNetworkReply::NetworkError QNetworkReply::error() const { return m_error; }

/*!
    Returns \c true once the reply has finished.

    \sa finished(), isRunning()
*/
bool QNetworkReply::isFinished() const { return m_finished; }

/*!
    Returns \c true while the request is in progress.

    \sa isFinished()
*/
bool QNetworkReply::isRunning() const { return !m_finished; }

/*!
    Returns the HTTP status code, or \c 0 if none has been received.

    \sa httpReasonPhrase()
*/
int QNetworkReply::httpStatusCode() const { return m_status; }

/*!
    Returns the HTTP reason phrase.

    \sa httpStatusCode()
*/
QByteArray QNetworkReply::httpReasonPhrase() const { return m_reason; }

/*!
    Returns the attribute for \a code, or an invalid QVariant if it has none.
    Status, reason, redirect target and encryption are taken from the
    response; any other code returns what the request stored with
    QNetworkRequest::setAttribute(), which is how applications tag a request
    and find the tag again in the reply.

    \sa httpStatusCode(), request()
*/
QVariant QNetworkReply::attribute(QNetworkRequest::Attribute code) const {
    const bool answered = m_status > 0;
    switch (code) {
    case QNetworkRequest::HttpStatusCodeAttribute:
        return answered ? QVariant(m_status) : QVariant();
    case QNetworkRequest::HttpReasonPhraseAttribute:
        return answered ? QVariant(m_reason) : QVariant();
    case QNetworkRequest::RedirectionTargetAttribute: {
        const QByteArray location = rawHeader("Location");
        const bool redirect = m_status == 301 || m_status == 302 || m_status == 303 || m_status == 305 ||
                              m_status == 307 || m_status == 308;
        return redirect && !location.isEmpty() ? QVariant::fromValue(QUrl(QString::fromUtf8(location))) : QVariant();
    }
    case QNetworkRequest::ConnectionEncryptedAttribute:
        return answered ? QVariant(m_url.scheme().compare(QString("https"), Qt::CaseInsensitive) == 0) : QVariant();
    case QNetworkRequest::SourceIsFromCacheAttribute:
        return answered ? QVariant(m_fromCache) : QVariant();
    case QNetworkRequest::HttpPipeliningWasUsedAttribute:
        return answered ? QVariant(false) : QVariant();
    case QNetworkRequest::Http2WasUsedAttribute:
        return answered ? QVariant(m_http2) : QVariant();
    default:
        return m_request.attribute(code);
    }
}

/*!
    Returns the value of the known \a header, typed as QNetworkRequest::header() types it, or an invalid QVariant if
    the response does not have it.

    \sa rawHeader()
*/
QVariant QNetworkReply::header(QNetworkRequest::KnownHeaders header) const {
    const QByteArray name = headerName(header);
    return hasRawHeader(name) ? headerValue(header, rawHeader(name)) : QVariant();
}

/*!
    Returns \c true if the response has the header \a headerName. Names are not
    case sensitive.
*/
bool QNetworkReply::hasRawHeader(const QByteArray &headerName) const {
    for (const auto &h : m_headers)
        if (sameName(h.first, headerName))
            return true;
    return false;
}

/*!
    Returns the names of the response headers.
*/
QList<QByteArray> QNetworkReply::rawHeaderList() const {
    QList<QByteArray> r;
    for (const auto &h : m_headers)
        r.append(h.first);
    return r;
}

/*!
    Returns the value of the header \a headerName. Repeated headers are joined
    with \c{", "}, or with a newline for \c Set-Cookie.
*/
QByteArray QNetworkReply::rawHeader(const QByteArray &headerName) const {
    QByteArray r;
    bool found = false;
    const QByteArray separator = sameName(headerName, "Set-Cookie") ? QByteArray("\n") : QByteArray(", ");
    for (const auto &h : m_headers) {
        if (!sameName(h.first, headerName))
            continue;
        if (found)
            r += separator;
        r += h.second;
        found = true;
    }
    return r;
}

/*!
    Returns the response headers in the order they were received.
*/
QList<std::pair<QByteArray, QByteArray>> QNetworkReply::rawHeaderPairs() const { return m_headers; }

/*!
    \reimp
*/
bool QNetworkReply::isSequential() const { return true; }

/*!
    \reimp
*/
qint64 QNetworkReply::bytesAvailable() const { return QIODevice::bytesAvailable() + (m_body.size() - m_bodyPos); }

/*!
    \reimp
*/
bool QNetworkReply::canReadLine() const { return QIODevice::canReadLine() || m_body.indexOf('\n', m_bodyPos) != -1; }

/*!
    \reimp
*/
bool QNetworkReply::atEnd() const { return m_finished && bytesAvailable() == 0; }

/*!
    \reimp
*/
void QNetworkReply::close() {
    if (!m_finished)
        abort();
    QIODevice::close();
}

#ifndef QT_NO_SSL
/*!
    Returns the TLS details of the connection, once the handshake has finished.
*/
QSslConfiguration QNetworkReply::sslConfiguration() const { return m_sslConfiguration; }

/*!
    Continues despite the \a errors listed, and no others. Call this before the
    handshake or from a slot connected to sslErrors(). It does not carry over to
    a redirect that leaves the origin.
*/
void QNetworkReply::ignoreSslErrors(const QList<QSslError> &errors) { Q_UNUSED(errors) }

/*!
    \overload

    Continues despite every verification problem. Call this from a slot
    connected to sslErrors(). It removes the protection TLS gives against
    impersonation, and does not carry over to a redirect that leaves the origin.
*/
void QNetworkReply::ignoreSslErrors() {}
#endif

/*!
    \fn void QNetworkReply::abort()

    Stops the transfer. The reply finishes with OperationCanceledError.
*/

/*!
    \reimp
*/
qint64 QNetworkReply::readData(char *data, qint64 maxSize) {
    const qint64 n = qMin(maxSize, m_body.size() - m_bodyPos);
    if (n > 0) {
        std::memcpy(data, m_body.constData() + m_bodyPos, static_cast<std::size_t>(n));
        m_bodyPos += n;
        if (m_bodyPos == m_body.size()) {
            m_body.clear();
            m_bodyPos = 0;
        }
        return n;
    }
    return m_finished ? -1 : 0;
}

/*!
    \reimp
*/
qint64 QNetworkReply::writeData(const char *data, qint64 maxSize) {
    Q_UNUSED(data)
    Q_UNUSED(maxSize)
    return -1;
}

/*!
    \class QNetworkAccessManager
    \brief The QNetworkAccessManager class sends HTTP requests and returns the
    replies.

    One manager is enough for a whole application. Each request returns a
    QNetworkReply straight away, and the transfer happens on the event loop:

    \code
    QNetworkAccessManager manager;
    QNetworkReply *reply = manager.get(QNetworkRequest(QUrl("http://example.com/")));
    QObject::connect(reply, &QNetworkReply::finished, [reply] {
        if (reply->error() == QNetworkReply::NoError)
            qDebug() << reply->readAll();
        reply->deleteLater();
    });
    \endcode

    You own the reply: delete it with deleteLater() when finished() is emitted.

    Redirects are followed by default, and credentials are not sent to a
    different origin. A response cut short reports RemoteHostClosedError rather
    than appearing to succeed.

    A server that asks for credentials (HTTP 401) is answered with Digest or
    Basic authentication: with the credentials in the URL, with those that
    worked before for the server and realm, or with those that a slot of
    authenticationRequired() gives.

    Cookies that responses set are kept in the cookieJar() and sent back with later requests. With a cache()
    installed, the responses to \c GET requests are stored and reused while they are fresh, and revalidated with the
    server when they are not. Requests go through the proxy that proxy(), proxyFactory() or the application proxy
    chooses: an HTTP proxy, which forwards \c http requests and tunnels \c https ones with \c CONNECT, or a
    SOCKS 5 proxy.

    \differences
    HTTP/1.1 and HTTP/2, over \c http: and \c https: (https needs a build with
    OpenSSL, or with Mbed TLS on Zephyr); \c ftp: and \c file: URLs fail with ProtocolUnknownError. Each
    request uses its own
    connection, with no keep-alive pooling, so clearConnectionCache() has nothing to clear. There is no
    compressed-transfer support and no NTLM or Negotiate
    authentication; strict transport security (HSTS) policies are kept in memory only, as there is no
    enableStrictTransportSecurityStore(). Digest is MD5 only, and proxies get Basic authentication only. A SOCKS 5 proxy is always given
    the host name, as if it had QNetworkProxy::HostNameLookupCapability. Credentials in the URL are sent as
    HTTP Basic with the first request. A QIODevice or QHttpMultiPart body is read in
    full before the request starts, so uploads are not streamed.
    \enddifferences

    \sa QNetworkRequest, QNetworkReply, QUrl
*/

/*!
    \enum QNetworkAccessManager::Operation

    Identifies a kind of request.

    \value HeadOperation A \c HEAD request.
    \value GetOperation A \c GET request.
    \value PutOperation A \c PUT request.
    \value PostOperation A \c POST request.
    \value DeleteOperation A \c DELETE request.
    \value CustomOperation A request with a custom verb.
    \value UnknownOperation Not a valid operation.
*/

/*!
    Constructs a manager with the given \a parent.
*/
QNetworkAccessManager::QNetworkAccessManager(QObject *parent) : QObject(parent) {}

/*!
    Destroys the manager. Replies that are its children are destroyed too.
*/
QNetworkAccessManager::~QNetworkAccessManager() = default;

QNetworkReply *QNetworkAccessManager::start(const QNetworkRequest &request, const QByteArray &verb,
                                            const QByteArray &body) {
    return new QtPrivate::HttpReply(this, request, verb, body, m_timeout);
}

QNetworkReply *QNetworkAccessManager::startMultiPart(const QNetworkRequest &request, const QByteArray &verb,
                                                     QHttpMultiPart *multiPart) {
    QNetworkRequest copy = request;
    bool ok = true;
    QByteArray body;
    if (multiPart) {
        body = multiPart->serialize(&ok);
        if (!copy.hasRawHeader("Content-Type"))
            copy.setRawHeader("Content-Type", multiPart->contentTypeHeader());
        if (!copy.hasRawHeader("MIME-Version"))
            copy.setRawHeader("MIME-Version", "1.0");
    }
    auto *reply = new QtPrivate::HttpReply(this, copy, verb, body, m_timeout);
    if (!ok)
        reply->failOnStart(QNetworkReply::ProtocolInvalidOperationError, QString("Invalid multipart message"));
    return reply;
}

QList<QNetworkProxy> QNetworkAccessManager::proxiesFor(const QUrl &url) const {
    if (m_proxy.type() != QNetworkProxy::DefaultProxy)
        return {m_proxy};
    const QNetworkProxyQuery query(url);
    QList<QNetworkProxy> proxies =
        m_proxyFactory ? m_proxyFactory->queryProxy(query) : QNetworkProxyFactory::proxyForQuery(query);
    if (proxies.isEmpty())
        proxies.append(QNetworkProxy(QNetworkProxy::NoProxy));
    return proxies;
}

/*!
    Sends a \c HEAD request for \a request and returns the reply.
*/
QNetworkReply *QNetworkAccessManager::head(const QNetworkRequest &request) {
    return start(request, "HEAD", QByteArray());
}

/*!
    Sends a \c GET request for \a request and returns the reply.
*/
QNetworkReply *QNetworkAccessManager::get(const QNetworkRequest &request) {
    return start(request, "GET", QByteArray());
}

/*!
    Sends a \c POST request for \a request with the body \a data and returns the
    reply.
*/
QNetworkReply *QNetworkAccessManager::post(const QNetworkRequest &request, const QByteArray &data) {
    return start(request, "POST", data);
}

/*!
    \overload

    Sends a \c POST request for \a request, reading the body from \a data at
    once.
*/
QNetworkReply *QNetworkAccessManager::post(const QNetworkRequest &request, QIODevice *data) {
    return start(request, "POST", data ? data->readAll() : QByteArray());
}

/*!
    Sends a \c PUT request for \a request with the body \a data and returns the
    reply.
*/
QNetworkReply *QNetworkAccessManager::put(const QNetworkRequest &request, const QByteArray &data) {
    return start(request, "PUT", data);
}

/*!
    \overload

    Sends a \c PUT request for \a request, reading the body from \a data at once.
*/
QNetworkReply *QNetworkAccessManager::put(const QNetworkRequest &request, QIODevice *data) {
    return start(request, "PUT", data ? data->readAll() : QByteArray());
}

/*!
    Sends a \c DELETE request for \a request and returns the reply.
*/
QNetworkReply *QNetworkAccessManager::deleteResource(const QNetworkRequest &request) {
    return start(request, "DELETE", QByteArray());
}

/*!
    Sends \a request with the method \a verb and the body \a data, and returns
    the reply.
*/
QNetworkReply *QNetworkAccessManager::sendCustomRequest(const QNetworkRequest &request, const QByteArray &verb,
                                                        const QByteArray &data) {
    return start(request, verb, data);
}

/*!
    \overload
    Sends \a request with the method \a verb and the body read from \a data, and returns the reply. The device is
    read in full before the request is sent.
*/
QNetworkReply *QNetworkAccessManager::sendCustomRequest(const QNetworkRequest &request, const QByteArray &verb,
                                                        QIODevice *data) {
    return start(request, verb, data ? data->readAll() : QByteArray());
}

/*!
    \overload
    Sends \a request with the method \a verb and \a multiPart as its body, and returns the reply.

    \sa post()
*/
QNetworkReply *QNetworkAccessManager::sendCustomRequest(const QNetworkRequest &request, const QByteArray &verb,
                                                        QHttpMultiPart *multiPart) {
    return startMultiPart(request, verb, multiPart);
}

/*!
    \overload
    Sends a \c POST request for \a request with the MIME multipart message \a multiPart as its body, and returns the
    reply. The \c Content-Type of the request is set to the type and boundary of \a multiPart, and \c MIME-Version
    to \c{1.0}, unless the request sets them. The message is read when the request is made; keep it alive at least
    until then, for example by making the reply its parent.

    \sa QHttpMultiPart
*/
QNetworkReply *QNetworkAccessManager::post(const QNetworkRequest &request, QHttpMultiPart *multiPart) {
    return startMultiPart(request, "POST", multiPart);
}

/*!
    \overload
    Sends a \c PUT request for \a request with the MIME multipart message \a multiPart as its body, and returns the
    reply.

    \sa post()
*/
QNetworkReply *QNetworkAccessManager::put(const QNetworkRequest &request, QHttpMultiPart *multiPart) {
    return startMultiPart(request, "PUT", multiPart);
}

/*!
    Returns the proxy that requests use. A DefaultProxy, the default, means that proxyFactory() or the application
    proxy chooses.

    \sa setProxy()
*/
QNetworkProxy QNetworkAccessManager::proxy() const { return m_proxy; }

/*!
    Makes every request go through \a proxy, and deletes the proxy factory. Set a QNetworkProxy::NoProxy to connect
    directly whatever the application proxy is.

    \sa proxy(), setProxyFactory()
*/
void QNetworkAccessManager::setProxy(const QNetworkProxy &proxy) {
    m_proxyFactory.reset();
    m_proxy = proxy;
}

/*!
    Returns the proxy factory of the manager, or \c nullptr.

    \sa setProxyFactory()
*/
QNetworkProxyFactory *QNetworkAccessManager::proxyFactory() const { return m_proxyFactory.get(); }

/*!
    Makes \a factory choose the proxies of each request, taking ownership of it; the previous factory is deleted.
    The proxy is reset to a DefaultProxy.

    \sa setProxy(), QNetworkProxyFactory::setApplicationProxyFactory()
*/
void QNetworkAccessManager::setProxyFactory(QNetworkProxyFactory *factory) {
    if (m_proxyFactory.get() != factory)
        m_proxyFactory.reset(factory);
    m_proxy = QNetworkProxy();
}

/*!
    Returns the cache of the manager, or \c nullptr if it has none, which is the default.

    \sa setCache()
*/
QAbstractNetworkCache *QNetworkAccessManager::cache() const { return m_cache; }

/*!
    Sets the cache of the manager to \a cache, and makes the manager its parent. The previous cache is deleted if
    the manager is its parent. A null \a cache turns caching off.

    \sa cache(), QNetworkDiskCache
*/
void QNetworkAccessManager::setCache(QAbstractNetworkCache *cache) {
    if (m_cache == cache)
        return;
    if (m_cache && m_cache->parent() == this)
        delete m_cache.data();
    m_cache = cache;
    if (cache)
        cache->setParent(this);
}

/*!
    Returns the cookie jar of the manager. The manager makes an empty QNetworkCookieJar the first time if none was
    set.

    \sa setCookieJar()
*/
QNetworkCookieJar *QNetworkAccessManager::cookieJar() const {
    if (!m_cookieJar)
        m_cookieJar = new QNetworkCookieJar(const_cast<QNetworkAccessManager *>(this));
    return m_cookieJar;
}

/*!
    Sets the cookie jar of the manager to \a cookieJar, and makes the manager its parent. The previous jar is
    deleted if the manager is its parent. Share one jar between managers by giving it a parent of its own
    afterwards.

    \sa cookieJar()
*/
void QNetworkAccessManager::setCookieJar(QNetworkCookieJar *cookieJar) {
    if (m_cookieJar == cookieJar)
        return;
    if (m_cookieJar && m_cookieJar->parent() == this)
        delete m_cookieJar.data();
    m_cookieJar = cookieJar;
    if (cookieJar)
        cookieJar->setParent(this);
}

/*!
    Returns the URL schemes that the manager supports: \c http, and \c https in a build with TLS support.
*/
QStringList QNetworkAccessManager::supportedSchemes() const {
#ifndef QT_NO_SSL
    return {QStringLiteral("http"), QStringLiteral("https")};
#else
    return {QStringLiteral("http")};
#endif
}

/*!
    Forgets the credentials that worked for servers and proxies, so that the next request that needs them asks
    again.
*/
void QNetworkAccessManager::clearAccessCache() {
    m_credentials.clear();
    m_proxyCredentials.clear();
}

/*!
    Closes idle connections. Nt opens a connection per request and keeps none open, so there is nothing to close.
*/
void QNetworkAccessManager::clearConnectionCache() {}

/*!
    Returns the redirect policy of requests that do not set their own. The default is
    QNetworkRequest::NoLessSafeRedirectPolicy.

    \sa setRedirectPolicy()
*/
QNetworkRequest::RedirectPolicy QNetworkAccessManager::redirectPolicy() const { return m_redirectPolicy; }

/*!
    Sets the redirect policy of requests that set none with QNetworkRequest::setRedirectPolicy() or
    QNetworkRequest::RedirectPolicyAttribute to \a policy.
*/
void QNetworkAccessManager::setRedirectPolicy(QNetworkRequest::RedirectPolicy policy) { m_redirectPolicy = policy; }

/*!
    Returns \c true if replies delete themselves once finished, unless their request sets
    QNetworkRequest::AutoDeleteReplyOnFinishAttribute. The default is \c false.

    \sa setAutoDeleteReplies()
*/
bool QNetworkAccessManager::autoDeleteReplies() const { return m_autoDelete; }

/*!
    Sets whether replies call deleteLater() on themselves after emitting finished() to \a autoDelete.
*/
void QNetworkAccessManager::setAutoDeleteReplies(bool autoDelete) { m_autoDelete = autoDelete; }

/*!
    \since 5.9
    Sets whether the manager follows HTTP Strict Transport Security (RFC 6797) to \a enabled. When enabled, it
    stores the policies that \c https responses announce in their \c Strict-Transport-Security header, and
    sends requests to hosts with a policy (and to their subdomains, if the policy includes them) over \c https,
    port 80 becoming 443. This also applies to redirects. A header is ignored on a response whose certificate
    errors were ignored, and on hosts given as IP addresses. The default is \c false.

    \sa isStrictTransportSecurityEnabled(), addStrictTransportSecurityHosts()
*/
void QNetworkAccessManager::setStrictTransportSecurityEnabled(bool enabled) { m_hstsEnabled = enabled; }

/*!
    \since 5.9
    Returns \c true if HTTP Strict Transport Security is enabled. The default is \c false.

    \sa setStrictTransportSecurityEnabled()
*/
bool QNetworkAccessManager::isStrictTransportSecurityEnabled() const { return m_hstsEnabled; }

/*!
    \since 5.9
    Adds the policies in \a knownHosts, for instance ones saved from strictTransportSecurityHosts() earlier. A
    policy replaces the one stored for the same host; an expired policy removes it. Policies are only used while
    strict transport security is enabled.

    \sa strictTransportSecurityHosts(), setStrictTransportSecurityEnabled()
*/
void QNetworkAccessManager::addStrictTransportSecurityHosts(const QList<QHstsPolicy> &knownHosts) {
    for (const QHstsPolicy &policy : knownHosts) {
        const QString host = policy.host().toLower();
        if (host.isEmpty())
            continue;
        m_hsts.removeIf([&host](const QHstsPolicy &p) { return p.host().toLower() == host; });
        if (!policy.isExpired())
            m_hsts.append(policy);
    }
}

/*!
    \since 5.9
    Returns the policies the manager knows that have not expired.

    \sa addStrictTransportSecurityHosts()
*/
QList<QHstsPolicy> QNetworkAccessManager::strictTransportSecurityHosts() const {
    QList<QHstsPolicy> list;
    for (const QHstsPolicy &policy : m_hsts) {
        if (!policy.isExpired())
            list.append(policy);
    }
    return list;
}

// Returns url with the https scheme if strict transport security is on and a policy covers its host.
QUrl QNetworkAccessManager::upgradedForHsts(const QUrl &url) const {
    if (!m_hstsEnabled || url.scheme().compare(QString("http"), Qt::CaseInsensitive) != 0)
        return url;
    const QString host = url.host().toLower();
    if (host.isEmpty() || !QHostAddress(host).isNull())
        return url;
    for (const QHstsPolicy &policy : m_hsts) {
        if (policy.isExpired())
            continue;
        const QString known = policy.host().toLower();
        const bool covers = host == known || (policy.includesSubDomains() && host.endsWith(QChar('.') + known));
        if (covers) {
            QUrl upgraded = url;
            upgraded.setScheme(QString("https"));
            if (upgraded.port() == 80)
                upgraded.setPort(443);
            return upgraded;
        }
    }
    return url;
}

// Stores the policy of a Strict-Transport-Security header received from url (RFC 6797, section 6.1): directives
// separated by ';', names compared without case, values possibly quoted; max-age is required, and a header with
// a directive given twice or a bad max-age is ignored. max-age=0 removes the policy.
void QNetworkAccessManager::storeHstsHeader(const QUrl &url, const QByteArray &value) {
    const QString host = url.host().toLower();
    if (host.isEmpty() || !QHostAddress(host).isNull())
        return;
    qint64 maxAge = -1;
    bool subDomains = false;
    QList<QByteArray> seen;
    for (const QByteArray &part : value.split(';')) {
        const QByteArray directive = part.trimmed();
        if (directive.isEmpty())
            continue;
        const qsizetype eq = directive.indexOf('=');
        const QByteArray name = (eq < 0 ? directive : directive.left(eq)).trimmed().toLower();
        QByteArray arg = eq < 0 ? QByteArray() : directive.mid(eq + 1).trimmed();
        if (arg.size() >= 2 && arg.startsWith('"') && arg.endsWith('"'))
            arg = arg.mid(1, arg.size() - 2);
        if (seen.contains(name))
            return;
        seen.append(name);
        if (name == "max-age") {
            bool ok = false;
            maxAge = arg.toLongLong(&ok);
            if (!ok || maxAge < 0 || arg.isEmpty())
                return;
        } else if (name == "includesubdomains") {
            subDomains = true;
        }
    }
    if (maxAge < 0)
        return;
    QHstsPolicy policy(QDateTime::currentDateTimeUtc().addSecs(maxAge),
                       subDomains ? QHstsPolicy::IncludeSubDomains : QHstsPolicy::PolicyFlags(), host);
    if (maxAge == 0)
        policy.setExpiry(QDateTime());
    addStrictTransportSecurityHosts({policy});
}

/*!
    Returns the default inactivity timeout in milliseconds; \c 0 means none.

    \sa setTransferTimeout()
*/
int QNetworkAccessManager::transferTimeout() const { return m_timeout; }

/*!
    Sets the default inactivity timeout to \a timeout milliseconds, for requests
    that do not set their own.

    \sa transferTimeout()
*/
void QNetworkAccessManager::setTransferTimeout(int timeout) { m_timeout = timeout; }

/*!
    \since 6.7
    Returns the default inactivity timeout as a duration; zero means none.

    \sa setTransferTimeout(), transferTimeout()
*/
std::chrono::milliseconds QNetworkAccessManager::transferTimeoutAsDuration() const {
    return std::chrono::milliseconds(m_timeout);
}

/*!
    \since 6.7
    \overload
    Sets the default inactivity timeout to \a duration, for requests that do not set their own.
    Zero turns it off. Without an argument, the timeout is QNetworkRequest::DefaultTransferTimeout
    (30 seconds).

    \sa transferTimeoutAsDuration()
*/
void QNetworkAccessManager::setTransferTimeout(std::chrono::milliseconds duration) {
    m_timeout = timeoutMilliseconds(duration);
}

#include "moc_qnetworkaccessmanager.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qnetworkreply.cpp"         // NOLINT(bugprone-suspicious-include): generated by ntmoc
