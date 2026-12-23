// MIT License - see LICENSE
#pragma once

// QLowEnergyController on BlueZ. Central role: org.bluez.Device1.Connect and Disconnect, and the GattService1 objects
// below the device once ServicesResolved is true. Peripheral role: a GATT application (the services added with
// addService(), exported on the system bus and registered with GattManager1.RegisterApplication) and an advertisement
// (LEAdvertisement1, registered with LEAdvertisingManager1.RegisterAdvertisement); see qlowenergygattserver.cpp.

#include <QtBluetooth/qlowenergyadvertisingdata.h>
#include <QtBluetooth/qlowenergyadvertisingparameters.h>
#include <QtBluetooth/qlowenergycontroller.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>

#include <memory>

class QLowEnergyServicePrivate;
class NtGattApplication;

class QLowEnergyControllerPrivate : public QObject {
public:
    QLowEnergyControllerPrivate(QLowEnergyController *owner, QLowEnergyController::Role role,
                                const QBluetoothDeviceInfo &remoteDevice, const QBluetoothAddress &localDevice);
    ~QLowEnergyControllerPrivate() override;

    void setState(QLowEnergyController::ControllerState newState);
    void setError(QLowEnergyController::Error newError, const QString &text = QString());

    // Central role.
    void connectToDevice();
    void disconnectFromDevice();
    void discoverServices();
    void collectServices();
    void connectionLost();
    void propertiesChanged(const QString &objectPath, const QString &interface, const QVariantMap &changed);
    void updateMtu();

    // Peripheral role (qlowenergygattserver.cpp).
    QLowEnergyService *addService(const QLowEnergyServiceData &data, QObject *parent);
    void startAdvertising(const QLowEnergyAdvertisingParameters &parameters, const QLowEnergyAdvertisingData &data,
                          const QLowEnergyAdvertisingData &scanResponse);
    void stopAdvertising();
    void peripheralDeviceChanged(const QString &objectPath, const QVariantMap &changed);
    // Writes from the application to a local service.
    void writeLocalCharacteristic(QLowEnergyServicePrivate *service, QLowEnergyHandle handle, const QByteArray &value);

    QLowEnergyController *q;
    QLowEnergyController::Role role;
    QBluetoothDeviceInfo remote;
    QBluetoothAddress localAddress;
    QString adapter;
    QString device; // central: the remote device's object; peripheral: the central connected to us
    QString errorText;
    QLowEnergyController::ControllerState state = QLowEnergyController::UnconnectedState;
    QLowEnergyController::Error error = QLowEnergyController::NoError;
    QLowEnergyController::RemoteAddressType addressType = QLowEnergyController::PublicAddress;
    QMap<QBluetoothUuid, QString> servicePaths; // central: discovered services
    QList<QPointer<QLowEnergyService>> serviceObjects;
    int currentMtu = -1;
    quint64 round = 0;
    bool waitingForServices = false;

    // Peripheral role.
    NtGattApplication *application = nullptr; // owned; deleted in the destructor
    bool advertising = false;
};
