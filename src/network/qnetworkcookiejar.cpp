// MIT License - see LICENSE
#include <QtNetwork/qhostaddress.h>
#include <QtNetwork/qnetworkcookiejar.h>

#include <algorithm>

namespace {

bool isSecureScheme(const QUrl &url) {
    const QString scheme = url.scheme().toLower();
    return scheme == QStringLiteral("https") || scheme == QStringLiteral("wss");
}

// Hosts that a secure cookie may come from over plain HTTP: this computer.
bool isLocalHost(const QString &host) {
    if (host == QStringLiteral("localhost") || host.endsWith(QStringLiteral(".localhost")))
        return true;
    const QHostAddress address(host);
    return !address.isNull() && address.isLoopback();
}

bool domainMatches(const QString &cookieDomain, const QString &host) {
    if (cookieDomain.startsWith(QChar(u'.')))
        return host == cookieDomain.mid(1) || host.endsWith(cookieDomain);
    return host == cookieDomain;
}

bool pathMatches(const QString &cookiePath, const QString &requestPath) {
    if (cookiePath.isEmpty() || requestPath == cookiePath)
        return true;
    return requestPath.startsWith(cookiePath) &&
           (cookiePath.endsWith(QChar(u'/')) || requestPath.at(cookiePath.size()) == QChar(u'/'));
}

bool isExpired(const QNetworkCookie &cookie, const QDateTime &now) {
    return !cookie.isSessionCookie() && cookie.expirationDate() <= now;
}

} // namespace

/*!
    \class QNetworkCookieJar
    \brief The QNetworkCookieJar class keeps the cookies of a QNetworkAccessManager.

    A QNetworkAccessManager stores the cookies that responses set in its jar with setCookiesFromUrl(), and asks the
    jar with cookiesForUrl() which cookies go with each request. The default jar keeps the cookies in memory for as
    long as it lives and follows the rules of RFC 6265: a cookie is sent back only to the host or domain that set
    it, below its path, before it expires and, if it is secure, only over \c https.

    To keep cookies between runs, subclass it and save allCookies() when the application ends, then restore them
    with setAllCookies():

    \code
    class SavedJar : public QNetworkCookieJar {
    public:
        QList<QNetworkCookie> cookies() const { return allCookies(); }
        void restore(const QList<QNetworkCookie> &list) { setAllCookies(list); }
    };
    \endcode

    \differences
    There is no public suffix list: a cookie set for a domain of a single label, such as \c{.com}, is refused, but one
    set for a registry such as \c{.co.uk} is accepted. A secure cookie is accepted over plain HTTP only from this
    computer (\c localhost and loopback addresses). Expired cookies are dropped when they are replaced or deleted,
    not on a timer.
    \enddifferences

    \sa QNetworkCookie, QNetworkAccessManager::setCookieJar()
*/

/*!
    Constructs an empty cookie jar with the given \a parent.
*/
QNetworkCookieJar::QNetworkCookieJar(QObject *parent) : QObject(parent) {}

/*!
    Destroys the jar and the cookies in it.
*/
QNetworkCookieJar::~QNetworkCookieJar() = default;

/*!
    Returns the cookies to send with a request to \a url: those whose domain and path match it, that have not
    expired and, for secure cookies, only if \a url is \c https or \c wss. Cookies with longer paths come first, as
    RFC 6265 asks.

    \sa setCookiesFromUrl()
*/
QList<QNetworkCookie> QNetworkCookieJar::cookiesForUrl(const QUrl &url) const {
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString host = url.host().toLower();
    QString path = url.path();
    if (path.isEmpty())
        path = QStringLiteral("/");
    const bool secure = isSecureScheme(url);
    QList<QNetworkCookie> result;
    for (const QNetworkCookie &cookie : m_cookies) {
        if (isExpired(cookie, now) || (cookie.isSecure() && !secure))
            continue;
        if (!domainMatches(cookie.domain().toLower(), host) || !pathMatches(cookie.path(), path))
            continue;
        result.append(cookie);
    }
    std::stable_sort(result.begin(), result.end(), [](const QNetworkCookie &a, const QNetworkCookie &b) {
        return a.path().size() > b.path().size();
    });
    return result;
}

/*!
    Stores the cookies of \a cookieList that a response from \a url set. Each one is completed with
    QNetworkCookie::normalize() and checked with validateCookie(); one that has already expired deletes the cookie
    it names. Returns \c true if one or more cookies were stored.

    \sa cookiesForUrl()
*/
bool QNetworkCookieJar::setCookiesFromUrl(const QList<QNetworkCookie> &cookieList, const QUrl &url) {
    const QDateTime now = QDateTime::currentDateTimeUtc();
    bool stored = false;
    for (QNetworkCookie cookie : cookieList) {
        cookie.normalize(url);
        if (!validateCookie(cookie, url))
            continue;
        if (isExpired(cookie, now)) {
            deleteCookie(cookie);
            continue;
        }
        if (!updateCookie(cookie))
            insertCookie(cookie);
        stored = true;
    }
    return stored;
}

/*!
    Adds \a cookie to the jar. Returns \c false, and changes nothing, if the jar already has a cookie with the same
    name, domain and path.

    \sa updateCookie(), deleteCookie()
*/
bool QNetworkCookieJar::insertCookie(const QNetworkCookie &cookie) {
    for (const QNetworkCookie &c : std::as_const(m_cookies)) {
        if (c.hasSameIdentifier(cookie))
            return false;
    }
    m_cookies.append(cookie);
    return true;
}

/*!
    Replaces the cookie with the same name, domain and path as \a cookie. Returns \c false if the jar has none.

    \sa insertCookie()
*/
bool QNetworkCookieJar::updateCookie(const QNetworkCookie &cookie) {
    if (!deleteCookie(cookie))
        return false;
    m_cookies.append(cookie);
    return true;
}

/*!
    Removes the cookie with the same name, domain and path as \a cookie. Returns \c false if the jar has none.

    \sa insertCookie()
*/
bool QNetworkCookieJar::deleteCookie(const QNetworkCookie &cookie) {
    for (qsizetype i = 0; i < m_cookies.size(); ++i) {
        if (m_cookies.at(i).hasSameIdentifier(cookie)) {
            m_cookies.removeAt(i);
            return true;
        }
    }
    return false;
}

/*!
    Returns all the cookies in the jar, expired ones included, for a subclass that saves them.

    \sa setAllCookies()
*/
QList<QNetworkCookie> QNetworkCookieJar::allCookies() const { return m_cookies; }

/*!
    Replaces the cookies in the jar with \a cookieList, for a subclass that restores saved cookies. The cookies are
    not checked.

    \sa allCookies()
*/
void QNetworkCookieJar::setAllCookies(const QList<QNetworkCookie> &cookieList) { m_cookies = cookieList; }

/*!
    Returns \c true if \a cookie, already normalized, may be stored for a response from \a url: its domain must be
    the host of \a url or a domain above it with at least two labels, a domain cookie cannot come from an IP address,
    and a secure cookie must come over \c https (or from this computer).

    Reimplement it to apply a stricter policy.
*/
bool QNetworkCookieJar::validateCookie(const QNetworkCookie &cookie, const QUrl &url) const {
    const QString host = url.host().toLower();
    if (host.isEmpty())
        return false;
    const QString domain = cookie.domain().toLower();
    if (!domainMatches(domain, host))
        return false;
    if (domain.startsWith(QChar(u'.'))) {
        const QString bare = domain.mid(1);
        if (!QHostAddress(host).isNull() && bare != host)
            return false;
        if (!bare.contains(QChar(u'.')) && bare != host)
            return false; // a top-level domain
    }
    if (cookie.isSecure() && !isSecureScheme(url) && !isLocalHost(host))
        return false;
    return true;
}

#include "moc_qnetworkcookiejar.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
