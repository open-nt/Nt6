// MIT License - see LICENSE
#include <QtCast/qcastdiscovery.h>

#include "qcastmdns_p.h"

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qnetworkinterface.h>
#include <QtNetwork/qudpsocket.h>

#include <algorithm>

namespace QtCast {

namespace Private {

namespace {
QHostAddress &testTarget() {
    static QHostAddress address;
    return address;
}
quint16 &testPort() {
    static quint16 port = 0;
    return port;
}
} // namespace

// Sends the questions of every Discovery to `address` and `port` instead of the multicast group, for the tests.
void setDiscoveryTarget(const QHostAddress &address, quint16 port) {
    testTarget() = address;
    testPort() = port;
}

} // namespace Private

class DiscoveryPrivate {
public:
    explicit DiscoveryPrivate(Discovery *owner) : q(owner) {
        QObject::connect(&timer, &QTimer::timeout, q, [this] { tick(); });
    }

    void sendQuery();
    void openListener();
    void read(QUdpSocket *from);
    void tick();
    // How long a device may go unheard before it is taken as gone.
    qint64 lostAfter() const { return std::max<qint64>(3LL * interval, 15000); }

    struct Entry {
        DeviceInfo info;
        QElapsedTimer seen;
    };

    Discovery *q;
    QUdpSocket *socket = nullptr;   // asks, and takes the answers sent straight back
    QUdpSocket *listener = nullptr; // takes the answers sent to the multicast group
    QTimer timer;
    int interval = 10000;
    int queries = 0;
    QHash<QString, Entry> devices;
    QList<QString> order; // the ids in the order they were found
};

/*!
    \module NtCast
    \title Nt Cast C++ Classes
    \brief Classes that find Google Cast devices on the local network and play media on them.
    \cmaketarget Nt::Cast

    Nt Cast is a sender for Cast devices. QtCast::Discovery finds them with multicast DNS, QtCast::Device connects
    to one and follows its volume and applications, and QtCast::MediaController plays media on it. It needs only
    Nt Network. See \l{Using Nt Cast}.
*/

/*!
    \class QtCast::DeviceInfo
    \inmodule NtCast
    \since 6.1
    \brief The DeviceInfo struct describes a Cast device on the network.

    Discovery fills it in from what a device announces. To reach a device whose address is known, fill in
    \l address and leave the rest:

    \code
    QtCast::DeviceInfo info;
    info.address = QHostAddress(QStringLiteral("192.168.1.118"));
    device.connectToDevice(info);
    \endcode

    \sa QtCast::Discovery, QtCast::Device
*/

/*!
    \variable QtCast::DeviceInfo::id
    The device's own identifier, 32 hexadecimal digits that stay the same when its name or address changes.
*/

/*!
    \variable QtCast::DeviceInfo::name
    The name that the owner gave the device, such as "Living Room TV".
*/

/*!
    \variable QtCast::DeviceInfo::model
    The model, such as "Chromecast Ultra" or "Google Nest Hub Max".
*/

/*!
    \variable QtCast::DeviceInfo::statusText
    What the device says it is doing, such as the name of the application it runs, or empty when it is idle.
*/

/*!
    \variable QtCast::DeviceInfo::address
    The address that the device takes connections on.
*/

/*!
    \variable QtCast::DeviceInfo::port
    The port that the device takes connections on, 8009 unless it says otherwise.
*/

/*!
    \fn bool QtCast::DeviceInfo::isValid() const

    Returns \c true if the device has an address and a port to connect to; otherwise returns \c false.
*/

/*!
    \class QtCast::Discovery
    \inmodule NtCast
    \since 6.1
    \brief The Discovery class finds the Cast devices on the local network.

    Cast devices announce themselves with multicast DNS as the service \c{_googlecast._tcp}. A Discovery asks for
    them when it starts, again a second later, and then every interval(); each device that answers is reported once
    with deviceFound(), with deviceChanged() when its name, address or status changes, and with deviceLost() when it
    stops answering:

    \code
    QtCast::Discovery discovery;
    QObject::connect(&discovery, &QtCast::Discovery::deviceFound, [](const QtCast::DeviceInfo &device) {
        qDebug() << device.name << device.model << device.address;
    });
    discovery.start();
    \endcode

    The questions go out on each network interface that is up and can multicast, from a port of their own, so the
    devices answer that port directly and nothing else on the computer, such as Avahi, has to give up port 5353.

    \differences
    Nt only: Qt has no Cast module. IPv4 only.
    \enddifferences

    \sa QtCast::Device, {Using Nt Cast}
*/

/*!
    Constructs a discovery with the given \a parent. It does not look for devices until start().
*/
Discovery::Discovery(QObject *parent) : QObject(parent), d(std::make_unique<DiscoveryPrivate>(this)) {}

/*!
    Destroys the discovery.
*/
Discovery::~Discovery() = default;

/*!
    Returns \c true if the discovery is looking for devices; otherwise returns \c false.

    \sa start(), stop()
*/
bool Discovery::isActive() const { return d->socket != nullptr; }

/*!
    Returns the time between two questions, in milliseconds. The default is 10000.
*/
int Discovery::interval() const { return d->interval; }

/*!
    Sets the time between two questions to \a milliseconds (at least 250). A device is taken as lost when it has not
    answered for three intervals, and at least 15 seconds.
*/
void Discovery::setInterval(int milliseconds) {
    d->interval = std::max(milliseconds, 250);
    if (d->timer.isActive() && d->queries > 1)
        d->timer.setInterval(d->interval);
}

/*!
    Returns the devices found so far, in the order they were found.
*/
QList<DeviceInfo> Discovery::devices() const {
    QList<DeviceInfo> out;
    out.reserve(d->order.size());
    for (const QString &id : d->order)
        out.append(d->devices.value(id).info);
    return out;
}

/*!
    Returns the device with the given \a id, or an invalid DeviceInfo if none has been found.
*/
DeviceInfo Discovery::device(const QString &id) const { return d->devices.value(id).info; }

/*!
    Starts looking for devices. Devices found before stop() are forgotten.
*/
void Discovery::start() {
    if (d->socket)
        return;
    d->devices.clear();
    d->order.clear();
    d->socket = new QUdpSocket(this);
    if (!d->socket->bind(QHostAddress(QHostAddress::AnyIPv4), 0)) {
        delete d->socket;
        d->socket = nullptr;
        return;
    }
    connect(d->socket, &QUdpSocket::readyRead, this, [this] { d->read(d->socket); });
    d->openListener();
    d->queries = 0;
    d->sendQuery();
    d->timer.start(1000);
    emit activeChanged(true);
}

/*!
    Stops looking for devices. The devices found so far are kept.
*/
void Discovery::stop() {
    if (!d->socket)
        return;
    d->timer.stop();
    d->socket->deleteLater();
    d->socket = nullptr;
    if (d->listener) {
        d->listener->deleteLater();
        d->listener = nullptr;
    }
    emit activeChanged(false);
}

/*!
    Asks for devices now, as well as at the next interval.
*/
void Discovery::refresh() {
    if (d->socket)
        d->sendQuery();
}

/*!
    \fn void QtCast::Discovery::activeChanged(bool active)

    This signal is emitted when the discovery starts or stops looking for devices; \a active says which.
*/

/*!
    \fn void QtCast::Discovery::deviceFound(const QtCast::DeviceInfo &device)

    This signal is emitted when \a device answers for the first time.
*/

/*!
    \fn void QtCast::Discovery::deviceChanged(const QtCast::DeviceInfo &device)

    This signal is emitted when a device that was found announces a new name, model, status text, address or port;
    \a device is what it announces now.
*/

/*!
    \fn void QtCast::Discovery::deviceLost(const QString &id)

    This signal is emitted when the device whose identifier is \a id says goodbye, or has stopped answering.
*/

void DiscoveryPrivate::sendQuery() {
    ++queries;
    const QByteArray query = Private::mdnsQuery(QLatin1String(Private::castService));
    if (!Private::testTarget().isNull()) {
        socket->writeDatagram(query, Private::testTarget(), Private::testPort());
        return;
    }
    const QHostAddress group(QStringLiteral("224.0.0.251"));
    bool sent = false;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::CanMulticast) ||
            (flags & QNetworkInterface::IsLoopBack))
            continue;
        socket->setMulticastInterface(iface);
        sent = socket->writeDatagram(query, group, Private::mdnsPort) == query.size() || sent;
    }
    if (!sent) { // no interface could be told apart: the system's default
        socket->setMulticastInterface(QNetworkInterface());
        socket->writeDatagram(query, group, Private::mdnsPort);
    }
}

// Many responders answer a question with multicast however it was asked, so the group is listened to as well, on
// port 5353 shared with whatever else listens there. Without it, only the answers sent straight back are seen.
void DiscoveryPrivate::openListener() {
    if (!Private::testTarget().isNull())
        return;
    listener = new QUdpSocket(q);
    if (!listener->bind(QHostAddress(QHostAddress::AnyIPv4), Private::mdnsPort,
                        QAbstractSocket::ShareAddress | QAbstractSocket::ReuseAddressHint)) {
        delete listener;
        listener = nullptr;
        return;
    }
    const QHostAddress group(QStringLiteral("224.0.0.251"));
    bool joined = false;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces) {
        const auto flags = iface.flags();
        if ((flags & QNetworkInterface::IsUp) && (flags & QNetworkInterface::CanMulticast) &&
            !(flags & QNetworkInterface::IsLoopBack))
            joined = listener->joinMulticastGroup(group, iface) || joined;
    }
    if (!joined && !listener->joinMulticastGroup(group)) {
        delete listener;
        listener = nullptr;
        return;
    }
    QUdpSocket *from = listener;
    QObject::connect(listener, &QUdpSocket::readyRead, q, [this, from] { read(from); });
}

void DiscoveryPrivate::read(QUdpSocket *from) {
    while (from && from->hasPendingDatagrams()) {
        const qint64 size = from->pendingDatagramSize();
        QByteArray packet(static_cast<qsizetype>(std::max<qint64>(size, 0)), Qt::Uninitialized);
        QHostAddress sender;
        quint16 senderPort = 0;
        if (from->readDatagram(packet.data(), packet.size(), &sender, &senderPort) < 0)
            return;
        bool ok = false;
        const Private::MdnsReply reply = Private::parseMdnsReply(packet, QLatin1String(Private::castService), &ok);
        if (!ok)
            continue;
        for (const Private::MdnsInstance &instance : reply.instances) {
            const DeviceInfo info = Private::deviceFromInstance(instance, reply, sender);
            if (info.id.isEmpty())
                continue;
            if (instance.ttl == 0) { // the device says goodbye
                if (devices.remove(info.id)) {
                    order.removeAll(info.id);
                    emit q->deviceLost(info.id);
                }
                continue;
            }
            auto it = devices.find(info.id);
            if (it == devices.end()) {
                Entry entry;
                entry.info = info;
                entry.seen.start();
                devices.insert(info.id, entry);
                order.append(info.id);
                emit q->deviceFound(info);
                continue;
            }
            it->seen.start();
            DeviceInfo &known = it->info;
            // A reply may leave out the TXT record; what it does not say stays as it was.
            DeviceInfo merged = info;
            if (instance.text.isEmpty()) {
                merged.name = known.name;
                merged.model = known.model;
                merged.statusText = known.statusText;
            }
            if (instance.port == 0)
                merged.port = known.port;
            if (merged.name != known.name || merged.model != known.model || merged.statusText != known.statusText ||
                merged.address != known.address || merged.port != known.port) {
                known = merged;
                emit q->deviceChanged(known);
            }
        }
    }
}

void DiscoveryPrivate::tick() {
    sendQuery();
    if (queries == 2)
        timer.setInterval(interval);
    QList<QString> lost;
    for (auto it = devices.cbegin(); it != devices.cend(); ++it)
        if (it->seen.elapsed() > lostAfter())
            lost.append(it.key());
    for (const QString &id : lost) {
        devices.remove(id);
        order.removeAll(id);
        emit q->deviceLost(id);
    }
}

} // namespace QtCast

#include "moc_qcastdiscovery.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
