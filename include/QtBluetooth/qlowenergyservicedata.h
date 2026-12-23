// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothuuid.h>
#include <QtBluetooth/qlowenergycharacteristicdata.h>
#include <QtCore/qlist.h>

class QLowEnergyService;

class QLowEnergyServiceData {
public:
    enum ServiceType { ServiceTypePrimary = 0x2800, ServiceTypeSecondary = 0x2801 };

    QLowEnergyServiceData() = default;

    ServiceType type() const { return m_type; }
    void setType(ServiceType type) { m_type = type; }

    QBluetoothUuid uuid() const { return m_uuid; }
    void setUuid(const QBluetoothUuid &uuid) { m_uuid = uuid; }

    QList<QLowEnergyService *> includedServices() const { return m_included; }
    void setIncludedServices(const QList<QLowEnergyService *> &services) { m_included = services; }
    void addIncludedService(QLowEnergyService *service);

    QList<QLowEnergyCharacteristicData> characteristics() const { return m_characteristics; }
    void setCharacteristics(const QList<QLowEnergyCharacteristicData> &characteristics) {
        m_characteristics = characteristics;
    }
    void addCharacteristic(const QLowEnergyCharacteristicData &characteristic);

    bool isValid() const { return !m_uuid.isNull(); }

    friend bool operator==(const QLowEnergyServiceData &a, const QLowEnergyServiceData &b) {
        return a.m_type == b.m_type && a.m_uuid == b.m_uuid && a.m_included == b.m_included &&
               a.m_characteristics == b.m_characteristics;
    }
    friend bool operator!=(const QLowEnergyServiceData &a, const QLowEnergyServiceData &b) { return !(a == b); }

private:
    ServiceType m_type = ServiceTypePrimary;
    QBluetoothUuid m_uuid;
    QList<QLowEnergyService *> m_included;
    QList<QLowEnergyCharacteristicData> m_characteristics;
};
