// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qnetworkinformation.h>

class QSocketNotifier;

namespace QtNetworkPrivate {

// A network interface, as the state of the network depends on it.
struct NetworkInterfaceInfo {
    QString name;
    bool up = false;       // operstate "up", or "unknown" for links that do not report one (tun, ppp)
    bool loopback = false; // the loopback interface
    bool hasAddress = false;
    bool wireless = false; // DEVTYPE=wlan, or a "wireless" folder in sysfs
    QString deviceType;    // DEVTYPE of the uevent: wwan, bluetooth, bridge...
};

struct NetworkState {
    QNetworkInformation::Reachability reachability = QNetworkInformation::Reachability::Unknown;
    QNetworkInformation::TransportMedium transportMedium = QNetworkInformation::TransportMedium::Unknown;
};

// Works out the state of the network from the IPv4 and IPv6 routing tables of Linux (/proc/net/route and
// /proc/net/ipv6_route) and the interfaces: online with a default route through an interface that is up, local
// with an address on one but no default route, disconnected otherwise. The medium is that of the default route
// with the lowest metric.
NetworkState networkStateFrom(const QByteArray &route, const QByteArray &ipv6Route,
                              const QList<NetworkInterfaceInfo> &interfaces);

// The medium of an interface, from its kind and name.
QNetworkInformation::TransportMedium transportMediumOf(const NetworkInterfaceInfo &interface);

// The backend that QNetworkInformation reports. On Linux it reads the routing tables and listens to the routing
// netlink socket for changes; elsewhere there is none.
class NetworkInformationBackend {
public:
    NetworkInformationBackend();
    ~NetworkInformationBackend();
    NetworkInformationBackend(const NetworkInformationBackend &) = delete;
    NetworkInformationBackend &operator=(const NetworkInformationBackend &) = delete;

    static QString name();
    static QNetworkInformation::Features features();
    static bool available();

    // Starts listening for changes, telling `owner`.
    void start(QNetworkInformation *owner);
    // Reads the state again and tells the owner what changed.
    void refresh();
    const NetworkState &state() const { return m_state; }

private:
    void readNotifications();

    QNetworkInformation *m_owner = nullptr;
    NetworkState m_state;
    [[maybe_unused]] int m_fd = -1; // the netlink socket; unused where there is no netlink backend
    QSocketNotifier *m_notifier = nullptr;
    bool m_refreshQueued = false;
};

} // namespace QtNetworkPrivate
