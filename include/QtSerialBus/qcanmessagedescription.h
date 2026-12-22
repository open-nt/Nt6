// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qshareddata.h>
#include <QtCore/qstring.h>
#include <QtSerialBus/qcancommondefinitions.h>
#include <QtSerialBus/qcansignaldescription.h>

class QCanMessageDescriptionPrivate;

class QCanMessageDescription {
public:
    QCanMessageDescription();
    QCanMessageDescription(const QCanMessageDescription &other);
    QCanMessageDescription(QCanMessageDescription &&other) noexcept;
    ~QCanMessageDescription();
    QCanMessageDescription &operator=(const QCanMessageDescription &other);
    QCanMessageDescription &operator=(QCanMessageDescription &&other) noexcept;

    bool isValid() const;

    QtCanBus::UniqueId uniqueId() const;
    void setUniqueId(QtCanBus::UniqueId id);

    QString name() const;
    void setName(const QString &name);

    quint8 size() const;
    void setSize(quint8 size);

    QString transmitter() const;
    void setTransmitter(const QString &transmitter);

    QString comment() const;
    void setComment(const QString &text);

    QList<QCanSignalDescription> signalDescriptions() const;
    QCanSignalDescription signalDescriptionForName(const QString &name) const;
    void clearSignalDescriptions();
    void addSignalDescription(const QCanSignalDescription &description);
    void setSignalDescriptions(const QList<QCanSignalDescription> &descriptions);

private:
    QSharedDataPointer<QCanMessageDescriptionPrivate> d;
};
