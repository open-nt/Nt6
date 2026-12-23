// MIT License - see LICENSE
#include <QtBluetooth/qlowenergydescriptordata.h>

/*!
    \class QLowEnergyDescriptorData
    \inmodule NtBluetooth
    \brief The QLowEnergyDescriptorData class describes a descriptor of a characteristic that this device offers as
    a GATT server.
    \since Nt 6.5

    A descriptor tells more about a characteristic: a user description, its format, or, with the Client
    Characteristic Configuration descriptor, whether a client wants notifications. Add the descriptors to a
    QLowEnergyCharacteristicData.

    \code
    const QLowEnergyDescriptorData notifications(
        QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration), QByteArray(2, 0));
    characteristic.addDescriptor(notifications);
    \endcode

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyCharacteristicData, QLowEnergyServiceData
*/

/*!
    \fn QLowEnergyDescriptorData::QLowEnergyDescriptorData()

    Constructs an invalid descriptor, with a null UUID and an empty value, readable and writable.
*/

/*!
    Constructs the descriptor of type \a uuid with the value \a value, readable and writable without constraints.
*/
QLowEnergyDescriptorData::QLowEnergyDescriptorData(const QBluetoothUuid &uuid, const QByteArray &value)
    : m_uuid(uuid), m_value(value) {}

/*!
    \fn QByteArray QLowEnergyDescriptorData::value() const

    Returns the value of the descriptor.

    \sa setValue()
*/

/*!
    \fn void QLowEnergyDescriptorData::setValue(const QByteArray &value)

    Sets the value of the descriptor to \a value.

    \sa value()
*/

/*!
    \fn QBluetoothUuid QLowEnergyDescriptorData::uuid() const

    Returns the UUID of the type of the descriptor.

    \sa setUuid()
*/

/*!
    \fn void QLowEnergyDescriptorData::setUuid(const QBluetoothUuid &uuid)

    Sets the UUID of the type of the descriptor to \a uuid.

    \sa uuid()
*/

/*!
    \fn bool QLowEnergyDescriptorData::isValid() const

    Returns \c true if the descriptor has a UUID; otherwise returns \c false.
*/

/*!
    Sets whether clients can read the descriptor to \a readable, and the conditions they must meet to read it to
    \a constraints.

    \sa isReadable(), readConstraints()
*/
void QLowEnergyDescriptorData::setReadPermissions(bool readable, QBluetooth::AttAccessConstraints constraints) {
    m_readable = readable;
    m_readConstraints = constraints;
}

/*!
    \fn bool QLowEnergyDescriptorData::isReadable() const

    Returns \c true if clients can read the descriptor, the default; otherwise returns \c false.

    \sa setReadPermissions()
*/

/*!
    \fn QBluetooth::AttAccessConstraints QLowEnergyDescriptorData::readConstraints() const

    Returns the conditions that clients must meet to read the descriptor. There are none by default.

    \sa setReadPermissions()
*/

/*!
    Sets whether clients can write the descriptor to \a writable, and the conditions they must meet to write it to
    \a constraints.

    \sa isWritable(), writeConstraints()
*/
void QLowEnergyDescriptorData::setWritePermissions(bool writable, QBluetooth::AttAccessConstraints constraints) {
    m_writable = writable;
    m_writeConstraints = constraints;
}

/*!
    \fn bool QLowEnergyDescriptorData::isWritable() const

    Returns \c true if clients can write the descriptor, the default; otherwise returns \c false.

    \sa setWritePermissions()
*/

/*!
    \fn QBluetooth::AttAccessConstraints QLowEnergyDescriptorData::writeConstraints() const

    Returns the conditions that clients must meet to write the descriptor. There are none by default.

    \sa setWritePermissions()
*/
