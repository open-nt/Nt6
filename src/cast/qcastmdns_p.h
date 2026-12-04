// MIT License - see LICENSE
#pragma once

// Just enough multicast DNS (RFC 6762) and DNS service discovery (RFC 6763) to find Cast devices: a question for the
// service, and the records of the answers to it.

#include <QtCast/qcastdiscovery.h>

#include <QtCore/qbytearray.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

namespace QtCast::Private {

inline constexpr char castService[] = "_googlecast._tcp.local";
inline constexpr quint16 mdnsPort = 5353;

// A question for the PTR records of `service`.
QByteArray mdnsQuery(const QString &service);

// What one reply says about the instances of a service.
struct MdnsInstance {
    QString name;   // the instance, as "Chromecast-Ultra-1686…._googlecast._tcp.local"
    QString target; // the host, from its SRV record
    quint16 port = 0;
    QHash<QByteArray, QByteArray> text; // its TXT record
    quint32 ttl = 0;                    // of its PTR record; 0 means it is going away
};

struct MdnsReply {
    QList<MdnsInstance> instances;      // the instances of `service` that the reply names
    QHash<QString, QHostAddress> hosts; // A and AAAA records, by host name
};

// The records of the reply `packet` that concern `service`; `ok` is false if the packet cannot be read.
MdnsReply parseMdnsReply(const QByteArray &packet, const QString &service, bool *ok);

// The device that `instance` of a reply describes, at `sender` if the reply gave no address.
DeviceInfo deviceFromInstance(const MdnsInstance &instance, const MdnsReply &reply, const QHostAddress &sender);

// Sends the questions of every Discovery to `address` and `port` instead of the multicast group (a null address
// goes back to the group), for the tests.
void setDiscoveryTarget(const QHostAddress &address, quint16 port);

} // namespace QtCast::Private
