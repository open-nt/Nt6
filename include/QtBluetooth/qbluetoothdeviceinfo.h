// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qhash.h>
#include <QtCore/qstring.h>

class QBluetoothDeviceInfo {
public:
    enum MajorDeviceClass : quint8 {
        MiscellaneousDevice = 0,
        ComputerDevice = 1,
        PhoneDevice = 2,
        NetworkDevice = 3,
        AudioVideoDevice = 4,
        PeripheralDevice = 5,
        ImagingDevice = 6,
        WearableDevice = 7,
        ToyDevice = 8,
        HealthDevice = 9,
        UncategorizedDevice = 31
    };

    enum MinorMiscellaneousClass : quint8 { UncategorizedMiscellaneous = 0 };

    enum MinorComputerClass : quint8 {
        UncategorizedComputer = 0,
        DesktopComputer = 1,
        ServerComputer = 2,
        LaptopComputer = 3,
        HandheldClamShellComputer = 4,
        HandheldComputer = 5,
        WearableComputer = 6
    };

    enum MinorPhoneClass : quint8 {
        UncategorizedPhone = 0,
        CellularPhone = 1,
        CordlessPhone = 2,
        SmartPhone = 3,
        WiredModemOrVoiceGatewayPhone = 4,
        CommonIsdnAccessPhone = 5
    };

    enum MinorNetworkClass : quint8 {
        NetworkFullService = 0x00,
        NetworkLoadFactorOne = 0x08,
        NetworkLoadFactorTwo = 0x10,
        NetworkLoadFactorThree = 0x18,
        NetworkLoadFactorFour = 0x20,
        NetworkLoadFactorFive = 0x28,
        NetworkLoadFactorSix = 0x30,
        NetworkNoService = 0x38
    };

    enum MinorAudioVideoClass : quint8 {
        UncategorizedAudioVideoDevice = 0,
        WearableHeadsetDevice = 1,
        HandsFreeDevice = 2,
        Microphone = 4,
        Loudspeaker = 5,
        Headphones = 6,
        PortableAudioDevice = 7,
        CarAudio = 8,
        SetTopBox = 9,
        HiFiAudioDevice = 10,
        Vcr = 11,
        VideoCamera = 12,
        Camcorder = 13,
        VideoMonitor = 14,
        VideoDisplayAndLoudspeaker = 15,
        VideoConferencing = 16,
        GamingDevice = 18
    };

    enum MinorPeripheralClass : quint8 {
        UncategorizedPeripheral = 0,
        KeyboardPeripheral = 0x10,
        PointingDevicePeripheral = 0x20,
        KeyboardWithPointingDevicePeripheral = 0x30,
        JoystickPeripheral = 0x01,
        GamepadPeripheral = 0x02,
        RemoteControlPeripheral = 0x03,
        SensingDevicePeripheral = 0x04,
        DigitizerTabletPeripheral = 0x05,
        CardReaderPeripheral = 0x06
    };

    enum MinorImagingClass : quint8 {
        UncategorizedImagingDevice = 0,
        ImageDisplay = 0x04,
        ImageCamera = 0x08,
        ImageScanner = 0x10,
        ImagePrinter = 0x20
    };

    enum MinorWearableClass : quint8 {
        UncategorizedWearableDevice = 0,
        WearableWristWatch = 1,
        WearablePager = 2,
        WearableJacket = 3,
        WearableHelmet = 4,
        WearableGlasses = 5
    };

    enum MinorToyClass : quint8 {
        UncategorizedToy = 0,
        ToyRobot = 1,
        ToyVehicle = 2,
        ToyDoll = 3,
        ToyController = 4,
        ToyGame = 5
    };

    enum MinorHealthClass : quint8 {
        UncategorizedHealthDevice = 0,
        HealthBloodPressureMonitor = 0x1,
        HealthThermometer = 0x2,
        HealthWeightScale = 0x3,
        HealthGlucoseMeter = 0x4,
        HealthPulseOximeter = 0x5,
        HealthDataDisplay = 0x7,
        HealthStepCounter = 0x8
    };

    enum ServiceClass : quint16 {
        NoService = 0x0000,
        PositioningService = 0x0001,
        NetworkingService = 0x0002,
        RenderingService = 0x0004,
        CapturingService = 0x0008,
        ObjectTransferService = 0x0010,
        AudioService = 0x0020,
        TelephonyService = 0x0040,
        InformationService = 0x0080,
        AllServices = 0x07ff
    };
    Q_DECLARE_FLAGS(ServiceClasses, ServiceClass)

    enum class Field { None = 0x0000, RSSI = 0x0001, ManufacturerData = 0x0002, ServiceData = 0x0004, All = 0x7fff };
    Q_DECLARE_FLAGS(Fields, Field)

    enum CoreConfiguration {
        UnknownCoreConfiguration = 0x0,
        LowEnergyCoreConfiguration = 0x01,
        BaseRateCoreConfiguration = 0x02,
        BaseRateAndLowEnergyCoreConfiguration = 0x03
    };
    Q_DECLARE_FLAGS(CoreConfigurations, CoreConfiguration)

    QBluetoothDeviceInfo() = default;
    QBluetoothDeviceInfo(const QBluetoothAddress &address, const QString &name, quint32 classOfDevice);
    QBluetoothDeviceInfo(const QBluetoothUuid &uuid, const QString &name, quint32 classOfDevice);

    bool isValid() const { return m_valid; }
    bool isCached() const { return m_cached; }
    void setCached(bool cached) { m_cached = cached; }

    QBluetoothAddress address() const { return m_address; }
    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; }
    QBluetoothUuid deviceUuid() const { return m_uuid; }
    void setDeviceUuid(const QBluetoothUuid &uuid) { m_uuid = uuid; }

    ServiceClasses serviceClasses() const { return m_serviceClasses; }
    MajorDeviceClass majorDeviceClass() const { return m_majorClass; }
    quint8 minorDeviceClass() const { return m_minorClass; }

    qint16 rssi() const { return m_rssi; }
    void setRssi(qint16 signal) { m_rssi = signal; }

    void setServiceUuids(const QList<QBluetoothUuid> &uuids) { m_serviceUuids = uuids; }
    QList<QBluetoothUuid> serviceUuids() const { return m_serviceUuids; }

    QList<quint16> manufacturerIds() const;
    QByteArray manufacturerData(quint16 manufacturerId) const;
    bool setManufacturerData(quint16 manufacturerId, const QByteArray &data);
    QMultiHash<quint16, QByteArray> manufacturerData() const { return m_manufacturerData; }

    QList<QBluetoothUuid> serviceIds() const;
    QByteArray serviceData(const QBluetoothUuid &serviceId) const;
    bool setServiceData(const QBluetoothUuid &serviceId, const QByteArray &data);
    QMultiHash<QBluetoothUuid, QByteArray> serviceData() const { return m_serviceData; }

    void setCoreConfigurations(CoreConfigurations coreConfigs) { m_coreConfigurations = coreConfigs; }
    CoreConfigurations coreConfigurations() const { return m_coreConfigurations; }

    friend bool operator==(const QBluetoothDeviceInfo &a, const QBluetoothDeviceInfo &b);
    friend bool operator!=(const QBluetoothDeviceInfo &a, const QBluetoothDeviceInfo &b) { return !(a == b); }

private:
    void setClassOfDevice(quint32 classOfDevice);

    QBluetoothAddress m_address;
    QBluetoothUuid m_uuid;
    QString m_name;
    QList<QBluetoothUuid> m_serviceUuids;
    QMultiHash<quint16, QByteArray> m_manufacturerData;
    QMultiHash<QBluetoothUuid, QByteArray> m_serviceData;
    ServiceClasses m_serviceClasses;
    CoreConfigurations m_coreConfigurations;
    MajorDeviceClass m_majorClass = MiscellaneousDevice;
    quint8 m_minorClass = 0;
    qint16 m_rssi = 0;
    bool m_valid = false;
    bool m_cached = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetoothDeviceInfo::ServiceClasses)
Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetoothDeviceInfo::Fields)
Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetoothDeviceInfo::CoreConfigurations)

Q_DECLARE_METATYPE(QBluetoothDeviceInfo)
