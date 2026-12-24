// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetooth.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qbytearray.h>

class QLowEnergyDescriptorData {
public:
    QLowEnergyDescriptorData() = default;
    QLowEnergyDescriptorData(const QBluetoothUuid &uuid, const QByteArray &value);

    QByteArray value() const { return m_value; }
    void setValue(const QByteArray &value) { m_value = value; }

    QBluetoothUuid uuid() const { return m_uuid; }
    void setUuid(const QBluetoothUuid &uuid) { m_uuid = uuid; }

    bool isValid() const { return !m_uuid.isNull(); }

    void setReadPermissions(bool readable,
                            QBluetooth::AttAccessConstraints constraints = QBluetooth::AttAccessConstraints());
    bool isReadable() const { return m_readable; }
    QBluetooth::AttAccessConstraints readConstraints() const { return m_readConstraints; }

    void setWritePermissions(bool writable,
                             QBluetooth::AttAccessConstraints constraints = QBluetooth::AttAccessConstraints());
    bool isWritable() const { return m_writable; }
    QBluetooth::AttAccessConstraints writeConstraints() const { return m_writeConstraints; }

    friend bool operator==(const QLowEnergyDescriptorData &a, const QLowEnergyDescriptorData &b) {
        return a.m_uuid == b.m_uuid && a.m_value == b.m_value && a.m_readable == b.m_readable &&
               a.m_writable == b.m_writable && a.m_readConstraints == b.m_readConstraints &&
               a.m_writeConstraints == b.m_writeConstraints;
    }
    friend bool operator!=(const QLowEnergyDescriptorData &a, const QLowEnergyDescriptorData &b) { return !(a == b); }

private:
    QBluetoothUuid m_uuid;
    QByteArray m_value;
    QBluetooth::AttAccessConstraints m_readConstraints;
    QBluetooth::AttAccessConstraints m_writeConstraints;
    bool m_readable = true;
    bool m_writable = true;
};
