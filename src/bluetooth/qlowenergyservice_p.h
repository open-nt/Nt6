// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qlowenergyservice.h>
#include <QtCore/qpointer.h>

#include "qbluetoothbackend_p.h"

// One remote GATT service, shared by its QLowEnergyService and the characteristic and descriptor handles. The
// controller keeps weak references to route backend events by attribute id, and clears backend when it closes.
class QLowEnergyServicePrivate {
public:
    QtBluetoothPrivate::GattService data;
    QLowEnergyService::ServiceState state = QLowEnergyService::RemoteService;
    QLowEnergyService::ServiceError error = QLowEnergyService::NoError;
    QPointer<QLowEnergyService> q;
    QtBluetoothPrivate::CentralBackend *backend = nullptr;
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
