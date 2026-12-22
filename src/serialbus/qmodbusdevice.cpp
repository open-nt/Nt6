// MIT License - see LICENSE
#include <QtSerialBus/qmodbusdevice.h>

#include "qmodbus_p.h"

namespace QtSerialBusPrivate {

quint16 modbusCrc16(const QByteArray &data) {
    quint16 crc = 0xffff;
    for (const char c : data) {
        crc = static_cast<quint16>(crc ^ static_cast<quint8>(c));
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 1u) ? static_cast<quint16>((crc >> 1) ^ 0xa001u) : static_cast<quint16>(crc >> 1);
    }
    return crc;
}

} // namespace QtSerialBusPrivate

QModbusDevicePrivate::~QModbusDevicePrivate() = default;

void QModbusDevicePrivate::setState(QModbusDevice::State newState) {
    if (newState == state)
        return;
    state = newState;
    emit q->stateChanged(newState);
}

void QModbusDevicePrivate::setError(const QString &text, QModbusDevice::Error newError) {
    error = newError;
    errorString = text;
    emit q->errorOccurred(newError);
}

/*!
    \class QModbusDevice
    \inmodule NtSerialBus
    \brief The QModbusDevice class is the base of Modbus clients and servers.
    \since 6.0

    A device holds the parameters of its connection, connects with connectDevice() and reports its
    state and errors. QModbusClient and QModbusServer are the two kinds of device; the transports
    are Modbus TCP (QModbusTcpClient, QModbusTcpServer) and Modbus RTU on a serial line
    (QModbusRtuSerialClient, QModbusRtuSerialServer).

    \code
    QModbusTcpClient client;
    client.setConnectionParameter(QModbusDevice::NetworkAddressParameter, QStringLiteral("192.168.1.20"));
    client.setConnectionParameter(QModbusDevice::NetworkPortParameter, 502);
    QObject::connect(&client, &QModbusDevice::stateChanged, [](QModbusDevice::State state) {
        if (state == QModbusDevice::ConnectedState)
            qDebug() << "connected";
    });
    client.connectDevice();
    \endcode

    \differences
    device() is the socket or serial port of the TCP and RTU clients and of the RTU server, and
    nullptr for the TCP server.
    \enddifferences

    \sa QModbusClient, QModbusServer
*/

/*!
    \enum QModbusDevice::Error

    This enum describes the errors of a device or a reply.

    \value NoError No error.
    \value ReadError Reading from the connection failed.
    \value WriteError Writing to the connection failed.
    \value ConnectionError Connecting failed, or the connection was lost.
    \value ConfigurationError A connection parameter could not be applied.
    \value TimeoutError No response came in time.
    \value ProtocolError The server answered with an exception, or the request could not be built.
    \value ReplyAbortedError The device disconnected before the response came.
    \value UnknownError Another error.
    \value InvalidResponseError The response does not fit the request.
*/

/*!
    \enum QModbusDevice::State

    This enum describes the state of a device.

    \value UnconnectedState Not connected.
    \value ConnectingState Being connected.
    \value ConnectedState Connected: a client can send requests, a server answers them.
    \value ClosingState Being disconnected.
*/

/*!
    \enum QModbusDevice::ConnectionParameter

    This enum names the parameters of a connection.

    \value SerialPortNameParameter The name of the serial port, such as \c ttyUSB0 or
           \c /dev/ttyS1.
    \value SerialParityParameter The parity, a QSerialPort::Parity; even by default.
    \value SerialBaudRateParameter The baud rate; 19200 by default.
    \value SerialDataBitsParameter The data bits, a QSerialPort::DataBits; 8 by default.
    \value SerialStopBitsParameter The stop bits, a QSerialPort::StopBits; one by default.
    \value NetworkPortParameter The TCP port; 502 by default.
    \value NetworkAddressParameter The address to connect to or listen on; \c 127.0.0.1 by
           default.
*/

/*!
    \enum QModbusDevice::IntermediateError

    This enum describes the problems with a response that a client works around, by waiting longer
    or sending the request again.

    \value ResponseCrcError The CRC of a response is wrong.
    \value ResponseRequestMismatch A response came from another server or for another function.
*/

/*!
    Constructs a device with the given \a parent.
*/
QModbusDevice::QModbusDevice(QObject *parent) : QModbusDevice(*new QModbusDevicePrivate, parent) {}

/*!
    \internal

    Constructs a device with the private object \a dd and the given \a parent.
*/
QModbusDevice::QModbusDevice(QModbusDevicePrivate &dd, QObject *parent) : QObject(parent), d_ptr(&dd) {
    d_ptr->q = this;
    d_ptr->parameters.insert(SerialParityParameter, 2); // QSerialPort::EvenParity
    d_ptr->parameters.insert(SerialBaudRateParameter, 19200);
    d_ptr->parameters.insert(SerialDataBitsParameter, 8);
    d_ptr->parameters.insert(SerialStopBitsParameter, 1);
    d_ptr->parameters.insert(NetworkPortParameter, 502);
    d_ptr->parameters.insert(NetworkAddressParameter, QStringLiteral("127.0.0.1"));
}

/*!
    Destroys the device.
*/
QModbusDevice::~QModbusDevice() = default;

/*!
    Returns the value of the connection parameter \a parameter.

    \sa setConnectionParameter()
*/
QVariant QModbusDevice::connectionParameter(ConnectionParameter parameter) const {
    return d_ptr->parameters.value(parameter);
}

/*!
    Sets the connection parameter \a parameter to \a value. It applies the next time the device
    connects.

    \sa connectionParameter()
*/
void QModbusDevice::setConnectionParameter(ConnectionParameter parameter, const QVariant &value) {
    d_ptr->parameters.insert(parameter, value);
}

/*!
    Connects the device. Returns \c true if it is connected or connecting, which it reports with
    stateChanged(); otherwise returns \c false and sets error(). A device that is not unconnected
    cannot connect.

    \sa disconnectDevice()
*/
bool QModbusDevice::connectDevice() {
    if (d_ptr->state != UnconnectedState)
        return false;
    setState(ConnectingState);
    if (!open()) {
        setState(UnconnectedState);
        return false;
    }
    return true;
}

/*!
    Disconnects the device. The replies of a client that wait for a response fail with
    ReplyAbortedError.

    \sa connectDevice()
*/
void QModbusDevice::disconnectDevice() {
    if (d_ptr->state == UnconnectedState)
        return;
    setState(ClosingState);
    close();
}

/*!
    Returns the state of the device.

    \sa stateChanged()
*/
QModbusDevice::State QModbusDevice::state() const { return d_ptr->state; }

/*!
    Returns the last error of the device.

    \sa errorString(), errorOccurred()
*/
QModbusDevice::Error QModbusDevice::error() const { return d_ptr->error; }

/*!
    Returns a description of the last error of the device.

    \sa error()
*/
QString QModbusDevice::errorString() const { return d_ptr->errorString; }

/*!
    Returns the socket or serial port through which the device talks while it is connected, or
    nullptr.
*/
QIODevice *QModbusDevice::device() const { return d_ptr->device(); }

/*!
    Sets the state of the device to \a newState, emitting stateChanged() if it changes.
*/
void QModbusDevice::setState(QModbusDevice::State newState) { d_ptr->setState(newState); }

/*!
    Sets the error of the device to \a error with the description \a errorText, and emits
    errorOccurred().
*/
void QModbusDevice::setError(const QString &errorText, QModbusDevice::Error error) {
    d_ptr->setError(errorText, error);
}

/*!
    \fn bool QModbusDevice::open()

    Opens the connection. Implementations set the state to ConnectedState, now or once connected,
    and return \c false if they cannot.
*/

/*!
    \fn void QModbusDevice::close()

    Closes the connection. Implementations set the state to UnconnectedState.
*/

/*!
    \fn QModbusDevicePrivate *QModbusDevice::devicePrivate() const
    \internal
*/

#include "moc_qmodbusdevice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
