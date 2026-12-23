// MIT License - see LICENSE
#include <QtBluetooth/qlowenergydescriptor.h>

#include "qlowenergyservice_p.h"

/*!
    \class QLowEnergyDescriptor
    \inmodule NtBluetooth
    \brief The QLowEnergyDescriptor class is a descriptor of a GATT characteristic.
    \since Nt 6.5

    A descriptor describes or configures a characteristic: a user description, a presentation format, or the client
    characteristic configuration that switches its notifications. QLowEnergyCharacteristic::descriptors() returns
    them; QLowEnergyService reads and writes them. Like a characteristic, an object is a handle into its service.

    \differences
    None known.
    \enddifferences

    \sa QLowEnergyCharacteristic, QLowEnergyService
*/

/*!
    \fn QLowEnergyDescriptor::QLowEnergyDescriptor()

    Constructs an invalid descriptor.
*/

QLowEnergyDescriptor::QLowEnergyDescriptor(QLowEnergyServicePrivate *service, QLowEnergyHandle characteristic,
                                           QLowEnergyHandle descriptor)
    : m_service(service), m_characteristic(characteristic), m_handle(descriptor) {}

QLowEnergyServicePrivate *QLowEnergyDescriptor::service() const {
    return static_cast<QLowEnergyServicePrivate *>(m_service.data());
}

/*!
    Returns \c true if the descriptor still belongs to a service that is there.
*/
bool QLowEnergyDescriptor::isValid() const {
    const QLowEnergyServicePrivate *s = service();
    return s && s->state != QLowEnergyService::InvalidService &&
           s->characteristics.value(m_characteristic).descriptors.contains(m_handle);
}

/*!
    Returns the value that the service last read or wrote.
*/
QByteArray QLowEnergyDescriptor::value() const {
    const QLowEnergyServicePrivate *s = service();
    return s ? s->characteristics.value(m_characteristic).descriptors.value(m_handle).value : QByteArray();
}

/*!
    Returns the UUID of the descriptor; a null UUID if it is invalid.
*/
QBluetoothUuid QLowEnergyDescriptor::uuid() const {
    const QLowEnergyServicePrivate *s = service();
    return s ? s->characteristics.value(m_characteristic).descriptors.value(m_handle).uuid : QBluetoothUuid();
}

/*!
    Returns the name of the descriptor for the descriptors that the Bluetooth SIG assigned, or an empty string.
*/
QString QLowEnergyDescriptor::name() const { return QBluetoothUuid::descriptorToString(type()); }

/*!
    Returns the kind of descriptor, or QBluetoothUuid::DescriptorType::UnknownDescriptorType.
*/
QBluetoothUuid::DescriptorType QLowEnergyDescriptor::type() const {
    bool ok = false;
    const quint16 value = uuid().toUInt16(&ok);
    if (!ok)
        return QBluetoothUuid::DescriptorType::UnknownDescriptorType;
    const auto type = static_cast<QBluetoothUuid::DescriptorType>(value);
    return QBluetoothUuid::descriptorToString(type).isEmpty() ? QBluetoothUuid::DescriptorType::UnknownDescriptorType
                                                              : type;
}
