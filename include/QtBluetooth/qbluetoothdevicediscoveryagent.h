// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>

#include <memory>

#include "qbluetoothaddress.h"
#include "qbluetoothdeviceinfo.h"

class QBluetoothDeviceDiscoveryAgentPrivate;

class QBluetoothDeviceDiscoveryAgent : public QObject {
    Q_OBJECT

public:
    enum Error {
        NoError,
        InputOutputError,
        PoweredOffError,
        InvalidBluetoothAdapterError,
        UnsupportedPlatformError,
        UnsupportedDiscoveryMethod,
        LocationServiceTurnedOffError,
        MissingPermissionsError,
        UnknownError = 100,
    };
    Q_ENUM(Error)

    enum DiscoveryMethod { NoMethod = 0x0, ClassicMethod = 0x01, LowEnergyMethod = 0x02 };
    Q_DECLARE_FLAGS(DiscoveryMethods, DiscoveryMethod)
    Q_FLAG(DiscoveryMethods)

    explicit QBluetoothDeviceDiscoveryAgent(QObject *parent = nullptr);
    explicit QBluetoothDeviceDiscoveryAgent(const QBluetoothAddress &deviceAdapter, QObject *parent = nullptr);
    ~QBluetoothDeviceDiscoveryAgent() override;

    bool isActive() const;
    Error error() const;
    QString errorString() const;
    QList<QBluetoothDeviceInfo> discoveredDevices() const;

    void setLowEnergyDiscoveryTimeout(int msTimeout);
    int lowEnergyDiscoveryTimeout() const;

    static DiscoveryMethods supportedDiscoveryMethods();

public slots:
    void start();
    void start(QBluetoothDeviceDiscoveryAgent::DiscoveryMethods method);
    void stop();

signals:
    void deviceDiscovered(const QBluetoothDeviceInfo &info);
    void deviceUpdated(const QBluetoothDeviceInfo &info, QBluetoothDeviceInfo::Fields updatedFields);
    void finished();
    void errorOccurred(QBluetoothDeviceDiscoveryAgent::Error error);
    void canceled();

private:
    friend class QBluetoothDeviceDiscoveryAgentPrivate;
    std::unique_ptr<QBluetoothDeviceDiscoveryAgentPrivate> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetoothDeviceDiscoveryAgent::DiscoveryMethods)
