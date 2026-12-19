// MIT License - see LICENSE
//
// gRPC over HTTP/2 (https://github.com/grpc/grpc/blob/master/doc/PROTOCOL-HTTP2.md) on the HTTP/2 connection of Nt
// Network. One connection carries every call of the channel; it is made with the first call, and again after it
// fails or the server sends GOAWAY.
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtGrpc/qgrpchttp2channel.h>
#include <QtGrpc/qgrpcoperationcontext.h>
#include <QtNetwork/qtcpsocket.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslsocket.h>
#endif
#ifndef QT_NO_LOCALSOCKET
#include <QtNetwork/qlocalsocket.h>
#endif

#include "qhttp2connection_p.h"

#include <algorithm>

namespace QtPrivate {

namespace {

QtGrpc::StatusCode statusForHttp(int status) {
    // https://github.com/grpc/grpc/blob/master/doc/http-grpc-status-mapping.md
    switch (status) {
    case 400:
        return QtGrpc::StatusCode::Internal;
    case 401:
        return QtGrpc::StatusCode::Unauthenticated;
    case 403:
        return QtGrpc::StatusCode::PermissionDenied;
    case 404:
        return QtGrpc::StatusCode::Unimplemented;
    case 429:
    case 502:
    case 503:
    case 504:
        return QtGrpc::StatusCode::Unavailable;
    default:
        return QtGrpc::StatusCode::Unknown;
    }
}

// The value of grpc-timeout: at most eight digits and a unit.
QByteArray timeoutValue(std::chrono::milliseconds timeout) {
    qint64 ms = std::max<qint64>(0, qint64(timeout.count()));
    if (ms <= 99999999)
        return QByteArray::number(ms) + 'm';
    qint64 s = ms / 1000;
    if (s <= 99999999)
        return QByteArray::number(s) + 'S';
    return QByteArray::number(std::min<qint64>(s / 3600, 99999999)) + 'H';
}

QByteArray frameMessage(const QByteArray &data) {
    QByteArray out;
    out.reserve(5 + data.size());
    const quint32 n = quint32(data.size());
    out.append('\0');
    out.append(char(quint8(n >> 24)));
    out.append(char(quint8(n >> 16)));
    out.append(char(quint8(n >> 8)));
    out.append(char(quint8(n)));
    out.append(data);
    return out;
}

bool reservedKey(const QByteArray &key) {
    return key.isEmpty() || key.startsWith(':') || key == "content-type" || key == "te" || key == "grpc-timeout" ||
           key == "connection" || key == "host" || key == "transfer-encoding" || key == "keep-alive" ||
           key == "upgrade" || key == "proxy-connection";
}

} // namespace

class GrpcLink;

// One call: its context, its stream and what arrived on it.
class GrpcCall : public QObject {
public:
    QPointer<QGrpcOperationContext> context;
    QPointer<GrpcLink> link;
    QPointer<Http2Stream> stream;
    QByteArray in;
    QHash<QByteArray, QByteArray> metadata;
    bool headersSeen = false;
    bool done = false;
    QList<QByteArray> pendingWrites; // before the stream is open
    bool pendingWritesDone = false;
    QTimer deadline;
};

// A connection: the socket and the HTTP/2 connection on it.
class GrpcLink : public QObject {
public:
    QIODevice *socket = nullptr;
    Http2Connection *h2 = nullptr;
    bool ready = false;
    bool retired = false;
    bool failed = false;
    QList<QPointer<GrpcCall>> waiting; // until the connection is ready
};

class GrpcHttp2Channel : public QObject {
public:
    GrpcHttp2Channel(QGrpcHttp2Channel *q, const QUrl &uri) : m_q(q), m_uri(uri) {}
    ~GrpcHttp2Channel() override {
        // Calls in progress end; their contexts may outlive the channel.
        const QList<QPointer<GrpcCall>> calls = m_calls;
        for (const QPointer<GrpcCall> &c : calls) {
            if (c)
                finish(c, QGrpcStatus(QtGrpc::StatusCode::Unavailable, QString("The channel was destroyed")));
        }
    }

    void start(QGrpcOperationContext *context);

    QGrpcHttp2Channel *m_q;
    QUrl m_uri;

private:
    bool useTls() const {
#ifndef QT_NO_SSL
        return m_uri.scheme() == QString("https") || m_q->channelOptions().sslConfiguration().has_value();
#else
        return false;
#endif
    }
    GrpcLink *link();
    void linkReady(GrpcLink *l);
    void linkFailed(GrpcLink *l, const QString &text);
    void retire(GrpcLink *l);
    void maybeDrop(GrpcLink *l);
    void open(GrpcCall *call);
    void onHeaders(GrpcCall *call, const Hpack::HeaderList &headers, bool endStream);
    void onData(GrpcCall *call, const QByteArray &data, bool endStream);
    void finish(GrpcCall *call, const QGrpcStatus &status);
    void drop(GrpcCall *call); // ends a call without finished(): it was cancelled or its operation is gone

    GrpcLink *m_link = nullptr;
    QList<QPointer<GrpcCall>> m_calls;
};

void GrpcHttp2Channel::start(QGrpcOperationContext *context) {
    auto *call = new GrpcCall;
    call->setParent(this);
    call->context = context;
    m_calls.append(call);
    QObject::connect(context, &QGrpcOperationContext::cancelRequested, call, [this, call] { drop(call); });
    QObject::connect(context, &QObject::destroyed, call, [this, call] { drop(call); });
    QObject::connect(context, &QGrpcOperationContext::writeMessageRequested, call, [call](const QByteArray &data) {
        if (call->done)
            return;
        if (call->stream)
            call->stream->sendData(frameMessage(data), false);
        else if (!call->pendingWritesDone)
            call->pendingWrites.append(data);
    });
    QObject::connect(context, &QGrpcOperationContext::writesDoneRequested, call, [call] {
        if (call->done)
            return;
        if (call->stream)
            call->stream->sendData(QByteArray(), true);
        else
            call->pendingWritesDone = true;
    });

    std::optional<std::chrono::milliseconds> timeout = context->callOptions().deadlineTimeout();
    if (!timeout)
        timeout = m_q->channelOptions().deadlineTimeout();
    if (timeout) {
        call->deadline.setSingleShot(true);
        QObject::connect(&call->deadline, &QTimer::timeout, call, [this, call] {
            finish(call, QGrpcStatus(QtGrpc::StatusCode::DeadlineExceeded, QString("Deadline Exceeded")));
        });
        call->deadline.start(int(std::min<qint64>(qint64(timeout->count()), 0x7fffffff)));
    }

    const QString scheme = m_uri.scheme();
    bool supported = scheme == QString("http") || scheme == QString("https");
#ifndef QT_NO_LOCALSOCKET
    supported = supported || scheme == QString("unix");
#endif
#ifdef QT_NO_SSL
    supported = supported && scheme != QString("https");
#endif
    if (!supported || (scheme != QString("unix") && m_uri.host().isEmpty())) {
        QPointer<GrpcCall> guard(call);
        // Not from inside the call that started it: the operation must be able to connect first.
        QTimer::singleShot(0, call, [this, guard, scheme] {
            if (guard)
                finish(guard, QGrpcStatus(QtGrpc::StatusCode::Unavailable,
                                          QString("Unsupported host URI: ") + m_uri.toString()));
        });
        return;
    }
    GrpcLink *l = link();
    call->link = l;
    if (l->ready)
        open(call);
    else
        l->waiting.append(call);
}

GrpcLink *GrpcHttp2Channel::link() {
    if (m_link && !m_link->failed && !(m_link->h2 && m_link->h2->isGoingAway()))
        return m_link;
    if (m_link)
        retire(m_link);
    auto *l = new GrpcLink;
    l->setParent(this);
    m_link = l;
    QPointer<GrpcLink> guard(l);
#ifndef QT_NO_LOCALSOCKET
    if (m_uri.scheme() == QString("unix")) {
        auto *socket = new QLocalSocket(l);
        l->socket = socket;
        QObject::connect(socket, &QLocalSocket::connected, l, [this, l] { linkReady(l); });
        QObject::connect(socket, &QLocalSocket::errorOccurred, l,
                         [this, l, socket](QLocalSocket::LocalSocketError) { linkFailed(l, socket->errorString()); });
        QObject::connect(socket, &QLocalSocket::disconnected, l,
                         [this, l] { linkFailed(l, QString("The connection was closed")); });
        socket->connectToServer(m_uri.path());
        return l;
    }
#endif
    const bool tls = useTls();
    const quint16 port = quint16(m_uri.port(tls ? 443 : 80));
    QTcpSocket *socket = nullptr;
#ifndef QT_NO_SSL
    if (tls) {
        auto *secure = new QSslSocket(l);
        QSslConfiguration config =
            m_q->channelOptions().sslConfiguration().value_or(QSslConfiguration::defaultConfiguration());
        config.setAllowedNextProtocols({QByteArray("h2")});
        secure->setSslConfiguration(config);
        QObject::connect(secure, &QSslSocket::encrypted, l, [this, l, secure] {
            const QByteArray protocol = secure->sslConfiguration().nextNegotiatedProtocol();
            if (!protocol.isEmpty() && protocol != "h2")
                linkFailed(l, QString("The server did not accept HTTP/2"));
            else
                linkReady(l);
        });
        socket = secure;
    }
#endif
    if (!socket) {
        socket = new QTcpSocket(l);
        QObject::connect(socket, &QAbstractSocket::connected, l, [this, l] { linkReady(l); });
    }
    l->socket = socket;
    QObject::connect(socket, &QAbstractSocket::errorOccurred, l, [this, l, socket](QAbstractSocket::SocketError e) {
        if (e == QAbstractSocket::RemoteHostClosedError && l->ready)
            return; // disconnected() follows
        linkFailed(l, socket->errorString());
    });
    QObject::connect(socket, &QAbstractSocket::disconnected, l,
                     [this, l] { linkFailed(l, QString("The connection was closed")); });
#ifndef QT_NO_SSL
    if (tls) {
        static_cast<QSslSocket *>(socket)->connectToHostEncrypted(m_uri.host(), port);
        return l;
    }
#endif
    socket->connectToHost(m_uri.host(), port);
    return l;
}

void GrpcHttp2Channel::linkReady(GrpcLink *l) {
    if (l->ready || l->failed)
        return;
    l->ready = true;
    l->h2 = new Http2Connection(l->socket, Http2Connection::Role::Client, QHttp2Configuration(), l);
    l->h2->goAwayReceived = [this, l](quint32) {
        if (m_link == l)
            retire(l);
    };
    l->h2->connectionClosed = [this, l](quint32, const QString &text) { linkFailed(l, text); };
    l->h2->start();
    const QList<QPointer<GrpcCall>> waiting = l->waiting;
    l->waiting.clear();
    for (const QPointer<GrpcCall> &c : waiting) {
        if (c && !c->done)
            open(c);
    }
}

void GrpcHttp2Channel::linkFailed(GrpcLink *l, const QString &text) {
    if (l->failed)
        return;
    l->failed = true;
    if (m_link == l)
        m_link = nullptr;
    QPointer<GrpcLink> guard(l);
    if (l->h2)
        l->h2->deviceClosed(text); // the streams fail, and their calls with them
    const QList<QPointer<GrpcCall>> calls = m_calls;
    for (const QPointer<GrpcCall> &c : calls) {
        if (c && !c->done && c->link == l)
            finish(c, QGrpcStatus(QtGrpc::StatusCode::Unavailable, text));
    }
    if (guard)
        l->deleteLater();
}

void GrpcHttp2Channel::retire(GrpcLink *l) {
    l->retired = true;
    if (m_link == l)
        m_link = nullptr;
    maybeDrop(l);
}

void GrpcHttp2Channel::maybeDrop(GrpcLink *l) {
    if (!l || !l->retired || l->failed)
        return;
    for (const QPointer<GrpcCall> &c : std::as_const(m_calls)) {
        if (c && !c->done && c->link == l)
            return;
    }
    l->failed = true;
    if (l->h2) {
        l->h2->goAway();
        l->h2->connectionClosed = nullptr;
    }
    if (auto *tcp = qobject_cast<QAbstractSocket *>(l->socket))
        tcp->disconnectFromHost(); // after the GOAWAY is written
    else
        l->socket->close();
    l->deleteLater();
}

void GrpcHttp2Channel::open(GrpcCall *call) {
    GrpcLink *l = call->link;
    QGrpcOperationContext *context = call->context;
    if (!l || !l->h2 || !context) {
        drop(call);
        return;
    }
    Http2Stream *stream = l->h2->createStream();
    if (!stream) {
        finish(call, QGrpcStatus(QtGrpc::StatusCode::Unavailable, QString("The connection is closing")));
        return;
    }
    call->stream = stream;
    stream->headersReceived = [this, call](const Hpack::HeaderList &headers, bool end) {
        onHeaders(call, headers, end);
    };
    stream->dataReceived = [this, call](const QByteArray &data, bool end) { onData(call, data, end); };
    stream->errorOccurred = [this, call](quint32 code, const QString &text) {
        if (code == Http2::Cancel)
            finish(call, QGrpcStatus(QtGrpc::StatusCode::Cancelled, text));
        else if (code == Http2::RefusedStream || code == Http2::ConnectError)
            finish(call, QGrpcStatus(QtGrpc::StatusCode::Unavailable, text));
        else
            finish(call, QGrpcStatus(QtGrpc::StatusCode::Internal, text));
    };

    const bool tls = useTls();
    QByteArray authority = "localhost";
    if (m_uri.scheme() != QString("unix")) {
        authority = m_uri.host(QUrl::FullyEncoded).toUtf8();
        if (authority.contains(':'))
            authority = '[' + authority + ']';
        if (m_uri.port() >= 0)
            authority += ':' + QByteArray::number(m_uri.port());
    }
    const QByteArray suffix = m_q->channelOptions().serializationFormat().suffix();
    Hpack::HeaderList headers = {
        {":method", "POST"},
        {":scheme", tls ? "https" : "http"},
        {":path", '/' + QByteArray(context->service().data(), context->service().size()) + '/' +
                      QByteArray(context->method().data(), context->method().size())},
        {":authority", authority},
        {"content-type", suffix.isEmpty() ? QByteArray("application/grpc") : "application/grpc+" + suffix},
        {"te", "trailers"},
        {"user-agent", "grpc-nt/6"},
    };
    std::optional<std::chrono::milliseconds> timeout = context->callOptions().deadlineTimeout();
    if (!timeout)
        timeout = m_q->channelOptions().deadlineTimeout();
    if (timeout)
        headers.append(Hpack::HeaderField("grpc-timeout", timeoutValue(*timeout)));
    QHash<QByteArray, QByteArray> metadata = m_q->channelOptions().metadata();
    const QHash<QByteArray, QByteArray> &callMetadata = context->callOptions().metadata();
    for (auto it = callMetadata.cbegin(); it != callMetadata.cend(); ++it)
        metadata.insert(it.key(), it.value());
    for (auto it = metadata.cbegin(); it != metadata.cend(); ++it) {
        const QByteArray key = it.key().toLower();
        if (!reservedKey(key))
            headers.append(Hpack::HeaderField(key, it.value()));
    }
    stream->sendHeaders(headers, false);
    const QtGrpc::RpcType type = context->type();
    const bool single = type == QtGrpc::RpcType::UnaryCall || type == QtGrpc::RpcType::ServerStreaming;
    // A unary call and a server stream send their one message and end; the client streams go on.
    stream->sendData(frameMessage(QByteArray(context->argument().data(), context->argument().size())), single);
    if (!single) {
        for (const QByteArray &data : std::as_const(call->pendingWrites))
            stream->sendData(frameMessage(data), false);
        call->pendingWrites.clear();
        if (call->pendingWritesDone)
            stream->sendData(QByteArray(), true);
    }
}

void GrpcHttp2Channel::onHeaders(GrpcCall *call, const Hpack::HeaderList &headers, bool endStream) {
    if (call->done)
        return;
    int httpStatus = -1;
    QByteArray grpcStatus;
    bool hasGrpcStatus = false;
    QByteArray grpcMessage;
    QByteArray contentType;
    for (const auto &h : headers) {
        if (h.first == ":status") {
            httpStatus = h.second.toInt();
        } else if (h.first == "grpc-status") {
            grpcStatus = h.second;
            hasGrpcStatus = true;
        } else if (h.first == "grpc-message") {
            grpcMessage = h.second;
        } else if (!h.first.startsWith(':')) {
            if (h.first == "content-type")
                contentType = h.second;
            call->metadata.insert(h.first, h.second);
        }
    }
    if (!call->headersSeen) {
        if (httpStatus >= 100 && httpStatus < 200 && !endStream)
            return; // an interim response
        call->headersSeen = true;
        if (httpStatus != 200) {
            finish(call, QGrpcStatus(statusForHttp(httpStatus),
                                     QString("The server answered with HTTP status ") + QString::number(httpStatus)));
            return;
        }
        if (!hasGrpcStatus && !contentType.startsWith("application/grpc")) {
            finish(call,
                   QGrpcStatus(QtGrpc::StatusCode::Unknown,
                               QString("The server answered with the content type ") + QString::fromUtf8(contentType)));
            return;
        }
    }
    if (call->context)
        call->context->setServerMetadata(call->metadata);
    if (!endStream)
        return;
    if (!call->in.isEmpty()) {
        finish(call, QGrpcStatus(QtGrpc::StatusCode::Internal, QString("The last message is incomplete")));
        return;
    }
    if (!hasGrpcStatus) {
        finish(call, QGrpcStatus(QtGrpc::StatusCode::Unknown, QString("The server sent no grpc-status")));
        return;
    }
    bool ok = false;
    const int code = grpcStatus.toInt(&ok);
    const QString message = QString::fromUtf8(QByteArray::fromPercentEncoding(grpcMessage));
    if (!ok || code < 0 || code > 16)
        finish(call, QGrpcStatus(QtGrpc::StatusCode::Unknown, message));
    else
        finish(call, QGrpcStatus(QtGrpc::StatusCode(code), message));
}

void GrpcHttp2Channel::onData(GrpcCall *call, const QByteArray &data, bool endStream) {
    if (call->done)
        return;
    call->in.append(data);
    qsizetype pos = 0;
    QPointer<GrpcCall> guard(call);
    while (call->in.size() - pos >= 5) {
        const char *p = call->in.constData() + pos;
        const quint8 compressed = quint8(p[0]);
        const quint32 length = (quint32(quint8(p[1])) << 24) | (quint32(quint8(p[2])) << 16) |
                               (quint32(quint8(p[3])) << 8) | quint32(quint8(p[4]));
        if (compressed != 0) {
            finish(call, QGrpcStatus(QtGrpc::StatusCode::Internal, QString("Compressed messages are not supported")));
            return;
        }
        if (call->in.size() - pos - 5 < qint64(length))
            break;
        const QByteArray message = call->in.mid(pos + 5, qsizetype(length));
        pos += 5 + qsizetype(length);
        if (call->context)
            call->context->messageReceived(message);
        if (!guard || call->done)
            return;
    }
    call->in = call->in.mid(pos);
    if (endStream) // the stream ended without trailers
        finish(call, QGrpcStatus(QtGrpc::StatusCode::Unknown, QString("The server sent no grpc-status")));
}

void GrpcHttp2Channel::finish(GrpcCall *call, const QGrpcStatus &status) {
    if (call->done)
        return;
    QPointer<QGrpcOperationContext> context = call->context;
    drop(call);
    if (context)
        context->finished(status);
}

void GrpcHttp2Channel::drop(GrpcCall *call) {
    if (call->done)
        return;
    call->done = true;
    call->deadline.stop();
    if (call->stream) {
        Http2Stream *s = call->stream;
        s->headersReceived = nullptr;
        s->dataReceived = nullptr;
        s->errorOccurred = nullptr;
        if (s->state() != Http2Stream::State::Closed)
            s->reset(Http2::Cancel);
    }
    call->stream = nullptr;
    if (call->context)
        call->context->disconnect(call);
    m_calls.removeAll(QPointer<GrpcCall>(call));
    GrpcLink *l = call->link;
    call->deleteLater();
    maybeDrop(l);
}

} // namespace QtPrivate

/*!
    \class QGrpcHttp2Channel
    \inmodule NtGrpc
    \since 6.5
    \brief The QGrpcHttp2Channel class carries gRPC calls over HTTP/2.

    The channel connects to the server of its URL with the first call, and keeps the connection for the calls that
    follow; each call is a stream of the connection. A URL with \c http uses HTTP/2 without TLS (prior knowledge), one
    with \c https uses TLS, where the server must accept \c h2, and one with \c unix connects to the local socket of
    its path:

    \code
    auto channel = std::make_shared<QGrpcHttp2Channel>(QUrl("http://localhost:50051"));
    client.attachChannel(channel);
    \endcode

    A call fails with QtGrpc::StatusCode::Unavailable when the server cannot be reached or the connection fails;
    the next call connects again.

    \differences
    Messages are never compressed, and a compressed message from the server fails the call. HTTP/2 is Nt's own, with
    the default QHttp2Configuration. The name of the host is looked up synchronously when the channel connects.
    \enddifferences

    \sa QGrpcChannelOptions, QGrpcClientBase
*/

/*!
    Constructs a channel to \a hostUri, with the default options.
*/
QGrpcHttp2Channel::QGrpcHttp2Channel(const QUrl &hostUri)
    : d(std::make_unique<QtPrivate::GrpcHttp2Channel>(this, hostUri)) {}

/*!
    Constructs a channel to \a hostUri with \a options.
*/
QGrpcHttp2Channel::QGrpcHttp2Channel(const QUrl &hostUri, const QGrpcChannelOptions &options)
    : QAbstractGrpcChannel(options), d(std::make_unique<QtPrivate::GrpcHttp2Channel>(this, hostUri)) {}

/*!
    Destroys the channel. Calls in progress end with QtGrpc::StatusCode::Unavailable.
*/
QGrpcHttp2Channel::~QGrpcHttp2Channel() = default;

/*!
    Returns the URL of the server.
*/
QUrl QGrpcHttp2Channel::hostUri() const noexcept { return d->m_uri; }

/*!
    \reimp

    Returns the serializer of the serialization format of the channel options.
*/
std::shared_ptr<QAbstractProtobufSerializer> QGrpcHttp2Channel::serializer() const {
    return channelOptions().serializationFormat().serializer();
}

// Every kind of call starts the same way; the type in the context tells the rest.
void QGrpcHttp2Channel::call(QGrpcOperationContext *operationContext) { d->start(operationContext); }

void QGrpcHttp2Channel::serverStream(QGrpcOperationContext *operationContext) { d->start(operationContext); }

void QGrpcHttp2Channel::clientStream(QGrpcOperationContext *operationContext) { d->start(operationContext); }

void QGrpcHttp2Channel::bidiStream(QGrpcOperationContext *operationContext) { d->start(operationContext); }
