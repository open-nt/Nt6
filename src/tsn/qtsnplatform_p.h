// MIT License - see LICENSE
//
// The platform part of Nt Tsn. Linux has src/tsn/qtsnplatform_linux.cpp (POSIX clocks, PTP hardware clocks, ethtool,
// sysfs, socket options) and src/tsn/qtsnnetlink_linux.cpp (the tc qdiscs, set over rtnetlink). Zephyr has
// src/zephyr/qtsnplatform_zephyr.cpp (PTP clock devices, the Ethernet management requests for Qav, Qbv and TXTIME, and
// the socket options of the Zephyr network stack).
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <QtTsn/qtsntimesync.h>

class QTsnConfiguration;

// The shared state of QTsnClock.
class QTsnClockData {
public:
    QTsnClockData() = default;
    ~QTsnClockData();
    QTsnClockData(const QTsnClockData &) = delete;
    QTsnClockData &operator=(const QTsnClockData &) = delete;

    QString device;
    QString error;
    const void *handle = nullptr; // Zephyr: the PTP clock device
    int fd = -1;                  // Linux: the open /dev/ptpN
    int clockId = -1;             // what QTsnClock::nativeClockId() returns
    bool hardware = false;
};

namespace QtTsnPrivate {

constexpr qint64 NanosecondsPerSecond = 1000000000;

// --- Clocks ---------------------------------------------------------------------------------------

// Fills `data` with the system's clock of the network's time: CLOCK_TAI on Linux; on Zephyr the PTP clock of the
// first interface that has one, or else the kernel's real-time clock.
void initSystemClock(QTsnClockData *data);
// Opens the PTP clock `device` (/dev/ptp0 on Linux, a device name on Zephyr) into `data`.
bool openClockDevice(const QString &device, QTsnClockData *data);
// Opens the PTP clock of the network interface `name` into `data`.
bool openInterfaceClock(const QString &name, QTsnClockData *data);
// Reads the clock; returns -1 on error.
qint64 readClock(const QTsnClockData &clock);
// Sleeps until `time` by the clock. Returns false on error.
bool sleepUntil(const QTsnClockData &clock, qint64 time);
// The system's clock, as initSystemClock() fills it, shared by every caller.
const QTsnClockData &systemClock();

// --- Interfaces -----------------------------------------------------------------------------------

// What a platform can tell of an interface's hardware offloads.
enum Offload : unsigned {
    OffloadScheduling = 0x1,    // 802.1Qbv in hardware
    OffloadCreditShaping = 0x2, // 802.1Qav in hardware
    OffloadLaunchTime = 0x4,    // per-frame launch time
    OffloadPreemption = 0x8,    // 802.1Qbu/802.3br frame preemption (a MAC merge layer)
    OffloadKnown = 0x80000000U  // the platform reports offloads at all
};

struct InterfaceInfo {
    int index = 0;
    int transmitQueues = 0;
    int receiveQueues = 0;
    qint64 linkSpeed = -1;           // Mbit/s
    int clockIndex = -1;             // the N of /dev/ptpN on Linux; 0 on Zephyr when the interface has a PTP clock
    bool softwareTimestamps = false; // the kernel timestamps frames
    bool transmitTimestamps = false; // the NIC timestamps frames it sends
    bool receiveTimestamps = false;  // the NIC timestamps frames it receives
    unsigned offloads = 0;           // Offload flags
};

QStringList interfaceNames();
// Fills `info` for `name`; returns false if the interface does not exist.
bool interfaceInfo(const QString &name, InterfaceInfo *info);
bool setHardwareTimestamping(const QString &name, bool transmit, bool receive, QString *error);
// Installs `configuration` on the interface `name`, which `info` describes, after it was validated.
bool applyConfiguration(const QTsnConfiguration &configuration, const QString &name, const InterfaceInfo &info,
                        QString *error);
// Takes the interface back to the platform's defaults.
bool resetConfiguration(const QString &name, const InterfaceInfo &info, QString *error);
// Removes the stream filters of `chain` from the interface.
bool resetStreamFilters(const QString &name, const InterfaceInfo &info, int chain, QString *error);

// The state of an interface's frame preemption.
struct PreemptionState {
    bool supported = false;
    bool enabled = false;
    bool active = false;
    int verifyStatus = 0; // QTsnInterface::VerifyStatus
    int minFragmentSize = 0;
};
bool preemptionState(const QString &name, PreemptionState *state, QString *error);
// --- Time synchronisation -----------------------------------------------------------------------

// Asks the platform's gPTP daemon (ptp4l on Linux, Zephyr's gPTP stack) how the clock is synchronised. `serverPath`
// and `domain` are for ptp4l; `timeoutMs` bounds each request.
bool queryTimeSync(const QString &serverPath, int domain, int timeoutMs, QTsnTimeSync::Status *status, QString *error);

// The tc command lines that would install `configuration` on Linux.
QStringList trafficControlCommands(const QTsnConfiguration &configuration);

// --- Sockets --------------------------------------------------------------------------------------

// Each returns 0, or the errno value of the failure.
int setPriorityOption(int fd, int priority);
int bindToInterfaceOption(int fd, const QString &name);
int setLaunchTimeOption(int fd, const QTsnClockData &clock, bool deadlineMode, bool reportErrors);
int setTimestampingOption(int fd, bool software, bool hardware, bool transmitSoftware, bool transmitHardware);
// The receive timestamp in a control message (a cmsghdr), in nanoseconds, or -1 if it holds none.
qint64 receiveTimestamp(const void *controlMessage);

// One message from a socket's error queue.
struct ErrorQueueEntry {
    enum Kind { Other, LaunchTimeError, TransmitTimestamp };
    Kind kind = Other;
    quint32 id = 0;        // the datagram's number since transmit timestamps were turned on
    qint64 time = -1;      // when it left, in nanoseconds since the TAI epoch
    bool hardware = false; // the time is the NIC's
};
// Reads the next message from the socket's error queue into `entry`; false when the queue is empty.
bool readErrorQueue(int fd, ErrorQueueEntry *entry);

} // namespace QtTsnPrivate
