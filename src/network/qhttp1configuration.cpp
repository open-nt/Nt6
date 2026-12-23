// MIT License - see LICENSE

#include <QtNetwork/qhttp1configuration.h>

/*!
    \class QHttp1Configuration
    \inmodule QtNetwork
    \since 6.5
    \brief The QHttp1Configuration class controls HTTP/1 parameters and settings.

    A configuration is set on a QNetworkRequest with
    QNetworkRequest::setHttp1Configuration().

    \code
    QHttp1Configuration h1;
    h1.setNumberOfConnectionsPerHost(2);
    QNetworkRequest request(QUrl("http://example.com/"));
    request.setHttp1Configuration(h1);
    \endcode

    \differences
    QNetworkAccessManager opens one connection for each HTTP/1.1 request and
    does not keep a pool of connections per host, so the number of connections
    per host is stored and compared but does not limit anything.
    \enddifferences

    \sa QNetworkRequest::setHttp1Configuration(), QHttp2Configuration
*/

/*!
    \fn QHttp1Configuration::QHttp1Configuration()
    Constructs a configuration with the default settings: six connections per
    host.
*/

/*!
    Sets the number of connections to a host to \a amount, which must be
    between 1 and 255; other values are ignored.

    \sa numberOfConnectionsPerHost()
*/
void QHttp1Configuration::setNumberOfConnectionsPerHost(qsizetype amount) {
    if (amount > 0 && amount <= 255)
        m_connections = amount;
}

/*!
    Returns the number of connections to a host. The default is \c 6.

    \sa setNumberOfConnectionsPerHost()
*/
qsizetype QHttp1Configuration::numberOfConnectionsPerHost() const { return m_connections; }
