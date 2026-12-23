// MIT License - see LICENSE
#include <QtBluetooth/qlowenergycharacteristic.h>

#include "qlowenergyservice_p.h"

/*!
    \class QLowEnergyCharacteristic
    \inmodule NtBluetooth
    \brief The QLowEnergyCharacteristic class is a characteristic of a GATT service.
    \since Nt 6.5

    A characteristic is a value of a service, such as the heart rate of a heart rate service, with the operations that
    it allows (properties()) and descriptors that describe it. QLowEnergyService::characteristics() and
    QLowEnergyService::characteristic() return them; the service reads and writes them. An object is a handle into its
    service: it is cheap to copy, value() is what the service last read or was told, and it becomes invalid when the
    service is deleted or its device disconnects.

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyService, QLowEnergyDescriptor
*/

/*!
    \enum QLowEnergyCharacteristic::PropertyType

    The operations that a characteristic allows.

    \value Unknown None known.
    \value Broadcasting Its value may be broadcast in advertisements.
    \value Read It can be read.
    \value WriteNoResponse It can be written without a response.
    \value Write It can be written with a response.
    \value Notify It can notify its changes.
    \value Indicate It can indicate its changes, which the client confirms.
    \value WriteSigned It can be written with a signed write.
    \value ExtendedProperty It has extended properties, in a descriptor.
*/

/*!
    \variable QLowEnergyCharacteristic::CCCDDisable

    The value of a client characteristic configuration descriptor that switches notifications and indications off.
*/
const QByteArray QLowEnergyCharacteristic::CCCDDisable = QByteArray::fromHex("0000");

/*!
    \variable QLowEnergyCharacteristic::CCCDEnableNotification

    The value of a client characteristic configuration descriptor that switches notifications on.
*/
const QByteArray QLowEnergyCharacteristic::CCCDEnableNotification = QByteArray::fromHex("0100");

/*!
    \variable QLowEnergyCharacteristic::CCCDEnableIndication

    The value of a client characteristic configuration descriptor that switches indications on.
*/
const QByteArray QLowEnergyCharacteristic::CCCDEnableIndication = QByteArray::fromHex("0200");

/*!
    \fn QLowEnergyCharacteristic::QLowEnergyCharacteristic()

    Constructs an invalid characteristic.
*/

QLowEnergyCharacteristic::QLowEnergyCharacteristic(QLowEnergyServicePrivate *service, QLowEnergyHandle handle)
    : m_service(service), m_handle(handle) {}

QLowEnergyServicePrivate *QLowEnergyCharacteristic::service() const {
    return static_cast<QLowEnergyServicePrivate *>(m_service.data());
}

/*!
    Returns the name of the characteristic for the characteristics that the Bluetooth SIG assigned, or an empty string.
*/
QString QLowEnergyCharacteristic::name() const {
    bool ok = false;
    const quint16 value = uuid().toUInt16(&ok);
    return ok ? QBluetoothUuid::characteristicToString(static_cast<QBluetoothUuid::CharacteristicType>(value))
              : QString();
}

/*!
    Returns the UUID of the characteristic; a null UUID if it is invalid.
*/
QBluetoothUuid QLowEnergyCharacteristic::uuid() const {
    const QLowEnergyServicePrivate *s = service();
    return s ? s->characteristics.value(m_handle).uuid : QBluetoothUuid();
}

/*!
    Returns the value that the service last read, was notified of, or wrote.
*/
QByteArray QLowEnergyCharacteristic::value() const {
    const QLowEnergyServicePrivate *s = service();
    return s ? s->characteristics.value(m_handle).value : QByteArray();
}

/*!
    Returns the operations that the characteristic allows.
*/
QLowEnergyCharacteristic::PropertyTypes QLowEnergyCharacteristic::properties() const {
    const QLowEnergyServicePrivate *s = service();
    return s ? s->characteristics.value(m_handle).properties : PropertyTypes();
}

/*!
    Returns the descriptor whose UUID is \a uuid, or an invalid one.
*/
QLowEnergyDescriptor QLowEnergyCharacteristic::descriptor(const QBluetoothUuid &uuid) const {
    QLowEnergyServicePrivate *s = service();
    if (!s)
        return QLowEnergyDescriptor();
    const auto descriptors = s->characteristics.value(m_handle).descriptors;
    for (auto it = descriptors.cbegin(); it != descriptors.cend(); ++it)
        if (it->uuid == uuid)
            return QLowEnergyDescriptor(s, m_handle, it.key());
    return QLowEnergyDescriptor();
}

/*!
    Returns the client characteristic configuration descriptor, which switches notifications and indications; an
    invalid descriptor if the characteristic has none.
*/
QLowEnergyDescriptor QLowEnergyCharacteristic::clientCharacteristicConfiguration() const {
    return descriptor(cccdUuid());
}

/*!
    Returns the descriptors, in the order of their handles.
*/
QList<QLowEnergyDescriptor> QLowEnergyCharacteristic::descriptors() const {
    QList<QLowEnergyDescriptor> list;
    QLowEnergyServicePrivate *s = service();
    if (!s)
        return list;
    const auto descriptors = s->characteristics.value(m_handle).descriptors;
    for (auto it = descriptors.cbegin(); it != descriptors.cend(); ++it)
        list.append(QLowEnergyDescriptor(s, m_handle, it.key()));
    return list;
}

/*!
    Returns \c true if the characteristic still belongs to a service that is there.
*/
bool QLowEnergyCharacteristic::isValid() const {
    const QLowEnergyServicePrivate *s = service();
    return s && s->state != QLowEnergyService::InvalidService && s->characteristics.contains(m_handle);
}
