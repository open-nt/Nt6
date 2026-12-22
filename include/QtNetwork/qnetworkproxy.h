// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtNetwork/qhostaddress.h>
#include <QtNetwork/qnetworkrequest.h>

#include <utility>

class QDebug;

class QNetworkProxyQuery {
public:
    enum QueryType { TcpSocket, UdpSocket, SctpSocket, TcpServer = 100, UrlRequest, SctpServer };

    QNetworkProxyQuery();
    explicit QNetworkProxyQuery(const QUrl &requestUrl, QueryType queryType = UrlRequest);
    QNetworkProxyQuery(const QString &hostname, int port, const QString &protocolTag = QString(),
                       QueryType queryType = TcpSocket);
    explicit QNetworkProxyQuery(quint16 bindPort, const QString &protocolTag = QString(),
                                QueryType queryType = TcpServer);

    QueryType queryType() const;
    void setQueryType(QueryType type);
    int peerPort() const;
    void setPeerPort(int port);
    QString peerHostName() const;
    void setPeerHostName(const QString &hostname);
    int localPort() const;
    void setLocalPort(int port);
    QString protocolTag() const;
    void setProtocolTag(const QString &protocolTag);
    QUrl url() const;
    void setUrl(const QUrl &url);

    void swap(QNetworkProxyQuery &other) noexcept;
    bool operator==(const QNetworkProxyQuery &other) const;
    /*!
        Returns \c true if this query differs from \a other.
    */
    bool operator!=(const QNetworkProxyQuery &other) const { return !(*this == other); }

private:
    QueryType m_type = TcpSocket;
    QUrl m_url;
    int m_localPort = -1;
};

class QNetworkProxy {
public:
    enum ProxyType { DefaultProxy, Socks5Proxy, NoProxy, HttpProxy, HttpCachingProxy, FtpCachingProxy };
    enum Capability {
        TunnelingCapability = 0x0001,
        ListeningCapability = 0x0002,
        UdpTunnelingCapability = 0x0004,
        CachingCapability = 0x0008,
        HostNameLookupCapability = 0x0010,
        SctpTunnelingCapability = 0x00020,
        SctpListeningCapability = 0x00040
    };
    Q_DECLARE_FLAGS(Capabilities, Capability)

    QNetworkProxy();
    QNetworkProxy(ProxyType type, const QString &hostName = QString(), quint16 port = 0,
                  const QString &user = QString(), const QString &password = QString());

    ProxyType type() const;
    void setType(ProxyType type);
    Capabilities capabilities() const;
    void setCapabilities(Capabilities capabilities);
    bool isCachingProxy() const;
    bool isTransparentProxy() const;

    QString user() const;
    void setUser(const QString &user);
    QString password() const;
    void setPassword(const QString &password);
    QString hostName() const;
    void setHostName(const QString &hostName);
    quint16 port() const;
    void setPort(quint16 port);

    QVariant header(QNetworkRequest::KnownHeaders header) const;
    void setHeader(QNetworkRequest::KnownHeaders header, const QVariant &value);
    bool hasRawHeader(const QByteArray &headerName) const;
    QList<QByteArray> rawHeaderList() const;
    QByteArray rawHeader(const QByteArray &headerName) const;
    void setRawHeader(const QByteArray &headerName, const QByteArray &headerValue);

    static void setApplicationProxy(const QNetworkProxy &proxy);
    static QNetworkProxy applicationProxy();

    void swap(QNetworkProxy &other) noexcept;
    bool operator==(const QNetworkProxy &other) const;
    /*!
        Returns \c true if this proxy differs from \a other.
    */
    bool operator!=(const QNetworkProxy &other) const { return !(*this == other); }

private:
    ProxyType m_type = DefaultProxy;
    Capabilities m_capabilities;
    QString m_host;
    quint16 m_port = 0;
    QString m_user;
    QString m_password;
    QList<std::pair<QByteArray, QByteArray>> m_headers;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QNetworkProxy::Capabilities)

class QNetworkProxyFactory {
public:
    QNetworkProxyFactory();
    virtual ~QNetworkProxyFactory();
    QNetworkProxyFactory(const QNetworkProxyFactory &) = delete;
    QNetworkProxyFactory &operator=(const QNetworkProxyFactory &) = delete;

    virtual QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query = QNetworkProxyQuery()) = 0;

    static bool usesSystemConfiguration();
    static void setUseSystemConfiguration(bool enable);
    static void setApplicationProxyFactory(QNetworkProxyFactory *factory);
    static QList<QNetworkProxy> proxyForQuery(const QNetworkProxyQuery &query);
    static QList<QNetworkProxy> systemProxyForQuery(const QNetworkProxyQuery &query = QNetworkProxyQuery());
};

QDebug operator<<(QDebug debug, const QNetworkProxy &proxy);
QDebug operator<<(QDebug debug, const QNetworkProxyQuery &query);

Q_DECLARE_METATYPE(QNetworkProxy)
