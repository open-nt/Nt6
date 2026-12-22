// MIT License - see LICENSE
//
// Overview page about Nt SerialBus for the NDoc documentation. This file holds only a documentation comment and is
// not part of the library.

/*!
    \page nt-serialbus.html
    \title Using Nt SerialBus
    \ingroup guides
    \brief CAN frames on Linux SocketCAN, Zephyr and a virtual bus, their signals from DBC files, and
    Modbus over TCP and serial lines.

    Nt SerialBus is Qt Serial Bus: CAN devices and frames, the decoding of CAN signals with
    QCanFrameProcessor and QCanDbcFileParser, and Modbus clients and servers. Its CAN part depends
    only on Nt Core, so it also runs headless and on Zephyr; Modbus TCP uses Nt Network and Modbus
    RTU Nt SerialPort. Link with \c Nt::SerialBus (or \c Qt6::SerialBus).

    \section1 Sending and Receiving

    QCanBus makes a QCanBusDevice for an interface of a backend. Configure it, connect it, and it
    sends frames with writeFrame() and reports frames that arrive with framesReceived():

    \code
    QString error;
    std::unique_ptr<QCanBusDevice> device(
        QCanBus::instance()->createDevice(QStringLiteral("socketcan"), QStringLiteral("can0"), &error));
    if (!device)
        qFatal("%s", qPrintable(error));

    QCanBusDevice::Filter engine;                 // receive 0x100 to 0x1FF only
    engine.frameId = 0x100;
    engine.frameIdMask = 0x700;
    engine.format = QCanBusDevice::Filter::MatchBaseFormat;
    device->setConfigurationParameter(QCanBusDevice::RawFilterKey,
                                      QVariant::fromValue(QList<QCanBusDevice::Filter>{engine}));

    QObject::connect(device.get(), &QCanBusDevice::framesReceived, [&device] {
        for (const QCanBusFrame &frame : device->readAllFrames())
            qDebug() << frame.toString();
    });
    if (!device->connectDevice())
        qFatal("%s", qPrintable(device->errorString()));

    device->writeFrame(QCanBusFrame(0x123, QByteArray::fromHex("cafe")));
    \endcode

    A frame of CAN FD carries up to 64 bytes and needs \c CanFdKey set on the device:

    \code
    device->setConfigurationParameter(QCanBusDevice::CanFdKey, true);
    QCanBusFrame frame(0x200, QByteArray(32, '\0'));
    frame.setFlexibleDataRateFormat(true);
    frame.setBitrateSwitch(true);                 // the payload at the data bit rate
    device->writeFrame(frame);
    \endcode

    \section1 Backends

    \table
    \header \li Backend \li Platform \li Interfaces
    \row \li \c socketcan \li Linux \li The CAN interfaces of the kernel, such as \c can0 or
         \c vcan0.
    \row \li \c zephyrcan \li Zephyr \li \c canbus for the controller that \c zephyr,canbus
         chooses, the aliases \c can0 to \c can3, or the name of a device, such as
         \c can@40c3c000.
    \row \li \c virtualcan \li All \li Any name: the devices of one name inside the process form a
         bus, for tests and simulations.
    \endtable

    A backend of your own, for example for a controller on SPI, is a QCanBusFactory registered with
    QCanBus::registerFactory().

    \section2 SocketCAN

    The options of the socket carry the configuration: \c LoopbackKey (on by default) lets the
    other applications of the machine see the frames that are sent, \c ReceiveOwnKey returns them to
    the sender with QCanBusFrame::hasLocalEcho() set, and \c ErrorFilterKey selects the error frames
    (all, by default). Frames carry the time stamps of the kernel. The bit rate is a setting of the
    interface, which needs root, and is set outside the application:

    \code
    sudo ip link set can0 type can bitrate 500000 dbitrate 2000000 fd on
    sudo ip link set up can0
    \endcode

    A virtual interface for trying things out is \c vcan0:

    \code
    sudo modprobe vcan
    sudo ip link add vcan0 type vcan
    sudo ip link set up vcan0
    \endcode

    \section2 Zephyr

    Set \c CONFIG_CAN and \c CONFIG_NT_SERIALBUS. \c BitRateKey and \c DataBitRateKey set the
    bit rates, \c CanFdKey the CAN FD mode, and \c LoopbackKey the loopback mode of the controller,
    in which it receives what it sends without a transceiver or a bus. busStatus() reports the
    state of the controller, a change of state arrives as an error frame, and resetController()
    restarts a controller that went bus off.

    \section1 Signals and DBC Files

    Frames carry signals: values packed into the bits of the payload, such as a speed in 16 bits
    with a factor of 0.01. QCanSignalDescription describes one, QCanMessageDescription the signals
    of the frames of one identifier, and QCanFrameProcessor decodes received frames into values and
    encodes values into frames to send. QCanDbcFileParser reads the descriptions from the DBC files
    that most vehicle networks are specified in:

    \code
    QCanDbcFileParser parser;
    if (!parser.parse(QStringLiteral("vehicle.dbc")))
        qFatal("%s", qPrintable(parser.errorString()));

    QCanFrameProcessor processor;
    processor.setUniqueIdDescription(QCanDbcFileParser::uniqueIdDescription());
    processor.setMessageDescriptions(parser.messageDescriptions());

    QObject::connect(device.get(), &QCanBusDevice::framesReceived, [&] {
        for (const QCanBusFrame &frame : device->readAllFrames()) {
            const auto result = processor.parseFrame(frame);
            if (processor.error() == QCanFrameProcessor::Error::None)
                qDebug() << result.signalValues;  // QVariantMap of signal names to values
        }
    });

    device->writeFrame(processor.prepareFrame(QtCanBus::UniqueId{0x123},
                                              {{QStringLiteral("TargetSpeed"), 42.5}}));
    \endcode

    Little-endian (Intel) and big-endian (Motorola) signals, signed and unsigned integers, floats,
    doubles and text are supported, and so is multiplexing, where a switch signal chooses which
    other signals a frame carries, nested too (DBC \c SG_MUL_VAL_).

    \section1 Modbus

    QModbusTcpClient and QModbusRtuSerialClient send requests to Modbus servers, over TCP or over a
    serial line; QModbusTcpServer and QModbusRtuSerialServer answer them from tables of coils,
    discrete inputs, input registers and holding registers:

    \code
    QModbusTcpClient client;
    client.setConnectionParameter(QModbusDevice::NetworkAddressParameter, QStringLiteral("192.168.1.20"));
    client.setConnectionParameter(QModbusDevice::NetworkPortParameter, 502);
    client.connectDevice();
    ...
    QModbusReply *reply = client.sendReadRequest(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, 0, 10), 1);
    QObject::connect(reply, &QModbusReply::finished, reply, [reply] {
        if (reply->error() == QModbusDevice::NoError)
            qDebug() << reply->result().values();
        reply->deleteLater();
    });
    \endcode

    \code
    QModbusRtuSerialServer server;
    server.setConnectionParameter(QModbusDevice::SerialPortNameParameter, QStringLiteral("ttyUSB0"));
    server.setConnectionParameter(QModbusDevice::SerialBaudRateParameter, QSerialPort::Baud115200);
    server.setServerAddress(17);
    server.setMap({{QModbusDataUnit::HoldingRegisters, {QModbusDataUnit::HoldingRegisters, 0, 32}}});
    QObject::connect(&server, &QModbusServer::dataWritten,
                     [](QModbusDataUnit::RegisterType table, int address, int size) {
                         qDebug() << "written" << table << address << size;
                     });
    server.connectDevice();
    \endcode

    A client resends a request that gets no response, up to QModbusClient::numberOfRetries()
    times. A serial client sends one request at a time and checks the CRC of each response; a TCP
    client keeps several in flight. To try Modbus RTU without hardware, join two pseudo-terminals
    with \c socat and give each end to a device. \c serialbus/gateway.cpp in the
    \l{Nt Examples}{examples repository} serves the signals of a CAN bus, decoded with a DBC file, to
    Modbus TCP clients.

    \section1 What Is Missing

    The PEAK, Vector, SysTec, TinyCAN and PassThru backends are not there, nor the CAN bus
    plugins, Modbus ASCII, Read Device Identification (QModbusDeviceIdentification), file records
    and the event log of Modbus servers. SocketCAN cannot set the bit rate or report the bus status
    itself, and the virtual bus does not reach other processes.

    \sa {Nt SerialBus C++ Classes}, {Nt on Zephyr}
*/
