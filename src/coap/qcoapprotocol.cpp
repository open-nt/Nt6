// MIT License - see LICENSE
#include "qcoapprotocol_p.h"

#include <QtCore/qstring.h>
#include <QtCore/qurl.h>

namespace QtCoapPrivate {

namespace {

void appendExtended(QByteArray *out, quint32 value) {
    if (value >= 269) {
        const quint32 rest = value - 269;
        out->append(static_cast<char>((rest >> 8) & 0xFF));
        out->append(static_cast<char>(rest & 0xFF));
    } else if (value >= 13) {
        out->append(static_cast<char>(value - 13));
    }
}

quint8 nibble(quint32 value) {
    if (value >= 269)
        return 14;
    if (value >= 13)
        return 13;
    return static_cast<quint8>(value);
}

// Reads the extended form of an option delta or length whose nibble is `n`. Returns false on a format error.
bool readExtended(const QByteArray &data, qsizetype *pos, quint8 n, quint32 *value) {
    if (n < 13) {
        *value = n;
        return true;
    }
    if (n == 13) {
        if (*pos + 1 > data.size())
            return false;
        *value = 13u + static_cast<quint8>(data.at((*pos)++));
        return true;
    }
    if (n == 14) {
        if (*pos + 2 > data.size())
            return false;
        const auto hi = static_cast<quint8>(data.at(*pos));
        const auto lo = static_cast<quint8>(data.at(*pos + 1));
        *pos += 2;
        *value = 269u + ((static_cast<quint32>(hi) << 8) | lo);
        return true;
    }
    return false; // 15 is reserved for the payload marker
}

} // namespace

QByteArray encode(const QCoapMessage &message, quint8 code) {
    QByteArray out;
    const QByteArray token = message.token();
    out.append(static_cast<char>((1 << 6) | (static_cast<int>(message.type()) << 4) | (token.size() & 0x0F)));
    out.append(static_cast<char>(code));
    out.append(static_cast<char>(message.messageId() >> 8));
    out.append(static_cast<char>(message.messageId() & 0xFF));
    out.append(token);

    quint32 previous = 0;
    for (const QCoapOption &option : message.options()) {
        const auto number = static_cast<quint32>(option.name());
        const quint32 delta = number - previous;
        const auto length = static_cast<quint32>(option.length());
        out.append(static_cast<char>((nibble(delta) << 4) | nibble(length)));
        appendExtended(&out, delta);
        appendExtended(&out, length);
        out.append(option.opaqueValue());
        previous = number;
    }
    if (!message.payload().isEmpty()) {
        out.append(static_cast<char>(0xFF));
        out.append(message.payload());
    }
    return out;
}

bool peekHeader(const QByteArray &datagram, QCoapMessage::Type *type, quint16 *messageId) {
    if (datagram.size() < 4 || (static_cast<quint8>(datagram.at(0)) >> 6) != 1)
        return false;
    *type = static_cast<QCoapMessage::Type>((static_cast<quint8>(datagram.at(0)) >> 4) & 0x03);
    *messageId = static_cast<quint16>((static_cast<quint8>(datagram.at(2)) << 8) | static_cast<quint8>(datagram.at(3)));
    return true;
}

bool decode(const QByteArray &datagram, QCoapMessage *message, quint8 *code) {
    QCoapMessage::Type type{};
    quint16 messageId = 0;
    if (!peekHeader(datagram, &type, &messageId))
        return false;
    const int tokenLength = static_cast<quint8>(datagram.at(0)) & 0x0F;
    if (tokenLength > 8 || datagram.size() < 4 + tokenLength)
        return false;
    *code = static_cast<quint8>(datagram.at(1));
    QCoapMessage m;
    m.setType(type);
    m.setMessageId(messageId);
    m.setToken(datagram.mid(4, tokenLength));
    // An empty message is the header alone (RFC 7252 section 4.1).
    if (*code == CodeEmpty && (tokenLength != 0 || datagram.size() != 4))
        return false;

    qsizetype pos = 4 + tokenLength;
    quint32 number = 0;
    while (pos < datagram.size()) {
        const auto byte = static_cast<quint8>(datagram.at(pos++));
        if (byte == 0xFF) {
            if (pos == datagram.size())
                return false; // a marker without a payload
            m.setPayload(datagram.mid(pos));
            break;
        }
        quint32 delta = 0;
        quint32 length = 0;
        if (!readExtended(datagram, &pos, static_cast<quint8>(byte >> 4), &delta) ||
            !readExtended(datagram, &pos, static_cast<quint8>(byte & 0x0F), &length))
            return false;
        number += delta;
        if (number > 0xFFFF || pos + static_cast<qsizetype>(length) > datagram.size())
            return false;
        m.addOption(QCoapOption(static_cast<QCoapOption::OptionName>(number), datagram.mid(pos, length)));
        pos += static_cast<qsizetype>(length);
    }
    *message = m;
    return true;
}

Block parseBlock(const QCoapOption &option) {
    const quint32 value = option.uintValue();
    Block block;
    block.number = value >> 4;
    block.more = (value & 0x08) != 0;
    block.szx = static_cast<int>(value & 0x07);
    if (block.szx == 7) // reserved; BERT is for reliable transports only
        block.szx = 6;
    return block;
}

QCoapOption blockOption(QCoapOption::OptionName name, quint32 number, bool more, int szx) {
    return QCoapOption(name, (number << 4) | (more ? 0x08u : 0u) | static_cast<quint32>(szx & 0x07));
}

int szxForSize(int size) {
    int szx = 0;
    while (szx < 6 && (16 << (szx + 1)) <= size)
        ++szx;
    return szx;
}

namespace {

// Splits `text` at `separator` where it is outside double quotes.
QList<QByteArray> splitOutsideQuotes(const QByteArray &text, char separator) {
    QList<QByteArray> parts;
    QByteArray current;
    bool quoted = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const char c = text.at(i);
        if (c == '\\' && quoted && i + 1 < text.size()) {
            current.append(c);
            current.append(text.at(++i));
            continue;
        }
        if (c == '"')
            quoted = !quoted;
        if (c == separator && !quoted) {
            parts.append(current);
            current.clear();
        } else {
            current.append(c);
        }
    }
    parts.append(current);
    return parts;
}

QString unquote(const QByteArray &value) {
    QByteArray v = value.trimmed();
    if (v.size() >= 2 && v.startsWith('"') && v.endsWith('"')) {
        v = v.mid(1, v.size() - 2);
        QByteArray plain;
        for (qsizetype i = 0; i < v.size(); ++i) {
            if (v.at(i) == '\\' && i + 1 < v.size())
                ++i;
            plain.append(v.at(i));
        }
        v = plain;
    }
    return QString::fromUtf8(v);
}

} // namespace

QList<QCoapResource> parseLinkFormat(const QByteArray &document, const QHostAddress &host) {
    QList<QCoapResource> resources;
    for (const QByteArray &rawLink : splitOutsideQuotes(document, ',')) {
        const QByteArray link = rawLink.trimmed();
        if (!link.startsWith('<'))
            continue;
        const qsizetype end = link.indexOf('>');
        if (end < 0)
            continue;
        QCoapResource resource;
        resource.setHost(host);
        QString target = QString::fromUtf8(link.mid(1, end - 1));
        const QUrl url(target);
        if (url.isValid() && !url.scheme().isEmpty())
            target = url.path();
        resource.setPath(target);

        const QList<QByteArray> params = splitOutsideQuotes(link.mid(end + 1), ';');
        for (const QByteArray &rawParam : params) {
            const QByteArray param = rawParam.trimmed();
            if (param.isEmpty())
                continue;
            const qsizetype eq = param.indexOf('=');
            const QByteArray name = (eq < 0 ? param : param.left(eq)).trimmed();
            const QString value = eq < 0 ? QString() : unquote(param.mid(eq + 1));
            if (name == "title") {
                resource.setTitle(value);
            } else if (name == "rt") {
                resource.setResourceType(value);
            } else if (name == "if") {
                resource.setInterface(value);
            } else if (name == "sz") {
                resource.setMaximumSize(value.toInt());
            } else if (name == "ct") {
                // ct may list several formats separated by spaces; the first one is kept.
                resource.setContentFormat(value.split(QLatin1Char(' '), Qt::SkipEmptyParts).value(0).toUInt());
            } else if (name == "obs") {
                resource.setObservable(true);
            }
        }
        resources.append(resource);
    }
    return resources;
}

} // namespace QtCoapPrivate
