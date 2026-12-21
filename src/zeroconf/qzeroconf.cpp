// MIT License - see LICENSE
#include <QtZeroConf/qzeroconf.h>

#include "qzeroconf_p.h"

#include <QtCore/qdebug.h>

/*!
    \module NtZeroConf
    \title Nt ZeroConf C++ Classes
    \brief Classes that find services on the local network, and publish them, with DNS-SD.
    \cmaketarget Nt::ZeroConf

    Nt ZeroConf finds the services that hosts of the local network announce with DNS service discovery (DNS-SD) over
    multicast DNS, known as Bonjour, Avahi or zero-configuration networking: SIP servers, printers, web interfaces
    and services of your own. QZeroConf browses for them and publishes services, and a QZeroConfService describes
    one. The API is that of the QtZeroConf library, which Qt does not include; the implementation is Nt's own.

    On Linux it uses the Avahi daemon, over Nt D-Bus.

    See \l{Using Nt ZeroConf} for a walk through.
*/

/*!
    \class QZeroConf
    \inmodule NtZeroConf
    \brief The QZeroConf class browses for services on the local network and publishes one.
    \since Nt 6.4

    To find services, connect serviceAdded() and serviceRemoved() and call startBrowser() with the type to look for:

    \code
    QZeroConf zeroConf;
    QObject::connect(&zeroConf, &QZeroConf::serviceAdded, [](const QZeroConfService &service) {
        qDebug() << service->name() << service->ip() << service->port();
    });
    zeroConf.startBrowser("_sip._udp");
    \endcode

    To publish one, add its TXT records and call startServicePublish():

    \code
    zeroConf.addServiceTxtRecord("path", "/status");
    zeroConf.startServicePublish("Bridge", "_http._tcp", "local", 8080);
    \endcode

    An object has at most one browser and publishes at most one service at a time; use one object for each more. Its
    functions do not wait for the network or the daemon: results arrive as signals, in the thread that the object
    lives in, which needs an event loop.

    If the Avahi daemon stops, serviceRemoved() is emitted for every service, and browsing and publishing go on by
    themselves once it is back.

    \differences
    Qt has no such class. It has the public functions and signals of \c QZeroConf in the QtZeroConf library, written
    anew for Nt; what follows is where they are known to differ. startBrowser() is one function with a default
    argument instead of two overloads, and publishExists() and browserExists() are \c const. serviceUpdated() is also
    emitted when the port, host name or TXT record of a service changes. Only Linux is supported, with the Avahi
    daemon.
    \enddifferences

    \sa QZeroConfServiceData, {Using Nt ZeroConf}
*/

/*!
    \enum QZeroConf::error_t

    What went wrong, as error() reports it.

    \value noError Nothing.
    \value serviceRegistrationFailed The service cannot be published: its name, type or TXT record is not valid, the
           object publishes one already, or the Avahi daemon is not there.
    \value serviceNameCollision The name of the service is taken on this network, and so are the alternatives that
           were tried.
    \value browserFailed Browsing failed: the type is not valid, the object is browsing already, or the Avahi daemon
           is not there.
*/

/*!
    Constructs an object with the given \a parent. It neither browses nor publishes yet.
*/
QZeroConf::QZeroConf(QObject *parent) : QObject(parent), d(std::make_unique<QZeroConfPrivate>(this)) {}

/*!
    Destroys the object. Browsing stops, and its service is no longer published.
*/
QZeroConf::~QZeroConf() = default;

/*!
    Publishes the service \a name of the given \a type, such as \c{"_http._tcp"}, that this host offers at \a port,
    in \a domain, which is \c{"local"} or empty for the default. It is announced on the network interface with the
    index \a interface, or on all of them if that is 0. The name is UTF-8 text of at most 63 bytes for people to read.

    servicePublished() is emitted once the service is on the network, and error() if it cannot be. If another host
    has a service of this name and type, the next free name is taken instead, such as "Bridge #2", and
    serviceNameChanged() reports it first.

    Only one service can be published at a time; if there is one, error() is emitted and it stays as it is.

    \sa stopServicePublish(), publishExists(), addServiceTxtRecord()
*/
void QZeroConf::startServicePublish(const char *name, const char *type, const char *domain, quint16 port,
                                    quint32 interface) {
    d->publish(QString::fromUtf8(name), QString::fromUtf8(type), QString::fromUtf8(domain), port, interface);
}

/*!
    Withdraws the service from the network. Its TXT records are kept for the next startServicePublish().

    \sa startServicePublish(), clearServiceTxtRecords()
*/
void QZeroConf::stopServicePublish() { d->unpublish(); }

/*!
    Returns \c true from startServicePublish() until stopServicePublish() or an error; otherwise returns \c false.
    The service may not be on the network yet: servicePublished() tells when it is.
*/
bool QZeroConf::publishExists() const { return d->publishing; }

/*!
    Looks for services of the given \a type, such as \c{"_sip._udp"}, and goes on until stopBrowser(). serviceAdded()
    is emitted for each that is found, those that are there already and those that appear later.

    \a protocol selects the addresses to look for: \c IPv4Protocol, \c IPv6Protocol or \c AnyIPProtocol for both, in
    which case serviceUpdated() is emitted when the second address of a service is known.

    An object has only one browser at a time; if it is browsing, error() is emitted and the browser stays as it is.

    \sa stopBrowser(), browserExists()
*/
void QZeroConf::startBrowser(const QString &type, QAbstractSocket::NetworkLayerProtocol protocol) {
    d->browse(type, protocol);
}

/*!
    Stops looking for services. serviceRemoved() is not emitted for the services that were found; they are reported
    anew after another startBrowser().
*/
void QZeroConf::stopBrowser() { d->stopBrowsing(); }

/*!
    Returns \c true from startBrowser() until stopBrowser() or an error; otherwise returns \c false.
*/
bool QZeroConf::browserExists() const { return d->browsing; }

/*!
    Adds a TXT record without a value, which says something by being there, to the service that is published next. A
    name is ASCII text without an equals sign: \a nameOnly.

    \sa clearServiceTxtRecords()
*/
void QZeroConf::addServiceTxtRecord(const QString &nameOnly) {
    const QByteArray record = nameOnly.toUtf8();
    if (record.isEmpty() || record.size() > 255 || record.contains('=')) {
        qWarning("QZeroConf::addServiceTxtRecord: \"%s\" is not a valid record", record.constData());
        return;
    }
    d->txtRecords.append(record);
}

/*!
    \overload
    Adds a TXT record that gives \a name the value \a value to the service that is published next. A service that is
    published already does not change. Both together are at most 254 bytes of UTF-8; a longer record is not added.
*/
void QZeroConf::addServiceTxtRecord(const QString &name, const QString &value) {
    const QByteArray key = name.toUtf8();
    const QByteArray record = key + '=' + value.toUtf8();
    if (key.isEmpty() || record.size() > 255 || key.contains('=')) {
        qWarning("QZeroConf::addServiceTxtRecord: \"%s\" is not a valid record", record.constData());
        return;
    }
    d->txtRecords.append(record);
}

/*!
    Removes the TXT records that addServiceTxtRecord() added, so that the next service starts without any. A service
    that is published already does not change.
*/
void QZeroConf::clearServiceTxtRecords() { d->txtRecords.clear(); }

/*!
    \fn void QZeroConf::servicePublished()

    This signal is emitted once the service of startServicePublish() is on the network.
*/

/*!
    \fn void QZeroConf::serviceNameChanged(const QString &newName)

    This signal is emitted when the service is published as \a newName, because its name was taken. That can also
    happen later, when the host joins a network that has a service of the same name.
*/

/*!
    \fn void QZeroConf::error(QZeroConf::error_t error)

    This signal is emitted when browsing or publishing failed or cannot start, for the reason \a error.
*/

/*!
    \fn void QZeroConf::serviceAdded(QZeroConfService service)

    This signal is emitted when \a service was found and its address is known. A service that is reached through
    several network interfaces is reported once for each, with a different QZeroConfServiceData::interfaceIndex().
*/

/*!
    \fn void QZeroConf::serviceUpdated(QZeroConfService service)

    This signal is emitted when the address, port, host name or TXT record of \a service changed, and when the
    address of its second protocol became known. \a service is the object that serviceAdded() reported.
*/

/*!
    \fn void QZeroConf::serviceRemoved(QZeroConfService service)

    This signal is emitted when \a service is no longer on the network. It is the object that serviceAdded()
    reported.
*/

// ---- QZeroConfServiceData ------------------------------------------------------------------

/*!
    \class QZeroConfServiceData
    \inmodule NtZeroConf
    \brief The QZeroConfServiceData class describes a service that QZeroConf found.
    \since Nt 6.4

    It is used through \c QZeroConfService, a QSharedPointer to it that the signals of QZeroConf carry. The object stays the
    same for as long as the service is there, and its address, port, host name and TXT record follow the service. It
    can be read from any thread.

    \code
    void addServer(const QZeroConfService &service) {
        const QString transport = QString::fromUtf8(service->txt().value("transport", "udp"));
        connectTo(service->ip(), service->port(), transport);
    }
    \endcode

    \differences
    Qt has no such class. It has the public functions of the class of this name in the QtZeroConf library, written
    anew for Nt, and ip() is \c const.
    \enddifferences

    \sa QZeroConf
*/

QZeroConfServiceData::QZeroConfServiceData(const QString &name, const QString &type, const QString &domain,
                                           quint32 interfaceIndex)
    : m_name(name), m_type(type), m_domain(domain), m_interfaceIndex(interfaceIndex) {}

/*!
    Destroys the description.
*/
QZeroConfServiceData::~QZeroConfServiceData() = default;

/*!
    Returns the name of the service, which is meant for people to read and choose from.
*/
QString QZeroConfServiceData::name() const { return m_name; }

/*!
    Returns the type of the service, such as "_sip._udp".
*/
QString QZeroConfServiceData::type() const { return m_type; }

/*!
    Returns the domain of the service, which is "local" on the local network.
*/
QString QZeroConfServiceData::domain() const { return m_domain; }

/*!
    Returns the name of the host that offers the service, such as "pbx.local".
*/
QString QZeroConfServiceData::host() const {
    const QMutexLocker locker(&m_mutex);
    return m_host;
}

/*!
    Returns the address of the host. If QZeroConf looks for both IPv4 and IPv6 addresses, it is the one that became
    known last.

    A link-local IPv6 address (\c{fe80::}) can only be reached through the network interface interfaceIndex(), which
    QHostAddress does not store.
*/
QHostAddress QZeroConfServiceData::ip() const {
    const QMutexLocker locker(&m_mutex);
    return m_ip;
}

/*!
    Returns the index of the network interface that the service was found on.

    \sa QNetworkInterface::interfaceFromIndex()
*/
quint32 QZeroConfServiceData::interfaceIndex() const { return m_interfaceIndex; }

/*!
    Returns the port of the service.
*/
quint16 QZeroConfServiceData::port() const {
    const QMutexLocker locker(&m_mutex);
    return m_port;
}

/*!
    Returns the TXT record of the service: its names and their values. A name without a value has an empty one.
*/
QMap<QByteArray, QByteArray> QZeroConfServiceData::txt() const {
    const QMutexLocker locker(&m_mutex);
    return m_txt;
}

// Writes `service` to `debug`: its name, type, host, address, port and network interface.
QDebug operator<<(QDebug debug, const QZeroConfService &service) {
    const QDebugStateSaver saver(debug);
    debug.nospace();
    if (service.isNull())
        return debug << "QZeroConfService(null)";
    debug << "QZeroConfService(" << service->name() << ", " << service->type() << ", " << service->host() << ", "
          << service->ip().toString() << ", port " << service->port() << ", interface " << service->interfaceIndex()
          << ")";
    return debug;
}

#include "moc_qzeroconf.cpp"        // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qzeroconfservice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
