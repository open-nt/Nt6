// MIT License - see LICENSE
#include <QtCore/qdebug.h>
#include <QtNetwork/qhostaddress.h>
#include <QtNetwork/qnetworkcookie.h>

#include "qnetworkheaders_p.h"

#include <utility>

namespace {

bool isDelimiter(char c) {
    const auto u = static_cast<unsigned char>(c);
    return u == 0x09 || (u >= 0x20 && u <= 0x2F) || (u >= 0x3B && u <= 0x40) || (u >= 0x5B && u <= 0x60) ||
           (u >= 0x7B && u <= 0x7E);
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Reads 1 to `maxDigits` digits at the start of `token`, followed by nothing or a non-digit. Returns -1 if there are
// none.
int leadingNumber(const QByteArray &token, int minDigits, int maxDigits) {
    int digits = 0;
    int value = 0;
    while (digits < token.size() && isDigit(token.at(digits))) {
        if (digits == maxDigits)
            return -1;
        value = value * 10 + (token.at(digits) - '0');
        ++digits;
    }
    return digits >= minDigits ? value : -1;
}

// The cookie date algorithm of RFC 6265, section 5.1.1: lenient about order and separators, so that the dates that
// servers really send are understood.
QDateTime parseCookieDate(const QByteArray &text) {
    static const char *const months[] = {"jan", "feb", "mar", "apr", "may", "jun",
                                         "jul", "aug", "sep", "oct", "nov", "dec"};
    QList<QByteArray> tokens;
    QByteArray current;
    for (char c : text) {
        if (isDelimiter(c)) {
            if (!current.isEmpty())
                tokens.append(current);
            current.clear();
        } else {
            current.append(c);
        }
    }
    if (!current.isEmpty())
        tokens.append(current);

    bool haveTime = false, haveDay = false, haveMonth = false, haveYear = false;
    int hour = 0, minute = 0, second = 0, day = 0, month = 0, year = 0;
    for (const QByteArray &token : std::as_const(tokens)) {
        if (!haveTime) {
            const QList<QByteArray> hms = token.split(':');
            if (hms.size() == 3) {
                const int h = leadingNumber(hms.at(0), 1, 2);
                const int m = leadingNumber(hms.at(1), 1, 2);
                const int s = leadingNumber(hms.at(2), 1, 2);
                if (h >= 0 && m >= 0 && s >= 0) {
                    haveTime = true;
                    hour = h;
                    minute = m;
                    second = s;
                    continue;
                }
            }
        }
        if (!haveDay) {
            const int d = leadingNumber(token, 1, 2);
            if (d >= 0) {
                haveDay = true;
                day = d;
                continue;
            }
        }
        if (!haveMonth && token.size() >= 3) {
            const QByteArray prefix = token.left(3).toLower();
            int found = 0;
            for (int i = 0; i < 12 && !found; ++i) {
                if (prefix == months[i])
                    found = i + 1;
            }
            if (found) {
                haveMonth = true;
                month = found;
                continue;
            }
        }
        if (!haveYear) {
            const int y = leadingNumber(token, 2, 4);
            if (y >= 0) {
                haveYear = true;
                year = y;
                continue;
            }
        }
    }
    if (haveYear && year >= 70 && year <= 99)
        year += 1900;
    else if (haveYear && year >= 0 && year <= 69)
        year += 2000;
    if (!haveTime || !haveDay || !haveMonth || !haveYear || year < 1601 || day < 1 || day > 31 || hour > 23 ||
        minute > 59 || second > 59)
        return QDateTime();
    const QDate date(year, month, day);
    if (!date.isValid())
        return QDateTime();
    return QDateTime(date, QTime(hour, minute, second), Qt::UTC);
}

// The default path of RFC 6265, section 5.1.4: the directory of the request path.
QString defaultPath(const QUrl &url) {
    const QString path = url.path();
    if (!path.startsWith(QChar(u'/')))
        return QStringLiteral("/");
    const qsizetype slash = path.lastIndexOf(QChar(u'/'));
    return slash <= 0 ? QStringLiteral("/") : path.left(slash);
}

} // namespace

/*!
    \class QNetworkCookie
    \brief The QNetworkCookie class holds one HTTP cookie.

    Cookies are small pieces of data that a server asks a client to store and send back with later requests to it, as
    described by RFC 6265. A server sets them with the \c Set-Cookie header, which parseCookies() reads, and the
    client sends them back in the \c Cookie header, which toRawForm() writes with NameAndValueOnly:

    \code
    const QList<QNetworkCookie> cookies =
        QNetworkCookie::parseCookies("session=abc123; Path=/; Secure; HttpOnly; SameSite=Lax");
    qDebug() << cookies.first().name() << cookies.first().isSecure();
    \endcode

    A QNetworkAccessManager stores the cookies of responses in its QNetworkCookieJar, which decides which of them
    go back with each request.

    \differences
    The class is not implicitly shared. parseCookies() takes a QByteArray rather than a QByteArrayView. A cookie
    pair without an equals sign is ignored, as RFC 6265 asks. Domain names are not converted to or from their ASCII
    (punycode) form.
    \enddifferences

    \sa QNetworkCookieJar, QNetworkAccessManager::setCookieJar()
*/

/*!
    \enum QNetworkCookie::RawForm

    The form that toRawForm() writes.

    \value NameAndValueOnly Only \c{name=value}, as the \c Cookie request header carries it.
    \value Full The whole cookie with its attributes, as the \c Set-Cookie response header carries it.
*/

/*!
    \enum QNetworkCookie::SameSite

    The \c SameSite attribute, which says whether a browser sends the cookie with requests that other sites start.

    \value Default No \c SameSite attribute.
    \value None \c{SameSite=None}: sent with cross-site requests too.
    \value Lax \c{SameSite=Lax}: sent with top-level navigations from other sites.
    \value Strict \c{SameSite=Strict}: sent only with requests from the same site.
*/

/*!
    Constructs a cookie named \a name with the given \a value. It has no domain, no path and no expiration date,
    which makes it a session cookie.
*/
QNetworkCookie::QNetworkCookie(const QByteArray &name, const QByteArray &value) : m_name(name), m_value(value) {}

/*!
    Returns \c true if the cookie is only sent over encrypted connections.

    \sa setSecure()
*/
bool QNetworkCookie::isSecure() const { return m_secure; }

/*!
    Sets whether the cookie is only sent over encrypted connections to \a enable.

    \sa isSecure()
*/
void QNetworkCookie::setSecure(bool enable) { m_secure = enable; }

/*!
    Returns \c true if the cookie is hidden from scripts (the \c HttpOnly attribute). It is still sent with HTTP
    requests.

    \sa setHttpOnly()
*/
bool QNetworkCookie::isHttpOnly() const { return m_httpOnly; }

/*!
    Sets the \c HttpOnly attribute to \a enable.

    \sa isHttpOnly()
*/
void QNetworkCookie::setHttpOnly(bool enable) { m_httpOnly = enable; }

/*!
    Returns the \c SameSite attribute of the cookie.

    \sa setSameSitePolicy()
*/
QNetworkCookie::SameSite QNetworkCookie::sameSitePolicy() const { return m_sameSite; }

/*!
    Sets the \c SameSite attribute to \a sameSite.

    \sa sameSitePolicy()
*/
void QNetworkCookie::setSameSitePolicy(SameSite sameSite) { m_sameSite = sameSite; }

/*!
    Returns \c true if the cookie has no expiration date, so that it lasts until the application ends.

    \sa expirationDate()
*/
bool QNetworkCookie::isSessionCookie() const { return !m_expires.isValid(); }

/*!
    Returns the date after which the cookie is discarded, or an invalid date for a session cookie.

    \sa setExpirationDate(), isSessionCookie()
*/
QDateTime QNetworkCookie::expirationDate() const { return m_expires; }

/*!
    Sets the expiration date of the cookie to \a date. An invalid \a date makes it a session cookie.

    \sa expirationDate()
*/
void QNetworkCookie::setExpirationDate(const QDateTime &date) { m_expires = date; }

/*!
    Returns the domain of the cookie. A domain that starts with a dot matches that domain and all of its
    subdomains; one without matches that host only.

    \sa setDomain(), normalize()
*/
QString QNetworkCookie::domain() const { return m_domain; }

/*!
    Sets the domain of the cookie to \a domain.

    \sa domain()
*/
void QNetworkCookie::setDomain(const QString &domain) { m_domain = domain; }

/*!
    Returns the path of the cookie: it is sent with requests whose path is this path or below it.

    \sa setPath()
*/
QString QNetworkCookie::path() const { return m_path; }

/*!
    Sets the path of the cookie to \a path.

    \sa path()
*/
void QNetworkCookie::setPath(const QString &path) { m_path = path; }

/*!
    Returns the name of the cookie.

    \sa setName(), value()
*/
QByteArray QNetworkCookie::name() const { return m_name; }

/*!
    Sets the name of the cookie to \a cookieName.

    \sa name()
*/
void QNetworkCookie::setName(const QByteArray &cookieName) { m_name = cookieName; }

/*!
    Returns the value of the cookie, as the server sent it.

    \sa setValue(), name()
*/
QByteArray QNetworkCookie::value() const { return m_value; }

/*!
    Sets the value of the cookie to \a value.

    \sa value()
*/
void QNetworkCookie::setValue(const QByteArray &value) { m_value = value; }

/*!
    Returns the cookie in the given \a form: \c{name=value} for NameAndValueOnly, or that followed by its attributes
    for Full, which parseCookies() reads back.
*/
QByteArray QNetworkCookie::toRawForm(RawForm form) const {
    QByteArray out = m_name + '=' + m_value;
    if (form == NameAndValueOnly)
        return out;
    if (m_secure)
        out += "; secure";
    if (m_httpOnly)
        out += "; HttpOnly";
    switch (m_sameSite) {
    case SameSite::Default:
        break;
    case SameSite::None:
        out += "; SameSite=None";
        break;
    case SameSite::Lax:
        out += "; SameSite=Lax";
        break;
    case SameSite::Strict:
        out += "; SameSite=Strict";
        break;
    }
    if (m_expires.isValid())
        out += "; expires=" + QtPrivate::networkHttpDate(m_expires);
    if (!m_domain.isEmpty())
        out += "; domain=" + m_domain.toUtf8();
    if (!m_path.isEmpty())
        out += "; path=" + m_path.toUtf8();
    return out;
}

/*!
    Returns \c true if this cookie and \a other have the same name, domain and path, so that one replaces the other
    in a cookie jar.
*/
bool QNetworkCookie::hasSameIdentifier(const QNetworkCookie &other) const {
    return m_name == other.m_name && m_domain == other.m_domain && m_path == other.m_path;
}

/*!
    Completes the cookie as it would be stored for a response from \a url: a cookie without a domain gets the host
    of \a url, which it then matches alone, and one without a path gets the directory of the path of \a url. A domain
    that was given without a leading dot gets one, so that it matches subdomains as RFC 6265 says.
*/
void QNetworkCookie::normalize(const QUrl &url) {
    if (m_path.isEmpty())
        m_path = defaultPath(url);
    if (m_domain.isEmpty()) {
        m_domain = url.host();
    } else if (!m_domain.startsWith(QChar(u'.')) && QHostAddress(m_domain).isNull()) {
        m_domain.prepend(QChar(u'.'));
    }
}

/*!
    Parses \a cookieString, the value of one or more \c Set-Cookie headers separated by newlines, and returns the
    cookies it holds. A cookie that cannot be read is skipped. The \c Max-Age attribute takes precedence over
    \c Expires; a \c Max-Age of zero or less gives a date in the past, which deletes the cookie from a jar.

    \sa toRawForm()
*/
QList<QNetworkCookie> QNetworkCookie::parseCookies(const QByteArray &cookieString) {
    QList<QNetworkCookie> cookies;
    for (const QByteArray &line : cookieString.split('\n')) {
        const QList<QByteArray> parts = line.split(';');
        const QByteArray &pair = parts.first();
        const qsizetype eq = pair.indexOf('=');
        if (eq < 0)
            continue;
        QNetworkCookie cookie(pair.left(eq).trimmed(), pair.mid(eq + 1).trimmed());
        if (cookie.m_name.isEmpty() && cookie.m_value.isEmpty())
            continue;
        bool haveMaxAge = false;
        for (qsizetype i = 1; i < parts.size(); ++i) {
            const QByteArray &attribute = parts.at(i);
            const qsizetype aeq = attribute.indexOf('=');
            const QByteArray key = (aeq < 0 ? attribute : attribute.left(aeq)).trimmed().toLower();
            const QByteArray value = aeq < 0 ? QByteArray() : attribute.mid(aeq + 1).trimmed();
            if (key == "expires") {
                if (!haveMaxAge) {
                    const QDateTime date = parseCookieDate(value);
                    if (date.isValid())
                        cookie.m_expires = date;
                }
            } else if (key == "max-age") {
                bool ok = false;
                const qint64 seconds = value.toLongLong(&ok);
                if (ok && !value.isEmpty() && (isDigit(value.at(0)) || value.at(0) == '-')) {
                    haveMaxAge = true;
                    cookie.m_expires =
                        seconds <= 0 ? QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC)
                                     : QDateTime::currentDateTimeUtc().addSecs(qMin<qint64>(seconds, 400LL * 86400));
                }
            } else if (key == "domain") {
                QString domain = QString::fromUtf8(value).toLower();
                if (!domain.isEmpty()) {
                    if (!domain.startsWith(QChar(u'.')) && QHostAddress(domain).isNull())
                        domain.prepend(QChar(u'.'));
                    cookie.m_domain = domain;
                }
            } else if (key == "path") {
                if (value.startsWith('/'))
                    cookie.m_path = QString::fromUtf8(value);
            } else if (key == "secure") {
                cookie.m_secure = true;
            } else if (key == "httponly") {
                cookie.m_httpOnly = true;
            } else if (key == "samesite") {
                const QByteArray policy = value.toLower();
                if (policy == "none")
                    cookie.m_sameSite = SameSite::None;
                else if (policy == "lax")
                    cookie.m_sameSite = SameSite::Lax;
                else if (policy == "strict")
                    cookie.m_sameSite = SameSite::Strict;
            }
        }
        cookies.append(cookie);
    }
    return cookies;
}

/*!
    Swaps this cookie with \a other.
*/
void QNetworkCookie::swap(QNetworkCookie &other) noexcept { std::swap(*this, other); }

/*!
    Returns \c true if this cookie and \a other have the same name, value, attributes and expiration date.

    \sa hasSameIdentifier()
*/
bool QNetworkCookie::operator==(const QNetworkCookie &other) const {
    return m_name == other.m_name && m_value == other.m_value && m_domain == other.m_domain && m_path == other.m_path &&
           m_expires == other.m_expires && m_secure == other.m_secure && m_httpOnly == other.m_httpOnly &&
           m_sameSite == other.m_sameSite;
}

// Writes `cookie` in its full raw form to `debug`.
QDebug operator<<(QDebug debug, const QNetworkCookie &cookie) {
    debug.nospace() << "QNetworkCookie(" << cookie.toRawForm(QNetworkCookie::Full) << ')';
    return debug.space();
}
