// MIT License - see LICENSE
#include <QtSerialBus/qmodbusserver.h>

#include "qmodbus_p.h"

namespace {

QModbusResponse exception(const QModbusPdu &request, QModbusPdu::ExceptionCode code) {
    return QModbusExceptionResponse(request.functionCode(), code);
}

bool isStandard(QModbusPdu::FunctionCode code) {
    switch (code) {
    case QModbusPdu::ReadCoils:
    case QModbusPdu::ReadDiscreteInputs:
    case QModbusPdu::ReadHoldingRegisters:
    case QModbusPdu::ReadInputRegisters:
    case QModbusPdu::WriteSingleCoil:
    case QModbusPdu::WriteSingleRegister:
    case QModbusPdu::ReadExceptionStatus:
    case QModbusPdu::Diagnostics:
    case QModbusPdu::GetCommEventCounter:
    case QModbusPdu::GetCommEventLog:
    case QModbusPdu::WriteMultipleCoils:
    case QModbusPdu::WriteMultipleRegisters:
    case QModbusPdu::ReportServerId:
    case QModbusPdu::ReadFileRecord:
    case QModbusPdu::WriteFileRecord:
    case QModbusPdu::MaskWriteRegister:
    case QModbusPdu::ReadWriteMultipleRegisters:
    case QModbusPdu::ReadFifoQueue:
    case QModbusPdu::EncapsulatedInterfaceTransport:
        return true;
    default:
        return false;
    }
}

QList<quint8> packBits(const QList<quint16> &values) {
    QList<quint8> bytes((values.size() + 7) / 8, 0);
    for (qsizetype i = 0; i < values.size(); ++i)
        if (values[i])
            bytes[i / 8] = static_cast<quint8>(bytes[i / 8] | (1u << (i % 8)));
    return bytes;
}

} // namespace

void QModbusServerPrivate::initOptions() {
    options.insert(QModbusServer::DiagnosticRegister, QVariant::fromValue<quint16>(0x0000));
    options.insert(QModbusServer::ExceptionStatusOffset, QVariant::fromValue<quint16>(0x0000));
    options.insert(QModbusServer::DeviceBusy, QVariant::fromValue<quint16>(0x0000));
    options.insert(QModbusServer::AsciiInputDelimiter, QVariant::fromValue<char>('\n'));
    options.insert(QModbusServer::ListenOnlyMode, false);
    options.insert(QModbusServer::ServerIdentifier, QVariant::fromValue<quint8>(0x0a));
    options.insert(QModbusServer::RunIndicatorStatus, QVariant::fromValue<quint8>(0xff));
    options.insert(QModbusServer::AdditionalData, QByteArray("Nt Modbus Server"));
}

QModbusResponse QModbusServerPrivate::process(const QModbusPdu &request, bool isBroadcast) {
    ++busMessages;
    const bool restart = request.functionCode() == QModbusPdu::Diagnostics && request.dataSize() >= 2 &&
                         static_cast<quint8>(request.data().at(0)) == 0x00 &&
                         static_cast<quint8>(request.data().at(1)) == 0x01;
    if (options.value(QModbusServer::ListenOnlyMode).toBool() && !restart) {
        ++noResponses;
        return QModbusResponse();
    }
    ++serverMessages;
    broadcast = isBroadcast;
    QModbusResponse response = server()->processRequest(request);
    broadcast = false;
    if (response.isException())
        ++exceptionErrors;
    if (isBroadcast || !response.isValid()) {
        ++noResponses;
        return QModbusResponse();
    }
    return response;
}

QModbusResponse QModbusServerPrivate::processStandard(const QModbusPdu &request) {
    QModbusServer *s = server();
    const QByteArray bytes = request.data();
    const QModbusRequest req(request);
    const int expected = QModbusRequest::calculateDataSize(req);
    const auto fc = request.functionCode();
    if (fc != QModbusPdu::EncapsulatedInterfaceTransport && fc != QModbusPdu::Diagnostics &&
        (expected < 0 || expected != request.dataSize()))
        return exception(request, QModbusPdu::IllegalDataValue);

    switch (fc) {
    case QModbusPdu::ReadCoils:
    case QModbusPdu::ReadDiscreteInputs:
    case QModbusPdu::ReadHoldingRegisters:
    case QModbusPdu::ReadInputRegisters: {
        quint16 start = 0;
        quint16 count = 0;
        request.decodeData(&start, &count);
        const bool bits = fc == QModbusPdu::ReadCoils || fc == QModbusPdu::ReadDiscreteInputs;
        if (count < 1 || count > (bits ? 2000 : 125))
            return exception(request, QModbusPdu::IllegalDataValue);
        QModbusDataUnit unit(fc == QModbusPdu::ReadCoils              ? QModbusDataUnit::Coils
                             : fc == QModbusPdu::ReadDiscreteInputs   ? QModbusDataUnit::DiscreteInputs
                             : fc == QModbusPdu::ReadHoldingRegisters ? QModbusDataUnit::HoldingRegisters
                                                                      : QModbusDataUnit::InputRegisters,
                             start, count);
        if (!s->readData(&unit))
            return exception(request, QModbusPdu::IllegalDataAddress);
        if (bits) {
            const QList<quint8> packed = packBits(unit.values());
            return QModbusResponse(fc, static_cast<quint8>(packed.size()), packed);
        }
        return QModbusResponse(fc, static_cast<quint8>(count * 2), unit.values());
    }
    case QModbusPdu::WriteSingleCoil:
    case QModbusPdu::WriteSingleRegister: {
        quint16 address = 0;
        quint16 value = 0;
        request.decodeData(&address, &value);
        const bool coil = fc == QModbusPdu::WriteSingleCoil;
        if (coil && value != 0xff00 && value != 0x0000)
            return exception(request, QModbusPdu::IllegalDataValue);
        const QModbusDataUnit unit(coil ? QModbusDataUnit::Coils : QModbusDataUnit::HoldingRegisters, address,
                                   QList<quint16>{coil ? quint16(value ? 1 : 0) : value});
        if (!s->writeData(unit))
            return exception(request, QModbusPdu::IllegalDataAddress);
        return QModbusResponse(fc, bytes);
    }
    case QModbusPdu::WriteMultipleCoils:
    case QModbusPdu::WriteMultipleRegisters: {
        quint16 start = 0;
        quint16 count = 0;
        quint8 byteCount = 0;
        request.decodeData(&start, &count, &byteCount);
        const bool coils = fc == QModbusPdu::WriteMultipleCoils;
        if (count < 1 || count > (coils ? 1968 : 123) || byteCount != (coils ? (count + 7) / 8 : count * 2))
            return exception(request, QModbusPdu::IllegalDataValue);
        QList<quint16> values(count);
        for (quint16 i = 0; i < count; ++i) {
            if (coils)
                values[i] = static_cast<quint16>(
                    (static_cast<unsigned>(static_cast<quint8>(bytes.at(5 + i / 8))) >> (i % 8)) & 1u);
            else
                values[i] = static_cast<quint16>((static_cast<quint8>(bytes.at(5 + 2 * i)) << 8) |
                                                 static_cast<quint8>(bytes.at(6 + 2 * i)));
        }
        if (!s->writeData(
                QModbusDataUnit(coils ? QModbusDataUnit::Coils : QModbusDataUnit::HoldingRegisters, start, values)))
            return exception(request, QModbusPdu::IllegalDataAddress);
        return QModbusResponse(fc, start, count);
    }
    case QModbusPdu::MaskWriteRegister: {
        quint16 address = 0;
        quint16 andMask = 0;
        quint16 orMask = 0;
        request.decodeData(&address, &andMask, &orMask);
        QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address, quint16(1));
        if (!s->readData(&unit))
            return exception(request, QModbusPdu::IllegalDataAddress);
        const auto value = static_cast<quint16>((unit.value(0) & andMask) | (orMask & ~andMask));
        if (!s->writeData(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, address, QList<quint16>{value})))
            return exception(request, QModbusPdu::IllegalDataAddress);
        return QModbusResponse(fc, bytes);
    }
    case QModbusPdu::ReadWriteMultipleRegisters: {
        quint16 readStart = 0;
        quint16 readCount = 0;
        quint16 writeStart = 0;
        quint16 writeCount = 0;
        quint8 byteCount = 0;
        request.decodeData(&readStart, &readCount, &writeStart, &writeCount, &byteCount);
        if (readCount < 1 || readCount > 125 || writeCount < 1 || writeCount > 121 || byteCount != writeCount * 2)
            return exception(request, QModbusPdu::IllegalDataValue);
        QList<quint16> values(writeCount);
        for (quint16 i = 0; i < writeCount; ++i)
            values[i] = static_cast<quint16>((static_cast<quint8>(bytes.at(9 + 2 * i)) << 8) |
                                             static_cast<quint8>(bytes.at(10 + 2 * i)));
        // The write comes before the read.
        if (!s->writeData(QModbusDataUnit(QModbusDataUnit::HoldingRegisters, writeStart, values)))
            return exception(request, QModbusPdu::IllegalDataAddress);
        QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, readStart, readCount);
        if (!s->readData(&unit))
            return exception(request, QModbusPdu::IllegalDataAddress);
        return QModbusResponse(fc, static_cast<quint8>(readCount * 2), unit.values());
    }
    case QModbusPdu::ReadExceptionStatus: {
        QModbusDataUnit unit(QModbusDataUnit::Coils, options.value(QModbusServer::ExceptionStatusOffset).toInt(),
                             quint16(8));
        if (!s->readData(&unit))
            return exception(request, QModbusPdu::ServerDeviceFailure);
        return QModbusResponse(fc, packBits(unit.values()).value(0));
    }
    case QModbusPdu::Diagnostics: {
        if (request.dataSize() < 2)
            return exception(request, QModbusPdu::IllegalDataValue);
        quint16 sub = 0;
        request.decodeData(&sub);
        auto counter = [&](quint16 value) {
            return request.dataSize() == 4 ? QModbusResponse(fc, sub, value)
                                           : exception(request, QModbusPdu::IllegalDataValue);
        };
        switch (sub) {
        case 0x0000: // return query data
            return QModbusResponse(fc, bytes);
        case 0x0001: // restart communications
            options.insert(QModbusServer::ListenOnlyMode, false);
            return request.dataSize() == 4 ? QModbusResponse(fc, bytes)
                                           : exception(request, QModbusPdu::IllegalDataValue);
        case 0x0002:
            return counter(static_cast<quint16>(options.value(QModbusServer::DiagnosticRegister).toUInt()));
        case 0x0004: // force listen only mode: no response
            options.insert(QModbusServer::ListenOnlyMode, true);
            return QModbusResponse();
        case 0x000A: // clear counters and diagnostic register
            busMessages = commErrors = exceptionErrors = serverMessages = noResponses = busyCount = 0;
            options.insert(QModbusServer::DiagnosticRegister, QVariant::fromValue<quint16>(0));
            return request.dataSize() == 4 ? QModbusResponse(fc, bytes)
                                           : exception(request, QModbusPdu::IllegalDataValue);
        case 0x000B:
            return counter(busMessages);
        case 0x000C:
            return counter(commErrors);
        case 0x000D:
            return counter(exceptionErrors);
        case 0x000E:
            return counter(serverMessages);
        case 0x000F:
            return counter(noResponses);
        case 0x0010:
        case 0x0012:
            return counter(0); // NAK and character overrun counts
        case 0x0011:
            return counter(busyCount);
        default:
            return exception(request, QModbusPdu::IllegalFunction);
        }
    }
    case QModbusPdu::GetCommEventCounter:
        return QModbusResponse(fc, quint16(options.value(QModbusServer::DeviceBusy).toUInt() ? 0xffff : 0x0000),
                               serverMessages);
    case QModbusPdu::ReportServerId: {
        QByteArray data;
        data.append(static_cast<char>(options.value(QModbusServer::ServerIdentifier).toUInt()));
        data.append(static_cast<char>(options.value(QModbusServer::RunIndicatorStatus).toUInt()));
        data.append(options.value(QModbusServer::AdditionalData).toByteArray().left(250));
        data.prepend(static_cast<char>(data.size()));
        return QModbusResponse(fc, data);
    }
    case QModbusPdu::ReadFifoQueue: {
        quint16 address = 0;
        request.decodeData(&address);
        QModbusDataUnit countUnit(QModbusDataUnit::HoldingRegisters, address, quint16(1));
        if (!s->readData(&countUnit))
            return exception(request, QModbusPdu::IllegalDataAddress);
        const quint16 count = countUnit.value(0);
        if (count > 31)
            return exception(request, QModbusPdu::IllegalDataValue);
        QList<quint16> values;
        if (count > 0) {
            QModbusDataUnit unit(QModbusDataUnit::HoldingRegisters, address + 1, count);
            if (!s->readData(&unit))
                return exception(request, QModbusPdu::IllegalDataAddress);
            values = unit.values();
        }
        return QModbusResponse(fc, static_cast<quint16>(2 + 2 * count), count, values);
    }
    default:
        // Get Comm Event Log, file records and Encapsulated Interface Transport are not implemented.
        return exception(request, QModbusPdu::IllegalFunction);
    }
}

/*!
    \class QModbusServer
    \inmodule NtSerialBus
    \brief The QModbusServer class answers the requests of Modbus clients from its data.
    \since 6.0

    A server holds tables of coils, discrete inputs, input registers and holding registers, which
    setMap() lays out. Clients read and write them; the application changes them with setData() and
    learns of writes from dataWritten():

    \code
    QModbusTcpServer server;
    QModbusDataUnitMap map;
    map.insert(QModbusDataUnit::Coils, {QModbusDataUnit::Coils, 0, 16});
    map.insert(QModbusDataUnit::HoldingRegisters, {QModbusDataUnit::HoldingRegisters, 0, 100});
    server.setMap(map);
    server.setServerAddress(1);
    server.setConnectionParameter(QModbusDevice::NetworkAddressParameter, QStringLiteral("0.0.0.0"));
    server.setConnectionParameter(QModbusDevice::NetworkPortParameter, 1502);
    QObject::connect(&server, &QModbusServer::dataWritten,
                     [](QModbusDataUnit::RegisterType table, int address, int size) {
                         qDebug() << "written" << table << address << size;
                     });
    server.connectDevice();
    \endcode

    processRequest() carries out Read Coils, Read Discrete Inputs, Read Holding Registers, Read
    Input Registers, Write Single Coil, Write Single Register, Write Multiple Coils, Write Multiple
    Registers, Mask Write Register, Read/Write Multiple Registers and Read FIFO Queue, and on serial
    lines Read Exception Status, Diagnostics, Get Comm Event Counter and Report Server ID. Other
    standard functions get an IllegalFunction exception; others again go to
    processPrivateRequest().

    \differences
    Get Comm Event Log, Read File Record, Write File Record and Encapsulated Interface Transport
    (Read Device Identification) are answered with IllegalFunction, and the DeviceIdentification
    option cannot be set. Diagnostics supports the sub-functions 0x00 to 0x02, 0x04 and 0x0A to
    0x12. AsciiInputDelimiter is kept but unused, since there is no Modbus ASCII transport.
    \enddifferences

    \sa QModbusTcpServer, QModbusRtuSerialServer, QModbusDataUnit
*/

/*!
    \enum QModbusServer::Option

    This enum names the options of a server, which value() and setValue() read and write.

    \value DiagnosticRegister The diagnostic register, a \c quint16; 0 by default.
    \value ExceptionStatusOffset The address of the first of the eight coils that Read Exception
           Status reports, a \c quint16; 0 by default.
    \value DeviceBusy 0xffff while the server is busy, which it answers with ServerDeviceBusy;
           0x0000 by default.
    \value AsciiInputDelimiter The end of a message of Modbus ASCII, a \c char; \c \\n by default.
    \value ListenOnlyMode \c true while the server only listens and answers nothing; \c false by
           default.
    \value ServerIdentifier The identifier that Report Server ID reports, a \c quint8; 0x0a by
           default.
    \value RunIndicatorStatus 0xff if the device runs, 0x00 if not, as Report Server ID reports;
           0xff by default.
    \value AdditionalData The data that Report Server ID reports, a QByteArray.
    \value DeviceIdentification The data of Read Device Identification; not supported.
    \value UserOption The first option of a server of your own.
*/

/*!
    Constructs a server with the given \a parent. A server of this class has no transport; use
    QModbusTcpServer or QModbusRtuSerialServer.
*/
QModbusServer::QModbusServer(QObject *parent) : QModbusServer(*new QModbusServerPrivate, parent) {}

/*!
    \internal

    Constructs a server with the private object \a dd and the given \a parent.
*/
QModbusServer::QModbusServer(QModbusServerPrivate &dd, QObject *parent) : QModbusDevice(dd, parent) {
    dd.initOptions();
}

/*!
    Destroys the server.
*/
QModbusServer::~QModbusServer() = default;

QModbusServerPrivate *QModbusServer::serverPrivate() const {
    return static_cast<QModbusServerPrivate *>(devicePrivate());
}

/*!
    Returns the address of the server; 1 by default.

    \sa setServerAddress()
*/
int QModbusServer::serverAddress() const { return serverPrivate()->serverAddress; }

/*!
    Sets the address of the server to \a serverAddress, from 1 to 247 on a serial line.

    \sa serverAddress()
*/
void QModbusServer::setServerAddress(int serverAddress) { serverPrivate()->serverAddress = serverAddress; }

/*!
    Returns \c true while the server processes a broadcast, a request that it carries out without
    answering; otherwise returns \c false. It means something only inside processRequest() and
    processPrivateRequest(). Only QModbusRtuSerialServer receives broadcasts.
*/
bool QModbusServer::processesBroadcast() const { return serverPrivate()->broadcast; }

/*!
    Returns the value of the option \a option, or an invalid QVariant for an option that was never
    set.

    \sa setValue()
*/
QVariant QModbusServer::value(int option) const { return serverPrivate()->options.value(option); }

/*!
    Sets the option \a option to \a newValue. Returns \c true if the value suits the option;
    otherwise returns \c false and leaves it unchanged. Options from UserOption on take any value.

    \sa value()
*/
bool QModbusServer::setValue(int option, const QVariant &newValue) {
    QModbusServerPrivate *d = serverPrivate();
    bool ok = false;
    const uint number = newValue.toUInt(&ok);
    switch (option) {
    case DiagnosticRegister:
    case ExceptionStatusOffset:
        if (!ok || number > 0xffff)
            return false;
        d->options.insert(option, QVariant::fromValue(static_cast<quint16>(number)));
        return true;
    case DeviceBusy:
        if (!ok || (number != 0x0000 && number != 0xffff))
            return false;
        d->options.insert(option, QVariant::fromValue(static_cast<quint16>(number)));
        return true;
    case AsciiInputDelimiter:
        if (!ok || number > 0xff)
            return false;
        d->options.insert(option, QVariant::fromValue(static_cast<char>(number)));
        return true;
    case ListenOnlyMode:
        d->options.insert(option, newValue.toBool());
        return true;
    case ServerIdentifier:
        if (!ok || number > 0xff)
            return false;
        d->options.insert(option, QVariant::fromValue(static_cast<quint8>(number)));
        return true;
    case RunIndicatorStatus:
        if (!ok || (number != 0x00 && number != 0xff))
            return false;
        d->options.insert(option, QVariant::fromValue(static_cast<quint8>(number)));
        return true;
    case AdditionalData:
        d->options.insert(option, newValue.toByteArray());
        return true;
    case DeviceIdentification:
        return false;
    default:
        if (option < UserOption)
            return false;
        d->options.insert(option, newValue);
        return true;
    }
}

/*!
    Sets the tables of the server to \a map: for each register type, the unit whose start address
    and value count give the addresses that the table holds, and whose values are their first
    values. A register type that \a map lacks has no addresses. Returns \c true.
*/
bool QModbusServer::setMap(const QModbusDataUnitMap &map) {
    QModbusDataUnitMap tables;
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        QModbusDataUnit unit = it.value();
        QList<quint16> values = unit.values();
        values.resize(unit.valueCount(), 0);
        unit.setValues(values);
        unit.setRegisterType(it.key());
        tables.insert(it.key(), unit);
    }
    serverPrivate()->map = tables;
    return true;
}

/*!
    Sets the value at \a address of \a table to \a data. Returns \c true on success; otherwise,
    when the table lacks the address, returns \c false.

    \sa data()
*/
bool QModbusServer::setData(QModbusDataUnit::RegisterType table, quint16 address, quint16 data) {
    return writeData(QModbusDataUnit(table, address, QList<quint16>{data}));
}

/*!
    \overload

    Writes the values of \a unit into the table of its register type.
*/
bool QModbusServer::setData(const QModbusDataUnit &unit) { return writeData(unit); }

/*!
    Reads the value at \a address of \a table into \a data. Returns \c true on success; otherwise
    returns \c false.

    \sa setData()
*/
bool QModbusServer::data(QModbusDataUnit::RegisterType table, quint16 address, quint16 *data) const {
    QModbusDataUnit unit(table, address, quint16(1));
    if (!data || !readData(&unit))
        return false;
    *data = unit.value(0);
    return true;
}

/*!
    \overload

    Reads the values described by \a newData (its table, start address and value count) into it.
*/
bool QModbusServer::data(QModbusDataUnit *newData) const { return readData(newData); }

/*!
    Writes the values of \a newData into its table and emits dataWritten(). Returns \c false, writing
    nothing, if the table lacks one of the addresses. Coils and discrete inputs store 1 for any
    value that is not 0.

    Reimplement it to keep the data elsewhere, such as in the registers of hardware.

    \sa readData()
*/
bool QModbusServer::writeData(const QModbusDataUnit &newData) {
    QModbusServerPrivate *d = serverPrivate();
    auto table = d->map.find(newData.registerType());
    if (table == d->map.end() || !newData.isValid())
        return false;
    const QList<quint16> values = newData.values();
    const qsizetype offset = newData.startAddress() - table->startAddress();
    if (offset < 0 || values.isEmpty() || offset + values.size() > table->valueCount())
        return false;
    const bool bits =
        newData.registerType() == QModbusDataUnit::Coils || newData.registerType() == QModbusDataUnit::DiscreteInputs;
    for (qsizetype i = 0; i < values.size(); ++i)
        table->setValue(offset + i, bits ? quint16(values[i] ? 1 : 0) : values[i]);
    emit dataWritten(newData.registerType(), newData.startAddress(), static_cast<int>(values.size()));
    return true;
}

/*!
    Reads the values described by \a newData (its table, start address and value count) into it.
    Returns \c false if the table lacks one of the addresses.

    \sa writeData()
*/
bool QModbusServer::readData(QModbusDataUnit *newData) const {
    if (!newData || !newData->isValid())
        return false;
    const QModbusServerPrivate *d = serverPrivate();
    const auto table = d->map.constFind(newData->registerType());
    if (table == d->map.cend())
        return false;
    const qsizetype offset = newData->startAddress() - table->startAddress();
    const qsizetype count = newData->valueCount();
    if (offset < 0 || count <= 0 || offset + count > table->valueCount())
        return false;
    newData->setValues(table->values().mid(offset, count));
    return true;
}

/*!
    Carries out \a request and returns the response to send: the data, or an exception. A server
    that is busy (DeviceBusy) answers ServerDeviceBusy. Functions that are not standard go to
    processPrivateRequest(). An invalid response sends nothing back.
*/
QModbusResponse QModbusServer::processRequest(const QModbusPdu &request) {
    QModbusServerPrivate *d = serverPrivate();
    if (d->options.value(DeviceBusy).toUInt() == 0xffff) {
        ++d->busyCount;
        return QModbusExceptionResponse(request.functionCode(), QModbusPdu::ServerDeviceBusy);
    }
    if (!isStandard(request.functionCode()))
        return processPrivateRequest(request);
    return d->processStandard(request);
}

/*!
    Carries out \a request, of a function that is not standard, and returns the response. The
    default implementation answers IllegalFunction; reimplement it for the private functions of a
    device.
*/
QModbusResponse QModbusServer::processPrivateRequest(const QModbusPdu &request) {
    return QModbusExceptionResponse(request.functionCode(), QModbusPdu::IllegalFunction);
}

#include "moc_qmodbusserver.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
