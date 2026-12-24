// MIT License - see LICENSE
//
// QBluetoothLocalDevice on BlueZ: the properties of an org.bluez.Adapter1 and of the Device1 objects below it.
#include <QtBluetooth/qbluetoothlocaldevice.h>

#include "qbluez_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

namespace {

// Pairing waits for the user to confirm on both devices, so it may take a while.
constexpr int pairingTimeout = 120000;

QBluetoothLocalDevice::HostMode hostModeOf(const QVariantMap &adapter) {
    if (!adapter.value(QStringLiteral("Powered")).toBool())
        return QBluetoothLocalDevice::HostPoweredOff;
    return adapter.value(QStringLiteral("Discoverable")).toBool() ? QBluetoothLocalDevice::HostDiscoverable
                                                                  : QBluetoothLocalDevice::HostConnectable;
}

} // namespace

class QBluetoothLocalDevicePrivate {
public:
    QBluetoothLocalDevice *q;
    QString adapter;
    QBluetoothLocalDevice::HostMode mode = QBluetoothLocalDevice::HostPoweredOff;

    void later(const std::function<void()> &function) {
        const QPointer<QBluetoothLocalDevice> alive(q);
        QTimer::singleShot(0, q, [alive, function] {
            if (alive)
                function();
        });
    }
    void pairingFailed() {
        later([this] { emit q->errorOccurred(QBluetoothLocalDevice::PairingError); });
    }
    void propertiesChanged(const QString &path, const QString &interface, const QVariantMap &changed);
};

void QBluetoothLocalDevicePrivate::propertiesChanged(const QString &path, const QString &interface,
                                                     const QVariantMap &changed) {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    if (path == adapter && interface == QLatin1String(NtBluez::adapterInterface)) {
        const QBluetoothLocalDevice::HostMode now = hostModeOf(manager->properties(adapter, NtBluez::adapterInterface));
        if (now != mode) {
            mode = now;
            emit q->hostModeStateChanged(now);
        }
    } else if (interface == QLatin1String(NtBluez::deviceInterface) && NtBluez::isBelow(path, adapter) &&
               changed.contains(QStringLiteral("Connected"))) {
        const QBluetoothAddress address(manager->property(path, NtBluez::deviceInterface, "Address").toString());
        if (changed.value(QStringLiteral("Connected")).toBool())
            emit q->deviceConnected(address);
        else
            emit q->deviceDisconnected(address);
    }
}

/*!
    \class QBluetoothLocalDevice
    \inmodule NtBluetooth
    \brief The QBluetoothLocalDevice class controls a Bluetooth adapter of this computer.
    \since Nt 6.5

    An object stands for one adapter: the default one, or the one with a given address. It tells its name(),
    address() and hostMode(), powers it on and makes it discoverable with setHostMode(), lists the devices connected
    to it, and pairs with other devices:

    \code
    QBluetoothLocalDevice local;
    if (local.isValid() && local.hostMode() == QBluetoothLocalDevice::HostPoweredOff)
        local.powerOn();
    \endcode

    allDevices() lists every adapter.

    On Linux it uses the BlueZ daemon over Nt D-Bus. Pairing goes through the daemon's pairing agent: the desktop's
    Bluetooth settings show the PIN or the confirmation, as they do for any pairing.

    \differences
    HostDiscoverableLimitedInquiry is the same as HostDiscoverable, and hostMode() never reports it. Pairing has no
    signals for PINs or confirmations of its own; BlueZ's agent asks the user. Only Linux with BlueZ is supported.
    \enddifferences

    \sa QBluetoothHostInfo, QBluetoothDeviceDiscoveryAgent
*/

/*!
    \enum QBluetoothLocalDevice::Pairing

    Whether a remote device is paired with this adapter.

    \value Unpaired It is not paired.
    \value Paired It is paired; connections to it still need the user's authorization.
    \value AuthorizedPaired It is paired and trusted: it may connect without asking.
*/

/*!
    \enum QBluetoothLocalDevice::HostMode

    The state of the adapter.

    \value HostPoweredOff The radio is off.
    \value HostConnectable The radio is on, and devices that know the address can connect.
    \value HostDiscoverable The radio is on, and the adapter also answers inquiries, so that other devices find it.
    \value HostDiscoverableLimitedInquiry Discoverable for a limited time. On Linux the same as HostDiscoverable.
*/

/*!
    \enum QBluetoothLocalDevice::Error

    The errors that errorOccurred() reports.

    \value NoError Nothing went wrong.
    \value PairingError Pairing failed, or the device is not known.
    \value MissingPermissionsError The application may not change the adapter.
    \value UnknownError Something else went wrong, such as an adapter that refused to change its mode.
*/

/*!
    Constructs an object for the default adapter, with the given \a parent.
*/
QBluetoothLocalDevice::QBluetoothLocalDevice(QObject *parent) : QBluetoothLocalDevice(QBluetoothAddress(), parent) {}

/*!
    Constructs an object for the adapter whose address is \a address, with the given \a parent. A null address picks
    the default adapter. If there is no such adapter, isValid() returns \c false.
*/
QBluetoothLocalDevice::QBluetoothLocalDevice(const QBluetoothAddress &address, QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothLocalDevicePrivate>()) {
    d->q = this;
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    d->adapter = manager->adapterPath(address);
    d->mode = hostModeOf(manager->properties(d->adapter, NtBluez::adapterInterface));
    connect(manager, &NtBluez::Manager::propertiesChanged, this,
            [this](const QString &path, const QString &interface, const QVariantMap &changed, const QStringList &) {
                d->propertiesChanged(path, interface, changed);
            });
    connect(manager, &NtBluez::Manager::interfacesRemoved, this, [this](const QString &path, const QStringList &) {
        if (path == d->adapter && d->mode != HostPoweredOff) {
            d->mode = HostPoweredOff;
            emit hostModeStateChanged(HostPoweredOff);
        }
    });
}

/*!
    Destroys the object. The adapter keeps its state.
*/
QBluetoothLocalDevice::~QBluetoothLocalDevice() = default;

/*!
    Returns \c true if the adapter exists.
*/
bool QBluetoothLocalDevice::isValid() const {
    return NtBluez::Manager::instance()->hasInterface(d->adapter, NtBluez::adapterInterface);
}

/*!
    Pairs the adapter with the remote device at \a address, or unpairs it, as \a pairing says. pairingFinished() comes
    when it is done, and errorOccurred() with PairingError when it fails. The device must be known to the adapter,
    from a discovery or an earlier connection. AuthorizedPaired also marks the device as trusted, and Paired takes the
    trust away; Unpaired removes the device and its keys.
*/
void QBluetoothLocalDevice::requestPairing(const QBluetoothAddress &address, Pairing pairing) {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QString device = manager->devicePath(d->adapter, address);
    if (device.isEmpty()) {
        if (pairing == Unpaired && isValid())
            d->later([this, address] { emit pairingFinished(address, Unpaired); });
        else
            d->pairingFailed();
        return;
    }
    const QPointer<QBluetoothLocalDevice> alive(this);
    if (pairing == Unpaired) {
        manager->call(d->adapter, NtBluez::adapterInterface, "RemoveDevice",
                      {QVariant::fromValue(QDBusObjectPath(device))},
                      [this, alive, address](const QDBusMessage &reply) {
                          if (!alive)
                              return;
                          if (reply.type() == QDBusMessage::ErrorMessage)
                              emit errorOccurred(PairingError);
                          else
                              emit pairingFinished(address, Unpaired);
                      });
        return;
    }
    const auto trust = [this, alive, manager, device, address, pairing] {
        manager->setProperty(device, NtBluez::deviceInterface, "Trusted", pairing == AuthorizedPaired,
                             [this, alive, address, pairing](const QDBusMessage &reply) {
                                 if (!alive)
                                     return;
                                 if (reply.type() == QDBusMessage::ErrorMessage)
                                     emit errorOccurred(PairingError);
                                 else
                                     emit pairingFinished(address, pairing);
                             });
    };
    if (manager->property(device, NtBluez::deviceInterface, "Paired").toBool()) {
        trust();
        return;
    }
    manager->call(
        device, NtBluez::deviceInterface, "Pair", {},
        [this, alive, trust](const QDBusMessage &reply) {
            if (!alive)
                return;
            if (reply.type() == QDBusMessage::ErrorMessage &&
                reply.errorName() != QLatin1String("org.bluez.Error.AlreadyExists")) {
                emit errorOccurred(PairingError);
                return;
            }
            trust();
        },
        pairingTimeout);
}

/*!
    Returns whether the remote device at \a address is paired with the adapter.
*/
QBluetoothLocalDevice::Pairing QBluetoothLocalDevice::pairingStatus(const QBluetoothAddress &address) const {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QVariantMap device = manager->properties(manager->devicePath(d->adapter, address), NtBluez::deviceInterface);
    if (!device.value(QStringLiteral("Paired")).toBool())
        return Unpaired;
    return device.value(QStringLiteral("Trusted")).toBool() ? AuthorizedPaired : Paired;
}

/*!
    Changes the state of the adapter to \a mode: powers it off, or on, and makes it discoverable or not.
    hostModeStateChanged() comes once the adapter has changed.
*/
void QBluetoothLocalDevice::setHostMode(HostMode mode) {
    if (!isValid())
        return;
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QPointer<QBluetoothLocalDevice> alive(this);
    const auto failed = [this, alive](const QDBusMessage &reply) {
        if (!alive || reply.type() != QDBusMessage::ErrorMessage)
            return false;
        emit errorOccurred(reply.errorName() == QLatin1String("org.bluez.Error.NotAuthorized") ? MissingPermissionsError
                                                                                               : UnknownError);
        return true;
    };
    if (mode == HostPoweredOff) {
        manager->setProperty(d->adapter, NtBluez::adapterInterface, "Powered", false,
                             [failed](const QDBusMessage &reply) { failed(reply); });
        return;
    }
    const bool discoverable = mode == HostDiscoverable || mode == HostDiscoverableLimitedInquiry;
    const QString adapter = d->adapter;
    manager->setProperty(adapter, NtBluez::adapterInterface, "Powered", true,
                         [manager, adapter, discoverable, failed](const QDBusMessage &reply) {
                             if (failed(reply))
                                 return;
                             manager->setProperty(adapter, NtBluez::adapterInterface, "Discoverable", discoverable,
                                                  [failed](const QDBusMessage &next) { failed(next); });
                         });
}

/*!
    Returns the state of the adapter; HostPoweredOff if it does not exist.
*/
QBluetoothLocalDevice::HostMode QBluetoothLocalDevice::hostMode() const {
    return hostModeOf(NtBluez::Manager::instance()->properties(d->adapter, NtBluez::adapterInterface));
}

/*!
    Returns the addresses of the remote devices that are connected to the adapter.
*/
QList<QBluetoothAddress> QBluetoothLocalDevice::connectedDevices() const {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    QList<QBluetoothAddress> addresses;
    const QStringList devices = manager->objectsBelow(d->adapter, NtBluez::deviceInterface);
    for (const QString &device : devices) {
        const QVariantMap properties = manager->properties(device, NtBluez::deviceInterface);
        if (properties.value(QStringLiteral("Connected")).toBool())
            addresses.append(QBluetoothAddress(properties.value(QStringLiteral("Address")).toString()));
    }
    return addresses;
}

/*!
    Powers the adapter on, leaving whether it is discoverable as it is. hostModeStateChanged() comes once it is on.
*/
void QBluetoothLocalDevice::powerOn() {
    if (isValid() && hostMode() == HostPoweredOff)
        NtBluez::Manager::instance()->setProperty(d->adapter, NtBluez::adapterInterface, "Powered", true, nullptr);
}

/*!
    Returns the name of the adapter, as other devices see it.
*/
QString QBluetoothLocalDevice::name() const {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    const QString alias = manager->property(d->adapter, NtBluez::adapterInterface, "Alias").toString();
    return alias.isEmpty() ? manager->property(d->adapter, NtBluez::adapterInterface, "Name").toString() : alias;
}

/*!
    Returns the address of the adapter; a null address if it does not exist.
*/
QBluetoothAddress QBluetoothLocalDevice::address() const {
    return QBluetoothAddress(
        NtBluez::Manager::instance()->property(d->adapter, NtBluez::adapterInterface, "Address").toString());
}

/*!
    Returns the adapters of this computer, the default one first.
*/
QList<QBluetoothHostInfo> QBluetoothLocalDevice::allDevices() {
    NtBluez::Manager *manager = NtBluez::Manager::instance();
    QList<QBluetoothHostInfo> hosts;
    const QStringList adapters = manager->adapters();
    for (const QString &adapter : adapters) {
        const QVariantMap properties = manager->properties(adapter, NtBluez::adapterInterface);
        QBluetoothHostInfo host;
        host.setAddress(QBluetoothAddress(properties.value(QStringLiteral("Address")).toString()));
        QString name = properties.value(QStringLiteral("Alias")).toString();
        host.setName(name.isEmpty() ? properties.value(QStringLiteral("Name")).toString() : name);
        hosts.append(host);
    }
    return hosts;
}

/*!
    \fn void QBluetoothLocalDevice::hostModeStateChanged(QBluetoothLocalDevice::HostMode state)

    Emitted when the adapter changes to \a state.
*/

/*!
    \fn void QBluetoothLocalDevice::deviceConnected(const QBluetoothAddress &address)

    Emitted when the remote device at \a address connects to the adapter.
*/

/*!
    \fn void QBluetoothLocalDevice::deviceDisconnected(const QBluetoothAddress &address)

    Emitted when the remote device at \a address disconnects.
*/

/*!
    \fn void QBluetoothLocalDevice::pairingFinished(const QBluetoothAddress &address, QBluetoothLocalDevice::Pairing pairing)

    Emitted when requestPairing() is done: the device at \a address now has the status \a pairing.
*/

/*!
    \fn void QBluetoothLocalDevice::errorOccurred(QBluetoothLocalDevice::Error error)

    Emitted when a request fails with \a error.
*/

#include "moc_qbluetoothlocaldevice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
