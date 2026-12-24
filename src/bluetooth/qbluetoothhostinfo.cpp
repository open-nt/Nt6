// MIT License - see LICENSE
#include <QtBluetooth/qbluetoothhostinfo.h>

/*!
    \class QBluetoothHostInfo
    \inmodule NtBluetooth
    \brief The QBluetoothHostInfo class holds the address and name of a local Bluetooth adapter.
    \since Nt 6.5

    QBluetoothLocalDevice::allDevices() lists the adapters of this computer as QBluetoothHostInfo objects. Pass the
    address() of one to the classes that take a local adapter, such as QBluetoothDeviceDiscoveryAgent, to use it
    instead of the default adapter.

    \differences
    None known.
    \enddifferences

    \sa QBluetoothLocalDevice
*/

/*!
    \fn QBluetoothHostInfo::QBluetoothHostInfo()

    Constructs a host info with a null address and an empty name.
*/

/*!
    \fn QBluetoothAddress QBluetoothHostInfo::address() const

    Returns the address of the adapter.

    \sa setAddress()
*/

/*!
    \fn void QBluetoothHostInfo::setAddress(const QBluetoothAddress &address)

    Sets the address of the adapter to \a address.

    \sa address()
*/

/*!
    \fn QString QBluetoothHostInfo::name() const

    Returns the name of the adapter, as other devices see it.

    \sa setName()
*/

/*!
    \fn void QBluetoothHostInfo::setName(const QString &name)

    Sets the name of the adapter to \a name.

    \sa name()
*/
