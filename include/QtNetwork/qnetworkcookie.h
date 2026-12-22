// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>

class QDebug;

class QNetworkCookie {
public:
    enum RawForm { NameAndValueOnly, Full };
    enum class SameSite { Default, None, Lax, Strict };

    explicit QNetworkCookie(const QByteArray &name = QByteArray(), const QByteArray &value = QByteArray());

    bool isSecure() const;
    void setSecure(bool enable);
    bool isHttpOnly() const;
    void setHttpOnly(bool enable);
    SameSite sameSitePolicy() const;
    void setSameSitePolicy(SameSite sameSite);

    bool isSessionCookie() const;
    QDateTime expirationDate() const;
    void setExpirationDate(const QDateTime &date);

    QString domain() const;
    void setDomain(const QString &domain);
    QString path() const;
    void setPath(const QString &path);
    QByteArray name() const;
    void setName(const QByteArray &cookieName);
    QByteArray value() const;
    void setValue(const QByteArray &value);

    QByteArray toRawForm(RawForm form = Full) const;
    bool hasSameIdentifier(const QNetworkCookie &other) const;
    void normalize(const QUrl &url);

    static QList<QNetworkCookie> parseCookies(const QByteArray &cookieString);

    void swap(QNetworkCookie &other) noexcept;

    bool operator==(const QNetworkCookie &other) const;
    /*!
        Returns \c true if this cookie differs from \a other.
    */
    bool operator!=(const QNetworkCookie &other) const { return !(*this == other); }

private:
    QByteArray m_name;
    QByteArray m_value;
    QString m_domain;
    QString m_path;
    QDateTime m_expires;
    SameSite m_sameSite = SameSite::Default;
    bool m_secure = false;
    bool m_httpOnly = false;
};

QDebug operator<<(QDebug debug, const QNetworkCookie &cookie);

Q_DECLARE_METATYPE(QNetworkCookie)
Q_DECLARE_METATYPE(QList<QNetworkCookie>)
