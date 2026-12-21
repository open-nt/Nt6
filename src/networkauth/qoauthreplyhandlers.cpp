// MIT License - see LICENSE
#include <QtNetworkAuth/qabstractoauthreplyhandler.h>
#include <QtNetworkAuth/qoauthhttpserverreplyhandler.h>
#include <QtNetworkAuth/qoauthoobreplyhandler.h>

#include "qoauth_p.h"

#include <QtCore/qdebug.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>

/*!
    \class QAbstractOAuthReplyHandler
    \brief The QAbstractOAuthReplyHandler class is the base of the objects that take the answers of an OAuth
    service.

    A reply handler gives the flow its callback(), the redirect URI that the service sends the browser back
    to, and turns what comes back into signals: callbackReceived() with the parameters of the redirect, and
    tokensReceived() with the answer of the token endpoint, which networkReplyFinished() reads.

    \differences
    None beyond those of the handlers.
    \enddifferences

    \sa QOAuthHttpServerReplyHandler, QOAuthOobReplyHandler
*/

/*!
    Constructs a reply handler with the given \a parent.
*/
QAbstractOAuthReplyHandler::QAbstractOAuthReplyHandler(QObject *parent) : QObject(parent) {}

/*!
    Destroys the reply handler.
*/
QAbstractOAuthReplyHandler::~QAbstractOAuthReplyHandler() = default;

/*!
    \fn QString QAbstractOAuthReplyHandler::callback() const
    Returns the redirect URI that the flow sends to the service.
*/

/*!
    \fn void QAbstractOAuthReplyHandler::networkReplyFinished(QNetworkReply *reply)
    Reads \a reply, a finished reply of the token endpoint, and emits tokensReceived() or
    tokenRequestErrorOccurred().
*/

/*!
    \class QOAuthOobReplyHandler
    \brief The QOAuthOobReplyHandler class takes the answers of an OAuth service out of band.

    Its callback is \c oob: the service shows the code to the user rather than redirecting a browser, and the
    application passes it on. It reads the answers of the token endpoint, JSON or form-encoded, and is the
    handler a flow uses when it has none.

    \differences
    None.
    \enddifferences

    \sa QOAuthHttpServerReplyHandler
*/

/*!
    Constructs a reply handler with the given \a parent.
*/
QOAuthOobReplyHandler::QOAuthOobReplyHandler(QObject *parent) : QAbstractOAuthReplyHandler(parent) {}

/*!
    Destroys the reply handler.
*/
QOAuthOobReplyHandler::~QOAuthOobReplyHandler() = default;

/*!
    \reimp

    Returns \c oob.
*/
QString QOAuthOobReplyHandler::callback() const { return QStringLiteral("oob"); }

/*!
    \reimp

    Reads the body of \a reply, also when the HTTP status reports an error, since a token endpoint explains
    its errors in the body.
*/
void QOAuthOobReplyHandler::networkReplyFinished(QNetworkReply *reply) {
    const QByteArray body = reply->readAll();
    if (body.isEmpty() && reply->error() != QNetworkReply::NoError) {
        emit tokenRequestErrorOccurred(QAbstractOAuth::Error::NetworkError, reply->errorString());
        return;
    }
    emit replyDataReceived(body);
    const QVariantMap tokens = QtOAuthPrivate::parseAnswer(body, reply->rawHeader("Content-Type"));
    if (tokens.isEmpty()) {
        emit tokenRequestErrorOccurred(QAbstractOAuth::Error::ServerError,
                                       QStringLiteral("The answer of the token endpoint could not be read"));
        return;
    }
    emit tokensReceived(tokens);
}

/*!
    \class QOAuthHttpServerReplyHandler
    \brief The QOAuthHttpServerReplyHandler class takes the redirect of an OAuth service on a local HTTP
    server.

    The handler listens on the loopback address, and its callback() is \c{http://127.0.0.1:<port>/}: the
    service sends the browser there at the end of the sign-in, and the handler answers the browser with
    callbackText() and emits callbackReceived() with the parameters of the query.

    \code
    auto *handler = new QOAuthHttpServerReplyHandler(1234, this);
    flow->setReplyHandler(handler);
    \endcode

    Requests to other paths than callbackPath() get \c{404 Not Found}.

    \differences
    The callback text is sent as plain text. The handler serves HTTP only, with no TLS.
    \enddifferences

    \sa QOAuth2AuthorizationCodeFlow
*/

/*!
    Constructs a reply handler with the given \a parent that listens on a free port of the loopback address.
*/
QOAuthHttpServerReplyHandler::QOAuthHttpServerReplyHandler(QObject *parent)
    : QOAuthHttpServerReplyHandler(QHostAddress(QHostAddress::LocalHost), 0, parent) {}

/*!
    Constructs a reply handler with the given \a parent that listens on \a port of the loopback address, or on
    a free port if \a port is 0.
*/
QOAuthHttpServerReplyHandler::QOAuthHttpServerReplyHandler(quint16 port, QObject *parent)
    : QOAuthHttpServerReplyHandler(QHostAddress(QHostAddress::LocalHost), port, parent) {}

/*!
    Constructs a reply handler with the given \a parent that listens on \a port of \a address.
*/
QOAuthHttpServerReplyHandler::QOAuthHttpServerReplyHandler(const QHostAddress &address, quint16 port, QObject *parent)
    : QOAuthOobReplyHandler(parent), m_server(new QTcpServer(this)) {
    connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = m_server->nextPendingConnection()) {
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { readRequest(socket); });
        }
    });
    listen(address, port);
}

/*!
    Destroys the reply handler and stops listening.
*/
QOAuthHttpServerReplyHandler::~QOAuthHttpServerReplyHandler() = default;

/*!
    \reimp

    Returns \c{http://<host>:<port><path>}, where the host is callbackHost(), or \c 127.0.0.1 if it is empty.
*/
QString QOAuthHttpServerReplyHandler::callback() const {
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(m_host.isEmpty() ? QStringLiteral("127.0.0.1") : m_host);
    url.setPort(port());
    url.setPath(m_path);
    return url.toString();
}

/*!
    Returns the path the handler takes the redirect on; the default is \c{/}.
*/
QString QOAuthHttpServerReplyHandler::callbackPath() const { return m_path; }

/*!
    Sets the path the handler takes the redirect on to \a path.
*/
void QOAuthHttpServerReplyHandler::setCallbackPath(const QString &path) {
    m_path = path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path;
}

/*!
    Returns the text the browser shows once the redirect has come.
*/
QString QOAuthHttpServerReplyHandler::callbackText() const { return m_text; }

/*!
    Sets the text the browser shows once the redirect has come to \a text.
*/
void QOAuthHttpServerReplyHandler::setCallbackText(const QString &text) { m_text = text; }

/*!
    Returns the host name of callback(); empty means \c 127.0.0.1.
*/
QString QOAuthHttpServerReplyHandler::callbackHost() const { return m_host; }

/*!
    Sets the host name of callback() to \a host, such as \c localhost when the service accepts only that.
*/
void QOAuthHttpServerReplyHandler::setCallbackHost(const QString &host) { m_host = host; }

/*!
    Returns the port the handler listens on, or 0 if it is not listening.
*/
quint16 QOAuthHttpServerReplyHandler::port() const { return m_server->isListening() ? m_server->serverPort() : 0; }

/*!
    Listens on \a port of \a address, or on a free port if \a port is 0. Returns \c true on success.
*/
bool QOAuthHttpServerReplyHandler::listen(const QHostAddress &address, quint16 port) {
    if (m_server->isListening())
        m_server->close();
    if (m_server->listen(address, port))
        return true;
    qWarning() << "QOAuthHttpServerReplyHandler: cannot listen on port" << port;
    return false;
}

/*!
    Stops listening.
*/
void QOAuthHttpServerReplyHandler::close() { m_server->close(); }

/*!
    Returns \c true if the handler is listening.
*/
bool QOAuthHttpServerReplyHandler::isListening() const { return m_server->isListening(); }

void QOAuthHttpServerReplyHandler::readRequest(QTcpSocket *socket) {
    QByteArray request = socket->property("nt_oauth_request").toByteArray() + socket->readAll();
    const qsizetype end = request.indexOf("\r\n\r\n");
    if (end < 0) {
        if (request.size() > 16384)
            socket->abort();
        else
            socket->setProperty("nt_oauth_request", request);
        return;
    }
    const QList<QByteArray> line = request.left(request.indexOf("\r\n")).split(' ');
    const auto reply = [socket](const QByteArray &status, const QByteArray &body) {
        socket->write("HTTP/1.1 " + status + "\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: " +
                      QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
        socket->disconnectFromHost();
    };
    if (line.size() < 3 || line.at(0) != "GET") {
        reply("400 Bad Request", "Bad request\n");
        return;
    }
    const QByteArray &target = line.at(1);
    const qsizetype question = target.indexOf('?');
    const QByteArray path = question < 0 ? target : target.left(question);
    const QByteArray query = question < 0 ? QByteArray() : target.mid(question + 1);
    if (QString::fromUtf8(QByteArray::fromPercentEncoding(path)) != m_path) {
        reply("404 Not Found", "Not found\n");
        return;
    }
    reply("200 OK", m_text.toUtf8());
    emit callbackDataReceived(query);
    emit callbackReceived(QtOAuthPrivate::decodeParameters(query));
}

#include "moc_qabstractoauthreplyhandler.cpp"   // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qoauthhttpserverreplyhandler.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qoauthoobreplyhandler.cpp"        // NOLINT(bugprone-suspicious-include): generated by ntmoc
