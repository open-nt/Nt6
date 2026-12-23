// MIT License - see LICENSE
#include "qlowenergycharacteristic.h"

#include "qlowenergyservice_p.h"

/*!
    \class QLowEnergyCharacteristic
    \inmodule NtBluetooth
    \since 6.5
    \brief The QLowEnergyCharacteristic class is a handle to one characteristic of a remote GATT service.

    A characteristic is a value with properties() that say what can be done with it: read it, write it, or be
    told when it changes. Handles come from QLowEnergyService::characteristics() once the service is
    discovered; value() is the last value read, written or notified. To be told of changes, write
    CCCDEnableNotification to clientCharacteristicConfiguration() with QLowEnergyService::writeDescriptor().

    A handle stays valid while its QLowEnergyService exists; a default-constructed one is invalid.

    \differences
    On Linux, where BlueZ handles the client configuration itself, Nt adds a clientCharacteristicConfiguration()
    descriptor to every characteristic that can notify or indicate; writing it switches notifications on or off.
    \enddifferences
*/

/*!
    \enum QLowEnergyCharacteristic::PropertyType
    What a characteristic allows.
    \value Unknown Nothing known.
    \value Broadcasting The value can be broadcast.
    \value Read The value can be read.
    \value WriteNoResponse The value can be written without a response.
    \value Write The value can be written with a response.
    \value Notify Changes can be notified.
    \value Indicate Changes can be indicated (notified with acknowledgement).
    \value WriteSigned The value can be written signed.
    \value ExtendedProperty There are extended properties.
*/

/*!
    \typedef QLowEnergyCharacteristic::PropertyTypes
    A combination of PropertyType values.
*/

/*!
    \variable QLowEnergyCharacteristic::CCCDDisable
    The client configuration value that turns notifications and indications off.
*/
const QByteArray QLowEnergyCharacteristic::CCCDDisable = QByteArray::fromHex("0000");

/*!
    \variable QLowEnergyCharacteristic::CCCDEnableNotification
    The client configuration value that turns notifications on.
*/
const QByteArray QLowEnergyCharacteristic::CCCDEnableNotification = QByteArray::fromHex("0100");

/*!
    \variable QLowEnergyCharacteristic::CCCDEnableIndication
    The client configuration value that turns indications on.
*/
const QByteArray QLowEnergyCharacteristic::CCCDEnableIndication = QByteArray::fromHex("0200");

/*!
    \fn QLowEnergyCharacteristic::QLowEnergyCharacteristic()
    Constructs an invalid handle.
*/

/*!
    Returns \c true if this handle names a characteristic of a service that still exists.
*/
bool QLowEnergyCharacteristic::isValid() const {
    return d && d->state != QLowEnergyService::InvalidService && m_index >= 0 &&
           m_index < d->data.characteristics.size();
}

/*!
    Returns the characteristic's UUID.
*/
QBluetoothUuid QLowEnergyCharacteristic::uuid() const {
    return isValid() ? d->data.characteristics.at(m_index).uuid : QBluetoothUuid();
}

/*!
    Returns the characteristic's name if its UUID is a standard one, else an empty string.
*/
QString QLowEnergyCharacteristic::name() const {
    bool ok = false;
    const quint16 id = uuid().toUInt16(&ok);
    return ok ? QBluetoothUuid::characteristicToString(QBluetoothUuid::CharacteristicType(id)) : QString();
}

/*!
    Returns the last value read, written or notified.
*/
QByteArray QLowEnergyCharacteristic::value() const {
    return isValid() ? d->data.characteristics.at(m_index).value : QByteArray();
}

/*!
    Returns what the characteristic allows.
*/
QLowEnergyCharacteristic::PropertyTypes QLowEnergyCharacteristic::properties() const {
    return isValid() ? d->data.characteristics.at(m_index).properties : PropertyTypes(Unknown);
}

/*!
    Returns the characteristic's descriptors.
*/
QList<QLowEnergyDescriptor> QLowEnergyCharacteristic::descriptors() const {
    QList<QLowEnergyDescriptor> list;
    if (!isValid())
        return list;
    const qsizetype count = d->data.characteristics.at(m_index).descriptors.size();
    for (qsizetype j = 0; j < count; ++j)
        list.append(QLowEnergyDescriptor(d, m_index, j));
    return list;
}

/*!
    Returns the descriptor with \a uuid, or an invalid one.
*/
QLowEnergyDescriptor QLowEnergyCharacteristic::descriptor(const QBluetoothUuid &uuid) const {
    if (!isValid())
        return {};
    const auto &descriptors = d->data.characteristics.at(m_index).descriptors;
    for (qsizetype j = 0; j < descriptors.size(); ++j)
        if (descriptors.at(j).uuid == uuid)
            return QLowEnergyDescriptor(d, m_index, j);
    return {};
}

/*!
    Returns the client configuration descriptor (0x2902), which switches notifications and indications, or an
    invalid one when the characteristic can do neither.
*/
QLowEnergyDescriptor QLowEnergyCharacteristic::clientCharacteristicConfiguration() const {
    return descriptor(QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration));
}

/*!
    \class QLowEnergyDescriptor
    \inmodule NtBluetooth
    \since 6.5
    \brief The QLowEnergyDescriptor class is a handle to one descriptor of a GATT characteristic.

    Descriptors describe a characteristic or configure it; the one most used is the client configuration
    (QLowEnergyCharacteristic::clientCharacteristicConfiguration()). Read and write them with
    QLowEnergyService::readDescriptor() and QLowEnergyService::writeDescriptor().

    \differences
    The client configuration descriptor may be one Nt adds (see QLowEnergyCharacteristic); its value is the
    last one written.
    \enddifferences
*/

/*!
    \fn QLowEnergyDescriptor::QLowEnergyDescriptor()
    Constructs an invalid handle.
*/

/*!
    Returns \c true if this handle names a descriptor of a service that still exists.
*/
bool QLowEnergyDescriptor::isValid() const {
    return d && d->state != QLowEnergyService::InvalidService && m_characteristic >= 0 &&
           m_characteristic < d->data.characteristics.size() && m_descriptor >= 0 &&
           m_descriptor < d->data.characteristics.at(m_characteristic).descriptors.size();
}

/*!
    Returns the descriptor's UUID.
*/
QBluetoothUuid QLowEnergyDescriptor::uuid() const {
    return isValid() ? d->data.characteristics.at(m_characteristic).descriptors.at(m_descriptor).uuid
                     : QBluetoothUuid();
}

/*!
    Returns the last value read or written.
*/
QByteArray QLowEnergyDescriptor::value() const {
    return isValid() ? d->data.characteristics.at(m_characteristic).descriptors.at(m_descriptor).value : QByteArray();
}

/*!
    Returns the descriptor's name if its UUID is a standard one, else an empty string.
*/
QString QLowEnergyDescriptor::name() const {
    const auto t = type();
    return t == QBluetoothUuid::DescriptorType::UnknownDescriptorType ? QString()
                                                                      : QBluetoothUuid::descriptorToString(t);
}

/*!
    Returns the descriptor's standard type, or UnknownDescriptorType.
*/
QBluetoothUuid::DescriptorType QLowEnergyDescriptor::type() const {
    bool ok = false;
    const quint16 id = uuid().toUInt16(&ok);
    if (!ok)
        return QBluetoothUuid::DescriptorType::UnknownDescriptorType;
    const auto t = QBluetoothUuid::DescriptorType(id);
    return QBluetoothUuid::descriptorToString(t).isEmpty() ? QBluetoothUuid::DescriptorType::UnknownDescriptorType : t;
}
