// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qlowenergyservice.h>
#include <QtBluetooth/qlowenergyservicedata.h>
#include <QtCore/qpointer.h>

#include "qbluetoothbackend_p.h"

// One GATT service, shared by its QLowEnergyService and the characteristic and descriptor handles. A remote service
// (the central role) talks to backend; the controller keeps weak references to route backend events by attribute id,
// and clears backend when it closes. A local service (the peripheral role, state LocalService) tells peripheral of
// the values the application sets; the controller keeps it alive and routes what centrals write.
class QLowEnergyServicePrivate {
public:
    QtBluetoothPrivate::GattService data;
    QLowEnergyService::ServiceState state = QLowEnergyService::RemoteService;
    QLowEnergyService::ServiceError error = QLowEnergyService::NoError;
    QPointer<QLowEnergyService> q;
    QtBluetoothPrivate::CentralBackend *backend = nullptr;
    QtBluetoothPrivate::PeripheralBackend *peripheral = nullptr;
    QList<QBluetoothUuid> includedUuids; // a local service's
    // Writes without response that are pending, by characteristic id: they report failures only.
    QList<QString> quietWrites;

    // The suffix of the id of a client configuration descriptor that Nt adds when the backend has none (BlueZ
    // keeps it to itself: notifications are switched with StartNotify).
    static QString cccdSuffix() { return QStringLiteral("#cccd"); }

    qsizetype characteristicIndex(const QString &id) const {
        for (qsizetype i = 0; i < data.characteristics.size(); ++i)
            if (data.characteristics.at(i).id == id)
                return i;
        return -1;
    }
    bool descriptorIndex(const QString &id, qsizetype *c, qsizetype *d) const {
        for (qsizetype i = 0; i < data.characteristics.size(); ++i) {
            const auto &descriptors = data.characteristics.at(i).descriptors;
            for (qsizetype j = 0; j < descriptors.size(); ++j)
                if (descriptors.at(j).id == id) {
                    *c = i;
                    *d = j;
                    return true;
                }
        }
        return false;
    }
    qsizetype cccdIndex(qsizetype c) const {
        const auto &descriptors = data.characteristics.at(c).descriptors;
        const QBluetoothUuid cccd(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
        for (qsizetype j = 0; j < descriptors.size(); ++j)
            if (descriptors.at(j).uuid == cccd)
                return j;
        return -1;
    }

    // Takes the details the backend found, adding a client configuration descriptor where one is missing.
    void setDetails(const QtBluetoothPrivate::GattService &details) {
        data.characteristics = details.characteristics;
        for (qsizetype i = 0; i < data.characteristics.size(); ++i) {
            auto &c = data.characteristics[i];
            if (!(c.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate)))
                continue;
            if (cccdIndex(i) >= 0)
                continue;
            c.descriptors.append({QBluetoothUuid(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration),
                                  QLowEnergyCharacteristic::CCCDDisable, c.id + cccdSuffix()});
        }
    }

    bool isLocal() const { return state == QLowEnergyService::LocalService; }
    bool hasDetails() const { return isLocal() || state == QLowEnergyService::RemoteServiceDiscovered; }

    // A local service from the data given to QLowEnergyController::addService(), with ids below \a id. A
    // characteristic that notifies or indicates gets a client configuration descriptor if it has none.
    static QtBluetoothPrivate::GattService fromData(const QLowEnergyServiceData &service, const QString &id) {
        QtBluetoothPrivate::GattService g;
        g.uuid = service.uuid();
        g.id = id;
        g.primary = service.type() == QLowEnergyServiceData::ServiceTypePrimary;
        const QBluetoothUuid cccd(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
        const QList<QLowEnergyCharacteristicData> characteristics = service.characteristics();
        for (qsizetype i = 0; i < characteristics.size(); ++i) {
            const QLowEnergyCharacteristicData &cd = characteristics.at(i);
            QtBluetoothPrivate::GattCharacteristic c;
            c.uuid = cd.uuid();
            c.properties = cd.properties();
            c.value = cd.value();
            c.id = id + QStringLiteral("/c%1").arg(i);
            c.readConstraints = cd.readConstraints();
            c.writeConstraints = cd.writeConstraints();
            c.minimumLength = cd.minimumValueLength();
            c.maximumLength = cd.maximumValueLength();
            bool hasCccd = false;
            const QList<QLowEnergyDescriptorData> descriptors = cd.descriptors();
            for (qsizetype j = 0; j < descriptors.size(); ++j) {
                const QLowEnergyDescriptorData &dd = descriptors.at(j);
                QtBluetoothPrivate::GattDescriptor d;
                d.uuid = dd.uuid();
                d.value = dd.value();
                d.id = c.id + QStringLiteral("/d%1").arg(j);
                d.readable = dd.isReadable();
                d.writable = dd.isWritable();
                d.readConstraints = dd.readConstraints();
                d.writeConstraints = dd.writeConstraints();
                hasCccd = hasCccd || d.uuid == cccd;
                c.descriptors.append(d);
            }
            if (!hasCccd && (c.properties & (QLowEnergyCharacteristic::Notify | QLowEnergyCharacteristic::Indicate))) {
                QtBluetoothPrivate::GattDescriptor d;
                d.uuid = cccd;
                d.value = QLowEnergyCharacteristic::CCCDDisable;
                d.id = c.id + cccdSuffix();
                d.writable = true;
                c.descriptors.append(d);
            }
            g.characteristics.append(c);
        }
        return g;
    }

    // Handles, made here because their constructors are private to the friends of the public classes.
    static QLowEnergyCharacteristic characteristicHandle(const QSharedPointer<QLowEnergyServicePrivate> &s,
                                                         qsizetype c) {
        return QLowEnergyCharacteristic(s, c);
    }
    static QLowEnergyDescriptor descriptorHandle(const QSharedPointer<QLowEnergyServicePrivate> &s, qsizetype c,
                                                 qsizetype d) {
        return QLowEnergyDescriptor(s, c, d);
    }

    void setState(QLowEnergyService::ServiceState s) {
        if (state == s)
            return;
        state = s;
        if (q)
            emit q->stateChanged(s);
    }
    void setError(QLowEnergyService::ServiceError e) {
        error = e;
        if (q)
            emit q->errorOccurred(e);
    }
};
