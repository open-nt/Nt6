// MIT License - see LICENSE
//
// Linux: POSIX clocks and PTP hardware clocks (/dev/ptpN as a dynamic POSIX clock), the interface's queues and speed
// from sysfs, its timestamping and clock from ethtool, and the socket options of launch times and timestamps.
#include "qtsnplatform_p.h"
#include "qtsnnetlink_linux_p.h"

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>

#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <linux/errqueue.h>
#include <linux/ethtool.h>
#include <linux/net_tstamp.h>
#include <linux/sockios.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#ifndef SO_TXTIME
#define SO_TXTIME 61
#endif
#include <unistd.h>

QTsnClockData::~QTsnClockData() {
    if (fd >= 0)
        ::close(fd);
}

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

void initSystemClock(QTsnClockData *data) { data->clockId = CLOCK_TAI; }

const QTsnClockData &systemClock() {
    static const QTsnClockData *const tai = [] {
        auto *data = new QTsnClockData; // never freed: other static clocks may still read it at exit
        initSystemClock(data);
        return data;
    }();
    return *tai;
}

bool openClockDevice(const QString &device, QTsnClockData *data) {
    data->device = device;
    const int fd = ::open(QFile::encodeName(device).constData(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        data->error = QStringLiteral("%1: %2").arg(device, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    data->fd = fd;
    data->clockId = clockIdFromDescriptor(fd);
    data->hardware = true;
    timespec ts{};
    if (::clock_gettime(data->clockId, &ts) != 0) {
        data->error = QStringLiteral("%1 is not a clock: %2").arg(device, QString::fromLocal8Bit(std::strerror(errno)));
        data->clockId = -1;
        return false;
    }
    return true;
}

bool openInterfaceClock(const QString &name, QTsnClockData *data) {
    InterfaceInfo info;
    if (!interfaceInfo(name, &info)) {
        data->error = QStringLiteral("%1: no such interface").arg(name);
        return false;
    }
    if (info.clockIndex < 0) {
        data->error = QStringLiteral("%1 has no PTP hardware clock").arg(name);
        return false;
    }
    return openClockDevice(QStringLiteral("/dev/ptp%1").arg(info.clockIndex), data);
}

namespace {

qint64 readClockId(int clockId) {
    timespec ts{};
    if (::clock_gettime(clockId, &ts) != 0)
        return -1;
    return static_cast<qint64>(ts.tv_sec) * NanosecondsPerSecond + ts.tv_nsec;
}

bool sleepOn(int clockId, qint64 time) {
    timespec ts{};
    ts.tv_sec = static_cast<time_t>(time / NanosecondsPerSecond);
    ts.tv_nsec = static_cast<long>(time % NanosecondsPerSecond);
    int rc = 0;
    do {
        rc = ::clock_nanosleep(clockId, TIMER_ABSTIME, &ts, nullptr);
    } while (rc == EINTR);
    return rc == 0;
}

} // namespace

qint64 readClock(const QTsnClockData &clock) { return clock.clockId == -1 ? -1 : readClockId(clock.clockId); }

bool sleepUntil(const QTsnClockData &clock, qint64 time) {
    if (clock.clockId == -1)
        return false;
    if (!clock.hardware)
        return sleepOn(clock.clockId, time);
    // A dynamic clock cannot be slept on: sleep on the TAI clock for the time that matches, which phc2sys keeps close.
    const qint64 before = readClockId(CLOCK_TAI);
    const qint64 now = readClockId(clock.clockId);
    if (before < 0 || now < 0)
        return false;
    return sleepOn(CLOCK_TAI, before + (time - now));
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
            const unsigned flags = ts.so_timestamping;
            info->softwareTimestamps =
                (flags & SOF_TIMESTAMPING_SOFTWARE) != 0 && (flags & SOF_TIMESTAMPING_RX_SOFTWARE) != 0;
            info->transmitTimestamps =
                (flags & SOF_TIMESTAMPING_TX_HARDWARE) != 0 && (flags & SOF_TIMESTAMPING_RAW_HARDWARE) != 0;
            info->receiveTimestamps =
                (flags & SOF_TIMESTAMPING_RX_HARDWARE) != 0 && (flags & SOF_TIMESTAMPING_RAW_HARDWARE) != 0;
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

bool applyConfiguration(const QTsnConfiguration &configuration, const QString &name, const InterfaceInfo &info,
                        QString *error) {
    // The MAC merge layer first, so that the qdisc can make its classes preemptible.
    if (configuration.framePreemption().enabled && !setMacMerge(info.index, configuration.framePreemption(), error)) {
        *error = name + QStringLiteral(": ") + *error;
        return false;
    }
    return sendRouteMessages(qdiscMessages(configuration, info.index), true, error);
}

bool resetConfiguration(const QString &name, const InterfaceInfo &info, QString *error) {
    if (!sendRouteMessages({deleteRootQdiscMessage(info.index)}, true, error))
        return false;
    if (preemptionStatus(name, info).enabled && !setMacMerge(info.index, {}, error)) {
        *error = name + QStringLiteral(": ") + *error;
        return false;
    }
    return true;
}

QTsnInterface::PreemptionStatus preemptionStatus(const QString &name, const InterfaceInfo &info) {
    Q_UNUSED(name);
    QTsnInterface::PreemptionStatus status;
    QString error;
    // A driver without a MAC merge layer, or a kernel older than 6.3, refuses: no preemption.
    (void)macMergeStatus(info.index, &status, &error);
    return status;
}

int setPriorityOption(int fd, int priority) {
    return ::setsockopt(fd, SOL_SOCKET, SO_PRIORITY, &priority, sizeof priority) == 0 ? 0 : errno;
}

int bindToInterfaceOption(int fd, const QString &name) {
    const QByteArray n = name.toLocal8Bit();
    return ::setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, n.constData(), static_cast<socklen_t>(n.size())) == 0 ? 0
                                                                                                               : errno;
}

int setLaunchTimeOption(int fd, const QTsnClockData &clock, bool deadlineMode, bool reportErrors) {
    if (clock.hardware)
        return EINVAL; // etf schedules by a system clock
    sock_txtime txtime{};
    txtime.clockid = clock.clockId;
    txtime.flags = (deadlineMode ? static_cast<unsigned>(SOF_TXTIME_DEADLINE_MODE) : 0U) |
                   (reportErrors ? static_cast<unsigned>(SOF_TXTIME_REPORT_ERRORS) : 0U);
    return ::setsockopt(fd, SOL_SOCKET, SO_TXTIME, &txtime, sizeof txtime) == 0 ? 0 : errno;
}

int setTimestampingOption(int fd, bool software, bool hardware) {
    unsigned flags = 0;
    if (software)
        flags |= SOF_TIMESTAMPING_RX_SOFTWARE | SOF_TIMESTAMPING_SOFTWARE;
    if (hardware)
        flags |= SOF_TIMESTAMPING_RX_HARDWARE | SOF_TIMESTAMPING_RAW_HARDWARE;
    const int value = static_cast<int>(flags);
    return ::setsockopt(fd, SOL_SOCKET, SO_TIMESTAMPING, &value, sizeof value) == 0 ? 0 : errno;
}

qint64 receiveTimestamp(const void *controlMessage) {
    const auto *message = static_cast<const cmsghdr *>(controlMessage);
    if (message->cmsg_level != SOL_SOCKET || message->cmsg_type != SO_TIMESTAMPING)
        return -1;
    scm_timestamping ts{};
    std::memcpy(&ts, CMSG_DATA(message), sizeof ts);
    if (ts.ts[2].tv_sec || ts.ts[2].tv_nsec)
        return static_cast<qint64>(ts.ts[2].tv_sec) * NanosecondsPerSecond + ts.ts[2].tv_nsec;
    if (ts.ts[0].tv_sec || ts.ts[0].tv_nsec) {
        // Software timestamps are by CLOCK_REALTIME; TAI is ahead of it by whole seconds.
        const qint64 tai = readClockId(CLOCK_TAI) - readClockId(CLOCK_REALTIME);
        const qint64 seconds = (tai + NanosecondsPerSecond / 2) / NanosecondsPerSecond;
        return (static_cast<qint64>(ts.ts[0].tv_sec) + seconds) * NanosecondsPerSecond + ts.ts[0].tv_nsec;
    }
    return -1;
}

int takeLaunchTimeErrors(int fd) {
    int errors = 0;
    for (;;) {
        char data[64];
        iovec iov{data, sizeof data};
        alignas(cmsghdr) char control[256];
        msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof control;
        if (::recvmsg(fd, &msg, MSG_ERRQUEUE | MSG_DONTWAIT) < 0)
            break;
        for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            const bool v4 = c->cmsg_level == SOL_IP && c->cmsg_type == IP_RECVERR;
            const bool v6 = c->cmsg_level == SOL_IPV6 && c->cmsg_type == IPV6_RECVERR;
            if (!v4 && !v6)
                continue;
            sock_extended_err ee{};
            std::memcpy(&ee, CMSG_DATA(c), sizeof ee);
            if (ee.ee_origin == SO_EE_ORIGIN_TXTIME)
                ++errors;
        }
    }
    return errors;
}

// --- Time synchronization -------------------------------------------------------------------------

int openPtpManagement(const QString &path, QString *error) {
    const QByteArray name = QFile::encodeName(path);
    sockaddr_un peer{};
    if (name.isEmpty() || static_cast<std::size_t>(name.size()) >= sizeof(peer.sun_path)) {
        *error = QStringLiteral("%1 is not a socket path ptp4l can have").arg(path);
        return -1;
    }
    const int fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        *error = QString::fromLocal8Bit(std::strerror(errno));
        return -1;
    }
    // An address of the monitor's own for ptp4l to answer to: one the kernel picks, in the abstract namespace, so
    // that no file is left behind.
    sockaddr_un self{};
    self.sun_family = AF_UNIX;
    peer.sun_family = AF_UNIX;
    std::memcpy(peer.sun_path, name.constData(), static_cast<std::size_t>(name.size()));
    if (::bind(fd, reinterpret_cast<const sockaddr *>(&self), sizeof(sa_family_t)) < 0 ||
        ::connect(fd, reinterpret_cast<const sockaddr *>(&peer), sizeof(peer)) < 0) {
        const int e = errno;
        ::close(fd);
        if (e == ENOENT || e == ECONNREFUSED)
            *error = QStringLiteral("ptp4l is not running: nothing answers on %1").arg(path);
        else if (e == EACCES || e == EPERM)
            *error = QStringLiteral("no permission to use %1: run as root, or give ptp4l a uds_file_mode that lets "
                                    "this user in")
                         .arg(path);
        else
            *error = QStringLiteral("cannot reach ptp4l on %1: %2").arg(path, QString::fromLocal8Bit(std::strerror(e)));
        return -1;
    }
    return fd;
}

bool sendPtpManagement(int fd, const QByteArray &message, QString *error) {
    if (::send(fd, message.constData(), static_cast<std::size_t>(message.size()), MSG_NOSIGNAL) == message.size())
        return true;
    const int e = errno;
    *error = e == ECONNREFUSED || e == ENOENT
                 ? QStringLiteral("ptp4l has stopped")
                 : QStringLiteral("cannot ask ptp4l: %1").arg(QString::fromLocal8Bit(std::strerror(e)));
    return false;
}

QList<QByteArray> receivePtpManagement(int fd) {
    QList<QByteArray> messages;
    char buffer[1500];
    for (;;) {
        const ssize_t n = ::recv(fd, buffer, sizeof(buffer), 0);
        if (n <= 0)
            break;
        messages.append(QByteArray(buffer, static_cast<qsizetype>(n)));
    }
    return messages;
}

void closePtpManagement(int fd) { ::close(fd); }

// ptp4l is asked over its socket.
bool nativePtpStatus(QTsnMonitor::PtpStatus *) { return false; }

} // namespace QtTsnPrivate
