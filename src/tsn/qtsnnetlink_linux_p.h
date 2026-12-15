// MIT License - see LICENSE
//
// Linux traffic control over rtnetlink, and the MAC merge layer of frame preemption over ethtool's generic netlink
// family, for src/tsn/qtsnplatform_linux.cpp and the tests.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

#include <QtTsn/qtsnconfiguration.h>
#include <QtTsn/qtsninterface.h>

namespace QtTsnPrivate {

// The rtnetlink messages that replace the root qdisc of interface `ifindex` with what `configuration` describes:
// first the removal of the root qdisc, then taprio (or mqprio, without a schedule), then etf and cbs on the queues.
QList<QByteArray> qdiscMessages(const QTsnConfiguration &configuration, int ifindex);
// The message that removes the root qdisc of `ifindex`.
QByteArray deleteRootQdiscMessage(int ifindex);
// Sends each message and waits for its acknowledgement. The first message may fail with ENOENT or EINVAL (there was
// no root qdisc to remove) when `firstMayFail` is set.
bool sendRouteMessages(const QList<QByteArray> &messages, bool firstMayFail, QString *error);

// The ethtool request that turns the MAC merge layer of `ifindex` on or off, with verification and the smallest
// fragment, as ethtool --set-mm does; `family` is the number of ethtool's generic netlink family.
QByteArray macMergeSetMessage(quint16 family, int ifindex, const QTsnConfiguration::FramePreemption &preemption);
// The ethtool request for the state of the MAC merge layer of `ifindex`, as ethtool --show-mm sends it.
QByteArray macMergeGetMessage(quint16 family, int ifindex);
// The state in the kernel's reply to macMergeGetMessage().
QTsnInterface::PreemptionStatus macMergeStatusFromReply(const QByteArray &reply);
// Sets the MAC merge layer of `ifindex`. Fails if the driver has none (EOPNOTSUPP) or the kernel is older than 6.3.
bool setMacMerge(int ifindex, const QTsnConfiguration::FramePreemption &preemption, QString *error);
// Reads the state of the MAC merge layer of `ifindex`.
bool macMergeStatus(int ifindex, QTsnInterface::PreemptionStatus *status, QString *error);

} // namespace QtTsnPrivate
