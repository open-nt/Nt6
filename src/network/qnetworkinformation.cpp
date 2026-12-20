// MIT License - see LICENSE
#include <QtNetwork/qnetworkinformation.h>

#include "qnetworkinformation_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qpointer.h>

namespace {

QList<QtPrivate::NetworkInformation::BackendFactory> &factories() {
    static QList<QtPrivate::NetworkInformation::BackendFactory> list = [] {
        QList<QtPrivate::NetworkInformation::BackendFactory> builtIn;
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__ZEPHYR__)
        builtIn.append(QtPrivate::NetworkInformation::netlinkBackend());
#endif
        return builtIn;
    }();
    return list;
}

QPointer<QNetworkInformation> &loaded() {
    static QPointer<QNetworkInformation> instance;
    return instance;
}

} // namespace

// Creates and owns the one QNetworkInformation of the process.
struct QNetworkInformationHolder {
    static bool load(const QtPrivate::NetworkInformation::BackendFactory &factory) {
        std::unique_ptr<QNetworkInformationBackend> backend = factory.create ? factory.create() : nullptr;
        if (!backend)
            return false;
        auto *info = new QNetworkInformation(backend.release());
        // The application deletes it when it is destroyed, as Qt does.
        if (QCoreApplication *app = QCoreApplication::instance())
            info->setParent(app);
        loaded() = info;
        return true;
    }
    static void unload() { delete loaded().data(); }
};

QNetworkInformationBackend::~QNetworkInformationBackend() = default;

void QNetworkInformationBackend::setReachability(QNetworkInformation::Reachability reachability) {
    if (m_reachability == reachability)
        return;
    m_reachability = reachability;
    if (m_frontend)
        m_frontend->reachabilityChanged(reachability);
}

void QNetworkInformationBackend::setBehindCaptivePortal(bool behind) {
    if (m_captivePortal == behind)
        return;
    m_captivePortal = behind;
    if (m_frontend)
        m_frontend->isBehindCaptivePortalChanged(behind);
}

void QNetworkInformationBackend::setTransportMedium(QNetworkInformation::TransportMedium medium) {
    if (m_medium == medium)
        return;
    m_medium = medium;
    if (m_frontend)
        m_frontend->transportMediumChanged(medium);
}

void QNetworkInformationBackend::setMetered(bool metered) {
    if (m_metered == metered)
        return;
    m_metered = metered;
    if (m_frontend)
        m_frontend->isMeteredChanged(metered);
}

namespace QtPrivate {
namespace NetworkInformation {

void registerBackend(const BackendFactory &factory) { factories().append(factory); }

void unloadForTesting() { QNetworkInformationHolder::unload(); }

State evaluate(const QList<Link> &links) {
    State state;
    state.reachability = QNetworkInformation::Reachability::Disconnected;
    bool anyRunning = false, site = false, online = false;
    const Link *preferred = nullptr;
    for (const Link &link : links) {
        if (!link.running || link.loopback)
            continue;
        anyRunning = true;
        site = site || link.globalAddress;
        if (!link.defaultRoute)
            continue;
        online = true;
        // The kernel takes the default route of the main table with the lowest metric; one of another table only
        // serves the traffic that a policy rule sends there.
        if (!preferred || (link.mainTable && !preferred->mainTable) ||
            (link.mainTable == preferred->mainTable && link.metric < preferred->metric))
            preferred = &link;
    }
    if (online)
        state.reachability = QNetworkInformation::Reachability::Online;
    else if (site)
        state.reachability = QNetworkInformation::Reachability::Site;
    else if (anyRunning)
        state.reachability = QNetworkInformation::Reachability::Local;
    if (preferred)
        state.medium = preferred->medium;
    return state;
}

QNetworkInformation::TransportMedium mediumOf(int hardwareType, const QByteArray &uevent, bool wireless,
                                              const QString &name) {
    using Medium = QNetworkInformation::TransportMedium;
    QByteArray devType;
    for (const QByteArray &line : uevent.split('\n')) {
        if (line.startsWith("DEVTYPE="))
            devType = line.mid(8).trimmed();
    }
    if (wireless || devType == "wlan")
        return Medium::WiFi;
    if (devType == "wwan" || name.startsWith(QLatin1String("wwan")) || name.startsWith(QLatin1String("rmnet")))
        return Medium::Cellular;
    if (devType == "bluetooth" || name.startsWith(QLatin1String("bnep")))
        return Medium::Bluetooth;
    constexpr int Ether = 1; // ARPHRD_ETHER, also bridges, bonds, VLANs and the veth of a container
    if (hardwareType == Ether)
        return Medium::Ethernet;
    return Medium::Unknown; // tunnels, PPP, WireGuard: the medium underneath is not known
}

} // namespace NetworkInformation
} // namespace QtPrivate

/*!
    \class QNetworkInformation
    \brief The QNetworkInformation class tells whether the system can reach the network, and through what.
    \since 6.1

    Load a backend once, then read the state and connect to its signals:

    \code
    if (!QNetworkInformation::loadDefaultBackend())
        return; // nothing can tell here
    QNetworkInformation *info = QNetworkInformation::instance();
    connect(info, &QNetworkInformation::reachabilityChanged, [](QNetworkInformation::Reachability r) {
        uplinkIndicator->setOnline(r == QNetworkInformation::Reachability::Online);
    });
    \endcode

    The process has one instance, and one backend: once one is loaded, a request for another one returns
    \c false. The instance belongs to the application object, which deletes it.

    On Linux the backend \c netlink follows the network interfaces, their addresses and their default routes
    through the kernel's rtnetlink, so it works without a network daemon, as on embedded systems and in containers.
    The network is reachable (Reachability::Online) when an interface that is up has a default route; an address
    beyond the link without a default route is Reachability::Site, and an interface that is up with no such address
    is Reachability::Local. The transport medium is that of the interface whose default route the system prefers.
    Whether the Internet answers beyond the default gateway is not tested.

    \differences
    The only backend is \c netlink, on Linux; Android, Windows, macOS, Zephyr and the web have none, so
    loadDefaultBackend() returns \c false there, and Nt on Zephyr has no QNetworkInformation. Qt's \c networkmanager,
    \c glib and platform backends are absent, and with them the captive portal and metered features:
    isBehindCaptivePortal() and isMetered() return \c false. Reachability::Online means a default route, not a
    check of the Internet. There is no \c loadBackendByType().
    \enddifferences

    \sa QNetworkInterface
*/

/*!
    \enum QNetworkInformation::Reachability

    Describes how far the system can reach.

    \value Unknown The backend cannot tell.
    \value Disconnected No interface other than the loopback is up.
    \value Local An interface is up, but only the hosts of its link can be reached.
    \value Site An address beyond the link is configured, but there is no default route.
    \value Online There is a default route.
*/

/*!
    \enum QNetworkInformation::TransportMedium

    Describes the kind of network that carries the traffic.

    \value Unknown The backend cannot tell, or the interface is a tunnel.
    \value Ethernet Wired Ethernet, or an interface that looks like it, such as a bridge.
    \value Cellular A mobile network.
    \value WiFi A wireless LAN.
    \value Bluetooth A Bluetooth personal area network.
*/

/*!
    \enum QNetworkInformation::Feature

    Describes what a backend can report.

    \value Reachability reachability()
    \value CaptivePortal isBehindCaptivePortal()
    \value TransportMedium transportMedium()
    \value Metered isMetered()
*/

/*!
    \typedef QNetworkInformation::Features

    A combination of QNetworkInformation::Feature values.
*/

/*!
    \fn void QNetworkInformation::reachabilityChanged(QNetworkInformation::Reachability newReachability)

    This signal is emitted when the reachability changes to \a newReachability.
*/

/*!
    \fn void QNetworkInformation::isBehindCaptivePortalChanged(bool state)

    This signal is emitted when the system goes behind a captive portal or leaves it; \a state is the new value.
*/

/*!
    \fn void QNetworkInformation::transportMediumChanged(QNetworkInformation::TransportMedium current)

    This signal is emitted when the traffic moves to the medium \a current.
*/

/*!
    \fn void QNetworkInformation::isMeteredChanged(bool isMetered)

    This signal is emitted when the network becomes metered or stops being metered; \a isMetered is the new value.
*/

QNetworkInformation::QNetworkInformation(QNetworkInformationBackend *backend) : m_backend(backend) {
    backend->setParent(this);
    backend->m_frontend = this;
}

QNetworkInformation::~QNetworkInformation() = default;

/*!
    Returns how far the system can reach, or Reachability::Unknown if the backend cannot tell.
*/
QNetworkInformation::Reachability QNetworkInformation::reachability() const { return m_backend->reachability(); }

/*!
    Returns \c true if the network asks for a sign-in on a web page before it lets traffic through. The netlink
    backend cannot tell, and returns \c false.
*/
bool QNetworkInformation::isBehindCaptivePortal() const { return m_backend->behindCaptivePortal(); }

/*!
    Returns the kind of network that carries the traffic.
*/
QNetworkInformation::TransportMedium QNetworkInformation::transportMedium() const {
    return m_backend->transportMedium();
}

/*!
    Returns \c true if the traffic is paid for by the amount. The netlink backend cannot tell, and returns
    \c false.
*/
bool QNetworkInformation::isMetered() const { return m_backend->metered(); }

/*!
    Returns the name of the loaded backend, such as \c netlink.
*/
QString QNetworkInformation::backendName() const { return m_backend->name(); }

/*!
    Returns \c true if the backend reports all of \a features.

    \sa supportedFeatures()
*/
bool QNetworkInformation::supports(Features features) const {
    return (m_backend->featuresSupported() & features) == features;
}

/*!
    Returns what the backend reports.

    \sa supports()
*/
QNetworkInformation::Features QNetworkInformation::supportedFeatures() const { return m_backend->featuresSupported(); }

/*!
    Loads the backend of the platform. Returns \c true if it, or another backend, is loaded.

    \sa loadBackendByName(), instance()
*/
bool QNetworkInformation::loadDefaultBackend() {
    if (loaded())
        return true;
    for (const auto &factory : factories()) {
        if (QNetworkInformationHolder::load(factory))
            return true;
    }
    return false;
}

/*!
    Loads the backend named \a backend; the name is compared without regard to case. Returns \c true if that backend
    is loaded, now or before; \c false if it does not exist, cannot work here, or another backend is loaded.

    \sa availableBackends()
*/
bool QNetworkInformation::loadBackendByName(QStringView backend) {
    if (QNetworkInformation *info = loaded())
        return QStringView(info->backendName()).compare(backend, Qt::CaseInsensitive) == 0;
    for (const auto &factory : factories()) {
        if (QStringView(factory.name).compare(backend, Qt::CaseInsensitive) == 0)
            return QNetworkInformationHolder::load(factory);
    }
    return false;
}

/*!
    Loads the first backend that reports all of \a features. Returns \c true if such a backend is loaded, now or
    before.

    \sa supports()
*/
bool QNetworkInformation::loadBackendByFeatures(Features features) {
    if (QNetworkInformation *info = loaded())
        return info->supports(features);
    for (const auto &factory : factories()) {
        if ((factory.features & features) == features && QNetworkInformationHolder::load(factory))
            return true;
    }
    return false;
}

/*!
    Loads the backend named \a backend, as loadBackendByName() does. Qt deprecates this function in favour of
    that one.
*/
bool QNetworkInformation::load(QStringView backend) { return loadBackendByName(backend); }

/*!
    \overload

    Loads the first backend that reports all of \a features, as loadBackendByFeatures() does. Qt deprecates this
    function in favour of that one.
*/
bool QNetworkInformation::load(Features features) { return loadBackendByFeatures(features); }

/*!
    Returns the names of the backends that this build has, whether or not they can work here.
*/
QStringList QNetworkInformation::availableBackends() {
    QStringList names;
    for (const auto &factory : factories())
        names.append(factory.name);
    return names;
}

/*!
    Returns the loaded instance, or \c nullptr if no backend has been loaded.

    \sa loadDefaultBackend()
*/
QNetworkInformation *QNetworkInformation::instance() { return loaded(); }

#include "moc_qnetworkinformation.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
