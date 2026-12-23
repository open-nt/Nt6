// MIT License - see LICENSE
#include "qbluetoothsdp_p.h"

#include "qbluetoothnative_p.h"

#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtimer.h>
#include <QtCore/qurl.h>

#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <vector>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace NtSdp {

namespace {

// The type descriptors of a data element (Core Vol 3, Part B, 3.2).
enum Type : quint8 {
    NilType = 0,
    UnsignedType = 1,
    SignedType = 2,
    UuidType = 3,
    TextType = 4,
    BoolType = 5,
    SequenceType = 6,
    AlternativeType = 7,
    UrlType = 8
};

// PDU IDs (Core Vol 3, Part B, 4.2).
constexpr quint8 errorResponse = 0x01;
constexpr quint8 searchAttributeRequest = 0x06;
constexpr quint8 searchAttributeResponse = 0x07;

constexpr int maximumContinuation = 16;
constexpr int maximumUuids = 12;
constexpr int maximumDepth = 32; // of nested sequences, so that a hostile record cannot exhaust the stack
constexpr int queryTimeout = 15000;

void appendBigEndian(QByteArray *out, quint64 value, int bytes) {
    for (int i = bytes - 1; i >= 0; --i)
        out->append(static_cast<char>((value >> (8 * i)) & 0xffu));
}

quint64 readBigEndian(const QByteArray &data, qsizetype pos, int bytes) {
    quint64 value = 0;
    for (int i = 0; i < bytes; ++i)
        value = (value << 8) | static_cast<quint8>(data.at(pos + i));
    return value;
}

quint8 descriptor(Type type, quint8 sizeIndex) { return static_cast<quint8>((type << 3) | sizeIndex); }

// A header for a type whose length follows it (text, URL, sequence, alternative), with the shortest length field.
void appendVariableHeader(QByteArray *out, Type type, qsizetype length) {
    if (length <= 0xff) {
        out->append(static_cast<char>(descriptor(type, 5)));
        appendBigEndian(out, static_cast<quint64>(length), 1);
    } else if (length <= 0xffff) {
        out->append(static_cast<char>(descriptor(type, 6)));
        appendBigEndian(out, static_cast<quint64>(length), 2);
    } else {
        out->append(static_cast<char>(descriptor(type, 7)));
        appendBigEndian(out, static_cast<quint64>(length), 4);
    }
}

void appendFixed(QByteArray *out, Type type, quint64 value, int bytes) {
    const quint8 sizeIndex = bytes == 1 ? 0 : bytes == 2 ? 1 : bytes == 4 ? 2 : 3;
    out->append(static_cast<char>(descriptor(type, sizeIndex)));
    appendBigEndian(out, value, bytes);
}

void appendUuid(QByteArray *out, const QBluetoothUuid &uuid) {
    const int size = uuid.minimumSize();
    if (size == 2) {
        appendFixed(out, UuidType, uuid.toUInt16(), 2);
    } else if (size == 4) {
        appendFixed(out, UuidType, uuid.toUInt32(), 4);
    } else {
        out->append(static_cast<char>(descriptor(UuidType, 4)));
        const QUuid::Id128Bytes bytes = uuid.toUInt128();
        out->append(reinterpret_cast<const char *>(bytes.data), 16);
    }
}

bool isList(int type) {
    return type == qMetaTypeId<QBluetoothServiceInfo::Sequence>() ||
           type == qMetaTypeId<QBluetoothServiceInfo::Alternative>();
}

QList<QVariant> listItems(const QVariant &value) {
    if (value.userType() == qMetaTypeId<QBluetoothServiceInfo::Sequence>())
        return value.value<QBluetoothServiceInfo::Sequence>();
    return value.value<QBluetoothServiceInfo::Alternative>();
}

void appendElement(QByteArray *out, const QVariant &value) {
    const int type = value.userType();
    if (isList(type)) {
        QByteArray body;
        const QList<QVariant> items = listItems(value);
        for (const QVariant &item : items)
            appendElement(&body, item);
        const bool sequence = type == qMetaTypeId<QBluetoothServiceInfo::Sequence>();
        appendVariableHeader(out, sequence ? SequenceType : AlternativeType, body.size());
        out->append(body);
        return;
    }
    if (type == qMetaTypeId<QBluetoothUuid>()) {
        appendUuid(out, value.value<QBluetoothUuid>());
        return;
    }
    switch (type) {
    case QMetaType::UnknownType:
        out->append('\0');
        return;
    case QMetaType::Bool:
        appendFixed(out, BoolType, value.toBool() ? 1 : 0, 1);
        return;
    case QMetaType::UChar:
        appendFixed(out, UnsignedType, value.value<quint8>(), 1);
        return;
    case QMetaType::UShort:
        appendFixed(out, UnsignedType, value.value<quint16>(), 2);
        return;
    case QMetaType::UInt:
        appendFixed(out, UnsignedType, value.value<quint32>(), 4);
        return;
    case QMetaType::ULong:
    case QMetaType::ULongLong:
        appendFixed(out, UnsignedType, value.toULongLong(), 8);
        return;
    case QMetaType::SChar:
    case QMetaType::Char:
        appendFixed(out, SignedType, static_cast<quint8>(value.value<qint8>()), 1);
        return;
    case QMetaType::Short:
        appendFixed(out, SignedType, static_cast<quint16>(value.value<qint16>()), 2);
        return;
    case QMetaType::Int:
        appendFixed(out, SignedType, static_cast<quint32>(value.value<qint32>()), 4);
        return;
    case QMetaType::Long:
    case QMetaType::LongLong:
        appendFixed(out, SignedType, static_cast<quint64>(value.toLongLong()), 8);
        return;
    case QMetaType::QUrl: {
        const QByteArray url = value.toUrl().toEncoded();
        appendVariableHeader(out, UrlType, url.size());
        out->append(url);
        return;
    }
    case QMetaType::QByteArray: {
        const QByteArray bytes = value.toByteArray();
        appendVariableHeader(out, TextType, bytes.size());
        out->append(bytes);
        return;
    }
    default: {
        const QByteArray text = value.toString().toUtf8();
        appendVariableHeader(out, TextType, text.size());
        out->append(text);
        return;
    }
    }
}

QVariant decodeInteger(const QByteArray &data, qsizetype at, qsizetype length, bool isSigned) {
    if (length == 16) // a 128-bit integer has no QVariant type of its own: its bytes, most significant first
        return QVariant(QByteArray(data.constData() + at, 16));
    const quint64 raw = readBigEndian(data, at, static_cast<int>(length));
    switch (length) {
    case 1:
        return isSigned ? QVariant::fromValue(static_cast<qint8>(static_cast<quint8>(raw)))
                        : QVariant::fromValue(static_cast<quint8>(raw));
    case 2:
        return isSigned ? QVariant::fromValue(static_cast<qint16>(static_cast<quint16>(raw)))
                        : QVariant::fromValue(static_cast<quint16>(raw));
    case 4:
        return isSigned ? QVariant::fromValue(static_cast<qint32>(static_cast<quint32>(raw)))
                        : QVariant::fromValue(static_cast<quint32>(raw));
    default:
        return isSigned ? QVariant::fromValue(static_cast<qint64>(raw)) : QVariant::fromValue(raw);
    }
}

// Reads the element at *pos, which must end by `end`.
QVariant decodeElement(const QByteArray &data, qsizetype *pos, qsizetype end, bool *ok, int depth) {
    *ok = false;
    if (*pos < 0 || *pos >= end || depth > maximumDepth)
        return QVariant();
    const auto header = static_cast<quint8>(data.at(*pos));
    const auto type = static_cast<quint8>(header >> 3);
    const auto sizeIndex = static_cast<quint8>(header & 0x07);
    const bool fixed = sizeIndex <= 4;
    qsizetype at = *pos + 1;
    qsizetype length = 0;
    if (fixed) {
        static constexpr int sizes[] = {1, 2, 4, 8, 16};
        length = type == NilType ? 0 : sizes[sizeIndex];
    } else {
        const int lengthBytes = sizeIndex == 5 ? 1 : sizeIndex == 6 ? 2 : 4;
        if (end - at < lengthBytes)
            return QVariant();
        length = static_cast<qsizetype>(readBigEndian(data, at, lengthBytes));
        at += lengthBytes;
    }
    if (length < 0 || end - at < length)
        return QVariant();
    QVariant result;
    switch (type) {
    case NilType:
        if (sizeIndex != 0)
            return QVariant();
        break;
    case UnsignedType:
    case SignedType:
        if (!fixed)
            return QVariant();
        result = decodeInteger(data, at, length, type == SignedType);
        break;
    case UuidType:
        if (length == 2) {
            result = QVariant::fromValue(QBluetoothUuid(static_cast<quint16>(readBigEndian(data, at, 2))));
        } else if (length == 4) {
            result = QVariant::fromValue(QBluetoothUuid(static_cast<quint32>(readBigEndian(data, at, 4))));
        } else if (length == 16 && fixed) {
            QUuid::Id128Bytes bytes;
            std::memcpy(bytes.data, data.constData() + at, 16);
            result = QVariant::fromValue(QBluetoothUuid(bytes));
        } else {
            return QVariant();
        }
        if (!fixed)
            return QVariant();
        break;
    case BoolType:
        if (sizeIndex != 0)
            return QVariant();
        result = QVariant(data.at(at) != 0);
        break;
    case TextType: {
        if (fixed)
            return QVariant();
        const QByteArray bytes(data.constData() + at, length);
        // Text is UTF-8 by convention; anything else is kept as its bytes.
        const QString text = QString::fromUtf8(bytes);
        result = text.toUtf8() == bytes ? QVariant(text) : QVariant(bytes);
        break;
    }
    case UrlType:
        if (fixed)
            return QVariant();
        result = QVariant(QUrl::fromEncoded(QByteArray(data.constData() + at, length)));
        break;
    case SequenceType:
    case AlternativeType: {
        if (fixed)
            return QVariant();
        QList<QVariant> items;
        qsizetype inner = at;
        while (inner < at + length) {
            bool itemOk = false;
            QVariant item = decodeElement(data, &inner, at + length, &itemOk, depth + 1);
            if (!itemOk)
                return QVariant();
            items.append(item);
        }
        if (type == SequenceType)
            result = QVariant::fromValue(QBluetoothServiceInfo::Sequence(items));
        else
            result = QVariant::fromValue(QBluetoothServiceInfo::Alternative(items));
        break;
    }
    default:
        return QVariant();
    }
    *pos = at + length;
    *ok = true;
    return result;
}

QString errorText(quint16 code) {
    switch (code) {
    case 0x0001:
        return QStringLiteral("The remote device does not support this version of SDP");
    case 0x0002:
        return QStringLiteral("Invalid service record handle");
    case 0x0003:
        return QStringLiteral("Invalid SDP request syntax");
    case 0x0004:
        return QStringLiteral("Invalid SDP PDU size");
    case 0x0005:
        return QStringLiteral("Invalid SDP continuation state");
    case 0x0006:
        return QStringLiteral("The remote device has insufficient resources to answer the SDP request");
    default:
        return QStringLiteral("SDP error 0x%1").arg(QString::number(code, 16).rightJustified(4, QLatin1Char('0')));
    }
}

QString hex(quint64 value, int digits) {
    return QStringLiteral("0x") + QString::number(value, 16).rightJustified(digits, QLatin1Char('0'));
}

QString escapeXml(const QString &text) {
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        switch (c.unicode()) {
        case '&':
            out += QLatin1String("&amp;");
            break;
        case '<':
            out += QLatin1String("&lt;");
            break;
        case '>':
            out += QLatin1String("&gt;");
            break;
        case '"':
            out += QLatin1String("&quot;");
            break;
        case '\'':
            out += QLatin1String("&apos;");
            break;
        default:
            out += c;
        }
    }
    return out;
}

// Whether text can stand in an XML attribute as it is: XML 1.0 has no way to write control characters other than
// tab, newline and carriage return, so such text is written as its bytes in hex.
bool isXmlText(const QString &text) {
    for (const QChar c : text) {
        const auto u = c.unicode();
        if ((u < 0x20 && u != '\t' && u != '\n' && u != '\r') || u == 0xfffe || u == 0xffff)
            return false;
    }
    return true;
}

QString scalarXml(const QVariant &value) {
    const int type = value.userType();
    if (type == qMetaTypeId<QBluetoothUuid>()) {
        const QBluetoothUuid uuid = value.value<QBluetoothUuid>();
        const int size = uuid.minimumSize();
        QString text;
        if (size == 2)
            text = hex(uuid.toUInt16(), 4);
        else if (size == 4)
            text = hex(uuid.toUInt32(), 8);
        else
            text = uuid.toString(QUuid::WithoutBraces);
        return QStringLiteral("<uuid value=\"%1\" />").arg(text);
    }
    auto element = [](const char *tag, const QString &text) {
        return QStringLiteral("<%1 value=\"%2\" />").arg(QLatin1String(tag), text);
    };
    switch (type) {
    case QMetaType::UnknownType:
        return QStringLiteral("<nil />");
    case QMetaType::Bool:
        return element("boolean", value.toBool() ? QStringLiteral("true") : QStringLiteral("false"));
    case QMetaType::UChar:
        return element("uint8", hex(value.value<quint8>(), 2));
    case QMetaType::UShort:
        return element("uint16", hex(value.value<quint16>(), 4));
    case QMetaType::UInt:
        return element("uint32", hex(value.value<quint32>(), 8));
    case QMetaType::ULong:
    case QMetaType::ULongLong:
        return element("uint64", hex(value.toULongLong(), 16));
    case QMetaType::SChar:
    case QMetaType::Char:
        return element("int8", QString::number(value.value<qint8>()));
    case QMetaType::Short:
        return element("int16", QString::number(value.value<qint16>()));
    case QMetaType::Int:
        return element("int32", QString::number(value.value<qint32>()));
    case QMetaType::Long:
    case QMetaType::LongLong:
        return element("int64", QString::number(value.toLongLong()));
    case QMetaType::QUrl:
        return element("url", escapeXml(QString::fromUtf8(value.toUrl().toEncoded())));
    case QMetaType::QByteArray:
        return QStringLiteral("<text encoding=\"hex\" value=\"%1\" />")
            .arg(QString::fromLatin1(value.toByteArray().toHex()));
    default: {
        const QString text = value.toString();
        if (!isXmlText(text))
            return QStringLiteral("<text encoding=\"hex\" value=\"%1\" />")
                .arg(QString::fromLatin1(text.toUtf8().toHex()));
        return element("text", escapeXml(text));
    }
    }
}

void appendXml(QString *out, const QVariant &value, int depth) {
    const QString indent(depth * 4, QLatin1Char(' '));
    if (isList(value.userType())) {
        const bool sequence = value.userType() == qMetaTypeId<QBluetoothServiceInfo::Sequence>();
        const QString tag = sequence ? QStringLiteral("sequence") : QStringLiteral("alternate");
        *out += indent + QLatin1Char('<') + tag + QLatin1String(">\n");
        const QList<QVariant> items = listItems(value);
        for (const QVariant &item : items)
            appendXml(out, item, depth + 1);
        *out += indent + QLatin1String("</") + tag + QLatin1String(">\n");
        return;
    }
    *out += indent + scalarXml(value) + QLatin1Char('\n');
}

} // namespace

QByteArray encodeDataElement(const QVariant &value) {
    QByteArray out;
    appendElement(&out, value);
    return out;
}

QVariant decodeDataElement(const QByteArray &data, qsizetype *pos, bool *ok) {
    bool good = false;
    QVariant value = decodeElement(data, pos, data.size(), &good, 0);
    if (ok)
        *ok = good;
    return good ? value : QVariant();
}

QByteArray encodeAttributeList(const QBluetoothServiceInfo &info) {
    QBluetoothServiceInfo::Sequence pairs;
    const QList<quint16> ids = info.attributes();
    for (quint16 id : ids) {
        pairs.append(QVariant::fromValue(id));
        pairs.append(info.attribute(id));
    }
    return encodeDataElement(QVariant::fromValue(pairs));
}

bool decodeAttributeList(const QByteArray &data, qsizetype *pos, QBluetoothServiceInfo *info) {
    bool ok = false;
    qsizetype at = *pos;
    const QVariant list = decodeElement(data, &at, data.size(), &ok, 0);
    if (!ok || list.userType() != qMetaTypeId<QBluetoothServiceInfo::Sequence>())
        return false;
    const QBluetoothServiceInfo::Sequence pairs = list.value<QBluetoothServiceInfo::Sequence>();
    if (pairs.size() % 2 != 0)
        return false;
    QBluetoothServiceInfo record;
    for (qsizetype i = 0; i < pairs.size(); i += 2) {
        if (pairs.at(i).userType() != QMetaType::UShort)
            return false;
        record.setAttribute(pairs.at(i).value<quint16>(), pairs.at(i + 1));
    }
    record.setDevice(info->device());
    *info = record;
    *pos = at;
    return true;
}

QByteArray serviceSearchAttributeRequest(quint16 transaction, const QList<QBluetoothUuid> &uuids,
                                         quint16 maximumByteCount, const QByteArray &continuation) {
    QByteArray pattern;
    if (uuids.isEmpty()) {
        appendUuid(&pattern, QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::PublicBrowseGroup));
    } else {
        for (qsizetype i = 0; i < uuids.size() && i < maximumUuids; ++i)
            appendUuid(&pattern, uuids.at(i));
    }
    QByteArray parameters;
    appendVariableHeader(&parameters, SequenceType, pattern.size());
    parameters.append(pattern);
    appendBigEndian(&parameters, maximumByteCount, 2);
    // Every attribute: the range 0x0000-0xffff, as one 32-bit number.
    QByteArray range;
    appendFixed(&range, UnsignedType, 0x0000ffffu, 4);
    appendVariableHeader(&parameters, SequenceType, range.size());
    parameters.append(range);
    const QByteArray state = continuation.left(maximumContinuation);
    parameters.append(static_cast<char>(state.size()));
    parameters.append(state);

    QByteArray pdu;
    pdu.append(static_cast<char>(searchAttributeRequest));
    appendBigEndian(&pdu, transaction, 2);
    appendBigEndian(&pdu, static_cast<quint64>(parameters.size()), 2);
    pdu.append(parameters);
    return pdu;
}

bool parseServiceSearchAttributeResponse(const QByteArray &pdu, quint16 transaction, QByteArray *lists,
                                         QByteArray *continuation, QString *error) {
    auto fail = [error](const QString &text) {
        if (error)
            *error = text;
        return false;
    };
    if (pdu.size() < 5)
        return fail(QStringLiteral("The SDP response is too short"));
    const auto id = static_cast<quint8>(pdu.at(0));
    const auto tid = static_cast<quint16>(readBigEndian(pdu, 1, 2));
    const auto length = static_cast<qsizetype>(readBigEndian(pdu, 3, 2));
    if (tid != transaction)
        return fail(QStringLiteral("The SDP response is for another transaction"));
    if (pdu.size() - 5 < length)
        return fail(QStringLiteral("The SDP response is shorter than its parameter length"));
    if (id == errorResponse) {
        if (length < 2)
            return fail(QStringLiteral("Malformed SDP error response"));
        return fail(errorText(static_cast<quint16>(readBigEndian(pdu, 5, 2))));
    }
    if (id != searchAttributeResponse)
        return fail(QStringLiteral("Unexpected SDP PDU 0x%1").arg(QString::number(id, 16)));
    // The byte count, the bytes and at least the length of the continuation state.
    if (length < 3)
        return fail(QStringLiteral("Malformed SDP response"));
    const auto count = static_cast<qsizetype>(readBigEndian(pdu, 5, 2));
    if (count > length - 3)
        return fail(QStringLiteral("Malformed SDP response"));
    const qsizetype stateAt = 7 + count;
    const auto stateLength = static_cast<quint8>(pdu.at(stateAt));
    if (stateLength > maximumContinuation || 5 + length < stateAt + 1 + stateLength)
        return fail(QStringLiteral("Malformed SDP continuation state"));
    lists->append(pdu.constData() + 7, count);
    *continuation = pdu.mid(stateAt + 1, stateLength);
    return true;
}

QList<QBluetoothServiceInfo> parseAttributeLists(const QByteArray &lists, const QBluetoothDeviceInfo &device,
                                                 bool *ok) {
    if (ok)
        *ok = false;
    QList<QBluetoothServiceInfo> records;
    if (lists.isEmpty()) { // a server with no records may answer with no bytes at all
        if (ok)
            *ok = true;
        return records;
    }
    // A sequence of AttributeLists: its header, then each list in turn.
    const auto header = static_cast<quint8>(lists.at(0));
    const auto sizeIndex = static_cast<quint8>(header & 0x07);
    if ((header >> 3) != SequenceType || sizeIndex < 5)
        return records;
    const int lengthBytes = sizeIndex == 5 ? 1 : sizeIndex == 6 ? 2 : 4;
    if (lists.size() < 1 + lengthBytes)
        return records;
    qsizetype pos = 1 + lengthBytes;
    if (static_cast<quint64>(lists.size() - pos) != readBigEndian(lists, 1, lengthBytes))
        return records;
    while (pos < lists.size()) {
        QBluetoothServiceInfo record;
        record.setDevice(device);
        if (!decodeAttributeList(lists, &pos, &record))
            return {};
        records.append(record);
    }
    if (ok)
        *ok = true;
    return records;
}

QString recordXml(const QBluetoothServiceInfo &info) {
    QString out = QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<record>\n");
    const QList<quint16> ids = info.attributes();
    for (quint16 id : ids) {
        out += QStringLiteral("    <attribute id=\"%1\">\n").arg(hex(id, 4));
        appendXml(&out, info.attribute(id), 2);
        out += QLatin1String("    </attribute>\n");
    }
    out += QLatin1String("</record>\n");
    return out;
}

struct Client::Private {
    Client *q = nullptr;
    QBluetoothAddress local;
    QBluetoothDeviceInfo remote;
    QList<QBluetoothUuid> uuids;
    int fd = -1;
    QSocketNotifier *readNotifier = nullptr;
    QSocketNotifier *writeNotifier = nullptr;
    QTimer *timer = nullptr;
    quint16 transaction = 0;
    quint16 maximumByteCount = 0;
    QByteArray lists;
    quint64 generation = 0; // of start(), so that a failure reported late does not end a newer query
    bool running = false;

    void closeSocket() {
        for (QSocketNotifier *notifier : {readNotifier, writeNotifier}) {
            if (notifier) {
                notifier->setEnabled(false);
                notifier->disconnect(q);
                notifier->setParent(nullptr); // not deleted with the client while it may be emitting
                notifier->deleteLater();
            }
        }
        readNotifier = writeNotifier = nullptr;
        if (fd >= 0)
            ::close(fd);
        fd = -1;
        if (timer)
            timer->stop();
    }

    void fail(const QString &text) {
        closeSocket();
        if (!running)
            return;
        running = false;
        Q_EMIT q->failed(text);
    }

    void connected() {
        writeNotifier->setEnabled(false);
        const int error = NtBluetoothNative::connectResult(fd);
        if (error != 0) {
            fail(QString::fromUtf8(std::strerror(error)));
            return;
        }
        // Ask for no more than fits in one PDU of the incoming MTU, after the header of the response, the byte count
        // and the longest continuation state.
        NtBluetoothNative::L2capOptions options = {};
        socklen_t length = sizeof options;
        int mtu = 672; // the default MTU of L2CAP
        if (::getsockopt(fd, NtBluetoothNative::solL2cap, NtBluetoothNative::l2capOptions, &options, &length) == 0 &&
            options.imtu >= 48)
            mtu = options.imtu;
        maximumByteCount = static_cast<quint16>(mtu - 5 - 2 - 1 - maximumContinuation);
        sendRequest(QByteArray());
    }

    void sendRequest(const QByteArray &continuation) {
        ++transaction;
        const QByteArray pdu = serviceSearchAttributeRequest(transaction, uuids, maximumByteCount, continuation);
        ssize_t sent;
        do {
            sent = ::send(fd, pdu.constData(), static_cast<std::size_t>(pdu.size()), MSG_NOSIGNAL);
        } while (sent < 0 && errno == EINTR);
        if (sent != pdu.size()) {
            fail(sent < 0 ? QString::fromUtf8(std::strerror(errno)) : QStringLiteral("Cannot send the SDP request"));
            return;
        }
        timer->start();
        readNotifier->setEnabled(true);
    }

    void readable() {
        std::vector<char> buffer(65536);
        ssize_t n;
        do {
            n = ::recv(fd, buffer.data(), buffer.size(), 0);
        } while (n < 0 && errno == EINTR);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return;
        if (n <= 0) {
            fail(n == 0 ? QStringLiteral("The remote device closed the SDP connection")
                        : QString::fromUtf8(std::strerror(errno)));
            return;
        }
        readNotifier->setEnabled(false);
        timer->stop();
        QByteArray continuation;
        QString error;
        if (!parseServiceSearchAttributeResponse(QByteArray(buffer.data(), n), transaction, &lists, &continuation,
                                                 &error)) {
            fail(error);
            return;
        }
        if (!continuation.isEmpty()) {
            sendRequest(continuation);
            return;
        }
        bool ok = false;
        const QList<QBluetoothServiceInfo> services = parseAttributeLists(lists, remote, &ok);
        if (!ok) {
            fail(QStringLiteral("The remote device sent malformed SDP records"));
            return;
        }
        closeSocket();
        running = false;
        Q_EMIT q->finished(services);
    }
};

Client::Client(const QBluetoothAddress &localAdapter, const QBluetoothDeviceInfo &remote, QObject *parent)
    : QObject(parent), d(std::make_unique<Private>()) {
    d->q = this;
    d->local = localAdapter;
    d->remote = remote;
    d->timer = new QTimer(this);
    d->timer->setSingleShot(true);
    d->timer->setInterval(queryTimeout);
    connect(d->timer, &QTimer::timeout, this, [this] { d->fail(QStringLiteral("The SDP query timed out")); });
}

Client::~Client() { d->closeSocket(); }

void Client::start(const QList<QBluetoothUuid> &uuids) {
    d->closeSocket();
    d->uuids = uuids;
    d->lists.clear();
    d->running = true;
    const quint64 generation = ++d->generation;
    // Failures are reported from the event loop, once the caller has connected its slots, even when the socket cannot
    // be made at all (EAFNOSUPPORT where the kernel has no Bluetooth).
    auto failLater = [this, generation](int error) {
        const QString text = QString::fromUtf8(std::strerror(error));
        QTimer::singleShot(0, this, [this, generation, text] {
            if (generation == d->generation)
                d->fail(text);
        });
    };
    d->fd = NtBluetoothNative::makeSocket(QBluetoothServiceInfo::L2capProtocol);
    if (d->fd < 0) {
        failLater(errno);
        return;
    }
    int error = 0;
    if (!d->local.isNull())
        error = NtBluetoothNative::bindTo(d->fd, QBluetoothServiceInfo::L2capProtocol, d->local, 0);
    if (error == 0)
        error = NtBluetoothNative::connectTo(d->fd, QBluetoothServiceInfo::L2capProtocol, d->remote.address(),
                                             NtBluetoothNative::sdpPsm);
    if (error != 0 && error != EINPROGRESS) {
        ::close(d->fd);
        d->fd = -1;
        failLater(error);
        return;
    }
    d->readNotifier = new QSocketNotifier(d->fd, QSocketNotifier::Read, this);
    d->readNotifier->setEnabled(false);
    d->writeNotifier = new QSocketNotifier(d->fd, QSocketNotifier::Write, this);
    connect(d->readNotifier, &QSocketNotifier::activated, this, [this] { d->readable(); });
    connect(d->writeNotifier, &QSocketNotifier::activated, this, [this] { d->connected(); });
    d->timer->start();
}

} // namespace NtSdp

#include "moc_qbluetoothsdp_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
