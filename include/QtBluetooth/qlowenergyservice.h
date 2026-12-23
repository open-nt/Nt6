// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qsharedpointer.h>

#include "qbluetoothuuid.h"
#include "qlowenergycharacteristic.h"
#include "qlowenergydescriptor.h"

class QLowEnergyServicePrivate;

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
        DescriptorReadError,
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
        ServiceDiscovered = RemoteServiceDiscovered,
    };
    Q_ENUM(ServiceState)

    enum DiscoveryMode { FullDiscovery, SkipValueDiscovery };
    Q_ENUM(DiscoveryMode)

    enum WriteMode { WriteWithResponse = 0, WriteWithoutResponse, WriteSigned };
    Q_ENUM(WriteMode)

    ~QLowEnergyService() override;

    QBluetoothUuid serviceUuid() const;
    QString serviceName() const;
    QList<QBluetoothUuid> includedServices() const;
    ServiceTypes type() const;
    ServiceState state() const;
    ServiceError error() const;

    QList<QLowEnergyCharacteristic> characteristics() const;
    QLowEnergyCharacteristic characteristic(const QBluetoothUuid &uuid) const;
    bool contains(const QLowEnergyCharacteristic &characteristic) const;
    bool contains(const QLowEnergyDescriptor &descriptor) const;

    void discoverDetails(QLowEnergyService::DiscoveryMode mode = QLowEnergyService::FullDiscovery);
    void readCharacteristic(const QLowEnergyCharacteristic &characteristic);
    void writeCharacteristic(const QLowEnergyCharacteristic &characteristic, const QByteArray &newValue,
                             QLowEnergyService::WriteMode mode = QLowEnergyService::WriteWithResponse);
    void readDescriptor(const QLowEnergyDescriptor &descriptor);
    void writeDescriptor(const QLowEnergyDescriptor &descriptor, const QByteArray &newValue);

signals:
    void stateChanged(QLowEnergyService::ServiceState newState);
    void characteristicChanged(const QLowEnergyCharacteristic &info, const QByteArray &value);
    void characteristicRead(const QLowEnergyCharacteristic &info, const QByteArray &value);
    void characteristicWritten(const QLowEnergyCharacteristic &info, const QByteArray &value);
    void descriptorRead(const QLowEnergyDescriptor &info, const QByteArray &value);
    void descriptorWritten(const QLowEnergyDescriptor &info, const QByteArray &value);
    void errorOccurred(QLowEnergyService::ServiceError error);

private:
    friend class QLowEnergyController;
    friend class QLowEnergyServicePrivate;
    QLowEnergyService(const QSharedPointer<QLowEnergyServicePrivate> &d, QObject *parent);
    QSharedPointer<QLowEnergyServicePrivate> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QLowEnergyService::ServiceTypes)
