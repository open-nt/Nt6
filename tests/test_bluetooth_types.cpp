// MIT License - see LICENSE
//
// The value classes of Nt Bluetooth: addresses, UUIDs, device and service infos, and the data that describes what a
// Bluetooth Low Energy peripheral advertises and serves. None of it needs a Bluetooth radio or the BlueZ daemon.
#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qbluetoothdeviceinfo.h>
#include <QtBluetooth/qbluetoothhostinfo.h>
#include <QtBluetooth/qbluetoothserviceinfo.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycharacteristicdata.h>
#include <QtBluetooth/qlowenergyconnectionparameters.h>
#include <QtBluetooth/qlowenergydescriptordata.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qdebug.h>
#include <QtCore/qhash.h>
#include <QtCore/qset.h>

#include <algorithm>
#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static void testAddress() {
    const QBluetoothAddress null;
    CHECK(null.isNull());
    CHECK(null.toUInt64() == 0);
    CHECK(null.toString() == QStringLiteral("00:00:00:00:00:00"));

    const QBluetoothAddress parsed(QStringLiteral("00:11:22:aa:BB:cc"));
    CHECK(!parsed.isNull());
    CHECK(parsed.toUInt64() == 0x001122aabbccULL);
    CHECK(parsed.toString() == QStringLiteral("00:11:22:AA:BB:CC"));
    CHECK(parsed == QBluetoothAddress(Q_UINT64_C(0x001122AABBCC)));

    // Bits above the 48 of an address are dropped.
    CHECK(QBluetoothAddress(Q_UINT64_C(0xffff001122aabbcc)) == parsed);
    CHECK(QBluetoothAddress(Q_UINT64_C(0xfedcba987654)).toString() == QStringLiteral("FE:DC:BA:98:76:54"));

    // Only the colon form is an address.
    CHECK(QBluetoothAddress(QStringLiteral("00-11-22-AA-BB-CC")).isNull());
    CHECK(QBluetoothAddress(QStringLiteral("001122AABBCC")).isNull());
    CHECK(QBluetoothAddress(QStringLiteral("00:11:22:AA:BB")).isNull());
    CHECK(QBluetoothAddress(QStringLiteral("00:11:22:AA:BB:CC:DD")).isNull());
    CHECK(QBluetoothAddress(QStringLiteral("00:11:22:AA:BB:CG")).isNull());
    CHECK(QBluetoothAddress(QStringLiteral("0:011:22:AA:BB:CC")).isNull());
    CHECK(QBluetoothAddress(QString()).isNull());

    QBluetoothAddress cleared = parsed;
    cleared.clear();
    CHECK(cleared.isNull());
    CHECK(cleared != parsed);

    // Ordering and hashing.
    const QBluetoothAddress a(Q_UINT64_C(0x000000000001));
    const QBluetoothAddress b(Q_UINT64_C(0x010000000000));
    CHECK(a < b);
    CHECK(!(b < a));
    CHECK(!(a < a));
    CHECK(qHash(a) == qHash(QBluetoothAddress(QStringLiteral("00:00:00:00:00:01"))));
    QSet<QBluetoothAddress> set;
    set.insert(a);
    set.insert(b);
    set.insert(QBluetoothAddress(QStringLiteral("01:00:00:00:00:00")));
    CHECK(set.size() == 2);
    CHECK(set.contains(b));

    QString text;
    QDebug(&text) << parsed;
    CHECK(text.contains(QStringLiteral("00:11:22:AA:BB:CC")));
}

static void testUuid() {
    const QBluetoothUuid null;
    CHECK(null.isNull());
    CHECK(null.minimumSize() == 0);
    bool ok = true;
    CHECK(null.toUInt16(&ok) == 0);
    CHECK(!ok);
    ok = true;
    CHECK(null.toUInt32(&ok) == 0);
    CHECK(!ok);

    // A 16-bit number on the Bluetooth Base UUID.
    const QBluetoothUuid heartRate(QBluetoothUuid::ServiceClassUuid::HeartRate);
    CHECK(heartRate == QBluetoothUuid(quint16(0x180d)));
    CHECK(heartRate == QBluetoothUuid(QStringLiteral("0000180d-0000-1000-8000-00805f9b34fb")));
    CHECK(heartRate == QBluetoothUuid(QStringLiteral("{0000180D-0000-1000-8000-00805F9B34FB}")));
    CHECK(heartRate.toString(QUuid::WithoutBraces) == QStringLiteral("0000180d-0000-1000-8000-00805f9b34fb"));
    CHECK(heartRate.minimumSize() == 2);
    ok = false;
    CHECK(heartRate.toUInt16(&ok) == 0x180d);
    CHECK(ok);
    ok = false;
    CHECK(heartRate.toUInt32(&ok) == 0x180d);
    CHECK(ok);
    CHECK(heartRate.toUInt16() == 0x180d);

    // A 32-bit number.
    const QBluetoothUuid wide(quint32(0x12345678));
    CHECK(wide == QBluetoothUuid(QStringLiteral("12345678-0000-1000-8000-00805F9B34FB")));
    CHECK(wide.minimumSize() == 4);
    ok = true;
    CHECK(wide.toUInt16(&ok) == 0);
    CHECK(!ok);
    ok = false;
    CHECK(wide.toUInt32(&ok) == 0x12345678u);
    CHECK(ok);
    // A 32-bit number that fits 16 bits is the same UUID as the 16-bit one.
    CHECK(QBluetoothUuid(quint32(0x2a19)) == QBluetoothUuid(QBluetoothUuid::CharacteristicType::BatteryLevel));
    CHECK(QBluetoothUuid(quint32(0x2a19)).minimumSize() == 2);

    // A UUID that is not on the base.
    const QBluetoothUuid custom(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e"));
    CHECK(!custom.isNull());
    CHECK(custom.minimumSize() == 16);
    ok = true;
    CHECK(custom.toUInt16(&ok) == 0);
    CHECK(!ok);
    ok = true;
    CHECK(custom.toUInt32(&ok) == 0);
    CHECK(!ok);
    // Near the base but one byte off.
    const QBluetoothUuid offBase(QStringLiteral("0000180d-0000-1000-8000-00805f9b34fc"));
    CHECK(offBase.minimumSize() == 16);
    CHECK(QBluetoothUuid(QStringLiteral("not a uuid")).isNull());

    // 128 bits, big-endian.
    const QUuid::Id128Bytes bytes = custom.toUInt128();
    CHECK(bytes.data[0] == 0x6e);
    CHECK(bytes.data[3] == 0x01);
    CHECK(bytes.data[15] == 0x9e);
    CHECK(QBluetoothUuid(bytes) == custom);
    QUuid::Id128Bytes reversed = {};
    for (int i = 0; i < 16; ++i)
        reversed.data[i] = bytes.data[15 - i];
    CHECK(QBluetoothUuid(reversed, QSysInfo::LittleEndian) == custom);
    const QUuid::Id128Bytes baseBytes = heartRate.toUInt128();
    CHECK(baseBytes.data[2] == 0x18 && baseBytes.data[3] == 0x0d && baseBytes.data[6] == 0x10 &&
          baseBytes.data[8] == 0x80 && baseBytes.data[15] == 0xfb);

    // From and to QUuid.
    const QUuid plain(custom);
    CHECK(QBluetoothUuid(plain) == custom);

    // The other enums.
    CHECK(QBluetoothUuid(QBluetoothUuid::ProtocolUuid::L2cap).toUInt16() == 0x0100);
    CHECK(QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration).toUInt16() == 0x2902);
    CHECK(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort).toUInt16() == 0x1101);

    // Names.
    CHECK(QBluetoothUuid::serviceClassToString(QBluetoothUuid::ServiceClassUuid::SerialPort) ==
          QStringLiteral("Serial Port Profile"));
    CHECK(QBluetoothUuid::serviceClassToString(QBluetoothUuid::ServiceClassUuid::HeartRate) ==
          QStringLiteral("Heart Rate"));
    CHECK(QBluetoothUuid::serviceClassToString(static_cast<QBluetoothUuid::ServiceClassUuid>(0x1234)).isEmpty());
    CHECK(QBluetoothUuid::protocolToString(QBluetoothUuid::ProtocolUuid::Rfcomm) ==
          QStringLiteral("Radio Frequency Communication"));
    CHECK(QBluetoothUuid::protocolToString(QBluetoothUuid::ProtocolUuid::L2cap) ==
          QStringLiteral("Logical Link Control and Adaptation Protocol"));
    CHECK(QBluetoothUuid::characteristicToString(QBluetoothUuid::CharacteristicType::BatteryLevel) ==
          QStringLiteral("Battery Level"));
    CHECK(QBluetoothUuid::characteristicToString(QBluetoothUuid::CharacteristicType::UnknownCharacteristic).isEmpty());
    CHECK(QBluetoothUuid::descriptorToString(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration) ==
          QStringLiteral("Client Characteristic Configuration"));
    CHECK(QBluetoothUuid::descriptorToString(QBluetoothUuid::DescriptorType::UnknownDescriptorType).isEmpty());

    // Hashing, as a key of the service data of a device.
    QHash<QBluetoothUuid, int> hash;
    hash.insert(heartRate, 1);
    hash.insert(QBluetoothUuid(quint16(0x180d)), 2);
    CHECK(hash.size() == 1);
    CHECK(hash.value(heartRate) == 2);

    QString text;
    QDebug(&text) << heartRate;
    CHECK(text.contains(QStringLiteral("0000180d-0000-1000-8000-00805f9b34fb")));

    // As a QVariant.
    const QVariant variant = QVariant::fromValue(heartRate);
    CHECK(variant.value<QBluetoothUuid>() == heartRate);
}

static void testDeviceInfo() {
    const QBluetoothDeviceInfo invalid;
    CHECK(!invalid.isValid());
    CHECK(!invalid.isCached());
    CHECK(invalid.address().isNull());
    CHECK(invalid.majorDeviceClass() == QBluetoothDeviceInfo::MiscellaneousDevice);
    CHECK(invalid.serviceClasses() == QBluetoothDeviceInfo::NoService);
    CHECK(invalid.coreConfigurations() == QBluetoothDeviceInfo::UnknownCoreConfiguration);

    // 0x5a020c: services 0x5a (networking, capturing, object transfer, telephony), major 2 (phone), minor 3 (smart
    // phone).
    const QBluetoothAddress address(QStringLiteral("00:11:22:AA:BB:CC"));
    const QBluetoothDeviceInfo phone(address, QStringLiteral("Phone"), 0x5a020c);
    CHECK(phone.isValid());
    CHECK(phone.address() == address);
    CHECK(phone.name() == QStringLiteral("Phone"));
    CHECK(phone.deviceUuid().isNull());
    CHECK(phone.majorDeviceClass() == QBluetoothDeviceInfo::PhoneDevice);
    CHECK(phone.minorDeviceClass() == QBluetoothDeviceInfo::SmartPhone);
    const QBluetoothDeviceInfo::ServiceClasses expected =
        QBluetoothDeviceInfo::NetworkingService | QBluetoothDeviceInfo::CapturingService |
        QBluetoothDeviceInfo::ObjectTransferService | QBluetoothDeviceInfo::TelephonyService;
    CHECK(phone.serviceClasses() == expected);
    CHECK(!phone.serviceClasses().testFlag(QBluetoothDeviceInfo::AudioService));
    CHECK(!phone.serviceClasses().testFlag(QBluetoothDeviceInfo::PositioningService));

    // 0x240404: audio and rendering, audio/video, a headset.
    const QBluetoothDeviceInfo headset(address, QStringLiteral("Headset"), 0x240404);
    CHECK(headset.majorDeviceClass() == QBluetoothDeviceInfo::AudioVideoDevice);
    CHECK(headset.minorDeviceClass() == QBluetoothDeviceInfo::WearableHeadsetDevice);
    CHECK(headset.serviceClasses() == (QBluetoothDeviceInfo::AudioService | QBluetoothDeviceInfo::RenderingService));

    // 0x003f00: uncategorized, no services; bit 13 (limited discoverable mode) is not a service.
    const QBluetoothDeviceInfo uncategorized(address, QString(), 0x003f00);
    CHECK(uncategorized.majorDeviceClass() == QBluetoothDeviceInfo::UncategorizedDevice);
    CHECK(uncategorized.minorDeviceClass() == 0);
    CHECK(uncategorized.serviceClasses() == QBluetoothDeviceInfo::NoService);

    // A device named by a UUID.
    const QBluetoothUuid id(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e"));
    const QBluetoothDeviceInfo byUuid(id, QStringLiteral("Sensor"), 0);
    CHECK(byUuid.isValid());
    CHECK(byUuid.address().isNull());
    CHECK(byUuid.deviceUuid() == id);

    // Setters and comparison.
    QBluetoothDeviceInfo info(address, QStringLiteral("Phone"), 0x5a020c);
    CHECK(info == phone);
    info.setRssi(-60);
    CHECK(info.rssi() == -60);
    CHECK(info != phone);
    info.setRssi(0);
    CHECK(info == phone);
    info.setCached(true);
    CHECK(info.isCached());
    CHECK(info != phone);
    info.setCached(false);
    info.setName(QStringLiteral("Other"));
    CHECK(info != phone);
    info.setName(QStringLiteral("Phone"));
    info.setCoreConfigurations(QBluetoothDeviceInfo::BaseRateAndLowEnergyCoreConfiguration);
    CHECK(info.coreConfigurations().testFlag(QBluetoothDeviceInfo::LowEnergyCoreConfiguration));
    CHECK(info != phone);
    info.setCoreConfigurations(QBluetoothDeviceInfo::UnknownCoreConfiguration);
    info.setServiceUuids({QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::Headset)});
    CHECK(info.serviceUuids().size() == 1);
    CHECK(info != phone);
    info.setServiceUuids({});
    CHECK(info == phone);
    info.setDeviceUuid(id);
    CHECK(info.deviceUuid() == id);
    CHECK(info != phone);
    info.setDeviceUuid(QBluetoothUuid());

    // Manufacturer data.
    CHECK(info.manufacturerIds().isEmpty());
    CHECK(info.manufacturerData(0x004c).isEmpty());
    CHECK(info.setManufacturerData(0x004c, QByteArray("\x02\x15", 2)));
    CHECK(!info.setManufacturerData(0x004c, QByteArray("\x02\x15", 2)));
    CHECK(info.manufacturerData(0x004c) == QByteArray("\x02\x15", 2));
    CHECK(info.setManufacturerData(0x004c, QByteArray("\x10", 1)));
    CHECK(info.setManufacturerData(0x0006, QByteArray("ms")));
    QList<quint16> ids = info.manufacturerIds();
    std::sort(ids.begin(), ids.end());
    CHECK(ids == (QList<quint16>{0x0006, 0x004c}));
    CHECK(info.manufacturerData().size() == 3);
    CHECK(info.manufacturerData().values(0x004c).size() == 2);
    CHECK(info != phone);

    // Service data.
    const QBluetoothUuid battery(QBluetoothUuid::ServiceClassUuid::BatteryService);
    CHECK(info.serviceIds().isEmpty());
    CHECK(info.setServiceData(battery, QByteArray(1, 'd')));
    CHECK(!info.setServiceData(battery, QByteArray(1, 'd')));
    CHECK(info.serviceData(battery) == QByteArray(1, 'd'));
    CHECK(info.serviceData(id).isEmpty());
    CHECK(info.serviceIds() == QList<QBluetoothUuid>{battery});
    CHECK(info.serviceData().size() == 1);

    QBluetoothDeviceInfo copy = info;
    CHECK(copy == info);
    CHECK(copy.setServiceData(id, QByteArray("x")));
    CHECK(copy != info);

    // As a QVariant.
    CHECK(QVariant::fromValue(info).value<QBluetoothDeviceInfo>() == info);
}

static void testHostInfo() {
    QBluetoothHostInfo host;
    CHECK(host.address().isNull());
    CHECK(host.name().isEmpty());
    host.setAddress(QBluetoothAddress(Q_UINT64_C(0x0a0b0c0d0e0f)));
    host.setName(QStringLiteral("hci0"));
    CHECK(host.address().toString() == QStringLiteral("0A:0B:0C:0D:0E:0F"));
    CHECK(host.name() == QStringLiteral("hci0"));
    QBluetoothHostInfo other = host;
    CHECK(other == host);
    other.setName(QStringLiteral("hci1"));
    CHECK(other != host);
}

static QVariant uuidValue(QBluetoothUuid::ProtocolUuid protocol) {
    return QVariant::fromValue(QBluetoothUuid(protocol));
}

static void testServiceInfo() {
    QBluetoothServiceInfo empty;
    CHECK(!empty.isValid());
    CHECK(!empty.isComplete());
    CHECK(empty.socketProtocol() == QBluetoothServiceInfo::UnknownProtocol);
    CHECK(empty.serverChannel() == -1);
    CHECK(empty.protocolServiceMultiplexer() == -1);
    CHECK(empty.protocolDescriptor(QBluetoothUuid::ProtocolUuid::Rfcomm).isEmpty());
    CHECK(empty.serviceClassUuids().isEmpty());

    // An RFCOMM service: L2CAP without a PSM, then RFCOMM on channel 5.
    QBluetoothServiceInfo rfcommService;
    QBluetoothServiceInfo::Sequence classes;
    classes << QVariant::fromValue(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    rfcommService.setAttribute(QBluetoothServiceInfo::ServiceClassIds, classes);
    QBluetoothServiceInfo::Sequence protocols;
    QBluetoothServiceInfo::Sequence l2cap;
    l2cap << uuidValue(QBluetoothUuid::ProtocolUuid::L2cap);
    protocols.append(QVariant::fromValue(l2cap));
    QBluetoothServiceInfo::Sequence rfcomm;
    rfcomm << uuidValue(QBluetoothUuid::ProtocolUuid::Rfcomm) << QVariant::fromValue(quint8(5));
    protocols.append(QVariant::fromValue(rfcomm));
    CHECK(rfcommService.isValid());
    CHECK(!rfcommService.isComplete());
    rfcommService.setAttribute(QBluetoothServiceInfo::ProtocolDescriptorList, protocols);
    CHECK(rfcommService.isComplete());
    CHECK(rfcommService.socketProtocol() == QBluetoothServiceInfo::RfcommProtocol);
    CHECK(rfcommService.serverChannel() == 5);
    CHECK(rfcommService.protocolServiceMultiplexer() == 0);
    const QBluetoothServiceInfo::Sequence rfcommDescriptor =
        rfcommService.protocolDescriptor(QBluetoothUuid::ProtocolUuid::Rfcomm);
    CHECK(rfcommDescriptor.size() == 2);
    CHECK(rfcommDescriptor.at(0).value<QBluetoothUuid>() == QBluetoothUuid(QBluetoothUuid::ProtocolUuid::Rfcomm));
    CHECK(rfcommDescriptor.at(1).value<quint8>() == 5);
    CHECK(rfcommService.protocolDescriptor(QBluetoothUuid::ProtocolUuid::L2cap).size() == 1);
    CHECK(rfcommService.protocolDescriptor(QBluetoothUuid::ProtocolUuid::Obex).isEmpty());
    CHECK(rfcommService.serviceClassUuids() ==
          QList<QBluetoothUuid>{QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort)});

    // An L2CAP service on PSM 0x1001.
    QBluetoothServiceInfo l2capService;
    QBluetoothServiceInfo::Sequence l2capProtocols;
    QBluetoothServiceInfo::Sequence l2capOnly;
    l2capOnly << uuidValue(QBluetoothUuid::ProtocolUuid::L2cap) << QVariant::fromValue(quint16(0x1001));
    l2capProtocols.append(QVariant::fromValue(l2capOnly));
    l2capService.setAttribute(QBluetoothServiceInfo::ProtocolDescriptorList, l2capProtocols);
    CHECK(l2capService.socketProtocol() == QBluetoothServiceInfo::L2capProtocol);
    CHECK(l2capService.protocolServiceMultiplexer() == 0x1001);
    CHECK(l2capService.serverChannel() == -1);

    // A protocol descriptor list that is not a sequence of sequences describes nothing.
    QBluetoothServiceInfo broken;
    broken.setAttribute(QBluetoothServiceInfo::ProtocolDescriptorList, QVariant(QStringLiteral("rfcomm")));
    CHECK(broken.socketProtocol() == QBluetoothServiceInfo::UnknownProtocol);
    QBluetoothServiceInfo::Sequence flat;
    flat << uuidValue(QBluetoothUuid::ProtocolUuid::Rfcomm) << QVariant::fromValue(quint8(3));
    broken.setAttribute(QBluetoothServiceInfo::ProtocolDescriptorList, flat);
    CHECK(broken.serverChannel() == -1);

    // The convenience attributes.
    QBluetoothServiceInfo info;
    info.setServiceName(QStringLiteral("Chat"));
    info.setServiceDescription(QStringLiteral("A chat server"));
    info.setServiceProvider(QStringLiteral("Nt"));
    info.setServiceAvailability(0x80);
    const QBluetoothUuid serviceId(QStringLiteral("e8e10f95-1a70-4b27-9ccf-02010264e9c8"));
    info.setServiceUuid(serviceId);
    CHECK(info.serviceName() == QStringLiteral("Chat"));
    CHECK(info.serviceDescription() == QStringLiteral("A chat server"));
    CHECK(info.serviceProvider() == QStringLiteral("Nt"));
    CHECK(info.serviceAvailability() == 0x80);
    CHECK(info.serviceUuid() == serviceId);
    CHECK(info.attribute(QBluetoothServiceInfo::ServiceName).toString() == QStringLiteral("Chat"));
    CHECK(info.contains(QBluetoothServiceInfo::ServiceId));
    CHECK(info.attributes() ==
          (QList<quint16>{QBluetoothServiceInfo::ServiceId, QBluetoothServiceInfo::ServiceAvailability,
                          QBluetoothServiceInfo::ServiceName, QBluetoothServiceInfo::ServiceDescription,
                          QBluetoothServiceInfo::ServiceProvider}));
    info.removeAttribute(QBluetoothServiceInfo::ServiceProvider);
    CHECK(!info.contains(QBluetoothServiceInfo::ServiceProvider));
    CHECK(info.serviceProvider().isEmpty());

    QBluetoothServiceInfo::Alternative alternative;
    alternative << QVariant::fromValue(quint8(1)) << QVariant::fromValue(quint8(2));
    info.setAttribute(0x0200, alternative);
    CHECK(info.attribute(0x0200).value<QBluetoothServiceInfo::Alternative>().size() == 2);

    QBluetoothDeviceInfo device(QBluetoothAddress(Q_UINT64_C(0x123456789abc)), QStringLiteral("Host"), 0);
    info.setDevice(device);
    CHECK(info.device() == device);

    QString text;
    QDebug(&text) << rfcommService;
    CHECK(text.contains(QStringLiteral("0x0004")));
    CHECK(text.contains(QStringLiteral("00000003-0000-1000-8000-00805f9b34fb")));
}

static void testAdvertising() {
    QLowEnergyAdvertisingData data;
    CHECK(data.localName().isEmpty());
    CHECK(data.manufacturerId() == QLowEnergyAdvertisingData::invalidManufacturerId());
    CHECK(data.manufacturerId() == 0xffff);
    CHECK(data.manufacturerData().isEmpty());
    CHECK(!data.includePowerLevel());
    CHECK(data.discoverability() == QLowEnergyAdvertisingData::DiscoverabilityNone);
    CHECK(data.services().isEmpty());
    CHECK(data.rawData().isEmpty());
    CHECK(data == QLowEnergyAdvertisingData());

    data.setLocalName(QStringLiteral("Thermometer"));
    data.setManufacturerData(0x0059, QByteArray("abc"));
    data.setIncludePowerLevel(true);
    data.setDiscoverability(QLowEnergyAdvertisingData::DiscoverabilityGeneral);
    data.setServices({QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HealthThermometer)});
    CHECK(data.localName() == QStringLiteral("Thermometer"));
    CHECK(data.manufacturerId() == 0x0059);
    CHECK(data.manufacturerData() == QByteArray("abc"));
    CHECK(data.includePowerLevel());
    CHECK(data.discoverability() == QLowEnergyAdvertisingData::DiscoverabilityGeneral);
    CHECK(data.services().size() == 1);
    CHECK(data != QLowEnergyAdvertisingData());
    QLowEnergyAdvertisingData copy = data;
    CHECK(copy == data);
    copy.setRawData(QByteArray("\x02\x01\x06", 3));
    CHECK(copy.rawData().size() == 3);
    CHECK(copy != data);

    QLowEnergyAdvertisingParameters parameters;
    CHECK(parameters.mode() == QLowEnergyAdvertisingParameters::AdvInd);
    CHECK(parameters.filterPolicy() == QLowEnergyAdvertisingParameters::IgnoreWhiteList);
    CHECK(parameters.whiteList().isEmpty());
    CHECK(parameters.minimumInterval() == 1280);
    CHECK(parameters.maximumInterval() == 1280);
    CHECK(parameters == QLowEnergyAdvertisingParameters());
    parameters.setInterval(100, 200);
    CHECK(parameters.minimumInterval() == 100);
    CHECK(parameters.maximumInterval() == 200);
    parameters.setInterval(300, 200);
    CHECK(parameters.minimumInterval() == 300);
    CHECK(parameters.maximumInterval() == 300);
    parameters.setMode(QLowEnergyAdvertisingParameters::AdvNonConnInd);
    CHECK(parameters.mode() == QLowEnergyAdvertisingParameters::AdvNonConnInd);
    const QLowEnergyAdvertisingParameters::AddressInfo entry(QBluetoothAddress(Q_UINT64_C(0x1)),
                                                             QLowEnergyController::RandomAddress);
    CHECK(entry.type == QLowEnergyController::RandomAddress);
    CHECK(entry != QLowEnergyAdvertisingParameters::AddressInfo());
    CHECK(QLowEnergyAdvertisingParameters::AddressInfo().type == QLowEnergyController::PublicAddress);
    CHECK(QLowEnergyAdvertisingParameters::AddressInfo().address.isNull());
    parameters.setWhiteList({entry}, QLowEnergyAdvertisingParameters::UseWhiteListForConnecting);
    CHECK(parameters.whiteList().size() == 1);
    CHECK(parameters.whiteList().at(0) == entry);
    CHECK(parameters.filterPolicy() == QLowEnergyAdvertisingParameters::UseWhiteListForConnecting);
    CHECK(parameters != QLowEnergyAdvertisingParameters());
    const QLowEnergyAdvertisingParameters same = parameters;
    CHECK(same == parameters);
}

static void testConnectionParameters() {
    QLowEnergyConnectionParameters parameters;
    CHECK(parameters.minimumInterval() >= 7.4 && parameters.minimumInterval() <= 7.6);
    CHECK(parameters.maximumInterval() >= 3999.0 && parameters.maximumInterval() <= 4001.0);
    CHECK(parameters.latency() == 0);
    CHECK(parameters.supervisionTimeout() == 32000);
    CHECK(parameters == QLowEnergyConnectionParameters());
    parameters.setIntervalRange(15, 30);
    CHECK(parameters.minimumInterval() >= 14.9 && parameters.minimumInterval() <= 15.1);
    CHECK(parameters.maximumInterval() >= 29.9 && parameters.maximumInterval() <= 30.1);
    parameters.setIntervalRange(50, 20);
    CHECK(parameters.maximumInterval() >= 49.9 && parameters.maximumInterval() <= 50.1);
    parameters.setLatency(4);
    parameters.setSupervisionTimeout(6000);
    CHECK(parameters.latency() == 4);
    CHECK(parameters.supervisionTimeout() == 6000);
    CHECK(parameters != QLowEnergyConnectionParameters());
    const QLowEnergyConnectionParameters copy = parameters;
    CHECK(copy == parameters);
}

static void testGattData() {
    const QBluetoothUuid cccd(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);

    QLowEnergyDescriptorData descriptor;
    CHECK(!descriptor.isValid());
    CHECK(descriptor.isReadable());
    CHECK(descriptor.isWritable());
    CHECK(descriptor.readConstraints() == QBluetooth::AttAccessConstraints());
    descriptor = QLowEnergyDescriptorData(cccd, QByteArray(2, 0));
    CHECK(descriptor.isValid());
    CHECK(descriptor.uuid() == cccd);
    CHECK(descriptor.value() == QByteArray(2, 0));
    descriptor.setReadPermissions(true, QBluetooth::AttAccessConstraint::AttEncryptionRequired);
    descriptor.setWritePermissions(false);
    CHECK(descriptor.isReadable());
    CHECK(descriptor.readConstraints() == QBluetooth::AttAccessConstraint::AttEncryptionRequired);
    CHECK(!descriptor.isWritable());
    CHECK(descriptor.writeConstraints() == QBluetooth::AttAccessConstraints());
    CHECK(descriptor != QLowEnergyDescriptorData(cccd, QByteArray(2, 0)));
    QLowEnergyDescriptorData user;
    user.setUuid(QBluetoothUuid(QBluetoothUuid::DescriptorType::CharacteristicUserDescription));
    user.setValue(QByteArray("Level"));
    CHECK(user.isValid());
    CHECK(user.value() == QByteArray("Level"));

    QLowEnergyCharacteristicData characteristic;
    CHECK(!characteristic.isValid());
    CHECK(characteristic.minimumValueLength() == 0);
    CHECK(characteristic.maximumValueLength() == 512);
    CHECK(characteristic.properties() == QLowEnergyCharacteristic::PropertyTypes());
    characteristic.setUuid(QBluetoothUuid(QBluetoothUuid::CharacteristicType::BatteryLevel));
    characteristic.setValue(QByteArray(1, 100));
    characteristic.setProperties(QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Notify);
    CHECK(characteristic.isValid());
    characteristic.addDescriptor(descriptor);
    characteristic.addDescriptor(QLowEnergyDescriptorData());
    CHECK(characteristic.descriptors().size() == 1);
    characteristic.setValueLength(1, 1);
    CHECK(characteristic.minimumValueLength() == 1);
    CHECK(characteristic.maximumValueLength() == 1);
    CHECK(characteristic.isValid());
    characteristic.setValue(QByteArray(2, 'x'));
    CHECK(!characteristic.isValid());
    characteristic.setValue(QByteArray(1, 100));
    characteristic.setValueLength(10, 4);
    CHECK(characteristic.minimumValueLength() == 4);
    CHECK(characteristic.maximumValueLength() == 4);
    characteristic.setValueLength(1, 1);
    characteristic.setReadConstraints(QBluetooth::AttAccessConstraint::AttAuthenticationRequired);
    characteristic.setWriteConstraints(QBluetooth::AttAccessConstraint::AttAuthorizationRequired);
    CHECK(characteristic.readConstraints() == QBluetooth::AttAccessConstraint::AttAuthenticationRequired);
    CHECK(characteristic.writeConstraints() == QBluetooth::AttAccessConstraint::AttAuthorizationRequired);
    QLowEnergyCharacteristicData copy = characteristic;
    CHECK(copy == characteristic);
    copy.setDescriptors({});
    CHECK(copy.descriptors().isEmpty());
    CHECK(copy != characteristic);

    QLowEnergyServiceData service;
    CHECK(!service.isValid());
    CHECK(service.type() == QLowEnergyServiceData::ServiceTypePrimary);
    service.setType(QLowEnergyServiceData::ServiceTypeSecondary);
    CHECK(service.type() == QLowEnergyServiceData::ServiceTypeSecondary);
    service.setUuid(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::BatteryService));
    CHECK(service.isValid());
    service.addCharacteristic(characteristic);
    service.addCharacteristic(QLowEnergyCharacteristicData());
    CHECK(service.characteristics().size() == 1);
    CHECK(service.characteristics().at(0) == characteristic);
    service.addIncludedService(nullptr);
    CHECK(service.includedServices().isEmpty());
    QLowEnergyServiceData other = service;
    CHECK(other == service);
    other.setCharacteristics({});
    CHECK(other != service);
    other.setIncludedServices({});
    CHECK(other.includedServices().isEmpty());

    // The security flags.
    const QBluetooth::SecurityFlags security = QBluetooth::Security::Authentication | QBluetooth::Security::Encryption;
    CHECK(security.testFlag(QBluetooth::Security::Encryption));
    CHECK(!security.testFlag(QBluetooth::Security::Secure));
    const QLowEnergyHandle handle = 0x002a;
    CHECK(handle == 42);
}

int main() {
    testAddress();
    testUuid();
    testDeviceInfo();
    testHostInfo();
    testServiceInfo();
    testAdvertising();
    testConnectionParameters();
    testGattData();
    if (g_failures == 0)
        std::printf("All Nt Bluetooth type tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
