// MIT License - see LICENSE
//
// QBluetoothServiceDiscoveryAgent on Linux: the devices come from a QBluetoothDeviceDiscoveryAgent (or the one remote
// address set), the services of each either from the UUIDs that BlueZ knows of it (MinimalDiscovery) or from its SDP
// server, which NtSdp::Client asks over L2CAP (FullDiscovery).
#include <QtBluetooth/qbluetoothservicediscoveryagent.h>

#include <QtBluetooth/qbluetoothdevicediscoveryagent.h>

#include "qbluetoothsdp_p.h"
#include "qbluez_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

class QBluetoothServiceDiscoveryAgentPrivate {
public:
    QBluetoothServiceDiscoveryAgent *q = nullptr;
    QBluetoothAddress adapterAddress;
    QBluetoothAddress remote;
    QList<QBluetoothUuid> filter;
    QList<QBluetoothServiceInfo> services;
    QList<QBluetoothDeviceInfo> queue;
    QBluetoothDeviceDiscoveryAgent *deviceAgent = nullptr;
    NtSdp::Client *client = nullptr;
    QString errorText;
    QBluetoothServiceDiscoveryAgent::Error error = QBluetoothServiceDiscoveryAgent::NoError;
    QBluetoothServiceDiscoveryAgent::DiscoveryMode mode = QBluetoothServiceDiscoveryAgent::MinimalDiscovery;
    quint64 round = 0;
    bool active = false;

    void fail(QBluetoothServiceDiscoveryAgent::Error code, const QString &text) {
        error = code;
        errorText = text;
        emit q->errorOccurred(code);
    }
    void reset() {
        active = false;
        ++round;
        queue.clear();
        if (deviceAgent) {
            deviceAgent->disconnect(q);
            deviceAgent->stop();
            deviceAgent->deleteLater();
            deviceAgent = nullptr;
        }
        if (client) {
            client->disconnect(q);
            client->deleteLater();
            client = nullptr;
        }
    }
    bool matches(const QBluetoothServiceInfo &info) const {
        if (filter.isEmpty())
            return true;
        const QList<QBluetoothUuid> classes = info.serviceClassUuids();
        for (const QBluetoothUuid &uuid : filter)
            if (classes.contains(uuid) || info.serviceUuid() == uuid)
                return true;
        return false;
    }
    void add(const QBluetoothServiceInfo &info) {
        if (!matches(info))
            return;
        for (const QBluetoothServiceInfo &known : std::as_const(services)) {
            if (known.device().address() == info.device().address() &&
                known.serviceClassUuids() == info.serviceClassUuids() &&
                known.serverChannel() == info.serverChannel() &&
                known.protocolServiceMultiplexer() == info.protocolServiceMultiplexer() &&
                known.serviceName() == info.serviceName())
                return;
        }
        services.append(info);
        emit q->serviceDiscovered(info);
    }
    // The services that BlueZ lists for the device; false if it does not know the device.
    bool addKnown(const QBluetoothDeviceInfo &device) {
        NtBluez::Manager *manager = NtBluez::Manager::instance();
        const QString path = manager->devicePath(manager->adapterPath(adapterAddress), device.address());
        if (path.isEmpty())
            return false;
        const QVariantMap properties = manager->properties(path, NtBluez::deviceInterface);
        const QBluetoothDeviceInfo info = device.name().isEmpty() ? NtBluez::deviceInfo(properties) : device;
        const QList<QBluetoothUuid> uuids = NtBluez::uuidList(properties.value(QStringLiteral("UUIDs")));
        const QPointer<QBluetoothServiceDiscoveryAgent> alive(q);
        const quint64 mine = round;
        for (const QBluetoothUuid &uuid : uuids) {
            QBluetoothServiceInfo service;
            service.setDevice(info);
            QBluetoothServiceInfo::Sequence classes;
            classes.append(QVariant::fromValue(uuid));
            service.setAttribute(QBluetoothServiceInfo::ServiceClassIds, classes);
            service.setServiceUuid(uuid);
            bool ok = false;
            const quint16 shortUuid = uuid.toUInt16(&ok);
            if (ok)
                service.setServiceName(
                    QBluetoothUuid::serviceClassToString(static_cast<QBluetoothUuid::ServiceClassUuid>(shortUuid)));
            add(service);
            if (!alive || mine != round)
                return true;
        }
        return true;
    }
    void next();
    void start(QBluetoothServiceDiscoveryAgent::DiscoveryMode how);
};

void QBluetoothServiceDiscoveryAgentPrivate::next() {
    if (!active)
        return;
    const QPointer<QBluetoothServiceDiscoveryAgent> alive(q);
    const quint64 mine = round;
    while (!queue.isEmpty()) {
        const QBluetoothDeviceInfo device = queue.takeFirst();
        if (mode == QBluetoothServiceDiscoveryAgent::MinimalDiscovery && addKnown(device)) {
            if (!alive || mine != round)
                return;
            continue;
        }
        // Ask the device itself.
        client = new NtSdp::Client(adapterAddress, device, q);
        QObject::connect(client, &NtSdp::Client::finished, q, [this, mine](const QList<QBluetoothServiceInfo> &found) {
            if (mine != round)
                return;
            client->deleteLater();
            client = nullptr;
            const QPointer<QBluetoothServiceDiscoveryAgent> self(q);
            for (const QBluetoothServiceInfo &info : found) {
                add(info);
                if (!self || mine != round)
                    return;
            }
            next();
        });
        QObject::connect(client, &NtSdp::Client::failed, q, [this, mine, device](const QString &) {
            if (mine != round)
                return;
            client->deleteLater();
            client = nullptr;
            // A device that cannot be reached: what BlueZ knows of it is better than nothing.
            const QPointer<QBluetoothServiceDiscoveryAgent> self(q);
            addKnown(device);
            if (self && mine == round)
                next();
        });
        client->start(filter);
        return;
    }
    active = false;
    emit q->finished();
}

void QBluetoothServiceDiscoveryAgentPrivate::start(QBluetoothServiceDiscoveryAgent::DiscoveryMode how) {
    if (active)
        return;
    error = QBluetoothServiceDiscoveryAgent::NoError;
    errorText.clear();
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QString adapter = manager->adapterPath(adapterAddress);
    if (adapter.isEmpty()) {
        fail(QBluetoothServiceDiscoveryAgent::InvalidBluetoothAdapterError,
             QStringLiteral("There is no Bluetooth adapter, or BlueZ is not running"));
        return;
    }
    if (!manager->property(adapter, NtBluez::adapterInterface, "Powered").toBool()) {
        fail(QBluetoothServiceDiscoveryAgent::PoweredOffError, QStringLiteral("The Bluetooth adapter is powered off"));
        return;
    }
    mode = how;
    active = true;
    ++round;
    if (!remote.isNull()) {
        const QString path = manager->devicePath(adapter, remote);
        QBluetoothDeviceInfo device = path.isEmpty()
                                          ? QBluetoothDeviceInfo(remote, QString(), 0)
                                          : NtBluez::deviceInfo(manager->properties(path, NtBluez::deviceInterface));
        queue.append(device);
        const QPointer<QBluetoothServiceDiscoveryAgent> alive(q);
        const quint64 mine = round;
        QTimer::singleShot(0, q, [this, alive, mine] {
            if (alive && mine == round)
                next();
        });
        return;
    }
    deviceAgent = new QBluetoothDeviceDiscoveryAgent(adapterAddress, q);
    const quint64 mine = round;
    QObject::connect(deviceAgent, &QBluetoothDeviceDiscoveryAgent::finished, q, [this, mine] {
        if (mine != round)
            return;
        queue = deviceAgent->discoveredDevices();
        deviceAgent->deleteLater();
        deviceAgent = nullptr;
        next();
    });
    QObject::connect(deviceAgent, &QBluetoothDeviceDiscoveryAgent::errorOccurred, q,
                     [this, mine](QBluetoothDeviceDiscoveryAgent::Error code) {
                         if (mine != round)
                             return;
                         const QString text = deviceAgent->errorString();
                         reset();
                         fail(code == QBluetoothDeviceDiscoveryAgent::PoweredOffError
                                  ? QBluetoothServiceDiscoveryAgent::PoweredOffError
                              : code == QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError
                                  ? QBluetoothServiceDiscoveryAgent::InvalidBluetoothAdapterError
                                  : QBluetoothServiceDiscoveryAgent::InputOutputError,
                              text);
                     });
    deviceAgent->start(QBluetoothDeviceDiscoveryAgent::ClassicMethod);
}

/*!
    \class QBluetoothServiceDiscoveryAgent
    \inmodule NtBluetooth
    \brief The QBluetoothServiceDiscoveryAgent class finds the services that Bluetooth devices offer.
    \since Nt 6.5

    Classic Bluetooth devices list their services in their SDP (Service Discovery Protocol) server: a serial port, an
    OBEX object push, a hands-free unit. The agent finds them, on one device set with setRemoteAddress(), or on every
    device that a classic device discovery finds, and reports each with serviceDiscovered():

    \code
    auto *agent = new QBluetoothServiceDiscoveryAgent(this);
    agent->setRemoteAddress(QBluetoothAddress("00:11:22:33:44:55"));
    agent->setUuidFilter(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    connect(agent, &QBluetoothServiceDiscoveryAgent::serviceDiscovered, this, [](const QBluetoothServiceInfo &info) {
        qDebug() << info.serviceName() << info.serverChannel();
    });
    agent->start(QBluetoothServiceDiscoveryAgent::FullDiscovery);
    \endcode

    MinimalDiscovery is quick: it reports the service classes that BlueZ remembers of each device, without channels or
    names of their own, so QBluetoothSocket::connectToService() looks the channel up when it connects. FullDiscovery
    asks each device's SDP server for its complete records, with their channels, names and attributes; a device that
    cannot be reached falls back to what BlueZ remembers of it.

    Low Energy devices list their services in GATT instead; use QLowEnergyController for those.

    \differences
    MinimalDiscovery never connects to a device that BlueZ knows; for one that it does not know it asks the device, as
    FullDiscovery does. A device that cannot be reached during a FullDiscovery is not an error. Only Linux with BlueZ is
    supported.
    \enddifferences

    \sa QBluetoothServiceInfo, QBluetoothSocket, QBluetoothDeviceDiscoveryAgent
*/

/*!
    \enum QBluetoothServiceDiscoveryAgent::Error

    The errors that error() reports.

    \value NoError Nothing went wrong.
    \value InputOutputError Discovering the devices failed.
    \value PoweredOffError The adapter is powered off.
    \value InvalidBluetoothAdapterError There is no such adapter, no adapter at all, or BlueZ is not running.
    \value MissingPermissionsError The application may not discover services.
    \value UnknownError Something else went wrong.
*/

/*!
    \enum QBluetoothServiceDiscoveryAgent::DiscoveryMode

    How much to find out.

    \value MinimalDiscovery The service classes that are known of each device, quickly.
    \value FullDiscovery The complete records, from each device's SDP server.
*/

/*!
    Constructs an agent that uses the default adapter, with the given \a parent.
*/
QBluetoothServiceDiscoveryAgent::QBluetoothServiceDiscoveryAgent(QObject *parent)
    : QBluetoothServiceDiscoveryAgent(QBluetoothAddress(), parent) {}

/*!
    Constructs an agent that uses the adapter whose address is \a deviceAdapter, with the given \a parent. A null
    address picks the default adapter.
*/
QBluetoothServiceDiscoveryAgent::QBluetoothServiceDiscoveryAgent(const QBluetoothAddress &deviceAdapter,
                                                                 QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothServiceDiscoveryAgentPrivate>()) {
    d->q = this;
    d->adapterAddress = deviceAdapter;
}

/*!
    Destroys the agent and stops what it does, without emitting canceled().
*/
QBluetoothServiceDiscoveryAgent::~QBluetoothServiceDiscoveryAgent() { d->reset(); }

/*!
    Returns \c true while the agent discovers.
*/
bool QBluetoothServiceDiscoveryAgent::isActive() const { return d->active; }

/*!
    Returns the last error.
*/
QBluetoothServiceDiscoveryAgent::Error QBluetoothServiceDiscoveryAgent::error() const { return d->error; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString QBluetoothServiceDiscoveryAgent::errorString() const { return d->errorText; }

/*!
    Returns the services found so far. start() adds to them; clear() empties the list.
*/
QList<QBluetoothServiceInfo> QBluetoothServiceDiscoveryAgent::discoveredServices() const { return d->services; }

/*!
    Reports only the services with at least one of \a uuids among their service classes or as their service UUID. An
    empty list reports every service.
*/
void QBluetoothServiceDiscoveryAgent::setUuidFilter(const QList<QBluetoothUuid> &uuids) { d->filter = uuids; }

/*!
    \overload

    Reports only the services with \a uuid among their service classes or as their service UUID.
*/
void QBluetoothServiceDiscoveryAgent::setUuidFilter(const QBluetoothUuid &uuid) { d->filter = {uuid}; }

/*!
    Returns the UUIDs that the services are filtered by.
*/
QList<QBluetoothUuid> QBluetoothServiceDiscoveryAgent::uuidFilter() const { return d->filter; }

/*!
    Looks for services on the device at \a address only, without a device discovery first. A null address looks on
    every device that a discovery finds. Returns \c false, and changes nothing, while the agent discovers.
*/
bool QBluetoothServiceDiscoveryAgent::setRemoteAddress(const QBluetoothAddress &address) {
    if (d->active)
        return false;
    d->remote = address;
    return true;
}

/*!
    Returns the device that the agent looks on, or a null address for every device that a discovery finds.
*/
QBluetoothAddress QBluetoothServiceDiscoveryAgent::remoteAddress() const { return d->remote; }

/*!
    Starts looking for services, as \a mode says. finished() comes when every device has been asked. Does nothing if
    the agent discovers already.
*/
void QBluetoothServiceDiscoveryAgent::start(DiscoveryMode mode) { d->start(mode); }

/*!
    Stops looking and emits canceled(). Does nothing if the agent does not discover.
*/
void QBluetoothServiceDiscoveryAgent::stop() {
    if (!d->active)
        return;
    d->reset();
    emit canceled();
}

/*!
    Forgets the services found. Does nothing while the agent discovers.
*/
void QBluetoothServiceDiscoveryAgent::clear() {
    if (!d->active)
        d->services.clear();
}

/*!
    \fn void QBluetoothServiceDiscoveryAgent::serviceDiscovered(const QBluetoothServiceInfo &info)

    Emitted when the service \a info is found.
*/

/*!
    \fn void QBluetoothServiceDiscoveryAgent::finished()

    Emitted when every device has been asked.
*/

/*!
    \fn void QBluetoothServiceDiscoveryAgent::canceled()

    Emitted when stop() ends a discovery.
*/

/*!
    \fn void QBluetoothServiceDiscoveryAgent::errorOccurred(QBluetoothServiceDiscoveryAgent::Error error)

    Emitted when discovery fails with \a error. It has stopped.
*/

#include "moc_qbluetoothservicediscoveryagent.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
