// MIT License - see LICENSE
#include "qrestconfprotocol_p.h"

#include <QtRestconf/qrestconfreply.h>

#include <QtCore/qjsondocument.h>
#include <QtYang/qyangcontext.h>

/*!
    \class QRestconfReply
    \inmodule NtRestconf
    \since 6.6
    \brief The QRestconfReply class holds the answer to a request of QRestconfClient.

    finished() is emitted once for each reply. After it, data() holds the YANG instance data of the answer in the JSON
    encoding of RFC 7951, also when it came as XML, where the members at the top have the name of their module in
    front and 64-bit numbers are strings. If the request failed, error() says in which way, errorString() gives a
    message, and errors() lists what the server reported.

    The reply belongs to the client that made it. Delete it with deleteLater() when it is no longer needed; deleting
    a reply that is not finished aborts the request.

    \differences
    This class is part of Nt only; Qt has no RESTCONF support.
    \enddifferences

    \sa QRestconfClient
*/

QRestconfReply::QRestconfReply(QNetworkReply *network, QObject *parent)
    : QObject(parent), m_network(network), m_url(network ? network->url() : QUrl()) {}

/*!
    Destroys the reply. A request that is still running is aborted.
*/
QRestconfReply::~QRestconfReply() {
    if (m_network) {
        m_network->disconnect(this);
        m_network->abort();
        m_network->deleteLater();
    }
}

/*!
    \fn QUrl QRestconfReply::url() const

    Returns the URL of the request.
*/

/*!
    \fn bool QRestconfReply::isFinished() const

    Returns \c true if the server has answered or the request has failed; otherwise returns \c false.

    \sa finished()
*/

/*!
    \fn bool QRestconfReply::isSuccessful() const

    Returns \c true if the request is finished and did not fail; otherwise returns \c false.

    \sa error()
*/

/*!
    \fn QtRestconf::Error QRestconfReply::error() const

    Returns in which way the request failed, or QtRestconf::Error::NoError.

    \sa errorString(), errors()
*/

/*!
    \fn QString QRestconfReply::errorString() const

    Returns a message about the failure: that of the server's first error if it sent one.

    \sa error()
*/

/*!
    \fn QList<QRestconfError> QRestconfReply::errors() const

    Returns the errors that the server reported.
*/

/*!
    \fn QNetworkReply::NetworkError QRestconfReply::networkError() const

    Returns the error of the HTTP request, which tells the causes of QtRestconf::Error::TransportError apart.
*/

/*!
    \fn int QRestconfReply::httpStatusCode() const

    Returns the HTTP status code of the answer, or 0 if there was none. A successful request has 200 with data, 201
    if it created a resource, 204 without data and 304 if the resource still has the tag given to
    QRestconfRequest::setIfNoneMatch().
*/

/*!
    \fn QJsonObject QRestconfReply::data() const

    Returns the data of a successful answer; empty if it had none, or if it was XML and the client has no
    QRestconfClient::schema() to read it with.

    \sa output(), body()
*/

/*!
    Returns the output parameters of an operation: the content of the \c output member of data().

    \sa QRestconfClient::invoke()
*/
QJsonObject QRestconfReply::output() const {
    for (auto it = m_data.constBegin(); it != m_data.constEnd(); ++it) {
        if (it.key() == QLatin1String("output") || it.key().endsWith(QLatin1String(":output")))
            return it.value().toObject();
    }
    return QJsonObject();
}

/*!
    \fn QByteArray QRestconfReply::body() const

    Returns the body of the answer as the server sent it, also when the request failed.
*/

/*!
    \fn QByteArray QRestconfReply::entityTag() const

    Returns the entity tag of the resource with its quotes, or an empty array if the server sent none. Pass it to
    QRestconfRequest::setIfMatch() to change the resource only if nobody else has.
*/

/*!
    \fn QDateTime QRestconfReply::lastModified() const

    Returns when the resource last changed, or an invalid time if the server did not say.
*/

/*!
    \fn QUrl QRestconfReply::location() const

    Returns the URL of the resource that a POST request created.
*/

/*!
    Aborts the request. finished() follows, with QtRestconf::Error::OperationCanceledError. Does nothing if the
    reply is finished.
*/
void QRestconfReply::abort() {
    if (m_network)
        m_network->abort();
}

// Takes over what the finished HTTP reply holds. The data of the answer is in the node at `path`.
void QRestconfReply::readResponse(Decoding decoding, const QYangContext *schema, const QString &path) {
    QNetworkReply *network = m_network;
    m_network = nullptr;
    network->deleteLater();
    m_url = network->url();
    m_status = network->httpStatusCode();
    m_networkError = network->error();
    m_body = network->readAll();
    // Some servers answer in the other format than the one they were asked for.
    const QByteArray type = network->rawHeader("Content-Type").toLower();
    m_entityTag = network->rawHeader("ETag");
    m_lastModified = network->header(QNetworkRequest::LastModifiedHeader).toDateTime();
    const QByteArray location = network->rawHeader("Location");
    if (!location.isEmpty())
        m_location = m_url.resolved(QUrl::fromEncoded(location));

    if (m_networkError == QNetworkReply::OperationCanceledError) {
        fail(QtRestconf::Error::OperationCanceledError, network->errorString());
    } else if (m_status >= 400) {
        m_errors = QtRestconfPrivate::parseErrors(m_body);
        QString text = m_errors.isEmpty() ? QString() : m_errors.first().message();
        if (text.isEmpty() && !m_errors.isEmpty())
            text = m_errors.first().tag();
        if (text.isEmpty())
            text = QStringLiteral("The server replied %1 %2")
                       .arg(QString::number(m_status), QString::fromUtf8(network->httpReasonPhrase()));
        fail(QtRestconf::Error::ServerError, text);
    } else if (m_networkError != QNetworkReply::NoError) {
        fail(QtRestconf::Error::TransportError, network->errorString());
    } else if ((m_status < 200 || m_status > 299) && m_status != 304) {
        fail(QtRestconf::Error::InvalidResponseError,
             QStringLiteral("Unexpected status %1").arg(QString::number(m_status)));
    } else if (decoding == Raw || m_body.trimmed().isEmpty()) {
        return;
    } else if (decoding == FromXml ? !type.contains("json") : type.contains("xml") && schema) {
        QString reason;
        if (schema)
            m_data = schema->fromXml(m_body, path, &reason);
        if (!reason.isEmpty())
            fail(QtRestconf::Error::InvalidResponseError, QStringLiteral("The answer does not fit: %1").arg(reason));
    } else {
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(m_body, &parseError);
        if (document.isObject())
            m_data = document.object();
        else if (parseError.error != QJsonParseError::NoError)
            fail(QtRestconf::Error::InvalidResponseError,
                 QStringLiteral("The answer is not JSON: %1").arg(parseError.errorString()));
        else
            fail(QtRestconf::Error::InvalidResponseError, QStringLiteral("The answer is not a JSON object"));
    }
}

void QRestconfReply::fail(QtRestconf::Error error, const QString &text) {
    m_error = error;
    m_errorString = text;
}

void QRestconfReply::finish() {
    m_finished = true;
    finished(); // a slot may delete the reply
}

#include "moc_qrestconfreply.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
