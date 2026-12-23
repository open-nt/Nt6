// MIT License - see LICENSE
#pragma once

#include <QtCore/qiodevice.h>

#include <memory>

#include "qbluetoothaddress.h"
#include "qbluetoothserviceinfo.h"
#include "qbluetoothuuid.h"

class QBluetoothSocketPrivate;

class QBluetoothSocket : public QIODevice {
    Q_OBJECT

public:
    enum class SocketState {
        UnconnectedState,
        ServiceLookupState,
        ConnectingState,
        ConnectedState,
        BoundState,
        ClosingState,
        ListeningState,
    };
    Q_ENUM(SocketState)

    enum class SocketError {
        NoSocketError = -2,
        UnknownSocketError = -1,
        RemoteHostClosedError = 1,
        HostNotFoundError = 2,
        ServiceNotFoundError = 9,
        NetworkError = 7,
        UnsupportedProtocolError = 8,
        OperationError = 19,
        MissingPermissionsError,
    };
    Q_ENUM(SocketError)

    explicit QBluetoothSocket(QBluetoothServiceInfo::Protocol socketType, QObject *parent = nullptr);
    explicit QBluetoothSocket(QObject *parent = nullptr);
    ~QBluetoothSocket() override;

    void abort();
    void close() override;
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override;
    qint64 bytesToWrite() const override;
    bool canReadLine() const override;

    void connectToService(const QBluetoothServiceInfo &service, OpenMode openMode = ReadWrite);
    void connectToService(const QBluetoothAddress &address, const QBluetoothUuid &uuid, OpenMode openMode = ReadWrite);
    void connectToService(const QBluetoothAddress &address, quint16 port, OpenMode openMode = ReadWrite);
    void disconnectFromService();

    QString localName() const;
    QBluetoothAddress localAddress() const;
    quint16 localPort() const;
    QString peerName() const;
    QBluetoothAddress peerAddress() const;
    quint16 peerPort() const;

    QBluetoothServiceInfo::Protocol socketType() const;
    SocketState state() const;
    SocketError error() const;

signals:
    void connected();
    void disconnected();
    void errorOccurred(QBluetoothSocket::SocketError error);
    void stateChanged(QBluetoothSocket::SocketState state);

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *data, qint64 maxSize) override;

private:
    friend class QBluetoothSocketPrivate;
    std::unique_ptr<QBluetoothSocketPrivate> d;
};
