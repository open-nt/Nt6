// MIT License - see LICENSE
#include <QtSerialBus/qmodbusclient.h>

#include "qmodbus_p.h"

using QtSerialBusPrivate::ModbusPending;

namespace {

bool isRead(QModbusPdu::FunctionCode code) {
    switch (code) {
    case QModbusPdu::ReadCoils:
    case QModbusPdu::ReadDiscreteInputs:
    case QModbusPdu::ReadHoldingRegisters:
    case QModbusPdu::ReadInputRegisters:
    case QModbusPdu::ReadWriteMultipleRegisters:
        return true;
    default:
        return false;
    }
}

bool addressesFit(int start, qsizetype count) {
    return start >= 0 && count > 0 && static_cast<qint64>(start) + count <= 0x10000;
}

QModbusRequest readRequest(const QModbusDataUnit &unit) {
    const qsizetype count = unit.valueCount();
    if (!unit.isValid() || !addressesFit(unit.startAddress(), count))
        return QModbusRequest();
    const auto start = static_cast<quint16>(unit.startAddress());
    const auto quantity = static_cast<quint16>(count);
    switch (unit.registerType()) {
    case QModbusDataUnit::Coils:
        return count <= 2000 ? QModbusRequest(QModbusPdu::ReadCoils, start, quantity) : QModbusRequest();
    case QModbusDataUnit::DiscreteInputs:
        return count <= 2000 ? QModbusRequest(QModbusPdu::ReadDiscreteInputs, start, quantity) : QModbusRequest();
    case QModbusDataUnit::HoldingRegisters:
        return count <= 125 ? QModbusRequest(QModbusPdu::ReadHoldingRegisters, start, quantity) : QModbusRequest();
    case QModbusDataUnit::InputRegisters:
        return count <= 125 ? QModbusRequest(QModbusPdu::ReadInputRegisters, start, quantity) : QModbusRequest();
    default:
        return QModbusRequest();
    }
}

QList<quint16> valuesToWrite(const QModbusDataUnit &unit) {
    QList<quint16> values = unit.values();
    if (unit.valueCount() < values.size())
        values.resize(unit.valueCount());
    return values;
}

QList<quint8> packBits(const QList<quint16> &values) {
    QList<quint8> bytes((values.size() + 7) / 8, 0);
    for (qsizetype i = 0; i < values.size(); ++i)
        if (values[i])
            bytes[i / 8] = static_cast<quint8>(bytes[i / 8] | (1u << (i % 8)));
    return bytes;
}

QModbusRequest writeRequest(const QModbusDataUnit &unit) {
    const QList<quint16> values = valuesToWrite(unit);
    if (!unit.isValid() || !addressesFit(unit.startAddress(), values.size()))
        return QModbusRequest();
    const auto start = static_cast<quint16>(unit.startAddress());
    const auto quantity = static_cast<quint16>(values.size());
    if (unit.registerType() == QModbusDataUnit::Coils) {
        if (values.size() == 1)
            return QModbusRequest(QModbusPdu::WriteSingleCoil, start, quint16(values[0] ? 0xff00 : 0x0000));
        if (values.size() > 1968)
            return QModbusRequest();
        const QList<quint8> bytes = packBits(values);
        return QModbusRequest(QModbusPdu::WriteMultipleCoils, start, quantity, static_cast<quint8>(bytes.size()),
                              bytes);
    }
    if (unit.registerType() == QModbusDataUnit::HoldingRegisters) {
        if (values.size() == 1)
            return QModbusRequest(QModbusPdu::WriteSingleRegister, start, values[0]);
        if (values.size() > 123)
            return QModbusRequest();
        return QModbusRequest(QModbusPdu::WriteMultipleRegisters, start, quantity,
                              static_cast<quint8>(values.size() * 2), values);
    }
    return QModbusRequest();
}

QModbusRequest readWriteRequest(const QModbusDataUnit &read, const QModbusDataUnit &write) {
    const QList<quint16> values = valuesToWrite(write);
    if (!read.isValid() || !write.isValid() || read.registerType() != QModbusDataUnit::HoldingRegisters ||
        write.registerType() != QModbusDataUnit::HoldingRegisters ||
        !addressesFit(read.startAddress(), read.valueCount()) || !addressesFit(write.startAddress(), values.size()) ||
        read.valueCount() > 125 || values.size() > 121)
        return QModbusRequest();
    return QModbusRequest(QModbusPdu::ReadWriteMultipleRegisters, static_cast<quint16>(read.startAddress()),
                          static_cast<quint16>(read.valueCount()), static_cast<quint16>(write.startAddress()),
                          static_cast<quint16>(values.size()), static_cast<quint8>(values.size() * 2), values);
}

// What a raw request of a standard function reads or writes, so that processResponse() can fill it.
QModbusDataUnit unitOfRequest(const QModbusRequest &request) {
    quint16 start = 0;
    quint16 count = 0;
    switch (request.functionCode()) {
    case QModbusPdu::ReadCoils:
        request.decodeData(&start, &count);
        return QModbusDataUnit(QModbusDataUnit::Coils, start, count);
    case QModbusPdu::ReadDiscreteInputs:
        request.decodeData(&start, &count);
        return QModbusDataUnit(QModbusDataUnit::DiscreteInputs, start, count);
    case QModbusPdu::ReadHoldingRegisters:
    case QModbusPdu::ReadWriteMultipleRegisters:
        request.decodeData(&start, &count);
        return QModbusDataUnit(QModbusDataUnit::HoldingRegisters, start, count);
    case QModbusPdu::ReadInputRegisters:
        request.decodeData(&start, &count);
        return QModbusDataUnit(QModbusDataUnit::InputRegisters, start, count);
    case QModbusPdu::WriteSingleCoil:
        request.decodeData(&start);
        return QModbusDataUnit(QModbusDataUnit::Coils, start, quint16(1));
    case QModbusPdu::WriteSingleRegister:
    case QModbusPdu::MaskWriteRegister:
        request.decodeData(&start);
        return QModbusDataUnit(QModbusDataUnit::HoldingRegisters, start, quint16(1));
    case QModbusPdu::WriteMultipleCoils:
        request.decodeData(&start, &count);
        return QModbusDataUnit(QModbusDataUnit::Coils, start, count);
    case QModbusPdu::WriteMultipleRegisters:
        request.decodeData(&start, &count);
        return QModbusDataUnit(QModbusDataUnit::HoldingRegisters, start, count);
    default:
        return QModbusDataUnit();
    }
}

QString exceptionText(QModbusPdu::ExceptionCode code) {
    switch (code) {
    case QModbusPdu::IllegalFunction:
        return QStringLiteral("Illegal function");
    case QModbusPdu::IllegalDataAddress:
        return QStringLiteral("Illegal data address");
    case QModbusPdu::IllegalDataValue:
        return QStringLiteral("Illegal data value");
    case QModbusPdu::ServerDeviceFailure:
        return QStringLiteral("Server device failure");
    case QModbusPdu::Acknowledge:
        return QStringLiteral("Acknowledge");
    case QModbusPdu::ServerDeviceBusy:
        return QStringLiteral("Server device busy");
    case QModbusPdu::NegativeAcknowledge:
        return QStringLiteral("Negative acknowledge");
    case QModbusPdu::MemoryParityError:
        return QStringLiteral("Memory parity error");
    case QModbusPdu::GatewayPathUnavailable:
        return QStringLiteral("Gateway path unavailable");
    case QModbusPdu::GatewayTargetDeviceFailedToRespond:
        return QStringLiteral("Gateway target device failed to respond");
    default:
        return QStringLiteral("Extended exception");
    }
}

} // namespace

QModbusReply *QModbusClientPrivate::enqueue(const QModbusRequest &request, int serverAddress,
                                            const QModbusDataUnit &unit, QModbusReply::ReplyType type) {
    (void)request;
    (void)serverAddress;
    (void)unit;
    (void)type;
    setError(QStringLiteral("This client has no transport."), QModbusDevice::UnknownError);
    return nullptr;
}

QModbusReply *QModbusClientPrivate::makeReply(QModbusReply::ReplyType type, int serverAddress) {
    return new QModbusReply(type, serverAddress, q);
}

void QModbusClientPrivate::finishBroadcast(QModbusReply *reply) {
    if (reply && !reply->isFinished())
        reply->setFinished(true);
}

void QModbusClientPrivate::addIntermediateError(ModbusPending &pending, QModbusDevice::IntermediateError code) {
    if (pending.reply)
        pending.reply->addIntermediateError(code);
}

void QModbusClientPrivate::finishWithError(ModbusPending &pending, QModbusDevice::Error code, const QString &text) {
    if (pending.reply && !pending.reply->isFinished())
        pending.reply->setError(code, text);
}

void QModbusClientPrivate::finishWithResponse(ModbusPending &pending, const QModbusResponse &response) {
    QModbusReply *reply = pending.reply;
    if (!reply || reply->isFinished())
        return;
    reply->setRawResult(response);
    if (response.isException()) {
        reply->setError(QModbusDevice::ProtocolError,
                        QStringLiteral("Modbus exception response (0x%1): %2.")
                            .arg(static_cast<int>(response.exceptionCode()), 2, 16, QLatin1Char('0'))
                            .arg(exceptionText(response.exceptionCode())));
        return;
    }
    if (pending.type == QModbusReply::Raw) {
        QModbusDataUnit unit = unitOfRequest(pending.request);
        if (client()->processResponse(response, &unit) && isRead(response.functionCode()))
            reply->setResult(unit);
        reply->setFinished(true);
        return;
    }
    QModbusDataUnit unit = pending.unit;
    if (QModbusResponse::calculateDataSize(response) != response.dataSize() ||
        !client()->processResponse(response, &unit)) {
        reply->setError(QModbusDevice::InvalidResponseError, QStringLiteral("The response does not fit the request."));
        return;
    }
    if (isRead(response.functionCode()))
        reply->setResult(unit);
    reply->setFinished(true);
}

/*!
    \class QModbusClient
    \inmodule NtSerialBus
    \brief The QModbusClient class sends requests to Modbus servers.
    \since 6.0

    A client reads and writes the data of servers, each known by its address. Each request returns a
    QModbusReply, which finishes when the response comes:

    \code
    QModbusTcpClient client;
    client.setConnectionParameter(QModbusDevice::NetworkAddressParameter, QStringLiteral("10.0.0.5"));
    client.connectDevice();
    ...
    QModbusDataUnit setpoints(QModbusDataUnit::HoldingRegisters, 40, QList<quint16>{1200, 1500});
    if (QModbusReply *reply = client.sendWriteRequest(setpoints, 1))
        QObject::connect(reply, &QModbusReply::finished, reply, &QObject::deleteLater);
    \endcode

    A request that gets no response in timeout() milliseconds is sent again, up to
    numberOfRetries() times, and then fails with QModbusDevice::TimeoutError. A server that cannot
    carry out a request answers with an exception, which fails the reply with
    QModbusDevice::ProtocolError.

    \differences
    The request functions return nullptr, with an error on the client, when the client is not
    connected or the data unit cannot become a request. Writes of one coil or register use
    WriteSingleCoil and WriteSingleRegister.
    \enddifferences

    \sa QModbusTcpClient, QModbusRtuSerialClient, QModbusReply
*/

/*!
    Constructs a client with the given \a parent. A client of this class has no transport; use
    QModbusTcpClient or QModbusRtuSerialClient.
*/
QModbusClient::QModbusClient(QObject *parent) : QModbusClient(*new QModbusClientPrivate, parent) {}

/*!
    \internal

    Constructs a client with the private object \a dd and the given \a parent.
*/
QModbusClient::QModbusClient(QModbusClientPrivate &dd, QObject *parent) : QModbusDevice(dd, parent) {}

/*!
    Destroys the client.
*/
QModbusClient::~QModbusClient() = default;

QModbusClientPrivate *QModbusClient::clientPrivate() const {
    return static_cast<QModbusClientPrivate *>(devicePrivate());
}

namespace {

QModbusReply *send(QModbusClientPrivate *d, const QModbusRequest &request, int serverAddress,
                   const QModbusDataUnit &unit, QModbusReply::ReplyType type) {
    if (d->state != QModbusDevice::ConnectedState) {
        d->setError(QStringLiteral("Device not connected."), QModbusDevice::ConnectionError);
        return nullptr;
    }
    if (!request.isValid()) {
        d->setError(QStringLiteral("Invalid Modbus request."), QModbusDevice::ProtocolError);
        return nullptr;
    }
    if (serverAddress < 0 || serverAddress > 255) {
        d->setError(QStringLiteral("Invalid server address %1.").arg(serverAddress), QModbusDevice::ProtocolError);
        return nullptr;
    }
    return d->enqueue(request, serverAddress, unit, type);
}

} // namespace

/*!
    Sends a request to read the data described by \a read (its table, start address and value
    count) from the server \a serverAddress. Returns the reply, whose result() holds the values; or
    nullptr, with an error on the client, if no request could be sent.
*/
QModbusReply *QModbusClient::sendReadRequest(const QModbusDataUnit &read, int serverAddress) {
    return send(clientPrivate(), readRequest(read), serverAddress, read, QModbusReply::Common);
}

/*!
    Sends a request to write the values of \a write (coils or holding registers) to the server
    \a serverAddress. Returns the reply, or nullptr, with an error on the client, if no request
    could be sent.
*/
QModbusReply *QModbusClient::sendWriteRequest(const QModbusDataUnit &write, int serverAddress) {
    return send(clientPrivate(), writeRequest(write), serverAddress, write, QModbusReply::Common);
}

/*!
    Sends one request to the server \a serverAddress that writes the holding registers of \a write
    and then reads those of \a read. Returns the reply, whose result() holds the values read; or
    nullptr, with an error on the client, if no request could be sent.
*/
QModbusReply *QModbusClient::sendReadWriteRequest(const QModbusDataUnit &read, const QModbusDataUnit &write,
                                                  int serverAddress) {
    return send(clientPrivate(), readWriteRequest(read, write), serverAddress, read, QModbusReply::Common);
}

/*!
    Sends \a request as it is to the server \a serverAddress, for functions that the other request
    functions do not cover. Returns the reply, whose rawResult() holds the response; or nullptr,
    with an error on the client, if no request could be sent.
*/
QModbusReply *QModbusClient::sendRawRequest(const QModbusRequest &request, int serverAddress) {
    return send(clientPrivate(), request, serverAddress, QModbusDataUnit(), QModbusReply::Raw);
}

/*!
    Returns how long the client waits for a response, in milliseconds; 1000 by default.

    \sa setTimeout(), numberOfRetries()
*/
int QModbusClient::timeout() const { return clientPrivate()->timeout; }

/*!
    Sets how long the client waits for a response to \a newTimeout milliseconds, at least 10. It
    applies to requests sent afterwards.

    \sa timeout()
*/
void QModbusClient::setTimeout(int newTimeout) {
    if (newTimeout < 10 || newTimeout == clientPrivate()->timeout)
        return;
    clientPrivate()->timeout = newTimeout;
    emit timeoutChanged(newTimeout);
}

/*!
    Returns how many times a request without response is sent again; 3 by default.

    \sa setNumberOfRetries()
*/
int QModbusClient::numberOfRetries() const { return clientPrivate()->retries; }

/*!
    Sets how many times a request without response is sent again to \a number, which must not be
    negative.

    \sa numberOfRetries()
*/
void QModbusClient::setNumberOfRetries(int number) {
    if (number >= 0)
        clientPrivate()->retries = number;
}

/*!
    Checks \a response against the request and fills \a data, which describes what was read or
    written, with its values. Returns \c true if the response fits; otherwise returns \c false and
    the reply fails with QModbusDevice::InvalidResponseError.

    Functions that are not standard are passed to processPrivateResponse().
*/
bool QModbusClient::processResponse(const QModbusResponse &response, QModbusDataUnit *data) {
    if (!data)
        return false;
    const QByteArray bytes = response.data();
    switch (response.functionCode()) {
    case QModbusPdu::ReadCoils:
    case QModbusPdu::ReadDiscreteInputs: {
        if (bytes.isEmpty())
            return false;
        const int byteCount = static_cast<quint8>(bytes[0]);
        if (bytes.size() != byteCount + 1)
            return false;
        qsizetype count = data->valueCount();
        if (count <= 0)
            count = qsizetype(byteCount) * 8;
        if ((count + 7) / 8 != byteCount)
            return false;
        QList<quint16> values(count);
        for (qsizetype i = 0; i < count; ++i)
            values[i] =
                static_cast<quint16>((static_cast<unsigned>(static_cast<quint8>(bytes[1 + i / 8])) >> (i % 8)) & 1u);
        data->setRegisterType(response.functionCode() == QModbusPdu::ReadCoils ? QModbusDataUnit::Coils
                                                                               : QModbusDataUnit::DiscreteInputs);
        data->setValues(values);
        return true;
    }
    case QModbusPdu::ReadHoldingRegisters:
    case QModbusPdu::ReadInputRegisters:
    case QModbusPdu::ReadWriteMultipleRegisters: {
        if (bytes.isEmpty())
            return false;
        const int byteCount = static_cast<quint8>(bytes[0]);
        if (byteCount % 2 != 0 || bytes.size() != byteCount + 1)
            return false;
        if (data->valueCount() > 0 && data->valueCount() != byteCount / 2)
            return false;
        QModbusResponse values(response.functionCode(), bytes.mid(1));
        QList<quint16> registers;
        values.decodeData(&registers);
        data->setRegisterType(response.functionCode() == QModbusPdu::ReadInputRegisters
                                  ? QModbusDataUnit::InputRegisters
                                  : QModbusDataUnit::HoldingRegisters);
        data->setValues(registers);
        return true;
    }
    case QModbusPdu::WriteSingleCoil:
    case QModbusPdu::WriteSingleRegister: {
        if (bytes.size() != 4)
            return false;
        quint16 address = 0;
        quint16 value = 0;
        response.decodeData(&address, &value);
        if (data->isValid() && data->startAddress() != address)
            return false;
        const bool coil = response.functionCode() == QModbusPdu::WriteSingleCoil;
        if (coil && value != 0xff00 && value != 0x0000)
            return false;
        data->setRegisterType(coil ? QModbusDataUnit::Coils : QModbusDataUnit::HoldingRegisters);
        data->setStartAddress(address);
        data->setValues({coil ? quint16(value == 0xff00 ? 1 : 0) : value});
        return true;
    }
    case QModbusPdu::WriteMultipleCoils:
    case QModbusPdu::WriteMultipleRegisters: {
        if (bytes.size() != 4)
            return false;
        quint16 address = 0;
        quint16 count = 0;
        response.decodeData(&address, &count);
        if (data->isValid() && (data->startAddress() != address || data->valueCount() != count))
            return false;
        data->setRegisterType(response.functionCode() == QModbusPdu::WriteMultipleCoils
                                  ? QModbusDataUnit::Coils
                                  : QModbusDataUnit::HoldingRegisters);
        data->setStartAddress(address);
        data->setValueCount(count);
        return true;
    }
    case QModbusPdu::MaskWriteRegister:
        return bytes.size() == 6;
    case QModbusPdu::ReadExceptionStatus:
    case QModbusPdu::Diagnostics:
    case QModbusPdu::GetCommEventCounter:
    case QModbusPdu::GetCommEventLog:
    case QModbusPdu::ReportServerId:
    case QModbusPdu::ReadFileRecord:
    case QModbusPdu::WriteFileRecord:
    case QModbusPdu::ReadFifoQueue:
    case QModbusPdu::EncapsulatedInterfaceTransport:
        return QModbusResponse::calculateDataSize(response) == response.dataSize();
    default:
        return processPrivateResponse(response, data);
    }
}

/*!
    Checks a response \a response of a function that is not standard and fills \a data. The default
    implementation returns \c false; reimplement it for the private functions of a device.
*/
bool QModbusClient::processPrivateResponse(const QModbusResponse &response, QModbusDataUnit *data) {
    (void)response;
    (void)data;
    return false;
}

#include "moc_qmodbusclient.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
