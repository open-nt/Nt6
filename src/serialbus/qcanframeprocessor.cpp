// MIT License - see LICENSE
#include <QtSerialBus/qcanframeprocessor.h>

#include "qcanbitcodec_p.h"

#include <QtCore/qhash.h>
#include <QtCore/qnumeric.h>
#include <QtCore/qset.h>

#include <cmath>
#include <cstring>
#include <limits>

namespace QtSerialBusPrivate {

namespace {

bool runFits(qsizetype size, quint32 start, quint32 count, QSysInfo::Endian endian) {
    const quint64 bits = static_cast<quint64>(size) * 8;
    if (count == 0 || start >= bits)
        return false;
    if (endian == QSysInfo::LittleEndian)
        return static_cast<quint64>(start) + count <= bits;
    // Big endian: the run covers the bits of its first byte from start down, then whole bytes.
    const quint32 firstByteBits = start % 8 + 1;
    if (count <= firstByteBits)
        return true;
    const quint64 restBytes = (count - firstByteBits + 7) / 8;
    return start / 8 + restBytes < static_cast<quint64>(size);
}

} // namespace

bool readCanBits(const QByteArray &data, quint32 start, quint32 count, QSysInfo::Endian endian, quint64 *value) {
    if (count > 64 || !runFits(data.size(), start, count, endian))
        return false;
    const auto *bytes = reinterpret_cast<const uchar *>(data.constData());
    quint64 result = 0;
    if (endian == QSysInfo::LittleEndian) {
        for (quint32 i = 0; i < count; ++i) {
            const quint32 pos = start + i;
            const quint64 bit = (bytes[pos / 8] >> (pos % 8)) & 1u;
            result |= bit << i;
        }
    } else {
        quint32 byte = start / 8;
        int bitInByte = static_cast<int>(start % 8);
        for (quint32 i = 0; i < count; ++i) {
            result = (result << 1) | ((bytes[byte] >> bitInByte) & 1u);
            if (bitInByte == 0) {
                ++byte;
                bitInByte = 7;
            } else {
                --bitInByte;
            }
        }
    }
    *value = result;
    return true;
}

bool writeCanBits(QByteArray *data, quint32 start, quint32 count, QSysInfo::Endian endian, quint64 value) {
    if (count > 64 || !runFits(data->size(), start, count, endian))
        return false;
    auto *bytes = reinterpret_cast<uchar *>(data->data());
    auto put = [bytes](quint32 byte, int bit, quint64 on) {
        const auto mask = static_cast<uchar>(1u << bit);
        if (on)
            bytes[byte] = static_cast<uchar>(bytes[byte] | mask);
        else
            bytes[byte] = static_cast<uchar>(bytes[byte] & ~mask);
    };
    if (endian == QSysInfo::LittleEndian) {
        for (quint32 i = 0; i < count; ++i) {
            const quint32 pos = start + i;
            put(pos / 8, static_cast<int>(pos % 8), (value >> i) & 1u);
        }
    } else {
        quint32 byte = start / 8;
        int bitInByte = static_cast<int>(start % 8);
        for (quint32 i = 0; i < count; ++i) {
            put(byte, bitInByte, (value >> (count - 1 - i)) & 1u);
            if (bitInByte == 0) {
                ++byte;
                bitInByte = 7;
            } else {
                --bitInByte;
            }
        }
    }
    return true;
}

QByteArray canFrameIdBytes(quint32 frameId) {
    QByteArray bytes(4, '\0');
    for (int i = 0; i < 4; ++i)
        bytes[i] = static_cast<char>((frameId >> (8 * i)) & 0xffu);
    return bytes;
}

quint32 canFrameIdFromBytes(const QByteArray &bytes) {
    quint32 id = 0;
    for (int i = 0; i < 4 && i < bytes.size(); ++i)
        id |= static_cast<quint32>(static_cast<uchar>(bytes[i])) << (8 * i);
    return id;
}

} // namespace QtSerialBusPrivate

using namespace QtSerialBusPrivate;

class QCanFrameProcessorPrivate {
public:
    QCanFrameProcessor::Error error = QCanFrameProcessor::Error::None;
    QString errorString;
    QStringList warnings;
    QHash<QtCanBus::UniqueId, QCanMessageDescription> messages;
    QList<QtCanBus::UniqueId> order; // the order in which the messages were added
    QCanUniqueIdDescription idDescription;

    void reset() {
        error = QCanFrameProcessor::Error::None;
        errorString.clear();
        warnings.clear();
    }
    void fail(QCanFrameProcessor::Error e, const QString &text) {
        error = e;
        errorString = text;
    }
    void add(const QCanMessageDescription &message) {
        if (!messages.contains(message.uniqueId()))
            order.append(message.uniqueId());
        messages.insert(message.uniqueId(), message);
    }
};

namespace {

bool hasConversion(const QCanSignalDescription &s) {
    return !qIsNaN(s.factor()) || !qIsNaN(s.offset()) || !qIsNaN(s.scaling());
}

double toPhysical(const QCanSignalDescription &s, double raw) {
    double value = raw;
    if (!qIsNaN(s.factor()))
        value *= s.factor();
    if (!qIsNaN(s.offset()))
        value += s.offset();
    if (!qIsNaN(s.scaling()))
        value *= s.scaling();
    return value;
}

double toRaw(const QCanSignalDescription &s, double physical) {
    double value = physical;
    if (!qIsNaN(s.scaling()))
        value /= s.scaling();
    if (!qIsNaN(s.offset()))
        value -= s.offset();
    if (!qIsNaN(s.factor()))
        value /= s.factor();
    return value;
}

QByteArray sourceBytes(const QCanBusFrame &frame, QtCanBus::DataSource source) {
    return source == QtCanBus::DataSource::FrameId ? canFrameIdBytes(frame.frameId()) : frame.payload();
}

qint64 signExtend(quint64 raw, quint32 bits) {
    if (bits >= 64)
        return static_cast<qint64>(raw);
    const quint64 sign = quint64(1) << (bits - 1);
    if (raw & sign)
        raw |= ~((quint64(1) << bits) - 1);
    return static_cast<qint64>(raw);
}

// Decodes one signal; returns an invalid QVariant if it does not fit.
QVariant decodeSignal(const QCanSignalDescription &s, const QByteArray &data) {
    const quint32 start = s.startBit();
    const quint32 count = s.bitLength();
    if (s.dataFormat() == QtCanBus::DataFormat::AsciiString) {
        QByteArray text;
        for (quint32 i = 0; i < count / 8; ++i) {
            quint64 c = 0;
            if (!readCanBits(data, start + 8 * i, 8, QSysInfo::LittleEndian, &c))
                return QVariant();
            text.append(static_cast<char>(c));
        }
        return QVariant(text);
    }
    quint64 raw = 0;
    if (!readCanBits(data, start, count, s.dataEndian(), &raw))
        return QVariant();
    switch (s.dataFormat()) {
    case QtCanBus::DataFormat::Float: {
        const auto bits = static_cast<quint32>(raw);
        float f = 0;
        std::memcpy(&f, &bits, sizeof f);
        return hasConversion(s) ? QVariant(toPhysical(s, static_cast<double>(f))) : QVariant(f);
    }
    case QtCanBus::DataFormat::Double: {
        double v = 0;
        std::memcpy(&v, &raw, sizeof v);
        return hasConversion(s) ? QVariant(toPhysical(s, v)) : QVariant(v);
    }
    case QtCanBus::DataFormat::SignedInteger: {
        const qint64 v = signExtend(raw, count);
        return hasConversion(s) ? QVariant(toPhysical(s, static_cast<double>(v))) : QVariant(static_cast<qlonglong>(v));
    }
    default:
        return hasConversion(s) ? QVariant(toPhysical(s, static_cast<double>(raw)))
                                : QVariant(static_cast<qulonglong>(raw));
    }
}

bool inRanges(const QVariant &value, const QCanSignalDescription::MultiplexValues &ranges) {
    bool ok = false;
    const double v = value.toDouble(&ok);
    if (!ok)
        return false;
    for (const QCanSignalDescription::MultiplexValueRange &range : ranges) {
        const double lo = range.minimum.toDouble();
        const double hi = range.maximum.toDouble();
        if (v >= qMin(lo, hi) && v <= qMax(lo, hi))
            return true;
    }
    return false;
}

bool isMultiplexed(const QCanSignalDescription &s) {
    return s.multiplexState() == QtCanBus::MultiplexState::MultiplexedSignal ||
           s.multiplexState() == QtCanBus::MultiplexState::SwitchAndSignal;
}

} // namespace

/*!
    \class QCanFrameProcessor
    \inmodule NtSerialBus
    \brief The QCanFrameProcessor class decodes the signals of CAN frames and encodes signals into
    frames.
    \since 6.5

    Give it the descriptions of the messages, often read from a DBC file with QCanDbcFileParser,
    and the description of the unique identifier that tells the messages apart. parseFrame() then
    turns a received frame into the values of its signals, and prepareFrame() turns values into a
    frame to send:

    \code
    QCanDbcFileParser parser;
    if (!parser.parse(QStringLiteral("vehicle.dbc")))
        qFatal("%s", qPrintable(parser.errorString()));

    QCanFrameProcessor processor;
    processor.setUniqueIdDescription(QCanDbcFileParser::uniqueIdDescription());
    processor.setMessageDescriptions(parser.messageDescriptions());

    QObject::connect(device, &QCanBusDevice::framesReceived, [&] {
        for (const QCanBusFrame &frame : device->readAllFrames()) {
            const QCanFrameProcessor::ParseResult result = processor.parseFrame(frame);
            for (auto it = result.signalValues.cbegin(); it != result.signalValues.cend(); ++it)
                qDebug() << it.key() << it.value();
        }
    });

    device->writeFrame(processor.prepareFrame(QtCanBus::UniqueId{0x123},
                                              {{QStringLiteral("Speed"), 88.5}}));
    \endcode

    Each call clears the error and the warnings of the one before. Problems that do not stop the
    work, such as a signal that does not fit the payload or a value for a signal that the message
    lacks, become warnings().

    \section1 Values

    A signal decodes to a \c qlonglong or \c qulonglong (integers without conversion), a \c float
    or \c double, or a QByteArray (text). prepareFrame() takes the same types, or any QVariant that
    converts to them, rounds values for integer signals to the nearest integer, and clamps values
    that do not fit the bits of their signal, with a warning.

    \differences
    The unique identifier of a frame is read from the identifier or payload of the frame only; Qt's
    J1939 and multi-frame protocols are not handled. Decoded values are not checked against
    QCanSignalDescription::minimum() and QCanSignalDescription::maximum().
    \enddifferences

    \sa QCanDbcFileParser, QCanMessageDescription, QCanSignalDescription
*/

/*!
    \enum QCanFrameProcessor::Error

    This enum describes the errors of the last call of parseFrame() or prepareFrame().

    \value None No error.
    \value InvalidFrame The frame is not valid.
    \value UnsupportedFrameFormat The frame is not a data frame.
    \value Decoding The frame could not be decoded, for example because no message has its unique
           identifier.
    \value Encoding The frame could not be encoded.
*/

/*!
    \class QCanFrameProcessor::ParseResult
    \inmodule NtSerialBus
    \brief The ParseResult struct holds what parseFrame() decoded.
    \since 6.5
*/

/*!
    \variable QCanFrameProcessor::ParseResult::uniqueId

    The unique identifier of the frame.
*/

/*!
    \variable QCanFrameProcessor::ParseResult::signalValues

    The values of the signals of the frame, by name; empty after an error.
*/

/*!
    Constructs a frame processor with no message descriptions and an empty unique identifier
    description.
*/
QCanFrameProcessor::QCanFrameProcessor() : d(std::make_unique<QCanFrameProcessorPrivate>()) {}

/*!
    Destroys the frame processor.
*/
QCanFrameProcessor::~QCanFrameProcessor() = default;

/*!
    Returns a frame of the message \a uniqueId that carries \a signalValues, the values of its
    signals by name. The payload has the size of the message; the bits that neither the unique
    identifier nor a signal covers are 0. A frame larger than 8 bytes is a CAN FD frame.

    On an error returns an invalid frame (of type QCanBusFrame::InvalidFrame); see error().

    \sa parseFrame()
*/
QCanBusFrame QCanFrameProcessor::prepareFrame(QtCanBus::UniqueId uniqueId, const QVariantMap &signalValues) {
    d->reset();
    QCanBusFrame invalid(QCanBusFrame::InvalidFrame);
    if (!d->idDescription.isValid()) {
        d->fail(Error::Encoding, QStringLiteral("the unique identifier description is not valid"));
        return invalid;
    }
    const auto found = d->messages.constFind(uniqueId);
    if (found == d->messages.cend()) {
        d->fail(Error::Encoding, QStringLiteral("no message description has the unique identifier 0x%1")
                                     .arg(static_cast<quint32>(uniqueId), 0, 16));
        return invalid;
    }
    const QCanMessageDescription &message = *found;
    if (!message.isValid()) {
        d->fail(Error::Encoding, QStringLiteral("the description of message %1 is not valid").arg(message.name()));
        return invalid;
    }
    QByteArray payload(message.size(), '\0');
    QByteArray idBytes(4, '\0');
    const QCanUniqueIdDescription &idd = d->idDescription;
    QByteArray &idTarget = idd.source() == QtCanBus::DataSource::FrameId ? idBytes : payload;
    if (!writeCanBits(&idTarget, idd.startBit(), idd.bitLength(), idd.endian(), static_cast<quint32>(uniqueId))) {
        d->fail(Error::Encoding, QStringLiteral("the unique identifier does not fit its description"));
        return invalid;
    }

    QSet<QString> known;
    for (const QCanSignalDescription &s : message.signalDescriptions()) {
        known.insert(s.name());
        const auto value = signalValues.constFind(s.name());
        if (value == signalValues.cend())
            continue;
        if (isMultiplexed(s)) {
            const QCanSignalDescription::MultiplexSignalValues switches = s.multiplexSignals();
            bool present = true;
            for (auto sw = switches.cbegin(); sw != switches.cend(); ++sw) {
                const auto switchValue = signalValues.constFind(sw.key());
                if (switchValue == signalValues.cend() || !inRanges(*switchValue, sw.value())) {
                    present = false;
                    break;
                }
            }
            if (!present) {
                d->warnings.append(
                    QStringLiteral("signal %1 is left out: its multiplexor switches do not select it").arg(s.name()));
                continue;
            }
        }
        QByteArray &target = s.dataSource() == QtCanBus::DataSource::FrameId ? idBytes : payload;
        bool written = false;
        if (s.dataFormat() == QtCanBus::DataFormat::AsciiString) {
            QByteArray text = value->toByteArray();
            const qsizetype length = s.bitLength() / 8;
            if (text.size() > length)
                d->warnings.append(
                    QStringLiteral("the text of signal %1 is cut to %2 bytes").arg(s.name()).arg(length));
            text = text.leftJustified(length, '\0', true);
            written = true;
            for (qsizetype i = 0; i < length && written; ++i)
                written = writeCanBits(&target, static_cast<quint32>(s.startBit() + 8 * i), 8, QSysInfo::LittleEndian,
                                       static_cast<uchar>(text[i]));
        } else {
            quint64 raw = 0;
            const quint32 bits = s.bitLength();
            bool clamped = false;
            if (s.dataFormat() == QtCanBus::DataFormat::Float) {
                const auto f = static_cast<float>(hasConversion(s) ? toRaw(s, value->toDouble()) : value->toDouble());
                quint32 b = 0;
                std::memcpy(&b, &f, sizeof b);
                raw = b;
            } else if (s.dataFormat() == QtCanBus::DataFormat::Double) {
                const double v = hasConversion(s) ? toRaw(s, value->toDouble()) : value->toDouble();
                std::memcpy(&raw, &v, sizeof raw);
            } else if (s.dataFormat() == QtCanBus::DataFormat::SignedInteger) {
                const qint64 lo = bits >= 64 ? std::numeric_limits<qint64>::min() : -(qint64(1) << (bits - 1));
                const qint64 hi = bits >= 64 ? std::numeric_limits<qint64>::max() : (qint64(1) << (bits - 1)) - 1;
                qint64 v = 0;
                if (hasConversion(s) || value->typeId() == QMetaType::Double || value->typeId() == QMetaType::Float) {
                    const double r = std::round(hasConversion(s) ? toRaw(s, value->toDouble()) : value->toDouble());
                    if (r < static_cast<double>(lo)) {
                        v = lo;
                        clamped = true;
                    } else if (r > static_cast<double>(hi)) {
                        v = hi;
                        clamped = true;
                    } else {
                        v = static_cast<qint64>(r);
                    }
                } else {
                    v = value->toLongLong();
                    if (v < lo || v > hi) {
                        v = qBound(lo, v, hi);
                        clamped = true;
                    }
                }
                raw = static_cast<quint64>(v) & (bits >= 64 ? ~quint64(0) : (quint64(1) << bits) - 1);
            } else {
                const quint64 hi = bits >= 64 ? std::numeric_limits<quint64>::max() : (quint64(1) << bits) - 1;
                if (hasConversion(s) || value->typeId() == QMetaType::Double || value->typeId() == QMetaType::Float ||
                    value->toLongLong() < 0) {
                    const double r = std::round(hasConversion(s) ? toRaw(s, value->toDouble()) : value->toDouble());
                    if (r < 0) {
                        raw = 0;
                        clamped = true;
                    } else if (r >= static_cast<double>(hi)) {
                        raw = hi;
                        clamped = r > static_cast<double>(hi);
                    } else {
                        raw = static_cast<quint64>(r);
                    }
                } else {
                    raw = value->toULongLong();
                    if (raw > hi) {
                        raw = hi;
                        clamped = true;
                    }
                }
            }
            if (clamped)
                d->warnings.append(QStringLiteral("the value of signal %1 does not fit its %2 bits and is clamped")
                                       .arg(s.name())
                                       .arg(bits));
            written = writeCanBits(&target, s.startBit(), bits, s.dataEndian(), raw);
        }
        if (!written)
            d->warnings.append(QStringLiteral("signal %1 does not fit the frame and is left out").arg(s.name()));
    }
    for (auto it = signalValues.cbegin(); it != signalValues.cend(); ++it)
        if (!known.contains(it.key()))
            d->warnings.append(QStringLiteral("message %1 has no signal %2").arg(message.name(), it.key()));

    QCanBusFrame frame(canFrameIdFromBytes(idBytes), payload);
    if (payload.size() > 8)
        frame.setFlexibleDataRateFormat(true);
    if (!frame.isValid()) {
        d->fail(Error::Encoding, QStringLiteral("the encoded frame is not valid"));
        return invalid;
    }
    return frame;
}

/*!
    Decodes \a frame: finds the message of its unique identifier and returns the identifier and
    the values of the signals that the frame carries. A multiplexed signal is included only when
    its switches select it.

    On an error the values are empty; see error().

    \sa prepareFrame()
*/
QCanFrameProcessor::ParseResult QCanFrameProcessor::parseFrame(const QCanBusFrame &frame) {
    d->reset();
    ParseResult result;
    if (!frame.isValid()) {
        d->fail(Error::InvalidFrame, QStringLiteral("the frame is not valid"));
        return result;
    }
    if (frame.frameType() != QCanBusFrame::DataFrame) {
        d->fail(Error::UnsupportedFrameFormat, QStringLiteral("only data frames can be decoded"));
        return result;
    }
    const QCanUniqueIdDescription &idd = d->idDescription;
    if (!idd.isValid()) {
        d->fail(Error::Decoding, QStringLiteral("the unique identifier description is not valid"));
        return result;
    }
    quint64 id = 0;
    if (!readCanBits(sourceBytes(frame, idd.source()), idd.startBit(), idd.bitLength(), idd.endian(), &id)) {
        d->fail(Error::Decoding, QStringLiteral("the frame does not hold a unique identifier"));
        return result;
    }
    result.uniqueId = static_cast<QtCanBus::UniqueId>(static_cast<quint32>(id));
    const auto found = d->messages.constFind(result.uniqueId);
    if (found == d->messages.cend()) {
        d->fail(Error::Decoding,
                QStringLiteral("no message description has the unique identifier 0x%1").arg(id, 0, 16));
        return result;
    }
    const QCanMessageDescription &message = *found;
    if (frame.payload().size() < message.size())
        d->warnings.append(QStringLiteral("the payload of message %1 has %2 bytes, not %3")
                               .arg(message.name())
                               .arg(frame.payload().size())
                               .arg(message.size()));

    const QList<QCanSignalDescription> all = message.signalDescriptions();
    QSet<QString> names;
    for (const QCanSignalDescription &s : all)
        names.insert(s.name());
    QList<bool> settled(all.size(), false);
    bool progress = true;
    while (progress) {
        progress = false;
        for (qsizetype i = 0; i < all.size(); ++i) {
            if (settled[i])
                continue;
            const QCanSignalDescription &s = all[i];
            bool present = true;
            if (isMultiplexed(s)) {
                const QCanSignalDescription::MultiplexSignalValues switches = s.multiplexSignals();
                bool waiting = false;
                for (auto sw = switches.cbegin(); sw != switches.cend() && present; ++sw) {
                    if (!names.contains(sw.key())) {
                        present = false;
                        d->warnings.append(QStringLiteral("signal %1 names a switch %2 that message %3 lacks")
                                               .arg(s.name(), sw.key(), message.name()));
                    } else if (!result.signalValues.contains(sw.key())) {
                        // The switch is not decoded yet, or is itself absent; look again after the others.
                        waiting = true;
                    } else if (!inRanges(result.signalValues.value(sw.key()), sw.value())) {
                        present = false;
                    }
                }
                if (present && waiting)
                    continue;
            }
            settled[i] = true;
            progress = true;
            if (!present)
                continue;
            const QVariant value = decodeSignal(s, sourceBytes(frame, s.dataSource()));
            if (value.isValid())
                result.signalValues.insert(s.name(), value);
            else
                d->warnings.append(QStringLiteral("signal %1 does not fit the frame").arg(s.name()));
        }
    }
    return result;
}

/*!
    Returns the error of the last call of parseFrame() or prepareFrame().

    \sa errorString()
*/
QCanFrameProcessor::Error QCanFrameProcessor::error() const { return d->error; }

/*!
    Returns a description of the error of the last call of parseFrame() or prepareFrame(), or an
    empty string.

    \sa error()
*/
QString QCanFrameProcessor::errorString() const { return d->errorString; }

/*!
    Returns the problems that the last call of parseFrame() or prepareFrame() worked around.
*/
QStringList QCanFrameProcessor::warnings() const { return d->warnings; }

/*!
    Returns the message descriptions, in the order in which they were added.

    \sa setMessageDescriptions()
*/
QList<QCanMessageDescription> QCanFrameProcessor::messageDescriptions() const {
    QList<QCanMessageDescription> list;
    list.reserve(d->order.size());
    for (QtCanBus::UniqueId id : d->order)
        list.append(d->messages.value(id));
    return list;
}

/*!
    Adds \a descriptions to the message descriptions. A description replaces the one of the same
    unique identifier.
*/
void QCanFrameProcessor::addMessageDescriptions(const QList<QCanMessageDescription> &descriptions) {
    for (const QCanMessageDescription &message : descriptions)
        d->add(message);
}

/*!
    Sets the message descriptions to \a descriptions. Of several with one unique identifier, the
    last is kept.

    \sa messageDescriptions()
*/
void QCanFrameProcessor::setMessageDescriptions(const QList<QCanMessageDescription> &descriptions) {
    clearMessageDescriptions();
    addMessageDescriptions(descriptions);
}

/*!
    Removes all message descriptions.
*/
void QCanFrameProcessor::clearMessageDescriptions() {
    d->messages.clear();
    d->order.clear();
}

/*!
    Returns the description of the unique identifier of the messages.

    \sa setUniqueIdDescription()
*/
QCanUniqueIdDescription QCanFrameProcessor::uniqueIdDescription() const { return d->idDescription; }

/*!
    Sets the description of the unique identifier of the messages to \a description. It must be
    valid for frames to be decoded or encoded.

    \sa uniqueIdDescription(), QCanDbcFileParser::uniqueIdDescription()
*/
void QCanFrameProcessor::setUniqueIdDescription(const QCanUniqueIdDescription &description) {
    d->idDescription = description;
}

#include "moc_qcancommondefinitions.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
