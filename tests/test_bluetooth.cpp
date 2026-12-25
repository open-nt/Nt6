// MIT License - see LICENSE
//
// Nt Bluetooth against a fake BlueZ: a QDBusVirtualObject that owns org.bluez on a private dbus-daemon, which the
// test makes the system bus with DBUS_SYSTEM_BUS_ADDRESS. The device is made up (00:00:00:00:00:01) and acts like
// a Bluetooth Low Energy serial adapter: service FFF0, notify characteristic FFF1, write characteristic FFF2.

#include <QtBluetooth/QtBluetooth>
#include <QtCore>
#include <QtDBus/QtDBus>
#include <QTest>

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using Interfaces = QMap<QString, QVariantMap>;
using Objects = QMap<QDBusObjectPath, Interfaces>;

static bool waitFor(const std::function<bool()> &done, int ms = 5000) { return QTest::qWaitFor(done, ms); }

// ---- the value classes ----------------------------------------------------------------------

static void testValues() {
    const QBluetoothAddress a(QStringLiteral("00:00:00:00:00:01"));
    CHECK(!a.isNull());
    CHECK(a.toUInt64() == 1);
    CHECK(a.toString() == QStringLiteral("00:00:00:00:00:01"));
    CHECK(QBluetoothAddress(Q_UINT64_C(0xA1B2C3D4E5F6)).toString() == QStringLiteral("A1:B2:C3:D4:E5:F6"));
    CHECK(QBluetoothAddress(QStringLiteral("a1:b2:c3:d4:e5:f6")) == QBluetoothAddress(Q_UINT64_C(0xA1B2C3D4E5F6)));
    CHECK(QBluetoothAddress(QStringLiteral("not an address")).isNull());
    CHECK(QBluetoothAddress().isNull());

    const QBluetoothUuid fff0(quint16(0xFFF0));
    CHECK(fff0.toString(QUuid::WithoutBraces) == QStringLiteral("0000fff0-0000-1000-8000-00805f9b34fb"));
    bool ok = false;
    CHECK(fff0.toUInt16(&ok) == 0xFFF0 && ok);
    CHECK(fff0.minimumSize() == 2);
    CHECK(QBluetoothUuid(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e")).minimumSize() == 16);
    QBluetoothUuid(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e")).toUInt16(&ok);
    CHECK(!ok);
    CHECK(QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration) ==
          QBluetoothUuid(quint16(0x2902)));
    CHECK(!QBluetoothUuid::descriptorToString(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration)
               .isEmpty());

    QBluetoothDeviceInfo info(a, QStringLiteral("OBDII"), 0);
    CHECK(info.isValid() && info.name() == QStringLiteral("OBDII") && info.address() == a);
    info.setRssi(-60);
    CHECK(info.rssi() == -60);
    CHECK(!QBluetoothDeviceInfo().isValid());

    CHECK(QLowEnergyCharacteristic::CCCDEnableNotification == QByteArray::fromHex("0100"));
    CHECK(!QLowEnergyCharacteristic().isValid());
    CHECK(!QLowEnergyDescriptor().isValid());
}

// ---- a private bus --------------------------------------------------------------------------

struct Bus {
    QProcess daemon;
    QString address;
    QTemporaryDir dir;

    bool start() {
#ifndef NT_DBUS_DAEMON
        return false;
#else
        if (!dir.isValid())
            return false;
        const QString config = dir.path() + "/bus.conf";
        QFile f(config);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        f.write(QStringLiteral("<busconfig><type>system</type><listen>unix:dir=%1</listen>"
                               "<auth>EXTERNAL</auth><policy context=\"default\">"
                               "<allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/>"
                               "<allow own=\"*\"/></policy></busconfig>")
                    .arg(dir.path())
                    .toUtf8());
        f.close();
        daemon.start(QStringLiteral(NT_DBUS_DAEMON), {QStringLiteral("--config-file=") + config,
                                                      QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        if (!daemon.waitForStarted(5000))
            return false;
        while (!daemon.canReadLine())
            if (!daemon.waitForReadyRead(5000))
                return false;
        address = QString::fromUtf8(daemon.readLine().trimmed());
        return !address.isEmpty();
#endif
    }
    ~Bus() {
        if (daemon.state() != QProcess::NotRunning) {
            daemon.kill();
            daemon.waitForFinished(5000);
        }
    }
};

// ---- the fake BlueZ ---------------------------------------------------------------------------

static const QString kAdapterPath = QStringLiteral("/org/bluez/hci0");
static const QString kDevicePath = QStringLiteral("/org/bluez/hci0/dev_00_00_00_00_00_01");
static const QString kServicePath = kDevicePath + QStringLiteral("/service0010");
static const QString kRxPath = kServicePath + QStringLiteral("/char0011");
static const QString kRxDescPath = kRxPath + QStringLiteral("/desc0013");
static const QString kTxPath = kServicePath + QStringLiteral("/char0014");

static QString uuid16(quint16 u) { return QBluetoothUuid(u).toString(QUuid::WithoutBraces); }

class FakeBluez : public QDBusVirtualObject {
public:
    explicit FakeBluez(QDBusConnection connection) : m_bus(connection) {}

    bool powered = true;
    bool deviceKnown = false; // the device appears during a scan
    bool connected = false;
    bool notifying = false;
    bool discovering = false;
    QList<QByteArray> written;
    QList<QString> writeTypes;

    QString introspect(const QString &) const override { return {}; }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override {
        const QString member = message.member();
        const QString path = message.path();
        const QList<QVariant> args = message.arguments();
        if (member == QLatin1StringView("GetManagedObjects")) {
            connection.send(message.createReply({QVariant::fromValue(objects())}));
            return true;
        }
        if (path == kAdapterPath && member == QLatin1StringView("SetDiscoveryFilter")) {
            const QVariantMap filter = qdbus_cast<QVariantMap>(args.value(0));
            m_filterTransport = filter.value(QStringLiteral("Transport")).toString();
            connection.send(message.createReply());
            return true;
        }
        if (path == kAdapterPath && member == QLatin1StringView("StartDiscovery")) {
            if (!powered) {
                connection.send(message.createErrorReply(QStringLiteral("org.bluez.Error.NotReady"),
                                                         QStringLiteral("Resource Not Ready")));
                return true;
            }
            discovering = true;
            connection.send(message.createReply());
            QTimer::singleShot(20, [this] {
                deviceKnown = true;
                QDBusMessage added = QDBusMessage::createSignal(QStringLiteral("/"),
                                                                QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                                                                QStringLiteral("InterfacesAdded"));
                Interfaces interfaces;
                interfaces.insert(QStringLiteral("org.bluez.Device1"), device());
                added << QVariant::fromValue(QDBusObjectPath(kDevicePath)) << QVariant::fromValue(interfaces);
                m_bus.send(added);
                QTimer::singleShot(20, [this] {
                    changed(kDevicePath, QStringLiteral("org.bluez.Device1"),
                            {{QStringLiteral("RSSI"), QVariant::fromValue(short(-55))}});
                });
            });
            return true;
        }
        if (path == kAdapterPath && member == QLatin1StringView("StopDiscovery")) {
            discovering = false;
            connection.send(message.createReply());
            return true;
        }
        if (path == kDevicePath && member == QLatin1StringView("Connect")) {
            connected = true;
            connection.send(message.createReply());
            QTimer::singleShot(30, [this] {
                changed(kDevicePath, QStringLiteral("org.bluez.Device1"), {{QStringLiteral("ServicesResolved"), true}});
            });
            return true;
        }
        if (path == kDevicePath && member == QLatin1StringView("Disconnect")) {
            connection.send(message.createReply());
            QTimer::singleShot(10, [this] { drop(); });
            return true;
        }
        if (path == kRxPath &&
            (member == QLatin1StringView("StartNotify") || member == QLatin1StringView("StopNotify"))) {
            notifying = member == QLatin1StringView("StartNotify");
            connection.send(message.createReply());
            return true;
        }
        if (path == kTxPath && member == QLatin1StringView("WriteValue")) {
            const QByteArray value = args.value(0).toByteArray();
            const QVariantMap options = qdbus_cast<QVariantMap>(args.value(1));
            if (value == "FAIL") {
                connection.send(message.createErrorReply(QStringLiteral("org.bluez.Error.Failed"),
                                                         QStringLiteral("Operation failed")));
                return true;
            }
            written.append(value);
            writeTypes.append(options.value(QStringLiteral("type")).toString());
            connection.send(message.createReply());
            if (value == "ATZ\r" && notifying)
                QTimer::singleShot(10, [this] {
                    changed(kRxPath, QStringLiteral("org.bluez.GattCharacteristic1"),
                            {{QStringLiteral("Value"), QByteArray("ELM327 v1.5\r\r>")}});
                });
            return true;
        }
        if (path == kTxPath && member == QLatin1StringView("ReadValue")) {
            connection.send(message.createReply(QVariant(QByteArray("last"))));
            // BlueZ updates Value after a read: that is not a notification.
            QTimer::singleShot(5, [this] {
                changed(kTxPath, QStringLiteral("org.bluez.GattCharacteristic1"),
                        {{QStringLiteral("Value"), QByteArray("last")}});
            });
            return true;
        }
        if (path == kRxDescPath && member == QLatin1StringView("ReadValue")) {
            connection.send(message.createReply(QVariant(QByteArray("rx"))));
            return true;
        }
        return false;
    }

    QString filterTransport() const { return m_filterTransport; }

    // The device goes out of range.
    void drop() {
        connected = false;
        notifying = false;
        changed(kDevicePath, QStringLiteral("org.bluez.Device1"),
                {{QStringLiteral("Connected"), false}, {QStringLiteral("ServicesResolved"), false}});
    }

private:
    QVariantMap device() const {
        QVariantMap d;
        d.insert(QStringLiteral("Address"), QStringLiteral("00:00:00:00:00:01"));
        d.insert(QStringLiteral("Name"), QStringLiteral("OBDII"));
        d.insert(QStringLiteral("Alias"), QStringLiteral("OBDII"));
        d.insert(QStringLiteral("RSSI"), QVariant::fromValue(short(-60)));
        d.insert(QStringLiteral("UUIDs"), QStringList{uuid16(0xFFF0)});
        d.insert(QStringLiteral("Connected"), connected);
        d.insert(QStringLiteral("ServicesResolved"), connected);
        d.insert(QStringLiteral("Adapter"), QVariant::fromValue(QDBusObjectPath(kAdapterPath)));
        return d;
    }

    Objects objects() const {
        Objects o;
        Interfaces adapter;
        adapter.insert(
            QStringLiteral("org.bluez.Adapter1"),
            {{QStringLiteral("Address"), QStringLiteral("00:00:00:00:00:00")}, {QStringLiteral("Powered"), powered}});
        o.insert(QDBusObjectPath(kAdapterPath), adapter);
        if (!deviceKnown)
            return o;
        o.insert(QDBusObjectPath(kDevicePath), {{QStringLiteral("org.bluez.Device1"), device()}});
        if (!connected)
            return o;
        o.insert(QDBusObjectPath(kServicePath),
                 {{QStringLiteral("org.bluez.GattService1"),
                   {{QStringLiteral("UUID"), uuid16(0xFFF0)},
                    {QStringLiteral("Primary"), true},
                    {QStringLiteral("Device"), QVariant::fromValue(QDBusObjectPath(kDevicePath))}}}});
        o.insert(QDBusObjectPath(kRxPath),
                 {{QStringLiteral("org.bluez.GattCharacteristic1"),
                   {{QStringLiteral("UUID"), uuid16(0xFFF1)},
                    {QStringLiteral("Service"), QVariant::fromValue(QDBusObjectPath(kServicePath))},
                    {QStringLiteral("Flags"), QStringList{QStringLiteral("notify")}},
                    {QStringLiteral("Notifying"), notifying},
                    {QStringLiteral("MTU"), 185},
                    {QStringLiteral("Value"), QByteArray()}}}});
        o.insert(QDBusObjectPath(kRxDescPath),
                 {{QStringLiteral("org.bluez.GattDescriptor1"),
                   {{QStringLiteral("UUID"), uuid16(0x2901)},
                    {QStringLiteral("Characteristic"), QVariant::fromValue(QDBusObjectPath(kRxPath))},
                    {QStringLiteral("Value"), QByteArray()}}}});
        o.insert(QDBusObjectPath(kTxPath),
                 {{QStringLiteral("org.bluez.GattCharacteristic1"),
                   {{QStringLiteral("UUID"), uuid16(0xFFF2)},
                    {QStringLiteral("Service"), QVariant::fromValue(QDBusObjectPath(kServicePath))},
                    {QStringLiteral("Flags"), QStringList{QStringLiteral("read"), QStringLiteral("write"),
                                                          QStringLiteral("write-without-response")}},
                    {QStringLiteral("MTU"), 185},
                    {QStringLiteral("Value"), QByteArray()}}}});
        return o;
    }

    void changed(const QString &path, const QString &interface, const QVariantMap &values) {
        QDBusMessage signal = QDBusMessage::createSignal(path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                         QStringLiteral("PropertiesChanged"));
        signal << interface << values << QStringList();
        m_bus.send(signal);
    }

    QDBusConnection m_bus;
    QString m_filterTransport;
};

// ---- scanning and the GATT client against it ------------------------------------------------------

static void testScan(FakeBluez &bluez) {
    QBluetoothDeviceDiscoveryAgent agent;
    CHECK(QBluetoothDeviceDiscoveryAgent::supportedDiscoveryMethods() ==
          (QBluetoothDeviceDiscoveryAgent::LowEnergyMethod | QBluetoothDeviceDiscoveryAgent::ClassicMethod));
    agent.setLowEnergyDiscoveryTimeout(400);
    CHECK(agent.lowEnergyDiscoveryTimeout() == 400);
    QList<QBluetoothDeviceInfo> found;
    int updates = 0;
    bool finished = false;
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered,
                     [&](const QBluetoothDeviceInfo &info) { found.append(info); });
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::deviceUpdated,
                     [&](const QBluetoothDeviceInfo &, QBluetoothDeviceInfo::Fields fields) {
                         if (fields & QBluetoothDeviceInfo::Field::RSSI)
                             ++updates;
                     });
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::finished, [&] { finished = true; });
    agent.start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    CHECK(agent.isActive());
    CHECK(waitFor([&] { return finished; }));
    CHECK(!agent.isActive());
    CHECK(agent.error() == QBluetoothDeviceDiscoveryAgent::NoError);
    CHECK(bluez.filterTransport() == QStringLiteral("le"));
    // Stopped when the time was up. BlueZ gets the call after finished(): it is sent, and not waited for.
    CHECK(waitFor([&] { return !bluez.discovering; }));
    CHECK(found.size() == 1);
    if (!found.isEmpty()) {
        const QBluetoothDeviceInfo &info = found.first();
        CHECK(info.address() == QBluetoothAddress(QStringLiteral("00:00:00:00:00:01")));
        CHECK(info.name() == QStringLiteral("OBDII"));
        CHECK(info.rssi() == -60);
        CHECK(info.serviceUuids().contains(QBluetoothUuid(quint16(0xFFF0))));
        CHECK(info.coreConfigurations() & QBluetoothDeviceInfo::LowEnergyCoreConfiguration);
    }
    CHECK(updates == 1);
    CHECK(agent.discoveredDevices().size() == 1 && agent.discoveredDevices().value(0).rssi() == -55);

    // Bluetooth Classic asks BlueZ for BR/EDR, both methods for either; no method is not a scan.
    QBluetoothDeviceDiscoveryAgent::Error error = QBluetoothDeviceDiscoveryAgent::NoError;
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::errorOccurred,
                     [&](QBluetoothDeviceDiscoveryAgent::Error e) { error = e; });
    agent.start(QBluetoothDeviceDiscoveryAgent::ClassicMethod);
    CHECK(waitFor([&] { return bluez.discovering; }));
    CHECK(bluez.filterTransport() == QStringLiteral("bredr"));
    agent.stop();
    CHECK(waitFor([&] { return !bluez.discovering; }));
    agent.start();
    CHECK(waitFor([&] { return bluez.discovering; }));
    CHECK(bluez.filterTransport() == QStringLiteral("auto"));
    agent.stop();
    CHECK(waitFor([&] { return !bluez.discovering; }));
    agent.start(QBluetoothDeviceDiscoveryAgent::NoMethod);
    CHECK(error == QBluetoothDeviceDiscoveryAgent::UnsupportedDiscoveryMethod && !agent.isActive());

    // Bluetooth off: the agent says so and does not turn it on.
    bluez.powered = false;
    error = QBluetoothDeviceDiscoveryAgent::NoError;
    agent.start();
    CHECK(waitFor([&] { return error != QBluetoothDeviceDiscoveryAgent::NoError; }));
    CHECK(error == QBluetoothDeviceDiscoveryAgent::PoweredOffError);
    CHECK(!agent.errorString().isEmpty());
    CHECK(!bluez.powered);
    bluez.powered = true;

    // stop() cancels.
    bool canceled = false;
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::canceled, [&] { canceled = true; });
    agent.setLowEnergyDiscoveryTimeout(0);
    agent.start();
    CHECK(waitFor([&] { return bluez.discovering; }));
    agent.stop();
    CHECK(canceled && !agent.isActive());
    CHECK(waitFor([&] { return !bluez.discovering; }));
}

static void testCentral(FakeBluez &bluez) {
    const QBluetoothDeviceInfo info(QBluetoothAddress(QStringLiteral("00:00:00:00:00:01")), QStringLiteral("OBDII"), 0);
    std::unique_ptr<QLowEnergyController> controller(QLowEnergyController::createCentral(info));
    CHECK(controller->role() == QLowEnergyController::CentralRole);
    CHECK(controller->remoteAddress() == info.address());
    CHECK(controller->state() == QLowEnergyController::UnconnectedState);
    CHECK(controller->mtu() == 23);
    bool isConnected = false;
    bool discovered = false;
    bool isDisconnected = false;
    QList<QBluetoothUuid> seen;
    QObject::connect(controller.get(), &QLowEnergyController::connected, [&] { isConnected = true; });
    QObject::connect(controller.get(), &QLowEnergyController::disconnected, [&] { isDisconnected = true; });
    QObject::connect(controller.get(), &QLowEnergyController::serviceDiscovered,
                     [&](const QBluetoothUuid &u) { seen.append(u); });
    QObject::connect(controller.get(), &QLowEnergyController::discoveryFinished, [&] { discovered = true; });

    controller->connectToDevice();
    CHECK(controller->state() == QLowEnergyController::ConnectingState);
    CHECK(waitFor([&] { return isConnected; }));
    CHECK(controller->state() == QLowEnergyController::ConnectedState && bluez.connected);
    CHECK(controller->createServiceObject(QBluetoothUuid(quint16(0xFFF0))) == nullptr); // not discovered yet
    controller->discoverServices();
    CHECK(waitFor([&] { return discovered; }));
    CHECK(controller->state() == QLowEnergyController::DiscoveredState);
    CHECK(seen == QList<QBluetoothUuid>{QBluetoothUuid(quint16(0xFFF0))});
    CHECK(controller->services() == seen);
    CHECK(controller->createServiceObject(QBluetoothUuid(quint16(0x180F))) == nullptr);

    std::unique_ptr<QLowEnergyService> service(controller->createServiceObject(QBluetoothUuid(quint16(0xFFF0))));
    CHECK(service != nullptr);
    if (!service)
        return;
    CHECK(service->state() == QLowEnergyService::RemoteService);
    CHECK(service->type() & QLowEnergyService::PrimaryService);
    CHECK(service->characteristics().isEmpty());
    int mtuChanges = 0;
    QObject::connect(controller.get(), &QLowEnergyController::mtuChanged, [&](int) { ++mtuChanges; });
    service->discoverDetails();
    CHECK(service->state() == QLowEnergyService::RemoteServiceDiscovering);
    CHECK(waitFor([&] { return service->state() == QLowEnergyService::RemoteServiceDiscovered; }));
    CHECK(controller->mtu() == 185 && mtuChanges == 1);
    CHECK(service->characteristics().size() == 2);

    const QLowEnergyCharacteristic rx = service->characteristic(QBluetoothUuid(quint16(0xFFF1)));
    const QLowEnergyCharacteristic tx = service->characteristic(QBluetoothUuid(quint16(0xFFF2)));
    CHECK(rx.isValid() && tx.isValid());
    CHECK(rx.properties() == QLowEnergyCharacteristic::Notify);
    CHECK(tx.properties() == (QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Write |
                              QLowEnergyCharacteristic::WriteNoResponse));
    CHECK(service->contains(rx) && service->contains(tx));
    CHECK(!service->characteristic(QBluetoothUuid(quint16(0xFFF3))).isValid());
    // The description BlueZ lists, and the client configuration Nt adds (BlueZ keeps that one to itself).
    CHECK(rx.descriptors().size() == 2);
    const QLowEnergyDescriptor description = rx.descriptor(QBluetoothUuid(quint16(0x2901)));
    const QLowEnergyDescriptor cccd = rx.clientCharacteristicConfiguration();
    CHECK(description.isValid() && cccd.isValid());
    CHECK(cccd.type() == QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
    CHECK(cccd.value() == QLowEnergyCharacteristic::CCCDDisable);
    CHECK(!tx.clientCharacteristicConfiguration().isValid());
    CHECK(service->contains(cccd));

    QList<QByteArray> changes;
    QList<QByteArray> written;
    QList<QByteArray> read;
    QList<QByteArray> descriptorsWritten;
    QList<QByteArray> descriptorsRead;
    QList<QLowEnergyService::ServiceError> errors;
    QObject::connect(service.get(), &QLowEnergyService::characteristicChanged,
                     [&](const QLowEnergyCharacteristic &c, const QByteArray &v) {
                         CHECK(c == rx);
                         changes.append(v);
                     });
    QObject::connect(service.get(), &QLowEnergyService::characteristicWritten,
                     [&](const QLowEnergyCharacteristic &, const QByteArray &v) { written.append(v); });
    QObject::connect(service.get(), &QLowEnergyService::characteristicRead,
                     [&](const QLowEnergyCharacteristic &, const QByteArray &v) { read.append(v); });
    QObject::connect(service.get(), &QLowEnergyService::descriptorWritten,
                     [&](const QLowEnergyDescriptor &d, const QByteArray &v) {
                         CHECK(d == cccd);
                         descriptorsWritten.append(v);
                     });
    QObject::connect(service.get(), &QLowEnergyService::descriptorRead,
                     [&](const QLowEnergyDescriptor &, const QByteArray &v) { descriptorsRead.append(v); });
    QObject::connect(service.get(), &QLowEnergyService::errorOccurred,
                     [&](QLowEnergyService::ServiceError e) { errors.append(e); });

    // Notifications on: writing the client configuration starts them.
    service->writeDescriptor(cccd, QLowEnergyCharacteristic::CCCDEnableNotification);
    CHECK(waitFor([&] { return !descriptorsWritten.isEmpty(); }));
    CHECK(bluez.notifying);
    CHECK(cccd.value() == QLowEnergyCharacteristic::CCCDEnableNotification);

    // A command without response, and the adapter's answer as a notification.
    service->writeCharacteristic(tx, QByteArray("ATZ\r"), QLowEnergyService::WriteWithoutResponse);
    CHECK(waitFor([&] { return !changes.isEmpty(); }));
    CHECK(changes.value(0) == QByteArray("ELM327 v1.5\r\r>"));
    CHECK(rx.value() == QByteArray("ELM327 v1.5\r\r>"));
    CHECK(bluez.written.value(0) == QByteArray("ATZ\r") && bluez.writeTypes.value(0) == QStringLiteral("command"));
    CHECK(written.isEmpty()); // no characteristicWritten() without a response

    service->writeCharacteristic(tx, QByteArray("ATE0\r"));
    CHECK(waitFor([&] { return !written.isEmpty(); }));
    CHECK(written.value(0) == QByteArray("ATE0\r") && bluez.writeTypes.value(1) == QStringLiteral("request"));

    // A read; the Value that BlueZ updates after it is not a notification.
    service->readCharacteristic(tx);
    CHECK(waitFor([&] { return !read.isEmpty(); }));
    CHECK(read.value(0) == QByteArray("last") && tx.value() == QByteArray("last"));
    service->readDescriptor(description);
    CHECK(waitFor([&] { return !descriptorsRead.isEmpty(); }));
    CHECK(descriptorsRead.value(0) == QByteArray("rx") && description.value() == QByteArray("rx"));
    QTest::qWait(50);
    CHECK(changes.size() == 1);

    // Failures.
    service->writeCharacteristic(tx, QByteArray("FAIL"));
    CHECK(waitFor([&] { return !errors.isEmpty(); }));
    CHECK(errors.value(0) == QLowEnergyService::CharacteristicWriteError);
    service->writeCharacteristic(QLowEnergyCharacteristic(), QByteArray("x"));
    CHECK(errors.value(1) == QLowEnergyService::OperationError);

    // Notifications off.
    service->writeDescriptor(cccd, QLowEnergyCharacteristic::CCCDDisable);
    CHECK(waitFor([&] { return descriptorsWritten.size() == 2; }));
    CHECK(!bluez.notifying);

    // Disconnect: the service becomes invalid.
    controller->disconnectFromDevice();
    CHECK(controller->state() == QLowEnergyController::ClosingState);
    CHECK(waitFor([&] { return isDisconnected; }));
    CHECK(controller->state() == QLowEnergyController::UnconnectedState);
    CHECK(service->state() == QLowEnergyService::InvalidService);
    CHECK(!rx.isValid());

    // Connect again; the device goes out of range.
    isConnected = false;
    isDisconnected = false;
    controller->connectToDevice();
    CHECK(waitFor([&] { return isConnected; }));
    bluez.drop();
    CHECK(waitFor([&] { return isDisconnected; }));
    CHECK(controller->state() == QLowEnergyController::UnconnectedState);

    // A device BlueZ does not know.
    const QBluetoothDeviceInfo stranger(QBluetoothAddress(QStringLiteral("00:00:00:00:00:02")), QString(), 0);
    std::unique_ptr<QLowEnergyController> other(QLowEnergyController::createCentral(stranger));
    QLowEnergyController::Error error = QLowEnergyController::NoError;
    QObject::connect(other.get(), &QLowEnergyController::errorOccurred,
                     [&](QLowEnergyController::Error e) { error = e; });
    other->connectToDevice();
    CHECK(waitFor([&] { return error != QLowEnergyController::NoError; }));
    CHECK(error == QLowEnergyController::UnknownRemoteDeviceError);
    CHECK(other->state() == QLowEnergyController::UnconnectedState && !other->errorString().isEmpty());

    // The controller goes first: its services become invalid without a crash.
    controller->connectToDevice();
    discovered = false;
    CHECK(waitFor([&] { return controller->state() == QLowEnergyController::ConnectedState; }));
    controller->discoverServices();
    CHECK(waitFor([&] { return discovered; }));
    std::unique_ptr<QLowEnergyService> orphan(controller->createServiceObject(QBluetoothUuid(quint16(0xFFF0))));
    controller.reset();
    CHECK(orphan && orphan->state() == QLowEnergyService::InvalidService);
    if (orphan)
        orphan->discoverDetails();
}

static void testNoBluez() {
    // No org.bluez on the bus.
    QBluetoothDeviceDiscoveryAgent agent;
    QBluetoothDeviceDiscoveryAgent::Error error = QBluetoothDeviceDiscoveryAgent::NoError;
    QObject::connect(&agent, &QBluetoothDeviceDiscoveryAgent::errorOccurred,
                     [&](QBluetoothDeviceDiscoveryAgent::Error e) { error = e; });
    agent.start();
    CHECK(waitFor([&] { return error != QBluetoothDeviceDiscoveryAgent::NoError; }));
    CHECK(error == QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError);
}

int main(int argc, char **argv) {
    Bus bus;
    const bool haveBus = bus.start();
    if (haveBus)
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", bus.address.toUtf8());
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<Objects>();
    testValues();
    if (haveBus) {
        testNoBluez();
        QDBusConnection server = QDBusConnection::connectToBus(bus.address, QStringLiteral("bluez"));
        CHECK(server.isConnected());
        CHECK(server.registerService(QStringLiteral("org.bluez")));
        FakeBluez bluez(server);
        CHECK(server.registerVirtualObject(QStringLiteral("/"), &bluez, QDBusConnection::SubPath));
        testScan(bluez);
        testCentral(bluez);
    } else {
        std::printf("SKIP the tests that need dbus-daemon\n");
    }
    if (g_failures == 0)
        std::printf("All Bluetooth tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
