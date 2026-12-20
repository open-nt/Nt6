// MIT License - see LICENSE
#include "qnetworkinformation_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qnetworkinterface.h>

#include <algorithm>
#include <cerrno>
#include <climits>

#if defined(__linux__) && !defined(__ANDROID__) && !defined(__ZEPHYR__)
#define NT_NETWORKINFORMATION_NETLINK 1
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

/*!
    \class QNetworkInformation
    \since 6.1
    \brief The QNetworkInformation class tells whether the system is online, and over what.

    Load a backend once, then read the state and follow its changes:

    \code
    if (QNetworkInformation::loadDefaultBackend()) {
        QNetworkInformation *info = QNetworkInformation::instance();
        QObject::connect(info, &QNetworkInformation::reachabilityChanged, [](auto reachability) {
            if (reachability == QNetworkInformation::Reachability::Online)
                syncNow();
        });
    }
    \endcode

    On Linux the backend is called \c netlink: it reads the routing tables of the kernel and listens to its routing
    netlink socket for changes. The system is \c Online with a default route through an interface that is up,
    \c Local with an address on such an interface but no default route, and \c Disconnected otherwise. The medium is
    that of the default route with the lowest metric: \c WiFi for a wireless interface, \c Cellular for a mobile
    broadband one, \c Bluetooth for a Bluetooth network and \c Ethernet for other Ethernet links.

    \differences
    The only backend is \c netlink, on Linux; on other systems, Android included, no backend loads. It reports
    reachability and the transport medium but not captive portals or metered connections, which stay \c false.
    \c Site reachability is never reported. There are no \c load() or \c loadBackendByFeatures() overloads taking
    a single feature, and no \c isForcedOverride.
    \enddifferences

    \sa QNetworkInterface
*/

/*!
    \enum QNetworkInformation::Reachability
    How far the system can reach.
    \value Unknown The backend does not know.
    \value Disconnected The system is not connected to any network.
    \value Local The system is connected to a local network, with no route beyond it.
    \value Site The system can reach a site's network but not the internet; not reported by Nt.
    \value Online The system has a route to the internet.
*/

/*!
    \enum QNetworkInformation::TransportMedium
    The medium of the connection in use.
    \value Unknown The medium is not known, or there is no connection, or it is a tunnel.
    \value Ethernet A wired Ethernet link.
    \value Cellular A mobile broadband link.
    \value WiFi A wireless network.
    \value Bluetooth A Bluetooth network.
*/

/*!
    \enum QNetworkInformation::Feature
    What a backend can report.
    \value Reachability reachability()
    \value CaptivePortal isBehindCaptivePortal()
    \value TransportMedium transportMedium()
    \value Metered isMetered()
*/

/*!
    \typedef QNetworkInformation::Features
    The flags of QNetworkInformation::Feature.
*/

namespace QtNetworkPrivate {

namespace {

using Medium = QNetworkInformation::TransportMedium;
using Reach = QNetworkInformation::Reachability;

const NetworkInterfaceInfo *findInterface(const QList<NetworkInterfaceInfo> &interfaces, const QString &name) {
    for (const NetworkInterfaceInfo &i : interfaces)
        if (i.name == name)
            return &i;
    return nullptr;
}

bool usable(const NetworkInterfaceInfo *i) { return i && i->up && !i->loopback; }

// The fields of a line of a table of /proc, split at blanks.
QList<QByteArray> fields(const QByteArray &line) {
    QList<QByteArray> out;
    for (const QByteArray &f : line.simplified().split(' '))
        if (!f.isEmpty())
            out.append(f);
    return out;
}

bool allZero(const QByteArray &hex) { return !hex.isEmpty() && std::all_of(hex.begin(), hex.end(), [](char c) { return c == '0'; }); }

} // namespace

QNetworkInformation::TransportMedium transportMediumOf(const NetworkInterfaceInfo &interface) {
    const QString &name = interface.name;
    const QString &type = interface.deviceType;
    if (interface.wireless || type == QLatin1String("wlan"))
        return Medium::WiFi;
    if (type == QLatin1String("wwan") || name.startsWith(QLatin1String("wwan")) ||
        name.startsWith(QLatin1String("rmnet")))
        return Medium::Cellular;
    if (type == QLatin1String("bluetooth") || name.startsWith(QLatin1String("bnep")))
        return Medium::Bluetooth;
    if (name.startsWith(QLatin1String("tun")) || name.startsWith(QLatin1String("tap")) ||
        name.startsWith(QLatin1String("wg")) || name.startsWith(QLatin1String("ppp")) ||
        type == QLatin1String("wireguard"))
        return Medium::Unknown;
    return Medium::Ethernet;
}

NetworkState networkStateFrom(const QByteArray &route, const QByteArray &ipv6Route,
                              const QList<NetworkInterfaceInfo> &interfaces) {
    NetworkState state;
    const NetworkInterfaceInfo *best = nullptr;
    long bestMetric = LONG_MAX;
    const auto consider = [&](const QString &name, long metric) {
        const NetworkInterfaceInfo *i = findInterface(interfaces, name);
        if (!usable(i))
            return;
        if (!best || metric < bestMetric) {
            best = i;
            bestMetric = metric;
        }
    };
    // Iface Destination Gateway Flags RefCnt Use Metric Mask ...: the default route goes to 00000000/00000000.
    const QList<QByteArray> lines = route.split('\n');
    for (qsizetype n = 1; n < lines.size(); ++n) {
        const QList<QByteArray> f = fields(lines.at(n));
        if (f.size() < 8)
            continue;
        bool ok = false;
        const long flags = f.at(3).toLong(&ok, 16);
        if (!ok || !(flags & 0x1) || !allZero(f.at(1)) || !allZero(f.at(7)))
            continue;
        consider(QString::fromLatin1(f.at(0)), f.at(6).toLong());
    }
    // Destination, its prefix length, source, its prefix length, next hop, metric, references, use, flags, interface.
    for (const QByteArray &line : ipv6Route.split('\n')) {
        const QList<QByteArray> f = fields(line);
        if (f.size() < 10)
            continue;
        bool ok = false;
        const long flags = f.at(8).toLong(&ok, 16);
        // Up, and not a reject route (the "unreachable" default on the loopback interface).
        if (!ok || !(flags & 0x1) || (flags & 0x200) || !allZero(f.at(0)) || !allZero(f.at(1)))
            continue;
        consider(QString::fromLatin1(f.at(9)), f.at(5).toLong(nullptr, 16));
    }
    if (best) {
        state.reachability = Reach::Online;
        state.transportMedium = transportMediumOf(*best);
        return state;
    }
    state.reachability = Reach::Disconnected;
    for (const NetworkInterfaceInfo &i : interfaces) {
        if (usable(&i) && i.hasAddress && i.deviceType != QLatin1String("bridge")) {
            state.reachability = Reach::Local;
            state.transportMedium = transportMediumOf(i);
            break;
        }
    }
    return state;
}

namespace {

#ifdef NT_NETWORKINFORMATION_NETLINK
// The text of a file of /proc or /sys, whose size reads as zero.
QByteArray readText(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QByteArray();
    return file.readAll();
}

QList<NetworkInterfaceInfo> readInterfaces() {
    QList<NetworkInterfaceInfo> out;
    const QDir dir(QStringLiteral("/sys/class/net"));
    for (const QString &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::System)) {
        NetworkInterfaceInfo i;
        i.name = name;
        const QString base = dir.filePath(name) + QLatin1Char('/');
        const QByteArray operstate = readText(base + QStringLiteral("operstate")).trimmed();
        i.up = operstate == "up" || operstate == "unknown";
        const QByteArray flags = readText(base + QStringLiteral("flags")).trimmed();
        i.loopback = name == QLatin1String("lo") || (flags.toLong(nullptr, 16) & 0x8);
        if (operstate == "unknown")
            i.up = (flags.toLong(nullptr, 16) & 0x1) != 0; // IFF_UP
        i.wireless = QFile::exists(base + QStringLiteral("wireless"));
        for (const QByteArray &line : readText(base + QStringLiteral("uevent")).split('\n'))
            if (line.startsWith("DEVTYPE="))
                i.deviceType = QString::fromLatin1(line.mid(8)).trimmed();
        const QNetworkInterface iface = QNetworkInterface::interfaceFromName(name);
        for (const QNetworkAddressEntry &e : iface.addressEntries())
            if (!e.ip().isLinkLocal() && !e.ip().isLoopback())
                i.hasAddress = true;
        out.append(i);
    }
    return out;
}
#endif

} // namespace

NetworkInformationBackend::NetworkInformationBackend() = default;

NetworkInformationBackend::~NetworkInformationBackend() {
    delete m_notifier;
#ifdef NT_NETWORKINFORMATION_NETLINK
    if (m_fd >= 0)
        ::close(m_fd);
#endif
}

QString NetworkInformationBackend::name() { return QStringLiteral("netlink"); }

QNetworkInformation::Features NetworkInformationBackend::features() {
    return QNetworkInformation::Feature::Reachability | QNetworkInformation::Feature::TransportMedium;
}

bool NetworkInformationBackend::available() {
#ifdef NT_NETWORKINFORMATION_NETLINK
    return QFile::exists(QStringLiteral("/proc/net/route"));
#else
    return false;
#endif
}

void NetworkInformationBackend::start(QNetworkInformation *owner) {
    m_owner = owner;
#ifdef NT_NETWORKINFORMATION_NETLINK
    m_fd = ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_ROUTE);
    if (m_fd >= 0) {
        sockaddr_nl address{};
        address.nl_family = AF_NETLINK;
        address.nl_groups = RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR | RTMGRP_IPV4_ROUTE |
                            RTMGRP_IPV6_ROUTE;
        if (::bind(m_fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0) { // NOLINT
            m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read);
            QObject::connect(m_notifier, &QSocketNotifier::activated, owner, [this] { readNotifications(); });
        } else {
            ::close(m_fd);
            m_fd = -1;
        }
    }
#endif
    refresh();
}

void NetworkInformationBackend::readNotifications() {
#ifdef NT_NETWORKINFORMATION_NETLINK
    char buffer[8192];
    for (;;) {
        const ssize_t n = ::recv(m_fd, buffer, sizeof(buffer), 0);
        if (n > 0)
            continue;
        if (n < 0 && errno == EINTR)
            continue;
        break; // EAGAIN or EWOULDBLOCK: drained
    }
#endif
    // A change comes as several messages (the link, its address, its routes): read the state once they are in.
    if (m_refreshQueued || !m_owner)
        return;
    m_refreshQueued = true;
    QTimer::singleShot(100, m_owner, [this] {
        m_refreshQueued = false;
        refresh();
    });
}

void NetworkInformationBackend::refresh() {
#ifdef NT_NETWORKINFORMATION_NETLINK
    const NetworkState now = networkStateFrom(readText(QStringLiteral("/proc/net/route")),
                                              readText(QStringLiteral("/proc/net/ipv6_route")), readInterfaces());
#else
    const NetworkState now;
#endif
    const NetworkState before = m_state;
    m_state = now;
    if (!m_owner)
        return;
    if (now.reachability != before.reachability)
        emit m_owner->reachabilityChanged(now.reachability);
    if (now.transportMedium != before.transportMedium)
        emit m_owner->transportMediumChanged(now.transportMedium);
}

} // namespace QtNetworkPrivate

namespace {

QNetworkInformation *g_instance = nullptr;

void destroyInstance() {
    delete g_instance;
    g_instance = nullptr;
}

} // namespace

QNetworkInformation::QNetworkInformation(std::unique_ptr<QtNetworkPrivate::NetworkInformationBackend> backend)
    : m_backend(std::move(backend)) {}

/*!
    Destroys the object. The instance is destroyed with the application.
*/
QNetworkInformation::~QNetworkInformation() = default;

/*!
    Returns how far the system can reach.
*/
QNetworkInformation::Reachability QNetworkInformation::reachability() const { return m_backend->state().reachability; }

/*!
    Returns \c true if the system is behind a captive portal. Nt does not find out, and returns \c false.
*/
bool QNetworkInformation::isBehindCaptivePortal() const { return false; }

/*!
    Returns the medium of the connection in use.
*/
QNetworkInformation::TransportMedium QNetworkInformation::transportMedium() const {
    return m_backend->state().transportMedium;
}

/*!
    Returns \c true if the connection in use is metered. Nt does not find out, and returns \c false.
*/
bool QNetworkInformation::isMetered() const { return false; }

/*!
    Returns the name of the backend: \c netlink.
*/
QString QNetworkInformation::backendName() const { return QtNetworkPrivate::NetworkInformationBackend::name(); }

/*!
    Returns \c true if the backend reports all of \a features.
*/
bool QNetworkInformation::supports(Features features) const { return (supportedFeatures() & features) == features; }

/*!
    Returns what the backend reports.
*/
QNetworkInformation::Features QNetworkInformation::supportedFeatures() const {
    return QtNetworkPrivate::NetworkInformationBackend::features();
}

/*!
    Loads the backend of the system. Returns \c true if one is loaded, also if it was loaded before.

    \sa instance()
*/
bool QNetworkInformation::loadDefaultBackend() {
    if (g_instance)
        return true;
    if (!QtNetworkPrivate::NetworkInformationBackend::available())
        return false;
    g_instance = new QNetworkInformation(std::make_unique<QtNetworkPrivate::NetworkInformationBackend>());
    g_instance->m_backend->start(g_instance);
    qAddPostRoutine(destroyInstance);
    return true;
}

/*!
    Loads a backend that reports all of \a features. Returns \c true if one is loaded.
*/
bool QNetworkInformation::loadBackendByFeatures(Features features) {
    if ((QtNetworkPrivate::NetworkInformationBackend::features() & features) != features)
        return false;
    return loadDefaultBackend();
}

/*!
    Loads the backend called \a backend, compared without case. Returns \c true if it is loaded.

    \sa availableBackends()
*/
bool QNetworkInformation::loadBackendByName(QStringView backend) {
    if (backend.compare(QtNetworkPrivate::NetworkInformationBackend::name(), Qt::CaseInsensitive) != 0)
        return false;
    return loadDefaultBackend();
}

/*!
    Returns the names of the backends that can be loaded on this system.
*/
QStringList QNetworkInformation::availableBackends() {
    if (!QtNetworkPrivate::NetworkInformationBackend::available())
        return {};
    return {QtNetworkPrivate::NetworkInformationBackend::name()};
}

/*!
    Returns the object of the loaded backend, or \c nullptr if none was loaded.

    \sa loadDefaultBackend()
*/
QNetworkInformation *QNetworkInformation::instance() { return g_instance; }

#include "moc_qnetworkinformation.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
