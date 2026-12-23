// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qsharedpointer.h>
#include <QtCore/qstring.h>

#include "qbluetoothuuid.h"

class QLowEnergyServicePrivate;

class QLowEnergyDescriptor {
public:
    QLowEnergyDescriptor() = default;

    bool isValid() const;
    QBluetoothUuid uuid() const;
    QByteArray value() const;
    QString name() const;
    QBluetoothUuid::DescriptorType type() const;

    friend bool operator==(const QLowEnergyDescriptor &a, const QLowEnergyDescriptor &b) {
        return a.d == b.d && a.m_characteristic == b.m_characteristic && a.m_descriptor == b.m_descriptor;
    }
    friend bool operator!=(const QLowEnergyDescriptor &a, const QLowEnergyDescriptor &b) { return !(a == b); }

private:
    friend class QLowEnergyCharacteristic;
    friend class QLowEnergyService;
    friend class QLowEnergyServicePrivate;
    QLowEnergyDescriptor(const QSharedPointer<QLowEnergyServicePrivate> &service, qsizetype characteristic,
                         qsizetype descriptor)
        : d(service), m_characteristic(characteristic), m_descriptor(descriptor) {}

    QSharedPointer<QLowEnergyServicePrivate> d;
    qsizetype m_characteristic = -1;
    qsizetype m_descriptor = -1;
};
