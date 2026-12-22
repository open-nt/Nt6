// MIT License - see LICENSE
#pragma once

#include <QtSerialBus/qmodbusclient.h>

class QModbusTcpClientPrivate;

class QModbusTcpClient : public QModbusClient {
    Q_OBJECT
public:
    explicit QModbusTcpClient(QObject *parent = nullptr);
    ~QModbusTcpClient() override;

protected:
    explicit QModbusTcpClient(QModbusTcpClientPrivate &dd, QObject *parent = nullptr);

    bool open() override;
    void close() override;
};
