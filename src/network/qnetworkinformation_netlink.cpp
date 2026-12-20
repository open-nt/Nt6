// MIT License - see LICENSE
// The Linux backend of QNetworkInformation: the interfaces, addresses and default routes of the kernel, read over
// rtnetlink, and a socket on rtnetlink's groups that says when any of them changes. See qnetworkinformation_p.h.
#include "qnetworkinformation_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qhash.h>
#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtimer.h>

#include <linux/if.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace QtPrivate {
namespace NetworkInformation {

namespace {

constexpr int ReadBuffer = 32768;

// The kernel's NLMSG_* and RTA_* macros use C casts, which the warnings of Nt refuse; these do the same.
constexpr std::size_t align(std::size_t size) { return (size + 3) & ~static_cast<std::size_t>(3); }

// One message of an answer: its payload after the netlink header.
struct Message {
    const char *data;
    std::size_t size;
    quint16 type;

    // The fixed part of the payload, copied out so that its alignment does not matter.
    template <typename Fixed> bool fixed(Fixed *out) const {
        if (size < sizeof(Fixed))
            return false;
        std::memcpy(out, data, sizeof(Fixed));
        return true;
    }
};

// A netlink socket. Each call of dump() asks the kernel for one table and reads all of the answer.
class RouteSocket {
public:
    explicit RouteSocket(unsigned int groups) {
        m_fd = ::socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | (groups ? SOCK_NONBLOCK : 0), NETLINK_ROUTE);
        if (m_fd < 0)
            return;
        sockaddr_nl local{};
        local.nl_family = AF_NETLINK;
        local.nl_groups = groups;
        if (::bind(m_fd, reinterpret_cast<sockaddr *>(&local), sizeof local) != 0) {
            ::close(m_fd);
            m_fd = -1;
            return;
        }
        if (!groups) { // a request socket: a kernel that does not answer must not hang the application
            timeval wait{};
            wait.tv_sec = 2;
            ::setsockopt(m_fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
        }
    }
    ~RouteSocket() {
        if (m_fd >= 0)
            ::close(m_fd);
    }
    RouteSocket(const RouteSocket &) = delete;
    RouteSocket &operator=(const RouteSocket &) = delete;

    int fd() const { return m_fd; }

    // Sends a dump request of `type` for `family` and calls `handle` with each message of the answer. Returns false
    // if the answer could not be read whole.
    template <typename Handler> bool dump(quint16 type, unsigned char family, Handler handle) {
        struct {
            nlmsghdr header;
            rtgenmsg message;
        } request{};
        request.header.nlmsg_len = static_cast<quint32>(align(sizeof(nlmsghdr)) + sizeof(rtgenmsg));
        request.header.nlmsg_type = type;
        request.header.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
        request.header.nlmsg_seq = ++m_sequence;
        request.message.rtgen_family = family;
        if (::send(m_fd, &request, request.header.nlmsg_len, 0) < 0)
            return false;
        QByteArray buffer(ReadBuffer, '\0');
        for (;;) {
            const ssize_t n = ::recv(m_fd, buffer.data(), static_cast<std::size_t>(buffer.size()), 0);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                return false;
            const auto length = static_cast<std::size_t>(n);
            std::size_t offset = 0;
            while (offset + sizeof(nlmsghdr) <= length) {
                nlmsghdr header;
                std::memcpy(&header, buffer.constData() + offset, sizeof header);
                if (header.nlmsg_len < sizeof(nlmsghdr) || offset + header.nlmsg_len > length)
                    break;
                const Message message{buffer.constData() + offset + align(sizeof(nlmsghdr)),
                                      header.nlmsg_len - align(sizeof(nlmsghdr)), header.nlmsg_type};
                offset += align(header.nlmsg_len);
                if (header.nlmsg_seq != m_sequence)
                    continue;
                if (header.nlmsg_type == NLMSG_DONE)
                    return true;
                if (header.nlmsg_type == NLMSG_ERROR)
                    return false;
                handle(message);
            }
        }
    }

private:
    int m_fd = -1;
    quint32 m_sequence = 0;
};

// Calls `handle(type, data, size)` for each attribute in `size` bytes at `data`.
template <typename Handler> void forEachAttribute(const char *data, std::size_t size, Handler handle) {
    std::size_t offset = 0;
    while (offset + sizeof(rtattr) <= size) {
        rtattr attribute;
        std::memcpy(&attribute, data + offset, sizeof attribute);
        if (attribute.rta_len < sizeof(rtattr) || offset + attribute.rta_len > size)
            return;
        handle(attribute.rta_type, data + offset + align(sizeof(rtattr)),
               static_cast<std::size_t>(attribute.rta_len) - align(sizeof(rtattr)));
        offset += align(attribute.rta_len);
    }
}

// The attributes after the fixed part of a message.
template <typename Fixed, typename Handler> void forEachAttribute(const Message &message, Handler handle) {
    const std::size_t start = align(sizeof(Fixed));
    if (message.size > start)
        forEachAttribute(message.data + start, message.size - start, handle);
}

quint32 readU32(const char *data) {
    quint32 value;
    std::memcpy(&value, data, sizeof value);
    return value;
}

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Reads the interfaces, their addresses and the default routes.
bool readLinks(RouteSocket &socket, QList<Link> *links) {
    QHash<int, Link> byIndex;
    bool ok = socket.dump(RTM_GETLINK, AF_UNSPEC, [&](const Message &message) {
        ifinfomsg info;
        if (message.type != RTM_NEWLINK || !message.fixed(&info))
            return;
        Link link;
        link.index = info.ifi_index;
        link.running = (info.ifi_flags & IFF_UP) && (info.ifi_flags & IFF_RUNNING);
        link.loopback = info.ifi_flags & IFF_LOOPBACK;
        forEachAttribute<ifinfomsg>(message, [&](int type, const char *data, std::size_t size) {
            if (type == IFLA_IFNAME && size > 0)
                link.name = QString::fromUtf8(data, static_cast<qsizetype>(strnlen(data, size)));
        });
        const QString sys = QLatin1String("/sys/class/net/") + link.name;
        link.medium = mediumOf(info.ifi_type, readFile(sys + QLatin1String("/uevent")),
                               QFileInfo::exists(sys + QLatin1String("/wireless")) ||
                                   QFileInfo::exists(sys + QLatin1String("/phy80211")),
                               link.name);
        byIndex.insert(link.index, link);
    });
    ok = ok && socket.dump(RTM_GETADDR, AF_UNSPEC, [&](const Message &message) {
        ifaddrmsg info;
        if (message.type != RTM_NEWADDR || !message.fixed(&info))
            return;
        auto it = byIndex.find(static_cast<int>(info.ifa_index));
        if (it == byIndex.end())
            return;
        bool linkOnly = info.ifa_scope >= RT_SCOPE_LINK;
        if (info.ifa_family == AF_INET) {
            forEachAttribute<ifaddrmsg>(message, [&](int type, const char *data, std::size_t size) {
                const auto *bytes = reinterpret_cast<const unsigned char *>(data);
                if (type == IFA_LOCAL && size == 4 && bytes[0] == 169 && bytes[1] == 254)
                    linkOnly = true; // 169.254/16, which RFC 3927 keeps to the link
            });
        }
        (linkOnly ? it->linkLocalAddress : it->globalAddress) = true;
    });
    const auto readRoutes = [&](unsigned char family) {
        return socket.dump(RTM_GETROUTE, family, [&](const Message &message) {
            rtmsg route;
            if (message.type != RTM_NEWROUTE || !message.fixed(&route))
                return;
            if (route.rtm_dst_len != 0 || route.rtm_type != RTN_UNICAST)
                return;
            quint32 table = route.rtm_table;
            quint32 metric = 0;
            QList<int> devices;
            forEachAttribute<rtmsg>(message, [&](int type, const char *data, std::size_t size) {
                if (type == RTA_TABLE && size == 4) {
                    table = readU32(data);
                } else if (type == RTA_PRIORITY && size == 4) {
                    metric = readU32(data);
                } else if (type == RTA_OIF && size == 4) {
                    devices.append(static_cast<int>(readU32(data)));
                } else if (type == RTA_MULTIPATH) { // a route with several next hops
                    std::size_t offset = 0;
                    while (offset + sizeof(rtnexthop) <= size) {
                        rtnexthop hop;
                        std::memcpy(&hop, data + offset, sizeof hop);
                        if (hop.rtnh_len < sizeof(rtnexthop) || offset + hop.rtnh_len > size)
                            break;
                        devices.append(hop.rtnh_ifindex);
                        offset += align(hop.rtnh_len);
                    }
                }
            });
            if (table == RT_TABLE_LOCAL)
                return;
            for (int device : devices) {
                auto it = byIndex.find(device);
                if (it == byIndex.end())
                    continue;
                const bool main = table == RT_TABLE_MAIN;
                if (!it->defaultRoute || (main && !it->mainTable) || (main == it->mainTable && metric < it->metric)) {
                    it->defaultRoute = true;
                    it->mainTable = main;
                    it->metric = metric;
                }
            }
        });
    };
    ok = ok && readRoutes(AF_INET) && readRoutes(AF_INET6);
    if (ok)
        *links = byIndex.values();
    return ok;
}

class NetlinkBackend : public QNetworkInformationBackend {
public:
    NetlinkBackend()
        : m_monitor(RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR | RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE) {
        m_settle.setSingleShot(true);
        m_settle.setInterval(50); // one change, such as a new lease, comes as several messages
        QObject::connect(&m_settle, &QTimer::timeout, this, [this] { refresh(); });
    }

    bool start() {
        if (m_monitor.fd() < 0 || m_requests.fd() < 0)
            return false;
        m_notifier = std::make_unique<QSocketNotifier>(m_monitor.fd(), QSocketNotifier::Read);
        QObject::connect(m_notifier.get(), &QSocketNotifier::activated, this, [this] { drain(); });
        return refresh();
    }

    QString name() const override { return QStringLiteral("netlink"); }
    QNetworkInformation::Features featuresSupported() const override {
        return QNetworkInformation::Feature::Reachability | QNetworkInformation::Feature::TransportMedium;
    }

private:
    void drain() {
        char buffer[4096];
        bool any = false;
        for (;;) {
            const ssize_t n = ::recv(m_monitor.fd(), buffer, sizeof buffer, 0);
            if (n < 0 && errno == EINTR)
                continue;
            // ENOBUFS: the kernel dropped messages; the state is read again whole, so nothing is lost.
            if (n < 0 && errno == ENOBUFS) {
                any = true;
                continue;
            }
            if (n <= 0)
                break;
            any = true;
        }
        if (any && !m_settle.isActive())
            m_settle.start();
    }

    bool refresh() {
        QList<Link> links;
        if (!readLinks(m_requests, &links))
            return false;
        const State state = evaluate(links);
        setReachability(state.reachability);
        setTransportMedium(state.medium);
        return true;
    }

    RouteSocket m_monitor;
    RouteSocket m_requests{0};
    std::unique_ptr<QSocketNotifier> m_notifier;
    QTimer m_settle;
};

} // namespace

BackendFactory netlinkBackend() {
    BackendFactory factory;
    factory.name = QStringLiteral("netlink");
    factory.features = QNetworkInformation::Feature::Reachability | QNetworkInformation::Feature::TransportMedium;
    factory.create = []() -> std::unique_ptr<QNetworkInformationBackend> {
        auto backend = std::make_unique<NetlinkBackend>();
        if (!backend->start())
            return nullptr;
        return backend;
    };
    return factory;
}

} // namespace NetworkInformation
} // namespace QtPrivate
