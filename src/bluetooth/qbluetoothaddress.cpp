// MIT License - see LICENSE
#include "qbluetoothaddress.h"

#include <QtCore/qstringlist.h>

/*!
    \class QBluetoothAddress
    \inmodule NtBluetooth
    \since 6.5
    \brief The QBluetoothAddress class holds a Bluetooth device address.

    A Bluetooth address is 48 bits, written as six hexadecimal bytes separated by colons, most significant first:

    \code
    QBluetoothAddress address(QStringLiteral("00:00:00:00:00:01"));
    address.toUInt64(); // 1
    \endcode

    \differences
    Nt Bluetooth is a subset of Qt Bluetooth for Bluetooth Low Energy (see \l{Using Nt Bluetooth}).
    \enddifferences
*/

/*!
    \fn QBluetoothAddress::QBluetoothAddress()
    Constructs a null address.
*/

/*!
    \fn QBluetoothAddress::QBluetoothAddress(quint64 address)
    Constructs an address from the low 48 bits of \a address.
*/

/*!
    Constructs an address from its text, \a address, as six hexadecimal bytes separated by colons (\c{XX:XX:XX:XX:XX:XX}).
    Text that is not an address gives a null address.
*/
QBluetoothAddress::QBluetoothAddress(const QString &address) {
    const QStringList bytes = address.split(QLatin1Char(':'));
    if (bytes.size() != 6)
        return;
    quint64 value = 0;
    for (const QString &byte : bytes) {
        bool ok = false;
        const uint b = byte.toUInt(&ok, 16);
        if (!ok || byte.size() != 2 || b > 0xFF)
            return;
        value = (value << 8) | b;
    }
    m_address = value;
}

/*!
    \fn bool QBluetoothAddress::isNull() const
    Returns \c true if the address is all zeros.
*/

/*!
    \fn void QBluetoothAddress::clear()
    Sets the address to all zeros.
*/

/*!
    \fn quint64 QBluetoothAddress::toUInt64() const
    Returns the address as a number.
*/

/*!
    Returns the address as six hexadecimal bytes in capitals, separated by colons.
*/
QString QBluetoothAddress::toString() const {
    QString text;
    for (int shift = 40; shift >= 0; shift -= 8) {
        if (!text.isEmpty())
            text += QLatin1Char(':');
        text += QStringLiteral("%1").arg(uint((m_address >> shift) & 0xFF), 2, 16, QLatin1Char('0')).toUpper();
    }
    return text;
}
