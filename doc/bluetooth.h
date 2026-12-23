// MIT License - see LICENSE
//
// Overview page about Nt Bluetooth for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page nt-bluetooth.html
    \title Using Nt Bluetooth
    \ingroup guides
    \brief How to find Bluetooth Low Energy devices and use their GATT services, and connect to Bluetooth Classic
    serial ports, with BlueZ on Linux and android.bluetooth on Android.

    Nt Bluetooth is the Bluetooth Low Energy part of Qt Bluetooth in the central role, with RFCOMM client sockets
    for Bluetooth Classic: it finds Low Energy devices nearby, connects to one, lists its GATT services, and reads,
    writes and watches their characteristics; and it connects QBluetoothSocket to a service of a paired Classic
    device, such as its serial port. It depends only on Nt Core, and on Linux on Nt D-Bus:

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
    user to turn it on.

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

    \section1 Bluetooth Classic serial ports

    QBluetoothSocket connects to a service of a paired device by its UUID, and the platform looks up its RFCOMM
    channel; once connected it is a QIODevice:

    \code
    auto *socket = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(socket, &QBluetoothSocket::connected, socket, [socket] { socket->write("ATZ\r"); });
    connect(socket, &QIODevice::readyRead, socket, [socket] { qDebug() << socket->readAll(); });
    connect(socket, &QBluetoothSocket::errorOccurred, socket,
            [socket](QBluetoothSocket::SocketError) { qWarning() << socket->errorString(); });
    socket->connectToService(address, QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    \endcode

    A device without a service record for the serial port can be reached by its channel number instead, with
    connectToService(address, 1). Nt does not pair devices or list the paired ones: the user pairs a device in the
    system's Bluetooth settings first.

    \section1 Platforms

    \table
    \header \li Platform \li How \li Notes
    \row \li Linux \li BlueZ 5 over the system D-Bus (\c org.bluez)
         \li The user must be allowed to use BlueZ (usually the case for the desktop user). A device that needs
             pairing is paired with the desktop's Bluetooth settings or \c bluetoothctl first. A socket connecting
             by UUID registers a client profile with BlueZ, which looks the channel up and hands over the
             connection; one connecting by channel uses an RFCOMM socket of the kernel.
    \row \li Android \li \c android.bluetooth through \c org.nt.NtActivity
         \li The application declares \c BLUETOOTH_SCAN and \c BLUETOOTH_CONNECT (Android 12 and later) or
             \c ACCESS_FINE_LOCATION (earlier versions) and asks for QBluetoothPermission before scanning. A
             connection asks for an MTU of 247. QBluetoothSocket needs \c BLUETOOTH_CONNECT (Android 12 and
             later).
    \row \li Others \li none
         \li Scans fail with UnsupportedPlatformError; connections with InvalidBluetoothAdapterError; sockets
             with UnsupportedProtocolError.
    \endtable

    \section1 Differences from Qt

    \list
    \li Bluetooth Low Energy only in the central role, and Bluetooth Classic only as RFCOMM client sockets: no
        Classic discovery, no L2CAP sockets, QBluetoothServer, QBluetoothServiceDiscoveryAgent,
        QBluetoothLocalDevice or peripheral role.
    \li On Linux, BlueZ handles the client characteristic configuration descriptor itself; Nt adds one to each
        characteristic that can notify or indicate, so the code that writes it works on every platform.
    \li Values are not read during service discovery: QLowEnergyCharacteristic::value() is empty until a read,
        write or notification.
    \endlist

    \sa QBluetoothDeviceDiscoveryAgent, QLowEnergyController, QLowEnergyService, QBluetoothSocket
*/
