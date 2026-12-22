// MIT License - see LICENSE
#pragma once

#include <QtSerialBus/qmodbusclient.h>

class QModbusRtuSerialClientPrivate;

class QModbusRtuSerialClient : public QModbusClient {
    Q_OBJECT
public:
    explicit QModbusRtuSerialClient(QObject *parent = nullptr);
    ~QModbusRtuSerialClient() override;

    int interFrameDelay() const;
    void setInterFrameDelay(int microseconds);

    int turnaroundDelay() const;
    void setTurnaroundDelay(int turnaroundDelay);

protected:
    explicit QModbusRtuSerialClient(QModbusRtuSerialClientPrivate &dd, QObject *parent = nullptr);

    bool open() override;
    void close() override;
};
