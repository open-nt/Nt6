// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtBluetooth/qlowenergydescriptor.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>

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
        ExtendedProperty = 0x80
    };
    Q_DECLARE_FLAGS(PropertyTypes, PropertyType)

    static const QByteArray CCCDDisable;
    static const QByteArray CCCDEnableNotification;
    static const QByteArray CCCDEnableIndication;

    QLowEnergyCharacteristic() = default;

    QString name() const;
    QBluetoothUuid uuid() const;
    QByteArray value() const;
    PropertyTypes properties() const;

    QLowEnergyDescriptor descriptor(const QBluetoothUuid &uuid) const;
    QLowEnergyDescriptor clientCharacteristicConfiguration() const;
    QList<QLowEnergyDescriptor> descriptors() const;

    bool isValid() const;

    friend bool operator==(const QLowEnergyCharacteristic &a, const QLowEnergyCharacteristic &b) {
        return a.m_service == b.m_service && a.m_handle == b.m_handle;
    }
    friend bool operator!=(const QLowEnergyCharacteristic &a, const QLowEnergyCharacteristic &b) { return !(a == b); }

private:
    friend class QLowEnergyService;
    friend class QLowEnergyServicePrivate;
    QLowEnergyCharacteristic(QLowEnergyServicePrivate *service, QLowEnergyHandle handle);

    QLowEnergyServicePrivate *service() const;

    QPointer<QObject> m_service; // the QLowEnergyServicePrivate
    QLowEnergyHandle m_handle = 0;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QLowEnergyCharacteristic::PropertyTypes)
