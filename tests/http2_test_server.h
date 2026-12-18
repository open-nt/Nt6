// MIT License - see LICENSE
#pragma once

// An HTTP/2 server for the tests, built on the server role of Nt Network's own HTTP/2 connection. It accepts
// connections on a QTcpServer (or a QSslServer that the test sets up) and calls `onHeaders` for every header block of
// every stream; the test answers on the stream and sets its dataReceived. Link the test with the private headers of
// src/network.

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtNetwork/qhttp2configuration.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>

#include "qhttp2connection_p.h"

#include <functional>

class Http2TestServer : public QObject {
public:
    using Stream = QtPrivate::Http2Stream;
    using Headers = QtPrivate::Hpack::HeaderList;

    // `server` is a QTcpServer or a QSslServer that is not listening yet; with none the server makes its own.
    explicit Http2TestServer(QTcpServer *server = nullptr) : m_server(server ? server : &m_own) {
        QObject::connect(m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server->nextPendingConnection())
                attach(socket);
        });
    }

    bool listen() { return m_server->listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return m_server->serverPort(); }

    // Called for each header block of each stream; `first` for the request headers.
    std::function<void(Stream *stream, const Headers &headers, bool endStream, bool first)> onHeaders;
    QHttp2Configuration configuration;
    int connections = 0;
    QList<QPointer<QtPrivate::Http2Connection>> live;

    static QByteArray value(const Headers &headers, const QByteArray &name) {
        for (const auto &h : headers) {
            if (h.first == name)
                return h.second;
        }
        return QByteArray();
    }

private:
    void attach(QTcpSocket *socket) {
        ++connections;
        auto *c = new QtPrivate::Http2Connection(socket, QtPrivate::Http2Connection::Role::Server, configuration,
                                                 socket);
        live.append(c);
        c->newStream = [this](Stream *stream) {
            auto seen = std::make_shared<bool>(false);
            stream->headersReceived = [this, stream, seen](const Headers &headers, bool end) {
                const bool first = !*seen;
                *seen = true;
                if (onHeaders)
                    onHeaders(stream, headers, end, first);
            };
        };
        // After a protocol error the connection is over: close the socket.
        QPointer<QTcpSocket> guard(socket);
        c->connectionClosed = [guard](quint32, const QString &) {
            if (guard)
                guard->disconnectFromHost();
        };
        QObject::connect(socket, &QAbstractSocket::disconnected, c, [c] { c->deviceClosed(QString("closed")); });
        QObject::connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
        c->start();
    }

    QTcpServer m_own;
    QTcpServer *m_server;
};
