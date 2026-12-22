// MIT License - see LICENSE
#include <QtSerialBus/qmodbuspdu.h>

#include <QtCore/qdatastream.h>
#include <QtCore/qdebug.h>
#include <QtCore/qhash.h>

#include <mutex>

namespace {

struct Calculators {
    std::mutex mutex;
    QHash<int, QModbusRequest::CalcFuncPtr> requests;
    QHash<int, QModbusResponse::CalcFuncPtr> responses;
};

Calculators &calculators() {
    static Calculators c;
    return c;
}

int pduByte(const QModbusPdu &pdu, int index) {
    const QByteArray data = pdu.data();
    return index < data.size() ? static_cast<quint8>(data.at(index)) : -1;
}

// The size of data that is a fixed header followed by a byte count at countIndex and that many bytes.
int withCount(const QModbusPdu &pdu, int header, int countIndex) {
    const int count = pduByte(pdu, countIndex);
    return count < 0 ? -1 : header + count;
}

// Read Device Identification (function 0x2B, MEI 0x0E): a header of six bytes, then objects of an id, a length and
// that many bytes.
int deviceIdentificationResponseSize(const QModbusPdu &pdu) {
    const int objects = pduByte(pdu, 5);
    if (objects < 0)
        return -1;
    int size = 6;
    for (int i = 0; i < objects; ++i) {
        const int length = pduByte(pdu, size + 1);
        if (length < 0)
            return -1;
        size += 2 + length;
    }
    return size;
}

} // namespace

/*!
    \class QModbusPdu
    \inmodule NtSerialBus
    \brief The QModbusPdu class is a Modbus protocol data unit: a function code and its data.
    \since 6.0

    The PDU is the part of a Modbus message that does not depend on the transport. QModbusRequest
    and QModbusResponse are the PDUs that clients and servers send; QModbusExceptionResponse is the
    response of a server that cannot carry out a request. A client builds requests itself from
    QModbusDataUnit objects; QModbusClient::sendRawRequest() sends one built by hand:

    \code
    QModbusRequest request(QModbusRequest::ReadHoldingRegisters, quint16(100), quint16(2));
    QModbusReply *reply = client->sendRawRequest(request, 1);
    \endcode

    encodeData() writes \c quint8 and \c quint16 values (and lists of them) big endian, as
    Modbus wants; decodeData() reads them back.

    \differences
    encodeData() and decodeData() also take \c QList<quint8> and \c QList<quint16>; a list that
    decodeData() fills takes the rest of the data. There is no operator>> for QDataStream.
    \enddifferences

    \sa QModbusRequest, QModbusResponse
*/

/*!
    \enum QModbusPdu::ExceptionCode

    This enum names the exceptions with which a server answers a request that it does not carry out.

    \value IllegalFunction The server does not support the function.
    \value IllegalDataAddress An address of the request is not in the data of the server.
    \value IllegalDataValue A value of the request is not allowed.
    \value ServerDeviceFailure The server failed while it carried out the request.
    \value Acknowledge The server accepted a long request and is still working on it.
    \value ServerDeviceBusy The server is busy with a long request.
    \value NegativeAcknowledge The server cannot carry out the programming request.
    \value MemoryParityError The server found a parity error in its memory.
    \value GatewayPathUnavailable A gateway has no path to the server.
    \value GatewayTargetDeviceFailedToRespond The server behind a gateway did not answer.
    \value ExtendedException The PDU is no exception response, or its exception code is missing.
*/

/*!
    \enum QModbusPdu::FunctionCode

    This enum names the function codes of the Modbus Application Protocol Specification 1.1b.

    \value Invalid No function: the PDU is not valid.
    \value ReadCoils Reads coils.
    \value ReadDiscreteInputs Reads discrete inputs.
    \value ReadHoldingRegisters Reads holding registers.
    \value ReadInputRegisters Reads input registers.
    \value WriteSingleCoil Writes one coil.
    \value WriteSingleRegister Writes one holding register.
    \value ReadExceptionStatus Reads the eight exception status bits (serial line only).
    \value Diagnostics Runs a diagnostic (serial line only).
    \value GetCommEventCounter Reads the event counter (serial line only).
    \value GetCommEventLog Reads the event log (serial line only).
    \value WriteMultipleCoils Writes several coils.
    \value WriteMultipleRegisters Writes several holding registers.
    \value ReportServerId Reads the identity of the server (serial line only).
    \value ReadFileRecord Reads file records.
    \value WriteFileRecord Writes file records.
    \value MaskWriteRegister Changes bits of a holding register.
    \value ReadWriteMultipleRegisters Writes and then reads holding registers in one request.
    \value ReadFifoQueue Reads a queue of holding registers.
    \value EncapsulatedInterfaceTransport Carries other protocols, such as Read Device Identification.
    \value UndefinedFunctionCode The first value that is no function code.
*/

/*!
    \variable QModbusPdu::ExceptionByte

    The bit, 0x80, that a server sets in the function code of an exception response.
*/

/*!
    \fn QModbusPdu::QModbusPdu()

    Constructs an invalid PDU.
*/

/*!
    \fn QModbusPdu::QModbusPdu(FunctionCode code, const QByteArray &newData)

    Constructs a PDU of the function \a code with the data \a newData.
*/

/*!
    \fn template <typename... Args> QModbusPdu::QModbusPdu(FunctionCode code, Args... newData)

    Constructs a PDU of the function \a code with \a newData encoded as by encodeData().
*/

/*!
    \fn QModbusPdu::QModbusPdu(const QModbusPdu &other)

    Constructs a copy of \a other.
*/

/*!
    \fn QModbusPdu &QModbusPdu::operator=(const QModbusPdu &other)

    Assigns \a other to this PDU and returns a reference to it.
*/

/*!
    \fn void QModbusPdu::setExceptionFunctionCode(FunctionCode code)
    \internal

    Sets the function code to \a code with ExceptionByte set.
*/

/*!
    Destroys the PDU.
*/
QModbusPdu::~QModbusPdu() = default;

/*!
    Returns \c true if the PDU has a function code from ReadCoils to below UndefinedFunctionCode and
    at most 252 bytes of data; otherwise returns \c false.
*/
bool QModbusPdu::isValid() const {
    return m_code >= ReadCoils && m_code < UndefinedFunctionCode && m_data.size() < 253;
}

/*!
    \fn bool QModbusPdu::isException() const

    Returns \c true if the PDU is an exception response; otherwise returns \c false.
*/

/*!
    Returns the exception code of an exception response, or ExtendedException if the PDU is no
    exception response or carries no code.
*/
QModbusPdu::ExceptionCode QModbusPdu::exceptionCode() const {
    if (!isException() || m_data.isEmpty())
        return ExtendedException;
    return static_cast<ExceptionCode>(static_cast<quint8>(m_data.at(0)));
}

/*!
    \fn qint16 QModbusPdu::size() const

    Returns the size of the PDU in bytes: its data and the byte of the function code.
*/

/*!
    \fn qint16 QModbusPdu::dataSize() const

    Returns the size of the data of the PDU in bytes.
*/

/*!
    \fn QModbusPdu::FunctionCode QModbusPdu::functionCode() const

    Returns the function code of the PDU, without the exception bit.
*/

/*!
    \fn void QModbusPdu::setFunctionCode(FunctionCode code)

    Sets the function code of the PDU to \a code.
*/

/*!
    \fn QByteArray QModbusPdu::data() const

    Returns the data of the PDU.
*/

/*!
    \fn void QModbusPdu::setData(const QByteArray &newData)

    Sets the data of the PDU to \a newData.
*/

/*!
    \fn template <typename... Args> void QModbusPdu::encodeData(Args... newData)

    Replaces the data of the PDU with \a newData, \c quint8 and \c quint16 values (or lists of
    them) written big endian.
*/

/*!
    \fn template <typename... Args> void QModbusPdu::decodeData(Args &&...newData) const

    Reads the data of the PDU into \a newData, pointers to \c quint8 and \c quint16 values (or
    lists of them, which take the rest). Values beyond the end of the data read as 0.
*/

/*!
    \class QModbusRequest
    \inmodule NtSerialBus
    \brief The QModbusRequest class is a Modbus request.
    \since 6.0

    \differences
    None known.
    \enddifferences

    \sa QModbusPdu, QModbusClient::sendRawRequest()
*/

/*!
    \typedef QModbusRequest::CalcFuncPtr

    A function that returns the expected size of the data of a request, or -1 if it cannot tell.
*/

/*!
    \fn QModbusRequest::QModbusRequest()

    Constructs an invalid request.
*/

/*!
    \fn QModbusRequest::QModbusRequest(const QModbusPdu &pdu)

    Constructs a request from \a pdu.
*/

/*!
    \fn QModbusRequest::QModbusRequest(FunctionCode code, const QByteArray &newData)

    Constructs a request of the function \a code with the data \a newData.
*/

/*!
    \fn template <typename... Args> QModbusRequest::QModbusRequest(FunctionCode code, Args... newData)

    Constructs a request of the function \a code with \a newData encoded as by encodeData().
*/

/*!
    Returns the smallest size of the data of a request of the function of \a request, or -1 if the
    function is not a standard one.
*/
int QModbusRequest::minimumDataSize(const QModbusRequest &request) {
    switch (request.functionCode()) {
    case ReadCoils:
    case ReadDiscreteInputs:
    case ReadHoldingRegisters:
    case ReadInputRegisters:
    case WriteSingleCoil:
    case WriteSingleRegister:
    case Diagnostics:
        return 4;
    case ReadExceptionStatus:
    case GetCommEventCounter:
    case GetCommEventLog:
    case ReportServerId:
        return 0;
    case WriteMultipleCoils:
        return 6;
    case WriteMultipleRegisters:
        return 7;
    case ReadFileRecord:
        return 8;
    case WriteFileRecord:
        return 10;
    case MaskWriteRegister:
        return 6;
    case ReadWriteMultipleRegisters:
        return 11;
    case ReadFifoQueue:
    case EncapsulatedInterfaceTransport:
        return 2;
    default:
        return -1;
    }
}

/*!
    Returns the size that the data of \a request must have, from its function code and, where the
    size varies, the byte count in its data; or -1 if it cannot tell yet, for example because the
    byte count has not arrived. A function registered with registerDataSizeCalculator() decides for
    its function code.
*/
int QModbusRequest::calculateDataSize(const QModbusRequest &request) {
    {
        Calculators &c = calculators();
        const std::lock_guard<std::mutex> lock(c.mutex);
        const auto it = c.requests.constFind(request.functionCode());
        if (it != c.requests.cend())
            return (*it)(request);
    }
    if (request.isException())
        return 1;
    switch (request.functionCode()) {
    case WriteMultipleCoils:
    case WriteMultipleRegisters:
        return withCount(request, 5, 4);
    case ReadFileRecord:
    case WriteFileRecord:
        return withCount(request, 1, 0);
    case ReadWriteMultipleRegisters:
        return withCount(request, 9, 8);
    case EncapsulatedInterfaceTransport:
        // Read Device Identification asks with three bytes; other MEI types are not known.
        return pduByte(request, 0) == 0x0E ? 3 : -1;
    default:
        return minimumDataSize(request);
    }
}

/*!
    Registers \a func to calculate the size of the data of requests of the function \a fc, such
    as a private function of a device; nullptr removes it.
*/
void QModbusRequest::registerDataSizeCalculator(FunctionCode fc, CalcFuncPtr func) {
    Calculators &c = calculators();
    const std::lock_guard<std::mutex> lock(c.mutex);
    if (func)
        c.requests.insert(fc, func);
    else
        c.requests.remove(fc);
}

/*!
    \class QModbusResponse
    \inmodule NtSerialBus
    \brief The QModbusResponse class is a Modbus response.
    \since 6.0

    \differences
    None known.
    \enddifferences

    \sa QModbusPdu, QModbusReply::rawResult()
*/

/*!
    \typedef QModbusResponse::CalcFuncPtr

    A function that returns the expected size of the data of a response, or -1 if it cannot tell.
*/

/*!
    \fn QModbusResponse::QModbusResponse()

    Constructs an invalid response.
*/

/*!
    \fn QModbusResponse::QModbusResponse(const QModbusPdu &pdu)

    Constructs a response from \a pdu.
*/

/*!
    \fn QModbusResponse::QModbusResponse(FunctionCode code, const QByteArray &newData)

    Constructs a response of the function \a code with the data \a newData.
*/

/*!
    \fn template <typename... Args> QModbusResponse::QModbusResponse(FunctionCode code, Args... newData)

    Constructs a response of the function \a code with \a newData encoded as by encodeData().
*/

/*!
    Returns the smallest size of the data of a response of the function of \a response, or -1 if
    the function is not a standard one.
*/
int QModbusResponse::minimumDataSize(const QModbusResponse &response) {
    if (response.isException())
        return 1;
    switch (response.functionCode()) {
    case ReadCoils:
    case ReadDiscreteInputs:
    case ReadHoldingRegisters:
    case ReadInputRegisters:
    case GetCommEventLog:
    case ReportServerId:
    case ReadFileRecord:
    case WriteFileRecord:
    case ReadWriteMultipleRegisters:
        return 2;
    case WriteSingleCoil:
    case WriteSingleRegister:
    case Diagnostics:
    case GetCommEventCounter:
    case WriteMultipleCoils:
    case WriteMultipleRegisters:
        return 4;
    case ReadExceptionStatus:
        return 1;
    case MaskWriteRegister:
        return 6;
    case ReadFifoQueue:
        return 4;
    case EncapsulatedInterfaceTransport:
        return 2;
    default:
        return -1;
    }
}

/*!
    Returns the size that the data of \a response must have, from its function code and, where the
    size varies, the byte count in its data; or -1 if it cannot tell yet. A function registered
    with registerDataSizeCalculator() decides for its function code.
*/
int QModbusResponse::calculateDataSize(const QModbusResponse &response) {
    {
        Calculators &c = calculators();
        const std::lock_guard<std::mutex> lock(c.mutex);
        const auto it = c.responses.constFind(response.functionCode());
        if (it != c.responses.cend())
            return (*it)(response);
    }
    if (response.isException())
        return 1;
    switch (response.functionCode()) {
    case ReadCoils:
    case ReadDiscreteInputs:
    case ReadHoldingRegisters:
    case ReadInputRegisters:
    case GetCommEventLog:
    case ReportServerId:
    case ReadFileRecord:
    case WriteFileRecord:
    case ReadWriteMultipleRegisters:
        return withCount(response, 1, 0);
    case ReadFifoQueue: {
        const int high = pduByte(response, 0);
        const int low = pduByte(response, 1);
        return high < 0 || low < 0 ? -1 : 2 + ((high << 8) | low);
    }
    case EncapsulatedInterfaceTransport:
        return pduByte(response, 0) == 0x0E ? deviceIdentificationResponseSize(response) : -1;
    default:
        return minimumDataSize(response);
    }
}

/*!
    Registers \a func to calculate the size of the data of responses of the function \a fc;
    nullptr removes it.
*/
void QModbusResponse::registerDataSizeCalculator(FunctionCode fc, CalcFuncPtr func) {
    Calculators &c = calculators();
    const std::lock_guard<std::mutex> lock(c.mutex);
    if (func)
        c.responses.insert(fc, func);
    else
        c.responses.remove(fc);
}

/*!
    \class QModbusExceptionResponse
    \inmodule NtSerialBus
    \brief The QModbusExceptionResponse class is the response of a server that does not carry out a
    request.
    \since 6.0

    Its function code is that of the request with ExceptionByte set, and its data the exception
    code:

    \code
    return QModbusExceptionResponse(request.functionCode(), QModbusPdu::IllegalDataAddress);
    \endcode

    \differences
    None known.
    \enddifferences
*/

/*!
    \fn QModbusExceptionResponse::QModbusExceptionResponse()

    Constructs an invalid exception response.
*/

/*!
    \fn QModbusExceptionResponse::QModbusExceptionResponse(const QModbusPdu &pdu)

    Constructs an exception response from \a pdu.
*/

/*!
    \fn QModbusExceptionResponse::QModbusExceptionResponse(FunctionCode fc, ExceptionCode ec)

    Constructs the exception response \a ec to a request of the function \a fc.
*/

/*!
    \fn void QModbusExceptionResponse::setFunctionCode(FunctionCode c)

    Sets the function code to \a c with ExceptionByte set.
*/

/*!
    \fn void QModbusExceptionResponse::setExceptionCode(ExceptionCode ec)

    Sets the exception code to \a ec.
*/

// Writes the function code and data of pdu to stream, as one byte and the bytes of the data. (ndoc cannot document
// global functions yet.)
QDataStream &operator<<(QDataStream &stream, const QModbusPdu &pdu) {
    stream << static_cast<quint8>(pdu.functionCode() | (pdu.isException() ? QModbusPdu::ExceptionByte : 0));
    const QByteArray data = pdu.data();
    stream.writeRawData(data.constData(), static_cast<int>(data.size()));
    return stream;
}

// Writes pdu to debug as the hex of its function code and data.
QDebug operator<<(QDebug debug, const QModbusPdu &pdu) {
    const auto code = static_cast<quint8>(pdu.functionCode() | (pdu.isException() ? QModbusPdu::ExceptionByte : 0));
    QByteArray bytes(1, static_cast<char>(code));
    bytes.append(pdu.data());
    debug << "QModbusPdu(" << bytes.toHex().constData() << ")";
    return debug;
}
