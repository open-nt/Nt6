// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>

#include "qbluetoothdeviceinfo.h"
#include "qbluetoothuuid.h"

class QBluetoothServiceInfo {
public:
    enum Protocol { UnknownProtocol, L2capProtocol, RfcommProtocol };

    QBluetoothServiceInfo() = default;

    bool isValid() const;

    QBluetoothDeviceInfo device() const { return m_device; }
    void setDevice(const QBluetoothDeviceInfo &info) { m_device = info; }

    QBluetoothUuid serviceUuid() const { return m_uuid; }
    void setServiceUuid(const QBluetoothUuid &uuid) { m_uuid = uuid; }

    QString serviceName() const { return m_name; }
    void setServiceName(const QString &name) { m_name = name; }

    Protocol socketProtocol() const;
    int serverChannel() const;

private:
    QBluetoothDeviceInfo m_device;
    QBluetoothUuid m_uuid;
    QString m_name;
};
