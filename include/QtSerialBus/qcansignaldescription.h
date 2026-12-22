// MIT License - see LICENSE
#pragma once

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qshareddata.h>
#include <QtCore/qstring.h>
#include <QtCore/qsysinfo.h>
#include <QtCore/qvariant.h>
#include <QtSerialBus/qcancommondefinitions.h>

class QCanSignalDescriptionPrivate;

class QCanSignalDescription {
public:
    struct MultiplexValueRange {
        QVariant minimum;
        QVariant maximum;
        friend bool operator==(const MultiplexValueRange &a, const MultiplexValueRange &b) {
            return a.minimum == b.minimum && a.maximum == b.maximum;
        }
        friend bool operator!=(const MultiplexValueRange &a, const MultiplexValueRange &b) { return !(a == b); }
    };
    using MultiplexValues = QList<MultiplexValueRange>;
    using MultiplexSignalValues = QHash<QString, MultiplexValues>;

    QCanSignalDescription();
    QCanSignalDescription(const QCanSignalDescription &other);
    QCanSignalDescription(QCanSignalDescription &&other) noexcept;
    ~QCanSignalDescription();
    QCanSignalDescription &operator=(const QCanSignalDescription &other);
    QCanSignalDescription &operator=(QCanSignalDescription &&other) noexcept;

    bool isValid() const;

    QString name() const;
    void setName(const QString &name);

    QString physicalUnit() const;
    void setPhysicalUnit(const QString &unit);

    QString receiver() const;
    void setReceiver(const QString &receiver);

    QString comment() const;
    void setComment(const QString &text);

    QtCanBus::DataSource dataSource() const;
    void setDataSource(QtCanBus::DataSource source);

    QSysInfo::Endian dataEndian() const;
    void setDataEndian(QSysInfo::Endian endian);

    QtCanBus::DataFormat dataFormat() const;
    void setDataFormat(QtCanBus::DataFormat format);

    quint16 startBit() const;
    void setStartBit(quint16 bit);

    quint16 bitLength() const;
    void setBitLength(quint16 length);

    double factor() const;
    void setFactor(double factor);

    double offset() const;
    void setOffset(double offset);

    double scaling() const;
    void setScaling(double scaling);

    double minimum() const;
    double maximum() const;
    void setRange(double minimum, double maximum);

    QtCanBus::MultiplexState multiplexState() const;
    void setMultiplexState(QtCanBus::MultiplexState state);

    MultiplexSignalValues multiplexSignals() const;
    void clearMultiplexSignals();
    void setMultiplexSignals(const MultiplexSignalValues &multiplexorSignals);
    void addMultiplexSignal(const QString &name, const MultiplexValues &ranges);
    void addMultiplexSignal(const QString &name, const QVariant &value);

private:
    QSharedDataPointer<QCanSignalDescriptionPrivate> d;
};
