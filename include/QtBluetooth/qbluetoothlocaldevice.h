// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qbluetoothhostinfo.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>

#include <memory>

class QBluetoothLocalDevicePrivate;

class QBluetoothLocalDevice : public QObject {
    Q_OBJECT

public:
    enum Pairing { Unpaired, Paired, AuthorizedPaired };
    Q_ENUM(Pairing)

    enum HostMode { HostPoweredOff, HostConnectable, HostDiscoverable, HostDiscoverableLimitedInquiry };
    Q_ENUM(HostMode)

    enum Error { NoError, PairingError, MissingPermissionsError, UnknownError = 100 };
    Q_ENUM(Error)

    explicit QBluetoothLocalDevice(QObject *parent = nullptr);
    explicit QBluetoothLocalDevice(const QBluetoothAddress &address, QObject *parent = nullptr);
    ~QBluetoothLocalDevice() override;

    bool isValid() const;

    void requestPairing(const QBluetoothAddress &address, Pairing pairing);
    Pairing pairingStatus(const QBluetoothAddress &address) const;

    void setHostMode(QBluetoothLocalDevice::HostMode mode);
    HostMode hostMode() const;
    QList<QBluetoothAddress> connectedDevices() const;

    void powerOn();

    QString name() const;
    QBluetoothAddress address() const;

    static QList<QBluetoothHostInfo> allDevices();

Q_SIGNALS:
    void hostModeStateChanged(QBluetoothLocalDevice::HostMode state);
    void deviceConnected(const QBluetoothAddress &address);
    void deviceDisconnected(const QBluetoothAddress &address);
    void pairingFinished(const QBluetoothAddress &address, QBluetoothLocalDevice::Pairing pairing);
    void errorOccurred(QBluetoothLocalDevice::Error error);

private:
    friend class QBluetoothLocalDevicePrivate;
    std::unique_ptr<QBluetoothLocalDevicePrivate> d;
};
