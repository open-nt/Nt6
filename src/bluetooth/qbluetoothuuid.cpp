// MIT License - see LICENSE
#include "qbluetoothuuid.h"

#include <algorithm>

/*!
    \class QBluetoothUuid
    \inmodule NtBluetooth
    \since 6.5
    \brief The QBluetoothUuid class holds a Bluetooth UUID.

    Bluetooth gives its standard services, characteristics and descriptors 16-bit numbers, which stand for UUIDs
    in the Bluetooth base UUID \c{0000xxxx-0000-1000-8000-00805F9B34FB}:

    \code
    QBluetoothUuid cccd(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
    cccd.toUInt16(); // 0x2902
    QBluetoothUuid custom(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e"));
    \endcode

    \differences
    The enumerations hold the values that Low Energy clients use most, not all of Bluetooth's assigned numbers.
    There is no \c protocolToString().
    \enddifferences
*/

/*!
    \enum QBluetoothUuid::ProtocolUuid
    Some Bluetooth protocols.
    \value L2cap L2CAP.
    \value Rfcomm RFCOMM.
    \value Att The attribute protocol.
*/

/*!
    \enum QBluetoothUuid::ServiceClassUuid
    Some standard services.
    \value SerialPort The serial port profile of Bluetooth Classic.
    \value GenericAccess The generic access service of every Low Energy device.
    \value GenericAttribute The generic attribute service.
    \value DeviceInformation The device information service.
    \value BatteryService The battery service.
*/

/*!
    \enum QBluetoothUuid::CharacteristicType
    Some standard characteristics.
    \value DeviceName The device's name.
    \value Appearance The device's appearance.
    \value ServiceChanged Services have changed.
    \value BatteryLevel The battery's level in percent.
    \value ManufacturerNameString The maker's name.
    \value ModelNumberString The model number.
    \value SerialNumberString The serial number.
    \value FirmwareRevisionString The firmware revision.
*/

/*!
    \enum QBluetoothUuid::DescriptorType
    The standard descriptors.
    \value UnknownDescriptorType Not a standard descriptor.
    \value CharacteristicExtendedProperties More properties of the characteristic.
    \value CharacteristicUserDescription A description of the characteristic for people.
    \value ClientCharacteristicConfiguration Turns notifications and indications on and off (the CCCD).
    \value ServerCharacteristicConfiguration Turns broadcasts on and off.
    \value CharacteristicPresentationFormat The format of the value.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid()
    Constructs a null UUID.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid(quint16 uuid)
    Constructs the UUID of the 16-bit Bluetooth number \a uuid.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid(quint32 uuid)
    Constructs the UUID of the 32-bit Bluetooth number \a uuid.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid(QBluetoothUuid::ProtocolUuid uuid)
    Constructs the UUID of the protocol \a uuid.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid(QBluetoothUuid::ServiceClassUuid uuid)
    Constructs the UUID of the service \a uuid.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid(QBluetoothUuid::CharacteristicType uuid)
    Constructs the UUID of the characteristic \a uuid.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid(QBluetoothUuid::DescriptorType uuid)
    Constructs the UUID of the descriptor \a uuid.
*/

/*!
    \fn QBluetoothUuid::QBluetoothUuid(const QUuid &uuid)
    Constructs a copy of \a uuid.
*/

/*!
    Constructs a UUID from its text, \a uuid, with or without braces.
*/
QBluetoothUuid::QBluetoothUuid(const QString &uuid) : QUuid(uuid) {}

namespace {
constexpr QUuid kBase(0x00000000, 0x0000, 0x1000, 0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB);

bool inBase(const QUuid &u) {
    return u.data2 == kBase.data2 && u.data3 == kBase.data3 && std::equal(u.data4, u.data4 + 8, kBase.data4);
}
} // namespace

/*!
    Returns 2, 4 or 16: the bytes that the UUID needs, as a 16-bit or 32-bit Bluetooth number or in full.
*/
int QBluetoothUuid::minimumSize() const {
    if (!inBase(*this))
        return 16;
    return data1 <= 0xFFFF ? 2 : 4;
}

/*!
    Returns the UUID as a 16-bit Bluetooth number. \a ok, if not null, is set to whether it is one.
*/
quint16 QBluetoothUuid::toUInt16(bool *ok) const {
    const bool is = minimumSize() == 2;
    if (ok)
        *ok = is;
    return is ? quint16(data1) : 0;
}

/*!
    Returns the UUID as a 32-bit Bluetooth number. \a ok, if not null, is set to whether it is one.
*/
quint32 QBluetoothUuid::toUInt32(bool *ok) const {
    const bool is = minimumSize() <= 4;
    if (ok)
        *ok = is;
    return is ? quint32(data1) : 0;
}

/*!
    Returns the name of the service \a uuid, or an empty string.
*/
QString QBluetoothUuid::serviceClassToString(ServiceClassUuid uuid) {
    switch (uuid) {
    case ServiceClassUuid::SerialPort:
        return QStringLiteral("Serial Port");
    case ServiceClassUuid::GenericAccess:
        return QStringLiteral("Generic Access");
    case ServiceClassUuid::GenericAttribute:
        return QStringLiteral("Generic Attribute");
    case ServiceClassUuid::DeviceInformation:
        return QStringLiteral("Device Information");
    case ServiceClassUuid::BatteryService:
        return QStringLiteral("Battery Service");
    }
    return {};
}

/*!
    Returns the name of the characteristic \a uuid, or an empty string.
*/
QString QBluetoothUuid::characteristicToString(CharacteristicType uuid) {
    switch (uuid) {
    case CharacteristicType::DeviceName:
        return QStringLiteral("Device Name");
    case CharacteristicType::Appearance:
        return QStringLiteral("Appearance");
    case CharacteristicType::ServiceChanged:
        return QStringLiteral("Service Changed");
    case CharacteristicType::BatteryLevel:
        return QStringLiteral("Battery Level");
    case CharacteristicType::ManufacturerNameString:
        return QStringLiteral("Manufacturer Name String");
    case CharacteristicType::ModelNumberString:
        return QStringLiteral("Model Number String");
    case CharacteristicType::SerialNumberString:
        return QStringLiteral("Serial Number String");
    case CharacteristicType::FirmwareRevisionString:
        return QStringLiteral("Firmware Revision String");
    }
    return {};
}

/*!
    Returns the name of the descriptor \a uuid, or an empty string.
*/
QString QBluetoothUuid::descriptorToString(DescriptorType uuid) {
    switch (uuid) {
    case DescriptorType::UnknownDescriptorType:
        return {};
    case DescriptorType::CharacteristicExtendedProperties:
        return QStringLiteral("Characteristic Extended Properties");
    case DescriptorType::CharacteristicUserDescription:
        return QStringLiteral("Characteristic User Description");
    case DescriptorType::ClientCharacteristicConfiguration:
        return QStringLiteral("Client Characteristic Configuration");
    case DescriptorType::ServerCharacteristicConfiguration:
        return QStringLiteral("Server Characteristic Configuration");
    case DescriptorType::CharacteristicPresentationFormat:
        return QStringLiteral("Characteristic Presentation Format");
    }
    return {};
}
