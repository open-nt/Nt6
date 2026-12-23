// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtNetwork/qhttp1configuration.h>
#include <QtNetwork/qhttp2configuration.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslconfiguration.h>
#endif

#include <chrono>
#include <utility>

namespace QtPrivate {
class HttpReply;
}

class QNetworkRequest {
public:
    enum KnownHeaders {
        ContentTypeHeader,
        ContentLengthHeader,
        LocationHeader,
        LastModifiedHeader,
        CookieHeader,
        SetCookieHeader,
        ContentDispositionHeader,
        UserAgentHeader,
        ServerHeader,
        IfModifiedSinceHeader,
        ETagHeader,
        IfMatchHeader,
        IfNoneMatchHeader
    };
    enum RedirectPolicy { ManualRedirectPolicy, NoLessSafeRedirectPolicy, SameOriginRedirectPolicy };
    enum CacheLoadControl { AlwaysNetwork, PreferNetwork, PreferCache, AlwaysCache };
    enum LoadControl { Automatic = 0, Manual };
    enum TransferTimeoutConstant { DefaultTransferTimeoutConstant = 30000 };
    static constexpr std::chrono::milliseconds DefaultTransferTimeout =
        std::chrono::milliseconds(DefaultTransferTimeoutConstant);
    enum Attribute {
        HttpStatusCodeAttribute,
        HttpReasonPhraseAttribute,
        RedirectionTargetAttribute,
        ConnectionEncryptedAttribute,
        CacheLoadControlAttribute,
        CacheSaveControlAttribute,
        SourceIsFromCacheAttribute,
        DoNotBufferUploadDataAttribute,
        HttpPipeliningAllowedAttribute,
        HttpPipeliningWasUsedAttribute,
        CustomVerbAttribute,
        CookieLoadControlAttribute,
        AuthenticationReuseAttribute,
        CookieSaveControlAttribute,
        MaximumDownloadBufferSizeAttribute,
        DownloadBufferAttribute,
        SynchronousRequestAttribute,
        BackgroundRequestAttribute,
        EmitAllUploadProgressSignalsAttribute,
        Http2AllowedAttribute,
        Http2WasUsedAttribute,
        OriginalContentLengthAttribute,
        RedirectPolicyAttribute,
        Http2DirectAttribute,
        ResourceTypeAttribute,
        AutoDeleteReplyOnFinishAttribute,
        ConnectionCacheExpiryTimeoutSecondsAttribute,
        Http2CleartextAllowedAttribute,
        UseCredentialsAttribute,
        User = 1000,
        UserMax = 32767
    };

    QNetworkRequest() = default;
    explicit QNetworkRequest(const QUrl &url);

    QUrl url() const;
    void setUrl(const QUrl &url);
    QVariant header(KnownHeaders header) const;
    void setHeader(KnownHeaders header, const QVariant &value);
    bool hasRawHeader(const QByteArray &headerName) const;
    QList<QByteArray> rawHeaderList() const;
    QByteArray rawHeader(const QByteArray &headerName) const;
    void setRawHeader(const QByteArray &headerName, const QByteArray &headerValue);
    QVariant attribute(Attribute code, const QVariant &defaultValue = QVariant()) const;
    void setAttribute(Attribute code, const QVariant &value);
    RedirectPolicy redirectPolicy() const;
    void setRedirectPolicy(RedirectPolicy policy);
    int maximumRedirectsAllowed() const;
    void setMaximumRedirectsAllowed(int maximumRedirectsAllowed);
    int transferTimeout() const;
    void setTransferTimeout(int timeout);
    std::chrono::milliseconds transferTimeoutAsDuration() const;
    void setTransferTimeout(std::chrono::milliseconds duration = DefaultTransferTimeout);
    QHttp1Configuration http1Configuration() const;
    void setHttp1Configuration(const QHttp1Configuration &configuration);
    QHttp2Configuration http2Configuration() const;
    void setHttp2Configuration(const QHttp2Configuration &configuration);
#ifndef QT_NO_SSL
    QSslConfiguration sslConfiguration() const;
    void setSslConfiguration(const QSslConfiguration &configuration);
#endif

    friend bool operator==(const QNetworkRequest &a, const QNetworkRequest &b) {
        return a.m_url == b.m_url && a.m_headers == b.m_headers && a.m_attributes == b.m_attributes;
    }
    friend bool operator!=(const QNetworkRequest &a, const QNetworkRequest &b) { return !(a == b); }

private:
    friend class QtPrivate::HttpReply;
    QUrl m_url;
    QList<std::pair<QByteArray, QByteArray>> m_headers;
    QList<std::pair<int, QVariant>> m_attributes;
    RedirectPolicy m_policy = NoLessSafeRedirectPolicy;
    bool m_policySet = false; // set with setRedirectPolicy(), else the manager's policy applies
    int m_maxRedirects = 50;
    int m_timeout = 0;
    QHttp1Configuration m_http1Configuration;
    QHttp2Configuration m_http2Configuration;
#ifndef QT_NO_SSL
    QSslConfiguration m_sslConfiguration = QSslConfiguration::defaultConfiguration();
#endif
};
