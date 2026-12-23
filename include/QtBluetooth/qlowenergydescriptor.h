// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qpointer.h>

class QLowEnergyServicePrivate;

class QLowEnergyDescriptor {
public:
    QLowEnergyDescriptor() = default;

    bool isValid() const;
    QByteArray value() const;
    QBluetoothUuid uuid() const;
    QString name() const;
    QBluetoothUuid::DescriptorType type() const;

    friend bool operator==(const QLowEnergyDescriptor &a, const QLowEnergyDescriptor &b) {
        return a.m_service == b.m_service && a.m_characteristic == b.m_characteristic && a.m_handle == b.m_handle;
    }
    friend bool operator!=(const QLowEnergyDescriptor &a, const QLowEnergyDescriptor &b) { return !(a == b); }

private:
    friend class QLowEnergyService;
    friend class QLowEnergyServicePrivate;
    friend class QLowEnergyCharacteristic;
    QLowEnergyDescriptor(QLowEnergyServicePrivate *service, QLowEnergyHandle characteristic,
                         QLowEnergyHandle descriptor);

    QLowEnergyServicePrivate *service() const;

    QPointer<QObject> m_service; // the QLowEnergyServicePrivate
    QLowEnergyHandle m_characteristic = 0;
    QLowEnergyHandle m_handle = 0;
};
