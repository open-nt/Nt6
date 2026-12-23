// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtSerialBus/qcanbusframe.h>
#include <QtSerialBus/qcancommondefinitions.h>
#include <QtSerialBus/qcanmessagedescription.h>
#include <QtSerialBus/qcanuniqueiddescription.h>

#include <memory>

class QCanFrameProcessorPrivate;

class QCanFrameProcessor {
public:
    enum class Error : quint8 { None = 0, InvalidFrame, UnsupportedFrameFormat, Decoding, Encoding };

    struct ParseResult {
        QtCanBus::UniqueId uniqueId = QtCanBus::UniqueId{0};
        QVariantMap signalValues;
    };

    QCanFrameProcessor();
    QCanFrameProcessor(const QCanFrameProcessor &) = delete;
    QCanFrameProcessor &operator=(const QCanFrameProcessor &) = delete;
    ~QCanFrameProcessor();

    QCanBusFrame prepareFrame(QtCanBus::UniqueId uniqueId, const QVariantMap &signalValues);
    ParseResult parseFrame(const QCanBusFrame &frame);

    Error error() const;
    QString errorString() const;
    QStringList warnings() const;

    QList<QCanMessageDescription> messageDescriptions() const;
    void addMessageDescriptions(const QList<QCanMessageDescription> &descriptions);
    void setMessageDescriptions(const QList<QCanMessageDescription> &descriptions);
    void clearMessageDescriptions();

    QCanUniqueIdDescription uniqueIdDescription() const;
    void setUniqueIdDescription(const QCanUniqueIdDescription &description);

private:
    std::unique_ptr<QCanFrameProcessorPrivate> d;
};
