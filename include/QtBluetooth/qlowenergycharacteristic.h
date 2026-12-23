// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qsharedpointer.h>
#include <QtCore/qstring.h>

#include "qbluetoothuuid.h"
#include "qlowenergydescriptor.h"

class QLowEnergyServicePrivate;

class QLowEnergyCharacteristic {
public:
    enum PropertyType {
        Unknown = 0x00,
        Broadcasting = 0x01,
        Read = 0x02,
        WriteNoResponse = 0x04,
        Write = 0x08,
        Notify = 0x10,
        Indicate = 0x20,
        WriteSigned = 0x40,
        ExtendedProperty = 0x80,
    };
    Q_DECLARE_FLAGS(PropertyTypes, PropertyType)

    static const QByteArray CCCDDisable;
    static const QByteArray CCCDEnableNotification;
    static const QByteArray CCCDEnableIndication;

    QLowEnergyCharacteristic() = default;

    bool isValid() const;
    QBluetoothUuid uuid() const;
    QString name() const;
    QByteArray value() const;
    PropertyTypes properties() const;
    QList<QLowEnergyDescriptor> descriptors() const;
    QLowEnergyDescriptor descriptor(const QBluetoothUuid &uuid) const;
    QLowEnergyDescriptor clientCharacteristicConfiguration() const;

    friend bool operator==(const QLowEnergyCharacteristic &a, const QLowEnergyCharacteristic &b) {
        return a.d == b.d && a.m_index == b.m_index;
    }
    friend bool operator!=(const QLowEnergyCharacteristic &a, const QLowEnergyCharacteristic &b) { return !(a == b); }

private:
    friend class QLowEnergyService;
    friend class QLowEnergyServicePrivate;
    QLowEnergyCharacteristic(const QSharedPointer<QLowEnergyServicePrivate> &service, qsizetype index)
        : d(service), m_index(index) {}

    QSharedPointer<QLowEnergyServicePrivate> d;
    qsizetype m_index = -1;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QLowEnergyCharacteristic::PropertyTypes)
