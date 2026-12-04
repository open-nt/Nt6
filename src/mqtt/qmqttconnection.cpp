// MIT License - see LICENSE
#include "qmqttconnection_p.h"

#include <QtCore/qrandom.h>
#include <QtNetwork/qtcpsocket.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslsocket.h>
#endif

namespace {

constexpr quint32 kMaxLength = 268435455; // the largest remaining length (and variable byte integer) four bytes encode

// The identifiers of the MQTT 5 properties (section 2.2.2.2 of the standard).
enum PropertyId : quint8 {
    PayloadFormatIndicator = 0x01,
    MessageExpiryInterval = 0x02,
    ContentType = 0x03,
    ResponseTopic = 0x08,
    CorrelationData = 0x09,
    SubscriptionIdentifier = 0x0B,
    SessionExpiryInterval = 0x11,
    AssignedClientIdentifier = 0x12,
    ServerKeepAlive = 0x13,
    AuthenticationMethod = 0x15,
    AuthenticationData = 0x16,
    RequestProblemInformation = 0x17,
    WillDelayInterval = 0x18,
    RequestResponseInformation = 0x19,
    ResponseInformation = 0x1A,
    ServerReference = 0x1C,
    ReasonString = 0x1F,
    ReceiveMaximum = 0x21,
    TopicAliasMaximum = 0x22,
    TopicAlias = 0x23,
    MaximumQoS = 0x24,
    RetainAvailable = 0x25,
    UserProperty = 0x26,
    MaximumPacketSize = 0x27,
    WildcardSubscriptionAvailable = 0x28,
    SubscriptionIdentifierAvailable = 0x29,
    SharedSubscriptionAvailable = 0x2A
};

quint16 readU16(const QByteArray &data, qsizetype at) {
    return static_cast<quint16>((static_cast<quint8>(data[at]) << 8) | static_cast<quint8>(data[at + 1]));
}

void appendU16(QByteArray &out, quint16 value) {
    out.append(static_cast<char>(value >> 8));
    out.append(static_cast<char>(value & 0xff));
}

void appendU32(QByteArray &out, quint32 value) {
    appendU16(out, static_cast<quint16>(value >> 16));
    appendU16(out, static_cast<quint16>(value & 0xffff));
}

qsizetype varIntSize(quint32 value) {
    qsizetype n = 1;
    while (value >= 128) {
        value /= 128;
        ++n;
    }
    return n;
}

QString randomClientId() {
    static const char kAlphabet[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    QString id = QStringLiteral("nt");
    for (int i = 0; i < 12; ++i)
        id.append(QChar(kAlphabet[QRandomGenerator::global()->bounded(36)]));
    return id;
}

// The checked readers of the fields of a packet: each reads at at, below end, and moves at past what it read.
bool readByte(const QByteArray &d, qsizetype &at, qsizetype end, quint8 &value) {
    if (at >= end)
        return false;
    value = static_cast<quint8>(d[at++]);
    return true;
}

bool readU16(const QByteArray &d, qsizetype &at, qsizetype end, quint16 &value) {
    if (end - at < 2)
        return false;
    value = readU16(d, at);
    at += 2;
    return true;
}

bool readU32(const QByteArray &d, qsizetype &at, qsizetype end, quint32 &value) {
    quint16 high = 0;
    quint16 low = 0;
    if (!readU16(d, at, end, high) || !readU16(d, at, end, low))
        return false;
    value = (quint32(high) << 16) | low;
    return true;
}

bool readVarInt(const QByteArray &d, qsizetype &at, qsizetype end, quint32 &value) {
    value = 0;
    quint32 multiplier = 1;
    for (int i = 0; i < 4; ++i) {
        quint8 byte = 0;
        if (!readByte(d, at, end, byte))
            return false;
        value += (byte & 0x7fU) * multiplier;
        if ((byte & 0x80) == 0)
            return true;
        multiplier *= 128;
    }
    return false;
}

bool readBinary(const QByteArray &d, qsizetype &at, qsizetype end, QByteArray &value) {
    quint16 length = 0;
    if (!readU16(d, at, end, length) || end - at < length)
        return false;
    value = d.mid(at, length);
    at += length;
    return true;
}

bool readString(const QByteArray &d, qsizetype &at, qsizetype end, QString &value) {
    QByteArray utf8;
    if (!readBinary(d, at, end, utf8))
        return false;
    value = QString::fromUtf8(utf8);
    return true;
}

// The properties of one MQTT 5 packet as they were read; each packet takes the ones that it may carry.
struct Properties {
    quint64 present = 0;
    bool has(quint8 id) const { return ((present >> id) & 1U) != 0; }

    QString contentType;
    QString responseTopic;
    QString assignedClientId;
    QString authenticationMethod;
    QString responseInformation;
    QString serverReference;
    QString reasonString;
    QByteArray correlationData;
    QByteArray authenticationData;
    QList<quint32> subscriptionIdentifiers;
    QMqttUserProperties userProperties;
    quint32 messageExpiryInterval = 0;
    quint32 sessionExpiryInterval = 0;
    quint32 maximumPacketSize = 0;
    quint16 serverKeepAlive = 0;
    quint16 receiveMaximum = 0;
    quint16 topicAliasMaximum = 0;
    quint16 topicAlias = 0;
    quint8 payloadFormatIndicator = 0;
    quint8 maximumQoS = 0;
    quint8 retainAvailable = 0;
    quint8 wildcardAvailable = 0;
    quint8 subscriptionIdentifierAvailable = 0;
    quint8 sharedAvailable = 0;
};

// Reads the property length at at and the properties after it. Fails on a malformed or unknown property, a value out
// of range, and a property other than a user property or a subscription identifier that comes twice.
bool readProperties(const QByteArray &d, qsizetype &at, Properties &p) {
    quint32 length = 0;
    if (!readVarInt(d, at, d.size(), length) || d.size() - at < static_cast<qsizetype>(length))
        return false;
    const qsizetype end = at + static_cast<qsizetype>(length);
    while (at < end) {
        quint32 id = 0;
        if (!readVarInt(d, at, end, id) || id > 63)
            return false;
        const auto key = static_cast<quint8>(id);
        if (key != UserProperty && key != SubscriptionIdentifier && p.has(key))
            return false;
        p.present |= quint64(1) << key;
        quint8 flag = 0;
        bool ok = false;
        switch (key) {
        case PayloadFormatIndicator:
            ok = readByte(d, at, end, p.payloadFormatIndicator) && p.payloadFormatIndicator <= 1;
            break;
        case MessageExpiryInterval:
            ok = readU32(d, at, end, p.messageExpiryInterval);
            break;
        case ContentType:
            ok = readString(d, at, end, p.contentType);
            break;
        case ResponseTopic:
            ok = readString(d, at, end, p.responseTopic);
            break;
        case CorrelationData:
            ok = readBinary(d, at, end, p.correlationData);
            break;
        case SubscriptionIdentifier: {
            quint32 value = 0;
            ok = readVarInt(d, at, end, value) && value != 0;
            p.subscriptionIdentifiers.append(value);
            break;
        }
        case SessionExpiryInterval:
            ok = readU32(d, at, end, p.sessionExpiryInterval);
            break;
        case AssignedClientIdentifier:
            ok = readString(d, at, end, p.assignedClientId);
            break;
        case ServerKeepAlive:
            ok = readU16(d, at, end, p.serverKeepAlive);
            break;
        case AuthenticationMethod:
            ok = readString(d, at, end, p.authenticationMethod);
            break;
        case AuthenticationData:
            ok = readBinary(d, at, end, p.authenticationData);
            break;
        case RequestProblemInformation:
        case RequestResponseInformation:
            ok = readByte(d, at, end, flag); // only a client sends these; read and ignored
            break;
        case WillDelayInterval: {
            quint32 ignored = 0;
            ok = readU32(d, at, end, ignored);
            break;
        }
        case ResponseInformation:
            ok = readString(d, at, end, p.responseInformation);
            break;
        case ServerReference:
            ok = readString(d, at, end, p.serverReference);
            break;
        case ReasonString:
            ok = readString(d, at, end, p.reasonString);
            break;
        case ReceiveMaximum:
            ok = readU16(d, at, end, p.receiveMaximum) && p.receiveMaximum != 0;
            break;
        case TopicAliasMaximum:
            ok = readU16(d, at, end, p.topicAliasMaximum);
            break;
        case TopicAlias:
            ok = readU16(d, at, end, p.topicAlias);
            break;
        case MaximumQoS:
            ok = readByte(d, at, end, p.maximumQoS) && p.maximumQoS <= 1;
            break;
        case RetainAvailable:
            ok = readByte(d, at, end, p.retainAvailable) && p.retainAvailable <= 1;
            break;
        case UserProperty: {
            QString name;
            QString value;
            ok = readString(d, at, end, name) && readString(d, at, end, value);
            p.userProperties.append(QMqttStringPair(name, value));
            break;
        }
        case MaximumPacketSize:
            ok = readU32(d, at, end, p.maximumPacketSize) && p.maximumPacketSize != 0;
            break;
        case WildcardSubscriptionAvailable:
            ok = readByte(d, at, end, p.wildcardAvailable) && p.wildcardAvailable <= 1;
            break;
        case SubscriptionIdentifierAvailable:
            ok = readByte(d, at, end, p.subscriptionIdentifierAvailable) && p.subscriptionIdentifierAvailable <= 1;
            break;
        case SharedSubscriptionAvailable:
            ok = readByte(d, at, end, p.sharedAvailable) && p.sharedAvailable <= 1;
            break;
        default:
            return false;
        }
        if (!ok)
            return false;
    }
    return true;
}

// Builds the properties of an MQTT 5 packet, then appends their length and themselves to the packet.
class PropertyWriter {
public:
    void byte(quint8 id, quint8 value) {
        m_data.append(static_cast<char>(id));
        m_data.append(static_cast<char>(value));
    }
    void u16(quint8 id, quint16 value) {
        m_data.append(static_cast<char>(id));
        appendU16(m_data, value);
    }
    void u32(quint8 id, quint32 value) {
        m_data.append(static_cast<char>(id));
        appendU32(m_data, value);
    }
    void varInt(quint8 id, quint32 value) {
        m_data.append(static_cast<char>(id));
        QMqttConnection::appendLength(m_data, value);
    }
    void binary(quint8 id, const QByteArray &value) {
        m_data.append(static_cast<char>(id));
        m_ok = QMqttConnection::appendString(m_data, value) && m_ok;
    }
    void string(quint8 id, const QString &value) { binary(id, value.toUtf8()); }
    void user(const QMqttUserProperties &properties) {
        for (const QMqttStringPair &pair : properties) {
            string(UserProperty, pair.name());
            m_ok = QMqttConnection::appendString(m_data, pair.value().toUtf8()) && m_ok;
        }
    }
    bool appendTo(QByteArray &out) const {
        QMqttConnection::appendLength(out, static_cast<quint32>(m_data.size()));
        out.append(m_data);
        return m_ok;
    }

private:
    QByteArray m_data;
    bool m_ok = true;
};

// The error of a CONNACK of MQTT 5 that refuses the connection with code.
QMqttClient::ClientError connectError(quint8 code) {
    switch (code) {
    case 0x84:
        return QMqttClient::InvalidProtocolVersion;
    case 0x85:
        return QMqttClient::IdRejected;
    case 0x86:
        return QMqttClient::BadUsernameOrPassword;
    case 0x87:
        return QMqttClient::NotAuthorized;
    case 0x88:
    case 0x89:
        return QMqttClient::ServerUnavailable;
    default:
        return QMqttClient::Mqtt5SpecificError;
    }
}

QMqttMessageStatusProperties statusFrom(quint8 code, const Properties &p) {
    QMqttMessageStatusProperties status;
    QMqttConnection::setStatus(status, code, p.reasonString, p.userProperties);
    return status;
}

} // namespace

QMqttConnection::QMqttConnection(QMqttClient *client) : q(client) {
    m_keepAliveTimer.setSingleShot(false);
    QObject::connect(&m_keepAliveTimer, &QTimer::timeout, q, [this] { onKeepAlive(); });
}

QMqttConnection::~QMqttConnection() {
    m_closing = true;
    detach();
    if (transport && state != QMqttClient::Disconnected && transport->isOpen())
        transport->close();
}

const QString &QMqttConnection::effectiveClientId() const {
    if (!clientIdSet) {
        clientId = randomClientId();
        clientIdSet = true;
    }
    return clientId;
}

void QMqttConnection::appendLength(QByteArray &out, quint32 length) {
    do {
        quint8 byte = length % 128;
        length /= 128;
        if (length > 0)
            byte |= 0x80;
        out.append(static_cast<char>(byte));
    } while (length > 0);
}

bool QMqttConnection::appendString(QByteArray &out, const QByteArray &utf8) {
    if (utf8.size() > 65535)
        return false;
    appendU16(out, static_cast<quint16>(utf8.size()));
    out.append(utf8);
    return true;
}

void QMqttConnection::setStatus(QMqttMessageStatusProperties &status, quint8 code, const QString &reason,
                                const QMqttUserProperties &user) {
    status.m_reasonCode = static_cast<QMqtt::ReasonCode>(code);
    status.m_reason = reason;
    status.m_userProperties = user;
}

void QMqttConnection::attach() {
    detach();
    m_connections.append(QObject::connect(transport, &QIODevice::readyRead, q, [this] { onReadyRead(); }));
    m_connections.append(QObject::connect(transport, &QIODevice::aboutToClose, q, [this] { onTransportClosed(); }));
    m_connections.append(
        QObject::connect(transport, &QIODevice::readChannelFinished, q, [this] { onTransportClosed(); }));
    if (auto *socket = qobject_cast<QAbstractSocket *>(transport)) {
        m_connections.append(
            QObject::connect(socket, &QAbstractSocket::disconnected, q, [this] { onTransportClosed(); }));
        m_connections.append(QObject::connect(socket, &QAbstractSocket::errorOccurred, q,
                                              [this](QAbstractSocket::SocketError) { onTransportClosed(); }));
    }
}

void QMqttConnection::detach() {
    for (const QMetaObject::Connection &c : std::as_const(m_connections))
        QObject::disconnect(c);
    m_connections.clear();
}

void QMqttConnection::connectToHost(QMqttClient::TransportType type) {
    if (state != QMqttClient::Disconnected)
        return;
    const QString &id = effectiveClientId();
    if (protocolVersion == QMqttClient::MQTT_3_1 && (id.isEmpty() || id.toUtf8().size() > 23)) {
        q->setError(QMqttClient::IdRejected); // MQTT 3.1 requires an identifier of 1 to 23 bytes
        return;
    }
    q->setError(QMqttClient::NoError);
    m_buffer.clear();
    m_pingOutstanding = false;
    serverProperties = QMqttServerConnectionProperties();
    m_incomingAliases.clear();
    m_outgoingAliases.clear();

    if (!transport || (ownedTransport && transportType != type)) {
#ifndef QT_NO_SSL
        if (type == QMqttClient::SecureSocket)
            ownedTransport = std::make_unique<QSslSocket>();
        else
#endif
            ownedTransport = std::make_unique<QTcpSocket>();
        transport = ownedTransport.get();
        transportType = type;
    }
    attach();
    q->setState(QMqttClient::Connecting);

    if (transportType == QMqttClient::IODevice) {
        if (!transport->isOpen()) {
            finish(QMqttClient::TransportInvalid);
            return;
        }
        sendConnect();
        return;
    }
    auto *socket = qobject_cast<QAbstractSocket *>(transport);
    if (!socket) {
        finish(QMqttClient::TransportInvalid);
        return;
    }
#ifndef QT_NO_SSL
    if (transportType == QMqttClient::SecureSocket) {
        auto *ssl = qobject_cast<QSslSocket *>(socket);
        if (!ssl) {
            finish(QMqttClient::TransportInvalid);
            return;
        }
        if (hasSslConfiguration && ownedTransport.get() == ssl)
            ssl->setSslConfiguration(sslConfiguration);
        m_connections.append(QObject::connect(ssl, &QSslSocket::encrypted, q, [this] { sendConnect(); }));
        if (ssl->state() == QAbstractSocket::ConnectedState && ssl->isEncrypted())
            sendConnect();
        else
            ssl->connectToHostEncrypted(hostname, port);
        return;
    }
#endif
    m_connections.append(QObject::connect(socket, &QAbstractSocket::connected, q, [this] { sendConnect(); }));
    if (socket->state() == QAbstractSocket::ConnectedState)
        sendConnect();
    else
        socket->connectToHost(hostname, port);
}

void QMqttConnection::sendConnect() {
    if (state != QMqttClient::Connecting)
        return;
    QByteArray body;
    const bool v31 = protocolVersion == QMqttClient::MQTT_3_1;
    appendString(body, v31 ? QByteArray("MQIsdp") : QByteArray("MQTT"));
    body.append(static_cast<char>(protocolVersion));
    quint8 flags = 0;
    if (cleanSession)
        flags |= 0x02;
    const bool will = !willTopic.isEmpty();
    if (will) {
        flags |= 0x04;
        flags |= static_cast<quint8>((willQoS & 0x03) << 3);
        if (willRetain)
            flags |= 0x20;
    }
    if (!username.isEmpty())
        flags |= 0x80;
    if (!password.isEmpty())
        flags |= 0x40;
    body.append(static_cast<char>(flags));
    appendU16(body, keepAlive);
    bool fits = true;
    if (isV5()) {
        const QMqttConnectionProperties &c = connectionProperties;
        PropertyWriter p;
        if (c.sessionExpiryInterval() != 0)
            p.u32(SessionExpiryInterval, c.sessionExpiryInterval());
        if (c.maximumReceive() != 65535)
            p.u16(ReceiveMaximum, c.maximumReceive());
        if (c.maximumPacketSize() != kMaxLength)
            p.u32(MaximumPacketSize, c.maximumPacketSize());
        if (c.maximumTopicAlias() != 0)
            p.u16(TopicAliasMaximum, c.maximumTopicAlias());
        if (c.requestResponseInformation())
            p.byte(RequestResponseInformation, 1);
        if (!c.requestProblemInformation())
            p.byte(RequestProblemInformation, 0);
        p.user(c.userProperties());
        if (!c.authenticationMethod().isEmpty()) {
            p.string(AuthenticationMethod, c.authenticationMethod());
            if (!c.authenticationData().isEmpty())
                p.binary(AuthenticationData, c.authenticationData());
        }
        fits = p.appendTo(body);
    }
    fits = appendString(body, effectiveClientId().toUtf8()) && fits;
    if (will) {
        if (isV5()) {
            const QMqttLastWillProperties &w = lastWillProperties;
            PropertyWriter p;
            if (w.willDelayInterval() != 0)
                p.u32(WillDelayInterval, w.willDelayInterval());
            if (w.payloadFormatIndicator() != QMqtt::PayloadFormatIndicator::Unspecified)
                p.byte(PayloadFormatIndicator, static_cast<quint8>(w.payloadFormatIndicator()));
            if (w.messageExpiryInterval() != 0)
                p.u32(MessageExpiryInterval, w.messageExpiryInterval());
            if (!w.contentType().isEmpty())
                p.string(ContentType, w.contentType());
            if (!w.responseTopic().isEmpty())
                p.string(ResponseTopic, w.responseTopic());
            if (!w.correlationData().isEmpty())
                p.binary(CorrelationData, w.correlationData());
            p.user(w.userProperties());
            fits = p.appendTo(body) && fits;
        }
        fits = fits && appendString(body, willTopic.toUtf8());
        fits = fits && appendString(body, willMessage);
    }
    if (!username.isEmpty())
        fits = fits && appendString(body, username.toUtf8());
    if (!password.isEmpty())
        fits = fits && appendString(body, password.toUtf8());
    if (!fits || static_cast<quint32>(body.size()) > kMaxLength) {
        finish(QMqttClient::ProtocolViolation);
        return;
    }
    send(Connect << 4, body);
}

void QMqttConnection::disconnectFromHost() {
    if (state == QMqttClient::Disconnected)
        return;
    if (state == QMqttClient::Connected && transport && transport->isOpen()) {
        send(Disconnect << 4, QByteArray()); // in MQTT 5 too: reason code 0 and no properties may be left out
        if (auto *socket = qobject_cast<QAbstractSocket *>(transport))
            socket->flush();
    }
    finish(QMqttClient::NoError);
}

void QMqttConnection::finish(QMqttClient::ClientError reason) {
    if (m_closing)
        return;
    m_closing = true;
    m_keepAliveTimer.stop();
    detach();
    if (transport && transport->isOpen()) {
        if (auto *socket = qobject_cast<QAbstractSocket *>(transport))
            socket->disconnectFromHost();
        else if (transportType != QMqttClient::IODevice)
            transport->close();
    }
    m_buffer.clear();
    m_pendingPublish.clear();
    m_releasedPublish.clear();
    m_incomingQos2.clear();
    m_pendingSubscribe.clear();
    m_pendingUnsubscribe.clear();
    m_incomingAliases.clear();
    m_outgoingAliases.clear();
    const auto subscriptions = m_subscriptions;
    m_subscriptions.clear();
    QPointer<QMqttClient> guard(q);
    if (reason != QMqttClient::NoError)
        q->setError(reason);
    for (const QPointer<QMqttSubscription> &sub : subscriptions) {
        if (sub)
            sub->setState(QMqttSubscription::Unsubscribed);
    }
    if (guard)
        q->setState(QMqttClient::Disconnected);
    if (guard)
        m_closing = false;
}

void QMqttConnection::onTransportClosed() {
    if (m_closing || state == QMqttClient::Disconnected)
        return;
    finish(QMqttClient::TransportInvalid);
}

void QMqttConnection::send(quint8 header, const QByteArray &body) {
    if (!transport)
        return;
    QByteArray packet;
    packet.reserve(body.size() + 5);
    packet.append(static_cast<char>(header));
    appendLength(packet, static_cast<quint32>(body.size()));
    packet.append(body);
    transport->write(packet);
}

void QMqttConnection::sendId(quint8 header, quint16 id, quint8 reason) {
    QByteArray body;
    appendU16(body, id);
    if (reason != 0)
        body.append(static_cast<char>(reason)); // MQTT 5: with no properties, their length may be left out
    send(header, body);
}

quint16 QMqttConnection::takeId() {
    for (;;) {
        const quint16 id = m_nextId;
        m_nextId = static_cast<quint16>(m_nextId == 65535 ? 1 : m_nextId + 1);
        if (!m_pendingPublish.contains(id) && !m_pendingSubscribe.contains(id) && !m_pendingUnsubscribe.contains(id))
            return id;
    }
}

void QMqttConnection::onReadyRead() {
    if (!transport)
        return;
    m_buffer.append(transport->readAll());
    QPointer<QMqttClient> guard(q);
    while (guard && state != QMqttClient::Disconnected && m_buffer.size() >= 2) {
        quint32 length = 0;
        quint32 multiplier = 1;
        qsizetype at = 1;
        bool complete = false;
        for (; at < m_buffer.size() && at <= 4; ++at) {
            const auto byte = static_cast<quint8>(m_buffer[at]);
            length += (byte & 0x7fU) * multiplier;
            multiplier *= 128;
            if ((byte & 0x80) == 0) {
                complete = true;
                ++at;
                break;
            }
        }
        if (!complete) {
            if (at > 4 || length > kMaxLength) {
                finish(QMqttClient::ProtocolViolation);
                return;
            }
            return; // the rest of the length has not arrived
        }
        // MQTT 5: the broker must not send a packet larger than the Maximum Packet Size that the client asked for.
        if (isV5() && static_cast<quint64>(at) + length > connectionProperties.maximumPacketSize()) {
            finish(QMqttClient::ProtocolViolation);
            return;
        }
        if (m_buffer.size() < at + static_cast<qsizetype>(length))
            return;
        const auto header = static_cast<quint8>(m_buffer[0]);
        const QByteArray body = m_buffer.mid(at, static_cast<qsizetype>(length));
        m_buffer.remove(0, at + static_cast<qsizetype>(length));
        if (!handle(header, body)) {
            if (guard)
                finish(QMqttClient::ProtocolViolation);
            return;
        }
    }
}

bool QMqttConnection::handle(quint8 header, const QByteArray &body) {
    const quint8 type = header >> 4;
    const quint8 flags = header & 0x0f;
    if (state == QMqttClient::Connecting && type != ConnAck && !(type == Auth && isV5()))
        return false;
    switch (type) {
    case ConnAck:
        return handleConnAck(body);
    case Publish:
        return handlePublish(flags, body);
    case PubAck:
    case PubRec:
    case PubComp:
        return handleAck(type, body);
    case PubRel: {
        if (body.size() < 2 || flags != 0x02 || (!isV5() && body.size() != 2))
            return false;
        const quint16 id = readU16(body, 0);
        const bool known = m_incomingQos2.remove(id);
        sendId(PubComp << 4, id, isV5() && !known ? quint8(QMqtt::ReasonCode::MessageIdNotFound) : quint8(0));
        return true;
    }
    case SubAck:
        return handleSubAck(body);
    case UnsubAck:
        return handleUnsubAck(body);
    case PingResp:
        if (!body.isEmpty())
            return false;
        m_pingOutstanding = false;
        q->pingResponseReceived();
        return true;
    case Disconnect:
        return handleDisconnect(body);
    case Auth:
        return handleAuth(body);
    default: // CONNECT, SUBSCRIBE, UNSUBSCRIBE and PINGREQ only go to a broker
        return false;
    }
}

bool QMqttConnection::handleConnAck(const QByteArray &body) {
    if (state != QMqttClient::Connecting || body.size() < 2 || (!isV5() && body.size() != 2))
        return false;
    const auto code = static_cast<quint8>(body[1]);
    const bool sessionPresent = (static_cast<quint8>(body[0]) & 0x01) != 0;
    quint16 keepAliveInterval = keepAlive;
    if (!isV5()) {
        if (code != 0) {
            finish(code <= 5 ? static_cast<QMqttClient::ClientError>(code) : QMqttClient::UnknownError);
            return true;
        }
    } else {
        if (code != 0 && code < 0x80) {
            // A broker of MQTT 3.1.1 answers a CONNECT of level 5 with its own CONNACK, return code 1.
            if (body.size() != 2)
                return false;
            finish(code <= 5 ? static_cast<QMqttClient::ClientError>(code) : QMqttClient::UnknownError);
            return true;
        }
        Properties p;
        qsizetype at = 2;
        if (body.size() > 2 && (!readProperties(body, at, p) || at != body.size()))
            return false;
        using S = QMqttServerConnectionProperties;
        S server;
        server.m_sessionExpiryInterval = connectionProperties.sessionExpiryInterval();
        const auto take = [&](quint8 id, S::ServerPropertyDetail detail) {
            if (!p.has(id))
                return false;
            server.m_details |= detail;
            return true;
        };
        if (take(SessionExpiryInterval, S::SessionExpiryInterval))
            server.m_sessionExpiryInterval = p.sessionExpiryInterval;
        if (take(ReceiveMaximum, S::MaximumReceive))
            server.m_maximumReceive = p.receiveMaximum;
        if (take(MaximumQoS, S::MaximumQoS))
            server.m_maximumQoS = p.maximumQoS;
        if (take(RetainAvailable, S::RetainAvailable))
            server.m_retainAvailable = p.retainAvailable != 0;
        if (take(MaximumPacketSize, S::MaximumPacketSize))
            server.m_maximumPacketSize = p.maximumPacketSize;
        take(AssignedClientIdentifier, S::AssignedClientId);
        if (take(TopicAliasMaximum, S::MaximumTopicAlias))
            server.m_maximumTopicAlias = p.topicAliasMaximum;
        if (take(ReasonString, S::ReasonString))
            server.m_reason = p.reasonString;
        if (take(UserProperty, S::UserProperty))
            server.m_userProperties = p.userProperties;
        if (take(WildcardSubscriptionAvailable, S::WildCardSupported))
            server.m_wildcardSupported = p.wildcardAvailable != 0;
        if (take(SubscriptionIdentifierAvailable, S::SubscriptionIdentifierSupport))
            server.m_subscriptionIdentifierSupported = p.subscriptionIdentifierAvailable != 0;
        if (take(SharedSubscriptionAvailable, S::SharedSubscriptionSupport))
            server.m_sharedSubscriptionSupported = p.sharedAvailable != 0;
        if (take(ServerKeepAlive, S::ServerKeepAlive)) {
            server.m_serverKeepAlive = p.serverKeepAlive;
            keepAliveInterval = p.serverKeepAlive; // the broker's value replaces the client's
        }
        if (take(ResponseInformation, S::ResponseInformation))
            server.m_responseInformation = p.responseInformation;
        if (take(ServerReference, S::ServerReference))
            server.m_serverReference = p.serverReference;
        if (take(AuthenticationMethod, S::AuthenticationMethod))
            server.m_authenticationMethod = p.authenticationMethod;
        if (take(AuthenticationData, S::AuthenticationData))
            server.m_authenticationData = p.authenticationData;
        server.m_reasonCode = static_cast<QMqtt::ReasonCode>(code);
        server.m_valid = code == 0;
        serverProperties = server;
        if (code != 0) {
            finish(connectError(code));
            return true;
        }
        if (p.has(AssignedClientIdentifier)) {
            QPointer<QMqttClient> guard(q);
            q->setClientId(p.assignedClientId);
            if (!guard || state != QMqttClient::Connecting)
                return true;
        }
    }
    if (keepAliveInterval > 0 && autoKeepAlive)
        m_keepAliveTimer.start(int(keepAliveInterval) * 1000);
    QPointer<QMqttClient> guard(q);
    q->setState(QMqttClient::Connected);
    if (guard && sessionPresent)
        q->brokerSessionRestored();
    if (guard && isV5() && !connectionProperties.authenticationMethod().isEmpty()) {
        QMqttAuthenticationProperties auth;
        auth.setAuthenticationMethod(serverProperties.authenticationMethod());
        auth.setAuthenticationData(serverProperties.authenticationData());
        auth.setReason(serverProperties.reason());
        auth.setUserProperties(serverProperties.userProperties());
        q->authenticationFinished(auth);
    }
    return true;
}

bool QMqttConnection::handlePublish(quint8 flags, const QByteArray &body) {
    const quint8 qos = (flags >> 1) & 0x03;
    if (qos == 3 || body.size() < 2)
        return false;
    const quint16 topicLength = readU16(body, 0);
    qsizetype at = 2 + topicLength;
    if (body.size() < at + (qos > 0 ? 2 : 0))
        return false;
    QString name = QString::fromUtf8(body.mid(2, topicLength));
    quint16 id = 0;
    if (qos > 0) {
        id = readU16(body, at);
        at += 2;
        if (id == 0)
            return false;
    }
    QMqttPublishProperties properties;
    if (isV5()) {
        Properties p;
        if (!readProperties(body, at, p))
            return false;
        if (p.has(TopicAlias)) {
            if (p.topicAlias == 0 || p.topicAlias > connectionProperties.maximumTopicAlias())
                return false;
            if (name.isEmpty()) {
                const auto it = m_incomingAliases.constFind(p.topicAlias);
                if (it == m_incomingAliases.cend())
                    return false;
                name = it.value();
            } else {
                m_incomingAliases.insert(p.topicAlias, name);
            }
            properties.setTopicAlias(p.topicAlias);
        } else if (name.isEmpty()) {
            return false;
        }
        if (p.has(PayloadFormatIndicator))
            properties.setPayloadFormatIndicator(static_cast<QMqtt::PayloadFormatIndicator>(p.payloadFormatIndicator));
        if (p.has(MessageExpiryInterval))
            properties.setMessageExpiryInterval(p.messageExpiryInterval);
        if (p.has(ResponseTopic))
            properties.setResponseTopic(p.responseTopic);
        if (p.has(CorrelationData))
            properties.setCorrelationData(p.correlationData);
        if (p.has(UserProperty))
            properties.setUserProperties(p.userProperties);
        if (p.has(SubscriptionIdentifier))
            properties.setSubscriptionIdentifiers(p.subscriptionIdentifiers);
        if (p.has(ContentType))
            properties.setContentType(p.contentType);
    }
    const QMqttTopicName topic(name);
    const QByteArray payload = body.mid(at);
    const bool duplicate = (flags & 0x08) != 0;
    const bool retain = (flags & 0x01) != 0;
    if (qos == 1) {
        sendId(PubAck << 4, id);
    } else if (qos == 2) {
        sendId(PubRec << 4, id);
        if (m_incomingQos2.contains(id))
            return true; // sent again before it was released; it was delivered the first time
        m_incomingQos2.insert(id);
    }
    deliver(topic, payload, id, qos, duplicate, retain, properties);
    return true;
}

bool QMqttConnection::handleAck(quint8 type, const QByteArray &body) {
    if (body.size() < 2 || (!isV5() && body.size() != 2))
        return false;
    const quint16 id = readU16(body, 0);
    quint8 code = 0;
    Properties p;
    if (body.size() > 2) {
        code = static_cast<quint8>(body[2]);
        qsizetype at = 3;
        if (body.size() > 3 && (!readProperties(body, at, p) || at != body.size()))
            return false;
    }
    const bool failed = code >= 0x80;
    QPointer<QMqttClient> guard(q);
    if (type == PubRec) {
        if (m_pendingPublish.value(id) != 2 || m_releasedPublish.contains(id)) {
            // Let the broker finish a message it holds; MQTT 5 says that the identifier is not known.
            if (!failed)
                sendId((PubRel << 4) | 0x02, id,
                       isV5() && m_pendingPublish.value(id) != 2 ? quint8(QMqtt::ReasonCode::MessageIdNotFound)
                                                                 : quint8(0));
            return true;
        }
        if (failed) {
            m_pendingPublish.remove(id); // MQTT 5: the exchange ends here, without PUBREL
        } else {
            m_releasedPublish.insert(id);
            sendId((PubRel << 4) | 0x02, id);
        }
        q->messageStatusChanged(id, QMqtt::MessageStatus::Received, statusFrom(code, p));
        return true;
    }
    const auto it = m_pendingPublish.constFind(id);
    const quint8 expected = type == PubAck ? 1 : 2;
    if (it == m_pendingPublish.cend() || it.value() != expected)
        return true; // a stale acknowledgement; ignore it
    if (type == PubComp && !m_releasedPublish.remove(id))
        return true;
    m_pendingPublish.remove(id);
    q->messageStatusChanged(id, type == PubAck ? QMqtt::MessageStatus::Acknowledged : QMqtt::MessageStatus::Completed,
                            statusFrom(code, p));
    if (guard && !failed)
        q->messageSent(id);
    return true;
}

bool QMqttConnection::handleSubAck(const QByteArray &body) {
    if (body.size() < 3)
        return false;
    const quint16 id = readU16(body, 0);
    qsizetype at = 2;
    Properties p;
    if (isV5() && !readProperties(body, at, p))
        return false;
    if (at >= body.size())
        return false;
    const auto code = static_cast<quint8>(body[at]);
    const QPointer<QMqttSubscription> sub = m_pendingSubscribe.take(id);
    if (!sub)
        return true;
    sub->m_reasonCode = static_cast<QMqtt::ReasonCode>(code);
    sub->m_reason = p.reasonString;
    sub->m_userProperties = p.userProperties;
    if (code == 0x80 || (isV5() && code > 0x80)) {
        m_subscriptions.remove(sub->m_topic);
        sub->setState(QMqttSubscription::Error);
    } else if (code <= 2) {
        sub->setQos(code);
        if (sub)
            sub->setState(QMqttSubscription::Subscribed);
    } else {
        return false;
    }
    return true;
}

bool QMqttConnection::handleUnsubAck(const QByteArray &body) {
    if (body.size() < 2 || (!isV5() && body.size() != 2))
        return false;
    const quint16 id = readU16(body, 0);
    quint8 code = 0;
    Properties p;
    if (isV5()) {
        qsizetype at = 2;
        if (!readProperties(body, at, p) || at >= body.size())
            return false;
        code = static_cast<quint8>(body[at]);
    }
    const QPointer<QMqttSubscription> sub = m_pendingUnsubscribe.take(id);
    if (sub) {
        if (m_subscriptions.value(sub->m_topic) == sub)
            m_subscriptions.remove(sub->m_topic);
        if (isV5()) {
            sub->m_reasonCode = static_cast<QMqtt::ReasonCode>(code);
            sub->m_reason = p.reasonString;
            sub->m_userProperties = p.userProperties;
        }
        sub->setState(code >= 0x80 ? QMqttSubscription::Error : QMqttSubscription::Unsubscribed);
    }
    return true;
}

bool QMqttConnection::handleDisconnect(const QByteArray &body) {
    if (!isV5())
        return false; // before MQTT 5, only a client sends DISCONNECT
    const quint8 code = body.isEmpty() ? 0 : static_cast<quint8>(body[0]);
    Properties p;
    qsizetype at = 1;
    if (body.size() > 1 && (!readProperties(body, at, p) || at != body.size()))
        return false;
    serverProperties.m_reasonCode = static_cast<QMqtt::ReasonCode>(code);
    serverProperties.m_reason = p.reasonString;
    if (p.has(ReasonString))
        serverProperties.m_details |= QMqttServerConnectionProperties::ReasonString;
    if (p.has(ServerReference)) {
        serverProperties.m_serverReference = p.serverReference;
        serverProperties.m_details |= QMqttServerConnectionProperties::ServerReference;
    }
    QMqttClient::ClientError reason = QMqttClient::NoError;
    if (code == 0x87)
        reason = QMqttClient::NotAuthorized;
    else if (code == 0x88 || code == 0x89 || code == 0x8B) // unavailable, busy, shutting down
        reason = QMqttClient::ServerUnavailable;
    else if (code != 0)
        reason = QMqttClient::Mqtt5SpecificError;
    finish(reason);
    return true;
}

bool QMqttConnection::handleAuth(const QByteArray &body) {
    if (!isV5())
        return false;
    const quint8 code = body.isEmpty() ? 0 : static_cast<quint8>(body[0]);
    Properties p;
    qsizetype at = 1;
    if (body.size() > 1 && (!readProperties(body, at, p) || at != body.size()))
        return false;
    QMqttAuthenticationProperties auth;
    auth.setAuthenticationMethod(p.authenticationMethod);
    auth.setAuthenticationData(p.authenticationData);
    auth.setReason(p.reasonString);
    auth.setUserProperties(p.userProperties);
    if (code == quint8(QMqtt::ReasonCode::ContinueAuthentication)) {
        q->authenticationRequested(auth);
        return true;
    }
    if (code == 0 && state == QMqttClient::Connected) { // a re-authentication succeeded
        q->authenticationFinished(auth);
        return true;
    }
    return false; // Success before CONNACK, or Re-authenticate, which only a client sends
}

void QMqttConnection::authenticate(const QMqttAuthenticationProperties &properties) {
    if (!isV5() || state == QMqttClient::Disconnected)
        return;
    const QString method = properties.authenticationMethod().isEmpty() ? connectionProperties.authenticationMethod()
                                                                       : properties.authenticationMethod();
    if (method.isEmpty())
        return; // AUTH must name the method of the CONNECT
    QByteArray body;
    body.append(static_cast<char>(state == QMqttClient::Connected ? QMqtt::ReasonCode::ReAuthenticate
                                                                  : QMqtt::ReasonCode::ContinueAuthentication));
    PropertyWriter p;
    p.string(AuthenticationMethod, method);
    if (!properties.authenticationData().isEmpty())
        p.binary(AuthenticationData, properties.authenticationData());
    if (!properties.reason().isEmpty())
        p.string(ReasonString, properties.reason());
    p.user(properties.userProperties());
    if (p.appendTo(body))
        send(Auth << 4, body);
}

void QMqttConnection::deliver(const QMqttTopicName &topic, const QByteArray &payload, quint16 id, quint8 qos,
                              bool duplicate, bool retain, const QMqttPublishProperties &properties) {
    QPointer<QMqttClient> guard(q);
    q->messageReceived(payload, topic);
    if (!guard)
        return;
    const QMqttMessage message(topic, payload, id, qos, duplicate, retain, properties);
    QList<QPointer<QMqttSubscription>> matching;
    for (const QPointer<QMqttSubscription> &sub : std::as_const(m_subscriptions)) {
        if (sub && sub->state() == QMqttSubscription::Subscribed && sub->topic().match(topic))
            matching.append(sub);
    }
    for (const QPointer<QMqttSubscription> &sub : std::as_const(matching)) {
        if (!guard)
            return;
        if (sub)
            sub->messageReceived(message);
    }
}

qint32 QMqttConnection::publish(const QMqttTopicName &topic, const QMqttPublishProperties &properties,
                                const QByteArray &message, quint8 qos, bool retain) {
    if (state != QMqttClient::Connected || qos > 2 || !topic.isValid())
        return -1;
    if (isV5()) {
        // What the broker said in CONNACK that it cannot take.
        if (qos > serverProperties.maximumQoS() || (retain && !serverProperties.retainAvailable()))
            return -1;
        if (qos > 0 && m_pendingPublish.size() >= serverProperties.maximumReceive())
            return -1;
    }
    const QString name = topic.name();
    quint16 alias = 0;
    bool aliasKnown = false;
    if (isV5() && properties.topicAlias() > 0 && properties.topicAlias() <= serverProperties.maximumTopicAlias()) {
        alias = properties.topicAlias();
        aliasKnown = m_outgoingAliases.value(alias) == name;
    }
    QByteArray body;
    if (!appendString(body, aliasKnown ? QByteArray() : name.toUtf8()))
        return -1;
    quint16 id = 0;
    if (qos > 0) {
        id = takeId();
        appendU16(body, id);
    }
    if (isV5()) {
        using P = QMqttPublishProperties;
        const P::PublishPropertyDetails details = properties.availableProperties();
        PropertyWriter p;
        if (details & P::PayloadFormatIndicator)
            p.byte(PayloadFormatIndicator, static_cast<quint8>(properties.payloadFormatIndicator()));
        if (details & P::MessageExpiryInterval)
            p.u32(MessageExpiryInterval, properties.messageExpiryInterval());
        if (alias != 0)
            p.u16(TopicAlias, alias);
        if (details & P::ResponseTopic)
            p.string(ResponseTopic, properties.responseTopic());
        if (details & P::CorrelationData)
            p.binary(CorrelationData, properties.correlationData());
        p.user(properties.userProperties());
        if (details & P::ContentType)
            p.string(ContentType, properties.contentType());
        if (!p.appendTo(body))
            return -1;
    }
    body.append(message);
    if (static_cast<quint32>(body.size()) > kMaxLength)
        return -1;
    if (isV5() && 1 + varIntSize(static_cast<quint32>(body.size())) + body.size() >
                      static_cast<qsizetype>(serverProperties.maximumPacketSize()))
        return -1;
    if (qos > 0)
        m_pendingPublish.insert(id, qos);
    if (alias != 0 && !aliasKnown)
        m_outgoingAliases.insert(alias, name);
    quint8 header = static_cast<quint8>((Publish << 4) | (qos << 1));
    if (retain)
        header |= 0x01;
    send(header, body);
    return id;
}

QMqttSubscription *QMqttConnection::subscribe(const QMqttTopicFilter &topic,
                                              const QMqttSubscriptionProperties &properties, quint8 qos) {
    if (state != QMqttClient::Connected || qos > 2 || !topic.isValid())
        return nullptr;
    if (properties.subscriptionIdentifier() > kMaxLength)
        return nullptr;
    QPointer<QMqttSubscription> sub = m_subscriptions.value(topic);
    if (sub && sub->qos() == qos && sub->state() != QMqttSubscription::UnsubscriptionPending)
        return sub;
    if (!sub) {
        sub = new QMqttSubscription(q);
        sub->m_client = q;
        sub->m_topic = topic;
        m_subscriptions.insert(topic, sub);
    }
    sub->m_qos = qos;
    sub->m_reasonCode = QMqtt::ReasonCode::Success;
    sub->m_reason.clear();
    sub->m_userProperties.clear();
    QByteArray body;
    const quint16 id = takeId();
    appendU16(body, id);
    quint8 options = qos;
    if (isV5()) {
        PropertyWriter p;
        if (properties.subscriptionIdentifier() != 0)
            p.varInt(SubscriptionIdentifier, properties.subscriptionIdentifier());
        p.user(properties.userProperties());
        p.appendTo(body);
        if (properties.noLocal())
            options |= 0x04;
    }
    appendString(body, topic.filter().toUtf8());
    body.append(static_cast<char>(options));
    m_pendingSubscribe.insert(id, sub);
    sub->setState(QMqttSubscription::SubscriptionPending);
    send((Subscribe << 4) | 0x02, body);
    return sub;
}

void QMqttConnection::unsubscribe(const QMqttTopicFilter &topic, const QMqttUnsubscriptionProperties &properties) {
    const QPointer<QMqttSubscription> sub = m_subscriptions.value(topic);
    if (!sub || state != QMqttClient::Connected)
        return;
    QByteArray body;
    const quint16 id = takeId();
    appendU16(body, id);
    if (isV5()) {
        PropertyWriter p;
        p.user(properties.userProperties());
        p.appendTo(body);
    }
    appendString(body, topic.filter().toUtf8());
    m_pendingUnsubscribe.insert(id, sub);
    sub->setState(QMqttSubscription::UnsubscriptionPending);
    send((Unsubscribe << 4) | 0x02, body);
}

bool QMqttConnection::requestPing() {
    if (state != QMqttClient::Connected || autoKeepAlive)
        return false;
    send(PingReq << 4, QByteArray());
    return true;
}

void QMqttConnection::onKeepAlive() {
    if (state != QMqttClient::Connected)
        return;
    if (m_pingOutstanding) {
        finish(QMqttClient::ServerUnavailable); // the broker did not answer within the keep-alive interval
        return;
    }
    m_pingOutstanding = true;
    send(PingReq << 4, QByteArray());
}
