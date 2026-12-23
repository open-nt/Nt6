// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>

#include "qbluetoothaddress.h"
#include "qbluetoothuuid.h"

class QBluetoothDeviceInfo {
public:
    enum CoreConfiguration {
        UnknownCoreConfiguration = 0x0,
        LowEnergyCoreConfiguration = 0x01,
        BaseRateCoreConfiguration = 0x02,
        BaseRateAndLowEnergyCoreConfiguration = 0x03,
    };
    Q_DECLARE_FLAGS(CoreConfigurations, CoreConfiguration)

    enum class Field { None = 0x0, RSSI = 0x1, ManufacturerData = 0x2, ServiceData = 0x4, All = 0x7fff };
    Q_DECLARE_FLAGS(Fields, Field)

    QBluetoothDeviceInfo() = default;
    QBluetoothDeviceInfo(const QBluetoothAddress &address, const QString &name, quint32 classOfDevice);

    bool isValid() const { return m_valid; }
    bool isCached() const { return m_cached; }
    void setCached(bool cached) { m_cached = cached; }

    QBluetoothAddress address() const { return m_address; }
    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; }
    quint32 classOfDevice() const { return m_classOfDevice; }

    qint16 rssi() const { return m_rssi; }
    void setRssi(qint16 signal) { m_rssi = signal; }

    QList<QBluetoothUuid> serviceUuids() const { return m_serviceUuids; }
    void setServiceUuids(const QList<QBluetoothUuid> &uuids) { m_serviceUuids = uuids; }

    CoreConfigurations coreConfigurations() const { return m_coreConfigurations; }
    void setCoreConfigurations(CoreConfigurations configurations) { m_coreConfigurations = configurations; }

    friend bool operator==(const QBluetoothDeviceInfo &a, const QBluetoothDeviceInfo &b) {
        return a.m_valid == b.m_valid && a.m_address == b.m_address && a.m_name == b.m_name &&
               a.m_classOfDevice == b.m_classOfDevice && a.m_rssi == b.m_rssi && a.m_serviceUuids == b.m_serviceUuids &&
               a.m_coreConfigurations == b.m_coreConfigurations && a.m_cached == b.m_cached;
    }
    friend bool operator!=(const QBluetoothDeviceInfo &a, const QBluetoothDeviceInfo &b) { return !(a == b); }

private:
    QBluetoothAddress m_address;
    QString m_name;
    quint32 m_classOfDevice = 0;
    qint16 m_rssi = 0;
    QList<QBluetoothUuid> m_serviceUuids;
    CoreConfigurations m_coreConfigurations = UnknownCoreConfiguration;
    bool m_valid = false;
    bool m_cached = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetoothDeviceInfo::CoreConfigurations)
Q_DECLARE_OPERATORS_FOR_FLAGS(QBluetoothDeviceInfo::Fields)
Q_DECLARE_METATYPE(QBluetoothDeviceInfo)
