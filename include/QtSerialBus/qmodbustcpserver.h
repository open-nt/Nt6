// MIT License - see LICENSE
#pragma once

#include <QtSerialBus/qmodbusserver.h>

class QTcpSocket;
class QModbusTcpServerPrivate;

class QModbusTcpConnectionObserver {
public:
    virtual ~QModbusTcpConnectionObserver();
    virtual bool acceptNewConnection(QTcpSocket *newClient) = 0;
};

class QModbusTcpServer : public QModbusServer {
    Q_OBJECT
public:
    explicit QModbusTcpServer(QObject *parent = nullptr);
    ~QModbusTcpServer() override;

    void installConnectionObserver(QModbusTcpConnectionObserver *observer);

signals:
    /*!
        This signal is emitted when the client connected through \a modbusClient disconnects. The
        socket is deleted later.
    */
    void modbusClientDisconnected(QTcpSocket *modbusClient) {
        emitSignal(&QModbusTcpServer::modbusClientDisconnected, modbusClient);
    }

protected:
    explicit QModbusTcpServer(QModbusTcpServerPrivate &dd, QObject *parent = nullptr);

    bool open() override;
    void close() override;

    QModbusResponse processRequest(const QModbusPdu &request) override;
};
