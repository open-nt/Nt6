// MIT License - see LICENSE
#include "qrestconfprotocol_p.h"

#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qxmlstream.h>

namespace QtRestconfPrivate {

namespace {

// Adds the errors in the member `errors` of `object`, whatever module its name has.
void appendErrors(const QJsonObject &object, QList<QRestconfError> *result) {
    QJsonValue errors = object.value(QLatin1String("ietf-restconf:errors"));
    if (errors.isUndefined())
        errors = object.value(QLatin1String("errors"));
    const QJsonValue error = errors.toObject().value(QLatin1String("error"));
    if (error.isObject()) // a list of one, as some servers write it
        result->append(QRestconfError(error.toObject()));
    const QJsonArray list = error.toArray();
    for (const QJsonValue entry : list)
        result->append(QRestconfError(entry.toObject()));
}

QList<QRestconfError> parseXmlErrors(const QByteArray &body) {
    QList<QRestconfError> result;
    QXmlStreamReader xml(body);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement || xml.name() != QLatin1String("error"))
            continue;
        QJsonObject error;
        while (xml.readNextStartElement()) {
            const QString name = xml.name().toString();
            error.insert(name, xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed());
        }
        if (!xml.hasError()) // not one that is cut off
            result.append(QRestconfError(error));
    }
    return result; // what could be read, also of a body that is cut off
}

} // namespace

QList<QRestconfError> parseErrors(const QByteArray &body) {
    if (body.trimmed().startsWith('<'))
        return parseXmlErrors(body);
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    QList<QRestconfError> result;
    appendErrors(root, &result);
    const QJsonObject status = root.value(QLatin1String("ietf-yang-patch:yang-patch-status")).toObject();
    appendErrors(status, &result);
    const QJsonArray edits =
        status.value(QLatin1String("edit-status")).toObject().value(QLatin1String("edit")).toArray();
    for (const QJsonValue edit : edits)
        appendErrors(edit.toObject(), &result);
    return result;
}

QString parentPath(const QString &path) { return path.left(qMax(path.lastIndexOf(QLatin1Char('/')), qsizetype(0))); }

QString restconfLink(const QByteArray &xrd) {
    QXmlStreamReader xml(xrd);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement || xml.name() != QLatin1String("Link"))
            continue;
        const QXmlStreamAttributes attributes = xml.attributes();
        if (attributes.value(QLatin1String("rel")) == QLatin1String("restconf") &&
            attributes.hasAttribute(QLatin1String("href")))
            return attributes.value(QLatin1String("href")).toString();
    }
    return QString();
}

QList<QByteArray> EventParser::feed(const QByteArray &bytes) {
    QList<QByteArray> events;
    for (const char c : bytes) {
        if (m_overflowed)
            break;
        const bool afterCarriageReturn = m_skipLineFeed;
        m_skipLineFeed = false;
        if (c == '\n' && afterCarriageReturn)
            continue;
        if (c == '\n' || c == '\r') {
            m_skipLineFeed = c == '\r';
            endLine(&events);
            continue;
        }
        m_line.append(c);
        m_overflowed = m_line.size() + m_data.size() > MaximumEventSize;
    }
    return events;
}

void EventParser::endLine(QList<QByteArray> *events) {
    const QByteArray line = m_line;
    m_line.clear();
    if (line.isEmpty()) {
        if (m_hasData)
            events->append(m_data);
        m_data.clear();
        m_hasData = false;
        return;
    }
    // Comments (":...") have an empty field name. The other fields (event, id, retry) mean nothing in RESTCONF.
    const qsizetype colon = line.indexOf(':');
    if ((colon < 0 ? line : line.left(colon)) != "data")
        return;
    QByteArray value = colon < 0 ? QByteArray() : line.mid(colon + 1);
    if (value.startsWith(' '))
        value.remove(0, 1);
    if (m_hasData)
        m_data.append('\n');
    m_data.append(value);
    m_hasData = true;
}

} // namespace QtRestconfPrivate
