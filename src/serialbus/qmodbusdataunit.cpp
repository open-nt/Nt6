// MIT License - see LICENSE
#include <QtSerialBus/qmodbusdataunit.h>

/*!
    \class QModbusDataUnit
    \inmodule NtSerialBus
    \brief The QModbusDataUnit class holds a range of the data of a Modbus server: its type, first
    address and values.
    \since 6.0

    A client reads with a unit that says what to read and gets one with the values back; it writes
    with a unit that holds the values. A server keeps its data in units (see QModbusServer::setMap()).

    \code
    QModbusDataUnit read(QModbusDataUnit::HoldingRegisters, 100, 4);      // 100 to 103
    QModbusDataUnit write(QModbusDataUnit::Coils, 0, QList<quint16>{1, 0, 1});
    \endcode

    Coils and discrete inputs hold one bit each, as a value of 0 or 1; registers hold 16 bits.

    \differences
    None known.
    \enddifferences

    \sa QModbusClient, QModbusServer
*/

/*!
    \enum QModbusDataUnit::RegisterType

    This enum names the four tables of Modbus data.

    \value Invalid No table: the unit is not valid.
    \value DiscreteInputs Bits that clients can read only.
    \value Coils Bits that clients can read and write.
    \value InputRegisters 16-bit registers that clients can read only.
    \value HoldingRegisters 16-bit registers that clients can read and write.
*/

/*!
    \fn QModbusDataUnit::QModbusDataUnit()

    Constructs an invalid unit.
*/

/*!
    Constructs a unit of the table \a type from address 0, with no values.
*/
QModbusDataUnit::QModbusDataUnit(RegisterType type) : QModbusDataUnit(type, 0, quint16(0)) {}

/*!
    Constructs a unit of the table \a type of \a newValueCount values, all 0, from the address
    \a newStartAddress.
*/
QModbusDataUnit::QModbusDataUnit(RegisterType type, int newStartAddress, quint16 newValueCount)
    : QModbusDataUnit(type, newStartAddress, QList<quint16>(newValueCount, 0)) {}

/*!
    Constructs a unit of the table \a type that holds \a newValues from the address
    \a newStartAddress.
*/
QModbusDataUnit::QModbusDataUnit(RegisterType type, int newStartAddress, const QList<quint16> &newValues)
    : m_type(type), m_startAddress(newStartAddress), m_values(newValues), m_valueCount(newValues.size()) {}

/*!
    \fn QModbusDataUnit::RegisterType QModbusDataUnit::registerType() const

    Returns the table of the unit.

    \sa setRegisterType()
*/

/*!
    \fn void QModbusDataUnit::setRegisterType(RegisterType type)

    Sets the table of the unit to \a type.

    \sa registerType()
*/

/*!
    \fn int QModbusDataUnit::startAddress() const

    Returns the address of the first value of the unit, or -1 if it has none.

    \sa setStartAddress()
*/

/*!
    \fn void QModbusDataUnit::setStartAddress(int newAddress)

    Sets the address of the first value of the unit to \a newAddress.

    \sa startAddress()
*/

/*!
    \fn QList<quint16> QModbusDataUnit::values() const

    Returns the values of the unit.

    \sa setValues(), value()
*/

/*!
    Sets the values of the unit to \a newValues, and the value count to their number.

    \sa values(), valueCount()
*/
void QModbusDataUnit::setValues(const QList<quint16> &newValues) {
    m_values = newValues;
    m_valueCount = newValues.size();
}

/*!
    \fn qsizetype QModbusDataUnit::valueCount() const

    Returns the number of values of the unit: how many a read asks for, or how many it holds.

    \sa setValueCount()
*/

/*!
    \fn void QModbusDataUnit::setValueCount(qsizetype newCount)

    Sets the number of values of the unit to \a newCount. The values themselves are not changed.

    \sa valueCount()
*/

/*!
    Sets the value at \a index to \a newValue. Does nothing if \a index is out of range.

    \sa value()
*/
void QModbusDataUnit::setValue(qsizetype index, quint16 newValue) {
    if (index >= 0 && index < m_values.size())
        m_values[index] = newValue;
}

/*!
    Returns the value at \a index, or 0 if \a index is out of range.

    \sa setValue()
*/
quint16 QModbusDataUnit::value(qsizetype index) const {
    return index >= 0 && index < m_values.size() ? m_values.at(index) : quint16(0);
}

/*!
    \fn bool QModbusDataUnit::isValid() const

    Returns \c true if the unit has a table and a start address; otherwise returns \c false.
*/
