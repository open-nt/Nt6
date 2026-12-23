// MIT License - see LICENSE
// Cookies, the HTTP cache, proxies, multipart uploads and DNS lookups of Nt Network.
#include <QtCore>
#include <QtNetwork>

#ifndef QT_NO_SSL
#include "test_certificates.h"
#endif

#include <cstdio>
#include <functional>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static bool waitFor(const std::function<bool()> &done, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!done()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}

// Runs `reply` to the end and returns its body.
static QByteArray fetch(QNetworkReply *reply, QNetworkReply::NetworkError *error = nullptr) {
    QByteArray body;
    QObject::connect(reply, &QIODevice::readyRead, [&body, reply] { body += reply->readAll(); });
    CHECK(waitFor([reply] { return reply->isFinished(); }, 8000));
    QCoreApplication::processEvents();
    body += reply->readAll();
    if (error)
        *error = reply->error();
    return body;
}

// Copies everything that arrives on one socket to the other, and closes both when either closes.
static void pipe(QTcpSocket *a, QTcpSocket *b) {
    QObject::connect(a, &QIODevice::readyRead, b, [a, b] { b->write(a->readAll()); });
    QObject::connect(b, &QIODevice::readyRead, a, [a, b] { a->write(b->readAll()); });
    QObject::connect(a, &QAbstractSocket::disconnected, b, [b] { b->disconnectFromHost(); });
    QObject::connect(b, &QAbstractSocket::disconnected, a, [a] { a->disconnectFromHost(); });
}

// The length of a whole HTTP request at the start of `buffer`, or -1 if it is incomplete.
static qsizetype requestLength(const QByteArray &buffer) {
    const qsizetype end = buffer.indexOf("\r\n\r\n");
    if (end < 0)
        return -1;
    const QByteArray head = buffer.left(end).toLower();
    qsizetype bodySize = 0;
    const qsizetype cl = head.indexOf("content-length:");
    if (cl >= 0)
        bodySize = head.mid(cl + 15).split('\r').first().trimmed().toLongLong();
    return buffer.size() >= end + 4 + bodySize ? end + 4 + bodySize : -1;
}

// An HTTP server that answers each request with what `handler` returns and closes the connection.
class HttpServer : public QObject {
public:
    explicit HttpServer(QTcpServer *server = nullptr) : m_server(server ? server : &m_own) {
        CHECK(m_server->listen(QHostAddress::LocalHost));
        QObject::connect(m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = m_server->nextPendingConnection())
                accept(s);
        });
    }
    quint16 port() const { return m_server->serverPort(); }
    QString url(const QString &path) const { return QString("http://127.0.0.1:") + QString::number(port()) + path; }

    QList<QByteArray> requests;
    std::function<QByteArray(const QByteArray &request)> handler;

private:
    void accept(QTcpSocket *s) {
        auto buffer = std::make_shared<QByteArray>();
        auto read = [this, s, buffer] {
            *buffer += s->readAll();
            const qsizetype length = requestLength(*buffer);
            if (length < 0)
                return;
            requests.append(buffer->left(length));
            buffer->clear();
            s->write(handler ? handler(requests.last())
                             : QByteArray("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n"));
            s->disconnectFromHost();
        };
        QObject::connect(s, &QIODevice::readyRead, this, read);
        if (s->bytesAvailable())
            read();
    }

    QTcpServer m_own;
    QTcpServer *m_server;
};

static QByteArray response(const QByteArray &status, const QByteArray &headers, const QByteArray &body) {
    return "HTTP/1.1 " + status + "\r\n" + headers + "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" +
           body;
}

static QByteArray pathOf(const QByteArray &request) { return request.split(' ').value(1); }

// ---- Cookies

static void testCookieParsing() {
    QList<QNetworkCookie> cookies = QNetworkCookie::parseCookies(
        "sid=abc; Path=/app; Domain=Example.com; Secure; HttpOnly; SameSite=Strict; Max-Age=60\n"
        "theme = dark ; expires=Wed, 21 Oct 2037 07:28:00 GMT\n"
        "novalue\n"
        "old=1; Expires=Wednesday, 21-Oct-15 07:28:00 GMT");
    CHECK(cookies.size() == 3);
    const QNetworkCookie sid = cookies.value(0);
    CHECK(sid.name() == "sid" && sid.value() == "abc" && sid.path() == "/app" && sid.domain() == ".example.com");
    CHECK(sid.isSecure() && sid.isHttpOnly() && sid.sameSitePolicy() == QNetworkCookie::SameSite::Strict);
    CHECK(!sid.isSessionCookie() && sid.expirationDate() > QDateTime::currentDateTimeUtc().addSecs(50));
    const QNetworkCookie theme = cookies.value(1);
    CHECK(theme.name() == "theme" && theme.value() == "dark" && !theme.isSecure());
    CHECK(theme.expirationDate() == QDateTime(QDate(2037, 10, 21), QTime(7, 28), Qt::UTC));
    CHECK(cookies.value(2).expirationDate() == QDateTime(QDate(2015, 10, 21), QTime(7, 28), Qt::UTC));

    // asctime() dates, and Max-Age wins over Expires whatever the order.
    QNetworkCookie c = QNetworkCookie::parseCookies("a=1; expires=Thu Jan  1 00:00:10 2037").value(0);
    CHECK(c.expirationDate() == QDateTime(QDate(2037, 1, 1), QTime(0, 0, 10), Qt::UTC));
    c = QNetworkCookie::parseCookies("a=1; Max-Age=0; Expires=Wed, 21 Oct 2037 07:28:00 GMT").value(0);
    CHECK(c.expirationDate() < QDateTime::currentDateTimeUtc());

    // The raw forms read back the same.
    const QByteArray full = sid.toRawForm();
    CHECK(full.startsWith("sid=abc; secure; HttpOnly; SameSite=Strict; expires="));
    CHECK(full.contains("; domain=.example.com; path=/app"));
    CHECK(QNetworkCookie::parseCookies(full).value(0).hasSameIdentifier(sid));
    CHECK(sid.toRawForm(QNetworkCookie::NameAndValueOnly) == "sid=abc");
    QNetworkCookie copy = sid;
    CHECK(copy == sid);
    copy.setValue("other");
    CHECK(copy != sid && copy.hasSameIdentifier(sid));

    // normalize() fills in the host and the directory of the path.
    QNetworkCookie bare("k", "v");
    bare.normalize(QUrl("http://Shop.Example.com/a/b/page.html"));
    CHECK(bare.domain() == "shop.example.com" && bare.path() == "/a/b");
    QNetworkCookie dotless("k", "v");
    dotless.setDomain("example.com");
    dotless.normalize(QUrl("http://example.com"));
    CHECK(dotless.domain() == ".example.com" && dotless.path() == "/");

    // Typed headers.
    QNetworkRequest request;
    request.setHeader(QNetworkRequest::CookieHeader,
                      QVariant::fromValue(QList<QNetworkCookie>{QNetworkCookie("a", "1"), QNetworkCookie("b", "2")}));
    CHECK(request.rawHeader("Cookie") == "a=1; b=2");
    const auto typed = request.header(QNetworkRequest::CookieHeader).value<QList<QNetworkCookie>>();
    CHECK(typed.size() == 2 && typed.value(1).name() == "b" && typed.value(1).value() == "2");
}

class TestJar : public QNetworkCookieJar {
public:
    QList<QNetworkCookie> all() const { return allCookies(); }
    void setAll(const QList<QNetworkCookie> &list) { setAllCookies(list); }
};

static void testCookieJar() {
    TestJar jar;
    const QUrl shop("http://shop.example.com/cart/view");
    QList<QNetworkCookie> set = QNetworkCookie::parseCookies("host=1\n"
                                                             "domain=2; Domain=example.com; Path=/\n"
                                                             "foreign=3; Domain=other.com\n"
                                                             "tld=4; Domain=com\n"
                                                             "secure=5; Secure\n"
                                                             "deep=6; Path=/cart/view/more");
    CHECK(jar.setCookiesFromUrl(set, shop));
    QStringList names;
    for (const QNetworkCookie &c : jar.all())
        names.append(QString::fromLatin1(c.name()));
    names.sort();
    CHECK(names == (QStringList{"deep", "domain", "host"})); // no foreign, no TLD, no secure over http

    // Host-only cookies stay on their host; domain cookies reach subdomains.
    CHECK(jar.cookiesForUrl(QUrl("http://shop.example.com/cart/x")).size() == 2);
    CHECK(jar.cookiesForUrl(QUrl("http://www.example.com/")).size() == 1);
    CHECK(jar.cookiesForUrl(QUrl("http://example.com/")).size() == 1);
    CHECK(jar.cookiesForUrl(QUrl("http://notexample.com/")).isEmpty());
    // Paths match on segment boundaries, longest first.
    const QList<QNetworkCookie> deep = jar.cookiesForUrl(QUrl("http://shop.example.com/cart/view/more/x"));
    CHECK(deep.size() == 3 && deep.first().name() == "deep");
    CHECK(jar.cookiesForUrl(QUrl("http://shop.example.com/cartoon")).size() == 1);

    // A secure cookie comes over https and goes only there.
    CHECK(jar.setCookiesFromUrl(QNetworkCookie::parseCookies("s=1; Secure"), QUrl("https://bank.example.com/")));
    const auto namesFor = [&jar](const char *url) {
        QByteArrayList list;
        for (const QNetworkCookie &c : jar.cookiesForUrl(QUrl(url)))
            list.append(c.name());
        return list;
    };
    CHECK(namesFor("https://bank.example.com/") == (QByteArrayList{"domain", "s"}));
    CHECK(namesFor("http://bank.example.com/") == QByteArrayList{"domain"});

    // A new value replaces, an expired one deletes.
    CHECK(jar.setCookiesFromUrl(QNetworkCookie::parseCookies("host=new"), shop));
    CHECK(jar.cookiesForUrl(QUrl("http://shop.example.com/cart/")).first().value() == "new");
    jar.setCookiesFromUrl(QNetworkCookie::parseCookies("host=x; Max-Age=0"), shop);
    for (const QNetworkCookie &c : jar.all())
        CHECK(c.name() != "host");

    // Direct manipulation.
    QNetworkCookie manual("m", "1");
    manual.setDomain("example.org");
    manual.setPath("/");
    CHECK(jar.insertCookie(manual) && !jar.insertCookie(manual));
    manual.setValue("2");
    CHECK(jar.updateCookie(manual) && jar.deleteCookie(manual) && !jar.deleteCookie(manual));
    jar.setAll({});
    CHECK(jar.all().isEmpty());

    // An IP address takes host-only cookies only.
    CHECK(jar.setCookiesFromUrl(QNetworkCookie::parseCookies("ip=1"), QUrl("http://127.0.0.1/")));
    CHECK(!jar.setCookiesFromUrl(QNetworkCookie::parseCookies("ip=2; Domain=0.0.1"), QUrl("http://127.0.0.1/")));
    CHECK(jar.cookiesForUrl(QUrl("http://127.0.0.1/a")).size() == 1);
}

static void testManagerCookies() {
    HttpServer http;
    http.handler = [](const QByteArray &request) {
        const QByteArray path = pathOf(request);
        if (path == "/login")
            return response("302 Found",
                            "Set-Cookie: sid=abc; Path=/\r\nSet-Cookie: evil=1; Domain=attacker.test\r\n"
                            "Location: /home\r\n",
                            QByteArray());
        return response("200 OK", QByteArray(), "page");
    };
    QNetworkAccessManager manager;
    CHECK(manager.cookieJar() != nullptr && manager.cookieJar()->parent() == &manager);

    QNetworkReply *reply = manager.get(QNetworkRequest(QUrl(http.url("/login"))));
    CHECK(fetch(reply) == "page");
    // The cookie set by the redirect went with the redirected request.
    CHECK(http.requests.size() == 2 && http.requests.last().contains("\r\nCookie: sid=abc\r\n"));
    CHECK(manager.cookieJar()->cookiesForUrl(QUrl(http.url("/"))).size() == 1);
    delete reply;

    // Manual cookie loading sends none; the request's own Cookie header wins over the jar.
    QNetworkRequest manual(QUrl(http.url("/a")));
    manual.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    delete manager.get(manual);
    reply = manager.get(manual);
    fetch(reply);
    CHECK(!http.requests.last().contains("Cookie:"));
    delete reply;
    QNetworkRequest own(QUrl(http.url("/b")));
    own.setRawHeader("Cookie", "mine=1");
    reply = manager.get(own);
    fetch(reply);
    CHECK(http.requests.last().contains("\r\nCookie: mine=1\r\n") && !http.requests.last().contains("sid=abc"));
    delete reply;

    // Manual cookie saving stores nothing; the reply's typed header still lists them.
    QNetworkAccessManager other;
    QNetworkRequest noSave(QUrl(http.url("/login")));
    noSave.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    noSave.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    reply = other.get(noSave);
    fetch(reply);
    const auto setCookies = reply->header(QNetworkRequest::SetCookieHeader).value<QList<QNetworkCookie>>();
    CHECK(setCookies.size() == 2 && setCookies.value(0).name() == "sid");
    CHECK(other.cookieJar()->cookiesForUrl(QUrl(http.url("/"))).isEmpty());
    delete reply;

    // A jar of one's own; the old one is deleted with its parent.
    QPointer<QNetworkCookieJar> old = other.cookieJar();
    auto *mine = new QNetworkCookieJar;
    other.setCookieJar(mine);
    CHECK(!old && other.cookieJar() == mine && mine->parent() == &other);
}

// ---- Cache

static void testDiskCache() {
    QTemporaryDir dir;
    QNetworkDiskCache cache;
    CHECK(cache.prepare(QNetworkCacheMetaData()) == nullptr);
    cache.setCacheDirectory(dir.path());
    CHECK(cache.cacheDirectory() == QDir(dir.path()).absolutePath() && cache.cacheSize() == 0);
    CHECK(cache.maximumCacheSize() == 50 * 1024 * 1024);

    const QUrl url("http://example.com/data#fragment");
    QNetworkCacheMetaData meta;
    meta.setUrl(url);
    CHECK(meta.url() == QUrl("http://example.com/data"));
    meta.setRawHeaders({{"Content-Type", "text/plain"}, {"ETag", "\"1\""}});
    meta.setExpirationDate(QDateTime(QDate(2040, 1, 1), QTime(0, 0), Qt::UTC));
    meta.setLastModified(QDateTime(QDate(2020, 1, 1), QTime(0, 0), Qt::UTC));
    QNetworkCacheMetaData::AttributesMap attributes;
    attributes.insert(QNetworkRequest::HttpStatusCodeAttribute, 200);
    meta.setAttributes(attributes);
    QIODevice *device = cache.prepare(meta);
    CHECK(device != nullptr);
    device->write("hello cache");
    cache.insert(device);
    CHECK(cache.cacheSize() > 0);

    const QNetworkCacheMetaData read = cache.metaData(url);
    CHECK(read.isValid() && read == meta);
    std::unique_ptr<QIODevice> data(cache.data(url));
    CHECK(data && data->readAll() == "hello cache");
    CHECK(!cache.metaData(QUrl("http://example.com/other")).isValid() && !cache.data(QUrl("http://x/")));

    // Updating the metadata keeps the body.
    QNetworkCacheMetaData updated = read;
    updated.setRawHeaders({{"ETag", "\"2\""}});
    cache.updateMetaData(updated);
    CHECK(cache.metaData(url).rawHeaders().value(0).second == "\"2\"");
    data.reset(cache.data(url));
    CHECK(data && data->readAll() == "hello cache");

    // The files can be read back on their own.
    QDirIterator files(dir.path(), {"*.d"}, QDir::Files, QDirIterator::Subdirectories);
    CHECK(files.hasNext() && cache.fileMetaData(files.next()).url() == meta.url());

    // A response that may not be saved, or is too large, is not taken.
    QNetworkCacheMetaData noDisk = meta;
    noDisk.setSaveToDisk(false);
    CHECK(cache.prepare(noDisk) == nullptr);

    CHECK(cache.remove(url) && !cache.remove(url) && !cache.metaData(url).isValid() && cache.cacheSize() == 0);

    // A pending response dropped with remove() is never stored.
    device = cache.prepare(meta);
    device->write("x");
    CHECK(!cache.remove(url));
    CHECK(!cache.metaData(url).isValid());

    // Past the maximum, the oldest entries go.
    cache.setMaximumCacheSize(3000);
    for (int i = 0; i < 6; ++i) {
        QNetworkCacheMetaData m;
        m.setUrl(QUrl(QString("http://example.com/%1").arg(i)));
        QIODevice *d = cache.prepare(m);
        d->write(QByteArray(900, 'x'));
        cache.insert(d);
        QThread::msleep(15); // distinct file times, so that the oldest go first
    }
    CHECK(cache.cacheSize() <= 3000 && cache.cacheSize() > 0);
    CHECK(cache.metaData(QUrl("http://example.com/5")).isValid());
    cache.clear();
    CHECK(cache.cacheSize() == 0 && !cache.metaData(QUrl("http://example.com/5")).isValid());

    // Metadata survives a stream.
    QByteArray bytes;
    {
        QDataStream out(&bytes, QIODevice::WriteOnly);
        out << meta;
    }
    QDataStream in(bytes);
    QNetworkCacheMetaData back;
    in >> back;
    CHECK(back == meta);
}

static void testManagerCache() {
    QTemporaryDir dir;
    int hits = 0;
    HttpServer http;
    http.handler = [&hits](const QByteArray &request) {
        ++hits;
        const QByteArray path = pathOf(request);
        if (path == "/fresh")
            return response("200 OK", "Cache-Control: max-age=60\r\nX-Hit: " + QByteArray::number(hits) + "\r\n",
                            "fresh body");
        if (path == "/etag") {
            if (request.contains("If-None-Match: \"v1\""))
                return QByteArray("HTTP/1.1 304 Not Modified\r\nETag: \"v1\"\r\nX-Revalidated: yes\r\n\r\n");
            return response("200 OK", "ETag: \"v1\"\r\nCache-Control: no-cache\r\n", "etag body");
        }
        if (path == "/nostore")
            return response("200 OK", "Cache-Control: no-store, max-age=60\r\n", "secret");
        return response("200 OK", "Cache-Control: max-age=60\r\n", "other");
    };
    QNetworkAccessManager manager;
    auto *cache = new QNetworkDiskCache;
    cache->setCacheDirectory(dir.path());
    manager.setCache(cache);
    CHECK(manager.cache() == cache && cache->parent() == &manager);

    std::unique_ptr<QNetworkReply> reply(manager.get(QNetworkRequest(QUrl(http.url("/fresh")))));
    CHECK(fetch(reply.get()) == "fresh body" &&
          !reply->attribute(QNetworkRequest::SourceIsFromCacheAttribute).toBool());
    reply.reset(manager.get(QNetworkRequest(QUrl(http.url("/fresh")))));
    CHECK(fetch(reply.get()) == "fresh body" && hits == 1);
    CHECK(reply->attribute(QNetworkRequest::SourceIsFromCacheAttribute).toBool());
    CHECK(reply->httpStatusCode() == 200 && reply->rawHeader("X-Hit") == "1" &&
          reply->error() == QNetworkReply::NoError);

    // AlwaysNetwork goes to the server and refreshes the entry.
    QNetworkRequest network(QUrl(http.url("/fresh")));
    network.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    reply.reset(manager.get(network));
    fetch(reply.get());
    CHECK(hits == 2 && !reply->attribute(QNetworkRequest::SourceIsFromCacheAttribute).toBool());
    reply.reset(manager.get(QNetworkRequest(QUrl(http.url("/fresh")))));
    fetch(reply.get());
    CHECK(hits == 2 && reply->rawHeader("X-Hit") == "2");

    // no-cache with a validator: revalidated, and the 304 is answered from the cache.
    reply.reset(manager.get(QNetworkRequest(QUrl(http.url("/etag")))));
    CHECK(fetch(reply.get()) == "etag body" && hits == 3);
    reply.reset(manager.get(QNetworkRequest(QUrl(http.url("/etag")))));
    CHECK(fetch(reply.get()) == "etag body" && hits == 4);
    CHECK(http.requests.last().contains("If-None-Match: \"v1\""));
    CHECK(reply->httpStatusCode() == 200 && reply->attribute(QNetworkRequest::SourceIsFromCacheAttribute).toBool());
    CHECK(reply->rawHeader("X-Revalidated") == "yes" && reply->error() == QNetworkReply::NoError);

    // PreferCache uses a stale entry without asking.
    QNetworkRequest preferCache(QUrl(http.url("/etag")));
    preferCache.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    reply.reset(manager.get(preferCache));
    CHECK(fetch(reply.get()) == "etag body" && hits == 4);

    // AlwaysCache fails for what the cache lacks.
    QNetworkRequest onlyCache(QUrl(http.url("/missing")));
    onlyCache.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysCache);
    reply.reset(manager.get(onlyCache));
    QNetworkReply::NetworkError error = QNetworkReply::NoError;
    fetch(reply.get(), &error);
    CHECK(error == QNetworkReply::ContentNotFoundError && hits == 4);

    // no-store and CacheSaveControlAttribute keep responses out.
    reply.reset(manager.get(QNetworkRequest(QUrl(http.url("/nostore")))));
    fetch(reply.get());
    reply.reset(manager.get(QNetworkRequest(QUrl(http.url("/nostore")))));
    CHECK(fetch(reply.get()) == "secret" && hits == 6);
    QNetworkRequest noSave(QUrl(http.url("/unsaved")));
    noSave.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    reply.reset(manager.get(noSave));
    fetch(reply.get());
    CHECK(!cache->metaData(QUrl(http.url("/unsaved"))).isValid());

    // Other methods are not cached.
    reply.reset(manager.post(QNetworkRequest(QUrl(http.url("/fresh"))), QByteArray("x")));
    fetch(reply.get());
    CHECK(hits == 8);

    reply.reset();
    manager.setCache(nullptr);
    CHECK(manager.cache() == nullptr);
}

// ---- Proxies

// An HTTP proxy that forwards plain requests (answering them itself) and tunnels CONNECT.
class HttpProxy : public QObject {
public:
    HttpProxy() {
        CHECK(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = server.nextPendingConnection())
                accept(s);
        });
    }
    QTcpServer server;
    QList<QByteArray> requests;
    QByteArray requiredAuthorization; // "Basic ..." that every request must carry, if set

private:
    void accept(QTcpSocket *s) {
        auto buffer = std::make_shared<QByteArray>();
        auto tunnelled = std::make_shared<bool>(false);
        QObject::connect(s, &QIODevice::readyRead, this, [this, s, buffer, tunnelled] {
            if (*tunnelled)
                return;
            *buffer += s->readAll();
            const qsizetype length = requestLength(*buffer);
            if (length < 0)
                return;
            const QByteArray request = buffer->left(length);
            requests.append(request);
            if (!requiredAuthorization.isEmpty() &&
                !request.contains("\r\nProxy-Authorization: " + requiredAuthorization + "\r\n")) {
                s->write("HTTP/1.1 407 Proxy Authentication Required\r\nProxy-Authenticate: Basic realm=\"office\"\r\n"
                         "Content-Length: 0\r\n\r\n");
                s->disconnectFromHost();
                return;
            }
            if (request.startsWith("CONNECT ")) {
                const QByteArray target = request.split(' ').value(1);
                const quint16 port = quint16(target.mid(target.lastIndexOf(':') + 1).toUInt());
                auto *upstream = new QTcpSocket(s);
                *tunnelled = true;
                QObject::connect(upstream, &QAbstractSocket::connected, s, [s, upstream] {
                    s->write("HTTP/1.1 200 Connection established\r\n\r\n");
                    pipe(s, upstream);
                });
                upstream->connectToHost(QHostAddress::LocalHost, port);
                return;
            }
            s->write(response("200 OK", QByteArray(), "via proxy"));
            s->disconnectFromHost();
        });
    }
};

// A SOCKS 5 proxy (RFC 1928) with optional user name and password, that connects to 127.0.0.1.
class SocksProxy : public QObject {
public:
    SocksProxy() {
        CHECK(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *s = server.nextPendingConnection())
                accept(s);
        });
    }
    QTcpServer server;
    QByteArray user, password;
    QByteArray targetHost;
    quint16 targetPort = 0;

private:
    void accept(QTcpSocket *s) {
        auto in = std::make_shared<QByteArray>();
        auto step = std::make_shared<int>(0);
        QObject::connect(s, &QIODevice::readyRead, this, [this, s, in, step] {
            if (*step == 3)
                return;
            *in += s->readAll();
            if (*step == 0) {
                if (in->size() < 2 || in->size() < 2 + quint8(in->at(1)))
                    return;
                const QByteArray methods = in->mid(2, quint8(in->at(1)));
                in->remove(0, 2 + methods.size());
                const char wanted = user.isEmpty() ? '\x00' : '\x02';
                if (!methods.contains(wanted)) {
                    s->write(QByteArray("\x05\xff", 2));
                    s->disconnectFromHost();
                    return;
                }
                s->write(QByteArray("\x05", 1) + wanted);
                *step = user.isEmpty() ? 2 : 1;
            }
            if (*step == 1) {
                if (in->size() < 2)
                    return;
                const int ulen = quint8(in->at(1));
                if (in->size() < 3 + ulen || in->size() < 3 + ulen + quint8(in->at(2 + ulen)))
                    return;
                const QByteArray u = in->mid(2, ulen);
                const QByteArray p = in->mid(3 + ulen, quint8(in->at(2 + ulen)));
                in->remove(0, 3 + ulen + p.size());
                const bool ok = u == user && p == password;
                s->write(QByteArray("\x01", 1) + (ok ? '\x00' : '\x01'));
                if (!ok) {
                    s->disconnectFromHost();
                    return;
                }
                *step = 2;
            }
            if (*step == 2) {
                if (in->size() < 5)
                    return;
                QByteArray host;
                qsizetype at = 4;
                if (in->at(3) == 3) {
                    const int n = quint8(in->at(4));
                    if (in->size() < 5 + n + 2)
                        return;
                    host = in->mid(5, n);
                    at = 5 + n;
                } else if (in->at(3) == 1) {
                    if (in->size() < 10)
                        return;
                    host = QHostAddress(qFromBigEndian<quint32>(in->constData() + 4)).toString().toLatin1();
                    at = 8;
                }
                targetHost = host;
                targetPort = quint16((quint8(in->at(at)) << 8) | quint8(in->at(at + 1)));
                *step = 3;
                auto *upstream = new QTcpSocket(s);
                QObject::connect(upstream, &QAbstractSocket::connected, s, [s, upstream] {
                    s->write(QByteArray("\x05\x00\x00\x01\x7f\x00\x00\x01\x00\x00", 10));
                    pipe(s, upstream);
                });
                upstream->connectToHost(QHostAddress::LocalHost, targetPort);
            }
        });
    }
};

class CountingFactory : public QNetworkProxyFactory {
public:
    explicit CountingFactory(const QNetworkProxy &proxy) : m_proxy(proxy) {}
    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override {
        ++calls;
        lastHost = query.peerHostName();
        return {m_proxy};
    }
    int calls = 0;
    QString lastHost;

private:
    QNetworkProxy m_proxy;
};

static void testProxyClasses() {
    // The environment of the test may name a proxy; hide it while the environment is tested.
    const char *const variables[] = {"http_proxy", "https_proxy", "HTTPS_PROXY", "all_proxy",
                                     "ALL_PROXY",  "no_proxy",    "NO_PROXY"};
    QList<std::pair<const char *, QByteArray>> saved;
    for (const char *name : variables) {
        if (qEnvironmentVariableIsSet(name))
            saved.append({name, qgetenv(name)});
        qunsetenv(name);
    }

    QNetworkProxy proxy;
    CHECK(proxy.type() == QNetworkProxy::DefaultProxy && !proxy.isTransparentProxy());
    QNetworkProxy http(QNetworkProxy::HttpProxy, "proxy.example", 3128, "u", "p");
    CHECK(http.capabilities().testFlag(QNetworkProxy::TunnelingCapability) && http.isCachingProxy() &&
          http.isTransparentProxy() && http.user() == "u" && http.port() == 3128);
    http.setType(QNetworkProxy::HttpCachingProxy);
    CHECK(!http.isTransparentProxy() && http.isCachingProxy());
    http.setRawHeader("X-Office", "1");
    http.setHeader(QNetworkRequest::UserAgentHeader, QString("agent"));
    CHECK(http.hasRawHeader("x-office") && http.rawHeader("User-Agent") == "agent" && http.rawHeaderList().size() == 2);
    CHECK(http.header(QNetworkRequest::UserAgentHeader).toString() == "agent");
    QNetworkProxy copy = http;
    CHECK(copy == http);
    copy.setPort(1);
    CHECK(copy != http);

    QNetworkProxyQuery query(QUrl("https://example.com:8443/x"));
    CHECK(query.queryType() == QNetworkProxyQuery::UrlRequest && query.peerHostName() == "example.com" &&
          query.peerPort() == 8443 && query.protocolTag() == "https");
    QNetworkProxyQuery tcp("host.example", 25, "smtp");
    CHECK(tcp.queryType() == QNetworkProxyQuery::TcpSocket && tcp.peerPort() == 25 && tcp.protocolTag() == "smtp");
    QNetworkProxyQuery listen(quint16(8080), "http");
    CHECK(listen.queryType() == QNetworkProxyQuery::TcpServer && listen.localPort() == 8080);

    // The application proxy and factory.
    CHECK(QNetworkProxy::applicationProxy().type() == QNetworkProxy::NoProxy);
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, "socks.example", 1080));
    CHECK(QNetworkProxyFactory::proxyForQuery(query).value(0).hostName() == "socks.example");
    auto *factory = new CountingFactory(QNetworkProxy(QNetworkProxy::HttpProxy, "f.example", 1));
    QNetworkProxyFactory::setApplicationProxyFactory(factory);
    CHECK(QNetworkProxyFactory::proxyForQuery(query).value(0).hostName() == "f.example" && factory->calls == 1);
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy)); // deletes the factory
    CHECK(QNetworkProxyFactory::proxyForQuery(query).value(0).type() == QNetworkProxy::NoProxy);

    // The environment.
    qputenv("http_proxy", "http://alice:secret@proxy.example:3128");
    qputenv("https_proxy", "socks5://socks.example");
    qputenv("no_proxy", ".internal.test, 10.0.0.0/8, nearby.test:8080");
    QNetworkProxy p = QNetworkProxyFactory::systemProxyForQuery(QNetworkProxyQuery(QUrl("http://a.example/"))).value(0);
    CHECK(p.type() == QNetworkProxy::HttpProxy && p.hostName() == "proxy.example" && p.port() == 3128 &&
          p.user() == "alice" && p.password() == "secret");
    p = QNetworkProxyFactory::systemProxyForQuery(QNetworkProxyQuery(QUrl("https://a.example/"))).value(0);
    CHECK(p.type() == QNetworkProxy::Socks5Proxy && p.port() == 1080);
    const auto direct = [](const char *url) {
        return QNetworkProxyFactory::systemProxyForQuery(QNetworkProxyQuery(QUrl(url))).value(0).type() ==
               QNetworkProxy::NoProxy;
    };
    CHECK(direct("http://x.internal.test/") && direct("http://internal.test/") && direct("http://10.1.2.3/"));
    CHECK(direct("http://nearby.test:8080/") && !direct("http://nearby.test/") && !direct("http://11.1.2.3/"));
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    CHECK(QNetworkProxyFactory::usesSystemConfiguration());
    CHECK(QNetworkProxyFactory::proxyForQuery(QNetworkProxyQuery(QUrl("http://a.example/"))).value(0).port() == 3128);
    QNetworkProxyFactory::setUseSystemConfiguration(false);
    qunsetenv("http_proxy");
    qunsetenv("https_proxy");
    qunsetenv("no_proxy");
    CHECK(QNetworkProxyFactory::systemProxyForQuery(query).value(0).type() == QNetworkProxy::NoProxy);
    for (const auto &variable : saved)
        qputenv(variable.first, variable.second);
}

static void testManagerProxies() {
    HttpProxy proxy;
    QNetworkAccessManager manager;
    QNetworkReply::NetworkError error = QNetworkReply::NoError;

    // Forwarded: the request goes to the proxy in absolute form, with its credentials and headers.
    QNetworkProxy forward(QNetworkProxy::HttpProxy, "127.0.0.1", proxy.server.serverPort(), "u", "p");
    forward.setRawHeader("X-Office", "yes");
    manager.setProxy(forward);
    CHECK(manager.proxy() == forward);
    std::unique_ptr<QNetworkReply> reply(manager.get(QNetworkRequest(QUrl("http://example.invalid:81/path?q=1"))));
    CHECK(fetch(reply.get(), &error) == "via proxy" && error == QNetworkReply::NoError);
    CHECK(proxy.requests.last().startsWith("GET http://example.invalid:81/path?q=1 HTTP/1.1\r\n"));
    CHECK(proxy.requests.last().contains("\r\nProxy-Authorization: Basic dTpw\r\n"));
    CHECK(proxy.requests.last().contains("\r\nX-Office: yes\r\n"));

    // A 407 asks proxyAuthenticationRequired(), and the credentials that worked are kept.
    proxy.requiredAuthorization = "Basic " + QByteArray("office:pw").toBase64();
    manager.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", proxy.server.serverPort()));
    int asked = 0;
    auto connection = QObject::connect(&manager, &QNetworkAccessManager::proxyAuthenticationRequired,
                                       [&asked](const QNetworkProxy &p, QAuthenticator *authenticator) {
                                           ++asked;
                                           CHECK(p.type() == QNetworkProxy::HttpProxy);
                                           CHECK(authenticator->realm() == "office");
                                           authenticator->setUser("office");
                                           authenticator->setPassword("pw");
                                       });
    reply.reset(manager.get(QNetworkRequest(QUrl("http://example.invalid/a"))));
    CHECK(fetch(reply.get(), &error) == "via proxy" && error == QNetworkReply::NoError && asked == 1);
    reply.reset(manager.get(QNetworkRequest(QUrl("http://example.invalid/b"))));
    CHECK(fetch(reply.get(), &error) == "via proxy" && asked == 1);
    QObject::disconnect(connection);
    manager.clearAccessCache();
    reply.reset(manager.get(QNetworkRequest(QUrl("http://example.invalid/c"))));
    fetch(reply.get(), &error);
    CHECK(error == QNetworkReply::ProxyAuthenticationRequiredError);
    proxy.requiredAuthorization.clear();

#ifndef QT_NO_SSL
    // https goes through a CONNECT tunnel, then TLS to the server itself.
    TestPki pki;
    QSslServer tls;
    tls.setSslConfiguration(pki.serverConfiguration());
    HttpServer secure(&tls);
    secure.handler = [](const QByteArray &) { return response("200 OK", QByteArray(), "secure ok"); };
    manager.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", proxy.server.serverPort()));
    QNetworkRequest tlsRequest(QUrl(QString("https://localhost:%1/secure").arg(secure.port())));
    tlsRequest.setSslConfiguration(pki.clientConfiguration());
    tlsRequest.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    reply.reset(manager.get(tlsRequest));
    CHECK(fetch(reply.get(), &error) == "secure ok" && error == QNetworkReply::NoError);
    CHECK(proxy.requests.last().startsWith(QString("CONNECT localhost:%1 HTTP/1.1\r\n").arg(secure.port()).toLatin1()));
    CHECK(reply->attribute(QNetworkRequest::ConnectionEncryptedAttribute).toBool());
    CHECK(secure.requests.last().startsWith("GET /secure HTTP/1.1\r\n"));

    // A caching-only proxy cannot tunnel.
    manager.setProxy(QNetworkProxy(QNetworkProxy::HttpCachingProxy, "127.0.0.1", proxy.server.serverPort()));
    reply.reset(manager.get(tlsRequest));
    fetch(reply.get(), &error);
    CHECK(error == QNetworkReply::ProxyNotFoundError);
#endif

    // SOCKS 5, with a user name and password, and the host name resolved by the proxy.
    HttpServer origin;
    origin.handler = [](const QByteArray &) { return response("200 OK", QByteArray(), "through socks"); };
    SocksProxy socks;
    socks.user = "sam";
    socks.password = "pw";
    manager.setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, "127.0.0.1", socks.server.serverPort(), "sam", "pw"));
    reply.reset(manager.get(QNetworkRequest(QUrl(QString("http://localhost:%1/s").arg(origin.port())))));
    CHECK(fetch(reply.get(), &error) == "through socks" && error == QNetworkReply::NoError);
    CHECK(socks.targetHost == "localhost" && socks.targetPort == origin.port());
    CHECK(origin.requests.last().startsWith("GET /s HTTP/1.1\r\n"));
    // Credentials that worked are tried when the proxy refuses others; forget them first.
    manager.clearAccessCache();
    manager.setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, "127.0.0.1", socks.server.serverPort(), "sam", "no"));
    reply.reset(manager.get(QNetworkRequest(QUrl(QString("http://localhost:%1/s").arg(origin.port())))));
    fetch(reply.get(), &error);
    CHECK(error == QNetworkReply::ProxyAuthenticationRequiredError);
    manager.setProxy(QNetworkProxy(QNetworkProxy::Socks5Proxy, "127.0.0.1", socks.server.serverPort()));
    reply.reset(manager.get(QNetworkRequest(QUrl(QString("http://127.0.0.1:%1/s").arg(origin.port())))));
    fetch(reply.get(), &error);
    CHECK(error == QNetworkReply::ProxyAuthenticationRequiredError); // no user name to offer

    // A proxy that is not there.
    QTcpServer closed;
    CHECK(closed.listen(QHostAddress::LocalHost));
    const quint16 deadPort = closed.serverPort();
    closed.close();
    manager.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", deadPort));
    reply.reset(manager.get(QNetworkRequest(QUrl("http://example.invalid/"))));
    fetch(reply.get(), &error);
    CHECK(error == QNetworkReply::ProxyConnectionRefusedError);

    // A proxy factory of the manager, and NoProxy.
    auto *factory = new CountingFactory(QNetworkProxy(QNetworkProxy::NoProxy));
    manager.setProxyFactory(factory);
    CHECK(manager.proxyFactory() == factory && manager.proxy().type() == QNetworkProxy::DefaultProxy);
    reply.reset(manager.get(QNetworkRequest(QUrl(origin.url("/direct")))));
    CHECK(fetch(reply.get(), &error) == "through socks" && factory->calls == 1 && factory->lastHost == "127.0.0.1");
    manager.setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    CHECK(manager.proxyFactory() == nullptr);
}

// ---- Multipart

static void testMultiPart() {
    HttpServer http;
    http.handler = [](const QByteArray &) { return response("200 OK", QByteArray(), "stored"); };
    QNetworkAccessManager manager;

    auto *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    multiPart->setBoundary("BOUNDARY");
    QHttpPart field;
    field.setHeader(QNetworkRequest::ContentDispositionHeader, QString("form-data; name=\"title\""));
    field.setBody("Holiday");
    QHttpPart file;
    file.setHeader(QNetworkRequest::ContentTypeHeader, QString("text/plain"));
    file.setRawHeader("Content-Disposition", "form-data; name=\"notes\"; filename=\"a.txt\"");
    auto *buffer = new QBuffer(multiPart);
    buffer->setData("file contents");
    buffer->open(QIODevice::ReadOnly);
    file.setBodyDevice(buffer);
    multiPart->append(field);
    multiPart->append(file);
    CHECK(multiPart->boundary() == "BOUNDARY");

    std::unique_ptr<QNetworkReply> reply(manager.post(QNetworkRequest(QUrl(http.url("/upload"))), multiPart));
    multiPart->setParent(reply.get());
    CHECK(fetch(reply.get()) == "stored");
    const QByteArray request = http.requests.last();
    CHECK(request.startsWith("POST /upload HTTP/1.1\r\n"));
    CHECK(request.contains("\r\nContent-Type: multipart/form-data; boundary=BOUNDARY\r\n"));
    CHECK(request.contains("\r\nMIME-Version: 1.0\r\n"));
    const QByteArray body = request.mid(request.indexOf("\r\n\r\n") + 4);
    CHECK(body == "--BOUNDARY\r\nContent-Disposition: form-data; name=\"title\"\r\n\r\nHoliday\r\n"
                  "--BOUNDARY\r\nContent-Type: text/plain\r\n"
                  "Content-Disposition: form-data; name=\"notes\"; filename=\"a.txt\"\r\n\r\nfile contents\r\n"
                  "--BOUNDARY--\r\n");

    // A boundary that needs quotes, PUT, and the default random boundary.
    QHttpMultiPart related(QHttpMultiPart::RelatedType);
    CHECK(related.boundary().size() > 20);
    related.setBoundary("with space");
    QHttpPart part;
    part.setBody("x");
    related.append(part);
    reply.reset(manager.put(QNetworkRequest(QUrl(http.url("/put"))), &related));
    fetch(reply.get());
    CHECK(http.requests.last().startsWith("PUT /put HTTP/1.1\r\n"));
    CHECK(http.requests.last().contains("Content-Type: multipart/related; boundary=\"with space\"\r\n"));

    // A header with a line break would inject; the request fails before anything is sent.
    QHttpMultiPart bad;
    QHttpPart injected;
    injected.setRawHeader("X-Bad", "a\r\nX-Injected: 1");
    bad.append(injected);
    const qsizetype before = http.requests.size();
    reply.reset(manager.sendCustomRequest(QNetworkRequest(QUrl(http.url("/bad"))), "PATCH", &bad));
    QNetworkReply::NetworkError error = QNetworkReply::NoError;
    fetch(reply.get(), &error);
    CHECK(error == QNetworkReply::ProtocolInvalidOperationError && http.requests.size() == before);

    QHttpPart a, b;
    a.setBody("1");
    b.setBody("1");
    CHECK(a == b);
    b.setRawHeader("X", "y");
    CHECK(a != b);
}

// ---- Manager settings

static void testManagerSettings() {
    HttpServer http;
    http.handler = [](const QByteArray &request) {
        if (pathOf(request) == "/moved")
            return response("302 Found", "Location: /target\r\n", QByteArray());
        return response("200 OK", QByteArray(), "target");
    };
    QNetworkAccessManager manager;
    CHECK(manager.supportedSchemes().contains("http"));
    CHECK(manager.redirectPolicy() == QNetworkRequest::NoLessSafeRedirectPolicy && !manager.autoDeleteReplies());

    manager.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    std::unique_ptr<QNetworkReply> reply(manager.get(QNetworkRequest(QUrl(http.url("/moved")))));
    fetch(reply.get());
    CHECK(reply->httpStatusCode() == 302);
    QNetworkRequest follow(QUrl(http.url("/moved")));
    follow.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    reply.reset(manager.get(follow));
    CHECK(fetch(reply.get()) == "target");
    QNetworkRequest byAttribute(QUrl(http.url("/moved")));
    byAttribute.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    reply.reset(manager.get(byAttribute));
    CHECK(fetch(reply.get()) == "target");
    reply.reset();

    manager.setAutoDeleteReplies(true);
    QPointer<QNetworkReply> automatic = manager.get(QNetworkRequest(QUrl(http.url("/x"))));
    CHECK(waitFor([&] { return automatic.isNull(); }));
    QNetworkRequest kept(QUrl(http.url("/x")));
    kept.setAttribute(QNetworkRequest::AutoDeleteReplyOnFinishAttribute, false);
    reply.reset(manager.get(kept));
    fetch(reply.get());
    QCoreApplication::processEvents();
    CHECK(reply->isFinished());
    manager.clearConnectionCache();
}

// ---- DNS

// A DNS server on UDP and TCP that answers with what `handler` returns for a query (nothing: no answer).
class DnsServer : public QObject {
public:
    DnsServer() {
        for (int i = 0; i < 20 && !tcp.isListening(); ++i) {
            udp.close();
            CHECK(udp.bind(QHostAddress::LocalHost, 0));
            tcp.listen(QHostAddress::LocalHost, udp.localPort());
        }
        CHECK(tcp.isListening());
        QObject::connect(&udp, &QIODevice::readyRead, this, [this] {
            while (udp.hasPendingDatagrams()) {
                const QNetworkDatagram d = udp.receiveDatagram();
                ++udpQueries;
                const QByteArray reply = handler(d.data(), false);
                if (!reply.isEmpty())
                    udp.writeDatagram(reply, d.senderAddress(), quint16(d.senderPort()));
            }
        });
        QObject::connect(&tcp, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *s = tcp.nextPendingConnection();
            auto in = std::make_shared<QByteArray>();
            QObject::connect(s, &QIODevice::readyRead, this, [this, s, in] {
                *in += s->readAll();
                if (in->size() < 2)
                    return;
                const int length = (quint8(in->at(0)) << 8) | quint8(in->at(1));
                if (in->size() < 2 + length)
                    return;
                ++tcpQueries;
                const QByteArray reply = handler(in->mid(2, length), true);
                s->write(QByteArray(1, char(reply.size() >> 8)) + char(reply.size() & 0xff) + reply);
            });
        });
    }
    quint16 port() const { return udp.localPort(); }

    QUdpSocket udp;
    QTcpServer tcp;
    int udpQueries = 0;
    int tcpQueries = 0;
    std::function<QByteArray(const QByteArray &query, bool overTcp)> handler;
};

static QByteArray u16(int v) { return QByteArray(1, char((v >> 8) & 0xff)) + char(v & 0xff); }
static QByteArray u32(quint32 v) { return u16(int(v >> 16)) + u16(int(v & 0xffff)); }

static QByteArray dnsName(const QByteArray &name) {
    QByteArray out;
    for (const QByteArray &label : name.split('.'))
        out += char(label.size()) + label;
    return out + '\0';
}

// A resource record owned by the name of the question (a pointer to offset 12).
static QByteArray rr(int type, quint32 ttl, const QByteArray &data, const QByteArray &owner = QByteArray()) {
    const QByteArray name = owner.isEmpty() ? QByteArray("\xc0\x0c", 2) : owner;
    return name + u16(type) + u16(1) + u32(ttl) + u16(int(data.size())) + data;
}

// A reply to `query` with the given answer records, response code and extra flags.
static QByteArray dnsReply(const QByteArray &query, const QList<QByteArray> &answers, int rcode = 0, int flags = 0) {
    QByteArray out = query.left(2);
    out += u16(0x8180 | flags | rcode);
    out += u16(1) + u16(int(answers.size())) + u16(0) + u16(0);
    out += query.mid(12); // the question
    for (const QByteArray &a : answers)
        out += a;
    return out;
}

static QByteArray questionName(const QByteArray &query) {
    QByteArray name;
    qsizetype at = 12;
    while (at < query.size() && query.at(at)) {
        const int n = quint8(query.at(at));
        if (!name.isEmpty())
            name += '.';
        name += query.mid(at + 1, n);
        at += 1 + n;
    }
    return name;
}

static int questionType(const QByteArray &query) {
    const qsizetype at = 12 + dnsName(questionName(query)).size();
    return (quint8(query.at(at)) << 8) | quint8(query.at(at + 1));
}

static bool runLookup(QDnsLookup &lookup, int timeoutMs = 5000) {
    int finished = 0;
    auto c = QObject::connect(&lookup, &QDnsLookup::finished, [&finished] { ++finished; });
    lookup.lookup();
    const bool ok = waitFor([&] { return finished > 0; }, timeoutMs);
    QCoreApplication::processEvents();
    QObject::disconnect(c);
    CHECK(finished <= 1);
    return ok;
}

static void testDnsLookup() {
    DnsServer dns;
    QByteArray lastQuery;
    dns.handler = [&lastQuery](const QByteArray &query, bool) -> QByteArray {
        lastQuery = query;
        const QByteArray name = questionName(query);
        const int type = questionType(query);
        if (name == "example.test" && type == QDnsLookup::A)
            return dnsReply(
                query, {rr(1, 300, QByteArray("\x0a\x00\x00\x01", 4)), rr(1, 300, QByteArray("\x0a\x00\x00\x02", 4))},
                0, 0x0020);
        if (name == "example.test" && type == QDnsLookup::AAAA)
            return dnsReply(query, {rr(28, 60, QByteArray::fromHex("20010db8000000000000000000000001"))});
        if (name == "mail.test")
            return dnsReply(query, {rr(15, 60, u16(20) + dnsName("backup.mail.test")),
                                    rr(15, 60, u16(10) + QByteArray("\x02mx\xc0\x0c", 5))});
        if (name == "_sip._tcp.test")
            return dnsReply(query, {rr(33, 60, u16(20) + u16(0) + u16(5061) + dnsName("late.test")),
                                    rr(33, 60, u16(10) + u16(5) + u16(5060) + dnsName("early.test"))});
        if (name == "txt.test")
            return dnsReply(query, {rr(16, 60,
                                       QByteArray("\x05hello\x00\x03"
                                                  "abc",
                                                  11))});
        if (name == "alias.test")
            return dnsReply(query, {rr(5, 60, dnsName("real.test")),
                                    rr(1, 60, QByteArray("\x7f\x00\x00\x01", 4), dnsName("real.test"))});
        if (name == "_443._tcp.tls.test")
            return dnsReply(query, {rr(52, 60, QByteArray("\x03\x01\x01", 3) + QByteArray(32, '\xab'))});
        if (name == "1.0.0.127.in-addr.arpa")
            return dnsReply(query, {rr(12, 60, dnsName("localhost"))});
        if (name == "test" && type == QDnsLookup::NS)
            return dnsReply(query, {rr(2, 60, dnsName("ns1.test")), rr(2, 60, dnsName("ns2.test"))});
        if (name == "empty.test")
            return dnsReply(query, {});
        if (name == "missing.test")
            return dnsReply(query, {}, 3);
        if (name == "broken.test")
            return dnsReply(query, {}, 2);
        if (name == "refused.test")
            return dnsReply(query, {}, 5);
        if (name == "loop.test")
            return dnsReply(query, {QByteArray("\xc0\x00", 2) + QByteArray(1, '\0')}); // garbage
        if (name == "pointer.test") {
            // An answer whose name points at itself.
            const qsizetype at = 12 + query.size() - 12;
            return dnsReply(query, {QByteArray(1, char(0xc0)) + char(at) + u16(1) + u16(1) + u32(1) + u16(4) +
                                    QByteArray(4, '\1')});
        }
        if (name == "wrongid.test") {
            QByteArray reply = dnsReply(query, {rr(1, 1, QByteArray(4, '\1'))});
            reply[0] = char(reply.at(0) ^ 0xff);
            return reply;
        }
        return QByteArray(); // no answer
    };

    QDnsLookup lookup(QDnsLookup::A, "example.test", QHostAddress::LocalHost, dns.port());
    CHECK(!lookup.isFinished());
    CHECK(runLookup(lookup) && lookup.error() == QDnsLookup::NoError && lookup.isFinished());
    CHECK(lookup.hostAddressRecords().size() == 2 && lookup.isAuthenticData());
    CHECK(lookup.hostAddressRecords().value(0).value() == QHostAddress("10.0.0.1"));
    CHECK(lookup.hostAddressRecords().value(1).name() == "example.test" &&
          lookup.hostAddressRecords().value(1).timeToLive() == 300);
    // The query asks for recursion, as one question of the right type and class.
    CHECK((quint8(lastQuery.at(2)) & 0x01) && questionType(lastQuery) == QDnsLookup::A);

    lookup.setType(QDnsLookup::AAAA);
    CHECK(runLookup(lookup) && lookup.hostAddressRecords().value(0).value() == QHostAddress("2001:db8::1"));
    CHECK(!lookup.isAuthenticData());

    lookup.setType(QDnsLookup::MX);
    lookup.setName("mail.test");
    CHECK(runLookup(lookup) && lookup.mailExchangeRecords().size() == 2);
    CHECK(lookup.mailExchangeRecords().value(0).exchange() == "mx.mail.test" &&
          lookup.mailExchangeRecords().value(0).preference() == 10);
    CHECK(lookup.mailExchangeRecords().value(1).exchange() == "backup.mail.test");

    lookup.setType(QDnsLookup::SRV);
    lookup.setName("_sip._tcp.test");
    CHECK(runLookup(lookup) && lookup.serviceRecords().size() == 2);
    const QDnsServiceRecord first = lookup.serviceRecords().value(0);
    CHECK(first.target() == "early.test" && first.port() == 5060 && first.priority() == 10 && first.weight() == 5);

    lookup.setType(QDnsLookup::TXT);
    lookup.setName("txt.test");
    CHECK(runLookup(lookup) && lookup.textRecords().value(0).values() == (QList<QByteArray>{"hello", "", "abc"}));

    lookup.setType(QDnsLookup::A);
    lookup.setName("alias.test");
    CHECK(runLookup(lookup) && lookup.canonicalNameRecords().value(0).value() == "real.test");
    CHECK(lookup.hostAddressRecords().value(0).name() == "real.test");

    lookup.setType(QDnsLookup::TLSA);
    lookup.setName("_443._tcp.tls.test");
    CHECK(runLookup(lookup) && lookup.tlsAssociationRecords().size() == 1);
    const QDnsTlsAssociationRecord tlsa = lookup.tlsAssociationRecords().value(0);
    CHECK(tlsa.usage() == QDnsTlsAssociationRecord::CertificateUsage::DANE_EE &&
          tlsa.selector() == QDnsTlsAssociationRecord::Selector::SPKI &&
          tlsa.matchType() == QDnsTlsAssociationRecord::MatchingType::Sha256 && tlsa.value().size() == 32);

    lookup.setType(QDnsLookup::PTR);
    lookup.setName("1.0.0.127.in-addr.arpa");
    CHECK(runLookup(lookup) && lookup.pointerRecords().value(0).value() == "localhost");

    lookup.setType(QDnsLookup::NS);
    lookup.setName("test");
    CHECK(runLookup(lookup) && lookup.nameServerRecords().size() == 2);

    // Errors.
    const auto failsWith = [&lookup](const char *name, QDnsLookup::Error expected) {
        lookup.setType(QDnsLookup::A);
        lookup.setName(QString::fromLatin1(name));
        CHECK(runLookup(lookup));
        if (lookup.error() != expected)
            std::printf("  %s: error %d, expected %d\n", name, int(lookup.error()), int(expected));
        return lookup.error() == expected && !lookup.errorString().isEmpty() && lookup.hostAddressRecords().isEmpty();
    };
    CHECK(failsWith("empty.test", QDnsLookup::NotFoundError));
    CHECK(failsWith("missing.test", QDnsLookup::NotFoundError));
    CHECK(failsWith("broken.test", QDnsLookup::ServerFailureError));
    CHECK(failsWith("refused.test", QDnsLookup::ServerRefusedError));
    CHECK(failsWith("loop.test", QDnsLookup::InvalidReplyError));
    CHECK(failsWith("pointer.test", QDnsLookup::InvalidReplyError));
    CHECK(failsWith("bad..name", QDnsLookup::InvalidRequestError));
    CHECK(failsWith("", QDnsLookup::InvalidRequestError));

    // A truncated answer is asked for again over TCP.
    dns.handler = [](const QByteArray &query, bool overTcp) {
        if (!overTcp)
            return dnsReply(query, {}, 0, 0x0200);
        return dnsReply(query, {rr(1, 60, QByteArray("\x0a\x00\x00\x09", 4))});
    };
    lookup.setName("big.test");
    CHECK(runLookup(lookup) && lookup.error() == QDnsLookup::NoError && dns.tcpQueries == 1);
    CHECK(lookup.hostAddressRecords().value(0).value() == QHostAddress("10.0.0.9"));

    // A reply with the wrong ID is ignored, and silence times out (RES_OPTIONS shortens the wait).
    dns.handler = [](const QByteArray &query, bool) {
        QByteArray reply = dnsReply(query, {rr(1, 1, QByteArray(4, '\1'))});
        reply[0] = char(reply.at(0) ^ 0xff);
        return reply;
    };
    qputenv("RES_OPTIONS", "timeout:1 attempts:1");
    QElapsedTimer timer;
    timer.start();
    lookup.setName("silent.test");
    CHECK(runLookup(lookup, 5000) && lookup.error() == QDnsLookup::TimeoutError);
    CHECK(timer.elapsed() >= 900 && timer.elapsed() < 4000);

    // abort() finishes at once with OperationCancelledError.
    int finished = 0;
    auto c = QObject::connect(&lookup, &QDnsLookup::finished, [&finished] { ++finished; });
    lookup.lookup();
    lookup.abort();
    CHECK(finished == 1 && lookup.error() == QDnsLookup::OperationCancelledError && lookup.isFinished());
    QCoreApplication::processEvents();
    QThread::msleep(20);
    QCoreApplication::processEvents();
    CHECK(finished == 1);
    QObject::disconnect(c);
    qunsetenv("RES_OPTIONS");

    // Properties and their signals.
    QDnsLookup props;
    QStringList changes;
    QObject::connect(&props, &QDnsLookup::nameChanged, [&] { changes << "name"; });
    QObject::connect(&props, &QDnsLookup::typeChanged, [&] { changes << "type"; });
    QObject::connect(&props, &QDnsLookup::nameserverChanged, [&] { changes << "server"; });
    QObject::connect(&props, &QDnsLookup::nameserverPortChanged, [&] { changes << "port"; });
    QObject::connect(&props, &QDnsLookup::nameserverProtocolChanged, [&] { changes << "protocol"; });
    props.setName("a");
    props.setName("a");
    props.setType(QDnsLookup::MX);
    props.setNameserver(QDnsLookup::DnsOverTls, QHostAddress::LocalHost, 8853);
    CHECK(changes == (QStringList{"name", "type", "protocol", "server", "port"}));
    CHECK(props.nameserverProtocol() == QDnsLookup::DnsOverTls && props.nameserverPort() == 8853);
    CHECK(props.property("name").toString() == "a");
    CHECK(QDnsLookup::defaultPortForProtocol(QDnsLookup::Standard) == 53 &&
          QDnsLookup::defaultPortForProtocol(QDnsLookup::DnsOverTls) == 853);
    CHECK(QDnsLookup::isProtocolSupported(QDnsLookup::Standard));
}

#ifndef QT_NO_SSL
static void testDnsOverTls() {
    TestPki pki;
    QSslServer tls;
    tls.setSslConfiguration(pki.serverConfiguration());
    CHECK(tls.listen(QHostAddress::LocalHost));
    QObject::connect(&tls, &QTcpServer::newConnection, [&tls] {
        QTcpSocket *s = tls.nextPendingConnection();
        auto in = std::make_shared<QByteArray>();
        QObject::connect(s, &QIODevice::readyRead, s, [s, in] {
            *in += s->readAll();
            if (in->size() < 2)
                return;
            const int length = (quint8(in->at(0)) << 8) | quint8(in->at(1));
            if (in->size() < 2 + length)
                return;
            const QByteArray reply = dnsReply(in->mid(2, length), {rr(1, 60, QByteArray("\x0a\x01\x02\x03", 4))});
            s->write(u16(int(reply.size())) + reply);
        });
    });
    // The test CA is not trusted by default; trust it for this lookup.
    QSslConfiguration previous = QSslConfiguration::defaultConfiguration();
    QSslConfiguration::setDefaultConfiguration(pki.clientConfiguration());
    QDnsLookup lookup(QDnsLookup::A, "secure.test", QDnsLookup::DnsOverTls, QHostAddress::LocalHost, tls.serverPort());
    CHECK(QDnsLookup::isProtocolSupported(QDnsLookup::DnsOverTls));
    CHECK(runLookup(lookup) && lookup.error() == QDnsLookup::NoError);
    CHECK(lookup.hostAddressRecords().value(0).value() == QHostAddress("10.1.2.3"));
    QSslConfiguration::setDefaultConfiguration(previous);
}
#endif

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testCookieParsing();
    testCookieJar();
    testManagerCookies();
    testDiskCache();
    testManagerCache();
    testProxyClasses();
    testManagerProxies();
    testMultiPart();
    testManagerSettings();
    testDnsLookup();
#ifndef QT_NO_SSL
    testDnsOverTls();
#endif
    if (g_failures) {
        std::printf("%d network depth check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("all network depth tests passed\n");
    return 0;
}
