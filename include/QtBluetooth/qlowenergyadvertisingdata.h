// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

class QLowEnergyAdvertisingData {
public:
    enum Discoverability { DiscoverabilityNone, DiscoverabilityLimited, DiscoverabilityGeneral };

    QLowEnergyAdvertisingData() = default;

    void setLocalName(const QString &name) { m_localName = name; }
    QString localName() const { return m_localName; }

    static quint16 invalidManufacturerId() { return 0xffff; }
    void setManufacturerData(quint16 id, const QByteArray &data) {
        m_manufacturerId = id;
        m_manufacturerData = data;
    }
    quint16 manufacturerId() const { return m_manufacturerId; }
    QByteArray manufacturerData() const { return m_manufacturerData; }

    void setIncludePowerLevel(bool doInclude) { m_includePowerLevel = doInclude; }
    bool includePowerLevel() const { return m_includePowerLevel; }

    void setDiscoverability(Discoverability mode) { m_discoverability = mode; }
    Discoverability discoverability() const { return m_discoverability; }

    void setServices(const QList<QBluetoothUuid> &services) { m_services = services; }
    QList<QBluetoothUuid> services() const { return m_services; }

    void setRawData(const QByteArray &data) { m_rawData = data; }
    QByteArray rawData() const { return m_rawData; }

    friend bool operator==(const QLowEnergyAdvertisingData &a, const QLowEnergyAdvertisingData &b) {
        return a.m_localName == b.m_localName && a.m_manufacturerId == b.m_manufacturerId &&
               a.m_manufacturerData == b.m_manufacturerData && a.m_includePowerLevel == b.m_includePowerLevel &&
               a.m_discoverability == b.m_discoverability && a.m_services == b.m_services && a.m_rawData == b.m_rawData;
    }
    friend bool operator!=(const QLowEnergyAdvertisingData &a, const QLowEnergyAdvertisingData &b) { return !(a == b); }

private:
    QString m_localName;
    QByteArray m_manufacturerData;
    QList<QBluetoothUuid> m_services;
    QByteArray m_rawData;
    quint16 m_manufacturerId = 0xffff;
    Discoverability m_discoverability = DiscoverabilityNone;
    bool m_includePowerLevel = false;
};
