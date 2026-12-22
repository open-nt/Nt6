// MIT License - see LICENSE
#include "qmodbusrtu_p.h"

#include "qmodbus_p.h"

#include <QtSerialPort/qserialport.h>

namespace QtSerialBusPrivate {

QByteArray modbusRtuFrame(int address, const QModbusPdu &pdu) {
    QByteArray frame;
    frame.append(static_cast<char>(address));
    frame.append(static_cast<char>(pdu.functionCode() | (pdu.isException() ? QModbusPdu::ExceptionByte : 0)));
    frame.append(pdu.data());
    const quint16 crc = modbusCrc16(frame);
    frame.append(static_cast<char>(crc & 0xffu));
    frame.append(static_cast<char>(crc >> 8));
    return frame;
}

int modbusRtuMinimumDelay(int baudRate) {
    if (baudRate <= 0 || baudRate > 19200)
        return 1750;
    return static_cast<int>((qint64(38500000) + baudRate / 2) / baudRate);
}

bool openModbusRtuPort(QSerialPort *port, QModbusDevicePrivate *d) {
    const QString name = d->parameters.value(QModbusDevice::SerialPortNameParameter).toString();
    if (name.isEmpty()) {
        d->setError(QStringLiteral("No serial port is set."), QModbusDevice::ConfigurationError);
        return false;
    }
    port->setPortName(name);
    if (!port->open(QIODevice::ReadWrite)) {
        d->setError(port->errorString(), QModbusDevice::ConnectionError);
        return false;
    }
    const bool ok =
        port->setBaudRate(d->parameters.value(QModbusDevice::SerialBaudRateParameter).toInt()) &&
        port->setParity(
            static_cast<QSerialPort::Parity>(d->parameters.value(QModbusDevice::SerialParityParameter).toInt())) &&
        port->setDataBits(
            static_cast<QSerialPort::DataBits>(d->parameters.value(QModbusDevice::SerialDataBitsParameter).toInt())) &&
        port->setStopBits(
            static_cast<QSerialPort::StopBits>(d->parameters.value(QModbusDevice::SerialStopBitsParameter).toInt()));
    if (!ok) {
        d->setError(port->errorString(), QModbusDevice::ConfigurationError);
        port->close();
        return false;
    }
    port->clear();
    return true;
}

qsizetype modbusRtuFrameSize(const QByteArray &buffer, bool isRequest) {
    if (buffer.size() < 2)
        return -1;
    const auto code = static_cast<QModbusPdu::FunctionCode>(static_cast<quint8>(buffer.at(1)));
    int dataSize = -1;
    if (isRequest)
        dataSize = QModbusRequest::calculateDataSize(QModbusRequest(code, buffer.mid(2)));
    else
        dataSize = QModbusResponse::calculateDataSize(QModbusResponse(code, buffer.mid(2)));
    return dataSize < 0 ? -1 : 2 + dataSize + 2;
}

} // namespace QtSerialBusPrivate
