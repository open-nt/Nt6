// MIT License - see LICENSE
#include <QtBluetooth/qbluetoothdeviceinfo.h>

/*!
    \class QBluetoothDeviceInfo
    \inmodule NtBluetooth
    \brief The QBluetoothDeviceInfo class describes a Bluetooth device: its address, name, class and what it
    advertises.
    \since Nt 6.5

    QBluetoothDeviceDiscoveryAgent reports each device that it finds as a QBluetoothDeviceInfo, and
    QLowEnergyController connects to one. A classic device tells its class of device, which gives
    majorDeviceClass(), minorDeviceClass() and serviceClasses(); a Bluetooth Low Energy device advertises service
    UUIDs, manufacturer data and service data, and the signal strength of its advertisement is rssi().

    \code
    const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("00:11:22:AA:BB:CC")), QStringLiteral("Phone"),
                                    0x5a020c);
    if (info.majorDeviceClass() == QBluetoothDeviceInfo::PhoneDevice
        && info.minorDeviceClass() == QBluetoothDeviceInfo::SmartPhone)
        qDebug() << "a smart phone";
    \endcode

    \differences
    None known.
    \enddifferences

    \sa QBluetoothDeviceDiscoveryAgent, QBluetoothAddress, QLowEnergyController
*/

/*!
    \enum QBluetoothDeviceInfo::MajorDeviceClass

    The major class of a classic device, from bits 8 to 12 of its class of device.

    \value MiscellaneousDevice A device of no major class.
    \value ComputerDevice A computer, such as a desktop, a laptop or a handheld; see MinorComputerClass.
    \value PhoneDevice A telephone, such as a mobile phone; see MinorPhoneClass.
    \value NetworkDevice A network access point; see MinorNetworkClass.
    \value AudioVideoDevice An audio or video device, such as a headset or a loudspeaker; see MinorAudioVideoClass.
    \value PeripheralDevice A peripheral, such as a keyboard or a mouse; see MinorPeripheralClass.
    \value ImagingDevice An imaging device, such as a printer or a camera; see MinorImagingClass.
    \value WearableDevice A wearable device, such as a watch; see MinorWearableClass.
    \value ToyDevice A toy; see MinorToyClass.
    \value HealthDevice A health device, such as a thermometer; see MinorHealthClass.
    \value UncategorizedDevice A device that does not say what it is.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorMiscellaneousClass

    The minor class of a device of the major class MiscellaneousDevice.

    \value UncategorizedMiscellaneous A miscellaneous device.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorComputerClass

    The minor class of a device of the major class ComputerDevice.

    \value UncategorizedComputer A computer that does not say what kind it is.
    \value DesktopComputer A desktop computer.
    \value ServerComputer A server.
    \value LaptopComputer A laptop.
    \value HandheldClamShellComputer A handheld computer that folds, such as a PDA in a clam shell.
    \value HandheldComputer A handheld computer, such as a PDA.
    \value WearableComputer A computer the size of a watch.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorPhoneClass

    The minor class of a device of the major class PhoneDevice.

    \value UncategorizedPhone A phone that does not say what kind it is.
    \value CellularPhone A mobile phone.
    \value CordlessPhone A cordless phone.
    \value SmartPhone A smart phone.
    \value WiredModemOrVoiceGatewayPhone A wired modem or a voice gateway.
    \value CommonIsdnAccessPhone A device for common ISDN access.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorNetworkClass

    The minor class of a device of the major class NetworkDevice: how much of its capacity is in use.

    \value NetworkFullService The network is fully available.
    \value NetworkLoadFactorOne 1 to 17% of the network is in use.
    \value NetworkLoadFactorTwo 17 to 33% of the network is in use.
    \value NetworkLoadFactorThree 33 to 50% of the network is in use.
    \value NetworkLoadFactorFour 50 to 67% of the network is in use.
    \value NetworkLoadFactorFive 67 to 83% of the network is in use.
    \value NetworkLoadFactorSix 83 to 99% of the network is in use.
    \value NetworkNoService The network has no service left.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorAudioVideoClass

    The minor class of a device of the major class AudioVideoDevice.

    \value UncategorizedAudioVideoDevice An audio or video device that does not say what kind it is.
    \value WearableHeadsetDevice A headset.
    \value HandsFreeDevice A hands-free device.
    \value Microphone A microphone.
    \value Loudspeaker A loudspeaker.
    \value Headphones Headphones.
    \value PortableAudioDevice A portable audio player.
    \value CarAudio A car audio system.
    \value SetTopBox A set-top box.
    \value HiFiAudioDevice A hi-fi audio system.
    \value Vcr A video cassette recorder.
    \value VideoCamera A video camera.
    \value Camcorder A camcorder.
    \value VideoMonitor A video monitor.
    \value VideoDisplayAndLoudspeaker A video display with a loudspeaker.
    \value VideoConferencing A video conferencing device.
    \value GamingDevice A gaming device or toy.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorPeripheralClass

    The minor class of a device of the major class PeripheralDevice. The upper two bits tell whether it is a keyboard,
    a pointing device or both, the lower four what else it is, so values can be combined.

    \value UncategorizedPeripheral A peripheral that does not say what kind it is.
    \value KeyboardPeripheral A keyboard.
    \value PointingDevicePeripheral A pointing device, such as a mouse.
    \value KeyboardWithPointingDevicePeripheral A keyboard with a pointing device.
    \value JoystickPeripheral A joystick.
    \value GamepadPeripheral A gamepad.
    \value RemoteControlPeripheral A remote control.
    \value SensingDevicePeripheral A sensing device.
    \value DigitizerTabletPeripheral A digitizer tablet.
    \value CardReaderPeripheral A card reader.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorImagingClass

    The minor class of a device of the major class ImagingDevice. The values are bits that can be combined.

    \value UncategorizedImagingDevice An imaging device that does not say what kind it is.
    \value ImageDisplay A display.
    \value ImageCamera A camera.
    \value ImageScanner A scanner.
    \value ImagePrinter A printer.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorWearableClass

    The minor class of a device of the major class WearableDevice.

    \value UncategorizedWearableDevice A wearable device that does not say what kind it is.
    \value WearableWristWatch A wrist watch.
    \value WearablePager A pager.
    \value WearableJacket A jacket.
    \value WearableHelmet A helmet.
    \value WearableGlasses Glasses.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorToyClass

    The minor class of a device of the major class ToyDevice.

    \value UncategorizedToy A toy that does not say what kind it is.
    \value ToyRobot A robot.
    \value ToyVehicle A vehicle.
    \value ToyDoll A doll or an action figure.
    \value ToyController A controller.
    \value ToyGame A game.
*/

/*!
    \enum QBluetoothDeviceInfo::MinorHealthClass

    The minor class of a device of the major class HealthDevice.

    \value UncategorizedHealthDevice A health device that does not say what kind it is.
    \value HealthBloodPressureMonitor A blood pressure monitor.
    \value HealthThermometer A thermometer.
    \value HealthWeightScale A weighing scale.
    \value HealthGlucoseMeter A glucose meter.
    \value HealthPulseOximeter A pulse oximeter.
    \value HealthDataDisplay A display of health data.
    \value HealthStepCounter A step counter.
*/

/*!
    \enum QBluetoothDeviceInfo::ServiceClass

    The major service classes of a classic device, from bits 16 to 23 of its class of device.

    \value NoService The device offers none of these services.
    \value PositioningService Positioning, such as location.
    \value NetworkingService Networking, such as a LAN or an ad hoc network.
    \value RenderingService Rendering, such as printing or a loudspeaker.
    \value CapturingService Capturing, such as a scanner or a microphone.
    \value ObjectTransferService Object transfer, such as receiving files or business cards.
    \value AudioService Audio, such as a loudspeaker, a microphone or a headset.
    \value TelephonyService Telephony, such as a phone or a modem.
    \value InformationService Information, such as a web server.
    \value AllServices All of the services.
*/

/*!
    \typedef QBluetoothDeviceInfo::ServiceClasses

    A QFlags of ServiceClass values.
*/

/*!
    \enum QBluetoothDeviceInfo::Field

    The parts of a device's information that QBluetoothDeviceDiscoveryAgent::deviceUpdated() reports as changed.

    \value None Nothing changed.
    \value RSSI The signal strength, rssi().
    \value ManufacturerData The manufacturer data, manufacturerData().
    \value ServiceData The service data, serviceData().
    \value All Everything that can change.
*/

/*!
    \typedef QBluetoothDeviceInfo::Fields

    A QFlags of Field values.
*/

/*!
    \enum QBluetoothDeviceInfo::CoreConfiguration

    The kinds of Bluetooth that a device speaks.

    \value UnknownCoreConfiguration Not known.
    \value LowEnergyCoreConfiguration Bluetooth Low Energy.
    \value BaseRateCoreConfiguration Classic Bluetooth, Basic Rate or Enhanced Data Rate.
    \value BaseRateAndLowEnergyCoreConfiguration Both classic Bluetooth and Bluetooth Low Energy.
*/

/*!
    \typedef QBluetoothDeviceInfo::CoreConfigurations

    A QFlags of CoreConfiguration values.
*/

/*!
    \fn QBluetoothDeviceInfo::QBluetoothDeviceInfo()

    Constructs an invalid device info.

    \sa isValid()
*/

/*!
    Constructs the info of the device at the address \a address, called \a name, whose class of device is
    \a classOfDevice: bits 2 to 7 hold the minor class, bits 8 to 12 the major class and bits 16 to 23 the service
    classes, as Bluetooth assigns them. The info is valid.

    \sa majorDeviceClass(), minorDeviceClass(), serviceClasses()
*/
QBluetoothDeviceInfo::QBluetoothDeviceInfo(const QBluetoothAddress &address, const QString &name, quint32 classOfDevice)
    : m_address(address), m_name(name), m_valid(true) {
    setClassOfDevice(classOfDevice);
}

/*!
    Constructs the info of the device that the platform names by \a uuid instead of an address, called \a name,
    whose class of device is \a classOfDevice, read as the other constructor reads it. The info is valid; its
    address() is null.

    Linux tells the addresses of devices, so Nt makes no such infos itself.

    \sa deviceUuid()
*/
QBluetoothDeviceInfo::QBluetoothDeviceInfo(const QBluetoothUuid &uuid, const QString &name, quint32 classOfDevice)
    : m_uuid(uuid), m_name(name), m_valid(true) {
    setClassOfDevice(classOfDevice);
}

// Splits the 24-bit class of device into the minor class (bits 2 to 7), the major class (bits 8 to 12) and the
// major service classes (bits 16 to 23; bit 13, limited discoverable mode, and the reserved bits 14 and 15 are not
// service classes).
void QBluetoothDeviceInfo::setClassOfDevice(quint32 classOfDevice) {
    m_minorClass = static_cast<quint8>((classOfDevice >> 2) & 0x3f);
    m_majorClass = static_cast<MajorDeviceClass>((classOfDevice >> 8) & 0x1f);
    m_serviceClasses = ServiceClasses::fromInt(static_cast<int>((classOfDevice >> 16) & 0xff));
}

/*!
    \fn bool QBluetoothDeviceInfo::isValid() const

    Returns \c true if the info describes a device, as the info of every device found does; otherwise, for a
    default-constructed info, returns \c false.
*/

/*!
    \fn bool QBluetoothDeviceInfo::isCached() const

    Returns \c true if the info comes from what the system remembered of a device, and not from the device itself in
    the last discovery; otherwise returns \c false.

    \sa setCached()
*/

/*!
    \fn void QBluetoothDeviceInfo::setCached(bool cached)

    Sets whether the info comes from what the system remembered rather than from the device to \a cached.

    \sa isCached()
*/

/*!
    \fn QBluetoothAddress QBluetoothDeviceInfo::address() const

    Returns the address of the device, or a null address if the platform hides it.

    \sa deviceUuid()
*/

/*!
    \fn QString QBluetoothDeviceInfo::name() const

    Returns the name of the device, which may be empty.

    \sa setName()
*/

/*!
    \fn void QBluetoothDeviceInfo::setName(const QString &name)

    Sets the name of the device to \a name.

    \sa name()
*/

/*!
    \fn QBluetoothUuid QBluetoothDeviceInfo::deviceUuid() const

    Returns the UUID that names the device on platforms that hide addresses, or a null UUID.

    \sa setDeviceUuid(), address()
*/

/*!
    \fn void QBluetoothDeviceInfo::setDeviceUuid(const QBluetoothUuid &uuid)

    Sets the UUID that names the device to \a uuid.

    \sa deviceUuid()
*/

/*!
    \fn QBluetoothDeviceInfo::ServiceClasses QBluetoothDeviceInfo::serviceClasses() const

    Returns the major service classes of the device, from its class of device.
*/

/*!
    \fn QBluetoothDeviceInfo::MajorDeviceClass QBluetoothDeviceInfo::majorDeviceClass() const

    Returns the major class of the device, from its class of device.

    \sa minorDeviceClass()
*/

/*!
    \fn quint8 QBluetoothDeviceInfo::minorDeviceClass() const

    Returns the minor class of the device, from its class of device. Which enum it is a value of depends on
    majorDeviceClass(): MinorPhoneClass for a PhoneDevice, MinorComputerClass for a ComputerDevice, and so on.
*/

/*!
    \fn qint16 QBluetoothDeviceInfo::rssi() const

    Returns the signal strength of the device in dBm, as last received, or 0 if it is not known.

    \sa setRssi()
*/

/*!
    \fn void QBluetoothDeviceInfo::setRssi(qint16 signal)

    Sets the signal strength of the device to \a signal dBm.

    \sa rssi()
*/

/*!
    \fn void QBluetoothDeviceInfo::setServiceUuids(const QList<QBluetoothUuid> &uuids)

    Sets the UUIDs of the services that the device offers or advertises to \a uuids.

    \sa serviceUuids()
*/

/*!
    \fn QList<QBluetoothUuid> QBluetoothDeviceInfo::serviceUuids() const

    Returns the UUIDs of the services that the device offers or advertises, as far as they are known.

    \sa setServiceUuids()
*/

/*!
    Returns the manufacturer IDs that the device advertised data for, each once.

    \sa manufacturerData()
*/
QList<quint16> QBluetoothDeviceInfo::manufacturerIds() const { return m_manufacturerData.uniqueKeys(); }

/*!
    Returns the data that the device advertised for the manufacturer \a manufacturerId, or an empty QByteArray if
    there is none. If there are several, one of them is returned; the overload without arguments has all.

    \sa manufacturerIds(), setManufacturerData()
*/
QByteArray QBluetoothDeviceInfo::manufacturerData(quint16 manufacturerId) const {
    return m_manufacturerData.value(manufacturerId);
}

/*!
    Adds \a data to the data of the manufacturer \a manufacturerId. Returns \c true if it was added, or \c false if
    the manufacturer already has exactly this data.

    \sa manufacturerData()
*/
bool QBluetoothDeviceInfo::setManufacturerData(quint16 manufacturerId, const QByteArray &data) {
    if (m_manufacturerData.values(manufacturerId).contains(data))
        return false;
    m_manufacturerData.insert(manufacturerId, data);
    return true;
}

/*!
    \fn QMultiHash<quint16, QByteArray> QBluetoothDeviceInfo::manufacturerData() const

    \overload

    Returns all the manufacturer data that the device advertised, by manufacturer ID.
*/

/*!
    Returns the UUIDs of the services that the device advertised data for, each once.

    \sa serviceData()
*/
QList<QBluetoothUuid> QBluetoothDeviceInfo::serviceIds() const { return m_serviceData.uniqueKeys(); }

/*!
    Returns the data that the device advertised for the service \a serviceId, or an empty QByteArray if there is
    none. If there are several, one of them is returned; the overload without arguments has all.

    \sa serviceIds(), setServiceData()
*/
QByteArray QBluetoothDeviceInfo::serviceData(const QBluetoothUuid &serviceId) const {
    return m_serviceData.value(serviceId);
}

/*!
    Adds \a data to the data of the service \a serviceId. Returns \c true if it was added, or \c false if the service
    already has exactly this data.

    \sa serviceData()
*/
bool QBluetoothDeviceInfo::setServiceData(const QBluetoothUuid &serviceId, const QByteArray &data) {
    if (m_serviceData.values(serviceId).contains(data))
        return false;
    m_serviceData.insert(serviceId, data);
    return true;
}

/*!
    \fn QMultiHash<QBluetoothUuid, QByteArray> QBluetoothDeviceInfo::serviceData() const

    \overload

    Returns all the service data that the device advertised, by service UUID.
*/

/*!
    \fn void QBluetoothDeviceInfo::setCoreConfigurations(QBluetoothDeviceInfo::CoreConfigurations coreConfigs)

    Sets the kinds of Bluetooth that the device speaks to \a coreConfigs.

    \sa coreConfigurations()
*/

/*!
    \fn QBluetoothDeviceInfo::CoreConfigurations QBluetoothDeviceInfo::coreConfigurations() const

    Returns the kinds of Bluetooth that the device speaks, as far as they are known.

    \sa setCoreConfigurations()
*/

bool operator==(const QBluetoothDeviceInfo &a, const QBluetoothDeviceInfo &b) {
    return a.m_valid == b.m_valid && a.m_cached == b.m_cached && a.m_address == b.m_address && a.m_uuid == b.m_uuid &&
           a.m_name == b.m_name && a.m_majorClass == b.m_majorClass && a.m_minorClass == b.m_minorClass &&
           a.m_serviceClasses == b.m_serviceClasses && a.m_rssi == b.m_rssi && a.m_serviceUuids == b.m_serviceUuids &&
           a.m_manufacturerData == b.m_manufacturerData && a.m_serviceData == b.m_serviceData &&
           a.m_coreConfigurations == b.m_coreConfigurations;
}
