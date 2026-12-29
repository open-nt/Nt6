// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qlist.h>
#include <QtCore/qstringlist.h>
#include <QtNetconf/qnetconfreply.h>

// The messages of NETCONF (RFC 6241) and how SSH and TLS carry them (RFC 6242, RFC 7589).
namespace QtNetconfPrivate {

// Splits what the server sends into messages: at the end-of-message marks of NETCONF 1.0, or by the chunks of 1.1,
// which both sides use after their greetings if both know it.
class MessageReader {
public:
    static constexpr qsizetype MaximumMessageSize = 512 * 1024 * 1024;

    void append(const QByteArray &bytes);
    void setChunked(bool chunked) { m_chunked = chunked; }
    bool isChunked() const { return m_chunked; }
    // Takes the next whole message. False if there is none yet, or after an error.
    bool next(QByteArray *message);
    QString error() const { return m_error; }

private:
    bool nextMarked(QByteArray *message);
    bool nextChunked(QByteArray *message);
    bool fail(const char *text);

    QByteArray m_buffer;
    QByteArray m_message; // the chunks so far
    qsizetype m_pos = 0;  // of what is not consumed; in it, m_scanned bytes hold no mark
    qsizetype m_scanned = 0;
    qsizetype m_chunkLeft = 0;
    bool m_chunked = false;
    QString m_error;
};

QByteArray frame(const QByteArray &message, bool chunked);

struct Message {
    enum Kind { Invalid, Hello, Reply, Notification };
    Kind kind = Invalid;
    QString error; // of an invalid message
    QStringList capabilities;
    quint32 sessionId = 0;
    bool hasMessageId = false;
    QString messageId;
    QList<QNetconfError> errors;
    QByteArray content; // the elements in it apart from errors, <ok/> and the event time
    QString text;       // the character data of `content`
    QDateTime eventTime;

    static Message parse(const QByteArray &xml);
};

// Empty if `xml` is one well-formed element, else what is wrong with it.
QString wellFormedError(const QByteArray &xml);

} // namespace QtNetconfPrivate
