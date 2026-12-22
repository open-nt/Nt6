// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtCore/qmetatype.h>

class QModbusDataUnit {
public:
    enum RegisterType { Invalid, DiscreteInputs, Coils, InputRegisters, HoldingRegisters };

    QModbusDataUnit() = default;
    explicit QModbusDataUnit(RegisterType type);
    QModbusDataUnit(RegisterType type, int newStartAddress, quint16 newValueCount);
    QModbusDataUnit(RegisterType type, int newStartAddress, const QList<quint16> &newValues);

    RegisterType registerType() const { return m_type; }
    void setRegisterType(RegisterType type) { m_type = type; }

    int startAddress() const { return m_startAddress; }
    void setStartAddress(int newAddress) { m_startAddress = newAddress; }

    QList<quint16> values() const { return m_values; }
    void setValues(const QList<quint16> &newValues);

    qsizetype valueCount() const { return m_valueCount; }
    void setValueCount(qsizetype newCount) { m_valueCount = newCount; }

    void setValue(qsizetype index, quint16 newValue);
    quint16 value(qsizetype index) const;

    bool isValid() const { return m_type != Invalid && m_startAddress != -1; }

private:
    RegisterType m_type = Invalid;
    int m_startAddress = -1;
    QList<quint16> m_values;
    qsizetype m_valueCount = 0;
};

using QModbusDataUnitMap = QMap<QModbusDataUnit::RegisterType, QModbusDataUnit>;

Q_DECLARE_METATYPE(QModbusDataUnit::RegisterType)
Q_DECLARE_METATYPE(QModbusDataUnit)
