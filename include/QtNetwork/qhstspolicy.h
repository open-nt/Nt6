// MIT License - see LICENSE
#pragma once

#include <QtCore/qdatetime.h>
#include <QtCore/qflags.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>

#include <utility>

class QHstsPolicy {
public:
    /*!
        \enum QHstsPolicy::PolicyFlag

        \value IncludeSubDomains The policy also covers the subdomains of the host.
    */
    enum PolicyFlag { IncludeSubDomains = 1 };
    Q_DECLARE_FLAGS(PolicyFlags, PolicyFlag)

    QHstsPolicy() = default;
    explicit QHstsPolicy(const QDateTime &expiry, PolicyFlags flags, const QString &host,
                         QUrl::ParsingMode mode = QUrl::DecodedMode);

    /*!
        Swaps this policy with \a other.
    */
    void swap(QHstsPolicy &other) noexcept {
        std::swap(m_host, other.m_host);
        std::swap(m_expiry, other.m_expiry);
        std::swap(m_subDomains, other.m_subDomains);
    }

    void setHost(const QString &host, QUrl::ParsingMode mode = QUrl::DecodedMode);
    QString host(QUrl::ComponentFormattingOptions options = QUrl::FullyDecoded) const;
    void setExpiry(const QDateTime &expiry);
    QDateTime expiry() const;
    void setIncludesSubDomains(bool include);
    bool includesSubDomains() const;
    bool isExpired() const;

    /*!
        Returns \c true if \a lhs and \a rhs have the same host, expiry and
        subdomain setting.
    */
    friend bool operator==(const QHstsPolicy &lhs, const QHstsPolicy &rhs) {
        return lhs.m_host == rhs.m_host && lhs.m_expiry == rhs.m_expiry && lhs.m_subDomains == rhs.m_subDomains;
    }
    /*!
        Returns \c true if \a lhs and \a rhs differ.
    */
    friend bool operator!=(const QHstsPolicy &lhs, const QHstsPolicy &rhs) { return !(lhs == rhs); }

private:
    QUrl m_host; // only the host part is used, so that the host is normalized as in a URL
    QDateTime m_expiry;
    bool m_subDomains = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QHstsPolicy::PolicyFlags)
