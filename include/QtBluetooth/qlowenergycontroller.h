// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>

#include <memory>

#include "qbluetoothaddress.h"
#include "qbluetoothdeviceinfo.h"
#include "qbluetoothuuid.h"
#include "qlowenergyservice.h"

class QLowEnergyControllerPrivate;

class QLowEnergyController : public QObject {
    Q_OBJECT

public:
    enum Error {
        NoError,
        UnknownError,
        UnknownRemoteDeviceError,
        NetworkError,
        InvalidBluetoothAdapterError,
        ConnectionError,
        AdvertisingError,
        RemoteHostClosedError,
        AuthorizationError,
        MissingPermissionsError,
        RssiReadError,
    };
    Q_ENUM(Error)

    enum ControllerState {
        UnconnectedState = 0,
        ConnectingState,
        ConnectedState,
        DiscoveringState,
        DiscoveredState,
        ClosingState,
        AdvertisingState,
    };
    Q_ENUM(ControllerState)

    enum RemoteAddressType { PublicAddress = 0, RandomAddress };
    Q_ENUM(RemoteAddressType)

    enum Role { CentralRole, PeripheralRole };
    Q_ENUM(Role)

    ~QLowEnergyController() override;

    static QLowEnergyController *createCentral(const QBluetoothDeviceInfo &remoteDevice, QObject *parent = nullptr);

    QBluetoothAddress localAddress() const;
    QBluetoothAddress remoteAddress() const;
    QString remoteName() const;
    RemoteAddressType remoteAddressType() const;
    void setRemoteAddressType(RemoteAddressType type);
    Role role() const;
    ControllerState state() const;
    Error error() const;
    QString errorString() const;
    int mtu() const;

    void connectToDevice();
    void disconnectFromDevice();
    void discoverServices();
    QList<QBluetoothUuid> services() const;
    QLowEnergyService *createServiceObject(const QBluetoothUuid &service, QObject *parent = nullptr);

signals:
    void connected();
    void disconnected();
    void stateChanged(QLowEnergyController::ControllerState state);
    void errorOccurred(QLowEnergyController::Error newError);
    void serviceDiscovered(const QBluetoothUuid &newService);
    void discoveryFinished();
    void mtuChanged(int mtu);

private:
    explicit QLowEnergyController(const QBluetoothDeviceInfo &remoteDevice, QObject *parent);
    friend class QLowEnergyControllerPrivate;
    std::unique_ptr<QLowEnergyControllerPrivate> d;
};
