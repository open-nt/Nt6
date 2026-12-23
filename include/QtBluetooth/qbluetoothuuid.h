// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/quuid.h>

class QBluetoothUuid : public QUuid {
public:
    enum class ProtocolUuid : quint16 { L2cap = 0x0100, Rfcomm = 0x0003, Att = 0x0007 };
    enum class ServiceClassUuid : quint16 {
        SerialPort = 0x1101,
        GenericAccess = 0x1800,
        GenericAttribute = 0x1801,
        DeviceInformation = 0x180A,
        BatteryService = 0x180F,
    };
    enum class CharacteristicType : quint16 {
        DeviceName = 0x2A00,
        Appearance = 0x2A01,
        ServiceChanged = 0x2A05,
        BatteryLevel = 0x2A19,
        ManufacturerNameString = 0x2A29,
        ModelNumberString = 0x2A24,
        SerialNumberString = 0x2A25,
        FirmwareRevisionString = 0x2A26,
    };
    enum class DescriptorType : quint16 {
        UnknownDescriptorType = 0x0,
        CharacteristicExtendedProperties = 0x2900,
        CharacteristicUserDescription = 0x2901,
        ClientCharacteristicConfiguration = 0x2902,
        ServerCharacteristicConfiguration = 0x2903,
        CharacteristicPresentationFormat = 0x2904,
    };

    constexpr QBluetoothUuid() noexcept = default;
    constexpr QBluetoothUuid(quint16 uuid) noexcept : QBluetoothUuid(quint32(uuid)) {}
    constexpr QBluetoothUuid(quint32 uuid) noexcept
        : QUuid(uuid, 0x0000, 0x1000, 0x80, 0x00, 0x00, 0x80, 0x5F, 0x9B, 0x34, 0xFB) {}
    constexpr QBluetoothUuid(ProtocolUuid uuid) noexcept : QBluetoothUuid(quint16(uuid)) {}
    constexpr QBluetoothUuid(ServiceClassUuid uuid) noexcept : QBluetoothUuid(quint16(uuid)) {}
    constexpr QBluetoothUuid(CharacteristicType uuid) noexcept : QBluetoothUuid(quint16(uuid)) {}
    constexpr QBluetoothUuid(DescriptorType uuid) noexcept : QBluetoothUuid(quint16(uuid)) {}
    constexpr QBluetoothUuid(const QUuid &uuid) noexcept : QUuid(uuid) {}
    explicit QBluetoothUuid(const QString &uuid);

    int minimumSize() const;
    quint16 toUInt16(bool *ok = nullptr) const;
    quint32 toUInt32(bool *ok = nullptr) const;

    static QString serviceClassToString(ServiceClassUuid uuid);
    static QString characteristicToString(CharacteristicType uuid);
    static QString descriptorToString(DescriptorType uuid);
};

Q_DECLARE_METATYPE(QBluetoothUuid)
