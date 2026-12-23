// MIT License - see LICENSE
#pragma once

#include <QtBluetooth/qbluetoothaddress.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>

class QBluetoothHostInfo {
public:
    QBluetoothHostInfo() = default;

    QBluetoothAddress address() const { return m_address; }
    void setAddress(const QBluetoothAddress &address) { m_address = address; }
    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; }

    friend bool operator==(const QBluetoothHostInfo &a, const QBluetoothHostInfo &b) {
        return a.m_address == b.m_address && a.m_name == b.m_name;
    }
    friend bool operator!=(const QBluetoothHostInfo &a, const QBluetoothHostInfo &b) { return !(a == b); }

private:
    QBluetoothAddress m_address;
    QString m_name;
};

Q_DECLARE_METATYPE(QBluetoothHostInfo)
