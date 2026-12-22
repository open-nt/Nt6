// MIT License - see LICENSE
#include <QtCore/qdebug.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtNetwork/qnetworkproxy.h>

#include "qnetworkheaders_p.h"

#include <memory>
#include <mutex>

namespace {

struct ProxyGlobals {
    std::recursive_mutex lock; // recursive: a factory may call the static functions
    QNetworkProxy applicationProxy{QNetworkProxy::NoProxy};
    std::unique_ptr<QNetworkProxyFactory> factory;
    bool useSystem = false;
};

ProxyGlobals &globals() {
    static ProxyGlobals g;
    return g;
}

QNetworkProxy::Capabilities defaultCapabilities(QNetworkProxy::ProxyType type) {
    switch (type) {
    case QNetworkProxy::DefaultProxy:
    case QNetworkProxy::NoProxy:
        return QNetworkProxy::TunnelingCapability | QNetworkProxy::ListeningCapability |
               QNetworkProxy::UdpTunnelingCapability | QNetworkProxy::SctpTunnelingCapability |
               QNetworkProxy::SctpListeningCapability;
    case QNetworkProxy::Socks5Proxy:
        return QNetworkProxy::TunnelingCapability | QNetworkProxy::ListeningCapability |
               QNetworkProxy::UdpTunnelingCapability | QNetworkProxy::HostNameLookupCapability;
    case QNetworkProxy::HttpProxy:
        return QNetworkProxy::TunnelingCapability | QNetworkProxy::CachingCapability |
               QNetworkProxy::HostNameLookupCapability;
    case QNetworkProxy::HttpCachingProxy:
    case QNetworkProxy::FtpCachingProxy:
        return QNetworkProxy::CachingCapability | QNetworkProxy::HostNameLookupCapability;
    }
    return {};
}

int defaultPortForScheme(const QString &scheme) {
    const QString s = scheme.toLower();
    if (s == QStringLiteral("http") || s == QStringLiteral("ws"))
        return 80;
    if (s == QStringLiteral("https") || s == QStringLiteral("wss"))
        return 443;
    if (s == QStringLiteral("ftp"))
        return 21;
    return -1;
}

// Reads a proxy as the *_proxy environment variables give it: "[scheme://][user[:password]@]host[:port]".
QNetworkProxy proxyFromSetting(const QString &setting) {
    QString text = setting.trimmed();
    if (text.isEmpty())
        return QNetworkProxy(QNetworkProxy::NoProxy);
    if (!text.contains(QStringLiteral("://")))
        text.prepend(QStringLiteral("http://"));
    const QUrl url(text);
    if (!url.isValid() || url.host().isEmpty())
        return QNetworkProxy(QNetworkProxy::NoProxy);
    const QString scheme = url.scheme().toLower();
    QNetworkProxy::ProxyType type = QNetworkProxy::HttpProxy;
    if (scheme == QStringLiteral("socks5") || scheme == QStringLiteral("socks5h") || scheme == QStringLiteral("socks"))
        type = QNetworkProxy::Socks5Proxy;
    else if (scheme != QStringLiteral("http"))
        return QNetworkProxy(QNetworkProxy::NoProxy); // https:// proxies and SOCKS4 are not supported
    const int port = url.port(type == QNetworkProxy::Socks5Proxy ? 1080 : 8080);
    return QNetworkProxy(type, url.host(), static_cast<quint16>(port), url.userName(), url.password());
}

// Whether `host` (and `port`) is listed in a no_proxy setting: host names and domain suffixes, optionally with a
// port, CIDR subnets, or "*" for every host.
bool excludedByNoProxy(const QString &noProxy, const QString &host, int port) {
    const QString lowerHost = host.toLower();
    const QHostAddress address(host);
    for (QString entry : noProxy.split(QChar(u','))) {
        entry = entry.trimmed().toLower();
        if (entry.isEmpty())
            continue;
        if (entry == QStringLiteral("*"))
            return true;
        if (entry.contains(QChar(u'/'))) {
            const auto subnet = QHostAddress::parseSubnet(entry);
            if (!address.isNull() && !subnet.first.isNull() && address.isInSubnet(subnet))
                return true;
            continue;
        }
        const qsizetype colon = entry.lastIndexOf(QChar(u':'));
        if (colon > 0 && !entry.contains(QChar(u']')) && entry.count(QChar(u':')) == 1) {
            bool ok = false;
            const int entryPort = entry.mid(colon + 1).toInt(&ok);
            if (ok && entryPort != port)
                continue;
            entry = entry.left(colon);
        }
        if (entry.startsWith(QStringLiteral("*.")))
            entry = entry.mid(1);
        if (entry.startsWith(QChar(u'.'))) {
            if (lowerHost.endsWith(entry) || lowerHost == entry.mid(1))
                return true;
        } else if (lowerHost == entry || lowerHost.endsWith(QChar(u'.') + entry)) {
            return true;
        }
    }
    return false;
}

QString environment(const char *lower, const char *upper) {
    QString value = qEnvironmentVariable(lower);
    if (!value.isEmpty() || !upper)
        return value;
    return qEnvironmentVariable(upper);
}

} // namespace

/*!
    \class QNetworkProxyQuery
    \brief The QNetworkProxyQuery class describes a connection that a proxy is chosen for.

    A QNetworkProxyFactory is asked with a query which proxies to use: for a URL that QNetworkAccessManager
    requests, or for a socket connecting to a host and port.

    \code
    const QList<QNetworkProxy> proxies =
        QNetworkProxyFactory::proxyForQuery(QNetworkProxyQuery(QUrl("https://example.com/")));
    \endcode

    \differences
    The class is not implicitly shared. There is no constructor or accessor for a network configuration, which
    Qt 6 dropped too.
    \enddifferences

    \sa QNetworkProxyFactory, QNetworkProxy
*/

/*!
    \enum QNetworkProxyQuery::QueryType

    What the proxy is for.

    \value TcpSocket A TCP connection to a host and port.
    \value UdpSocket UDP datagrams to a host and port.
    \value SctpSocket An SCTP association to a host and port.
    \value TcpServer A server listening on a port.
    \value UrlRequest A request for a URL.
    \value SctpServer An SCTP server listening on a port.
*/

/*!
    Constructs an empty TcpSocket query.
*/
QNetworkProxyQuery::QNetworkProxyQuery() = default;

/*!
    Constructs a query of type \a queryType for \a requestUrl. The protocol tag is the scheme of the URL, and the
    peer is its host and port.
*/
QNetworkProxyQuery::QNetworkProxyQuery(const QUrl &requestUrl, QueryType queryType)
    : m_type(queryType), m_url(requestUrl) {}

/*!
    Constructs a query of type \a queryType for a connection to \a hostname on \a port, using the protocol named by
    \a protocolTag (such as \c http).
*/
QNetworkProxyQuery::QNetworkProxyQuery(const QString &hostname, int port, const QString &protocolTag,
                                       QueryType queryType)
    : m_type(queryType) {
    m_url.setScheme(protocolTag);
    m_url.setHost(hostname);
    m_url.setPort(port);
}

/*!
    Constructs a query of type \a queryType for a server that listens on \a bindPort with the protocol named by
    \a protocolTag.
*/
QNetworkProxyQuery::QNetworkProxyQuery(quint16 bindPort, const QString &protocolTag, QueryType queryType)
    : m_type(queryType), m_localPort(bindPort) {
    m_url.setScheme(protocolTag);
}

/*!
    Returns the type of the query.

    \sa setQueryType()
*/
QNetworkProxyQuery::QueryType QNetworkProxyQuery::queryType() const { return m_type; }

/*!
    Sets the type of the query to \a type.
*/
void QNetworkProxyQuery::setQueryType(QueryType type) { m_type = type; }

/*!
    Returns the port of the peer, or the port of the URL of a UrlRequest; \c -1 if it is not known.

    \sa setPeerPort()
*/
int QNetworkProxyQuery::peerPort() const { return m_url.port(); }

/*!
    Sets the port of the peer to \a port.
*/
void QNetworkProxyQuery::setPeerPort(int port) { m_url.setPort(port); }

/*!
    Returns the host name of the peer, or the host of the URL of a UrlRequest.

    \sa setPeerHostName()
*/
QString QNetworkProxyQuery::peerHostName() const { return m_url.host(); }

/*!
    Sets the host name of the peer to \a hostname.
*/
void QNetworkProxyQuery::setPeerHostName(const QString &hostname) { m_url.setHost(hostname); }

/*!
    Returns the port that a server query listens on, or \c -1 if there is none.

    \sa setLocalPort()
*/
int QNetworkProxyQuery::localPort() const { return m_localPort; }

/*!
    Sets the port that a server query listens on to \a port.
*/
void QNetworkProxyQuery::setLocalPort(int port) { m_localPort = port; }

/*!
    Returns the protocol of the query, such as \c http, \c https or \c ftp: the scheme of its URL.

    \sa setProtocolTag()
*/
QString QNetworkProxyQuery::protocolTag() const { return m_url.scheme(); }

/*!
    Sets the protocol of the query to \a protocolTag.
*/
void QNetworkProxyQuery::setProtocolTag(const QString &protocolTag) { m_url.setScheme(protocolTag); }

/*!
    Returns the URL of the query. The peer host, peer port and protocol tag are parts of it.

    \sa setUrl()
*/
QUrl QNetworkProxyQuery::url() const { return m_url; }

/*!
    Sets the URL of the query to \a url.
*/
void QNetworkProxyQuery::setUrl(const QUrl &url) { m_url = url; }

/*!
    Swaps this query with \a other.
*/
void QNetworkProxyQuery::swap(QNetworkProxyQuery &other) noexcept { std::swap(*this, other); }

/*!
    Returns \c true if this query and \a other have the same type, URL and local port.
*/
bool QNetworkProxyQuery::operator==(const QNetworkProxyQuery &other) const {
    return m_type == other.m_type && m_url == other.m_url && m_localPort == other.m_localPort;
}

/*!
    \class QNetworkProxy
    \brief The QNetworkProxy class describes a network proxy.

    A proxy carries the connections of an application through another host: an HTTP proxy, which forwards requests
    and tunnels other connections with \c CONNECT, or a SOCKS 5 proxy, which tunnels any TCP connection.
    QNetworkAccessManager uses the proxy set with QNetworkAccessManager::setProxy(), or the one the application
    proxy factory chooses:

    \code
    QNetworkAccessManager manager;
    manager.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "proxy.example.com", 3128));
    \endcode

    The user and password of the proxy are sent with Basic authentication to an HTTP proxy, and with the user name
    and password method of RFC 1929 to a SOCKS 5 proxy.

    \differences
    Only QNetworkAccessManager uses a proxy: QTcpSocket, QUdpSocket and QTcpServer have no \c setProxy() and always
    connect directly. QNetworkAccessManager tunnels through HttpProxy and Socks5Proxy; HttpCachingProxy forwards
    plain \c http requests only, and FtpCachingProxy is not used. The class is not implicitly shared.
    \enddifferences

    \sa QNetworkProxyFactory, QNetworkAccessManager::setProxy()
*/

/*!
    \enum QNetworkProxy::ProxyType

    The kind of proxy.

    \value DefaultProxy Use the application proxy, or what the application proxy factory chooses.
    \value Socks5Proxy A SOCKS 5 proxy (RFC 1928), which tunnels TCP connections.
    \value NoProxy No proxy: connect directly.
    \value HttpProxy An HTTP proxy that forwards requests and tunnels connections with \c CONNECT.
    \value HttpCachingProxy An HTTP proxy that only forwards requests, which it may answer from its cache.
    \value FtpCachingProxy An FTP proxy that only forwards requests.
*/

/*!
    \enum QNetworkProxy::Capability

    What a proxy can do. Each type has a default set, which setCapabilities() overrides.

    \value TunnelingCapability It can carry any TCP connection.
    \value ListeningCapability It can listen for incoming connections.
    \value UdpTunnelingCapability It can carry UDP datagrams.
    \value CachingCapability It may answer requests from a cache.
    \value HostNameLookupCapability It looks host names up itself, so they need not be resolved first.
    \value SctpTunnelingCapability It can carry SCTP associations.
    \value SctpListeningCapability It can listen for SCTP associations.
*/

/*!
    Constructs a DefaultProxy, which stands for the application proxy.
*/
QNetworkProxy::QNetworkProxy() : m_capabilities(defaultCapabilities(DefaultProxy)) {}

/*!
    Constructs a proxy of the given \a type at \a hostName and \a port, with the \a user and \a password that it
    asks for.
*/
QNetworkProxy::QNetworkProxy(ProxyType type, const QString &hostName, quint16 port, const QString &user,
                             const QString &password)
    : m_type(type), m_capabilities(defaultCapabilities(type)), m_host(hostName), m_port(port), m_user(user),
      m_password(password) {}

/*!
    Returns the type of the proxy.

    \sa setType()
*/
QNetworkProxy::ProxyType QNetworkProxy::type() const { return m_type; }

/*!
    Sets the type of the proxy to \a type, and its capabilities to the default ones of that type.
*/
void QNetworkProxy::setType(ProxyType type) {
    m_type = type;
    m_capabilities = defaultCapabilities(type);
}

/*!
    Returns the capabilities of the proxy.

    \sa setCapabilities()
*/
QNetworkProxy::Capabilities QNetworkProxy::capabilities() const { return m_capabilities; }

/*!
    Sets the capabilities of the proxy to \a capabilities.
*/
void QNetworkProxy::setCapabilities(Capabilities capabilities) { m_capabilities = capabilities; }

/*!
    Returns \c true if the proxy may answer requests from its cache.
*/
bool QNetworkProxy::isCachingProxy() const {
    return m_type != NoProxy && m_type != DefaultProxy && m_capabilities.testFlag(CachingCapability);
}

/*!
    Returns \c true if the proxy can carry any connection unchanged.
*/
bool QNetworkProxy::isTransparentProxy() const {
    return m_type != NoProxy && m_type != DefaultProxy && m_capabilities.testFlag(TunnelingCapability);
}

/*!
    Returns the user name for the proxy.

    \sa setUser()
*/
QString QNetworkProxy::user() const { return m_user; }

/*!
    Sets the user name for the proxy to \a user.
*/
void QNetworkProxy::setUser(const QString &user) { m_user = user; }

/*!
    Returns the password for the proxy.

    \sa setPassword()
*/
QString QNetworkProxy::password() const { return m_password; }

/*!
    Sets the password for the proxy to \a password.
*/
void QNetworkProxy::setPassword(const QString &password) { m_password = password; }

/*!
    Returns the host name of the proxy.

    \sa setHostName()
*/
QString QNetworkProxy::hostName() const { return m_host; }

/*!
    Sets the host name of the proxy to \a hostName.
*/
void QNetworkProxy::setHostName(const QString &hostName) { m_host = hostName; }

/*!
    Returns the port of the proxy.

    \sa setPort()
*/
quint16 QNetworkProxy::port() const { return m_port; }

/*!
    Sets the port of the proxy to \a port.
*/
void QNetworkProxy::setPort(quint16 port) { m_port = port; }

/*!
    Returns the value of the known \a header sent to an HTTP proxy, typed as QNetworkRequest::header() types it.

    \sa setHeader()
*/
QVariant QNetworkProxy::header(QNetworkRequest::KnownHeaders header) const {
    const QByteArray name = QtPrivate::networkHeaderName(header);
    return hasRawHeader(name) ? QtPrivate::networkHeaderValue(header, rawHeader(name)) : QVariant();
}

/*!
    Sets the known \a header sent to an HTTP proxy to \a value. An invalid \a value removes it.

    \sa header()
*/
void QNetworkProxy::setHeader(QNetworkRequest::KnownHeaders header, const QVariant &value) {
    setRawHeader(QtPrivate::networkHeaderName(header), QtPrivate::networkHeaderBytes(header, value));
}

/*!
    Returns \c true if the header \a headerName is set for an HTTP proxy.
*/
bool QNetworkProxy::hasRawHeader(const QByteArray &headerName) const {
    for (const auto &h : m_headers) {
        if (QtPrivate::networkSameHeaderName(h.first, headerName))
            return true;
    }
    return false;
}

/*!
    Returns the names of the headers set for an HTTP proxy.
*/
QList<QByteArray> QNetworkProxy::rawHeaderList() const {
    QList<QByteArray> names;
    for (const auto &h : m_headers)
        names.append(h.first);
    return names;
}

/*!
    Returns the value of the header \a headerName set for an HTTP proxy, or an empty array.
*/
QByteArray QNetworkProxy::rawHeader(const QByteArray &headerName) const {
    for (const auto &h : m_headers) {
        if (QtPrivate::networkSameHeaderName(h.first, headerName))
            return h.second;
    }
    return QByteArray();
}

/*!
    Sets the header \a headerName, which goes to an HTTP proxy with each request and \c CONNECT, to \a headerValue.
    An empty value removes it.
*/
void QNetworkProxy::setRawHeader(const QByteArray &headerName, const QByteArray &headerValue) {
    for (qsizetype i = 0; i < m_headers.size(); ++i) {
        if (QtPrivate::networkSameHeaderName(m_headers.at(i).first, headerName)) {
            m_headers.removeAt(i);
            break;
        }
    }
    if (!headerValue.isEmpty())
        m_headers.append({headerName, headerValue});
}

/*!
    Sets the proxy that a DefaultProxy stands for to \a proxy. It replaces the application proxy factory, which is
    deleted.

    \sa applicationProxy(), QNetworkProxyFactory::setApplicationProxyFactory()
*/
void QNetworkProxy::setApplicationProxy(const QNetworkProxy &proxy) {
    ProxyGlobals &g = globals();
    std::unique_ptr<QNetworkProxyFactory> old;
    {
        std::lock_guard<std::recursive_mutex> locker(g.lock);
        g.applicationProxy = proxy.type() == DefaultProxy ? QNetworkProxy(NoProxy) : proxy;
        old = std::move(g.factory);
        g.useSystem = false;
    }
}

/*!
    Returns the proxy that a DefaultProxy stands for: the one set with setApplicationProxy(), or NoProxy.
*/
QNetworkProxy QNetworkProxy::applicationProxy() {
    ProxyGlobals &g = globals();
    std::lock_guard<std::recursive_mutex> locker(g.lock);
    return g.applicationProxy;
}

/*!
    Swaps this proxy with \a other.
*/
void QNetworkProxy::swap(QNetworkProxy &other) noexcept { std::swap(*this, other); }

/*!
    Returns \c true if this proxy and \a other have the same type, capabilities, host, port, user and password.
*/
bool QNetworkProxy::operator==(const QNetworkProxy &other) const {
    return m_type == other.m_type && m_capabilities == other.m_capabilities && m_host == other.m_host &&
           m_port == other.m_port && m_user == other.m_user && m_password == other.m_password;
}

/*!
    \class QNetworkProxyFactory
    \brief The QNetworkProxyFactory class chooses the proxies for each connection.

    Subclass it and reimplement queryProxy() to choose a proxy per request, then install it for the whole
    application with setApplicationProxyFactory(), or for one manager with QNetworkAccessManager::setProxyFactory():

    \code
    class OfficeProxy : public QNetworkProxyFactory {
    public:
        QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override {
            if (query.peerHostName().endsWith(".internal"))
                return {QNetworkProxy(QNetworkProxy::NoProxy)};
            return {QNetworkProxy(QNetworkProxy::HttpProxy, "proxy.example.com", 3128)};
        }
    };
    QNetworkProxyFactory::setApplicationProxyFactory(new OfficeProxy);
    \endcode

    The first proxy of the list that can carry the connection is used.

    \differences
    systemProxyForQuery() reads the \c http_proxy, \c https_proxy, \c all_proxy and \c no_proxy environment
    variables (also in upper case, except \c HTTP_PROXY) on every platform; it does not read the desktop's or the
    operating system's proxy settings, or proxy auto-configuration scripts.
    \enddifferences

    \sa QNetworkProxy, QNetworkProxyQuery
*/

/*!
    Constructs a proxy factory.
*/
QNetworkProxyFactory::QNetworkProxyFactory() = default;

/*!
    Destroys the factory. Do not destroy the application proxy factory yourself: setApplicationProxyFactory() owns
    it.
*/
QNetworkProxyFactory::~QNetworkProxyFactory() = default;

/*!
    \fn QList<QNetworkProxy> QNetworkProxyFactory::queryProxy(const QNetworkProxyQuery &query)

    Returns the proxies to try for the connection that \a query describes, in order. Return a list holding NoProxy
    to connect directly.
*/

/*!
    Returns \c true if the system's proxy settings are used when no application proxy factory is set.

    \sa setUseSystemConfiguration()
*/
bool QNetworkProxyFactory::usesSystemConfiguration() {
    ProxyGlobals &g = globals();
    std::lock_guard<std::recursive_mutex> locker(g.lock);
    return g.useSystem;
}

/*!
    Sets whether proxyForQuery() uses systemProxyForQuery() when no application proxy factory is set to \a enable.
    Enabling it deletes the application proxy factory.
*/
void QNetworkProxyFactory::setUseSystemConfiguration(bool enable) {
    ProxyGlobals &g = globals();
    std::unique_ptr<QNetworkProxyFactory> old;
    {
        std::lock_guard<std::recursive_mutex> locker(g.lock);
        g.useSystem = enable;
        if (enable)
            old = std::move(g.factory);
    }
}

/*!
    Installs \a factory for the whole application, taking ownership of it; the previous factory is deleted. A null
    \a factory removes it.

    \sa proxyForQuery()
*/
void QNetworkProxyFactory::setApplicationProxyFactory(QNetworkProxyFactory *factory) {
    ProxyGlobals &g = globals();
    std::unique_ptr<QNetworkProxyFactory> old;
    {
        std::lock_guard<std::recursive_mutex> locker(g.lock);
        if (g.factory.get() == factory)
            return;
        old = std::move(g.factory);
        g.factory.reset(factory);
        if (factory)
            g.useSystem = false;
    }
}

/*!
    Returns the proxies to use for \a query: what the application proxy factory chooses, the system's proxy if
    setUseSystemConfiguration() enabled it, or else the application proxy. The list is never empty.
*/
QList<QNetworkProxy> QNetworkProxyFactory::proxyForQuery(const QNetworkProxyQuery &query) {
    ProxyGlobals &g = globals();
    QList<QNetworkProxy> proxies;
    bool system = false;
    {
        std::lock_guard<std::recursive_mutex> locker(g.lock);
        if (g.factory)
            proxies = g.factory->queryProxy(query);
        else if (g.useSystem)
            system = true;
        else
            proxies.append(g.applicationProxy);
    }
    if (system)
        proxies = systemProxyForQuery(query);
    if (proxies.isEmpty())
        proxies.append(QNetworkProxy(QNetworkProxy::NoProxy));
    return proxies;
}

/*!
    Returns the proxy that the environment asks for \a query: \c https_proxy for \c https URLs, \c http_proxy for
    \c http URLs, and \c all_proxy for anything else or when the specific one is unset, unless the host is listed in
    \c no_proxy. A setting may be written as \c{host:port}, \c{http://user:password@host:port} or
    \c{socks5://host:port}. Returns a list holding NoProxy when no proxy applies.
*/
QList<QNetworkProxy> QNetworkProxyFactory::systemProxyForQuery(const QNetworkProxyQuery &query) {
    const QString scheme = query.protocolTag().toLower();
    QString setting;
    if (query.queryType() == QNetworkProxyQuery::UrlRequest || query.queryType() == QNetworkProxyQuery::TcpSocket) {
        if (scheme == QStringLiteral("https") || scheme == QStringLiteral("wss"))
            setting = environment("https_proxy", "HTTPS_PROXY");
        else if (scheme == QStringLiteral("http") || scheme == QStringLiteral("ws"))
            setting = environment("http_proxy", nullptr); // not HTTP_PROXY, which CGI programs can be handed
        if (setting.isEmpty())
            setting = environment("all_proxy", "ALL_PROXY");
    }
    QNetworkProxy proxy = proxyFromSetting(setting);
    if (proxy.type() != QNetworkProxy::NoProxy) {
        const int port = query.peerPort() >= 0 ? query.peerPort() : defaultPortForScheme(scheme);
        if (excludedByNoProxy(environment("no_proxy", "NO_PROXY"), query.peerHostName(), port))
            proxy = QNetworkProxy(QNetworkProxy::NoProxy);
    }
    return {proxy};
}

// Writes the type, host and port of `proxy` to `debug`.
QDebug operator<<(QDebug debug, const QNetworkProxy &proxy) {
    static const char *const names[] = {"DefaultProxy", "Socks5Proxy",      "NoProxy",
                                        "HttpProxy",    "HttpCachingProxy", "FtpCachingProxy"};
    debug.nospace() << "QNetworkProxy(" << names[proxy.type()] << ' ' << proxy.hostName() << ':' << proxy.port() << ')';
    return debug.space();
}

// Writes the type and URL of `query` to `debug`.
QDebug operator<<(QDebug debug, const QNetworkProxyQuery &query) {
    debug.nospace() << "QNetworkProxyQuery(" << int(query.queryType()) << ' ' << query.url().toString() << ')';
    return debug.space();
}
