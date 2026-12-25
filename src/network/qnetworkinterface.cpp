// MIT License - see LICENSE
#include <QtNetwork/qnetworkinterface.h>

#include "sockaddr_p.h"

#ifdef __ZEPHYR__
#include "../zephyr/qnetworkinterface_zephyr_p.h"

#include <net/if.h>
#elif defined(_WIN32)
#include <iphlpapi.h>

#include <vector>
#else
#include <ifaddrs.h>
#ifdef __APPLE__
// The link-layer addresses of BSD (AF_LINK) instead of Linux's packet sockets.
#include <net/if_dl.h>
#include <net/if_types.h>
#else
#include <linux/if_packet.h>
#include <net/if_arp.h>
#endif
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <cstring>

namespace {

#ifndef __ZEPHYR__
QHostAddress toAddress(const sockaddr *sa) {
    if (!sa)
        return QHostAddress();
    sockaddr_storage ss = {};
    std::memcpy(&ss, sa, sa->sa_family == AF_INET6 ? sizeof(sockaddr_in6) : sizeof(sockaddr_in));
    return QtPrivate::fromSockaddr(ss, nullptr);
}

#endif // !__ZEPHYR__

int prefixFromMask(const QHostAddress &mask) {
    if (mask.isNull())
        return -1;
    const int bytes = mask.protocol() == QAbstractSocket::IPv4Protocol ? 4 : 16;
    const quint8 *p = mask.bytes();
    const quint32 v4 = bytes == 4 ? mask.toIPv4Address() : 0;
    int bits = 0;
    for (int i = 0; i < bytes; ++i) {
        const quint8 b = bytes == 4 ? static_cast<quint8>(v4 >> (24 - 8 * i)) : p[i];
        for (int k = 7; k >= 0 && (b >> k & 1); --k)
            ++bits;
        if (b != 0xff)
            break;
    }
    return bits;
}

QHostAddress maskFromPrefix(int length, bool v6) {
    if (v6) {
        Q_IPV6ADDR a;
        for (int i = 0; i < 16; ++i) {
            const int bits = qBound(0, length - i * 8, 8);
            a[i] = static_cast<quint8>(0xff00 >> bits);
        }
        return QHostAddress(a);
    }
    return QHostAddress(length <= 0 ? 0u : 0xffffffffu << (32 - qMin(length, 32)));
}

#if !defined(__ZEPHYR__) && !defined(_WIN32)
int interfaceMtu(const char *name) {
#ifdef SOCK_CLOEXEC
    const int fd = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
#else
    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0); // closed again at once
#endif
    if (fd < 0)
        return 0;
    ifreq req = {};
    std::strncpy(req.ifr_name, name, IFNAMSIZ - 1);
    const int mtu = ioctl(fd, SIOCGIFMTU, &req) == 0 ? req.ifr_mtu : 0;
    ::close(fd);
    return mtu;
}

#ifndef __APPLE__
bool isWireless(const QString &name) {
    struct stat st;
    return ::stat((QString("/sys/class/net/") + name + QString("/wireless")).toUtf8().constData(), &st) == 0;
}
#endif

QNetworkInterface::InterfaceFlags toFlags(unsigned f) {
    QNetworkInterface::InterfaceFlags r;
    if (f & IFF_UP)
        r |= QNetworkInterface::IsUp;
    if (f & IFF_RUNNING)
        r |= QNetworkInterface::IsRunning;
    if (f & IFF_BROADCAST)
        r |= QNetworkInterface::CanBroadcast;
    if (f & IFF_LOOPBACK)
        r |= QNetworkInterface::IsLoopBack;
    if (f & IFF_POINTOPOINT)
        r |= QNetworkInterface::IsPointToPoint;
    if (f & IFF_MULTICAST)
        r |= QNetworkInterface::CanMulticast;
    return r;
}
#endif // !__ZEPHYR__ && !_WIN32

} // namespace

/*!
    \class QNetworkAddressEntry
    \brief The QNetworkAddressEntry class stores one IP address of a network
    interface, with its netmask and broadcast address.

    \differences
    There is no DNS eligibility or address lifetime information.
    \enddifferences

    \sa QNetworkInterface
*/

/*!
    \fn QNetworkAddressEntry::QNetworkAddressEntry()

    Constructs an empty entry.
*/

/*!
    Returns the IP address.

    \sa setIp()
*/
QHostAddress QNetworkAddressEntry::ip() const { return m_ip; }

/*!
    Sets the IP address to \a newIp.

    \sa ip()
*/
void QNetworkAddressEntry::setIp(const QHostAddress &newIp) { m_ip = newIp; }

/*!
    Returns the netmask.

    \sa setNetmask(), prefixLength()
*/
QHostAddress QNetworkAddressEntry::netmask() const { return m_netmask; }

/*!
    Sets the netmask to \a newNetmask.

    \sa netmask()
*/
void QNetworkAddressEntry::setNetmask(const QHostAddress &newNetmask) { m_netmask = newNetmask; }

/*!
    Returns the number of leading one bits in the netmask, or \c -1 if the
    netmask is unset.

    \sa setPrefixLength()
*/
int QNetworkAddressEntry::prefixLength() const { return prefixFromMask(m_netmask); }

/*!
    Sets the netmask from a prefix of \a length bits. The IP address must be set
    first, as it decides between an IPv4 and an IPv6 mask.

    \sa prefixLength(), setIp()
*/
void QNetworkAddressEntry::setPrefixLength(int length) {
    if (!m_ip.isNull())
        m_netmask = maskFromPrefix(length, m_ip.protocol() == QAbstractSocket::IPv6Protocol);
}

/*!
    Returns the broadcast address, which is null for IPv6.

    \sa setBroadcast()
*/
QHostAddress QNetworkAddressEntry::broadcast() const { return m_broadcast; }

/*!
    Sets the broadcast address to \a newBroadcast.

    \sa broadcast()
*/
void QNetworkAddressEntry::setBroadcast(const QHostAddress &newBroadcast) { m_broadcast = newBroadcast; }

/*!
    \class QNetworkInterface
    \brief The QNetworkInterface class lists the host's network interfaces and
    their addresses.

    allInterfaces() returns every interface, and allAddresses() is a shortcut
    for the addresses of all of them.

    \differences
    Linux and Zephyr only for now. Interface data is a snapshot taken when the list is
    requested. Type detection covers loopback, Ethernet, Wi-Fi and PPP.

    On Zephyr the list holds the interfaces of the Zephyr network stack, with
    their index, MTU, hardware address, addresses and IPv4 netmasks. The flags
    are \c IsUp and \c IsRunning, with \c CanBroadcast and \c CanMulticast for
    Ethernet; the type is Ethernet, Wi-Fi or unknown, and no broadcast address
    is given. See \l{Nt on Zephyr}.
    \enddifferences

    \sa QNetworkAddressEntry, QHostAddress
*/

/*!
    \enum QNetworkInterface::InterfaceFlag

    Describes the state and abilities of an interface.

    \value IsUp The interface is administratively up.
    \value IsRunning The interface has resources allocated and is operational.
    \value CanBroadcast The interface works in broadcast mode.
    \value IsLoopBack The interface is a loopback interface.
    \value IsPointToPoint The interface is a point-to-point link.
    \value CanMulticast The interface supports multicast.
*/

/*!
    \enum QNetworkInterface::InterfaceType

    Describes the link technology of an interface.

    \value Unknown The type could not be determined.
    \value Loopback A loopback interface.
    \value Virtual A virtual interface.
    \value Ethernet A wired Ethernet interface.
    \value Wifi A wireless interface.
    \value Ppp A point-to-point protocol interface.
*/

/*!
    \fn QNetworkInterface::QNetworkInterface()

    Constructs an invalid interface object.
*/

/*!
    Returns \c true if this object describes an existing interface.
*/
bool QNetworkInterface::isValid() const { return !m_name.isEmpty(); }

/*!
    Returns the system's index for the interface, or \c 0 if it is unknown.
*/
int QNetworkInterface::index() const { return m_index; }

/*!
    Returns the interface's maximum transmission unit in bytes, or \c 0 if it
    is unknown.
*/
int QNetworkInterface::maximumTransmissionUnit() const { return m_mtu; }

/*!
    Returns the interface's name, such as \c eth0.

    \sa humanReadableName()
*/
QString QNetworkInterface::name() const { return m_name; }

/*!
    Returns a name for display. On Linux this is the same as name().
*/
QString QNetworkInterface::humanReadableName() const { return m_name; }

/*!
    Returns the interface's state flags.
*/
QNetworkInterface::InterfaceFlags QNetworkInterface::flags() const { return m_flags; }

/*!
    Returns the interface's link type.
*/
QNetworkInterface::InterfaceType QNetworkInterface::type() const { return m_type; }

/*!
    Returns the hardware address as colon-separated hex, such as
    \c 00:1A:2B:3C:4D:5E, or an empty string if there is none.
*/
QString QNetworkInterface::hardwareAddress() const { return m_hardware; }

/*!
    Returns the interface's IP addresses.
*/
QList<QNetworkAddressEntry> QNetworkInterface::addressEntries() const { return m_entries; }

/*!
    Returns the index of the interface called \a name, or \c 0 if there is none.

    \sa interfaceNameFromIndex()
*/
int QNetworkInterface::interfaceIndexFromName(const QString &name) {
    return name.isEmpty() ? 0 : static_cast<int>(if_nametoindex(name.toUtf8().constData()));
}

/*!
    Returns the interface called \a name, or an invalid object if there is none.

    \sa interfaceFromIndex()
*/
QNetworkInterface QNetworkInterface::interfaceFromName(const QString &name) {
    for (const QNetworkInterface &i : allInterfaces())
        if (i.name() == name)
            return i;
    return QNetworkInterface();
}

/*!
    Returns the interface with the given \a index, or an invalid object if
    there is none.

    \sa interfaceFromName()
*/
QNetworkInterface QNetworkInterface::interfaceFromIndex(int index) {
    for (const QNetworkInterface &i : allInterfaces())
        if (i.index() == index)
            return i;
    return QNetworkInterface();
}

/*!
    Returns the name of the interface with the given \a index, or an empty
    string if there is none.

    \sa interfaceIndexFromName()
*/
QString QNetworkInterface::interfaceNameFromIndex(int index) {
    char name[IF_NAMESIZE] = {};
    return if_indextoname(static_cast<unsigned>(index), name) ? QString::fromUtf8(name) : QString();
}

/*!
    Returns every network interface on the host.

    \sa allAddresses()
*/
QList<QNetworkInterface> QNetworkInterface::allInterfaces() {
    QList<QNetworkInterface> result;
#ifdef __ZEPHYR__
    for (const QtPrivate::ZephyrInterface &from : QtPrivate::zephyrInterfaces()) {
        QNetworkInterface i;
        i.m_name = QString::fromUtf8(from.name.c_str());
        i.m_index = from.index;
        i.m_mtu = from.mtu;
        if (from.up)
            i.m_flags |= IsUp;
        if (from.running)
            i.m_flags |= IsRunning;
        if (from.wifi) {
            i.m_type = Wifi;
        } else if (from.ethernet) {
            i.m_type = Ethernet;
            i.m_flags |= CanBroadcast | CanMulticast;
        }
        QString mac;
        for (std::size_t b = 0; b < from.hardwareAddress.size(); ++b) {
            char hex[4];
            std::snprintf(hex, sizeof hex, b ? ":%02X" : "%02X", from.hardwareAddress[b]);
            mac.append(QString::fromUtf8(hex));
        }
        i.m_hardware = mac;
        for (const QtPrivate::ZephyrAddress &address : from.addresses) {
            QNetworkAddressEntry entry;
            if (address.ipv6) {
                entry.setIp(QHostAddress(address.ip));
            } else {
                const auto v4 = [](const unsigned char *p) {
                    return QHostAddress(quint32(p[0]) << 24 | quint32(p[1]) << 16 | quint32(p[2]) << 8 | quint32(p[3]));
                };
                entry.setIp(v4(address.ip));
                if (address.hasMask)
                    entry.setNetmask(v4(address.mask));
            }
            i.m_entries.append(entry);
        }
        result.append(i);
    }
    return result;
#elif defined(_WIN32)
    // The list may grow between the call that says how long it is and the one that fills it.
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer;
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 4 && rc == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buffer.resize(size);
        rc = ::GetAdaptersAddresses(AF_UNSPEC, flags, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()),
                                    &size);
    }
    if (rc != NO_ERROR)
        return result;
    for (const IP_ADAPTER_ADDRESSES *a = reinterpret_cast<const IP_ADAPTER_ADDRESSES *>(buffer.data()); a;
         a = a->Next) {
        QNetworkInterface i;
        // The name is the one that if_nametoindex() takes, such as "ethernet_32769", as in Qt.
        char name[IF_MAX_STRING_SIZE + 1] = {};
        NET_LUID luid = a->Luid;
        if (::ConvertInterfaceLuidToNameA(&luid, name, sizeof name) == NO_ERROR)
            i.m_name = QString::fromUtf8(name);
        else
            i.m_name = QString::fromUtf8(a->AdapterName);
        i.m_index = static_cast<int>(a->IfIndex ? a->IfIndex : a->Ipv6IfIndex);
        i.m_mtu = a->Mtu > 0x7fffffffu ? 0 : static_cast<int>(a->Mtu);
        if (a->OperStatus == IfOperStatusUp)
            i.m_flags |= IsUp | IsRunning;
        if (!(a->Flags & IP_ADAPTER_NO_MULTICAST))
            i.m_flags |= CanMulticast;
        switch (a->IfType) {
        case IF_TYPE_SOFTWARE_LOOPBACK:
            i.m_type = Loopback;
            i.m_flags |= IsLoopBack;
            break;
        case IF_TYPE_ETHERNET_CSMACD:
            i.m_type = Ethernet;
            i.m_flags |= CanBroadcast;
            break;
        case IF_TYPE_IEEE80211:
            i.m_type = Wifi;
            i.m_flags |= CanBroadcast;
            break;
        case IF_TYPE_PPP:
            i.m_type = Ppp;
            i.m_flags |= IsPointToPoint;
            break;
        case IF_TYPE_TUNNEL:
        case IF_TYPE_PROP_VIRTUAL:
            i.m_type = Virtual;
            break;
        default:
            break;
        }
        QString mac;
        for (ULONG b = 0; b < a->PhysicalAddressLength; ++b) {
            char hex[4];
            std::snprintf(hex, sizeof hex, b ? ":%02X" : "%02X", a->PhysicalAddress[b]);
            mac.append(QString::fromUtf8(hex));
        }
        i.m_hardware = mac;
        for (const IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u; u = u->Next) {
            const sockaddr *sa = u->Address.lpSockaddr;
            if (!sa || (sa->sa_family != AF_INET && sa->sa_family != AF_INET6))
                continue;
            QNetworkAddressEntry entry;
            entry.setIp(toAddress(sa));
            const bool v6 = sa->sa_family == AF_INET6;
            entry.setNetmask(maskFromPrefix(u->OnLinkPrefixLength, v6));
            if (!v6 && i.m_flags.testFlag(CanBroadcast)) {
                bool ok = false;
                const quint32 ip = entry.ip().toIPv4Address(&ok);
                const quint32 mask = entry.netmask().toIPv4Address();
                if (ok)
                    entry.setBroadcast(QHostAddress(ip | ~mask));
            }
            i.m_entries.append(entry);
        }
        result.append(i);
    }
    return result;
#else
    ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0)
        return result;

    const auto find = [&](const char *name) -> QNetworkInterface & {
        const QString n = QString::fromUtf8(name);
        for (QNetworkInterface &i : result)
            if (i.m_name == n)
                return i;
        QNetworkInterface fresh;
        fresh.m_name = n;
        fresh.m_index = static_cast<int>(if_nametoindex(name));
        fresh.m_mtu = interfaceMtu(name);
        result.append(fresh);
        return result.last();
    };

    // The type and hardware address of an interface, from its link-layer entry; false for any other entry.
    const auto readLinkLayer = [](QNetworkInterface &i, const sockaddr *address) {
        QString mac;
#ifdef __APPLE__
        if (address->sa_family != AF_LINK)
            return false;
        // macOS does not tell Wi-Fi from wired Ethernet here; both are of type IFT_ETHER.
        const auto *dl = reinterpret_cast<const sockaddr_dl *>(address);
        if (dl->sdl_type == IFT_ETHER && i.m_type == Unknown)
            i.m_type = Ethernet;
        const auto *bytes = reinterpret_cast<const unsigned char *>(LLADDR(dl));
        for (int b = 0; b < dl->sdl_alen; ++b) {
            char hex[4];
            std::snprintf(hex, sizeof hex, b ? ":%02X" : "%02X", bytes[b]);
            mac.append(QString::fromUtf8(hex));
        }
#else
        if (address->sa_family != AF_PACKET)
            return false;
        const auto *ll = reinterpret_cast<const sockaddr_ll *>(address);
        if (ll->sll_hatype == ARPHRD_ETHER && i.m_type == Unknown)
            i.m_type = isWireless(i.m_name) ? Wifi : Ethernet;
        for (int b = 0; b < ll->sll_halen; ++b) {
            char hex[4];
            std::snprintf(hex, sizeof hex, b ? ":%02X" : "%02X", ll->sll_addr[b]);
            mac.append(QString::fromUtf8(hex));
        }
#endif
        i.m_hardware = mac;
        return true;
    };

    for (ifaddrs *a = list; a; a = a->ifa_next) {
        QNetworkInterface &i = find(a->ifa_name);
        i.m_flags = toFlags(a->ifa_flags);
        if (i.m_flags.testFlag(IsLoopBack))
            i.m_type = Loopback;
        else if (i.m_flags.testFlag(IsPointToPoint))
            i.m_type = Ppp;
        if (!a->ifa_addr)
            continue;
        if (readLinkLayer(i, a->ifa_addr))
            continue;
        const int family = a->ifa_addr->sa_family;
        if (family == AF_INET || family == AF_INET6) {
            QNetworkAddressEntry entry;
            entry.setIp(toAddress(a->ifa_addr));
            entry.setNetmask(toAddress(a->ifa_netmask));
            if (family == AF_INET && (a->ifa_flags & IFF_BROADCAST))
                entry.setBroadcast(toAddress(a->ifa_broadaddr));
            i.m_entries.append(entry);
        }
    }
    freeifaddrs(list);
    return result;
#endif
}

/*!
    Returns the IP addresses of every interface on the host.

    \sa allInterfaces()
*/
QList<QHostAddress> QNetworkInterface::allAddresses() {
    QList<QHostAddress> result;
    for (const QNetworkInterface &i : allInterfaces())
        for (const QNetworkAddressEntry &e : i.addressEntries())
            result.append(e.ip());
    return result;
}
