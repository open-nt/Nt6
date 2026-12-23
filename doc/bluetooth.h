// MIT License - see LICENSE
//
// Overview page about Nt Bluetooth for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page nt-bluetooth.html
    \title Using Nt Bluetooth
    \ingroup guides
    \brief How to find Bluetooth devices and use their services, with BlueZ on Linux and android.bluetooth on
    Android.

    Nt Bluetooth has the API of Qt Bluetooth. Everywhere it supports, it finds Bluetooth Low Energy devices nearby,
    connects to one, lists its GATT services, and reads, writes and watches their characteristics. On Linux it also
    finds Bluetooth Classic devices and their services, talks to them over RFCOMM and L2CAP sockets, manages the
    local adapter, and offers GATT services of its own in the Low Energy peripheral role. It depends on Nt Core and
    Nt Network, and on Linux on Nt D-Bus:

    \code
    find_package(Nt6 REQUIRED)
    add_executable(sensor main.cpp)
    target_link_libraries(sensor PRIVATE Nt::Bluetooth)
    \endcode

    A project written for Qt links with \c Qt6::Bluetooth and finds it with
    \c{find_package(Qt6 COMPONENTS Bluetooth)}, as with Qt.

    \section1 Finding devices

    QBluetoothDeviceDiscoveryAgent scans for lowEnergyDiscoveryTimeout() milliseconds and reports each device with
    deviceDiscovered(), and again with deviceUpdated() when its signal strength changes:

    \code
    auto *agent = new QBluetoothDeviceDiscoveryAgent(this);
    agent->setLowEnergyDiscoveryTimeout(10000);
    connect(agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, [](const QBluetoothDeviceInfo &info) {
        qDebug() << info.name() << info.address().toString() << info.rssi() << info.serviceUuids();
    });
    connect(agent, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this,
            [agent](QBluetoothDeviceDiscoveryAgent::Error) { qWarning() << agent->errorString(); });
    agent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    \endcode

    Nt never turns Bluetooth on: when it is off, the scan fails with PoweredOffError, and the application asks the
    user to turn it on. On Linux, start(QBluetoothDeviceDiscoveryAgent::ClassicMethod) finds Bluetooth Classic
    devices too, and QBluetoothLocalDevice can power the adapter on and pair devices.

    \section1 Talking to a device

    QLowEnergyController connects to a device and lists its services; QLowEnergyService finds the characteristics
    of one. Many serial adapters, such as the OBD-II adapters for cars, have one service with a characteristic that
    notifies what the adapter sends and another that takes what is sent to it:

    \code
    QLowEnergyController *controller = QLowEnergyController::createCentral(info, this);
    connect(controller, &QLowEnergyController::connected, controller, &QLowEnergyController::discoverServices);
    connect(controller, &QLowEnergyController::discoveryFinished, this, [this, controller] {
        QLowEnergyService *service = controller->createServiceObject(QBluetoothUuid(quint16(0xFFF0)), this);
        connect(service, &QLowEnergyService::stateChanged, this, [service](QLowEnergyService::ServiceState s) {
            if (s != QLowEnergyService::RemoteServiceDiscovered)
                return;
            const QLowEnergyCharacteristic rx = service->characteristic(QBluetoothUuid(quint16(0xFFF1)));
            service->writeDescriptor(rx.clientCharacteristicConfiguration(),
                                     QLowEnergyCharacteristic::CCCDEnableNotification);
            const QLowEnergyCharacteristic tx = service->characteristic(QBluetoothUuid(quint16(0xFFF2)));
            service->writeCharacteristic(tx, "ATZ\r", QLowEnergyService::WriteWithoutResponse);
        });
        connect(service, &QLowEnergyService::characteristicChanged, this,
                [](const QLowEnergyCharacteristic &, const QByteArray &value) { qDebug() << value; });
        service->discoverDetails();
    });
    controller->connectToDevice();
    \endcode

    A write without response carries at most QLowEnergyController::mtu() - 3 bytes (20 bytes until the platform
    agrees a larger MTU), so longer data is sent in pieces.

    \section1 A serial port over RFCOMM (Linux)

    \code
    auto *socket = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(socket, &QBluetoothSocket::connected, this, [socket] { socket->write("hello\r\n"); });
    connect(socket, &QIODevice::readyRead, this, [socket] { qDebug() << socket->readAll(); });
    socket->connectToService(QBluetoothAddress("00:11:22:33:44:55"),
                             QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    \endcode

    connectToService() with a UUID asks the device's SDP server for the channel first; Nt has its own SDP client,
    over the kernel's L2CAP sockets, so it needs neither libbluetooth nor its headers. The other end is a
    QBluetoothServer, which registers its service with BlueZ so that other devices find it:

    \code
    auto *server = new QBluetoothServer(QBluetoothServiceInfo::RfcommProtocol, this);
    const QBluetoothServiceInfo info =
        server->listen(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort), "Nt console");
    connect(server, &QBluetoothServer::newConnection, this, [server] {
        QBluetoothSocket *client = server->nextPendingConnection();
        client->write("welcome\r\n");
    });
    \endcode

    QBluetoothServiceDiscoveryAgent lists the services of nearby devices, as QBluetoothServiceInfo records.

    \section1 Offering services: the peripheral role (Linux)

    A controller made with QLowEnergyController::createPeripheral() offers services described with
    QLowEnergyServiceData, and advertises them; BlueZ 5.48 or later is needed:

    \code
    QLowEnergyCharacteristicData level;
    level.setUuid(QBluetoothUuid::CharacteristicType::BatteryLevel);
    level.setValue(QByteArray(1, 80));
    level.setProperties(QLowEnergyCharacteristic::Read | QLowEnergyCharacteristic::Notify);
    QLowEnergyServiceData battery;
    battery.setUuid(QBluetoothUuid::ServiceClassUuid::BatteryService);
    battery.addCharacteristic(level);

    QLowEnergyController *peripheral = QLowEnergyController::createPeripheral(this);
    QLowEnergyService *service = peripheral->addService(battery, this);
    QLowEnergyAdvertisingData data;
    data.setLocalName(QStringLiteral("Nt sensor"));
    data.setServices({battery.uuid()});
    peripheral->startAdvertising(QLowEnergyAdvertisingParameters(), data);
    // Later: a new value, which a central that asked for notifications gets.
    service->writeCharacteristic(service->characteristic(level.uuid()), QByteArray(1, 79));
    \endcode

    \section1 Platforms

    \table
    \header \li Platform \li How \li Notes
    \row \li Linux \li BlueZ 5 over the system D-Bus (\c org.bluez), and the kernel's Bluetooth sockets
         \li Everything above. The BlueZ daemon must run (\c{sudo apt install bluez} on Debian and Ubuntu) and the
             user must be allowed to use it (usually the case for the desktop user). Pairing asks the user through
             BlueZ's pairing agent, which the desktop's Bluetooth settings provide; without a desktop, pair with
             \c bluetoothctl first. Without the daemon or an adapter the classes report
             InvalidBluetoothAdapterError; the daemon may come later.
    \row \li Android \li \c android.bluetooth through \c org.nt.NtActivity
         \li Bluetooth Low Energy in the central role. The application declares \c BLUETOOTH_SCAN and
             \c BLUETOOTH_CONNECT (Android 12 and later) or \c ACCESS_FINE_LOCATION (earlier versions) and asks for
             QBluetoothPermission before scanning. A connection asks for an MTU of 247. QBluetoothSocket connects
             over RFCOMM as a client, to a paired device: by UUID through the device's service record, by channel
             through a hidden method of \c BluetoothDevice that some phones refuse. The rest of Bluetooth Classic
             and the peripheral role report that the platform is not supported.
    \row \li Others \li none
         \li Scans fail with UnsupportedPlatformError; connections with InvalidBluetoothAdapterError, advertising
             with AdvertisingError, and sockets with UnsupportedProtocolError.
    \endtable

    \section1 Differences from Qt

    \list
    \li Bluetooth Classic, QBluetoothLocalDevice and the peripheral role are on Linux only.
    \li On BlueZ there is no connection update for Low Energy, the signal strength of a connected device is the one
        last seen during a discovery, and advertising takes no raw data.
    \li On Linux, BlueZ handles the client characteristic configuration descriptor itself; Nt adds one to each
        characteristic that can notify or indicate, so the code that writes it works on every platform.
    \li Values are not read during service discovery: QLowEnergyCharacteristic::value() is empty until a read,
        write or notification.
    \endlist

    \section1 How it is tested

    The tests need no radio. The value classes are tested on their own; QBluetoothSocket is tested on socket pairs,
    and SDP on its bytes; discovery, the local device, service registration and Low Energy in both roles are tested
    against stand-ins for BlueZ on a private D-Bus bus.

    \sa QBluetoothDeviceDiscoveryAgent, QLowEnergyController, QLowEnergyService, QBluetoothSocket
*/
