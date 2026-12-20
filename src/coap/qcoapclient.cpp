// MIT License - see LICENSE
#include "qcoapprotocol_p.h"

#include <QtCoap/qcoapclient.h>
#include <QtCoap/qcoapreply.h>
#include <QtCoap/qcoapresourcediscoveryreply.h>
#include <QtCoap/qcoapsecurityconfiguration.h>
#include <QtCore/qdebug.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qmap.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrandom.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qhostinfo.h>
#include <QtNetwork/qnetworkdatagram.h>
#include <QtNetwork/qudpsocket.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

using namespace QtCoapPrivate;

namespace {

quint8 methodCode(QtCoap::Method method) {
    switch (method) {
    case QtCoap::Method::Get:
        return CodeGet;
    case QtCoap::Method::Post:
        return CodePost;
    case QtCoap::Method::Put:
        return CodePut;
    case QtCoap::Method::Delete:
        return CodeDelete;
    default:
        return CodeEmpty;
    }
}

QHostAddress normalized(const QHostAddress &address) {
    bool ok = false;
    const quint32 v4 = address.toIPv4Address(&ok);
    return ok ? QHostAddress(v4) : address;
}

// The observe sequence numbers of RFC 7641 section 3.4: is `next` newer than `last`, received `elapsedMs` later?
bool isFresher(quint32 last, quint32 next, qint64 elapsedMs) {
    constexpr quint32 half = 1u << 23;
    return (last < next && next - last < half) || (last > next && last - next > half) || elapsedMs > 128000;
}

} // namespace

// One exchange: a request, the blocks it takes, and its responses or notifications.
struct CoapExchange {
    QPointer<QCoapReply> reply;
    QCoapRequest request; // the message as sent: URL options added, no Block options, no payload
    QByteArray payload;   // the whole request payload
    quint8 code = CodeGet;
    QHostAddress address;
    quint16 port = QtCoap::DefaultPort;
    QCoapToken token;
    bool resolved = false;
    bool multicast = false;
    bool discovery = false;
    bool observe = false;
    bool cancelling = false;
    bool done = false;

    // The message in flight and its retransmission.
    QByteArray datagram;
    quint16 messageId = 0;
    bool awaitingAck = false;
    int retransmissions = 0;
    int timeoutMs = 0;
    std::unique_ptr<QTimer> timer;

    // Block1: the block of the request payload in flight, or -1 if the payload goes whole.
    int block1Szx = -1;
    quint32 block1Number = 0;
    // Block2: the payload of the response received so far.
    QByteArray block2Data;
    bool block2Running = false;

    // Observe: the number and arrival of the last notification, and the message IDs already processed.
    bool haveObserve = false;
    quint32 lastObserve = 0;
    QElapsedTimer lastNotification;
    QList<quint16> seenIds;
};

struct QCoapClientPrivate {
    QCoapClient *q = nullptr;
    QtCoap::SecurityMode securityMode = QtCoap::SecurityMode::NoSecurity;
    QCoapSecurityConfiguration security;
    QUdpSocket *socket = nullptr;
    QMap<QAbstractSocket::SocketOption, QVariant> socketOptions;
    quint16 blockSize = 0;
    uint maximumServerResponseDelay = 250000;
    uint ackTimeout = 2000;
    double ackRandomFactor = 1.5;
    uint maximumRetransmitCount = 4;
    int minimumTokenSize = 4;
    quint16 nextMessageId = 0;
    std::vector<std::unique_ptr<CoapExchange>> exchanges;
    bool sweepQueued = false;

    QCoapReply *start(QtCoap::Method method, const QCoapRequest &request, const QByteArray &payload, bool discovery);
    bool ensureSocket();
    void readPending();
    void handleDatagram(const QByteArray &datagram, const QHostAddress &sender, quint16 senderPort);
    void processResponse(CoapExchange *ex, QCoapMessage message, quint8 code, const QHostAddress &sender);
    void completeResponse(CoapExchange *ex, const QCoapMessage &message, quint8 code, const QHostAddress &sender);
    void send(CoapExchange *ex, const QCoapMessage &message, quint8 code);
    void sendFirst(CoapExchange *ex);
    void sendBlock1(CoapExchange *ex);
    void sendBlock2Request(CoapExchange *ex, quint32 number, int szx);
    void sendEmpty(QCoapMessage::Type type, quint16 messageId, const QHostAddress &address, quint16 port);
    void onTimeout(CoapExchange *ex);
    void fail(CoapExchange *ex, QtCoap::Error error);
    void finish(CoapExchange *ex);
    void retire(CoapExchange *ex);
    void replyDestroyed(QCoapReply *reply);
    void abort(QCoapReply *reply);
    CoapExchange *exchangeFor(const QCoapReply *reply) const;
    QCoapToken newToken() const;
    quint16 newMessageId() { return nextMessageId++; }
    int initialTimeout() const;
    int nonResponseTimeout() const;
    QCoapMessage baseMessage(const CoapExchange *ex) const;
};

namespace {

// The URL with the scheme and port filled in, or an empty URL if the client cannot send to it.
QUrl adjustedUrl(const QUrl &url, bool secure) {
    QUrl result = url;
    if (result.scheme().isEmpty())
        result.setScheme(secure ? QStringLiteral("coaps") : QStringLiteral("coap"));
    if (result.scheme() != (secure ? QLatin1String("coaps") : QLatin1String("coap")) || result.host().isEmpty())
        return QUrl();
    if (result.port() == -1)
        result.setPort(secure ? QtCoap::DefaultSecurePort : QtCoap::DefaultPort);
    return result;
}

void addUriOptions(QCoapRequest *request, const QUrl &url) {
    request->removeOption(QCoapOption::UriHost);
    request->removeOption(QCoapOption::UriPort);
    request->removeOption(QCoapOption::UriPath);
    request->removeOption(QCoapOption::UriQuery);
    request->removeOption(QCoapOption::ProxyUri);
    QHostAddress literal;
    if (!literal.setAddress(url.host()))
        request->addOption(QCoapOption(QCoapOption::UriHost, url.host()));
    const QByteArray path = url.path(QUrl::FullyEncoded).toUtf8();
    if (!path.isEmpty() && path != "/") {
        const QList<QByteArray> segments = path.mid(path.startsWith('/') ? 1 : 0).split('/');
        for (const QByteArray &segment : segments)
            request->addOption(QCoapOption::UriPath, QByteArray::fromPercentEncoding(segment));
    }
    if (url.hasQuery()) {
        for (const QByteArray &argument : url.query(QUrl::FullyEncoded).toUtf8().split('&')) {
            if (!argument.isEmpty())
                request->addOption(QCoapOption::UriQuery, QByteArray::fromPercentEncoding(argument));
        }
    }
}

bool isMulticast(const QHostAddress &address) {
    if (address.protocol() == QAbstractSocket::IPv4Protocol)
        return (address.toIPv4Address() >> 28) == 0xE;
    return address.protocol() == QAbstractSocket::IPv6Protocol && address.toString().startsWith(QLatin1String("ff"));
}

} // namespace

QCoapToken QCoapClientPrivate::newToken() const {
    const int length = std::clamp(minimumTokenSize, 1, 8);
    for (;;) {
        QCoapToken token(length, Qt::Uninitialized);
        for (char &c : token)
            c = static_cast<char>(QtCoap::randomGenerator().bounded(256));
        const bool used = std::any_of(exchanges.begin(), exchanges.end(),
                                      [&](const auto &ex) { return !ex->done && ex->token == token; });
        if (!used)
            return token;
    }
}

int QCoapClientPrivate::initialTimeout() const {
    const double low = ackTimeout;
    const double high = ackTimeout * std::max(1.0, ackRandomFactor);
    return static_cast<int>(QtCoap::randomGenerator().bounded(low, high));
}

// How long a non-confirmable request, or a request acknowledged without its response, waits for the response:
// the time a confirmable message takes to give up (MAX_TRANSMIT_WAIT of RFC 7252 section 4.8.2).
int QCoapClientPrivate::nonResponseTimeout() const {
    const double wait =
        ackTimeout * (std::pow(2.0, static_cast<double>(maximumRetransmitCount) + 1.0) - 1.0) * ackRandomFactor;
    return static_cast<int>(std::min(wait, 2147483647.0));
}

QCoapMessage QCoapClientPrivate::baseMessage(const CoapExchange *ex) const {
    QCoapMessage message = ex->request;
    message.removeOption(QCoapOption::Block1);
    message.removeOption(QCoapOption::Block2);
    message.removeOption(QCoapOption::Size1);
    message.setToken(ex->token);
    message.setPayload(QByteArray());
    return message;
}

bool QCoapClientPrivate::ensureSocket() {
    if (socket)
        return true;
    socket = new QUdpSocket(q);
    if (!socket->bind(QHostAddress(QHostAddress::Any), 0)) {
        delete socket;
        socket = nullptr;
        return false;
    }
    for (auto it = socketOptions.cbegin(); it != socketOptions.cend(); ++it)
        socket->setSocketOption(it.key(), it.value());
    QObject::connect(socket, &QUdpSocket::readyRead, q, [this] { readPending(); });
    return true;
}

QCoapReply *QCoapClientPrivate::start(QtCoap::Method method, const QCoapRequest &request, const QByteArray &payload,
                                      bool discovery) {
    if (securityMode != QtCoap::SecurityMode::NoSecurity) {
        qWarning("QCoapClient: DTLS is not supported; only QtCoap::SecurityMode::NoSecurity works");
        return nullptr;
    }
    const QUrl url = adjustedUrl(request.url(), false);
    if (!url.isValid()) {
        qWarning() << "QCoapClient: cannot send a request to" << request.url();
        return nullptr;
    }
    QUrl proxy;
    if (!request.proxyUrl().isEmpty()) {
        proxy = adjustedUrl(request.proxyUrl(), false);
        if (!proxy.isValid()) {
            qWarning() << "QCoapClient: cannot send a request through" << request.proxyUrl();
            return nullptr;
        }
    }

    auto ex = std::make_unique<CoapExchange>();
    ex->request = request;
    ex->request.m_url = url;
    ex->request.m_proxyUrl = proxy;
    ex->request.m_method = method;
    ex->code = methodCode(method);
    ex->payload = payload;
    ex->discovery = discovery;
    ex->token = request.token().isEmpty() ? newToken() : request.token();
    ex->observe = request.isObserve();
    const QUrl &target = proxy.isEmpty() ? url : proxy;
    ex->port = static_cast<quint16>(target.port());
    if (proxy.isEmpty()) {
        addUriOptions(&ex->request, url);
    } else {
        ex->request.removeOption(QCoapOption::ProxyUri);
        ex->request.addOption(QCoapOption(QCoapOption::ProxyUri, QString::fromUtf8(url.toEncoded())));
    }

    QCoapReply *reply = discovery ? new QCoapResourceDiscoveryReply(ex->request, q) : new QCoapReply(ex->request, q);
    reply->m_client = this;
    reply->m_running = true;
    ex->reply = reply;
    CoapExchange *raw = ex.get();
    exchanges.push_back(std::move(ex));

    QHostAddress literal;
    if (literal.setAddress(target.host())) {
        raw->address = normalized(literal);
        raw->resolved = true;
        raw->multicast = isMulticast(raw->address);
        // Sent from the event loop, so that the caller can connect to the reply first.
        QTimer::singleShot(0, reply, [this, raw] { sendFirst(raw); });
    } else {
        QPointer<QCoapReply> guard(reply);
        QHostInfo::lookupHost(target.host(), reply, [this, raw, guard](const QHostInfo &info) {
            if (!guard || raw->done)
                return;
            QHostAddress chosen;
            for (const QHostAddress &a : info.addresses()) {
                if (chosen.isNull() || (chosen.protocol() != QAbstractSocket::IPv4Protocol &&
                                        a.protocol() == QAbstractSocket::IPv4Protocol))
                    chosen = a;
            }
            if (chosen.isNull()) {
                fail(raw, QtCoap::Error::HostNotFound);
                return;
            }
            raw->address = normalized(chosen);
            raw->resolved = true;
            raw->multicast = isMulticast(raw->address);
            sendFirst(raw);
        });
    }
    return reply;
}

void QCoapClientPrivate::send(CoapExchange *ex, const QCoapMessage &message, quint8 code) {
    if (!ensureSocket()) {
        fail(ex, QtCoap::Error::AddressInUse);
        return;
    }
    QCoapMessage m = message;
    ex->messageId = newMessageId();
    m.setMessageId(ex->messageId);
    if (ex->multicast)
        m.setType(QCoapMessage::Type::NonConfirmable);
    ex->datagram = encode(m, code);
    socket->writeDatagram(ex->datagram, ex->address, ex->port);

    if (!ex->timer) {
        ex->timer = std::make_unique<QTimer>();
        ex->timer->setSingleShot(true);
        QObject::connect(ex->timer.get(), &QTimer::timeout, q, [this, ex] { onTimeout(ex); });
    }
    ex->retransmissions = 0;
    ex->awaitingAck = m.type() == QCoapMessage::Type::Confirmable;
    if (ex->awaitingAck)
        ex->timeoutMs = initialTimeout();
    else if (ex->multicast)
        ex->timeoutMs = static_cast<int>(std::min<uint>(maximumServerResponseDelay, 2147483647u));
    else
        ex->timeoutMs = nonResponseTimeout();
    ex->timer->start(ex->timeoutMs);
}

void QCoapClientPrivate::sendFirst(CoapExchange *ex) {
    if (ex->done)
        return;
    const qsizetype limit = blockSize > 0 ? blockSize : 1024;
    if (ex->payload.size() > limit && !ex->multicast) {
        ex->block1Szx = szxForSize(static_cast<int>(limit));
        ex->block1Number = 0;
        sendBlock1(ex);
        return;
    }
    QCoapMessage message = baseMessage(ex);
    message.setPayload(ex->payload);
    if (blockSize > 0 && ex->code == CodeGet && !ex->multicast)
        message.addOption(blockOption(QCoapOption::Block2, 0, false, szxForSize(blockSize)));
    send(ex, message, ex->code);
}

void QCoapClientPrivate::sendBlock1(CoapExchange *ex) {
    const int size = 16 << ex->block1Szx;
    const qsizetype offset = static_cast<qsizetype>(ex->block1Number) * size;
    const bool more = offset + size < ex->payload.size();
    QCoapMessage message = baseMessage(ex);
    message.addOption(blockOption(QCoapOption::Block1, ex->block1Number, more, ex->block1Szx));
    if (ex->block1Number == 0)
        message.addOption(QCoapOption(QCoapOption::Size1, static_cast<quint32>(ex->payload.size())));
    message.setPayload(ex->payload.mid(offset, size));
    send(ex, message, ex->code);
}

void QCoapClientPrivate::sendBlock2Request(CoapExchange *ex, quint32 number, int szx) {
    QCoapMessage message = baseMessage(ex);
    quint8 code = ex->code;
    if (ex->observe) {
        // The rest of a notification is fetched with plain GETs (RFC 7959 section 2.6).
        message.removeOption(QCoapOption::Observe);
        code = CodeGet;
    } else if (code != CodeGet) {
        message.setPayload(QByteArray()); // the request payload went with the first exchange
    }
    message.addOption(blockOption(QCoapOption::Block2, number, false, szx));
    send(ex, message, code);
}

void QCoapClientPrivate::sendEmpty(QCoapMessage::Type type, quint16 messageId, const QHostAddress &address,
                                   quint16 port) {
    if (!socket)
        return;
    QCoapMessage m;
    m.setType(type);
    m.setMessageId(messageId);
    socket->writeDatagram(encode(m, CodeEmpty), address, port);
}

void QCoapClientPrivate::onTimeout(CoapExchange *ex) {
    if (ex->done)
        return;
    if (ex->awaitingAck) {
        if (static_cast<uint>(ex->retransmissions) < maximumRetransmitCount && socket) {
            ++ex->retransmissions;
            ex->timeoutMs *= 2;
            socket->writeDatagram(ex->datagram, ex->address, ex->port);
            ex->timer->start(ex->timeoutMs);
            return;
        }
        if (ex->cancelling)
            finish(ex); // the server did not answer the cancellation; the observation ends all the same
        else
            fail(ex, QtCoap::Error::TimeOut);
        return;
    }
    if (ex->multicast || ex->cancelling) {
        finish(ex);
        return;
    }
    if (ex->observe && ex->haveObserve && !ex->block2Running && !ex->cancelling)
        return; // an established observation waits for notifications as long as it is not cancelled
    fail(ex, QtCoap::Error::TimeOut);
}

void QCoapClientPrivate::readPending() {
    while (socket && socket->hasPendingDatagrams()) {
        const QNetworkDatagram datagram = socket->receiveDatagram();
        handleDatagram(datagram.data(), normalized(datagram.senderAddress()),
                       static_cast<quint16>(datagram.senderPort()));
    }
}

void QCoapClientPrivate::handleDatagram(const QByteArray &datagram, const QHostAddress &sender, quint16 senderPort) {
    QCoapMessage message;
    quint8 code = 0;
    if (!decode(datagram, &message, &code)) {
        // A confirmable message that cannot be parsed is rejected (RFC 7252 section 4.2).
        QCoapMessage::Type type{};
        quint16 id = 0;
        if (peekHeader(datagram, &type, &id) && type == QCoapMessage::Type::Confirmable)
            sendEmpty(QCoapMessage::Type::Reset, id, sender, senderPort);
        return;
    }

    const QCoapMessage::Type type = message.type();
    if (type == QCoapMessage::Type::Acknowledgment || type == QCoapMessage::Type::Reset) {
        auto it = std::find_if(exchanges.begin(), exchanges.end(), [&](const auto &ex) {
            return !ex->done && ex->awaitingAck && ex->messageId == message.messageId();
        });
        if (it == exchanges.end())
            return;
        CoapExchange *ex = it->get();
        ex->awaitingAck = false;
        ex->timer->stop();
        if (type == QCoapMessage::Type::Reset) {
            fail(ex, QtCoap::Error::Unknown);
            return;
        }
        if (code == CodeEmpty) {
            ex->timer->start(nonResponseTimeout()); // the response follows separately
            return;
        }
        processResponse(ex, message, code, sender);
        return;
    }

    if ((code >> 5) == 0) {
        // A request or a ping: this client serves nothing, so it resets a confirmable one.
        if (type == QCoapMessage::Type::Confirmable)
            sendEmpty(QCoapMessage::Type::Reset, message.messageId(), sender, senderPort);
        return;
    }

    auto it = std::find_if(exchanges.begin(), exchanges.end(),
                           [&](const auto &ex) { return !ex->done && ex->resolved && ex->token == message.token(); });
    if (it == exchanges.end()) {
        // Nobody waits for it, such as a notification of a cancelled observation (RFC 7641 section 3.6).
        sendEmpty(QCoapMessage::Type::Reset, message.messageId(), sender, senderPort);
        return;
    }
    CoapExchange *ex = it->get();
    if (type == QCoapMessage::Type::Confirmable)
        sendEmpty(QCoapMessage::Type::Acknowledgment, message.messageId(), sender, senderPort);
    if (ex->seenIds.contains(message.messageId()))
        return; // a duplicate
    ex->seenIds.append(message.messageId());
    if (ex->seenIds.size() > 32)
        ex->seenIds.removeFirst();
    if (ex->awaitingAck) {
        ex->awaitingAck = false;
        ex->timer->stop();
    }
    processResponse(ex, message, code, sender);
}

void QCoapClientPrivate::processResponse(CoapExchange *ex, QCoapMessage message, quint8 code,
                                         const QHostAddress &sender) {
    if (ex->multicast) {
        completeResponse(ex, message, code, sender);
        return;
    }
    const bool success = (code >> 5) == 2;

    // Block1: the server asks for the next block of the request.
    if (ex->block1Szx >= 0 && message.hasOption(QCoapOption::Block1) && code == static_cast<quint8>(QtCoap::Continue)) {
        const Block block = parseBlock(message.option(QCoapOption::Block1));
        const int size = 16 << ex->block1Szx;
        const qsizetype sent = static_cast<qsizetype>(block.number + 1) * size;
        if (block.szx < ex->block1Szx)
            ex->block1Szx = block.szx; // the server wants smaller blocks
        const int newSize = 16 << ex->block1Szx;
        if (sent < ex->payload.size()) {
            ex->block1Number = static_cast<quint32>(sent / newSize);
            sendBlock1(ex);
            return;
        }
    }

    // Block2: the response comes in blocks; ask for the next one.
    if (success && message.hasOption(QCoapOption::Block2)) {
        const Block block = parseBlock(message.option(QCoapOption::Block2));
        const qsizetype offset = static_cast<qsizetype>(block.number) * block.size();
        if (block.number == 0) {
            ex->block2Data.clear();
            if (ex->observe && message.hasOption(QCoapOption::Observe)) {
                // The first block of a notification decides whether it is fresh.
                const quint32 observe = message.option(QCoapOption::Observe).uintValue();
                if (ex->haveObserve && !isFresher(ex->lastObserve, observe, ex->lastNotification.elapsed()))
                    return;
            }
        }
        if (offset != ex->block2Data.size()) {
            fail(ex, QtCoap::Error::RequestEntityIncomplete);
            return;
        }
        ex->block2Data.append(message.payload());
        if (block.more) {
            if (!ex->block2Running && message.hasOption(QCoapOption::Observe)) {
                // Remember the notification's own number for the freshness check of the next one.
                ex->haveObserve = true;
                ex->lastObserve = message.option(QCoapOption::Observe).uintValue();
                ex->lastNotification.start();
            }
            ex->block2Running = true;
            int szx = block.szx;
            if (blockSize > 0)
                szx = std::min(szx, szxForSize(blockSize));
            sendBlock2Request(ex, static_cast<quint32>((offset + message.payload().size()) / (16 << szx)), szx);
            return;
        }
        const bool wasRunning = ex->block2Running;
        ex->block2Running = false;
        message.setPayload(ex->block2Data);
        ex->block2Data.clear();
        if (wasRunning && ex->observe) {
            // The last block of a notification carries no Observe option; it ends that notification.
            message.addOption(QCoapOption(QCoapOption::Observe, ex->lastObserve));
            QCoapReply *reply = ex->reply;
            reply->m_message = message;
            reply->m_responseCode = static_cast<QtCoap::ResponseCode>(code);
            reply->m_buffer = message.payload();
            reply->m_bufferPos = 0;
            Q_EMIT reply->notified(reply, message);
            if (!ex->done && reply)
                Q_EMIT reply->readyRead();
            return;
        }
    }
    completeResponse(ex, message, code, sender);
}

void QCoapClientPrivate::completeResponse(CoapExchange *ex, const QCoapMessage &message, quint8 code,
                                          const QHostAddress &sender) {
    QPointer<QCoapReply> reply = ex->reply;
    if (!reply)
        return;
    const auto responseCode = static_cast<QtCoap::ResponseCode>(code);

    if (ex->multicast) {
        reply->m_message = message;
        reply->m_responseCode = responseCode;
        reply->m_buffer = message.payload();
        reply->m_bufferPos = 0;
        Q_EMIT q->responseToMulticastReceived(reply, message, sender);
        if (reply && ex->discovery && !QtCoap::isError(responseCode)) {
            auto *discovery = static_cast<QCoapResourceDiscoveryReply *>(reply.data());
            const QList<QCoapResource> found = parseLinkFormat(message.payload(), sender);
            discovery->m_resources.append(found);
            Q_EMIT discovery->discovered(discovery, found);
        }
        return;
    }

    const bool notification =
        ex->observe && !ex->cancelling && message.hasOption(QCoapOption::Observe) && !QtCoap::isError(responseCode);
    quint32 observe = 0;
    if (notification) {
        observe = message.option(QCoapOption::Observe).uintValue();
        if (ex->haveObserve && !isFresher(ex->lastObserve, observe, ex->lastNotification.elapsed()))
            return; // older than one already delivered
    }

    reply->m_message = message;
    reply->m_responseCode = responseCode;
    reply->m_buffer = message.payload();
    reply->m_bufferPos = 0;

    if (QtCoap::isError(responseCode)) {
        fail(ex, QtCoap::errorForResponseCode(responseCode));
        return;
    }
    if (ex->cancelling) {
        finish(ex);
        return;
    }
    if (notification) {
        ex->haveObserve = true;
        ex->lastObserve = observe;
        ex->lastNotification.start();
        ex->timer->stop();
        Q_EMIT reply->notified(reply, message);
        if (reply)
            Q_EMIT reply->readyRead();
        return;
    }
    if (ex->discovery) {
        auto *discovery = static_cast<QCoapResourceDiscoveryReply *>(reply.data());
        const QList<QCoapResource> found = parseLinkFormat(message.payload(), ex->address);
        discovery->m_resources = found;
        Q_EMIT discovery->discovered(discovery, found);
        if (!reply)
            return;
    }
    Q_EMIT reply->readyRead();
    if (reply && !ex->done)
        finish(ex);
}

void QCoapClientPrivate::fail(CoapExchange *ex, QtCoap::Error error) {
    if (ex->done)
        return;
    QPointer<QCoapReply> reply = ex->reply;
    if (reply) {
        reply->m_error = error;
        Q_EMIT reply->error(reply, error);
    }
    Q_EMIT q->error(reply, error);
    finish(ex);
}

void QCoapClientPrivate::finish(CoapExchange *ex) {
    if (ex->done)
        return;
    QPointer<QCoapReply> reply = ex->reply;
    retire(ex);
    if (!reply)
        return;
    reply->m_running = false;
    reply->m_finished = true;
    Q_EMIT reply->finished(reply);
    if (reply)
        Q_EMIT q->finished(reply);
}

// Ends an exchange; its storage goes on the next pass of the event loop, since a timer of it may be emitting.
void QCoapClientPrivate::retire(CoapExchange *ex) {
    ex->done = true;
    if (ex->timer)
        ex->timer->stop();
    if (sweepQueued)
        return;
    sweepQueued = true;
    QTimer::singleShot(0, q, [this] {
        sweepQueued = false;
        exchanges.erase(std::remove_if(exchanges.begin(), exchanges.end(), [](const auto &e) { return e->done; }),
                        exchanges.end());
    });
}

CoapExchange *QCoapClientPrivate::exchangeFor(const QCoapReply *reply) const {
    for (const auto &ex : exchanges) {
        if (!ex->done && ex->reply == reply)
            return ex.get();
    }
    return nullptr;
}

void QCoapClientPrivate::abort(QCoapReply *reply) {
    CoapExchange *ex = exchangeFor(reply);
    if (!ex)
        return;
    const QCoapToken token = ex->token;
    retire(ex);
    QPointer<QCoapReply> guard(reply);
    reply->m_running = false;
    reply->m_aborted = true;
    reply->m_finished = true;
    Q_EMIT reply->aborted(token);
    if (guard)
        Q_EMIT reply->finished(reply);
    if (guard)
        Q_EMIT q->finished(reply);
}

void QCoapClientPrivate::replyDestroyed(QCoapReply *reply) {
    CoapExchange *ex = exchangeFor(reply);
    if (!ex)
        return;
    const QCoapToken token = ex->token;
    ex->reply = nullptr;
    retire(ex);
    reply->m_running = false;
    reply->m_aborted = true;
    reply->m_finished = true;
    Q_EMIT reply->aborted(token);
    Q_EMIT reply->finished(reply);
}

// --- QCoapClient ------------------------------------------------------------------------------------------------

/*!
    \class QCoapClient
    \inmodule NtCoap
    \brief The QCoapClient class sends CoAP requests and receives their responses.

    Each request returns a QCoapReply, a child of the client, that finishes when the response arrives:

    \code
    auto *client = new QCoapClient(this);
    QCoapReply *reply = client->get(QUrl("coap://192.168.1.20/sensors/temperature"));
    connect(reply, &QCoapReply::finished, this, [](QCoapReply *reply) {
        if (reply->isSuccessful())
            qDebug() << "temperature" << reply->readAll();
        reply->deleteLater();
    });
    \endcode

    Confirmable requests are retransmitted with exponential back-off until the server acknowledges them, and
    separate responses are acknowledged in turn. Payloads larger than the block size go block by block in both
    directions (RFC 7959). observe() keeps a reply alive for the notifications of a resource (RFC 7641), and
    discover() reads \c{/.well-known/core} at one server, or asks every node of a multicast group.

    \differences
    DTLS is not implemented: only QtCoap::SecurityMode::NoSecurity works, and a client made with another mode
    returns null from its requests. A non-confirmable unicast request, and a confirmable one acknowledged without
    its response, wait for the response as long as a confirmable message would take to give up
    (MAX_TRANSMIT_WAIT, about 93 seconds with the default settings).
    \enddifferences

    \sa QCoapReply, QCoapRequest, {Using Nt CoAP}
*/

/*!
    Constructs a client with the security mode \a securityMode and the given \a parent.
*/
QCoapClient::QCoapClient(QtCoap::SecurityMode securityMode, QObject *parent)
    : QObject(parent), d(std::make_unique<QCoapClientPrivate>()) {
    d->q = this;
    d->securityMode = securityMode;
    d->nextMessageId = static_cast<quint16>(QtCoap::randomGenerator().bounded(65536));
}

/*!
    Destroys the client. Its replies, which are its children, are aborted and destroyed with it.
*/
QCoapClient::~QCoapClient() {
    // The replies are children; they reach back into d while they are destroyed, so they go first.
    const QList<QCoapReply *> replies = findChildren<QCoapReply *>();
    for (QCoapReply *reply : replies)
        delete reply;
}

/*!
    Sends a GET \a request. Returns its reply, or null if the client cannot send it, such as for a URL whose scheme
    is not \c coap.
*/
QCoapReply *QCoapClient::get(const QCoapRequest &request) {
    return d->start(QtCoap::Method::Get, request, QByteArray(), false);
}

/*!
    \overload

    Sends a GET request for \a url.
*/
QCoapReply *QCoapClient::get(const QUrl &url) { return get(QCoapRequest(url)); }

/*!
    Sends a PUT \a request with the payload \a data. Returns its reply, or null if the client cannot send it.
*/
QCoapReply *QCoapClient::put(const QCoapRequest &request, const QByteArray &data) {
    return d->start(QtCoap::Method::Put, request, data, false);
}

/*!
    \overload

    Sends a PUT \a request with the payload read from \a device.
*/
QCoapReply *QCoapClient::put(const QCoapRequest &request, QIODevice *device) {
    return put(request, device ? device->readAll() : QByteArray());
}

/*!
    \overload

    Sends a PUT request for \a url with the payload \a data.
*/
QCoapReply *QCoapClient::put(const QUrl &url, const QByteArray &data) { return put(QCoapRequest(url), data); }

/*!
    Sends a POST \a request with the payload \a data. Returns its reply, or null if the client cannot send it.
*/
QCoapReply *QCoapClient::post(const QCoapRequest &request, const QByteArray &data) {
    return d->start(QtCoap::Method::Post, request, data, false);
}

/*!
    \overload

    Sends a POST \a request with the payload read from \a device.
*/
QCoapReply *QCoapClient::post(const QCoapRequest &request, QIODevice *device) {
    return post(request, device ? device->readAll() : QByteArray());
}

/*!
    \overload

    Sends a POST request for \a url with the payload \a data.
*/
QCoapReply *QCoapClient::post(const QUrl &url, const QByteArray &data) { return post(QCoapRequest(url), data); }

/*!
    Sends a DELETE \a request. Returns its reply, or null if the client cannot send it.
*/
QCoapReply *QCoapClient::deleteResource(const QCoapRequest &request) {
    return d->start(QtCoap::Method::Delete, request, QByteArray(), false);
}

/*!
    \overload

    Sends a DELETE request for \a url.
*/
QCoapReply *QCoapClient::deleteResource(const QUrl &url) { return deleteResource(QCoapRequest(url)); }

/*!
    Observes the resource of \a request: sends it as a GET with an Observe option of value 0. The reply emits
    QCoapReply::notified() for the first response and each notification after it, and finishes when the
    observation ends: when cancelObserve() is called, or when the server answers without an Observe option or with
    an error.

    \code
    QCoapReply *reply = client->observe(QUrl("coap://192.168.1.20/sensors/temperature"));
    connect(reply, &QCoapReply::notified, this, [](QCoapReply *, const QCoapMessage &message) {
        qDebug() << "now" << message.payload();
    });
    \endcode

    \sa cancelObserve()
*/
QCoapReply *QCoapClient::observe(const QCoapRequest &request) {
    QCoapRequest observeRequest = request;
    observeRequest.enableObservation();
    return get(observeRequest);
}

/*!
    \overload

    Observes the resource at \a url.
*/
QCoapReply *QCoapClient::observe(const QUrl &url) { return observe(QCoapRequest(url)); }

/*!
    Cancels the observation of \a notifiedReply: sends a GET with an Observe option of value 1 and the token of the
    observation (RFC 7641 section 3.6). The reply finishes when the server answers.
*/
void QCoapClient::cancelObserve(QCoapReply *notifiedReply) {
    CoapExchange *ex = d->exchangeFor(notifiedReply);
    if (!ex || !ex->observe || ex->cancelling || !ex->resolved)
        return;
    ex->cancelling = true;
    ex->block2Running = false;
    ex->block2Data.clear();
    QCoapMessage message = d->baseMessage(ex);
    message.removeOption(QCoapOption::Observe);
    message.addOption(QCoapOption(QCoapOption::Observe, quint32(1)));
    d->send(ex, message, CodeGet);
}

/*!
    \overload

    Cancels every observation of the resource at \a url.
*/
void QCoapClient::cancelObserve(const QUrl &url) {
    const QUrl target = adjustedUrl(url, false);
    QList<QCoapReply *> replies;
    for (const auto &ex : d->exchanges) {
        if (!ex->done && ex->observe && ex->reply && ex->request.url() == target)
            replies.append(ex->reply);
    }
    for (QCoapReply *reply : replies)
        cancelObserve(reply);
}

/*!
    Closes the socket of the client. The next request opens a new one, from a new port, so a server no longer
    reaches the exchanges that are still running.
*/
void QCoapClient::disconnect() {
    if (!d->socket)
        return;
    d->socket->close();
    d->socket->deleteLater();
    d->socket = nullptr;
}

/*!
    Discovers the resources of every node in the multicast \a group that listens on \a port: sends a
    non-confirmable GET for \a discoveryPath to the group. Each answer emits
    QCoapResourceDiscoveryReply::discovered() and responseToMulticastReceived(); the reply finishes after the
    maximum server response delay.

    \sa setMaximumServerResponseDelay()
*/
QCoapResourceDiscoveryReply *QCoapClient::discover(QtCoap::MulticastGroup group, int port,
                                                   const QString &discoveryPath) {
    QString host;
    switch (group) {
    case QtCoap::MulticastGroup::AllCoapNodesIPv4:
        host = QStringLiteral("224.0.1.187");
        break;
    case QtCoap::MulticastGroup::AllCoapNodesIPv6LinkLocal:
        host = QStringLiteral("ff02::fd");
        break;
    case QtCoap::MulticastGroup::AllCoapNodesIPv6SiteLocal:
        host = QStringLiteral("ff05::fd");
        break;
    }
    QUrl url;
    url.setScheme(QStringLiteral("coap"));
    url.setHost(host);
    url.setPort(port);
    return discover(url, discoveryPath);
}

/*!
    \overload

    Discovers the resources of the server at \a baseUrl: sends a GET for \a discoveryPath, which may carry a query
    such as \c{?rt=temperature}, and reads the CoRE Link Format of the response.
*/
QCoapResourceDiscoveryReply *QCoapClient::discover(const QUrl &baseUrl, const QString &discoveryPath) {
    QUrl url = baseUrl;
    const qsizetype question = discoveryPath.indexOf(QLatin1Char('?'));
    url.setPath(question < 0 ? discoveryPath : discoveryPath.left(question));
    if (question >= 0)
        url.setQuery(discoveryPath.mid(question + 1));
    QCoapRequest request(url);
    return static_cast<QCoapResourceDiscoveryReply *>(d->start(QtCoap::Method::Get, request, QByteArray(), true));
}

/*!
    Sets the DTLS settings of the client to \a configuration.
*/
void QCoapClient::setSecurityConfiguration(const QCoapSecurityConfiguration &configuration) {
    d->security = configuration;
}

/*!
    Sets the block size to \a blockSize bytes, a power of two from 16 to 1024. Request payloads larger than it go
    in Block1 blocks of this size, and GET requests ask for responses in Block2 blocks no larger. 0, the default,
    sends payloads up to 1024 bytes whole and takes the block size the server chooses.
*/
void QCoapClient::setBlockSize(quint16 blockSize) {
    if (blockSize != 0 && (blockSize < 16 || blockSize > 1024 || (blockSize & (blockSize - 1)) != 0)) {
        qWarning("QCoapClient::setBlockSize: the block size must be a power of two from 16 to 1024");
        return;
    }
    d->blockSize = blockSize;
}

/*!
    Sets the socket option \a option to \a value, on the socket now and on any that the client opens later.
*/
void QCoapClient::setSocketOption(QAbstractSocket::SocketOption option, const QVariant &value) {
    d->socketOptions.insert(option, value);
    if (d->socket)
        d->socket->setSocketOption(option, value);
}

/*!
    Sets how long, in milliseconds, a multicast request collects answers to \a responseDelay. The default is
    250000, 250 seconds.
*/
void QCoapClient::setMaximumServerResponseDelay(uint responseDelay) { d->maximumServerResponseDelay = responseDelay; }

/*!
    Sets the ACK_TIMEOUT of RFC 7252, the shortest wait in milliseconds before a confirmable message is sent again,
    to \a ackTimeout. The default is 2000.
*/
void QCoapClient::setAckTimeout(uint ackTimeout) { d->ackTimeout = std::max(1u, ackTimeout); }

/*!
    Sets the ACK_RANDOM_FACTOR of RFC 7252 to \a ackRandomFactor: the first wait is drawn between the ACK timeout
    and that times the factor. The default is 1.5; values below 1 count as 1.
*/
void QCoapClient::setAckRandomFactor(double ackRandomFactor) { d->ackRandomFactor = std::max(1.0, ackRandomFactor); }

/*!
    Sets the MAX_RETRANSMIT of RFC 7252, how often a confirmable message is sent again before the request times
    out, to \a maximumRetransmitCount. The default is 4; at most 25 is kept.
*/
void QCoapClient::setMaximumRetransmitCount(uint maximumRetransmitCount) {
    d->maximumRetransmitCount = std::min(25u, maximumRetransmitCount);
}

/*!
    Sets the length of the tokens that the client makes to \a tokenSize bytes, from 1 to 8. The default is 4.
*/
void QCoapClient::setMinimumTokenSize(int tokenSize) { d->minimumTokenSize = std::clamp(tokenSize, 1, 8); }

// --- QCoapReply --------------------------------------------------------------------------------------------------

/*!
    \class QCoapReply
    \inmodule NtCoap
    \brief The QCoapReply class holds the response to a CoAP request.

    QCoapClient makes a reply for each request. It finishes once, with a response, an error or an abort; read the
    payload of the response with readAll() or from message(). A reply of an observation stays running and emits
    notified() for each notification, until the observation ends.

    Deleting a running reply aborts its exchange: it emits aborted() and finished() before it goes.

    \differences
    None.
    \enddifferences

    \sa QCoapClient
*/

/*!
    Constructs a reply to \a request with the given \a parent, open for reading. QCoapClient makes the replies.
*/
QCoapReply::QCoapReply(const QCoapRequest &request, QObject *parent) : QIODevice(parent), m_request(request) {
    QIODevice::open(QIODevice::ReadOnly);
}

/*!
    Destroys the reply. A running exchange is aborted first.
*/
QCoapReply::~QCoapReply() {
    if (m_client && m_running)
        m_client->replyDestroyed(this);
}

/*!
    Returns the code of the response, or QtCoap::EmptyMessage if none has come.
*/
QtCoap::ResponseCode QCoapReply::responseCode() const { return m_responseCode; }

/*!
    Returns the response: for an observation the latest notification, for a block-wise response the whole payload.
*/
QCoapMessage QCoapReply::message() const { return m_message; }

/*!
    Returns the request, as the client sent it.
*/
QCoapRequest QCoapReply::request() const { return m_request; }

/*!
    Returns the URL of the request.
*/
QUrl QCoapReply::url() const { return m_request.url(); }

/*!
    Returns the method of the request.
*/
QtCoap::Method QCoapReply::method() const { return m_request.method(); }

/*!
    Returns the error of the exchange, or QtCoap::Error::Ok.
*/
QtCoap::Error QCoapReply::errorReceived() const { return m_error; }

/*!
    Returns \c true while the exchange runs.
*/
bool QCoapReply::isRunning() const { return m_running; }

/*!
    Returns \c true once the exchange has ended, however it ended.
*/
bool QCoapReply::isFinished() const { return m_finished; }

/*!
    Returns \c true if the exchange was aborted.
*/
bool QCoapReply::isAborted() const { return m_aborted; }

/*!
    Returns \c true if the exchange finished with a response that is no error.
*/
bool QCoapReply::isSuccessful() const {
    return m_finished && !m_aborted && m_error == QtCoap::Error::Ok && m_responseCode != QtCoap::EmptyMessage &&
           !QtCoap::isError(m_responseCode);
}

/*!
    Aborts the exchange if it is running: emits aborted() and finished(). Later responses to it are rejected with
    reset messages.
*/
void QCoapReply::abortRequest() {
    if (m_client && m_running)
        m_client->abort(this);
}

/*!
    \reimp
*/
bool QCoapReply::isSequential() const { return true; }

/*!
    \reimp
*/
qint64 QCoapReply::bytesAvailable() const { return QIODevice::bytesAvailable() + (m_buffer.size() - m_bufferPos); }

/*!
    \reimp
*/
qint64 QCoapReply::readData(char *data, qint64 maxSize) {
    const qint64 n = qMin(maxSize, m_buffer.size() - m_bufferPos);
    if (n > 0) {
        std::memcpy(data, m_buffer.constData() + m_bufferPos, static_cast<std::size_t>(n));
        m_bufferPos += n;
        return n;
    }
    return m_finished ? -1 : 0;
}

/*!
    \reimp
*/
qint64 QCoapReply::writeData(const char *data, qint64 maxSize) {
    Q_UNUSED(data)
    Q_UNUSED(maxSize)
    return -1;
}

// --- QCoapResourceDiscoveryReply ---------------------------------------------------------------------------------

/*!
    \class QCoapResourceDiscoveryReply
    \inmodule NtCoap
    \brief The QCoapResourceDiscoveryReply class holds the resources that a discovery found.

    QCoapClient::discover() returns it. discovered() reports the resources of each answer; resources() lists all
    of them so far.

    \differences
    None.
    \enddifferences

    \sa QCoapClient::discover(), QCoapResource
*/

QCoapResourceDiscoveryReply::QCoapResourceDiscoveryReply(const QCoapRequest &request, QObject *parent)
    : QCoapReply(request, parent) {}

/*!
    Returns the resources found so far.
*/
QList<QCoapResource> QCoapResourceDiscoveryReply::resources() const { return m_resources; }

#include "moc_qcoapclient.cpp"                 // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qcoapreply.cpp"                  // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qcoapresourcediscoveryreply.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
