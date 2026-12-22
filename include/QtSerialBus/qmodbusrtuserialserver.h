// MIT License - see LICENSE
#pragma once

#include <QtSerialBus/qmodbusserver.h>

class QModbusRtuSerialServerPrivate;

class QModbusRtuSerialServer : public QModbusServer {
    Q_OBJECT
public:
    explicit QModbusRtuSerialServer(QObject *parent = nullptr);
    ~QModbusRtuSerialServer() override;

    bool processesBroadcast() const override;

    int interFrameDelay() const;
    void setInterFrameDelay(int microseconds);

protected:
    explicit QModbusRtuSerialServer(QModbusRtuSerialServerPrivate &dd, QObject *parent = nullptr);

    bool open() override;
    void close() override;

    QModbusResponse processRequest(const QModbusPdu &request) override;
};
