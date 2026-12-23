// MIT License - see LICENSE
//
// QBluetoothDeviceDiscoveryAgent on BlueZ: Adapter1.SetDiscoveryFilter and StartDiscovery, and the devices that the
// daemon adds and updates while it discovers.
#include <QtBluetooth/qbluetoothdevicediscoveryagent.h>

#include "qbluez_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

class QBluetoothDeviceDiscoveryAgentPrivate {
public:
    explicit QBluetoothDeviceDiscoveryAgentPrivate(QBluetoothDeviceDiscoveryAgent *owner) : q(owner) {
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, q, [this] { finish(); });
    }

    void start(QBluetoothDeviceDiscoveryAgent::DiscoveryMethods methods);
    void stop(bool emitCanceled);
    void finish();
    void fail(QBluetoothDeviceDiscoveryAgent::Error code, const QString &text);
    void report(const QString &path);
    void interfacesAdded(const QString &path, const QStringList &interfaces);
    void propertiesChanged(const QString &path, const QString &interface, const QVariantMap &changed);
    void disconnectManager();

    QBluetoothDeviceDiscoveryAgent *q;
    QBluetoothAddress adapterAddress;
    QString adapter; // the path of the adapter that discovers, while active
    QList<QBluetoothDeviceInfo> devices;
    QList<QMetaObject::Connection> connections;
    QTimer timer;
    QString errorText;
    QBluetoothDeviceDiscoveryAgent::Error error = QBluetoothDeviceDiscoveryAgent::NoError;
    int timeout = 40000;
    quint64 round = 0; // so that replies to an earlier start() are ignored
    bool active = false;
};

void QBluetoothDeviceDiscoveryAgentPrivate::fail(QBluetoothDeviceDiscoveryAgent::Error code, const QString &text) {
    error = code;
    errorText = text;
    emit q->errorOccurred(code);
}

void QBluetoothDeviceDiscoveryAgentPrivate::disconnectManager() {
    for (const QMetaObject::Connection &connection : std::as_const(connections))
        QObject::disconnect(connection);
    connections.clear();
}

void QBluetoothDeviceDiscoveryAgentPrivate::start(QBluetoothDeviceDiscoveryAgent::DiscoveryMethods methods) {
    if (active)
        return;
    error = QBluetoothDeviceDiscoveryAgent::NoError;
    errorText.clear();
    if (methods == QBluetoothDeviceDiscoveryAgent::NoMethod ||
        (methods & ~QBluetoothDeviceDiscoveryAgent::supportedDiscoveryMethods())) {
        fail(QBluetoothDeviceDiscoveryAgent::UnsupportedDiscoveryMethod,
             QStringLiteral("The discovery method is not supported"));
        return;
    }
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QString path = manager->adapterPath(adapterAddress);
    if (path.isEmpty()) {
        fail(QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError,
             QStringLiteral("There is no Bluetooth adapter, or BlueZ is not running"));
        return;
    }
    if (!manager->property(path, NtBluez::adapterInterface, "Powered").toBool()) {
        fail(QBluetoothDeviceDiscoveryAgent::PoweredOffError, QStringLiteral("The Bluetooth adapter is powered off"));
        return;
    }
    devices.clear();
    adapter = path;
    active = true;
    const quint64 mine = ++round;
    connections.append(QObject::connect(manager, &NtBluez::Manager::interfacesAdded, q,
                                        [this](const QString &p, const QStringList &i) { interfacesAdded(p, i); }));
    connections.append(QObject::connect(manager, &NtBluez::Manager::propertiesChanged, q,
                                        [this](const QString &p, const QString &i, const QVariantMap &c,
                                               const QStringList &) { propertiesChanged(p, i, c); }));
    connections.append(QObject::connect(manager, &NtBluez::Manager::interfacesRemoved, q,
                                        [this](const QString &p, const QStringList &) {
                                            if (active && p == adapter) {
                                                stop(false);
                                                fail(QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError,
                                                     QStringLiteral("The Bluetooth adapter went away"));
                                            }
                                        }));

    QString transport = QStringLiteral("auto");
    if (methods == QBluetoothDeviceDiscoveryAgent::ClassicMethod)
        transport = QStringLiteral("bredr");
    else if (methods == QBluetoothDeviceDiscoveryAgent::LowEnergyMethod)
        transport = QStringLiteral("le");
    QVariantMap filter;
    filter.insert(QStringLiteral("Transport"), transport);
    filter.insert(QStringLiteral("DuplicateData"), true);
    const QPointer<QBluetoothDeviceDiscoveryAgent> alive(q);
    manager->call(adapter, NtBluez::adapterInterface, "SetDiscoveryFilter", {filter},
                  [this, alive, mine, manager](const QDBusMessage &) {
                      // An older BlueZ without filters discovers both kinds of device, which is good enough.
                      if (!alive || mine != round || !active)
                          return;
                      manager->call(adapter, NtBluez::adapterInterface, "StartDiscovery", {},
                                    [this, alive, mine](const QDBusMessage &reply) {
                                        if (!alive || mine != round || !active)
                                            return;
                                        if (reply.type() == QDBusMessage::ErrorMessage &&
                                            reply.errorName() != QLatin1String("org.bluez.Error.InProgress")) {
                                            const QString text = reply.errorMessage();
                                            const bool permission =
                                                reply.errorName() == QLatin1String("org.bluez.Error.NotAuthorized");
                                            stop(false);
                                            fail(permission ? QBluetoothDeviceDiscoveryAgent::MissingPermissionsError
                                                            : QBluetoothDeviceDiscoveryAgent::InputOutputError,
                                                 text);
                                        }
                                    });
                  });
    // The devices that the daemon knows already: Qt's agent reports them too, as cached unless they were seen lately.
    const QStringList known = manager->objectsBelow(adapter, NtBluez::deviceInterface);
    for (const QString &device : known) {
        report(device);
        if (!alive || mine != round || !active)
            return;
    }
    if (timeout > 0)
        timer.start(timeout);
}

void QBluetoothDeviceDiscoveryAgentPrivate::stop(bool emitCanceled) {
    if (!active)
        return;
    active = false;
    ++round;
    timer.stop();
    disconnectManager();
    NtBluez::Manager::instance()->call(adapter, NtBluez::adapterInterface, "StopDiscovery", {}, nullptr);
    if (emitCanceled)
        emit q->canceled();
}

void QBluetoothDeviceDiscoveryAgentPrivate::finish() {
    if (!active)
        return;
    stop(false);
    emit q->finished();
}

void QBluetoothDeviceDiscoveryAgentPrivate::report(const QString &path) {
    const QVariantMap properties = NtBluez::Manager::instance()->properties(path, NtBluez::deviceInterface);
    const QBluetoothDeviceInfo info = NtBluez::deviceInfo(properties);
    if (!info.isValid())
        return;
    for (QBluetoothDeviceInfo &known : devices) {
        if (known.address() == info.address()) {
            known = info;
            return;
        }
    }
    devices.append(info);
    emit q->deviceDiscovered(info);
}

void QBluetoothDeviceDiscoveryAgentPrivate::interfacesAdded(const QString &path, const QStringList &interfaces) {
    if (active && interfaces.contains(QLatin1String(NtBluez::deviceInterface)) && NtBluez::isBelow(path, adapter))
        report(path);
}

void QBluetoothDeviceDiscoveryAgentPrivate::propertiesChanged(const QString &path, const QString &interface,
                                                              const QVariantMap &changed) {
    if (!active)
        return;
    if (path == adapter && interface == QLatin1String(NtBluez::adapterInterface)) {
        if (changed.contains(QStringLiteral("Powered")) && !changed.value(QStringLiteral("Powered")).toBool()) {
            stop(false);
            fail(QBluetoothDeviceDiscoveryAgent::PoweredOffError,
                 QStringLiteral("The Bluetooth adapter was powered off"));
        }
        return;
    }
    if (interface != QLatin1String(NtBluez::deviceInterface) || !NtBluez::isBelow(path, adapter))
        return;
    const QVariantMap properties = NtBluez::Manager::instance()->properties(path, NtBluez::deviceInterface);
    const QBluetoothDeviceInfo info = NtBluez::deviceInfo(properties);
    for (QBluetoothDeviceInfo &known : devices) {
        if (known.address() != info.address())
            continue;
        const bool wasCached = known.isCached();
        known = info;
        const auto fields = QBluetoothDeviceInfo::Fields::fromInt(NtBluez::changedFields(changed));
        if (wasCached && changed.contains(QStringLiteral("RSSI")))
            emit q->deviceDiscovered(info); // seen now, not only remembered
        else if (fields)
            emit q->deviceUpdated(info, fields);
        return;
    }
    report(path);
}

/*!
    \class QBluetoothDeviceDiscoveryAgent
    \inmodule NtBluetooth
    \brief The QBluetoothDeviceDiscoveryAgent class finds the Bluetooth devices nearby.
    \since Nt 6.5

    Connect deviceDiscovered() and call start(). Classic (BR/EDR) devices that are discoverable and Low Energy devices
    that advertise are reported as they are found, and deviceUpdated() reports a new signal strength or new
    advertising data of a device found already:

    \code
    auto *agent = new QBluetoothDeviceDiscoveryAgent(this);
    connect(agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, [](const QBluetoothDeviceInfo &info) {
        qDebug() << info.name() << info.address() << info.rssi();
    });
    agent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    \endcode

    Discovery stops after lowEnergyDiscoveryTimeout(), with finished(), or when stop() is called, with canceled().
    The devices found are in discoveredDevices().

    On Linux the BlueZ daemon discovers, over Nt D-Bus. The devices that it remembers from before (paired devices and
    devices seen lately) are reported right after start(), marked as cached if they have not been seen by this
    discovery yet; deviceDiscovered() is emitted again for such a device once it is seen.

    \differences
    The timeout set with setLowEnergyDiscoveryTimeout() also ends a discovery that looks only for classic devices; with
    a timeout of 0 any discovery runs until stop(). A device that the daemon knew before is reported as cached, and
    again once it is seen. Only Linux with BlueZ is supported; elsewhere the module is not built yet.
    \enddifferences

    \sa QBluetoothDeviceInfo, QBluetoothLocalDevice, QLowEnergyController
*/

/*!
    \enum QBluetoothDeviceDiscoveryAgent::Error

    The errors that error() reports.

    \value NoError Nothing went wrong.
    \value InputOutputError The adapter could not start discovering.
    \value PoweredOffError The adapter is powered off.
    \value InvalidBluetoothAdapterError There is no such adapter, no adapter at all, or BlueZ is not running.
    \value UnsupportedPlatformError The platform does not support discovery. Not reported on Linux.
    \value UnsupportedDiscoveryMethod start() was called with no method, or one that is not supported.
    \value LocationServiceTurnedOffError Location services are off, which some platforms need. Not reported on Linux.
    \value MissingPermissionsError The application may not discover devices.
    \value UnknownError Something else went wrong.
*/

/*!
    \enum QBluetoothDeviceDiscoveryAgent::DiscoveryMethod

    What to look for.

    \value NoMethod Nothing.
    \value ClassicMethod Classic (BR/EDR) devices, which answer inquiries while they are discoverable.
    \value LowEnergyMethod Bluetooth Low Energy devices, which advertise.
*/

/*!
    Constructs an agent that discovers with the default adapter, with the given \a parent.
*/
QBluetoothDeviceDiscoveryAgent::QBluetoothDeviceDiscoveryAgent(QObject *parent)
    : QBluetoothDeviceDiscoveryAgent(QBluetoothAddress(), parent) {}

/*!
    Constructs an agent that discovers with the adapter whose address is \a deviceAdapter, with the given \a parent. A
    null address picks the default adapter. If there is no such adapter, start() reports InvalidBluetoothAdapterError.
*/
QBluetoothDeviceDiscoveryAgent::QBluetoothDeviceDiscoveryAgent(const QBluetoothAddress &deviceAdapter, QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothDeviceDiscoveryAgentPrivate>(this)) {
    d->adapterAddress = deviceAdapter;
}

/*!
    Destroys the agent, and stops a discovery that it runs, without emitting canceled().
*/
QBluetoothDeviceDiscoveryAgent::~QBluetoothDeviceDiscoveryAgent() { d->stop(false); }

/*!
    Returns \c true while the agent discovers.
*/
bool QBluetoothDeviceDiscoveryAgent::isActive() const { return d->active; }

/*!
    Returns the last error.
*/
QBluetoothDeviceDiscoveryAgent::Error QBluetoothDeviceDiscoveryAgent::error() const { return d->error; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString QBluetoothDeviceDiscoveryAgent::errorString() const { return d->errorText; }

/*!
    Returns the devices found since the last start(), with their latest data.
*/
QList<QBluetoothDeviceInfo> QBluetoothDeviceDiscoveryAgent::discoveredDevices() const { return d->devices; }

/*!
    Sets how long a discovery runs, in milliseconds, to \a msTimeout; 0 runs it until stop(). The default is 40000 (40
    seconds). A negative value is ignored. It applies from the next start().

    \sa lowEnergyDiscoveryTimeout()
*/
void QBluetoothDeviceDiscoveryAgent::setLowEnergyDiscoveryTimeout(int msTimeout) {
    if (msTimeout >= 0)
        d->timeout = msTimeout;
}

/*!
    Returns how long a discovery runs, in milliseconds; 0 means until stop().

    \sa setLowEnergyDiscoveryTimeout()
*/
int QBluetoothDeviceDiscoveryAgent::lowEnergyDiscoveryTimeout() const { return d->timeout; }

/*!
    Returns the methods that this platform supports: on Linux both ClassicMethod and LowEnergyMethod.
*/
QBluetoothDeviceDiscoveryAgent::DiscoveryMethods QBluetoothDeviceDiscoveryAgent::supportedDiscoveryMethods() {
    return ClassicMethod | LowEnergyMethod;
}

/*!
    Starts discovering with every supported method. Does nothing if the agent discovers already.
*/
void QBluetoothDeviceDiscoveryAgent::start() { d->start(supportedDiscoveryMethods()); }

/*!
    \overload

    Starts discovering with the methods in \a method. The list of discovered devices is cleared first.
*/
void QBluetoothDeviceDiscoveryAgent::start(DiscoveryMethods method) { d->start(method); }

/*!
    Stops discovering and emits canceled(). Does nothing if the agent does not discover.
*/
void QBluetoothDeviceDiscoveryAgent::stop() { d->stop(true); }

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::deviceDiscovered(const QBluetoothDeviceInfo &info)

    Emitted when the device \a info is found.
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::deviceUpdated(const QBluetoothDeviceInfo &info, QBluetoothDeviceInfo::Fields updatedFields)

    Emitted when a device found already, \a info, reports a new signal strength or new advertising data;
    \a updatedFields says which.
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::finished()

    Emitted when a discovery ends by itself, after lowEnergyDiscoveryTimeout().
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::errorOccurred(QBluetoothDeviceDiscoveryAgent::Error error)

    Emitted when discovery fails with \a error. The discovery has stopped.
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::canceled()

    Emitted when stop() ends a discovery.
*/

#include "moc_qbluetoothdevicediscoveryagent.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
