// MIT License - see LICENSE
#include "qbluetoothdeviceinfo.h"

/*!
    \class QBluetoothDeviceInfo
    \inmodule NtBluetooth
    \since 6.5
    \brief The QBluetoothDeviceInfo class describes a Bluetooth device.

    QBluetoothDeviceDiscoveryAgent reports the devices it finds as QBluetoothDeviceInfo, and
    QLowEnergyController::createCentral() takes one to connect to.

    \differences
    There are no major and minor device classes, service classes, manufacturer or service data, or device UUIDs:
    devices are known by address, as on Linux and Android.
    \enddifferences
*/

/*!
    \enum QBluetoothDeviceInfo::CoreConfiguration
    Which kinds of Bluetooth the device uses.
    \value UnknownCoreConfiguration Not known.
    \value LowEnergyCoreConfiguration Bluetooth Low Energy.
    \value BaseRateCoreConfiguration Bluetooth Classic.
    \value BaseRateAndLowEnergyCoreConfiguration Both.
*/

/*!
    \enum QBluetoothDeviceInfo::Field
    What changed when a device was seen again (QBluetoothDeviceDiscoveryAgent::deviceUpdated()).
    \value None Nothing.
    \value RSSI The signal strength.
    \value ManufacturerData The manufacturer data (not reported by Nt).
    \value ServiceData The service data (not reported by Nt).
    \value All Everything.
*/

/*!
    \typedef QBluetoothDeviceInfo::CoreConfigurations
    A combination of CoreConfiguration values.
*/

/*!
    \typedef QBluetoothDeviceInfo::Fields
    A combination of Field values.
*/

/*!
    \fn QBluetoothDeviceInfo::QBluetoothDeviceInfo()
    Constructs an invalid device.
*/

/*!
    Constructs a valid device with the \a address, \a name and Bluetooth Classic class \a classOfDevice (0 for a
    Low Energy device).
*/
QBluetoothDeviceInfo::QBluetoothDeviceInfo(const QBluetoothAddress &address, const QString &name, quint32 classOfDevice)
    : m_address(address), m_name(name), m_classOfDevice(classOfDevice), m_valid(true) {}

/*!
    \fn bool QBluetoothDeviceInfo::isValid() const
    Returns \c true if the device was made with an address.
*/

/*!
    \fn bool QBluetoothDeviceInfo::isCached() const
    Returns \c true if the device was known to the system already and not seen in this scan.
*/

/*!
    \fn void QBluetoothDeviceInfo::setCached(bool cached)
    Sets whether the device was known already to \a cached.
*/

/*!
    \fn QBluetoothAddress QBluetoothDeviceInfo::address() const
    Returns the device's address.
*/

/*!
    \fn QString QBluetoothDeviceInfo::name() const
    Returns the device's name, which may be empty.
*/

/*!
    \fn void QBluetoothDeviceInfo::setName(const QString &name)
    Sets the device's name to \a name.
*/

/*!
    \fn quint32 QBluetoothDeviceInfo::classOfDevice() const
    Returns the Bluetooth Classic class of the device, or 0.
*/

/*!
    \fn qint16 QBluetoothDeviceInfo::rssi() const
    Returns the signal strength when it was seen, in dBm, or 0.
*/

/*!
    \fn void QBluetoothDeviceInfo::setRssi(qint16 signal)
    Sets the signal strength to \a signal.
*/

/*!
    \fn QList<QBluetoothUuid> QBluetoothDeviceInfo::serviceUuids() const
    Returns the services that the device advertises or is known to have.
*/

/*!
    \fn void QBluetoothDeviceInfo::setServiceUuids(const QList<QBluetoothUuid> &uuids)
    Sets the device's services to \a uuids.
*/

/*!
    \fn QBluetoothDeviceInfo::CoreConfigurations QBluetoothDeviceInfo::coreConfigurations() const
    Returns which kinds of Bluetooth the device uses.
*/

/*!
    \fn void QBluetoothDeviceInfo::setCoreConfigurations(QBluetoothDeviceInfo::CoreConfigurations configurations)
    Sets which kinds of Bluetooth the device uses to \a configurations.
*/
