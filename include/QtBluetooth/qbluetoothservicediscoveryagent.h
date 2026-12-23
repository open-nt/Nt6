// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qbluetoothserviceinfo.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qobject.h>

#include <memory>

class QBluetoothServiceDiscoveryAgentPrivate;

class QBluetoothServiceDiscoveryAgent : public QObject {
    Q_OBJECT

public:
    enum Error {
        NoError = 0,
        InputOutputError = 1,
        PoweredOffError = 2,
        InvalidBluetoothAdapterError = 3,
        MissingPermissionsError = 7,
        UnknownError = 100
    };
    Q_ENUM(Error)

    enum DiscoveryMode { MinimalDiscovery, FullDiscovery };
    Q_ENUM(DiscoveryMode)

    explicit QBluetoothServiceDiscoveryAgent(QObject *parent = nullptr);
    explicit QBluetoothServiceDiscoveryAgent(const QBluetoothAddress &deviceAdapter, QObject *parent = nullptr);
    ~QBluetoothServiceDiscoveryAgent() override;

    bool isActive() const;
    Error error() const;
    QString errorString() const;

    QList<QBluetoothServiceInfo> discoveredServices() const;

    void setUuidFilter(const QList<QBluetoothUuid> &uuids);
    void setUuidFilter(const QBluetoothUuid &uuid);
    QList<QBluetoothUuid> uuidFilter() const;
    bool setRemoteAddress(const QBluetoothAddress &address);
    QBluetoothAddress remoteAddress() const;

public Q_SLOTS:
    void start(QBluetoothServiceDiscoveryAgent::DiscoveryMode mode = MinimalDiscovery);
    void stop();
    void clear();

Q_SIGNALS:
    void serviceDiscovered(const QBluetoothServiceInfo &info);
    void finished();
    void canceled();
    void errorOccurred(QBluetoothServiceDiscoveryAgent::Error error);

private:
    friend class QBluetoothServiceDiscoveryAgentPrivate;
    std::unique_ptr<QBluetoothServiceDiscoveryAgentPrivate> d;
};
