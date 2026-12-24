// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtBluetooth/qlowenergycharacteristic.h>
#include <QtBluetooth/qlowenergydescriptordata.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>

class QLowEnergyCharacteristicData {
public:
    QLowEnergyCharacteristicData() = default;

    QBluetoothUuid uuid() const { return m_uuid; }
    void setUuid(const QBluetoothUuid &uuid) { m_uuid = uuid; }

    QByteArray value() const { return m_value; }
    void setValue(const QByteArray &value) { m_value = value; }

    QLowEnergyCharacteristic::PropertyTypes properties() const { return m_properties; }
    void setProperties(QLowEnergyCharacteristic::PropertyTypes properties) { m_properties = properties; }

    QList<QLowEnergyDescriptorData> descriptors() const { return m_descriptors; }
    void setDescriptors(const QList<QLowEnergyDescriptorData> &descriptors) { m_descriptors = descriptors; }
    void addDescriptor(const QLowEnergyDescriptorData &descriptor);

    void setReadConstraints(QBluetooth::AttAccessConstraints constraints) { m_readConstraints = constraints; }
    QBluetooth::AttAccessConstraints readConstraints() const { return m_readConstraints; }

    void setWriteConstraints(QBluetooth::AttAccessConstraints constraints) { m_writeConstraints = constraints; }
    QBluetooth::AttAccessConstraints writeConstraints() const { return m_writeConstraints; }

    void setValueLength(int minimum, int maximum);
    int minimumValueLength() const { return m_minimumLength; }
    int maximumValueLength() const { return m_maximumLength; }

    bool isValid() const;

    friend bool operator==(const QLowEnergyCharacteristicData &a, const QLowEnergyCharacteristicData &b) {
        return a.m_uuid == b.m_uuid && a.m_value == b.m_value && a.m_properties == b.m_properties &&
               a.m_descriptors == b.m_descriptors && a.m_readConstraints == b.m_readConstraints &&
               a.m_writeConstraints == b.m_writeConstraints && a.m_minimumLength == b.m_minimumLength &&
               a.m_maximumLength == b.m_maximumLength;
    }
    friend bool operator!=(const QLowEnergyCharacteristicData &a, const QLowEnergyCharacteristicData &b) {
        return !(a == b);
    }

private:
    QBluetoothUuid m_uuid;
    QByteArray m_value;
    QLowEnergyCharacteristic::PropertyTypes m_properties;
    QList<QLowEnergyDescriptorData> m_descriptors;
    QBluetooth::AttAccessConstraints m_readConstraints;
    QBluetooth::AttAccessConstraints m_writeConstraints;
    int m_minimumLength = 0;
    int m_maximumLength = 512;
};
