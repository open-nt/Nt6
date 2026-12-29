// MIT License - see LICENSE
#include "qrestconfprotocol_p.h"

#include <QtRestconf/qrestconfeventstream.h>
#include <QtRestconf/qrestconfreply.h>

#include <QtCore/qjsondocument.h>
#include <QtCore/qxmlstream.h>
#include <QtYang/qyangcontext.h>

/*!
    \class QRestconfEventStream
    \inmodule NtRestconf
    \since 6.6
    \brief The QRestconfEventStream class receives the notifications of a RESTCONF server.

    QRestconfClient::subscribe() returns it. opened() tells that the server accepted the subscription,
    notificationReceived() delivers each notification, and finished() tells that the stream has ended. The stream
    is not opened again by itself: to go on after a lost connection, subscribe again with the time of the last
    notification as the start time, if the server can replay notifications.

    An idle stream stays open, however long nothing happens. A server that vanishes without closing the connection
    is therefore not noticed.

    The stream belongs to the client that made it. Delete it with deleteLater() when it is no longer needed, which
    also ends the subscription.

    \differences
    This class is part of Nt only; Qt has no RESTCONF support.
    \enddifferences

    \sa QRestconfClient::subscribe()
*/

QRestconfEventStream::QRestconfEventStream(QObject *parent)
    : QObject(parent), m_parser(std::make_unique<QtRestconfPrivate::EventParser>()) {}

/*!
    Destroys the stream and ends the subscription.
*/
QRestconfEventStream::~QRestconfEventStream() { drop(); }

/*!
    \fn bool QRestconfEventStream::isOpen() const

    Returns \c true if the server has accepted the subscription and the stream has not ended; otherwise returns
    \c false.

    \sa opened()
*/

/*!
    \fn bool QRestconfEventStream::isFinished() const

    Returns \c true if the stream has ended; otherwise returns \c false.

    \sa finished()
*/

/*!
    \fn QtRestconf::Error QRestconfEventStream::error() const

    Returns in which way the stream failed, or QtRestconf::Error::NoError if it has not ended, or ended because the
    server or close() ended it.
*/

/*!
    \fn QString QRestconfEventStream::errorString() const

    Returns a message about the failure.
*/

/*!
    \fn QList<QRestconfError> QRestconfEventStream::errors() const

    Returns the errors that the server reported when it refused the subscription.
*/

/*!
    \fn int QRestconfEventStream::httpStatusCode() const

    Returns the HTTP status code of the server's answer, or 0 if there was none.
*/

/*!
    Ends the subscription and emits finished(). Does nothing if the stream has ended.
*/
void QRestconfEventStream::close() { end(QtRestconf::Error::NoError, QString()); }

void QRestconfEventStream::setLookup(QRestconfReply *lookup) { m_lookup = lookup; }

void QRestconfEventStream::setNetworkReply(QNetworkReply *network) {
    m_network = network;
    connect(network, &QNetworkReply::metaDataChanged, this, [this] { readHeaders(); });
    connect(network, &QNetworkReply::readyRead, this, [this] { readEvents(); });
    connect(network, &QNetworkReply::finished, this, [this] { readEnd(); });
}

void QRestconfEventStream::readHeaders() {
    m_status = m_network->httpStatusCode();
    if (m_status != 200 || m_open)
        return; // readEnd() reports it, with the body
    const QByteArray type = m_network->rawHeader("Content-Type").toLower();
    if (type.split(';').first().trimmed() != "text/event-stream") {
        end(QtRestconf::Error::InvalidResponseError, QStringLiteral("The answer is not an event stream"));
        return;
    }
    m_open = true;
    opened();
}

bool QRestconfEventStream::parseEvent(const QByteArray &event, QJsonObject *content, QString *error) const {
    if (!m_xml) {
        const QJsonObject root = QJsonDocument::fromJson(event).object();
        QJsonValue notification = root.value(QLatin1String("ietf-restconf:notification"));
        if (notification.isUndefined())
            notification = root.value(QLatin1String("notification"));
        *content = notification.toObject();
        *error = QStringLiteral("An event is not a notification in JSON");
        return notification.isObject();
    }
    // <notification><eventTime/>event</notification>: the schema knows only the event.
    QXmlStreamReader reader(event);
    QXmlStreamNamespaceDeclarations namespaces;
    QByteArray body;
    QString time;
    if (reader.readNextStartElement() && reader.name() == QLatin1String("notification")) {
        namespaces = reader.namespaceDeclarations();
        QXmlStreamWriter writer(&body);
        int depth = 0;
        while (!reader.atEnd()) {
            reader.readNext();
            if (depth == 0 && reader.isStartElement() && reader.name() == QLatin1String("eventTime")) {
                time = reader.readElementText().trimmed();
                continue;
            }
            if (depth == 0 && !reader.isStartElement())
                continue; // the space between, and the end
            if (reader.isStartElement()) {
                writer.writeStartElement(reader.qualifiedName().toString());
                QXmlStreamNamespaceDeclarations own = reader.namespaceDeclarations();
                for (const auto &outer : std::as_const(namespaces)) {
                    bool hidden = depth > 0;
                    for (const auto &declaration : std::as_const(own))
                        hidden = hidden || declaration.prefix() == outer.prefix();
                    if (!hidden)
                        own.append(outer);
                }
                for (const auto &declaration : std::as_const(own)) {
                    if (declaration.prefix().isEmpty())
                        writer.writeDefaultNamespace(declaration.namespaceUri().toString());
                    else
                        writer.writeNamespace(declaration.namespaceUri().toString(), declaration.prefix().toString());
                }
                const auto attributes = reader.attributes();
                for (const auto &attribute : attributes)
                    writer.writeAttribute(attribute.qualifiedName().toString(), attribute.value().toString());
                ++depth;
            } else if (reader.isEndElement()) {
                writer.writeEndElement();
                --depth;
            } else if (reader.isCharacters()) {
                writer.writeCharacters(reader.text().toString());
            }
        }
    }
    if (reader.hasError() || body.isEmpty()) {
        *error = QStringLiteral("An event is not a notification in XML");
        return false;
    }
    if (!m_schema) {
        *error = QStringLiteral("Notifications in XML need a schema");
        return false;
    }
    *content = m_schema->fromXml(body, QString(), error);
    content->insert(QLatin1String("eventTime"), time);
    return error->isEmpty();
}

void QRestconfEventStream::readEvents() {
    if (!m_open)
        return;
    const QList<QByteArray> events = m_parser->feed(m_network->readAll());
    const QPointer<QRestconfEventStream> guard(this);
    for (const QByteArray &event : events) {
        QJsonObject content;
        QString problem;
        if (!parseEvent(event, &content, &problem)) {
            end(QtRestconf::Error::InvalidResponseError, problem);
            return;
        }
        const QString time = content.value(QLatin1String("eventTime")).toString();
        notificationReceived(content, QDateTime::fromString(time, Qt::ISODateWithMs));
        if (!guard || m_finished)
            return;
    }
    if (m_parser->overflowed())
        end(QtRestconf::Error::InvalidResponseError, QStringLiteral("An event is too large"));
}

void QRestconfEventStream::readEnd() {
    m_status = m_network->httpStatusCode();
    if (m_status >= 400) {
        m_errors = QtRestconfPrivate::parseErrors(m_network->readAll());
        const QString text = m_errors.isEmpty() ? QString() : m_errors.first().message();
        end(QtRestconf::Error::ServerError, text.isEmpty() ? m_network->errorString() : text);
    } else if (m_network->error() != QNetworkReply::NoError) {
        end(QtRestconf::Error::TransportError, m_network->errorString());
    } else if (!m_open) {
        end(QtRestconf::Error::InvalidResponseError,
            QStringLiteral("Unexpected status %1").arg(QString::number(m_status)));
    } else {
        end(QtRestconf::Error::NoError, QString());
    }
}

void QRestconfEventStream::end(QtRestconf::Error error, const QString &text) {
    if (m_finished)
        return;
    m_finished = true;
    m_error = error;
    m_errorString = text;
    drop();
    finished(); // a slot may delete the stream
}

void QRestconfEventStream::drop() {
    if (m_lookup) {
        m_lookup->disconnect(this);
        m_lookup->deleteLater();
        m_lookup = nullptr;
    }
    if (m_network) {
        m_network->disconnect(this);
        m_network->abort();
        m_network->deleteLater();
        m_network = nullptr;
    }
}

#include "moc_qrestconfeventstream.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
