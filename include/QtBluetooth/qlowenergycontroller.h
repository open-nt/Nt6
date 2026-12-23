// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>

#include <memory>

#include "qbluetoothaddress.h"
#include "qbluetoothdeviceinfo.h"
#include "qbluetoothuuid.h"
#include "qlowenergyconnectionparameters.h"
#include "qlowenergyservice.h"

class QLowEnergyAdvertisingData;
class QLowEnergyAdvertisingParameters;
class QLowEnergyServiceData;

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
    static QLowEnergyController *createCentral(const QBluetoothDeviceInfo &remoteDevice,
                                               const QBluetoothAddress &localDevice, QObject *parent = nullptr);
    static QLowEnergyController *createPeripheral(QObject *parent = nullptr);
    static QLowEnergyController *createPeripheral(const QBluetoothAddress &localDevice, QObject *parent = nullptr);

    QBluetoothAddress localAddress() const;
    QBluetoothAddress remoteAddress() const;
    QString remoteName() const;
    QBluetoothUuid remoteDeviceUuid() const;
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

    void startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                          const QLowEnergyAdvertisingData &advertisingData,
                          const QLowEnergyAdvertisingData &scanResponseData);
    void startAdvertising(const QLowEnergyAdvertisingParameters &parameters,
                          const QLowEnergyAdvertisingData &advertisingData);
    void stopAdvertising();
    QLowEnergyService *addService(const QLowEnergyServiceData &service, QObject *parent = nullptr);
    void requestConnectionUpdate(const QLowEnergyConnectionParameters &parameters);
    void readRssi();

signals:
    void connected();
    void disconnected();
    void stateChanged(QLowEnergyController::ControllerState state);
    void errorOccurred(QLowEnergyController::Error newError);
    void serviceDiscovered(const QBluetoothUuid &newService);
    void discoveryFinished();
    void mtuChanged(int mtu);
    void rssiRead(qint16 rssi);
    void connectionUpdated(const QLowEnergyConnectionParameters &parameters);

private:
    QLowEnergyController(Role role, const QBluetoothDeviceInfo &remoteDevice, const QBluetoothAddress &localDevice,
                         QObject *parent);
    friend class QLowEnergyControllerPrivate;
    std::unique_ptr<QLowEnergyControllerPrivate> d;
};
