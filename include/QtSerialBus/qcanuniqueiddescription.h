// MIT License - see LICENSE
#pragma once

#include <QtCore/qshareddata.h>
#include <QtCore/qsysinfo.h>
#include <QtSerialBus/qcancommondefinitions.h>

class QCanUniqueIdDescriptionPrivate;

class QCanUniqueIdDescription {
public:
    QCanUniqueIdDescription();
    QCanUniqueIdDescription(const QCanUniqueIdDescription &other);
    QCanUniqueIdDescription(QCanUniqueIdDescription &&other) noexcept;
    ~QCanUniqueIdDescription();
    QCanUniqueIdDescription &operator=(const QCanUniqueIdDescription &other);
    QCanUniqueIdDescription &operator=(QCanUniqueIdDescription &&other) noexcept;

    bool isValid() const;

    QtCanBus::DataSource source() const;
    void setSource(QtCanBus::DataSource source);

    quint16 startBit() const;
    void setStartBit(quint16 bit);

    quint8 bitLength() const;
    void setBitLength(quint8 length);

    QSysInfo::Endian endian() const;
    void setEndian(QSysInfo::Endian endian);

private:
    QSharedDataPointer<QCanUniqueIdDescriptionPrivate> d;
};
