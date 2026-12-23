// MIT License - see LICENSE
#include "qbluetoothserviceinfo.h"

/*!
    \class QBluetoothServiceInfo
    \inmodule NtBluetooth
    \since 6.5
    \brief The QBluetoothServiceInfo class names a service on a remote Bluetooth device.

    It holds the device, the UUID of the service and a name, which is all that
    QBluetoothSocket::connectToService() needs to reach a Bluetooth Classic service:

    \code
    QBluetoothServiceInfo service;
    service.setDevice(QBluetoothDeviceInfo(address, QString(), 0));
    service.setServiceUuid(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    socket->connectToService(service);
    \endcode

    \differences
    The service attributes of Qt (attribute(), setAttribute(), the protocol descriptor list) and service
    discovery with QBluetoothServiceDiscoveryAgent are not implemented: the socket finds the channel of the
    service itself. serverChannel() is always -1, and socketProtocol() is RfcommProtocol once a service UUID is
    set. registerService() is missing, as Nt Bluetooth has no server side.
    \enddifferences
*/

/*!
    \enum QBluetoothServiceInfo::Protocol
    The protocol of a service.
    \value UnknownProtocol Not known.
    \value L2capProtocol L2CAP (not supported by QBluetoothSocket).
    \value RfcommProtocol RFCOMM, the serial port protocol.
*/

/*!
    \fn QBluetoothServiceInfo::QBluetoothServiceInfo()
    Constructs an invalid service.
*/

/*!
    \fn QBluetoothDeviceInfo QBluetoothServiceInfo::device() const
    Returns the device that offers the service.
*/

/*!
    \fn void QBluetoothServiceInfo::setDevice(const QBluetoothDeviceInfo &info)
    Sets the device that offers the service to \a info.
*/

/*!
    \fn QBluetoothUuid QBluetoothServiceInfo::serviceUuid() const
    Returns the UUID of the service.
*/

/*!
    \fn void QBluetoothServiceInfo::setServiceUuid(const QBluetoothUuid &uuid)
    Sets the UUID of the service to \a uuid.
*/

/*!
    \fn QString QBluetoothServiceInfo::serviceName() const
    Returns the name of the service.
*/

/*!
    \fn void QBluetoothServiceInfo::setServiceName(const QString &name)
    Sets the name of the service to \a name.
*/

/*!
    Returns \c true if the service has a device and a UUID.
*/
bool QBluetoothServiceInfo::isValid() const { return !m_device.address().isNull() && !m_uuid.isNull(); }

/*!
    Returns RfcommProtocol when a service UUID is set, else UnknownProtocol.
*/
QBluetoothServiceInfo::Protocol QBluetoothServiceInfo::socketProtocol() const {
    return m_uuid.isNull() ? UnknownProtocol : RfcommProtocol;
}

/*!
    Returns -1: the channel is found when the socket connects.
*/
int QBluetoothServiceInfo::serverChannel() const { return -1; }
