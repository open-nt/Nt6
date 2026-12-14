// MIT License - see LICENSE
//
// Linux: POSIX clocks and PTP hardware clocks (/dev/ptpN as a dynamic POSIX clock), the interface's queues and speed
// from sysfs, and its timestamping and clock from ethtool.
#include "qtsnplatform_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>

#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <linux/ethtool.h>
#include <linux/net_tstamp.h>
#include <linux/sockios.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

QTsnClockData::~QTsnClockData() { QtTsnPrivate::closeClockDevice(fd); }

namespace QtTsnPrivate {

namespace {

// A dynamic POSIX clock is named by its descriptor, as FD_TO_CLOCKID() in the kernel's documentation does it.
int clockIdFromDescriptor(int fd) { return static_cast<int>((~static_cast<unsigned>(fd) << 3) | 3U); }

class Socket {
public:
    Socket() : fd(::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) {}
    ~Socket() {
        if (fd >= 0)
            ::close(fd);
    }
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;
    int fd;
};

bool fillRequest(const QString &name, ifreq *request) {
    const QByteArray n = name.toLocal8Bit();
    if (n.isEmpty() || n.size() >= IFNAMSIZ)
        return false;
    std::memset(request, 0, sizeof *request);
    std::memcpy(request->ifr_name, n.constData(), static_cast<std::size_t>(n.size()));
    return true;
}

} // namespace

int systemClockId() { return CLOCK_TAI; }

bool openClockDevice(const QString &device, QTsnClockData *data) {
    const int fd = ::open(QFile::encodeName(device).constData(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        data->error = QStringLiteral("%1: %2").arg(device, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    data->fd = fd;
    data->clockId = clockIdFromDescriptor(fd);
    data->device = device;
    data->hardware = true;
    timespec ts{};
    if (::clock_gettime(data->clockId, &ts) != 0) {
        data->error = QStringLiteral("%1 is not a clock: %2").arg(device, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    return true;
}

void closeClockDevice(int fd) {
    if (fd >= 0)
        ::close(fd);
}

qint64 readClock(int clockId) {
    timespec ts{};
    if (::clock_gettime(clockId, &ts) != 0)
        return -1;
    return static_cast<qint64>(ts.tv_sec) * NanosecondsPerSecond + ts.tv_nsec;
}

bool sleepUntil(int clockId, qint64 time) {
    timespec ts{};
    ts.tv_sec = static_cast<time_t>(time / NanosecondsPerSecond);
    ts.tv_nsec = static_cast<long>(time % NanosecondsPerSecond);
    int rc = 0;
    do {
        rc = ::clock_nanosleep(clockId, TIMER_ABSTIME, &ts, nullptr);
    } while (rc == EINTR);
    return rc == 0;
}

QStringList interfaceNames() {
    QStringList names;
    if (struct if_nameindex *list = ::if_nameindex()) {
        for (const struct if_nameindex *i = list; i->if_index != 0 && i->if_name; ++i)
            names.append(QString::fromLocal8Bit(i->if_name));
        ::if_freenameindex(list);
    }
    return names;
}

bool interfaceInfo(const QString &name, InterfaceInfo *info) {
    *info = InterfaceInfo();
    const QByteArray n = name.toLocal8Bit();
    info->index = static_cast<int>(::if_nametoindex(n.constData()));
    if (info->index == 0)
        return false;

    const QString sys = QStringLiteral("/sys/class/net/") + name;
    const QStringList queues = QDir(sys + QStringLiteral("/queues")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &q : queues) {
        if (q.startsWith(QLatin1String("tx-")))
            ++info->transmitQueues;
        else if (q.startsWith(QLatin1String("rx-")))
            ++info->receiveQueues;
    }
    QFile speed(sys + QStringLiteral("/speed"));
    if (speed.open(QIODevice::ReadOnly)) {
        bool ok = false;
        const qint64 mbits = speed.readAll().trimmed().toLongLong(&ok);
        if (ok && mbits > 0)
            info->linkSpeed = mbits;
    }

    Socket s;
    ifreq request{};
    if (s.fd >= 0 && fillRequest(name, &request)) {
        ethtool_ts_info ts{};
        ts.cmd = ETHTOOL_GET_TS_INFO;
        request.ifr_data = reinterpret_cast<char *>(&ts);
        if (::ioctl(s.fd, SIOCETHTOOL, &request) == 0) {
            info->timestamping = ts.so_timestamping;
            info->clockIndex = ts.phc_index;
        }
    }
    return true;
}

bool setHardwareTimestamping(const QString &name, bool transmit, bool receive, QString *error) {
    Socket s;
    ifreq request{};
    if (s.fd < 0 || !fillRequest(name, &request)) {
        *error = QStringLiteral("%1: no such interface").arg(name);
        return false;
    }
    hwtstamp_config config{};
    config.tx_type = transmit ? HWTSTAMP_TX_ON : HWTSTAMP_TX_OFF;
    config.rx_filter = receive ? HWTSTAMP_FILTER_ALL : HWTSTAMP_FILTER_NONE;
    request.ifr_data = reinterpret_cast<char *>(&config);
    if (::ioctl(s.fd, SIOCSHWTSTAMP, &request) != 0) {
        *error =
            QStringLiteral("%1: hardware timestamping: %2").arg(name, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    return true;
}

bool timestampingHasSoftware(unsigned flags) {
    return (flags & SOF_TIMESTAMPING_SOFTWARE) != 0 && (flags & SOF_TIMESTAMPING_RX_SOFTWARE) != 0;
}

bool timestampingHasHardwareTransmit(unsigned flags) {
    return (flags & SOF_TIMESTAMPING_TX_HARDWARE) != 0 && (flags & SOF_TIMESTAMPING_RAW_HARDWARE) != 0;
}

bool timestampingHasHardwareReceive(unsigned flags) {
    return (flags & SOF_TIMESTAMPING_RX_HARDWARE) != 0 && (flags & SOF_TIMESTAMPING_RAW_HARDWARE) != 0;
}

} // namespace QtTsnPrivate
