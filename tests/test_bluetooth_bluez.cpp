// MIT License - see LICENSE
//
// Nt Bluetooth against a stand-in for the BlueZ daemon on a private bus: the local device, device and service
// discovery, and Low Energy in the central role (a device with a GATT service) and in the peripheral role (the GATT
// application and the advertisement that the controller registers, called back as BlueZ would). No radio is needed.
#include <QtBluetooth/QtBluetooth>
#include <QtCore>
#include <QtDBus/QtDBus>
#include <QTest>

#include "qbluez_p.h"

#include <cstdio>
#include <functional>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

#ifdef NT_DBUS_DAEMON

static bool waitFor(const std::function<bool()> &done, int ms = 5000) { return QTest::qWaitFor(done, ms); }

static const QString kAdapter = QStringLiteral("/org/bluez/hci0");
static const QString kPhone = kAdapter + QStringLiteral("/dev_00_11_22_33_44_55");
static const QString kSensor = kAdapter + QStringLiteral("/dev_C0_FF_EE_00_00_01");
static const QString kCentral = kAdapter + QStringLiteral("/dev_C0_FF_EE_00_00_02");
static const QString kService = kSensor + QStringLiteral("/service000a");
static const QString kMeasurement = kService + QStringLiteral("/char000b");
static const QString kLocation = kService + QStringLiteral("/char000e");
static const QString kControl = kService + QStringLiteral("/char0010");
static const QString kDescription = kControl + QStringLiteral("/desc0012");

static QString uuid16(quint16 value) { return QBluetoothUuid(value).toString(QUuid::WithoutBraces); }

struct Bus {
    QProcess daemon;
    QTemporaryDir dir;

    QString start() {
        if (!dir.isValid())
            return QString();
        const QString config = dir.path() + "/bus.conf";
        QFile f(config);
        if (!f.open(QIODevice::WriteOnly))
            return QString();
        f.write(QStringLiteral("<busconfig><type>session</type><listen>unix:dir=%1</listen>"
                               "<auth>EXTERNAL</auth><policy context=\"default\">"
                               "<allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/>"
                               "<allow own=\"*\"/></policy></busconfig>")
                    .arg(dir.path())
                    .toUtf8());
        f.close();
        daemon.start(QStringLiteral(NT_DBUS_DAEMON), {QStringLiteral("--config-file=") + config,
                                                      QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        if (!daemon.waitForStarted(5000))
            return QString();
        while (!daemon.canReadLine())
            if (!daemon.waitForReadyRead(5000))
                return QString();
        return QString::fromUtf8(daemon.readLine().trimmed());
    }
    ~Bus() {
        if (daemon.state() != QProcess::NotRunning) {
            daemon.kill();
            daemon.waitForFinished(5000);
        }
    }
};

// The daemon: its objects with their properties, the calls it gets, and the signals that BlueZ would emit. It answers
// in a thread of its own, since Nt Bluetooth's first look at the daemon blocks.
class FakeBluez : public QDBusVirtualObject {
public:
    explicit FakeBluez(const QDBusConnection &connection) : bus(connection) {}

    QString introspect(const QString &) const override { return QString(); }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override {
        const QString path = message.path();
        const QString member = message.member();
        const QVariantList args = message.arguments();
        QMutexLocker locker(&mutex);
        calls.append(path.mid(path.lastIndexOf('/') + 1) + QLatin1Char('.') + member);
        client = message.service();
        if (member == QLatin1String("GetManagedObjects"))
            return bus.send(message.createReply(QVariant::fromValue(objects)));
        if (member == QLatin1String("Set")) {
            const QString interface = args.value(0).toString();
            const QString name = args.value(1).toString();
            const QVariant value = NtBluez::normalize(args.value(2));
            bus.send(message.createReply());
            change(path, interface.toLatin1().constData(), {{name, value}});
            return true;
        }
        if (member == QLatin1String("SetDiscoveryFilter")) {
            filter = NtBluez::normalize(args.value(0)).toMap();
        } else if (member == QLatin1String("StartDiscovery") || member == QLatin1String("StopDiscovery")) {
            bus.send(message.createReply());
            change(kAdapter, "org.bluez.Adapter1",
                   {{QStringLiteral("Discovering"), member == QLatin1String("StartDiscovery")}});
            return true;
        } else if (member == QLatin1String("Pair")) {
            bus.send(message.createReply());
            change(path, "org.bluez.Device1", {{QStringLiteral("Paired"), true}});
            return true;
        } else if (member == QLatin1String("Connect")) {
            bus.send(message.createReply());
            change(path, "org.bluez.Device1", {{QStringLiteral("Connected"), true}});
            change(path, "org.bluez.Device1", {{QStringLiteral("ServicesResolved"), true}});
            return true;
        } else if (member == QLatin1String("Disconnect")) {
            bus.send(message.createReply());
            change(path, "org.bluez.Device1",
                   {{QStringLiteral("ServicesResolved"), false}, {QStringLiteral("Connected"), false}});
            return true;
        } else if (member == QLatin1String("ReadValue")) {
            return bus.send(message.createReply(objects.value(QDBusObjectPath(path))
                                                    .value(message.interface())
                                                    .value(QStringLiteral("Value"))
                                                    .toByteArray()));
        } else if (member == QLatin1String("WriteValue")) {
            writes.append({path, NtBluez::normalize(args.value(0)).toByteArray(),
                           NtBluez::normalize(args.value(1)).toMap().value(QStringLiteral("type")).toString()});
        } else if (member == QLatin1String("StartNotify") || member == QLatin1String("StopNotify")) {
            bus.send(message.createReply());
            change(path, "org.bluez.GattCharacteristic1",
                   {{QStringLiteral("Notifying"), member == QLatin1String("StartNotify")}});
            return true;
        } else if (member == QLatin1String("RegisterApplication")) {
            application = args.value(0).value<QDBusObjectPath>().path();
        } else if (member == QLatin1String("RegisterAdvertisement")) {
            advertisement = args.value(0).value<QDBusObjectPath>().path();
        }
        return bus.send(message.createReply());
    }

    // Changes properties as BlueZ would, with PropertiesChanged. Call with the mutex held.
    void change(const QString &path, const char *interface, const QVariantMap &values) {
        QVariantMap &properties = objects[QDBusObjectPath(path)][QLatin1String(interface)];
        for (auto it = values.cbegin(); it != values.cend(); ++it)
            properties.insert(it.key(), it.value());
        QDBusMessage signal = QDBusMessage::createSignal(path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                         QStringLiteral("PropertiesChanged"));
        signal.setArguments({QLatin1String(interface), values, QStringList()});
        bus.send(signal);
    }
    void add(const QString &path, const NtBluez::Interfaces &interfaces) {
        objects.insert(QDBusObjectPath(path), interfaces);
        QDBusMessage signal =
            QDBusMessage::createSignal(QStringLiteral("/"), QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                                       QStringLiteral("InterfacesAdded"));
        signal.setArguments({QVariant::fromValue(QDBusObjectPath(path)), QVariant::fromValue(interfaces)});
        bus.send(signal);
    }
    void changeLocked(const QString &path, const char *interface, const QVariantMap &values) {
        QMutexLocker locker(&mutex);
        change(path, interface, values);
    }
    bool called(const QString &call) {
        QMutexLocker locker(&mutex);
        return calls.contains(call);
    }
    template <typename T> T get(T FakeBluez::*field) {
        QMutexLocker locker(&mutex);
        return this->*field;
    }

    struct Write {
        QString path;
        QByteArray value;
        QString type;
    };

    QDBusConnection bus;
    QMutex mutex;
    NtBluez::ManagedObjects objects;
    QStringList calls;
    QList<Write> writes;
    QVariantMap filter;
    QString client, application, advertisement;
};

static NtBluez::Interfaces adapterObject() {
    QVariantMap adapter;
    adapter.insert(QStringLiteral("Address"), QStringLiteral("00:1A:7D:DA:71:13"));
    adapter.insert(QStringLiteral("Name"), QStringLiteral("host"));
    adapter.insert(QStringLiteral("Alias"), QStringLiteral("nt-test"));
    adapter.insert(QStringLiteral("Powered"), true);
    adapter.insert(QStringLiteral("Discoverable"), false);
    adapter.insert(QStringLiteral("Discovering"), false);
    NtBluez::Interfaces interfaces;
    interfaces.insert(QStringLiteral("org.bluez.Adapter1"), adapter);
    interfaces.insert(QStringLiteral("org.bluez.GattManager1"), QVariantMap());
    interfaces.insert(QStringLiteral("org.bluez.LEAdvertisingManager1"), QVariantMap());
    return interfaces;
}

static NtBluez::Interfaces phoneObject() {
    QVariantMap device;
    device.insert(QStringLiteral("Address"), QStringLiteral("00:11:22:33:44:55"));
    device.insert(QStringLiteral("Name"), QStringLiteral("Phone"));
    device.insert(QStringLiteral("Alias"), QStringLiteral("Phone"));
    device.insert(QStringLiteral("Class"), 0x5a020cU);
    device.insert(QStringLiteral("Paired"), true);
    device.insert(QStringLiteral("Trusted"), false);
    device.insert(QStringLiteral("Connected"), false);
    device.insert(QStringLiteral("Adapter"), QVariant::fromValue(QDBusObjectPath(kAdapter)));
    device.insert(QStringLiteral("UUIDs"), QStringList{uuid16(0x1101), uuid16(0x1105)});
    return {{QStringLiteral("org.bluez.Device1"), device}};
}

static NtBluez::Interfaces sensorObject() {
    QVariantMap device;
    device.insert(QStringLiteral("Address"), QStringLiteral("C0:FF:EE:00:00:01"));
    device.insert(QStringLiteral("Alias"), QStringLiteral("HR Sensor"));
    device.insert(QStringLiteral("AddressType"), QStringLiteral("random"));
    device.insert(QStringLiteral("RSSI"), QVariant::fromValue(qint16(-60)));
    device.insert(QStringLiteral("Connected"), false);
    device.insert(QStringLiteral("UUIDs"), QStringList{uuid16(0x180d)});
    NtBluez::ManufacturerData manufacturer;
    manufacturer.insert(0x02e5, QDBusVariant(QByteArray("\x01\x02", 2)));
    device.insert(QStringLiteral("ManufacturerData"), QVariant::fromValue(manufacturer));
    return {{QStringLiteral("org.bluez.Device1"), device}};
}

static void addGattObjects(FakeBluez &bluez) {
    QMutexLocker locker(&bluez.mutex);
    const auto object = [](const char *interface, const QVariantMap &properties) {
        return NtBluez::Interfaces{{QLatin1String(interface), properties}};
    };
    const auto path = [](const QString &p) { return QVariant::fromValue(QDBusObjectPath(p)); };
    bluez.add(kService, object("org.bluez.GattService1", {{QStringLiteral("UUID"), uuid16(0x180d)},
                                                          {QStringLiteral("Primary"), true},
                                                          {QStringLiteral("Device"), path(kSensor)}}));
    bluez.add(kMeasurement,
              object("org.bluez.GattCharacteristic1", {{QStringLiteral("UUID"), uuid16(0x2a37)},
                                                       {QStringLiteral("Service"), path(kService)},
                                                       {QStringLiteral("Flags"), QStringList{QStringLiteral("notify")}},
                                                       {QStringLiteral("Notifying"), false},
                                                       {QStringLiteral("MTU"), QVariant::fromValue(quint16(247))}}));
    bluez.add(kLocation,
              object("org.bluez.GattCharacteristic1", {{QStringLiteral("UUID"), uuid16(0x2a38)},
                                                       {QStringLiteral("Service"), path(kService)},
                                                       {QStringLiteral("Flags"), QStringList{QStringLiteral("read")}},
                                                       {QStringLiteral("Value"), QByteArray("\x03", 1)}}));
    bluez.add(kControl, object("org.bluez.GattCharacteristic1",
                               {{QStringLiteral("UUID"), uuid16(0x2a39)},
                                {QStringLiteral("Service"), path(kService)},
                                {QStringLiteral("Flags"),
                                 QStringList{QStringLiteral("write"), QStringLiteral("write-without-response")}}}));
    bluez.add(kDescription,
              object("org.bluez.GattDescriptor1", {{QStringLiteral("UUID"), uuid16(0x2901)},
                                                   {QStringLiteral("Characteristic"), path(kControl)},
                                                   {QStringLiteral("Flags"), QStringList{QStringLiteral("read")}},
                                                   {QStringLiteral("Value"), QByteArray("Control")}}));
}

// ---- before the daemon ---------------------------------------------------------------------

static void testWithoutDaemon() {
    QBluetoothLocalDevice local;
    CHECK(!local.isValid());
    CHECK(local.hostMode() == QBluetoothLocalDevice::HostPoweredOff);
    CHECK(QBluetoothLocalDevice::allDevices().isEmpty());

    QBluetoothDeviceDiscoveryAgent agent;
    QList<QBluetoothDeviceDiscoveryAgent::Error> errors;
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::errorOccurred,
                     [&](QBluetoothDeviceDiscoveryAgent::Error e) { errors.append(e); });
    agent.start();
    CHECK(errors ==
          QList<QBluetoothDeviceDiscoveryAgent::Error>{QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError});
    CHECK(!agent.isActive());
    agent.start(QBluetoothDeviceDiscoveryAgent::NoMethod);
    CHECK(agent.error() == QBluetoothDeviceDiscoveryAgent::UnsupportedDiscoveryMethod);

    std::unique_ptr<QLowEnergyController> central(QLowEnergyController::createCentral(QBluetoothDeviceInfo()));
    central->connectToDevice();
    CHECK(central->error() == QLowEnergyController::InvalidBluetoothAdapterError);
}

// ---- the local device ----------------------------------------------------------------------

static void testLocalDevice(FakeBluez &bluez) {
    QBluetoothLocalDevice local;
    CHECK(local.isValid());
    CHECK(local.name() == QLatin1String("nt-test"));
    CHECK(local.address() == QBluetoothAddress(QStringLiteral("00:1A:7D:DA:71:13")));
    CHECK(local.hostMode() == QBluetoothLocalDevice::HostConnectable);
    const QList<QBluetoothHostInfo> hosts = QBluetoothLocalDevice::allDevices();
    CHECK(hosts.size() == 1 && hosts.value(0).name() == QLatin1String("nt-test"));
    CHECK(!QBluetoothLocalDevice(QBluetoothAddress(quint64(1))).isValid());

    QList<QBluetoothLocalDevice::HostMode> modes;
    QObject::connect(&local, &QBluetoothLocalDevice::hostModeStateChanged,
                     [&](QBluetoothLocalDevice::HostMode mode) { modes.append(mode); });
    local.setHostMode(QBluetoothLocalDevice::HostDiscoverable);
    CHECK(waitFor([&] { return modes.contains(QBluetoothLocalDevice::HostDiscoverable); }));
    CHECK(local.hostMode() == QBluetoothLocalDevice::HostDiscoverable);
    local.setHostMode(QBluetoothLocalDevice::HostPoweredOff);
    CHECK(waitFor([&] { return modes.contains(QBluetoothLocalDevice::HostPoweredOff); }));
    local.powerOn();
    CHECK(waitFor([&] { return local.hostMode() == QBluetoothLocalDevice::HostDiscoverable; }));
    local.setHostMode(QBluetoothLocalDevice::HostConnectable);
    CHECK(waitFor([&] { return local.hostMode() == QBluetoothLocalDevice::HostConnectable; }));

    const QBluetoothAddress phone(QStringLiteral("00:11:22:33:44:55"));
    CHECK(local.pairingStatus(phone) == QBluetoothLocalDevice::Paired);
    CHECK(local.pairingStatus(QBluetoothAddress(quint64(7))) == QBluetoothLocalDevice::Unpaired);
    QList<QBluetoothLocalDevice::Pairing> finished;
    QList<QBluetoothLocalDevice::Error> errors;
    QObject::connect(&local, &QBluetoothLocalDevice::pairingFinished,
                     [&](const QBluetoothAddress &, QBluetoothLocalDevice::Pairing p) { finished.append(p); });
    QObject::connect(&local, &QBluetoothLocalDevice::errorOccurred,
                     [&](QBluetoothLocalDevice::Error e) { errors.append(e); });
    local.requestPairing(phone, QBluetoothLocalDevice::AuthorizedPaired);
    CHECK(waitFor([&] { return finished.contains(QBluetoothLocalDevice::AuthorizedPaired); }));
    CHECK(local.pairingStatus(phone) == QBluetoothLocalDevice::AuthorizedPaired);
    CHECK(!bluez.called(QStringLiteral("dev_00_11_22_33_44_55.Pair"))); // it was paired already
    local.requestPairing(QBluetoothAddress(quint64(7)), QBluetoothLocalDevice::Paired);
    CHECK(waitFor([&] { return errors.contains(QBluetoothLocalDevice::PairingError); }));

    QList<QBluetoothAddress> connected;
    QObject::connect(&local, &QBluetoothLocalDevice::deviceConnected,
                     [&](const QBluetoothAddress &a) { connected.append(a); });
    bluez.changeLocked(kPhone, "org.bluez.Device1", {{QStringLiteral("Connected"), true}});
    CHECK(waitFor([&] { return connected == QList<QBluetoothAddress>{phone}; }));
    CHECK(local.connectedDevices() == QList<QBluetoothAddress>{phone});
    bluez.changeLocked(kPhone, "org.bluez.Device1", {{QStringLiteral("Connected"), false}});
    CHECK(waitFor([&] { return local.connectedDevices().isEmpty(); }));
}

// ---- device discovery ----------------------------------------------------------------------

static void testDeviceDiscovery(FakeBluez &bluez) {
    QBluetoothDeviceDiscoveryAgent agent;
    CHECK(agent.lowEnergyDiscoveryTimeout() == 40000);
    QList<QBluetoothDeviceInfo> found;
    QList<QBluetoothDeviceInfo::Fields> updates;
    int canceled = 0;
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered,
                     [&](const QBluetoothDeviceInfo &info) { found.append(info); });
    QObject::connect(
        &agent, &QBluetoothDeviceDiscoveryAgent::deviceUpdated,
        [&](const QBluetoothDeviceInfo &, QBluetoothDeviceInfo::Fields fields) { updates.append(fields); });
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::canceled, [&] { ++canceled; });
    agent.start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    CHECK(agent.isActive());
    // The phone that BlueZ remembers comes at once, as cached.
    CHECK(found.size() == 1 && found.value(0).name() == QLatin1String("Phone") && found.value(0).isCached());
    CHECK(found.value(0).majorDeviceClass() == QBluetoothDeviceInfo::PhoneDevice);
    CHECK(found.value(0).coreConfigurations() & QBluetoothDeviceInfo::BaseRateCoreConfiguration);
    CHECK(waitFor([&] { return bluez.called(QStringLiteral("hci0.StartDiscovery")); }));
    CHECK(bluez.get(&FakeBluez::filter).value(QStringLiteral("Transport")).toString() == QLatin1String("le"));

    {
        QMutexLocker locker(&bluez.mutex);
        bluez.add(kSensor, sensorObject());
    }
    CHECK(waitFor([&] { return found.size() == 2; }));
    const QBluetoothDeviceInfo sensor = found.value(1);
    CHECK(sensor.address() == QBluetoothAddress(QStringLiteral("C0:FF:EE:00:00:01")));
    CHECK(sensor.name() == QLatin1String("HR Sensor") && !sensor.isCached() && sensor.rssi() == -60);
    CHECK(sensor.coreConfigurations() == QBluetoothDeviceInfo::LowEnergyCoreConfiguration);
    CHECK(sensor.manufacturerData(0x02e5) == QByteArray("\x01\x02", 2));
    CHECK(sensor.serviceUuids().contains(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HeartRate)));

    bluez.changeLocked(kSensor, "org.bluez.Device1", {{QStringLiteral("RSSI"), QVariant::fromValue(qint16(-50))}});
    CHECK(waitFor([&] { return !updates.isEmpty(); }));
    CHECK(updates.value(0) == QBluetoothDeviceInfo::Field::RSSI);
    CHECK(agent.discoveredDevices().size() == 2 && agent.discoveredDevices().value(1).rssi() == -50);

    agent.stop();
    CHECK(canceled == 1 && !agent.isActive());
    CHECK(waitFor([&] { return bluez.called(QStringLiteral("hci0.StopDiscovery")); }));

    // A discovery that ends by itself.
    int finished = 0;
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::finished, [&] { ++finished; });
    agent.setLowEnergyDiscoveryTimeout(100);
    agent.start();
    CHECK(agent.discoveredDevices().size() == 2);
    CHECK(waitFor([&] { return finished == 1; }));
    CHECK(!agent.isActive() && canceled == 1);

    // A powered-off adapter.
    bluez.changeLocked(kAdapter, "org.bluez.Adapter1", {{QStringLiteral("Powered"), false}});
    CHECK(waitFor([] { return QBluetoothLocalDevice().hostMode() == QBluetoothLocalDevice::HostPoweredOff; }));
    agent.start();
    CHECK(agent.error() == QBluetoothDeviceDiscoveryAgent::PoweredOffError && !agent.isActive());
    bluez.changeLocked(kAdapter, "org.bluez.Adapter1", {{QStringLiteral("Powered"), true}});
    CHECK(waitFor([] { return QBluetoothLocalDevice().hostMode() != QBluetoothLocalDevice::HostPoweredOff; }));
}

// ---- service discovery ---------------------------------------------------------------------

static void testServiceDiscovery() {
    QBluetoothServiceDiscoveryAgent agent;
    CHECK(agent.setRemoteAddress(QBluetoothAddress(QStringLiteral("00:11:22:33:44:55"))));
    agent.setUuidFilter(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    QList<QBluetoothServiceInfo> found;
    int finished = 0;
    QObject::connect(&agent, &QBluetoothServiceDiscoveryAgent::serviceDiscovered,
                     [&](const QBluetoothServiceInfo &info) { found.append(info); });
    QObject::connect(&agent, &QBluetoothServiceDiscoveryAgent::finished, [&] { ++finished; });
    agent.start();
    CHECK(agent.isActive());
    CHECK(!agent.setRemoteAddress(QBluetoothAddress()));
    CHECK(waitFor([&] { return finished == 1; }));
    CHECK(found.size() == 1);
    const QBluetoothServiceInfo info = found.value(0);
    CHECK(info.serviceClassUuids() ==
          QList<QBluetoothUuid>{QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort)});
    CHECK(info.device().name() == QLatin1String("Phone"));
    CHECK(agent.discoveredServices().size() == 1);
    agent.clear();
    CHECK(agent.discoveredServices().isEmpty());
    // Without a filter, both services of the phone.
    agent.setUuidFilter(QList<QBluetoothUuid>());
    agent.start(QBluetoothServiceDiscoveryAgent::MinimalDiscovery);
    CHECK(waitFor([&] { return finished == 2; }));
    CHECK(agent.discoveredServices().size() == 2);
}

// ---- Low Energy, central role --------------------------------------------------------------

static void testCentral(FakeBluez &bluez) {
    addGattObjects(bluez);
    {
        const QBluetoothDeviceInfo unknown(QBluetoothAddress(quint64(9)), QStringLiteral("nobody"), 0);
        std::unique_ptr<QLowEnergyController> lost(QLowEnergyController::createCentral(unknown));
        lost->connectToDevice();
        CHECK(lost->error() == QLowEnergyController::UnknownRemoteDeviceError);
        CHECK(lost->state() == QLowEnergyController::UnconnectedState);
    }

    const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("C0:FF:EE:00:00:01")), QStringLiteral("HR"), 0);
    std::unique_ptr<QLowEnergyController> controller(QLowEnergyController::createCentral(info));
    CHECK(controller->role() == QLowEnergyController::CentralRole);
    CHECK(controller->remoteName() == QLatin1String("HR Sensor"));
    CHECK(controller->mtu() == -1);
    int connected = 0, disconnected = 0, discovered = 0;
    QList<int> mtus;
    QList<QLowEnergyController::Error> errors;
    QObject::connect(controller.get(), &QLowEnergyController::connected, [&] { ++connected; });
    QObject::connect(controller.get(), &QLowEnergyController::disconnected, [&] { ++disconnected; });
    QObject::connect(controller.get(), &QLowEnergyController::discoveryFinished, [&] { ++discovered; });
    QObject::connect(controller.get(), &QLowEnergyController::mtuChanged, [&](int mtu) { mtus.append(mtu); });
    QObject::connect(controller.get(), &QLowEnergyController::errorOccurred,
                     [&](QLowEnergyController::Error e) { errors.append(e); });
    controller->connectToDevice();
    CHECK(controller->state() == QLowEnergyController::ConnectingState);
    CHECK(waitFor([&] { return connected == 1; }));
    CHECK(controller->state() == QLowEnergyController::ConnectedState);
    CHECK(controller->mtu() == 247 && mtus == QList<int>{247});

    QList<QBluetoothUuid> services;
    QObject::connect(controller.get(), &QLowEnergyController::serviceDiscovered,
                     [&](const QBluetoothUuid &uuid) { services.append(uuid); });
    controller->discoverServices();
    CHECK(waitFor([&] { return discovered == 1; }));
    const QBluetoothUuid heartRate(QBluetoothUuid::ServiceClassUuid::HeartRate);
    CHECK(services == QList<QBluetoothUuid>{heartRate});
    CHECK(controller->services() == QList<QBluetoothUuid>{heartRate});
    CHECK(controller->createServiceObject(QBluetoothUuid(quint16(0x1234))) == nullptr);

    std::unique_ptr<QLowEnergyService> service(controller->createServiceObject(heartRate));
    CHECK(service && service->state() == QLowEnergyService::RemoteService);
    if (!service)
        return;
    CHECK(service->serviceName() == QLatin1String("Heart Rate"));
    CHECK(service->type() == QLowEnergyService::PrimaryService);
    CHECK(service->characteristics().isEmpty());
    {
        // What the device answers when it is read, unlike what BlueZ remembers.
        QMutexLocker locker(&bluez.mutex);
        bluez.objects[QDBusObjectPath(kDescription)][QStringLiteral("org.bluez.GattDescriptor1")].insert(
            QStringLiteral("Value"), QByteArray("Control point"));
    }
    service->discoverDetails();
    CHECK(service->state() == QLowEnergyService::RemoteServiceDiscovering);
    CHECK(waitFor([&] { return service->state() == QLowEnergyService::RemoteServiceDiscovered; }));
    CHECK(service->characteristics().size() == 3);
    const QLowEnergyCharacteristic measurement =
        service->characteristic(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateMeasurement));
    const QLowEnergyCharacteristic location =
        service->characteristic(QBluetoothUuid(QBluetoothUuid::CharacteristicType::BodySensorLocation));
    const QLowEnergyCharacteristic control =
        service->characteristic(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateControlPoint));
    CHECK(measurement.isValid() && location.isValid() && control.isValid());
    CHECK(measurement.properties() == QLowEnergyCharacteristic::Notify);
    CHECK(control.properties() == (QLowEnergyCharacteristic::Write | QLowEnergyCharacteristic::WriteNoResponse));
    CHECK(location.value() == QByteArray("\x03", 1));
    CHECK(service->contains(location) && !service->contains(QLowEnergyCharacteristic()));
    const QLowEnergyDescriptor cccd = measurement.clientCharacteristicConfiguration();
    CHECK(cccd.isValid() && cccd.value() == QLowEnergyCharacteristic::CCCDDisable);
    CHECK(cccd.type() == QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
    const QLowEnergyDescriptor description =
        control.descriptor(QBluetoothUuid(QBluetoothUuid::DescriptorType::CharacteristicUserDescription));
    CHECK(description.isValid() && description.value() == QByteArray("Control point")); // read during discovery
    CHECK(control.descriptors().size() == 1);

    QList<QByteArray> written, read, changed, descriptorsWritten;
    QObject::connect(service.get(), &QLowEnergyService::characteristicWritten,
                     [&](const QLowEnergyCharacteristic &, const QByteArray &v) { written.append(v); });
    QObject::connect(service.get(), &QLowEnergyService::characteristicRead,
                     [&](const QLowEnergyCharacteristic &, const QByteArray &v) { read.append(v); });
    QObject::connect(service.get(), &QLowEnergyService::characteristicChanged,
                     [&](const QLowEnergyCharacteristic &c, const QByteArray &v) {
                         CHECK(c == measurement);
                         changed.append(v);
                     });
    QObject::connect(service.get(), &QLowEnergyService::descriptorWritten,
                     [&](const QLowEnergyDescriptor &, const QByteArray &v) { descriptorsWritten.append(v); });

    service->writeCharacteristic(control, QByteArray("\x01", 1));
    CHECK(waitFor([&] { return written.size() == 1; }));
    service->writeCharacteristic(control, QByteArray("\x02", 1), QLowEnergyService::WriteWithoutResponse);
    CHECK(waitFor([&] { return bluez.get(&FakeBluez::writes).size() == 2; }));
    const QList<FakeBluez::Write> writes = bluez.get(&FakeBluez::writes);
    CHECK(writes.value(0).path == kControl && writes.value(0).type == QLatin1String("request"));
    CHECK(writes.value(0).value == QByteArray("\x01", 1));
    CHECK(writes.value(1).value == QByteArray("\x02", 1) && writes.value(1).type == QLatin1String("command"));
    CHECK(waitFor([&] { return control.value() == QByteArray("\x02", 1); }));
    CHECK(written.size() == 1); // no confirmation without a response

    service->readCharacteristic(location);
    CHECK(waitFor([&] { return read.size() == 1; }));
    CHECK(read.value(0) == QByteArray("\x03", 1));

    service->writeDescriptor(cccd, QLowEnergyCharacteristic::CCCDEnableNotification);
    CHECK(waitFor([&] { return descriptorsWritten.size() == 1; }));
    CHECK(bluez.called(QStringLiteral("char000b.StartNotify")));
    CHECK(waitFor([&] { return cccd.value() == QLowEnergyCharacteristic::CCCDEnableNotification; }));
    bluez.changeLocked(kMeasurement, "org.bluez.GattCharacteristic1",
                       {{QStringLiteral("Value"), QByteArray("\x00\x48", 2)}});
    CHECK(waitFor([&] { return changed.size() == 1; }));
    CHECK(changed.value(0) == QByteArray("\x00\x48", 2) && measurement.value() == QByteArray("\x00\x48", 2));

    // An operation on something that is not the service's.
    QList<QLowEnergyService::ServiceError> serviceErrors;
    QObject::connect(service.get(), &QLowEnergyService::errorOccurred,
                     [&](QLowEnergyService::ServiceError e) { serviceErrors.append(e); });
    service->readCharacteristic(QLowEnergyCharacteristic());
    CHECK(serviceErrors == QList<QLowEnergyService::ServiceError>{QLowEnergyService::OperationError});

    QList<qint16> rssi;
    QObject::connect(controller.get(), &QLowEnergyController::rssiRead, [&](qint16 value) { rssi.append(value); });
    controller->readRssi();
    CHECK(waitFor([&] { return rssi == QList<qint16>{-50}; }));

    // The device goes away.
    bluez.changeLocked(kSensor, "org.bluez.Device1", {{QStringLiteral("Connected"), false}});
    CHECK(waitFor([&] { return disconnected == 1; }));
    CHECK(errors.contains(QLowEnergyController::RemoteHostClosedError));
    CHECK(controller->state() == QLowEnergyController::UnconnectedState);
    CHECK(service->state() == QLowEnergyService::InvalidService);
    CHECK(!measurement.isValid());

    // Connected again and disconnected by request: no error this time.
    errors.clear();
    controller->connectToDevice();
    CHECK(waitFor([&] { return connected == 2; }));
    controller->disconnectFromDevice();
    CHECK(waitFor([&] { return disconnected == 2; }));
    CHECK(errors.isEmpty());
    CHECK(bluez.called(QStringLiteral("dev_C0_FF_EE_00_00_01.Disconnect")));

    // A service object outlives its controller safely.
    controller.reset();
    CHECK(service->state() == QLowEnergyService::InvalidService);
}

// ---- Low Energy, peripheral role -----------------------------------------------------------

static QDBusMessage callClient(FakeBluez &bluez, const QString &path, const QString &interface, const char *method,
                               const QVariantList &args) {
    QDBusMessage call =
        QDBusMessage::createMethodCall(bluez.get(&FakeBluez::client), path, interface, QLatin1String(method));
    call.setArguments(args);
    QDBusPendingCall pending = bluez.bus.asyncCall(call, 5000);
    waitFor([&] { return pending.isFinished(); });
    return pending.reply();
}

static void testPeripheral(FakeBluez &bluez) {
    QLowEnergyCharacteristicData measurement;
    measurement.setUuid(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateMeasurement));
    measurement.setValue(QByteArray("\x00\x3c", 2));
    measurement.setProperties(QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Read);
    measurement.addDescriptor(QLowEnergyDescriptorData(
        QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration), QByteArray(2, 0)));
    QLowEnergyCharacteristicData control;
    control.setUuid(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateControlPoint));
    control.setProperties(QLowEnergyCharacteristic::Write);
    control.setValueLength(1, 1);
    QLowEnergyDescriptorData description(QBluetoothUuid(QBluetoothUuid::DescriptorType::CharacteristicUserDescription),
                                         QByteArray("Reset"));
    description.setWritePermissions(false);
    control.addDescriptor(description);
    QLowEnergyServiceData serviceData;
    serviceData.setUuid(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HeartRate));
    serviceData.addCharacteristic(measurement);
    serviceData.addCharacteristic(control);

    std::unique_ptr<QLowEnergyController> peripheral(QLowEnergyController::createPeripheral());
    CHECK(peripheral->role() == QLowEnergyController::PeripheralRole);
    CHECK(peripheral->addService(QLowEnergyServiceData()) == nullptr);
    std::unique_ptr<QLowEnergyService> service(peripheral->addService(serviceData));
    CHECK(service && service->state() == QLowEnergyService::LocalService);
    if (!service)
        return;
    CHECK(service->characteristics().size() == 2);
    CHECK(peripheral->services() == QList<QBluetoothUuid>{QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HeartRate)});

    QLowEnergyAdvertisingData advertising;
    advertising.setLocalName(QStringLiteral("Nt HR"));
    advertising.setDiscoverability(QLowEnergyAdvertisingData::DiscoverabilityGeneral);
    advertising.setServices({QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::HeartRate)});
    advertising.setManufacturerData(0x02e5, QByteArray("nt"));
    QLowEnergyAdvertisingParameters parameters;
    parameters.setInterval(100, 200);
    peripheral->startAdvertising(parameters, advertising);
    CHECK(waitFor([&] { return peripheral->state() == QLowEnergyController::AdvertisingState; }));
    const QString root = bluez.get(&FakeBluez::application);
    const QString advertisementPath = bluez.get(&FakeBluez::advertisement);
    CHECK(root.startsWith(QLatin1String("/org/qtproject/nt/bluetooth/gatt")));
    CHECK(advertisementPath.startsWith(root));

    // What BlueZ reads of the application and the advertisement.
    QDBusMessage reply =
        callClient(bluez, root, QStringLiteral("org.freedesktop.DBus.ObjectManager"), "GetManagedObjects", {});
    const QVariantMap objects = NtBluez::normalize(reply.arguments().value(0)).toMap();
    CHECK(objects.size() == 4); // the service, two characteristics and the user description; BlueZ keeps the CCCD
    QString measurementPath, controlPath, descriptionPath;
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        const QVariantMap interfaces = it.value().toMap();
        const QVariantMap c = interfaces.value(QStringLiteral("org.bluez.GattCharacteristic1")).toMap();
        if (c.value(QStringLiteral("UUID")).toString() == uuid16(0x2a37)) {
            measurementPath = it.key();
            CHECK(c.value(QStringLiteral("Flags")).toStringList() ==
                  (QStringList{QStringLiteral("read"), QStringLiteral("notify")}));
        } else if (c.value(QStringLiteral("UUID")).toString() == uuid16(0x2a39)) {
            controlPath = it.key();
        }
        const QVariantMap d = interfaces.value(QStringLiteral("org.bluez.GattDescriptor1")).toMap();
        if (!d.isEmpty()) {
            descriptionPath = it.key();
            CHECK(d.value(QStringLiteral("Flags")).toStringList() == QStringList{QStringLiteral("read")});
        }
        const QVariantMap s = interfaces.value(QStringLiteral("org.bluez.GattService1")).toMap();
        if (!s.isEmpty())
            CHECK(s.value(QStringLiteral("UUID")).toString() == uuid16(0x180d) &&
                  s.value(QStringLiteral("Primary")).toBool());
    }
    CHECK(!measurementPath.isEmpty() && !controlPath.isEmpty() && !descriptionPath.isEmpty());
    reply = callClient(bluez, advertisementPath, QStringLiteral("org.freedesktop.DBus.Properties"), "GetAll",
                       {QStringLiteral("org.bluez.LEAdvertisement1")});
    const QVariantMap ad = NtBluez::normalize(reply.arguments().value(0)).toMap();
    CHECK(ad.value(QStringLiteral("Type")).toString() == QLatin1String("peripheral"));
    CHECK(ad.value(QStringLiteral("LocalName")).toString() == QLatin1String("Nt HR"));
    CHECK(ad.value(QStringLiteral("ServiceUUIDs")).toStringList() == QStringList{uuid16(0x180d)});
    CHECK(ad.value(QStringLiteral("Discoverable")).toBool());
    CHECK(ad.value(QStringLiteral("MinInterval")).toUInt() == 100);
    CHECK(ad.value(QStringLiteral("MaxInterval")).toUInt() == 200);
    CHECK(ad.value(QStringLiteral("ManufacturerData")).toMap().value(QStringLiteral("741")).toByteArray() ==
          QByteArray("nt"));

    // A central connects: advertising stops.
    int connected = 0, disconnected = 0;
    QObject::connect(peripheral.get(), &QLowEnergyController::connected, [&] { ++connected; });
    QObject::connect(peripheral.get(), &QLowEnergyController::disconnected, [&] { ++disconnected; });
    {
        QMutexLocker locker(&bluez.mutex);
        QVariantMap device;
        device.insert(QStringLiteral("Address"), QStringLiteral("C0:FF:EE:00:00:02"));
        device.insert(QStringLiteral("Connected"), false);
        bluez.add(kCentral, {{QStringLiteral("org.bluez.Device1"), device}});
        bluez.change(kCentral, "org.bluez.Device1", {{QStringLiteral("Connected"), true}});
    }
    CHECK(waitFor([&] { return connected == 1; }));
    CHECK(peripheral->state() == QLowEnergyController::ConnectedState);
    CHECK(peripheral->remoteAddress() == QBluetoothAddress(QStringLiteral("C0:FF:EE:00:00:02")));
    CHECK(waitFor([&] { return bluez.called(QStringLiteral("hci0.UnregisterAdvertisement")); }));

    // The central reads and writes.
    QList<QByteArray> changed, descriptorsWritten;
    QObject::connect(service.get(), &QLowEnergyService::characteristicChanged,
                     [&](const QLowEnergyCharacteristic &, const QByteArray &v) { changed.append(v); });
    QObject::connect(service.get(), &QLowEnergyService::descriptorWritten,
                     [&](const QLowEnergyDescriptor &, const QByteArray &v) { descriptorsWritten.append(v); });
    const QString gatt = QStringLiteral("org.bluez.GattCharacteristic1");
    reply = callClient(bluez, measurementPath, gatt, "ReadValue", {QVariantMap()});
    CHECK(reply.type() == QDBusMessage::ReplyMessage &&
          NtBluez::normalize(reply.arguments().value(0)).toByteArray() == QByteArray("\x00\x3c", 2));
    QVariantMap offset;
    offset.insert(QStringLiteral("offset"), QVariant::fromValue(quint16(1)));
    reply = callClient(bluez, measurementPath, gatt, "ReadValue", {offset});
    CHECK(NtBluez::normalize(reply.arguments().value(0)).toByteArray() == QByteArray("\x3c", 1));
    reply = callClient(bluez, measurementPath, gatt, "WriteValue", {QByteArray("\x01", 1), QVariantMap()});
    CHECK(reply.errorName() == QLatin1String("org.bluez.Error.NotPermitted"));
    reply = callClient(bluez, controlPath, gatt, "WriteValue", {QByteArray("\x01\x02", 2), QVariantMap()});
    CHECK(reply.errorName() == QLatin1String("org.bluez.Error.InvalidValueLength"));
    reply = callClient(bluez, controlPath, gatt, "WriteValue", {QByteArray("\x01", 1), QVariantMap()});
    if (reply.type() != QDBusMessage::ReplyMessage)
        std::printf("WriteValue: %s %s\n", qPrintable(reply.errorName()), qPrintable(reply.errorMessage()));
    CHECK(reply.type() == QDBusMessage::ReplyMessage);
    CHECK(waitFor([&] { return changed.size() == 1; }));
    CHECK(changed.value(0) == QByteArray("\x01", 1));
    CHECK(service->characteristic(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateControlPoint)).value() ==
          QByteArray("\x01", 1));
    const QString descriptorInterface = QStringLiteral("org.bluez.GattDescriptor1");
    reply = callClient(bluez, descriptionPath, descriptorInterface, "WriteValue", {QByteArray("x"), QVariantMap()});
    CHECK(reply.errorName() == QLatin1String("org.bluez.Error.NotPermitted"));
    reply = callClient(bluez, descriptionPath, descriptorInterface, "ReadValue", {QVariantMap()});
    CHECK(NtBluez::normalize(reply.arguments().value(0)).toByteArray() == QByteArray("Reset"));
    reply = callClient(bluez, measurementPath, gatt, "StartNotify", {});
    CHECK(reply.type() == QDBusMessage::ReplyMessage);
    CHECK(waitFor([&] { return descriptorsWritten.size() == 1; }));
    CHECK(descriptorsWritten.value(0) == QLowEnergyCharacteristic::CCCDEnableNotification);

    // The application changes a value, which notifies the central.
    QList<QByteArray> written;
    QObject::connect(service.get(), &QLowEnergyService::characteristicWritten,
                     [&](const QLowEnergyCharacteristic &, const QByteArray &v) { written.append(v); });
    const QLowEnergyCharacteristic hr =
        service->characteristic(QBluetoothUuid(QBluetoothUuid::CharacteristicType::HeartRateMeasurement));
    service->writeCharacteristic(hr, QByteArray("\x00\x50", 2));
    CHECK(written == QList<QByteArray>{QByteArray("\x00\x50", 2)});
    reply = callClient(bluez, measurementPath, QStringLiteral("org.freedesktop.DBus.Properties"), "Get",
                       {gatt, QStringLiteral("Value")});
    CHECK(NtBluez::normalize(reply.arguments().value(0)).toByteArray() == QByteArray("\x00\x50", 2));

    // The central goes.
    bluez.changeLocked(kCentral, "org.bluez.Device1", {{QStringLiteral("Connected"), false}});
    CHECK(waitFor([&] { return disconnected == 1; }));
    CHECK(peripheral->state() == QLowEnergyController::UnconnectedState);

    // Advertising again, then stopping.
    peripheral->startAdvertising(parameters, advertising);
    CHECK(waitFor([&] { return peripheral->state() == QLowEnergyController::AdvertisingState; }));
    peripheral->stopAdvertising();
    CHECK(peripheral->state() == QLowEnergyController::UnconnectedState);
    service.reset();
    peripheral.reset();
    CHECK(waitFor([&] { return bluez.called(QStringLiteral("hci0.UnregisterApplication")); }));
}

#endif // NT_DBUS_DAEMON

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
#ifdef NT_DBUS_DAEMON
    Bus bus;
    const QString address = bus.start();
    if (address.isEmpty()) {
        std::printf("SKIP: dbus-daemon did not start\n");
        return 0;
    }
    // Nt Bluetooth talks to BlueZ on the system bus, which is this private one, before anything uses it.
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", address.toUtf8());
    NtBluez::registerTypes();
    testWithoutDaemon();

    QThread thread;
    thread.start();
    FakeBluez bluez(QDBusConnection::connectToBus(address, QStringLiteral("bluez")));
    bluez.objects.insert(QDBusObjectPath(kAdapter), adapterObject());
    bluez.objects.insert(QDBusObjectPath(kPhone), phoneObject());
    bluez.moveToThread(&thread);
    CHECK(bluez.bus.registerVirtualObject(QStringLiteral("/"), &bluez, QDBusConnection::SubPath));
    CHECK(bluez.bus.registerService(QLatin1String(NtBluez::service)));
    // The daemon appears after the first look: Nt Bluetooth picks its objects up then.
    CHECK(waitFor([] { return QBluetoothLocalDevice().isValid(); }));
    if (g_failures == 0) {
        testLocalDevice(bluez);
        testDeviceDiscovery(bluez);
        testServiceDiscovery();
        testCentral(bluez);
        testPeripheral(bluez);
    }
    bluez.bus.unregisterObject(QStringLiteral("/"));
    thread.quit();
    thread.wait();
#else
    std::printf("SKIP: built without dbus-daemon\n");
#endif
    if (g_failures == 0)
        std::printf("All Nt Bluetooth BlueZ tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
