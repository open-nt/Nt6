// MIT License - see LICENSE
#include <QtBluetooth/qlowenergycharacteristicdata.h>

/*!
    \class QLowEnergyCharacteristicData
    \inmodule NtBluetooth
    \brief The QLowEnergyCharacteristicData class describes a characteristic of a service that this device offers as
    a GATT server.
    \since Nt 6.5

    A characteristic has a type (its UUID), a value, properties that say what clients may do with it (read, write,
    be notified), and descriptors. Add it to a QLowEnergyServiceData.

    \code
    QLowEnergyCharacteristicData level;
    level.setUuid(QBluetoothUuid(QBluetoothUuid::CharacteristicType::BatteryLevel));
    level.setValue(QByteArray(1, 100));
    level.setValueLength(1, 1);
    level.setProperties(QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Notify);
    level.addDescriptor(QLowEnergyDescriptorData(
        QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration), QByteArray(2, 0)));
    \endcode

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyServiceData, QLowEnergyDescriptorData
*/

/*!
    \fn QLowEnergyCharacteristicData::QLowEnergyCharacteristicData()

    Constructs an invalid characteristic, with a null UUID, an empty value, no properties and no descriptors.
*/

/*!
    \fn QBluetoothUuid QLowEnergyCharacteristicData::uuid() const

    Returns the UUID of the type of the characteristic.

    \sa setUuid()
*/

/*!
    \fn void QLowEnergyCharacteristicData::setUuid(const QBluetoothUuid &uuid)

    Sets the UUID of the type of the characteristic to \a uuid.

    \sa uuid()
*/

/*!
    \fn QByteArray QLowEnergyCharacteristicData::value() const

    Returns the initial value of the characteristic.

    \sa setValue()
*/

/*!
    \fn void QLowEnergyCharacteristicData::setValue(const QByteArray &value)

    Sets the initial value of the characteristic to \a value.

    \sa value(), setValueLength()
*/

/*!
    \fn QLowEnergyCharacteristic::PropertyTypes QLowEnergyCharacteristicData::properties() const

    Returns what clients may do with the characteristic.

    \sa setProperties()
*/

/*!
    \fn void QLowEnergyCharacteristicData::setProperties(QLowEnergyCharacteristic::PropertyTypes properties)

    Sets what clients may do with the characteristic to \a properties, such as reading it or being notified when it
    changes. A characteristic that notifies or indicates needs a Client Characteristic Configuration descriptor.

    \sa properties()
*/

/*!
    \fn QList<QLowEnergyDescriptorData> QLowEnergyCharacteristicData::descriptors() const

    Returns the descriptors of the characteristic.

    \sa setDescriptors(), addDescriptor()
*/

/*!
    \fn void QLowEnergyCharacteristicData::setDescriptors(const QList<QLowEnergyDescriptorData> &descriptors)

    Sets the descriptors of the characteristic to \a descriptors.

    \sa descriptors(), addDescriptor()
*/

/*!
    Adds \a descriptor to the descriptors of the characteristic, if it is valid.

    \sa descriptors(), QLowEnergyDescriptorData::isValid()
*/
void QLowEnergyCharacteristicData::addDescriptor(const QLowEnergyDescriptorData &descriptor) {
    if (descriptor.isValid())
        m_descriptors.append(descriptor);
}

/*!
    \fn void QLowEnergyCharacteristicData::setReadConstraints(QBluetooth::AttAccessConstraints constraints)

    Sets the conditions that clients must meet to read the characteristic to \a constraints.

    \sa readConstraints()
*/

/*!
    \fn QBluetooth::AttAccessConstraints QLowEnergyCharacteristicData::readConstraints() const

    Returns the conditions that clients must meet to read the characteristic. There are none by default.

    \sa setReadConstraints()
*/

/*!
    \fn void QLowEnergyCharacteristicData::setWriteConstraints(QBluetooth::AttAccessConstraints constraints)

    Sets the conditions that clients must meet to write the characteristic to \a constraints.

    \sa writeConstraints()
*/

/*!
    \fn QBluetooth::AttAccessConstraints QLowEnergyCharacteristicData::writeConstraints() const

    Returns the conditions that clients must meet to write the characteristic. There are none by default.

    \sa setWriteConstraints()
*/

/*!
    Sets the shortest and the longest length that the value of the characteristic can have to \a minimum and
    \a maximum bytes. If they are equal, the value has a fixed length. If \a minimum is larger than \a maximum, it is
    taken to be \a maximum. The default is from 0 to 512 bytes, the most that Bluetooth allows.

    \sa minimumValueLength(), maximumValueLength()
*/
void QLowEnergyCharacteristicData::setValueLength(int minimum, int maximum) {
    m_maximumLength = maximum;
    m_minimumLength = minimum > maximum ? maximum : minimum;
}

/*!
    \fn int QLowEnergyCharacteristicData::minimumValueLength() const

    Returns the shortest length in bytes that the value can have.

    \sa setValueLength()
*/

/*!
    \fn int QLowEnergyCharacteristicData::maximumValueLength() const

    Returns the longest length in bytes that the value can have.

    \sa setValueLength()
*/

/*!
    Returns \c true if the characteristic has a UUID and its value is no longer than maximumValueLength();
    otherwise returns \c false.
*/
bool QLowEnergyCharacteristicData::isValid() const {
    return !m_uuid.isNull() && m_value.size() <= qsizetype(m_maximumLength);
}
