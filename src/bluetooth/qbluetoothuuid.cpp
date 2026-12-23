// MIT License - see LICENSE
#include <QtBluetooth/qbluetoothuuid.h>

#include <QtCore/qdebug.h>

/*!
    \class QBluetoothUuid
    \inmodule NtBluetooth
    \brief The QBluetoothUuid class holds a UUID of Bluetooth: a service class, protocol, characteristic or
    descriptor.
    \since Nt 6.5

    Bluetooth names services, protocols, characteristics and descriptors with 128-bit UUIDs. Those that the Bluetooth
    SIG assigned have a short form of 16 or 32 bits, which stands for the UUID made by putting the number in the first
    32 bits of the Bluetooth Base UUID, \c{00000000-0000-1000-8000-00805F9B34FB}: the 16-bit number \c 0x180D, the
    Heart Rate service, is \c{0000180D-0000-1000-8000-00805F9B34FB}. The constructors that take a number, or one of
    the enums of this class, expand it that way, and toUInt16(), toUInt32() and minimumSize() find the short form
    again.

    \code
    const QBluetoothUuid heartRate(QBluetoothUuid::ServiceClassUuid::HeartRate);
    bool ok = false;
    const quint16 number = heartRate.toUInt16(&ok); // 0x180d, ok is true
    \endcode

    A QBluetoothUuid is a QUuid, so it is written and read in the forms of QUuid.

    \differences
    None known.
    \enddifferences

    \sa QBluetoothServiceInfo, QLowEnergyService
*/

/*!
    \enum QBluetoothUuid::ProtocolUuid

    The protocols of Bluetooth, by their assigned 16-bit numbers, as they appear in the protocol descriptor list of a
    service record (QBluetoothServiceInfo::ProtocolDescriptorList).

    \value Sdp Service Discovery Protocol.
    \value Udp User Datagram Protocol.
    \value Rfcomm Radio Frequency Communication.
    \value Tcp Transmission Control Protocol.
    \value TcsBin Telephony Control Specification - Binary.
    \value TcsAt Telephony Control Specification - AT.
    \value Att Attribute Protocol.
    \value Obex Object Exchange Protocol.
    \value Ip Internet Protocol.
    \value Ftp File Transfer Protocol.
    \value Http Hypertext Transfer Protocol.
    \value Wsp Wireless Short Packet Protocol.
    \value Bnep Bluetooth Network Encapsulation Protocol.
    \value Upnp Extended Service Discovery Profile.
    \value Hidp Human Interface Device Protocol.
    \value HardcopyControlChannel Hardcopy Control Channel.
    \value HardcopyDataChannel Hardcopy Data Channel.
    \value HardcopyNotification Hardcopy Notification.
    \value Avctp Audio/Video Control Transport Protocol.
    \value Avdtp Audio/Video Distribution Transport Protocol.
    \value Cmtp Common ISDN Access Protocol.
    \value UdiCPlain Unrestricted Digital Information Profile C-Plane.
    \value McapControlChannel Multi-Channel Adaptation Protocol - Control.
    \value McapDataChannel Multi-Channel Adaptation Protocol - Data.
    \value L2cap Logical Link Control and Adaptation Protocol.
*/

/*!
    \enum QBluetoothUuid::ServiceClassUuid

    The service classes and profiles of classic Bluetooth, and the services of Bluetooth Low Energy (from \c
    GenericAccess on), by their assigned 16-bit numbers.

    \value ServiceDiscoveryServer Service Discovery Server.
    \value BrowseGroupDescriptor Browse Group Descriptor.
    \value PublicBrowseGroup Public Browse Group.
    \value SerialPort Serial Port Profile.
    \value LANAccessUsingPPP LAN Access Profile.
    \value DialupNetworking Dial-Up Networking.
    \value IrMCSync Synchronization.
    \value ObexObjectPush Object Push.
    \value OBEXFileTransfer File Transfer.
    \value IrMCSyncCommand Synchronization Command.
    \value Headset Headset.
    \value AudioSource Audio Source.
    \value AudioSink Audio Sink.
    \value AV_RemoteControlTarget Audio/Video Remote Control Target.
    \value AdvancedAudioDistribution Advanced Audio Distribution.
    \value AV_RemoteControl Audio/Video Remote Control.
    \value AV_RemoteControlController Audio/Video Remote Control Controller.
    \value HeadsetAG Headset Audio Gateway.
    \value PANU Personal Area Networking User.
    \value NAP Personal Area Networking Network Access Point.
    \value GN Personal Area Networking Group Ad-hoc Network.
    \value DirectPrinting Basic Printing Direct Printing.
    \value ReferencePrinting Basic Printing Reference Printing.
    \value BasicImage Basic Imaging Profile.
    \value ImagingResponder Basic Imaging Responder.
    \value ImagingAutomaticArchive Basic Imaging Automatic Archive.
    \value ImagingReferenceObjects Basic Imaging Referenced Objects.
    \value Handsfree Hands-Free.
    \value HandsfreeAudioGateway Hands-Free Audio Gateway.
    \value DirectPrintingReferenceObjectsService Basic Printing Referenced Objects.
    \value ReflectedUI Basic Printing Reflected UI.
    \value BasicPrinting Basic Printing.
    \value PrintingStatus Basic Printing Status.
    \value HumanInterfaceDeviceService Human Interface Device.
    \value HardcopyCableReplacement Hardcopy Cable Replacement.
    \value HCRPrint Hardcopy Cable Replacement Print.
    \value HCRScan Hardcopy Cable Replacement Scan.
    \value SIMAccess SIM Access.
    \value PhonebookAccessPCE Phonebook Access Client.
    \value PhonebookAccessPSE Phonebook Access Server.
    \value PhonebookAccess Phonebook Access.
    \value HeadsetHS Headset HS.
    \value MessageAccessServer Message Access Server.
    \value MessageNotificationServer Message Notification Server.
    \value MessageAccessProfile Message Access.
    \value GNSS Global Navigation Satellite System.
    \value GNSSServer Global Navigation Satellite System Server.
    \value Display3D 3D Synchronization Display.
    \value Glasses3D 3D Synchronization Glasses.
    \value Synchronization3D 3D Synchronization.
    \value MPSProfile Multi-Profile Specification Profile.
    \value MPSService Multi-Profile Specification Service.
    \value PnPInformation Device Identification.
    \value GenericNetworking Generic Networking.
    \value GenericFileTransfer Generic File Transfer.
    \value GenericAudio Generic Audio.
    \value GenericTelephony Generic Telephony.
    \value VideoSource Video Source.
    \value VideoSink Video Sink.
    \value VideoDistribution Video Distribution.
    \value HDP Health Device.
    \value HDPSource Health Device Source.
    \value HDPSink Health Device Sink.
    \value GenericAccess Generic Access.
    \value GenericAttribute Generic Attribute.
    \value ImmediateAlert Immediate Alert.
    \value LinkLoss Link Loss.
    \value TxPower Tx Power.
    \value CurrentTimeService Current Time Service.
    \value ReferenceTimeUpdateService Reference Time Update Service.
    \value NextDSTChangeService Next DST Change Service.
    \value Glucose Glucose.
    \value HealthThermometer Health Thermometer.
    \value DeviceInformation Device Information.
    \value HeartRate Heart Rate.
    \value PhoneAlertStatusService Phone Alert Status Service.
    \value BatteryService Battery Service.
    \value BloodPressure Blood Pressure.
    \value AlertNotificationService Alert Notification Service.
    \value HumanInterfaceDevice Human Interface Device over GATT.
    \value ScanParameters Scan Parameters.
    \value RunningSpeedAndCadence Running Speed and Cadence.
    \value CyclingSpeedAndCadence Cycling Speed and Cadence.
    \value CyclingPower Cycling Power.
    \value LocationAndNavigation Location and Navigation.
    \value EnvironmentalSensing Environmental Sensing.
    \value BodyComposition Body Composition.
    \value UserData User Data.
    \value WeightScale Weight Scale.
    \value BondManagement Bond Management.
    \value ContinuousGlucoseMonitoring Continuous Glucose Monitoring.
*/

/*!
    \enum QBluetoothUuid::CharacteristicType

    The characteristics of Bluetooth Low Energy that the Bluetooth SIG assigned 16-bit numbers to.

    \value UnknownCharacteristic A characteristic that is not known.
    \value DeviceName Device Name.
    \value Appearance Appearance.
    \value PeripheralPrivacyFlag Peripheral Privacy Flag.
    \value ReconnectionAddress Reconnection Address.
    \value PeripheralPreferredConnectionParameters Peripheral Preferred Connection Parameters.
    \value ServiceChanged Service Changed.
    \value AlertLevel Alert Level.
    \value TxPowerLevel Tx Power Level.
    \value DateTime Date Time.
    \value DayOfWeek Day of Week.
    \value DayDateTime Day Date Time.
    \value ExactTime256 Exact Time 256.
    \value DSTOffset DST Offset.
    \value TimeZone Time Zone.
    \value LocalTimeInformation Local Time Information.
    \value TimeWithDST Time with DST.
    \value TimeAccuracy Time Accuracy.
    \value TimeSource Time Source.
    \value ReferenceTimeInformation Reference Time Information.
    \value TimeUpdateControlPoint Time Update Control Point.
    \value TimeUpdateState Time Update State.
    \value GlucoseMeasurement Glucose Measurement.
    \value BatteryLevel Battery Level.
    \value TemperatureMeasurement Temperature Measurement.
    \value TemperatureType Temperature Type.
    \value IntermediateTemperature Intermediate Temperature.
    \value MeasurementInterval Measurement Interval.
    \value BootKeyboardInputReport Boot Keyboard Input Report.
    \value SystemID System ID.
    \value ModelNumberString Model Number String.
    \value SerialNumberString Serial Number String.
    \value FirmwareRevisionString Firmware Revision String.
    \value HardwareRevisionString Hardware Revision String.
    \value SoftwareRevisionString Software Revision String.
    \value ManufacturerNameString Manufacturer Name String.
    \value IEEE1107320601RegulatoryCertificationDataList IEEE 11073-20601 Regulatory Certification Data List.
    \value CurrentTime Current Time.
    \value MagneticDeclination Magnetic Declination.
    \value ScanRefresh Scan Refresh.
    \value BootKeyboardOutputReport Boot Keyboard Output Report.
    \value BootMouseInputReport Boot Mouse Input Report.
    \value GlucoseMeasurementContext Glucose Measurement Context.
    \value BloodPressureMeasurement Blood Pressure Measurement.
    \value IntermediateCuffPressure Intermediate Cuff Pressure.
    \value HeartRateMeasurement Heart Rate Measurement.
    \value BodySensorLocation Body Sensor Location.
    \value HeartRateControlPoint Heart Rate Control Point.
    \value AlertStatus Alert Status.
    \value RingerControlPoint Ringer Control Point.
    \value RingerSetting Ringer Setting.
    \value AlertCategoryIDBitMask Alert Category ID Bit Mask.
    \value AlertCategoryID Alert Category ID.
    \value AlertNotificationControlPoint Alert Notification Control Point.
    \value UnreadAlertStatus Unread Alert Status.
    \value NewAlert New Alert.
    \value SupportedNewAlertCategory Supported New Alert Category.
    \value SupportedUnreadAlertCategory Supported Unread Alert Category.
    \value BloodPressureFeature Blood Pressure Feature.
    \value HIDInformation HID Information.
    \value ReportMap Report Map.
    \value HIDControlPoint HID Control Point.
    \value Report Report.
    \value ProtocolMode Protocol Mode.
    \value ScanIntervalWindow Scan Interval Window.
    \value PnPID PnP ID.
    \value GlucoseFeature Glucose Feature.
    \value RecordAccessControlPoint Record Access Control Point.
    \value RSCMeasurement RSC Measurement.
    \value RSCFeature RSC Feature.
    \value SCControlPoint SC Control Point.
    \value CSCMeasurement CSC Measurement.
    \value CSCFeature CSC Feature.
    \value SensorLocation Sensor Location.
    \value CyclingPowerMeasurement Cycling Power Measurement.
    \value CyclingPowerVector Cycling Power Vector.
    \value CyclingPowerFeature Cycling Power Feature.
    \value CyclingPowerControlPoint Cycling Power Control Point.
    \value LocationAndSpeed Location and Speed.
    \value Navigation Navigation.
    \value PositionQuality Position Quality.
    \value LNFeature LN Feature.
    \value LNControlPoint LN Control Point.
    \value Elevation Elevation.
    \value Pressure Pressure.
    \value Temperature Temperature.
    \value Humidity Humidity.
    \value TrueWindSpeed True Wind Speed.
    \value TrueWindDirection True Wind Direction.
    \value ApparentWindSpeed Apparent Wind Speed.
    \value ApparentWindDirection Apparent Wind Direction.
    \value GustFactor Gust Factor.
    \value PollenConcentration Pollen Concentration.
    \value UVIndex UV Index.
    \value Irradiance Irradiance.
    \value Rainfall Rainfall.
    \value WindChill Wind Chill.
    \value HeatIndex Heat Index.
    \value DewPoint Dew Point.
    \value DescriptorValueChanged Descriptor Value Changed.
    \value AerobicHeartRateLowerLimit Aerobic Heart Rate Lower Limit.
    \value AerobicThreshold Aerobic Threshold.
    \value Age Age.
    \value AnaerobicHeartRateLowerLimit Anaerobic Heart Rate Lower Limit.
    \value AnaerobicHeartRateUpperLimit Anaerobic Heart Rate Upper Limit.
    \value AnaerobicThreshold Anaerobic Threshold.
    \value AerobicHeartRateUpperLimit Aerobic Heart Rate Upper Limit.
    \value DateOfBirth Date of Birth.
    \value DateOfThresholdAssessment Date of Threshold Assessment.
    \value EmailAddress Email Address.
    \value FatBurnHeartRateLowerLimit Fat Burn Heart Rate Lower Limit.
    \value FatBurnHeartRateUpperLimit Fat Burn Heart Rate Upper Limit.
    \value FirstName First Name.
    \value FiveZoneHeartRateLimits Five Zone Heart Rate Limits.
    \value Gender Gender.
    \value HeartRateMax Heart Rate Max.
    \value Height Height.
    \value HipCircumference Hip Circumference.
    \value LastName Last Name.
    \value MaximumRecommendedHeartRate Maximum Recommended Heart Rate.
    \value RestingHeartRate Resting Heart Rate.
    \value SportTypeForAerobicAnaerobicThresholds Sport Type for Aerobic and Anaerobic Thresholds.
    \value ThreeZoneHeartRateLimits Three Zone Heart Rate Limits.
    \value TwoZoneHeartRateLimits Two Zone Heart Rate Limits.
    \value VO2Max VO2 Max.
    \value WaistCircumference Waist Circumference.
    \value Weight Weight.
    \value DatabaseChangeIncrement Database Change Increment.
    \value UserIndex User Index.
    \value BodyCompositionFeature Body Composition Feature.
    \value BodyCompositionMeasurement Body Composition Measurement.
    \value WeightMeasurement Weight Measurement.
    \value WeightScaleFeature Weight Scale Feature.
    \value UserControlPoint User Control Point.
    \value MagneticFluxDensity2D Magnetic Flux Density 2D.
    \value MagneticFluxDensity3D Magnetic Flux Density 3D.
    \value Language Language.
    \value BarometricPressureTrend Barometric Pressure Trend.
*/

/*!
    \enum QBluetoothUuid::DescriptorType

    The descriptors of characteristics of Bluetooth Low Energy that the Bluetooth SIG assigned 16-bit numbers to.

    \value UnknownDescriptorType A descriptor that is not known.
    \value CharacteristicExtendedProperties Characteristic Extended Properties.
    \value CharacteristicUserDescription Characteristic User Description.
    \value ClientCharacteristicConfiguration Client Characteristic Configuration.
    \value ServerCharacteristicConfiguration Server Characteristic Configuration.
    \value CharacteristicPresentationFormat Characteristic Presentation Format.
    \value CharacteristicAggregateFormat Characteristic Aggregate Format.
    \value ValidRange Valid Range.
    \value ExternalReportReference External Report Reference.
    \value ReportReference Report Reference.
    \value EnvironmentalSensingConfiguration Environmental Sensing Configuration.
    \value EnvironmentalSensingMeasurement Environmental Sensing Measurement.
    \value EnvironmentalSensingTriggerSetting Environmental Sensing Trigger Setting.
*/

namespace {

// The Bluetooth Base UUID, 00000000-0000-1000-8000-00805F9B34FB, with the given first 32 bits.
QUuid onBase(quint32 value) { return QUuid(value, 0x0000, 0x1000, 0x80, 0x00, 0x00, 0x80, 0x5f, 0x9b, 0x34, 0xfb); }

bool isOnBase(const QUuid &uuid) {
    const QUuid base = onBase(uuid.data1);
    return uuid == base;
}

} // namespace

/*!
    \fn constexpr QBluetoothUuid::QBluetoothUuid() noexcept

    Constructs a null UUID.

    \sa QUuid::isNull()
*/

/*!
    Constructs the UUID of the protocol \a uuid, its 16-bit number on the Bluetooth Base UUID.
*/
QBluetoothUuid::QBluetoothUuid(ProtocolUuid uuid) noexcept : QBluetoothUuid(static_cast<quint16>(uuid)) {}

/*!
    Constructs the UUID of the service class \a uuid, its 16-bit number on the Bluetooth Base UUID.
*/
QBluetoothUuid::QBluetoothUuid(ServiceClassUuid uuid) noexcept : QBluetoothUuid(static_cast<quint16>(uuid)) {}

/*!
    Constructs the UUID of the characteristic \a uuid, its 16-bit number on the Bluetooth Base UUID.
*/
QBluetoothUuid::QBluetoothUuid(CharacteristicType uuid) noexcept : QBluetoothUuid(static_cast<quint16>(uuid)) {}

/*!
    Constructs the UUID of the descriptor \a uuid, its 16-bit number on the Bluetooth Base UUID.
*/
QBluetoothUuid::QBluetoothUuid(DescriptorType uuid) noexcept : QBluetoothUuid(static_cast<quint16>(uuid)) {}

/*!
    Constructs the UUID that the 16-bit number \a uuid stands for: \a uuid on the Bluetooth Base UUID.

    \sa toUInt16()
*/
QBluetoothUuid::QBluetoothUuid(quint16 uuid) noexcept : QUuid(onBase(uuid)) {}

/*!
    Constructs the UUID that the 32-bit number \a uuid stands for: \a uuid on the Bluetooth Base UUID.

    \sa toUInt32()
*/
QBluetoothUuid::QBluetoothUuid(quint32 uuid) noexcept : QUuid(onBase(uuid)) {}

/*!
    Constructs the UUID from its 16 bytes \a uuid, in the byte order \a order: with \c QSysInfo::BigEndian, the
    default, the first byte is the most significant.

    \sa toUInt128()
*/
QBluetoothUuid::QBluetoothUuid(QUuid::Id128Bytes uuid, QSysInfo::Endian order) noexcept : QUuid(uuid, order) {}

/*!
    Constructs the UUID written in \a uuid, such as \c{"{0000180d-0000-1000-8000-00805f9b34fb}"}, with or without
    the braces, in upper or lower case. Text that is not a UUID gives the null UUID.
*/
QBluetoothUuid::QBluetoothUuid(const QString &uuid) : QUuid(uuid) {}

/*!
    Constructs a copy of the UUID \a uuid.
*/
QBluetoothUuid::QBluetoothUuid(const QUuid &uuid) noexcept : QUuid(uuid) {}

/*!
    Returns the smallest number of bytes that the UUID can be sent in: 2 if it is a 16-bit number on the Bluetooth
    Base UUID, 4 if it is a 32-bit number on it, and 16 otherwise. Returns 0 for the null UUID.

    \sa toUInt16(), toUInt32(), toUInt128()
*/
int QBluetoothUuid::minimumSize() const noexcept {
    if (isNull())
        return 0;
    if (!isOnBase(*this))
        return 16;
    return data1 <= 0xffffu ? 2 : 4;
}

/*!
    Returns the 16-bit number that the UUID stands for, if it is one on the Bluetooth Base UUID, and sets \a ok, if it
    is not null, to \c true. Otherwise returns 0 and sets \a ok to \c false.

    \sa minimumSize(), toUInt32()
*/
quint16 QBluetoothUuid::toUInt16(bool *ok) const noexcept {
    const bool fits = isOnBase(*this) && data1 <= 0xffffu;
    if (ok)
        *ok = fits;
    return fits ? static_cast<quint16>(data1) : quint16(0);
}

/*!
    Returns the 32-bit number that the UUID stands for, if it is one on the Bluetooth Base UUID, 16-bit numbers
    included, and sets \a ok, if it is not null, to \c true. Otherwise returns 0 and sets \a ok to \c false.

    \sa minimumSize(), toUInt16()
*/
quint32 QBluetoothUuid::toUInt32(bool *ok) const noexcept {
    const bool fits = isOnBase(*this);
    if (ok)
        *ok = fits;
    return fits ? data1 : quint32(0);
}

/*!
    Returns the 16 bytes of the UUID, the most significant first.

    \sa QUuid::toBytes()
*/
QUuid::Id128Bytes QBluetoothUuid::toUInt128() const noexcept { return toBytes(QSysInfo::BigEndian); }

/*!
    Returns the English name of the service class \a uuid, such as \c{"Serial Port Profile"} or \c{"Heart Rate"}, or an empty string if it is not known.

    \sa ServiceClassUuid
*/
QString QBluetoothUuid::serviceClassToString(QBluetoothUuid::ServiceClassUuid uuid) {
    switch (uuid) {
    case QBluetoothUuid::ServiceClassUuid::ServiceDiscoveryServer:
        return QStringLiteral("Service Discovery Server");
    case QBluetoothUuid::ServiceClassUuid::BrowseGroupDescriptor:
        return QStringLiteral("Browse Group Descriptor");
    case QBluetoothUuid::ServiceClassUuid::PublicBrowseGroup:
        return QStringLiteral("Public Browse Group");
    case QBluetoothUuid::ServiceClassUuid::SerialPort:
        return QStringLiteral("Serial Port Profile");
    case QBluetoothUuid::ServiceClassUuid::LANAccessUsingPPP:
        return QStringLiteral("LAN Access Profile");
    case QBluetoothUuid::ServiceClassUuid::DialupNetworking:
        return QStringLiteral("Dial-Up Networking");
    case QBluetoothUuid::ServiceClassUuid::IrMCSync:
        return QStringLiteral("Synchronization");
    case QBluetoothUuid::ServiceClassUuid::ObexObjectPush:
        return QStringLiteral("Object Push");
    case QBluetoothUuid::ServiceClassUuid::OBEXFileTransfer:
        return QStringLiteral("File Transfer");
    case QBluetoothUuid::ServiceClassUuid::IrMCSyncCommand:
        return QStringLiteral("Synchronization Command");
    case QBluetoothUuid::ServiceClassUuid::Headset:
        return QStringLiteral("Headset");
    case QBluetoothUuid::ServiceClassUuid::AudioSource:
        return QStringLiteral("Audio Source");
    case QBluetoothUuid::ServiceClassUuid::AudioSink:
        return QStringLiteral("Audio Sink");
    case QBluetoothUuid::ServiceClassUuid::AV_RemoteControlTarget:
        return QStringLiteral("Audio/Video Remote Control Target");
    case QBluetoothUuid::ServiceClassUuid::AdvancedAudioDistribution:
        return QStringLiteral("Advanced Audio Distribution");
    case QBluetoothUuid::ServiceClassUuid::AV_RemoteControl:
        return QStringLiteral("Audio/Video Remote Control");
    case QBluetoothUuid::ServiceClassUuid::AV_RemoteControlController:
        return QStringLiteral("Audio/Video Remote Control Controller");
    case QBluetoothUuid::ServiceClassUuid::HeadsetAG:
        return QStringLiteral("Headset Audio Gateway");
    case QBluetoothUuid::ServiceClassUuid::PANU:
        return QStringLiteral("Personal Area Networking User");
    case QBluetoothUuid::ServiceClassUuid::NAP:
        return QStringLiteral("Personal Area Networking Network Access Point");
    case QBluetoothUuid::ServiceClassUuid::GN:
        return QStringLiteral("Personal Area Networking Group Ad-hoc Network");
    case QBluetoothUuid::ServiceClassUuid::DirectPrinting:
        return QStringLiteral("Basic Printing Direct Printing");
    case QBluetoothUuid::ServiceClassUuid::ReferencePrinting:
        return QStringLiteral("Basic Printing Reference Printing");
    case QBluetoothUuid::ServiceClassUuid::BasicImage:
        return QStringLiteral("Basic Imaging Profile");
    case QBluetoothUuid::ServiceClassUuid::ImagingResponder:
        return QStringLiteral("Basic Imaging Responder");
    case QBluetoothUuid::ServiceClassUuid::ImagingAutomaticArchive:
        return QStringLiteral("Basic Imaging Automatic Archive");
    case QBluetoothUuid::ServiceClassUuid::ImagingReferenceObjects:
        return QStringLiteral("Basic Imaging Referenced Objects");
    case QBluetoothUuid::ServiceClassUuid::Handsfree:
        return QStringLiteral("Hands-Free");
    case QBluetoothUuid::ServiceClassUuid::HandsfreeAudioGateway:
        return QStringLiteral("Hands-Free Audio Gateway");
    case QBluetoothUuid::ServiceClassUuid::DirectPrintingReferenceObjectsService:
        return QStringLiteral("Basic Printing Referenced Objects");
    case QBluetoothUuid::ServiceClassUuid::ReflectedUI:
        return QStringLiteral("Basic Printing Reflected UI");
    case QBluetoothUuid::ServiceClassUuid::BasicPrinting:
        return QStringLiteral("Basic Printing");
    case QBluetoothUuid::ServiceClassUuid::PrintingStatus:
        return QStringLiteral("Basic Printing Status");
    case QBluetoothUuid::ServiceClassUuid::HumanInterfaceDeviceService:
        return QStringLiteral("Human Interface Device");
    case QBluetoothUuid::ServiceClassUuid::HardcopyCableReplacement:
        return QStringLiteral("Hardcopy Cable Replacement");
    case QBluetoothUuid::ServiceClassUuid::HCRPrint:
        return QStringLiteral("Hardcopy Cable Replacement Print");
    case QBluetoothUuid::ServiceClassUuid::HCRScan:
        return QStringLiteral("Hardcopy Cable Replacement Scan");
    case QBluetoothUuid::ServiceClassUuid::SIMAccess:
        return QStringLiteral("SIM Access");
    case QBluetoothUuid::ServiceClassUuid::PhonebookAccessPCE:
        return QStringLiteral("Phonebook Access Client");
    case QBluetoothUuid::ServiceClassUuid::PhonebookAccessPSE:
        return QStringLiteral("Phonebook Access Server");
    case QBluetoothUuid::ServiceClassUuid::PhonebookAccess:
        return QStringLiteral("Phonebook Access");
    case QBluetoothUuid::ServiceClassUuid::HeadsetHS:
        return QStringLiteral("Headset HS");
    case QBluetoothUuid::ServiceClassUuid::MessageAccessServer:
        return QStringLiteral("Message Access Server");
    case QBluetoothUuid::ServiceClassUuid::MessageNotificationServer:
        return QStringLiteral("Message Notification Server");
    case QBluetoothUuid::ServiceClassUuid::MessageAccessProfile:
        return QStringLiteral("Message Access");
    case QBluetoothUuid::ServiceClassUuid::GNSS:
        return QStringLiteral("Global Navigation Satellite System");
    case QBluetoothUuid::ServiceClassUuid::GNSSServer:
        return QStringLiteral("Global Navigation Satellite System Server");
    case QBluetoothUuid::ServiceClassUuid::Display3D:
        return QStringLiteral("3D Synchronization Display");
    case QBluetoothUuid::ServiceClassUuid::Glasses3D:
        return QStringLiteral("3D Synchronization Glasses");
    case QBluetoothUuid::ServiceClassUuid::Synchronization3D:
        return QStringLiteral("3D Synchronization");
    case QBluetoothUuid::ServiceClassUuid::MPSProfile:
        return QStringLiteral("Multi-Profile Specification Profile");
    case QBluetoothUuid::ServiceClassUuid::MPSService:
        return QStringLiteral("Multi-Profile Specification Service");
    case QBluetoothUuid::ServiceClassUuid::PnPInformation:
        return QStringLiteral("Device Identification");
    case QBluetoothUuid::ServiceClassUuid::GenericNetworking:
        return QStringLiteral("Generic Networking");
    case QBluetoothUuid::ServiceClassUuid::GenericFileTransfer:
        return QStringLiteral("Generic File Transfer");
    case QBluetoothUuid::ServiceClassUuid::GenericAudio:
        return QStringLiteral("Generic Audio");
    case QBluetoothUuid::ServiceClassUuid::GenericTelephony:
        return QStringLiteral("Generic Telephony");
    case QBluetoothUuid::ServiceClassUuid::VideoSource:
        return QStringLiteral("Video Source");
    case QBluetoothUuid::ServiceClassUuid::VideoSink:
        return QStringLiteral("Video Sink");
    case QBluetoothUuid::ServiceClassUuid::VideoDistribution:
        return QStringLiteral("Video Distribution");
    case QBluetoothUuid::ServiceClassUuid::HDP:
        return QStringLiteral("Health Device");
    case QBluetoothUuid::ServiceClassUuid::HDPSource:
        return QStringLiteral("Health Device Source");
    case QBluetoothUuid::ServiceClassUuid::HDPSink:
        return QStringLiteral("Health Device Sink");
    case QBluetoothUuid::ServiceClassUuid::GenericAccess:
        return QStringLiteral("Generic Access");
    case QBluetoothUuid::ServiceClassUuid::GenericAttribute:
        return QStringLiteral("Generic Attribute");
    case QBluetoothUuid::ServiceClassUuid::ImmediateAlert:
        return QStringLiteral("Immediate Alert");
    case QBluetoothUuid::ServiceClassUuid::LinkLoss:
        return QStringLiteral("Link Loss");
    case QBluetoothUuid::ServiceClassUuid::TxPower:
        return QStringLiteral("Tx Power");
    case QBluetoothUuid::ServiceClassUuid::CurrentTimeService:
        return QStringLiteral("Current Time Service");
    case QBluetoothUuid::ServiceClassUuid::ReferenceTimeUpdateService:
        return QStringLiteral("Reference Time Update Service");
    case QBluetoothUuid::ServiceClassUuid::NextDSTChangeService:
        return QStringLiteral("Next DST Change Service");
    case QBluetoothUuid::ServiceClassUuid::Glucose:
        return QStringLiteral("Glucose");
    case QBluetoothUuid::ServiceClassUuid::HealthThermometer:
        return QStringLiteral("Health Thermometer");
    case QBluetoothUuid::ServiceClassUuid::DeviceInformation:
        return QStringLiteral("Device Information");
    case QBluetoothUuid::ServiceClassUuid::HeartRate:
        return QStringLiteral("Heart Rate");
    case QBluetoothUuid::ServiceClassUuid::PhoneAlertStatusService:
        return QStringLiteral("Phone Alert Status Service");
    case QBluetoothUuid::ServiceClassUuid::BatteryService:
        return QStringLiteral("Battery Service");
    case QBluetoothUuid::ServiceClassUuid::BloodPressure:
        return QStringLiteral("Blood Pressure");
    case QBluetoothUuid::ServiceClassUuid::AlertNotificationService:
        return QStringLiteral("Alert Notification Service");
    case QBluetoothUuid::ServiceClassUuid::HumanInterfaceDevice:
        return QStringLiteral("Human Interface Device over GATT");
    case QBluetoothUuid::ServiceClassUuid::ScanParameters:
        return QStringLiteral("Scan Parameters");
    case QBluetoothUuid::ServiceClassUuid::RunningSpeedAndCadence:
        return QStringLiteral("Running Speed and Cadence");
    case QBluetoothUuid::ServiceClassUuid::CyclingSpeedAndCadence:
        return QStringLiteral("Cycling Speed and Cadence");
    case QBluetoothUuid::ServiceClassUuid::CyclingPower:
        return QStringLiteral("Cycling Power");
    case QBluetoothUuid::ServiceClassUuid::LocationAndNavigation:
        return QStringLiteral("Location and Navigation");
    case QBluetoothUuid::ServiceClassUuid::EnvironmentalSensing:
        return QStringLiteral("Environmental Sensing");
    case QBluetoothUuid::ServiceClassUuid::BodyComposition:
        return QStringLiteral("Body Composition");
    case QBluetoothUuid::ServiceClassUuid::UserData:
        return QStringLiteral("User Data");
    case QBluetoothUuid::ServiceClassUuid::WeightScale:
        return QStringLiteral("Weight Scale");
    case QBluetoothUuid::ServiceClassUuid::BondManagement:
        return QStringLiteral("Bond Management");
    case QBluetoothUuid::ServiceClassUuid::ContinuousGlucoseMonitoring:
        return QStringLiteral("Continuous Glucose Monitoring");
    }
    return QString();
}

/*!
    Returns the English name of the protocol \a uuid, such as \c{"Radio Frequency Communication"}, or an empty string if it is not known.

    \sa ProtocolUuid
*/
QString QBluetoothUuid::protocolToString(QBluetoothUuid::ProtocolUuid uuid) {
    switch (uuid) {
    case QBluetoothUuid::ProtocolUuid::Sdp:
        return QStringLiteral("Service Discovery Protocol");
    case QBluetoothUuid::ProtocolUuid::Udp:
        return QStringLiteral("User Datagram Protocol");
    case QBluetoothUuid::ProtocolUuid::Rfcomm:
        return QStringLiteral("Radio Frequency Communication");
    case QBluetoothUuid::ProtocolUuid::Tcp:
        return QStringLiteral("Transmission Control Protocol");
    case QBluetoothUuid::ProtocolUuid::TcsBin:
        return QStringLiteral("Telephony Control Specification - Binary");
    case QBluetoothUuid::ProtocolUuid::TcsAt:
        return QStringLiteral("Telephony Control Specification - AT");
    case QBluetoothUuid::ProtocolUuid::Att:
        return QStringLiteral("Attribute Protocol");
    case QBluetoothUuid::ProtocolUuid::Obex:
        return QStringLiteral("Object Exchange Protocol");
    case QBluetoothUuid::ProtocolUuid::Ip:
        return QStringLiteral("Internet Protocol");
    case QBluetoothUuid::ProtocolUuid::Ftp:
        return QStringLiteral("File Transfer Protocol");
    case QBluetoothUuid::ProtocolUuid::Http:
        return QStringLiteral("Hypertext Transfer Protocol");
    case QBluetoothUuid::ProtocolUuid::Wsp:
        return QStringLiteral("Wireless Short Packet Protocol");
    case QBluetoothUuid::ProtocolUuid::Bnep:
        return QStringLiteral("Bluetooth Network Encapsulation Protocol");
    case QBluetoothUuid::ProtocolUuid::Upnp:
        return QStringLiteral("Extended Service Discovery Profile");
    case QBluetoothUuid::ProtocolUuid::Hidp:
        return QStringLiteral("Human Interface Device Protocol");
    case QBluetoothUuid::ProtocolUuid::HardcopyControlChannel:
        return QStringLiteral("Hardcopy Control Channel");
    case QBluetoothUuid::ProtocolUuid::HardcopyDataChannel:
        return QStringLiteral("Hardcopy Data Channel");
    case QBluetoothUuid::ProtocolUuid::HardcopyNotification:
        return QStringLiteral("Hardcopy Notification");
    case QBluetoothUuid::ProtocolUuid::Avctp:
        return QStringLiteral("Audio/Video Control Transport Protocol");
    case QBluetoothUuid::ProtocolUuid::Avdtp:
        return QStringLiteral("Audio/Video Distribution Transport Protocol");
    case QBluetoothUuid::ProtocolUuid::Cmtp:
        return QStringLiteral("Common ISDN Access Protocol");
    case QBluetoothUuid::ProtocolUuid::UdiCPlain:
        return QStringLiteral("Unrestricted Digital Information Profile C-Plane");
    case QBluetoothUuid::ProtocolUuid::McapControlChannel:
        return QStringLiteral("Multi-Channel Adaptation Protocol - Control");
    case QBluetoothUuid::ProtocolUuid::McapDataChannel:
        return QStringLiteral("Multi-Channel Adaptation Protocol - Data");
    case QBluetoothUuid::ProtocolUuid::L2cap:
        return QStringLiteral("Logical Link Control and Adaptation Protocol");
    }
    return QString();
}

/*!
    Returns the English name of the characteristic \a uuid, such as \c{"Battery Level"}, or an empty string if it is not known.

    \sa CharacteristicType
*/
QString QBluetoothUuid::characteristicToString(QBluetoothUuid::CharacteristicType uuid) {
    switch (uuid) {
    case QBluetoothUuid::CharacteristicType::DeviceName:
        return QStringLiteral("Device Name");
    case QBluetoothUuid::CharacteristicType::Appearance:
        return QStringLiteral("Appearance");
    case QBluetoothUuid::CharacteristicType::PeripheralPrivacyFlag:
        return QStringLiteral("Peripheral Privacy Flag");
    case QBluetoothUuid::CharacteristicType::ReconnectionAddress:
        return QStringLiteral("Reconnection Address");
    case QBluetoothUuid::CharacteristicType::PeripheralPreferredConnectionParameters:
        return QStringLiteral("Peripheral Preferred Connection Parameters");
    case QBluetoothUuid::CharacteristicType::ServiceChanged:
        return QStringLiteral("Service Changed");
    case QBluetoothUuid::CharacteristicType::AlertLevel:
        return QStringLiteral("Alert Level");
    case QBluetoothUuid::CharacteristicType::TxPowerLevel:
        return QStringLiteral("Tx Power Level");
    case QBluetoothUuid::CharacteristicType::DateTime:
        return QStringLiteral("Date Time");
    case QBluetoothUuid::CharacteristicType::DayOfWeek:
        return QStringLiteral("Day of Week");
    case QBluetoothUuid::CharacteristicType::DayDateTime:
        return QStringLiteral("Day Date Time");
    case QBluetoothUuid::CharacteristicType::ExactTime256:
        return QStringLiteral("Exact Time 256");
    case QBluetoothUuid::CharacteristicType::DSTOffset:
        return QStringLiteral("DST Offset");
    case QBluetoothUuid::CharacteristicType::TimeZone:
        return QStringLiteral("Time Zone");
    case QBluetoothUuid::CharacteristicType::LocalTimeInformation:
        return QStringLiteral("Local Time Information");
    case QBluetoothUuid::CharacteristicType::TimeWithDST:
        return QStringLiteral("Time with DST");
    case QBluetoothUuid::CharacteristicType::TimeAccuracy:
        return QStringLiteral("Time Accuracy");
    case QBluetoothUuid::CharacteristicType::TimeSource:
        return QStringLiteral("Time Source");
    case QBluetoothUuid::CharacteristicType::ReferenceTimeInformation:
        return QStringLiteral("Reference Time Information");
    case QBluetoothUuid::CharacteristicType::TimeUpdateControlPoint:
        return QStringLiteral("Time Update Control Point");
    case QBluetoothUuid::CharacteristicType::TimeUpdateState:
        return QStringLiteral("Time Update State");
    case QBluetoothUuid::CharacteristicType::GlucoseMeasurement:
        return QStringLiteral("Glucose Measurement");
    case QBluetoothUuid::CharacteristicType::BatteryLevel:
        return QStringLiteral("Battery Level");
    case QBluetoothUuid::CharacteristicType::TemperatureMeasurement:
        return QStringLiteral("Temperature Measurement");
    case QBluetoothUuid::CharacteristicType::TemperatureType:
        return QStringLiteral("Temperature Type");
    case QBluetoothUuid::CharacteristicType::IntermediateTemperature:
        return QStringLiteral("Intermediate Temperature");
    case QBluetoothUuid::CharacteristicType::MeasurementInterval:
        return QStringLiteral("Measurement Interval");
    case QBluetoothUuid::CharacteristicType::BootKeyboardInputReport:
        return QStringLiteral("Boot Keyboard Input Report");
    case QBluetoothUuid::CharacteristicType::SystemID:
        return QStringLiteral("System ID");
    case QBluetoothUuid::CharacteristicType::ModelNumberString:
        return QStringLiteral("Model Number String");
    case QBluetoothUuid::CharacteristicType::SerialNumberString:
        return QStringLiteral("Serial Number String");
    case QBluetoothUuid::CharacteristicType::FirmwareRevisionString:
        return QStringLiteral("Firmware Revision String");
    case QBluetoothUuid::CharacteristicType::HardwareRevisionString:
        return QStringLiteral("Hardware Revision String");
    case QBluetoothUuid::CharacteristicType::SoftwareRevisionString:
        return QStringLiteral("Software Revision String");
    case QBluetoothUuid::CharacteristicType::ManufacturerNameString:
        return QStringLiteral("Manufacturer Name String");
    case QBluetoothUuid::CharacteristicType::IEEE1107320601RegulatoryCertificationDataList:
        return QStringLiteral("IEEE 11073-20601 Regulatory Certification Data List");
    case QBluetoothUuid::CharacteristicType::CurrentTime:
        return QStringLiteral("Current Time");
    case QBluetoothUuid::CharacteristicType::MagneticDeclination:
        return QStringLiteral("Magnetic Declination");
    case QBluetoothUuid::CharacteristicType::ScanRefresh:
        return QStringLiteral("Scan Refresh");
    case QBluetoothUuid::CharacteristicType::BootKeyboardOutputReport:
        return QStringLiteral("Boot Keyboard Output Report");
    case QBluetoothUuid::CharacteristicType::BootMouseInputReport:
        return QStringLiteral("Boot Mouse Input Report");
    case QBluetoothUuid::CharacteristicType::GlucoseMeasurementContext:
        return QStringLiteral("Glucose Measurement Context");
    case QBluetoothUuid::CharacteristicType::BloodPressureMeasurement:
        return QStringLiteral("Blood Pressure Measurement");
    case QBluetoothUuid::CharacteristicType::IntermediateCuffPressure:
        return QStringLiteral("Intermediate Cuff Pressure");
    case QBluetoothUuid::CharacteristicType::HeartRateMeasurement:
        return QStringLiteral("Heart Rate Measurement");
    case QBluetoothUuid::CharacteristicType::BodySensorLocation:
        return QStringLiteral("Body Sensor Location");
    case QBluetoothUuid::CharacteristicType::HeartRateControlPoint:
        return QStringLiteral("Heart Rate Control Point");
    case QBluetoothUuid::CharacteristicType::AlertStatus:
        return QStringLiteral("Alert Status");
    case QBluetoothUuid::CharacteristicType::RingerControlPoint:
        return QStringLiteral("Ringer Control Point");
    case QBluetoothUuid::CharacteristicType::RingerSetting:
        return QStringLiteral("Ringer Setting");
    case QBluetoothUuid::CharacteristicType::AlertCategoryIDBitMask:
        return QStringLiteral("Alert Category ID Bit Mask");
    case QBluetoothUuid::CharacteristicType::AlertCategoryID:
        return QStringLiteral("Alert Category ID");
    case QBluetoothUuid::CharacteristicType::AlertNotificationControlPoint:
        return QStringLiteral("Alert Notification Control Point");
    case QBluetoothUuid::CharacteristicType::UnreadAlertStatus:
        return QStringLiteral("Unread Alert Status");
    case QBluetoothUuid::CharacteristicType::NewAlert:
        return QStringLiteral("New Alert");
    case QBluetoothUuid::CharacteristicType::SupportedNewAlertCategory:
        return QStringLiteral("Supported New Alert Category");
    case QBluetoothUuid::CharacteristicType::SupportedUnreadAlertCategory:
        return QStringLiteral("Supported Unread Alert Category");
    case QBluetoothUuid::CharacteristicType::BloodPressureFeature:
        return QStringLiteral("Blood Pressure Feature");
    case QBluetoothUuid::CharacteristicType::HIDInformation:
        return QStringLiteral("HID Information");
    case QBluetoothUuid::CharacteristicType::ReportMap:
        return QStringLiteral("Report Map");
    case QBluetoothUuid::CharacteristicType::HIDControlPoint:
        return QStringLiteral("HID Control Point");
    case QBluetoothUuid::CharacteristicType::Report:
        return QStringLiteral("Report");
    case QBluetoothUuid::CharacteristicType::ProtocolMode:
        return QStringLiteral("Protocol Mode");
    case QBluetoothUuid::CharacteristicType::ScanIntervalWindow:
        return QStringLiteral("Scan Interval Window");
    case QBluetoothUuid::CharacteristicType::PnPID:
        return QStringLiteral("PnP ID");
    case QBluetoothUuid::CharacteristicType::GlucoseFeature:
        return QStringLiteral("Glucose Feature");
    case QBluetoothUuid::CharacteristicType::RecordAccessControlPoint:
        return QStringLiteral("Record Access Control Point");
    case QBluetoothUuid::CharacteristicType::RSCMeasurement:
        return QStringLiteral("RSC Measurement");
    case QBluetoothUuid::CharacteristicType::RSCFeature:
        return QStringLiteral("RSC Feature");
    case QBluetoothUuid::CharacteristicType::SCControlPoint:
        return QStringLiteral("SC Control Point");
    case QBluetoothUuid::CharacteristicType::CSCMeasurement:
        return QStringLiteral("CSC Measurement");
    case QBluetoothUuid::CharacteristicType::CSCFeature:
        return QStringLiteral("CSC Feature");
    case QBluetoothUuid::CharacteristicType::SensorLocation:
        return QStringLiteral("Sensor Location");
    case QBluetoothUuid::CharacteristicType::CyclingPowerMeasurement:
        return QStringLiteral("Cycling Power Measurement");
    case QBluetoothUuid::CharacteristicType::CyclingPowerVector:
        return QStringLiteral("Cycling Power Vector");
    case QBluetoothUuid::CharacteristicType::CyclingPowerFeature:
        return QStringLiteral("Cycling Power Feature");
    case QBluetoothUuid::CharacteristicType::CyclingPowerControlPoint:
        return QStringLiteral("Cycling Power Control Point");
    case QBluetoothUuid::CharacteristicType::LocationAndSpeed:
        return QStringLiteral("Location and Speed");
    case QBluetoothUuid::CharacteristicType::Navigation:
        return QStringLiteral("Navigation");
    case QBluetoothUuid::CharacteristicType::PositionQuality:
        return QStringLiteral("Position Quality");
    case QBluetoothUuid::CharacteristicType::LNFeature:
        return QStringLiteral("LN Feature");
    case QBluetoothUuid::CharacteristicType::LNControlPoint:
        return QStringLiteral("LN Control Point");
    case QBluetoothUuid::CharacteristicType::Elevation:
        return QStringLiteral("Elevation");
    case QBluetoothUuid::CharacteristicType::Pressure:
        return QStringLiteral("Pressure");
    case QBluetoothUuid::CharacteristicType::Temperature:
        return QStringLiteral("Temperature");
    case QBluetoothUuid::CharacteristicType::Humidity:
        return QStringLiteral("Humidity");
    case QBluetoothUuid::CharacteristicType::TrueWindSpeed:
        return QStringLiteral("True Wind Speed");
    case QBluetoothUuid::CharacteristicType::TrueWindDirection:
        return QStringLiteral("True Wind Direction");
    case QBluetoothUuid::CharacteristicType::ApparentWindSpeed:
        return QStringLiteral("Apparent Wind Speed");
    case QBluetoothUuid::CharacteristicType::ApparentWindDirection:
        return QStringLiteral("Apparent Wind Direction");
    case QBluetoothUuid::CharacteristicType::GustFactor:
        return QStringLiteral("Gust Factor");
    case QBluetoothUuid::CharacteristicType::PollenConcentration:
        return QStringLiteral("Pollen Concentration");
    case QBluetoothUuid::CharacteristicType::UVIndex:
        return QStringLiteral("UV Index");
    case QBluetoothUuid::CharacteristicType::Irradiance:
        return QStringLiteral("Irradiance");
    case QBluetoothUuid::CharacteristicType::Rainfall:
        return QStringLiteral("Rainfall");
    case QBluetoothUuid::CharacteristicType::WindChill:
        return QStringLiteral("Wind Chill");
    case QBluetoothUuid::CharacteristicType::HeatIndex:
        return QStringLiteral("Heat Index");
    case QBluetoothUuid::CharacteristicType::DewPoint:
        return QStringLiteral("Dew Point");
    case QBluetoothUuid::CharacteristicType::DescriptorValueChanged:
        return QStringLiteral("Descriptor Value Changed");
    case QBluetoothUuid::CharacteristicType::AerobicHeartRateLowerLimit:
        return QStringLiteral("Aerobic Heart Rate Lower Limit");
    case QBluetoothUuid::CharacteristicType::AerobicThreshold:
        return QStringLiteral("Aerobic Threshold");
    case QBluetoothUuid::CharacteristicType::Age:
        return QStringLiteral("Age");
    case QBluetoothUuid::CharacteristicType::AnaerobicHeartRateLowerLimit:
        return QStringLiteral("Anaerobic Heart Rate Lower Limit");
    case QBluetoothUuid::CharacteristicType::AnaerobicHeartRateUpperLimit:
        return QStringLiteral("Anaerobic Heart Rate Upper Limit");
    case QBluetoothUuid::CharacteristicType::AnaerobicThreshold:
        return QStringLiteral("Anaerobic Threshold");
    case QBluetoothUuid::CharacteristicType::AerobicHeartRateUpperLimit:
        return QStringLiteral("Aerobic Heart Rate Upper Limit");
    case QBluetoothUuid::CharacteristicType::DateOfBirth:
        return QStringLiteral("Date of Birth");
    case QBluetoothUuid::CharacteristicType::DateOfThresholdAssessment:
        return QStringLiteral("Date of Threshold Assessment");
    case QBluetoothUuid::CharacteristicType::EmailAddress:
        return QStringLiteral("Email Address");
    case QBluetoothUuid::CharacteristicType::FatBurnHeartRateLowerLimit:
        return QStringLiteral("Fat Burn Heart Rate Lower Limit");
    case QBluetoothUuid::CharacteristicType::FatBurnHeartRateUpperLimit:
        return QStringLiteral("Fat Burn Heart Rate Upper Limit");
    case QBluetoothUuid::CharacteristicType::FirstName:
        return QStringLiteral("First Name");
    case QBluetoothUuid::CharacteristicType::FiveZoneHeartRateLimits:
        return QStringLiteral("Five Zone Heart Rate Limits");
    case QBluetoothUuid::CharacteristicType::Gender:
        return QStringLiteral("Gender");
    case QBluetoothUuid::CharacteristicType::HeartRateMax:
        return QStringLiteral("Heart Rate Max");
    case QBluetoothUuid::CharacteristicType::Height:
        return QStringLiteral("Height");
    case QBluetoothUuid::CharacteristicType::HipCircumference:
        return QStringLiteral("Hip Circumference");
    case QBluetoothUuid::CharacteristicType::LastName:
        return QStringLiteral("Last Name");
    case QBluetoothUuid::CharacteristicType::MaximumRecommendedHeartRate:
        return QStringLiteral("Maximum Recommended Heart Rate");
    case QBluetoothUuid::CharacteristicType::RestingHeartRate:
        return QStringLiteral("Resting Heart Rate");
    case QBluetoothUuid::CharacteristicType::SportTypeForAerobicAnaerobicThresholds:
        return QStringLiteral("Sport Type for Aerobic and Anaerobic Thresholds");
    case QBluetoothUuid::CharacteristicType::ThreeZoneHeartRateLimits:
        return QStringLiteral("Three Zone Heart Rate Limits");
    case QBluetoothUuid::CharacteristicType::TwoZoneHeartRateLimits:
        return QStringLiteral("Two Zone Heart Rate Limits");
    case QBluetoothUuid::CharacteristicType::VO2Max:
        return QStringLiteral("VO2 Max");
    case QBluetoothUuid::CharacteristicType::WaistCircumference:
        return QStringLiteral("Waist Circumference");
    case QBluetoothUuid::CharacteristicType::Weight:
        return QStringLiteral("Weight");
    case QBluetoothUuid::CharacteristicType::DatabaseChangeIncrement:
        return QStringLiteral("Database Change Increment");
    case QBluetoothUuid::CharacteristicType::UserIndex:
        return QStringLiteral("User Index");
    case QBluetoothUuid::CharacteristicType::BodyCompositionFeature:
        return QStringLiteral("Body Composition Feature");
    case QBluetoothUuid::CharacteristicType::BodyCompositionMeasurement:
        return QStringLiteral("Body Composition Measurement");
    case QBluetoothUuid::CharacteristicType::WeightMeasurement:
        return QStringLiteral("Weight Measurement");
    case QBluetoothUuid::CharacteristicType::WeightScaleFeature:
        return QStringLiteral("Weight Scale Feature");
    case QBluetoothUuid::CharacteristicType::UserControlPoint:
        return QStringLiteral("User Control Point");
    case QBluetoothUuid::CharacteristicType::MagneticFluxDensity2D:
        return QStringLiteral("Magnetic Flux Density 2D");
    case QBluetoothUuid::CharacteristicType::MagneticFluxDensity3D:
        return QStringLiteral("Magnetic Flux Density 3D");
    case QBluetoothUuid::CharacteristicType::Language:
        return QStringLiteral("Language");
    case QBluetoothUuid::CharacteristicType::BarometricPressureTrend:
        return QStringLiteral("Barometric Pressure Trend");
    case QBluetoothUuid::CharacteristicType::UnknownCharacteristic:
        break;
    }
    return QString();
}

/*!
    Returns the English name of the descriptor \a uuid, such as \c{"Client Characteristic Configuration"}, or an empty string if it is not known.

    \sa DescriptorType
*/
QString QBluetoothUuid::descriptorToString(QBluetoothUuid::DescriptorType uuid) {
    switch (uuid) {
    case QBluetoothUuid::DescriptorType::CharacteristicExtendedProperties:
        return QStringLiteral("Characteristic Extended Properties");
    case QBluetoothUuid::DescriptorType::CharacteristicUserDescription:
        return QStringLiteral("Characteristic User Description");
    case QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration:
        return QStringLiteral("Client Characteristic Configuration");
    case QBluetoothUuid::DescriptorType::ServerCharacteristicConfiguration:
        return QStringLiteral("Server Characteristic Configuration");
    case QBluetoothUuid::DescriptorType::CharacteristicPresentationFormat:
        return QStringLiteral("Characteristic Presentation Format");
    case QBluetoothUuid::DescriptorType::CharacteristicAggregateFormat:
        return QStringLiteral("Characteristic Aggregate Format");
    case QBluetoothUuid::DescriptorType::ValidRange:
        return QStringLiteral("Valid Range");
    case QBluetoothUuid::DescriptorType::ExternalReportReference:
        return QStringLiteral("External Report Reference");
    case QBluetoothUuid::DescriptorType::ReportReference:
        return QStringLiteral("Report Reference");
    case QBluetoothUuid::DescriptorType::EnvironmentalSensingConfiguration:
        return QStringLiteral("Environmental Sensing Configuration");
    case QBluetoothUuid::DescriptorType::EnvironmentalSensingMeasurement:
        return QStringLiteral("Environmental Sensing Measurement");
    case QBluetoothUuid::DescriptorType::EnvironmentalSensingTriggerSetting:
        return QStringLiteral("Environmental Sensing Trigger Setting");
    case QBluetoothUuid::DescriptorType::UnknownDescriptorType:
        break;
    }
    return QString();
}

/*
    Writes the UUID to the debug stream, in braces.
*/
QDebug operator<<(QDebug debug, const QBluetoothUuid &uuid) {
    QDebugStateSaver saver(debug);
    debug.noquote().nospace() << uuid.toString();
    return debug;
}
