// MIT License - see LICENSE
//
// What the Modbus RTU client and server share: the serial port set up from the connection parameters, the frames
// with their CRC and the silent interval between frames. Not part of the API.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtSerialBus/qmodbusdevice.h>
#include <QtSerialBus/qmodbuspdu.h>

class QModbusDevicePrivate;
class QSerialPort;

namespace QtSerialBusPrivate {

// Address, PDU and CRC (low byte first).
QByteArray modbusRtuFrame(int address, const QModbusPdu &pdu);

// The minimum silent interval between frames, in microseconds: 3.5 characters of 11 bits, or 1750 above 19200 baud.
int modbusRtuMinimumDelay(int baudRate);

// Opens port with the serial parameters of the device; on failure sets the error of the device and returns false.
bool openModbusRtuPort(QSerialPort *port, QModbusDevicePrivate *d);

// The size of the frame of a request (isRequest) or a response at the start of buffer, or -1 if it cannot tell yet.
qsizetype modbusRtuFrameSize(const QByteArray &buffer, bool isRequest);

} // namespace QtSerialBusPrivate
