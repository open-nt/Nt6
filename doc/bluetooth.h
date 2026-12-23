// MIT License - see LICENSE
//
// Overview page about Nt Bluetooth for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-bluetooth.html
    \title Using Nt Bluetooth
    \ingroup guides
    \brief Finding Bluetooth devices, talking to them, and offering Bluetooth Low Energy services.

    Nt Bluetooth has the API of Qt Bluetooth. Link with \c Nt::Bluetooth and include \c <QtBluetooth/QtBluetooth>, or
    the header of one class, such as \c <QBluetoothDeviceDiscoveryAgent>. It covers:

    \list
    \li The adapters of this computer: QBluetoothLocalDevice powers one on, makes it discoverable and pairs it with
        other devices; QBluetoothLocalDevice::allDevices() lists them.
    \li Finding devices: QBluetoothDeviceDiscoveryAgent reports classic devices that are discoverable and Low Energy
        devices that advertise, with their signal strength and advertising data.
    \li Classic Bluetooth: QBluetoothServiceDiscoveryAgent finds the services of devices, QBluetoothSocket connects
        to one over RFCOMM or L2CAP, and QBluetoothServer accepts connections and registers a service, so that other
        devices find it.
    \li Bluetooth Low Energy: QLowEnergyController connects to a device and QLowEnergyService reads, writes and
        follows its characteristics; in the peripheral role the controller offers services of this device and
        advertises them.
    \endlist

    Qt 6 has no QML types for Bluetooth, and neither has Nt.

    \section1 What It Needs

    On Linux the work is done by the BlueZ daemon, \c bluetoothd, which desktop distributions run already. Nt
    Bluetooth talks to it over the system bus, with Nt D-Bus, and opens Bluetooth sockets with the kernel itself, so it
    needs neither \c libbluetooth nor its headers. On Debian and Ubuntu:

    \code
    sudo apt install bluez
    sudo systemctl enable --now bluetooth
    \endcode

    The Low Energy peripheral role (advertising, and GATT services of your own) needs BlueZ 5.48 or later; the MTU is
    reported from BlueZ 5.62. Without the daemon, or without an adapter, the classes report
    \c InvalidBluetoothAdapterError and QBluetoothLocalDevice::isValid() returns \c false. The daemon may come later:
    Nt Bluetooth notices it.

    Pairing asks the user through BlueZ's pairing agent, which the desktop's Bluetooth settings provide. On a system
    without a desktop, run \c bluetoothctl with its agent, or pair the devices with it beforehand.

    \section1 Finding Low Energy Devices and Reading a Characteristic

    \code
    auto *agent = new QBluetoothDeviceDiscoveryAgent(this);
    agent->setLowEnergyDiscoveryTimeout(10000);
    connect(agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, [this](const QBluetoothDeviceInfo &info) {
        if (!info.serviceUuids().contains(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::BatteryService)))
            return;
        auto *controller = QLowEnergyController::createCentral(info, this);
        connect(controller, &QLowEnergyController::connected, controller, &QLowEnergyController::discoverServices);
        connect(controller, &QLowEnergyController::discoveryFinished, this, [controller, this] {
            QLowEnergyService *battery = controller->createServiceObject(
                QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::BatteryService), this);
            connect(battery, &QLowEnergyService::stateChanged, this, [battery](QLowEnergyService::ServiceState s) {
                if (s == QLowEnergyService::RemoteServiceDiscovered)
                    qDebug() << "battery" << quint8(battery->characteristic(
                        QBluetoothUuid(QBluetoothUuid::CharacteristicType::BatteryLevel)).value().at(0)) << "%";
            });
            battery->discoverDetails();
        });
        controller->connectToDevice();
    });
    agent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    \endcode

    \section1 A Serial Port over RFCOMM

    \code
    auto *socket = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
    connect(socket, &QBluetoothSocket::connected, this, [socket] { socket->write("hello\r\n"); });
    connect(socket, &QIODevice::readyRead, this, [socket] { qDebug() << socket->readAll(); });
    socket->connectToService(QBluetoothAddress("00:11:22:33:44:55"),
                             QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    \endcode

    connectToService() with a UUID asks the device's SDP server for the channel first. The other end is a
    QBluetoothServer:

    \code
    auto *server = new QBluetoothServer(QBluetoothServiceInfo::RfcommProtocol, this);
    const QBluetoothServiceInfo info =
        server->listen(QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort), "Nt console");
    connect(server, &QBluetoothServer::newConnection, this, [server] {
        QBluetoothSocket *client = server->nextPendingConnection();
        client->write("welcome\r\n");
    });
    \endcode

    \section1 How It Is Tested

    The tests need no radio. The value classes are tested on their own; QBluetoothSocket is tested on socket pairs,
    and SDP on its bytes; discovery, the local device, service registration and Low Energy in both roles are tested
    against a stand-in for BlueZ on a private D-Bus bus, which answers as the daemon would and calls the GATT
    application back.

    \section1 Limits

    Only Linux is supported for now: the module is not built for Windows, macOS, Android, Zephyr or the web. On BlueZ
    there is no connection update for Low Energy, the signal strength of a connected device is the one last seen during
    a discovery, and advertising takes no raw data and no white list. Each class's \e Differences section lists more.

    \sa {Nt Bluetooth C++ Classes}, {Using Nt D-Bus}
*/
