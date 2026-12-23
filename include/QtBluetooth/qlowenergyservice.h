// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothuuid.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergydescriptor.h>
#include <QtCore/qobject.h>

class QLowEnergyServicePrivate;
class QLowEnergyController;
class QLowEnergyControllerPrivate;

class QLowEnergyService : public QObject {
    Q_OBJECT

public:
    enum ServiceType { PrimaryService = 0x0001, IncludedService = 0x0002 };
    Q_ENUM(ServiceType)
    Q_DECLARE_FLAGS(ServiceTypes, ServiceType)

    enum ServiceError {
        NoError = 0,
        OperationError,
        CharacteristicWriteError,
        DescriptorWriteError,
        UnknownError,
        CharacteristicReadError,
        DescriptorReadError
    };
    Q_ENUM(ServiceError)

    enum ServiceState {
        InvalidService = 0,
        RemoteService,
        RemoteServiceDiscovering,
        RemoteServiceDiscovered,
        LocalService,
        DiscoveryRequired = RemoteService,
        DiscoveringService = RemoteServiceDiscovering,
        ServiceDiscovered = RemoteServiceDiscovered
    };
    Q_ENUM(ServiceState)

    enum class DiscoveryMode { FullDiscovery, SkipValueDiscovery };
    Q_ENUM(DiscoveryMode)

    enum WriteMode { WriteWithResponse = 0, WriteWithoutResponse, WriteSigned };
    Q_ENUM(WriteMode)

    ~QLowEnergyService() override;

    QList<QBluetoothUuid> includedServices() const;

    QLowEnergyService::ServiceTypes type() const;
    QLowEnergyService::ServiceState state() const;

    QLowEnergyCharacteristic characteristic(const QBluetoothUuid &uuid) const;
    QList<QLowEnergyCharacteristic> characteristics() const;
    QBluetoothUuid serviceUuid() const;
    QString serviceName() const;

    void discoverDetails(DiscoveryMode mode = DiscoveryMode::FullDiscovery);

    ServiceError error() const;

    bool contains(const QLowEnergyCharacteristic &characteristic) const;
    void readCharacteristic(const QLowEnergyCharacteristic &characteristic);
    void writeCharacteristic(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue,
                             WriteMode mode = WriteWithResponse);

    bool contains(const QLowEnergyDescriptor &descriptor) const;
    void readDescriptor(const QLowEnergyDescriptor &descriptor);
    void writeDescriptor(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);

Q_SIGNALS:
    void stateChanged(QLowEnergyService::ServiceState newState);
    void characteristicChanged(const QLowEnergyCharacteristic &info, const QByteArray &value);
    void characteristicRead(const QLowEnergyCharacteristic &info, const QByteArray &value);
    void characteristicWritten(const QLowEnergyCharacteristic &info, const QByteArray &value);
    void descriptorRead(const QLowEnergyDescriptor &info, const QByteArray &value);
    void descriptorWritten(const QLowEnergyDescriptor &info, const QByteArray &value);
    void errorOccurred(QLowEnergyService::ServiceError error);

private:
    friend class QLowEnergyServicePrivate;
    friend class QLowEnergyControllerPrivate;
    explicit QLowEnergyService(QLowEnergyServicePrivate *d, QObject *parent = nullptr);

    QLowEnergyServicePrivate *d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QLowEnergyService::ServiceTypes)
