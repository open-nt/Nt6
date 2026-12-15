// MIT License - see LICENSE
//
// The platform part of Nt Tsn. Linux has src/tsn/qtsnplatform_linux.cpp (POSIX clocks, PTP hardware clocks, ethtool,
// sysfs) and src/tsn/qtsnnetlink_linux.cpp (the tc qdiscs, set over rtnetlink). A Zephyr port provides the same
// functions in src/zephyr/.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

class QTsnConfiguration;

// The shared state of QTsnClock: the clock id and, for a PTP hardware clock, the open device.
class QTsnClockData {
public:
    QTsnClockData() = default;
    ~QTsnClockData();
    QTsnClockData(const QTsnClockData &) = delete;
    QTsnClockData &operator=(const QTsnClockData &) = delete;

    QString device;
    QString error;
    int fd = -1;
    int clockId = -1;
    bool hardware = false;
};

namespace QtTsnPrivate {

constexpr qint64 NanosecondsPerSecond = 1000000000;

// The clock id of the system's TAI clock.
int systemClockId();
// Opens the PTP hardware clock `device` (such as /dev/ptp0) into `data`.
bool openClockDevice(const QString &device, QTsnClockData *data);
// Reads `clockId`; returns -1 on error.
qint64 readClock(int clockId);
// Sleeps until `time` on `clockId`, which must be a clock that clock_nanosleep() accepts. Returns false on error.
bool sleepUntil(int clockId, qint64 time);
// Closes a descriptor that openClockDevice() opened.
void closeClockDevice(int fd);

// --- Interfaces -----------------------------------------------------------------------------------

struct InterfaceInfo {
    int index = 0;
    int transmitQueues = 0;
    int receiveQueues = 0;
    qint64 linkSpeed = -1;     // Mbit/s
    int clockIndex = -1;       // the N of /dev/ptpN
    unsigned timestamping = 0; // SOF_TIMESTAMPING_* that the driver reports
};

QStringList interfaceNames();
// Fills `info` for `name`; returns false if the interface does not exist.
bool interfaceInfo(const QString &name, InterfaceInfo *info);
bool setHardwareTimestamping(const QString &name, bool transmit, bool receive, QString *error);
bool timestampingHasSoftware(unsigned flags);
bool timestampingHasHardwareTransmit(unsigned flags);
bool timestampingHasHardwareReceive(unsigned flags);

// --- Traffic control ------------------------------------------------------------------------------

// The rtnetlink messages that replace the root qdisc of interface `ifindex` with what `configuration` describes:
// first the removal of the root qdisc, then taprio (or mqprio, without a schedule), then etf and cbs on the queues.
QList<QByteArray> qdiscMessages(const QTsnConfiguration &configuration, int ifindex);
// The message that removes the root qdisc of `ifindex`.
QByteArray deleteRootQdiscMessage(int ifindex);
// Sends each message and waits for its acknowledgement. The first message may fail with ENOENT or EINVAL (there was
// no root qdisc to remove) when `firstMayFail` is set.
bool sendRouteMessages(const QList<QByteArray> &messages, bool firstMayFail, QString *error);
// The tc command lines that do the same as qdiscMessages().
QStringList trafficControlCommands(const QTsnConfiguration &configuration);

} // namespace QtTsnPrivate
