// MIT License - see LICENSE

#include <QtNetwork/qhstspolicy.h>

/*!
    \class QHstsPolicy
    \inmodule QtNetwork
    \since 5.9
    \brief The QHstsPolicy class specifies that a host supports HTTP Strict Transport Security policy (HSTS).

    A policy says that requests to a host, and optionally to its subdomains,
    must use \c https until the policy expires (RFC 6797). QNetworkAccessManager
    learns policies from the \c Strict-Transport-Security header of \c https
    responses once strict transport security is enabled, and takes more with
    QNetworkAccessManager::addStrictTransportSecurityHosts().

    \code
    QNetworkAccessManager manager;
    manager.setStrictTransportSecurityEnabled(true);
    manager.addStrictTransportSecurityHosts(
        {QHstsPolicy(QDateTime::currentDateTimeUtc().addYears(1), QHstsPolicy::IncludeSubDomains, "example.com")});
    manager.get(QNetworkRequest(QUrl("http://www.example.com/"))); // sent as https://www.example.com/
    \endcode

    \differences
    None.
    \enddifferences

    \sa QNetworkAccessManager::setStrictTransportSecurityEnabled()
*/

/*!
    \fn QHstsPolicy::QHstsPolicy()
    Constructs an invalid policy: one with no host and no expiry.
*/

/*!
    \typedef QHstsPolicy::PolicyFlags
    The flags of a policy, a QFlags of PolicyFlag values.
*/

/*!
    Constructs a policy for \a host, parsed with \a mode, that expires at
    \a expiry and covers the subdomains of the host if \a flags contains
    IncludeSubDomains.
*/
QHstsPolicy::QHstsPolicy(const QDateTime &expiry, PolicyFlags flags, const QString &host, QUrl::ParsingMode mode)
    : m_expiry(expiry), m_subDomains(flags.testFlag(IncludeSubDomains)) {
    setHost(host, mode);
}

/*!
    Sets the host of the policy to \a host, parsed with \a mode. Only the
    host is used, without a port.

    \sa host()
*/
void QHstsPolicy::setHost(const QString &host, QUrl::ParsingMode mode) { m_host.setHost(host, mode); }

/*!
    Returns the host of the policy, formatted with \a options.

    \sa setHost()
*/
QString QHstsPolicy::host(QUrl::ComponentFormattingOptions options) const { return m_host.host(options); }

/*!
    Sets the time at which the policy expires to \a expiry.

    \sa expiry(), isExpired()
*/
void QHstsPolicy::setExpiry(const QDateTime &expiry) { m_expiry = expiry; }

/*!
    Returns the time at which the policy expires. An invalid time means
    that the policy has expired.

    \sa setExpiry()
*/
QDateTime QHstsPolicy::expiry() const { return m_expiry; }

/*!
    Sets whether the policy covers the subdomains of its host to \a include.

    \sa includesSubDomains()
*/
void QHstsPolicy::setIncludesSubDomains(bool include) { m_subDomains = include; }

/*!
    Returns \c true if the policy covers the subdomains of its host.

    \sa setIncludesSubDomains()
*/
bool QHstsPolicy::includesSubDomains() const { return m_subDomains; }

/*!
    Returns \c true if the policy has expired, or its expiry is invalid.

    \sa expiry()
*/
bool QHstsPolicy::isExpired() const { return !m_expiry.isValid() || m_expiry <= QDateTime::currentDateTimeUtc(); }
