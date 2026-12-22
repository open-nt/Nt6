// MIT License - see LICENSE
#pragma once

#include <QtSerialBus/qmodbusdataunit.h>
#include <QtSerialBus/qmodbusdevice.h>
#include <QtSerialBus/qmodbuspdu.h>
#include <QtSerialBus/qmodbusreply.h>

class QModbusClientPrivate;

class QModbusClient : public QModbusDevice {
    Q_OBJECT
public:
    explicit QModbusClient(QObject *parent = nullptr);
    ~QModbusClient() override;

    QModbusReply *sendReadRequest(const QModbusDataUnit &read, int serverAddress);
    QModbusReply *sendWriteRequest(const QModbusDataUnit &write, int serverAddress);
    QModbusReply *sendReadWriteRequest(const QModbusDataUnit &read, const QModbusDataUnit &write, int serverAddress);
    QModbusReply *sendRawRequest(const QModbusRequest &request, int serverAddress);

    int timeout() const;
    void setTimeout(int newTimeout);

    int numberOfRetries() const;
    void setNumberOfRetries(int number);

signals:
    /*!
        This signal is emitted when the timeout changes to \a newTimeout milliseconds.

        \sa timeout()
    */
    void timeoutChanged(int newTimeout) { emitSignal(&QModbusClient::timeoutChanged, newTimeout); }

protected:
    explicit QModbusClient(QModbusClientPrivate &dd, QObject *parent = nullptr);

    virtual bool processResponse(const QModbusResponse &response, QModbusDataUnit *data);
    virtual bool processPrivateResponse(const QModbusResponse &response, QModbusDataUnit *data);

private:
    friend class QModbusClientPrivate;
    QModbusClientPrivate *clientPrivate() const;
};
