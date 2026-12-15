// MIT License - see LICENSE
//
// Linux traffic control over rtnetlink, for src/tsn/qtsnplatform_linux.cpp and the tests.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

class QTsnConfiguration;

namespace QtTsnPrivate {

// The rtnetlink messages that replace the root qdisc of interface `ifindex` with what `configuration` describes:
// first the removal of the root qdisc, then taprio (or mqprio, without a schedule), then etf and cbs on the queues.
QList<QByteArray> qdiscMessages(const QTsnConfiguration &configuration, int ifindex);
// The message that removes the root qdisc of `ifindex`.
QByteArray deleteRootQdiscMessage(int ifindex);
// Sends each message and waits for its acknowledgement. The first message may fail with ENOENT or EINVAL (there was
// no root qdisc to remove) when `firstMayFail` is set.
bool sendRouteMessages(const QList<QByteArray> &messages, bool firstMayFail, QString *error);

} // namespace QtTsnPrivate
