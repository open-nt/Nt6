// MIT License - see LICENSE
#pragma once

#include <QtCore/qhashfunctions.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>

class QDebug;

class QBluetoothAddress {
public:
    constexpr QBluetoothAddress() noexcept = default;
    constexpr explicit QBluetoothAddress(quint64 address) noexcept : m_address(address & 0xffffffffffffULL) {}
    explicit QBluetoothAddress(const QString &address);

    bool isNull() const noexcept { return m_address == 0; }
    void clear() noexcept { m_address = 0; }
    quint64 toUInt64() const noexcept { return m_address; }
    QString toString() const;

    friend bool operator==(const QBluetoothAddress &a, const QBluetoothAddress &b) noexcept {
        return a.m_address == b.m_address;
    }
    friend bool operator!=(const QBluetoothAddress &a, const QBluetoothAddress &b) noexcept {
        return a.m_address != b.m_address;
    }
    friend bool operator<(const QBluetoothAddress &a, const QBluetoothAddress &b) noexcept {
        return a.m_address < b.m_address;
    }
    friend size_t qHash(const QBluetoothAddress &key, size_t seed = 0) noexcept { return qHash(key.m_address, seed); }

private:
    quint64 m_address = 0;
};

QDebug operator<<(QDebug debug, const QBluetoothAddress &address);

Q_DECLARE_METATYPE(QBluetoothAddress)
