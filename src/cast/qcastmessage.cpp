// MIT License - see LICENSE
#include "qcastmessage_p.h"

#include <QtCore/qjsondocument.h>

namespace QtCast::Private {

namespace {

// Wire types of protocol buffers.
constexpr int varintType = 0;
constexpr int lengthType = 2;

void putVarint(QByteArray &out, quint64 value) {
    while (value >= 0x80) {
        out.append(static_cast<char>((value & 0x7f) | 0x80));
        value >>= 7;
    }
    out.append(static_cast<char>(value));
}

void putKey(QByteArray &out, int field, int type) { putVarint(out, static_cast<quint64>((field << 3) | type)); }

void putBytes(QByteArray &out, int field, const QByteArray &bytes) {
    putKey(out, field, lengthType);
    putVarint(out, static_cast<quint64>(bytes.size()));
    out.append(bytes);
}

bool getVarint(const QByteArray &in, qsizetype *at, quint64 *value) {
    *value = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (*at >= in.size())
            return false;
        const auto byte = static_cast<quint8>(in.at((*at)++));
        *value |= static_cast<quint64>(byte & 0x7f) << shift;
        if (!(byte & 0x80))
            return true;
    }
    return false;
}

} // namespace

QJsonObject Message::json() const {
    if (binary)
        return {};
    return QJsonDocument::fromJson(payload).object();
}

QByteArray encode(const Message &message) {
    QByteArray out;
    // protocol_version (CASTV2_1_0 is 0) and payload_type are required, so they are written even when 0.
    putKey(out, 1, varintType);
    putVarint(out, 0);
    putBytes(out, 2, message.source.toUtf8());
    putBytes(out, 3, message.destination.toUtf8());
    putBytes(out, 4, message.nameSpace.toUtf8());
    putKey(out, 5, varintType);
    putVarint(out, message.binary ? 1 : 0);
    putBytes(out, message.binary ? 7 : 6, message.payload);
    return out;
}

std::optional<Message> decode(const QByteArray &bytes) {
    Message message;
    bool haveSource = false, haveDestination = false, haveNamespace = false;
    qsizetype at = 0;
    while (at < bytes.size()) {
        quint64 key = 0;
        if (!getVarint(bytes, &at, &key))
            return std::nullopt;
        const int field = static_cast<int>(key >> 3);
        const int type = static_cast<int>(key & 7);
        if (type == varintType) {
            quint64 value = 0;
            if (!getVarint(bytes, &at, &value))
                return std::nullopt;
            if (field == 5)
                message.binary = value == 1;
        } else if (type == lengthType) {
            quint64 length = 0;
            if (!getVarint(bytes, &at, &length) || length > static_cast<quint64>(bytes.size() - at))
                return std::nullopt;
            const QByteArray value = bytes.mid(at, static_cast<qsizetype>(length));
            at += static_cast<qsizetype>(length);
            switch (field) {
            case 2:
                message.source = QString::fromUtf8(value);
                haveSource = true;
                break;
            case 3:
                message.destination = QString::fromUtf8(value);
                haveDestination = true;
                break;
            case 4:
                message.nameSpace = QString::fromUtf8(value);
                haveNamespace = true;
                break;
            case 6:
            case 7:
                message.payload = value;
                break;
            default:
                break; // a field this side does not know
            }
        } else if (type == 5) {
            at += 4; // fixed32
        } else if (type == 1) {
            at += 8; // fixed64
        } else {
            return std::nullopt;
        }
        if (at > bytes.size())
            return std::nullopt;
    }
    if (!haveSource || !haveDestination || !haveNamespace)
        return std::nullopt;
    return message;
}

QByteArray frame(const Message &message) {
    const QByteArray body = encode(message);
    const auto size = static_cast<quint32>(body.size());
    QByteArray out;
    out.reserve(body.size() + 4);
    out.append(static_cast<char>(size >> 24));
    out.append(static_cast<char>((size >> 16) & 0xff));
    out.append(static_cast<char>((size >> 8) & 0xff));
    out.append(static_cast<char>(size & 0xff));
    out.append(body);
    return out;
}

Message jsonMessage(const QString &source, const QString &destination, const QString &nameSpace,
                    const QJsonObject &payload) {
    Message message;
    message.source = source;
    message.destination = destination;
    message.nameSpace = nameSpace;
    message.payload = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    return message;
}

std::optional<Message> Reader::next(bool *broken) {
    *broken = false;
    if (m_buffer.size() < 4)
        return std::nullopt;
    const auto byte = [this](int i) { return static_cast<quint32>(static_cast<quint8>(m_buffer.at(i))); };
    const quint32 size = byte(0) << 24 | byte(1) << 16 | byte(2) << 8 | byte(3);
    if (size > maximumMessageSize) {
        *broken = true;
        return std::nullopt;
    }
    if (static_cast<quint64>(m_buffer.size()) < quint64(size) + 4)
        return std::nullopt;
    const QByteArray body = m_buffer.mid(4, static_cast<qsizetype>(size));
    m_buffer.remove(0, static_cast<qsizetype>(size) + 4);
    std::optional<Message> message = decode(body);
    if (!message)
        *broken = true;
    return message;
}

} // namespace QtCast::Private
