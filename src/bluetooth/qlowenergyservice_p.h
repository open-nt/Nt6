// MIT License - see LICENSE
#pragma once

// The state of a QLowEnergyService: its characteristics and descriptors by handle. A remote service (central role)
// mirrors the org.bluez.GattService1 object of a connected device and its children; a local service (peripheral role)
// is what QLowEnergyController::addService() made of a QLowEnergyServiceData, exported to BlueZ by the controller's
// GATT application (qlowenergygattserver.cpp).
//
// QLowEnergyCharacteristic and QLowEnergyDescriptor hold a QPointer to this object and a handle, so that they become
// invalid when the service is deleted.

#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergydescriptor.h>
#include <QtBluetooth/qlowenergyservice.h>
#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>

class QLowEnergyControllerPrivate;

class QLowEnergyServicePrivate : public QObject {
public:
    struct Descriptor {
        QBluetoothUuid uuid;
        QByteArray value;
        QString path;          // remote: the BlueZ object, empty for a CCCD that BlueZ does not show; local: ours
        QStringList flags;     // remote: as BlueZ reports them
        bool readable = true;  // local
        bool writable = false; // local
        QBluetooth::AttAccessConstraints readConstraints;
        QBluetooth::AttAccessConstraints writeConstraints;
    };
    struct Characteristic {
        QBluetoothUuid uuid;
        QByteArray value;
        QLowEnergyCharacteristic::PropertyTypes properties;
        QString path;
        QMap<QLowEnergyHandle, Descriptor> descriptors;
        QBluetooth::AttAccessConstraints readConstraints;  // local
        QBluetooth::AttAccessConstraints writeConstraints; // local
        int minimumLength = 0;                             // local
        int maximumLength = 512;                           // local
        bool notifying = false;
    };

    QLowEnergyServicePrivate() = default;

    // Access to the private parts of the public classes, for the controller.
    static QLowEnergyServicePrivate *of(const QLowEnergyService *service) { return service->d; }
    static QLowEnergyService *create(QLowEnergyServicePrivate *data, QObject *parent) {
        return new QLowEnergyService(data, parent);
    }
    QLowEnergyCharacteristic characteristicObject(QLowEnergyHandle handle) {
        return QLowEnergyCharacteristic(this, handle);
    }
    QLowEnergyDescriptor descriptorObject(QLowEnergyHandle characteristic, QLowEnergyHandle descriptor) {
        return QLowEnergyDescriptor(this, characteristic, descriptor);
    }

    // Remote: fills the characteristics in from BlueZ's objects below `path`.
    void loadRemote();
    // The handle of a characteristic or descriptor by its object path, 0 if none.
    QLowEnergyHandle characteristicByPath(const QString &objectPath) const;

    void setState(QLowEnergyService::ServiceState newState);
    void setError(QLowEnergyService::ServiceError newError);

    // The remote operations.
    void readRemoteValues(QList<QPair<QLowEnergyHandle, QLowEnergyHandle>> pending, quint64 round);
    void remotePropertiesChanged(const QString &objectPath, const QString &interface, const QVariantMap &changed);

    QLowEnergyService *q = nullptr;
    QPointer<QObject> controller; // the QLowEnergyControllerPrivate that made it
    QBluetoothUuid uuid;
    QString path;
    QList<QBluetoothUuid> includedUuids;
    QMap<QLowEnergyHandle, Characteristic> characteristics;
    QLowEnergyService::ServiceTypes type = QLowEnergyService::PrimaryService;
    QLowEnergyService::ServiceState state = QLowEnergyService::InvalidService;
    QLowEnergyService::ServiceError error = QLowEnergyService::NoError;
    quint64 round = 0;
    QLowEnergyHandle syntheticHandle = 0xf000; // for a CCCD that BlueZ does not show as an object
    bool local = false;
};

// The CCCD's uuid, which BlueZ keeps to itself: notifications are switched with StartNotify and StopNotify.
inline QBluetoothUuid cccdUuid() {
    return QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
}
