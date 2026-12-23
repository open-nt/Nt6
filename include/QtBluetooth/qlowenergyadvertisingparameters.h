// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qlowenergycontroller.h>
#include <QtCore/qlist.h>

class QLowEnergyAdvertisingParameters {
public:
    enum Mode { AdvInd = 0x0, AdvScanInd = 0x2, AdvNonConnInd = 0x3 };

    enum FilterPolicy {
        IgnoreWhiteList = 0x00,
        UseWhiteListForScanning = 0x01,
        UseWhiteListForConnecting = 0x02,
        UseWhiteListForScanningAndConnecting = 0x03
    };

    struct AddressInfo {
        AddressInfo(const QBluetoothAddress &addr, QLowEnergyController::RemoteAddressType t)
            : address(addr), type(t) {}
        AddressInfo() = default;

        QBluetoothAddress address;
        QLowEnergyController::RemoteAddressType type = QLowEnergyController::PublicAddress;

        friend bool operator==(const AddressInfo &a, const AddressInfo &b) {
            return a.address == b.address && a.type == b.type;
        }
        friend bool operator!=(const AddressInfo &a, const AddressInfo &b) { return !(a == b); }
    };

    QLowEnergyAdvertisingParameters() = default;

    void setMode(Mode mode) { m_mode = mode; }
    Mode mode() const { return m_mode; }

    void setWhiteList(const QList<AddressInfo> &whiteList, FilterPolicy policy) {
        m_whiteList = whiteList;
        m_filterPolicy = policy;
    }
    QList<AddressInfo> whiteList() const { return m_whiteList; }
    FilterPolicy filterPolicy() const { return m_filterPolicy; }

    void setInterval(quint16 minimum, quint16 maximum);
    int minimumInterval() const { return m_minimumInterval; }
    int maximumInterval() const { return m_maximumInterval; }

    friend bool operator==(const QLowEnergyAdvertisingParameters &a, const QLowEnergyAdvertisingParameters &b) {
        return a.m_mode == b.m_mode && a.m_whiteList == b.m_whiteList && a.m_filterPolicy == b.m_filterPolicy &&
               a.m_minimumInterval == b.m_minimumInterval && a.m_maximumInterval == b.m_maximumInterval;
    }
    friend bool operator!=(const QLowEnergyAdvertisingParameters &a, const QLowEnergyAdvertisingParameters &b) {
        return !(a == b);
    }

private:
    QList<AddressInfo> m_whiteList;
    Mode m_mode = AdvInd;
    FilterPolicy m_filterPolicy = IgnoreWhiteList;
    int m_minimumInterval = 1280;
    int m_maximumInterval = 1280;
};
