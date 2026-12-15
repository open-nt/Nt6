// MIT License - see LICENSE
//
// Linux traffic control over rtnetlink, and the MAC merge layer over ethtool's generic netlink family, for
// src/tsn/qtsnplatform_linux.cpp and the tests.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtTsn/qtsnconfiguration.h>

namespace QtTsnPrivate {

// The constants of kernels newer than the oldest headers Nt builds with (Linux 5.14): their values are part of the
// kernel's ABI and never change.
namespace Netlink {
constexpr quint16 TaprioAttrTcEntry = 12;    // TCA_TAPRIO_ATTR_TC_ENTRY, Linux 6.3
constexpr quint16 TaprioTcEntryIndex = 1;    // TCA_TAPRIO_TC_ENTRY_INDEX
constexpr quint16 TaprioTcEntryMaxSdu = 2;   // TCA_TAPRIO_TC_ENTRY_MAX_SDU, Linux 6.3
constexpr quint16 TaprioTcEntryFp = 3;       // TCA_TAPRIO_TC_ENTRY_FP, Linux 6.6
constexpr quint16 MqprioAttrTcEntry = 5;     // TCA_MQPRIO_TC_ENTRY, Linux 6.6
constexpr quint16 MqprioTcEntryIndex = 1;    // TCA_MQPRIO_TC_ENTRY_INDEX
constexpr quint16 MqprioTcEntryFp = 2;       // TCA_MQPRIO_TC_ENTRY_FP
constexpr quint32 FpExpress = 1;             // TC_FP_EXPRESS
constexpr quint32 FpPreemptible = 2;         // TC_FP_PREEMPTIBLE
constexpr quint8 EthtoolMmGet = 42;          // ETHTOOL_MSG_MM_GET (and its reply), Linux 6.3
constexpr quint8 EthtoolMmSet = 43;          // ETHTOOL_MSG_MM_SET
constexpr quint16 EthtoolMmHeader = 1;       // ETHTOOL_A_MM_HEADER
constexpr quint16 EthtoolMmPmacEnabled = 2;  // ETHTOOL_A_MM_PMAC_ENABLED, u8
constexpr quint16 EthtoolMmTxEnabled = 3;    // ETHTOOL_A_MM_TX_ENABLED, u8
constexpr quint16 EthtoolMmTxActive = 4;     // ETHTOOL_A_MM_TX_ACTIVE, u8
constexpr quint16 EthtoolMmTxMinFrag = 5;    // ETHTOOL_A_MM_TX_MIN_FRAG_SIZE, u32
constexpr quint16 EthtoolMmRxMinFrag = 6;    // ETHTOOL_A_MM_RX_MIN_FRAG_SIZE, u32
constexpr quint16 EthtoolMmVerify = 7;       // ETHTOOL_A_MM_VERIFY_ENABLED, u8
constexpr quint16 EthtoolMmVerifyStatus = 8; // ETHTOOL_A_MM_VERIFY_STATUS, u8
constexpr quint16 EthtoolMmVerifyTime = 9;   // ETHTOOL_A_MM_VERIFY_TIME, u32
constexpr quint16 EthtoolHeaderDevName = 2;  // ETHTOOL_A_HEADER_DEV_NAME
} // namespace Netlink

// One rtnetlink request and the errors (positive errno values) that do not fail it.
struct RouteRequest {
    QByteArray message;
    QList<int> tolerated;
};

// The rtnetlink messages that replace the root qdisc of interface `ifindex` with what `configuration` describes:
// first the removal of the root qdisc, then taprio (or mqprio, without a schedule), then etf and cbs on the queues.
QList<QByteArray> qdiscMessages(const QTsnConfiguration &configuration, int ifindex);
// The message that removes the root qdisc of `ifindex`.
QByteArray deleteRootQdiscMessage(int ifindex);
// The clsact qdisc of `ifindex`, created if it is not there.
QByteArray clsactMessage(int ifindex);
// The message that removes every ingress filter of `chain` on `ifindex`.
QByteArray deleteIngressFiltersMessage(int ifindex, int chain);
// The flower filter, with its gate and police actions, of stream filter `index` of a configuration.
QByteArray streamFilterMessage(const QTsnStreamFilter &filter, int ifindex, int index);
// The requests that install the stream filters of `configuration`: clsact, the removal of the filters of each chain
// they use, and the filters. Empty when the configuration has none.
QList<RouteRequest> streamFilterRequests(const QTsnConfiguration &configuration, int ifindex);
// Everything apply() sends over rtnetlink, in order.
QList<RouteRequest> configurationRequests(const QTsnConfiguration &configuration, int ifindex);

// Sends each request and waits for its acknowledgement.
bool sendRouteRequests(const QList<RouteRequest> &requests, QString *error);
// Sends each message and waits for its acknowledgement. The first message may fail with ENOENT or EINVAL (there was
// no root qdisc to remove) when `firstMayFail` is set.
bool sendRouteMessages(const QList<QByteArray> &messages, bool firstMayFail, QString *error);

// --- The MAC merge layer (ethtool netlink) ----------------------------------------------------------

struct MacMergeState {
    bool pmacEnabled = false;
    bool transmitEnabled = false;
    bool transmitActive = false;
    bool verifyEnabled = false;
    int verifyStatus = 0; // ETHTOOL_MM_VERIFY_STATUS_*
    int transmitMinFragmentSize = 0;
    int receiveMinFragmentSize = 0;
    int verifyTime = 0;
};

// The message that asks the generic netlink controller for the id of the family `name`.
QByteArray familyQueryMessage(const char *name);
// The ETHTOOL_MSG_MM_SET message of family `family` for interface `name`: preemption on with `preemption`'s settings,
// or the transmit side off when `enable` is false.
QByteArray macMergeSetMessage(quint16 family, const QString &name, const QTsnConfiguration::FramePreemption &preemption,
                              bool enable);
// The ETHTOOL_MSG_MM_GET message of family `family` for interface `name`.
QByteArray macMergeGetMessage(quint16 family, const QString &name);
// Reads an ETHTOOL_MSG_MM_GET reply.
bool parseMacMergeReply(const QByteArray &reply, MacMergeState *state);

// Sets or queries the MAC merge layer of interface `name`. Return false and set `error` (and `code`, the errno value,
// if it is not null) on failure; EOPNOTSUPP means that the driver has no MAC merge layer, ENOENT or EINVAL a kernel
// without it.
bool setMacMerge(const QString &name, const QTsnConfiguration::FramePreemption &preemption, bool enable, QString *error,
                 int *code = nullptr);
bool queryMacMerge(const QString &name, MacMergeState *state, QString *error, int *code = nullptr);

} // namespace QtTsnPrivate
