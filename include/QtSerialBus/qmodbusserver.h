// MIT License - see LICENSE
#pragma once

#include <QtCore/qvariant.h>
#include <QtSerialBus/qmodbusdataunit.h>
#include <QtSerialBus/qmodbusdevice.h>
#include <QtSerialBus/qmodbuspdu.h>

class QModbusServerPrivate;

class QModbusServer : public QModbusDevice {
    Q_OBJECT
public:
    enum Option {
        DiagnosticRegister,
        ExceptionStatusOffset,
        DeviceBusy,
        AsciiInputDelimiter,
        ListenOnlyMode,
        ServerIdentifier,
        RunIndicatorStatus,
        AdditionalData,
        DeviceIdentification,
        UserOption = 0x100
    };
    Q_ENUM(Option)

    explicit QModbusServer(QObject *parent = nullptr);
    ~QModbusServer() override;

    int serverAddress() const;
    void setServerAddress(int serverAddress);

    virtual bool processesBroadcast() const;

    virtual QVariant value(int option) const;
    virtual bool setValue(int option, const QVariant &newValue);

    virtual bool setMap(const QModbusDataUnitMap &map);

    bool setData(QModbusDataUnit::RegisterType table, quint16 address, quint16 data);
    bool setData(const QModbusDataUnit &unit);

    bool data(QModbusDataUnit::RegisterType table, quint16 address, quint16 *data) const;
    bool data(QModbusDataUnit *newData) const;

signals:
    /*!
        This signal is emitted when \a size values of \a table from \a address on have been written,
        by a client or by setData().
    */
    void dataWritten(QModbusDataUnit::RegisterType table, int address, int size) {
        emitSignal(&QModbusServer::dataWritten, table, address, size);
    }

protected:
    explicit QModbusServer(QModbusServerPrivate &dd, QObject *parent = nullptr);

    virtual bool writeData(const QModbusDataUnit &newData);
    virtual bool readData(QModbusDataUnit *newData) const;

    virtual QModbusResponse processRequest(const QModbusPdu &request);
    virtual QModbusResponse processPrivateRequest(const QModbusPdu &request);

private:
    friend class QModbusServerPrivate;
    QModbusServerPrivate *serverPrivate() const;
};
