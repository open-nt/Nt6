// MIT License - see LICENSE
#pragma once

// The messages of the Cast protocol: each is a protocol buffer of seven fields, sent with its length (four bytes, big
// endian) in front. Only these few fields are ever used, so they are written and read here by hand rather than with
// a generated class.

#include <QtCore/qbytearray.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qstring.h>

#include <optional>

namespace QtCast::Private {

// The namespaces of the platform's own channels.
inline constexpr char connectionNamespace[] = "urn:x-cast:com.google.cast.tp.connection";
inline constexpr char heartbeatNamespace[] = "urn:x-cast:com.google.cast.tp.heartbeat";
inline constexpr char receiverNamespace[] = "urn:x-cast:com.google.cast.receiver";
inline constexpr char mediaNamespace[] = "urn:x-cast:com.google.cast.media";
// The largest message a receiver sends is well under this; anything larger is taken as a broken stream.
inline constexpr quint32 maximumMessageSize = 64 * 1024;

struct Message {
    QString source;
    QString destination;
    QString nameSpace;
    QByteArray payload; // UTF-8 text, or bytes when binary is set
    bool binary = false;

    QJsonObject json() const; // the payload as a JSON object, or an empty one
};

// The message as a protocol buffer, without the length in front.
QByteArray encode(const Message &message);
// The protocol buffer `bytes` as a message, or nothing if it is not one.
std::optional<Message> decode(const QByteArray &bytes);
// The message with its length in front, as it goes on the wire.
QByteArray frame(const Message &message);
// A message of `nameSpace` from `source` to `destination` with `payload` as compact JSON.
Message jsonMessage(const QString &source, const QString &destination, const QString &nameSpace,
                    const QJsonObject &payload);

// Takes bytes as they come from the socket and hands back whole messages.
class Reader {
public:
    void append(const QByteArray &bytes) { m_buffer.append(bytes); }
    // The next whole message, or nothing if more bytes are needed. Sets `*broken` if the stream cannot be read on.
    std::optional<Message> next(bool *broken);

private:
    QByteArray m_buffer;
};

} // namespace QtCast::Private
