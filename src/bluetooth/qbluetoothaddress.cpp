// MIT License - see LICENSE
#include <QtBluetooth/qbluetoothaddress.h>

#include <QtCore/qdebug.h>

/*!
    \class QBluetoothAddress
    \inmodule NtBluetooth
    \brief The QBluetoothAddress class holds the 48-bit address of a Bluetooth device.
    \since Nt 6.5

    An address is written as six bytes in hexadecimal, the most significant first, separated by colons, such as
    \c{"00:11:22:AA:BB:CC"}. toUInt64() gives it as a number, with the most significant byte of the address in bits 40
    to 47. The address \c{00:00:00:00:00:00} is the null address, which also stands for "no address" or "any local
    adapter".

    Addresses can be compared, ordered and used as keys of a QHash.

    \differences
    None known.
    \enddifferences

    \sa QBluetoothDeviceInfo, QBluetoothLocalDevice
*/

/*!
    \fn constexpr QBluetoothAddress::QBluetoothAddress() noexcept

    Constructs a null address.

    \sa isNull()
*/

/*!
    \fn constexpr QBluetoothAddress::QBluetoothAddress(quint64 address) noexcept

    Constructs an address from the number \a address, whose bits 0 to 47 hold the six bytes of the address, the most
    significant byte in bits 40 to 47. Higher bits are ignored.

    \sa toUInt64()
*/

namespace {

int hexValue(QChar c) {
    const char16_t u = c.unicode();
    if (u >= u'0' && u <= u'9')
        return int(u - u'0');
    if (u >= u'a' && u <= u'f')
        return int(u - u'a') + 10;
    if (u >= u'A' && u <= u'F')
        return int(u - u'A') + 10;
    return -1;
}

} // namespace

/*!
    Constructs an address from the text \a address: six bytes of two hexadecimal digits each, in upper or lower case,
    separated by colons, such as \c{"00:11:22:aa:bb:cc"}. Text in another form gives the null address.

    \sa toString()
*/
QBluetoothAddress::QBluetoothAddress(const QString &address) {
    if (address.size() != 17)
        return;
    quint64 value = 0;
    for (qsizetype i = 0; i < 17; ++i) {
        const QChar c = address.at(i);
        if (i % 3 == 2) {
            if (c != QLatin1Char(':'))
                return;
            continue;
        }
        const int digit = hexValue(c);
        if (digit < 0)
            return;
        value = (value << 4) | quint64(digit);
    }
    m_address = value;
}

/*!
    \fn bool QBluetoothAddress::isNull() const noexcept

    Returns \c true if this is the null address, \c{00:00:00:00:00:00}; otherwise returns \c false.
*/

/*!
    \fn void QBluetoothAddress::clear() noexcept

    Makes this the null address.
*/

/*!
    \fn quint64 QBluetoothAddress::toUInt64() const noexcept

    Returns the address as a number, the most significant byte in bits 40 to 47.

    \sa toString()
*/

/*!
    Returns the address as text: six bytes of two upper-case hexadecimal digits each, separated by colons, such as
    \c{"00:11:22:AA:BB:CC"}.

    \sa toUInt64()
*/
QString QBluetoothAddress::toString() const {
    static const char digits[] = "0123456789ABCDEF";
    QString text;
    text.reserve(17);
    for (int i = 5; i >= 0; --i) {
        const auto byte = static_cast<unsigned>((m_address >> (8 * i)) & 0xff);
        text.append(QLatin1Char(digits[byte >> 4]));
        text.append(QLatin1Char(digits[byte & 0xf]));
        if (i > 0)
            text.append(QLatin1Char(':'));
    }
    return text;
}

/*
    Writes the address to the debug stream, as toString() gives it.
*/
QDebug operator<<(QDebug debug, const QBluetoothAddress &address) {
    QDebugStateSaver saver(debug);
    debug.noquote() << address.toString();
    return debug;
}
