// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>

#include <type_traits>

class QDataStream;
class QDebug;

class QModbusPdu {
public:
    enum ExceptionCode {
        IllegalFunction = 0x01,
        IllegalDataAddress = 0x02,
        IllegalDataValue = 0x03,
        ServerDeviceFailure = 0x04,
        Acknowledge = 0x05,
        ServerDeviceBusy = 0x06,
        NegativeAcknowledge = 0x07,
        MemoryParityError = 0x08,
        GatewayPathUnavailable = 0x0A,
        GatewayTargetDeviceFailedToRespond = 0x0B,
        ExtendedException = 0xFF
    };

    enum FunctionCode {
        Invalid = 0x00,
        ReadCoils = 0x01,
        ReadDiscreteInputs = 0x02,
        ReadHoldingRegisters = 0x03,
        ReadInputRegisters = 0x04,
        WriteSingleCoil = 0x05,
        WriteSingleRegister = 0x06,
        ReadExceptionStatus = 0x07,
        Diagnostics = 0x08,
        GetCommEventCounter = 0x0B,
        GetCommEventLog = 0x0C,
        WriteMultipleCoils = 0x0F,
        WriteMultipleRegisters = 0x10,
        ReportServerId = 0x11,
        ReadFileRecord = 0x14,
        WriteFileRecord = 0x15,
        MaskWriteRegister = 0x16,
        ReadWriteMultipleRegisters = 0x17,
        ReadFifoQueue = 0x18,
        EncapsulatedInterfaceTransport = 0x2B,
        UndefinedFunctionCode = 0x100
    };

    static constexpr quint8 ExceptionByte = 0x80;

    QModbusPdu() = default;
    virtual ~QModbusPdu();

    bool isValid() const;
    bool isException() const { return (m_code & ExceptionByte) != 0; }
    ExceptionCode exceptionCode() const;

    qint16 size() const { return static_cast<qint16>(dataSize() + 1); }
    qint16 dataSize() const { return static_cast<qint16>(m_data.size()); }

    FunctionCode functionCode() const { return static_cast<FunctionCode>(m_code & ~int(ExceptionByte)); }
    virtual void setFunctionCode(FunctionCode code) { m_code = static_cast<int>(code); }

    QByteArray data() const { return m_data; }
    void setData(const QByteArray &newData) { m_data = newData; }

    template <typename... Args> void encodeData(Args... newData) {
        m_data.clear();
        (encodeOne(newData), ...);
    }

    template <typename... Args> void decodeData(Args &&...newData) const {
        qsizetype pos = 0;
        (decodeOne(pos, newData), ...);
    }

protected:
    QModbusPdu(FunctionCode code, const QByteArray &newData) : m_code(static_cast<int>(code)), m_data(newData) {}
    template <typename... Args> QModbusPdu(FunctionCode code, Args... newData) : m_code(static_cast<int>(code)) {
        encodeData(newData...);
    }
    QModbusPdu(const QModbusPdu &other) = default;
    QModbusPdu &operator=(const QModbusPdu &other) = default;

    void setExceptionFunctionCode(FunctionCode code) { m_code = ExceptionByte | static_cast<int>(code); }

private:
    void encodeOne(quint8 value) { m_data.append(static_cast<char>(value)); }
    void encodeOne(quint16 value) {
        m_data.append(static_cast<char>(value >> 8));
        m_data.append(static_cast<char>(value & 0xffu));
    }
    void encodeOne(const QList<quint8> &values) {
        for (quint8 v : values)
            encodeOne(v);
    }
    void encodeOne(const QList<quint16> &values) {
        for (quint16 v : values)
            encodeOne(v);
    }
    quint8 rawByte(qsizetype pos) const {
        return pos < m_data.size() ? static_cast<quint8>(m_data.at(pos)) : quint8(0);
    }
    void decodeOne(qsizetype &pos, quint8 *value) const { *value = rawByte(pos++); }
    void decodeOne(qsizetype &pos, quint16 *value) const {
        *value = static_cast<quint16>((rawByte(pos) << 8) | rawByte(pos + 1));
        pos += 2;
    }
    void decodeOne(qsizetype &pos, QList<quint8> *values) const {
        values->clear();
        while (pos < m_data.size())
            values->append(rawByte(pos++));
    }
    void decodeOne(qsizetype &pos, QList<quint16> *values) const {
        values->clear();
        while (pos + 1 < m_data.size()) {
            quint16 v = 0;
            decodeOne(pos, &v);
            values->append(v);
        }
    }

    int m_code = Invalid;
    QByteArray m_data;
};

class QModbusRequest : public QModbusPdu {
public:
    QModbusRequest() = default;
    QModbusRequest(const QModbusPdu &pdu) : QModbusPdu(pdu) {} // NOLINT(google-explicit-constructor): as in Qt
    explicit QModbusRequest(FunctionCode code, const QByteArray &newData = QByteArray()) : QModbusPdu(code, newData) {}
    template <typename... Args> QModbusRequest(FunctionCode code, Args... newData) : QModbusPdu(code, newData...) {}

    static int minimumDataSize(const QModbusRequest &request);
    static int calculateDataSize(const QModbusRequest &request);

    using CalcFuncPtr = int (*)(const QModbusRequest &);
    static void registerDataSizeCalculator(FunctionCode fc, CalcFuncPtr func);
};

class QModbusResponse : public QModbusPdu {
public:
    QModbusResponse() = default;
    QModbusResponse(const QModbusPdu &pdu) : QModbusPdu(pdu) {} // NOLINT(google-explicit-constructor): as in Qt
    explicit QModbusResponse(FunctionCode code, const QByteArray &newData = QByteArray()) : QModbusPdu(code, newData) {}
    template <typename... Args> QModbusResponse(FunctionCode code, Args... newData) : QModbusPdu(code, newData...) {}

    static int minimumDataSize(const QModbusResponse &response);
    static int calculateDataSize(const QModbusResponse &response);

    using CalcFuncPtr = int (*)(const QModbusResponse &);
    static void registerDataSizeCalculator(FunctionCode fc, CalcFuncPtr func);
};

class QModbusExceptionResponse : public QModbusResponse {
public:
    QModbusExceptionResponse() = default;
    QModbusExceptionResponse(const QModbusPdu &pdu) // NOLINT(google-explicit-constructor): as in Qt
        : QModbusResponse(pdu) {}
    QModbusExceptionResponse(FunctionCode fc, ExceptionCode ec) : QModbusResponse(fc, static_cast<quint8>(ec)) {
        setExceptionFunctionCode(fc);
    }

    void setFunctionCode(FunctionCode c) override { setExceptionFunctionCode(c); }
    void setExceptionCode(ExceptionCode ec) { setData(QByteArray(1, static_cast<char>(ec))); }
};

QDataStream &operator<<(QDataStream &stream, const QModbusPdu &pdu);
QDebug operator<<(QDebug debug, const QModbusPdu &pdu);

Q_DECLARE_METATYPE(QModbusPdu::ExceptionCode)
Q_DECLARE_METATYPE(QModbusPdu::FunctionCode)
