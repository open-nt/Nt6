// MIT License - see LICENSE
#include "qbluetoothdevicediscoveryagent.h"

#include <QtCore/qhash.h>

#include "qbluetoothbackend_p.h"

class QBluetoothDeviceDiscoveryAgentPrivate : public QtBluetoothPrivate::ScanBackend::Listener {
public:
    explicit QBluetoothDeviceDiscoveryAgentPrivate(QBluetoothDeviceDiscoveryAgent *owner) : q(owner) {}

    void scanFound(const QBluetoothDeviceInfo &info) override {
        const auto it = index.constFind(info.address());
        if (it == index.constEnd()) {
            index.insert(info.address(), devices.size());
            devices.append(info);
            emit q->deviceDiscovered(info);
            return;
        }
        QBluetoothDeviceInfo &known = devices[*it];
        QBluetoothDeviceInfo::Fields fields = QBluetoothDeviceInfo::Field::None;
        if (known.rssi() != info.rssi())
            fields |= QBluetoothDeviceInfo::Field::RSSI;
        const bool other = known.name() != info.name() || known.serviceUuids() != info.serviceUuids();
        known = info;
        if (fields != QBluetoothDeviceInfo::Field::None)
            emit q->deviceUpdated(info, fields);
        else if (other)
            emit q->deviceDiscovered(info);
    }
    void scanFinished() override {
        active = false;
        backend.reset();
        emit q->finished();
    }
    void scanFailed(QBluetoothDeviceDiscoveryAgent::Error e, const QString &text) override {
        active = false;
        error = e;
        errorString = text;
        backend.reset();
        emit q->errorOccurred(e);
    }

    QBluetoothDeviceDiscoveryAgent *q;
    std::unique_ptr<QtBluetoothPrivate::ScanBackend> backend;
    QList<QBluetoothDeviceInfo> devices;
    QHash<QBluetoothAddress, qsizetype> index;
    QBluetoothDeviceDiscoveryAgent::Error error = QBluetoothDeviceDiscoveryAgent::NoError;
    QString errorString;
    int timeout = 40000;
    bool active = false;
};

/*!
    \class QBluetoothDeviceDiscoveryAgent
    \inmodule NtBluetooth
    \since 6.5
    \brief The QBluetoothDeviceDiscoveryAgent class finds Bluetooth devices nearby.

    start() scans for lowEnergyDiscoveryTimeout() milliseconds; each device found is reported by deviceDiscovered()
    once, and again by deviceUpdated() when its signal strength changes. finished() follows the scan:

    \code
    auto *agent = new QBluetoothDeviceDiscoveryAgent(this);
    agent->setLowEnergyDiscoveryTimeout(10000);
    connect(agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, [](const QBluetoothDeviceInfo &info) {
        qDebug() << info.name() << info.address().toString();
    });
    agent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    \endcode

    The agent never turns Bluetooth on: when it is off the scan fails with PoweredOffError. On Android the
    application asks for QBluetoothPermission first.

    \differences
    On Linux it uses BlueZ over D-Bus and finds Low Energy and Bluetooth Classic devices; a scan with
    ClassicMethod also lasts lowEnergyDiscoveryTimeout(). On Android it uses the system's Low Energy scanner, and
    ClassicMethod fails with UnsupportedDiscoveryMethod. The adapter address given to the constructor is ignored:
    the first adapter that is on is used.
    \enddifferences
*/

/*!
    \enum QBluetoothDeviceDiscoveryAgent::Error
    Why a scan failed.
    \value NoError No error.
    \value InputOutputError The system's Bluetooth service failed.
    \value PoweredOffError Bluetooth is off.
    \value InvalidBluetoothAdapterError There is no Bluetooth adapter, or no Bluetooth service.
    \value UnsupportedPlatformError This platform has no Bluetooth Low Energy in Nt.
    \value UnsupportedDiscoveryMethod The method asked for is not supported.
    \value LocationServiceTurnedOffError Location is off, which some Android versions need for scanning.
    \value MissingPermissionsError The application may not scan.
    \value UnknownError Another error.
*/

/*!
    \enum QBluetoothDeviceDiscoveryAgent::DiscoveryMethod
    What to look for.
    \value NoMethod Nothing.
    \value ClassicMethod Bluetooth Classic devices (Linux only).
    \value LowEnergyMethod Bluetooth Low Energy devices.
*/

/*!
    \typedef QBluetoothDeviceDiscoveryAgent::DiscoveryMethods
    A combination of DiscoveryMethod values.
*/

/*!
    Constructs an agent with the given \a parent.
*/
QBluetoothDeviceDiscoveryAgent::QBluetoothDeviceDiscoveryAgent(QObject *parent)
    : QObject(parent), d(std::make_unique<QBluetoothDeviceDiscoveryAgentPrivate>(this)) {}

/*!
    Constructs an agent with the given \a parent; \a deviceAdapter, the adapter to use, is ignored.
*/
QBluetoothDeviceDiscoveryAgent::QBluetoothDeviceDiscoveryAgent(const QBluetoothAddress &deviceAdapter, QObject *parent)
    : QBluetoothDeviceDiscoveryAgent(parent) {
    Q_UNUSED(deviceAdapter);
}

/*!
    Destroys the agent, stopping a scan.
*/
QBluetoothDeviceDiscoveryAgent::~QBluetoothDeviceDiscoveryAgent() {
    if (d->backend)
        d->backend->stop();
}

/*!
    Returns \c true while scanning.
*/
bool QBluetoothDeviceDiscoveryAgent::isActive() const { return d->active; }

/*!
    Returns the last error.
*/
QBluetoothDeviceDiscoveryAgent::Error QBluetoothDeviceDiscoveryAgent::error() const { return d->error; }

/*!
    Returns the last error as text for people.
*/
QString QBluetoothDeviceDiscoveryAgent::errorString() const { return d->errorString; }

/*!
    Returns the devices found by the last scan.
*/
QList<QBluetoothDeviceInfo> QBluetoothDeviceDiscoveryAgent::discoveredDevices() const { return d->devices; }

/*!
    Sets how long a scan lasts to \a msTimeout milliseconds; 0 scans until stop(). The default is 40 seconds.
*/
void QBluetoothDeviceDiscoveryAgent::setLowEnergyDiscoveryTimeout(int msTimeout) { d->timeout = qMax(0, msTimeout); }

/*!
    Returns how long a scan lasts, in milliseconds.
*/
int QBluetoothDeviceDiscoveryAgent::lowEnergyDiscoveryTimeout() const { return d->timeout; }

/*!
    Returns the methods this platform supports: LowEnergyMethod and ClassicMethod on Linux, LowEnergyMethod on
    Android, else NoMethod.
*/
QBluetoothDeviceDiscoveryAgent::DiscoveryMethods QBluetoothDeviceDiscoveryAgent::supportedDiscoveryMethods() {
    return QtBluetoothPrivate::supportedDiscoveryMethods();
}

/*!
    Starts scanning with every method this platform supports.
*/
void QBluetoothDeviceDiscoveryAgent::start() { start(supportedDiscoveryMethods()); }

/*!
    Starts scanning with \a method; a method that supportedDiscoveryMethods() does not list fails with
    UnsupportedDiscoveryMethod.
*/
void QBluetoothDeviceDiscoveryAgent::start(DiscoveryMethods method) {
    if (d->active)
        return;
    d->error = NoError;
    d->errorString.clear();
    d->devices.clear();
    d->index.clear();
    const DiscoveryMethods supported = supportedDiscoveryMethods();
    if (supported && (method == NoMethod || (method & ~supported))) {
        d->scanFailed(UnsupportedDiscoveryMethod, tr("This platform cannot find devices that way."));
        return;
    }
    d->backend = QtBluetoothPrivate::createScanBackend(d.get());
    if (!d->backend) {
        d->scanFailed(UnsupportedPlatformError, tr("This platform has no Bluetooth Low Energy."));
        return;
    }
    d->active = true;
    d->backend->start(d->timeout, method);
}

/*!
    Stops scanning; canceled() follows.
*/
void QBluetoothDeviceDiscoveryAgent::stop() {
    if (!d->active)
        return;
    d->active = false;
    if (d->backend) {
        d->backend->stop();
        d->backend.reset();
    }
    emit canceled();
}

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::deviceDiscovered(const QBluetoothDeviceInfo &info)
    Emitted when the device \a info is found, or seen again with another name or services.
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::deviceUpdated(const QBluetoothDeviceInfo &info, QBluetoothDeviceInfo::Fields updatedFields)
    Emitted when a device found before, \a info, is seen again with the \a updatedFields changed.
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::finished()
    Emitted when a scan has run for its time.
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::errorOccurred(QBluetoothDeviceDiscoveryAgent::Error error)
    Emitted when a scan fails with \a error.
*/

/*!
    \fn void QBluetoothDeviceDiscoveryAgent::canceled()
    Emitted when stop() ends a scan.
*/

#include "moc_qbluetoothdevicediscoveryagent.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
