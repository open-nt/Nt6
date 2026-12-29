// MIT License - see LICENSE
#include "qnetconfprotocol_p.h"

#include <QtCore/qmap.h>
#include <QtCore/qxmlstream.h>

namespace QtNetconfPrivate {

namespace {

const QByteArray EndOfMessage("]]>]]>");

// Copies the element at which `reader` stands to `out`, with the namespaces of the elements around it, `outer`, so
// that it stands on its own; prefixes in text, as identities have, stay valid. Collects its character data in `text`.
void copyElement(QXmlStreamReader *reader, const QMap<QString, QString> &outer, QByteArray *out, QString *text) {
    int depth = 0;
    do {
        if (reader->isStartElement()) {
            ++depth;
            *out += '<' + reader->qualifiedName().toString().toUtf8();
            QMap<QString, QString> namespaces;
            if (depth == 1)
                namespaces = outer;
            const auto declarations = reader->namespaceDeclarations();
            for (const auto &declaration : declarations)
                namespaces.insert(declaration.prefix().toString(), declaration.namespaceUri().toString());
            for (auto it = namespaces.constBegin(); it != namespaces.constEnd(); ++it)
                *out += (it.key().isEmpty() ? QByteArray(" xmlns") : " xmlns:" + it.key().toUtf8()) + "=\"" +
                        it.value().toHtmlEscaped().toUtf8() + '"';
            const auto attributes = reader->attributes();
            for (const auto &attribute : attributes)
                *out += ' ' + attribute.qualifiedName().toString().toUtf8() + "=\"" +
                        attribute.value().toString().toHtmlEscaped().toUtf8() + '"';
            *out += '>';
        } else if (reader->isEndElement()) {
            --depth;
            *out += "</" + reader->qualifiedName().toString().toUtf8() + '>';
        } else if (reader->isCharacters()) {
            const QString characters = reader->text().toString();
            *out += characters.toHtmlEscaped().toUtf8();
            *text += characters;
        } else if (reader->isDTD()) {
            reader->raiseError(QStringLiteral("a document type is not allowed"));
        }
        if (depth > 0)
            reader->readNext();
    } while (depth > 0 && !reader->hasError());
}

} // namespace

void MessageReader::append(const QByteArray &bytes) {
    if (m_pos > 0) {
        m_buffer.remove(0, m_pos);
        m_pos = 0;
    }
    m_buffer.append(bytes);
}

bool MessageReader::fail(const char *text) {
    m_error = QString::fromLatin1(text);
    return false;
}

bool MessageReader::next(QByteArray *message) {
    return m_error.isEmpty() && (m_chunked ? nextChunked(message) : nextMarked(message));
}

bool MessageReader::nextMarked(QByteArray *message) {
    const qsizetype end = m_buffer.indexOf(EndOfMessage, m_pos + m_scanned);
    if (end < 0) {
        // The mark may have begun at the end.
        m_scanned = qMax(qsizetype(0), m_buffer.size() - m_pos - (EndOfMessage.size() - 1));
        return m_scanned > MaximumMessageSize ? fail("A message is too large") : false;
    }
    *message = m_buffer.mid(m_pos, end - m_pos);
    m_pos = end + EndOfMessage.size();
    m_scanned = 0;
    return true;
}

bool MessageReader::nextChunked(QByteArray *message) {
    for (;;) {
        if (m_chunkLeft > 0) {
            const qsizetype n = qMin(m_chunkLeft, m_buffer.size() - m_pos);
            if (n == 0)
                return false;
            m_message.append(m_buffer.constData() + m_pos, n);
            m_pos += n;
            m_chunkLeft -= n;
            continue;
        }
        // LF # size LF, or LF # # LF at the end of the message.
        const qsizetype available = m_buffer.size() - m_pos;
        if (available < 1)
            return false;
        if (m_buffer.at(m_pos) != '\n' || (available > 1 && m_buffer.at(m_pos + 1) != '#'))
            return fail("A chunk does not begin as it should");
        const qsizetype end = m_buffer.indexOf('\n', m_pos + 1);
        if (end < 0)
            return available > 13 ? fail("The size of a chunk is malformed") : false;
        const QByteArray size = m_buffer.mid(m_pos + 2, end - m_pos - 2);
        m_pos = end + 1;
        if (size == "#") {
            if (m_message.isEmpty())
                return fail("A message is empty");
            *message = m_message;
            m_message.clear();
            return true;
        }
        bool ok = !size.isEmpty() && size.at(0) >= '1' && size.at(0) <= '9';
        const quint64 chunk = ok ? size.toULongLong(&ok) : 0; // 64 bits, so that no size wraps where qsizetype has 32
        if (!ok)
            return fail("The size of a chunk is malformed");
        if (chunk > quint64(MaximumMessageSize - m_message.size()))
            return fail("A message is too large");
        m_chunkLeft = qsizetype(chunk);
    }
}

QByteArray frame(const QByteArray &message, bool chunked) {
    return chunked ? "\n#" + QByteArray::number(message.size()) + '\n' + message + "\n##\n" : message + EndOfMessage;
}

QString wellFormedError(const QByteArray &xml) {
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        if (reader.readNext() == QXmlStreamReader::DTD)
            return QStringLiteral("a document type is not allowed");
    }
    return reader.hasError() ? reader.errorString() : QString();
}

Message Message::parse(const QByteArray &xml) {
    Message message;
    QXmlStreamReader reader(xml.trimmed());
    while (!reader.atEnd() && !reader.isStartElement()) {
        if (reader.readNext() == QXmlStreamReader::DTD)
            reader.raiseError(QStringLiteral("a document type is not allowed")); // and with it no entities
    }
    if (!reader.isStartElement()) {
        message.error = reader.hasError() ? reader.errorString() : QStringLiteral("the message is empty");
        return message;
    }
    const QString name = reader.name().toString();
    const Kind kind = name == QLatin1String("hello")          ? Hello
                      : name == QLatin1String("rpc-reply")    ? Reply
                      : name == QLatin1String("notification") ? Notification
                                                              : Invalid;
    if (kind == Invalid) {
        message.error = QStringLiteral("unexpected message <%1>").arg(name);
        return message;
    }
    QMap<QString, QString> namespaces;
    const auto declarations = reader.namespaceDeclarations();
    for (const auto &declaration : declarations)
        namespaces.insert(declaration.prefix().toString(), declaration.namespaceUri().toString());
    const auto attributes = reader.attributes();
    message.hasMessageId = attributes.hasAttribute(QLatin1String("message-id"));
    message.messageId = attributes.value(QLatin1String("message-id")).toString();

    while (reader.readNextStartElement()) {
        const QString child = reader.name().toString();
        if (kind == Hello && child == QLatin1String("capabilities")) {
            while (reader.readNextStartElement())
                message.capabilities.append(reader.readElementText().trimmed());
        } else if (kind == Hello && child == QLatin1String("session-id")) {
            message.sessionId = reader.readElementText().trimmed().toUInt();
        } else if (kind == Notification && child == QLatin1String("eventTime")) {
            message.eventTime = QDateTime::fromString(reader.readElementText().trimmed(), Qt::ISODateWithMs);
        } else if (kind == Reply && child == QLatin1String("rpc-error")) {
            QNetconfError error;
            QMap<QString, QString> inner = namespaces;
            const auto own = reader.namespaceDeclarations();
            for (const auto &declaration : own)
                inner.insert(declaration.prefix().toString(), declaration.namespaceUri().toString());
            while (reader.readNextStartElement()) {
                const QString field = reader.name().toString();
                QByteArray copied;
                QString text;
                copyElement(&reader, inner, &copied, &text);
                text = text.trimmed();
                if (field == QLatin1String("error-type"))
                    error.m_type = text;
                else if (field == QLatin1String("error-tag"))
                    error.m_tag = text;
                else if (field == QLatin1String("error-severity"))
                    error.m_severity = text;
                else if (field == QLatin1String("error-app-tag"))
                    error.m_appTag = text;
                else if (field == QLatin1String("error-path"))
                    error.m_path = text;
                else if (field == QLatin1String("error-message"))
                    error.m_message = text;
                else if (field == QLatin1String("error-info"))
                    error.m_info = copied;
            }
            message.errors.append(error);
        } else if (kind == Hello || (kind == Reply && child == QLatin1String("ok"))) {
            reader.skipCurrentElement();
        } else {
            copyElement(&reader, namespaces, &message.content, &message.text);
        }
    }
    // Nothing may follow the element.
    while (!reader.atEnd())
        reader.readNext();
    if (reader.hasError())
        message.error = reader.errorString();
    else
        message.kind = kind;
    return message;
}

} // namespace QtNetconfPrivate
