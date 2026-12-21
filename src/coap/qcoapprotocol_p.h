// MIT License - see LICENSE
#pragma once

// The wire format of CoAP (RFC 7252 section 3), the Block1/Block2 options (RFC 7959) and the CoRE Link Format
// (RFC 6690), without any state: QCoapClient keeps the exchanges.

#include <QtCoap/qcoapmessage.h>
#include <QtCoap/qcoapoption.h>
#include <QtCoap/qcoapresource.h>
#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtNetwork/qhostaddress.h>

namespace QtCoapPrivate {

// The method codes of requests, class 0.
enum : quint8 { CodeEmpty = 0, CodeGet = 1, CodePost = 2, CodePut = 3, CodeDelete = 4 };

// The datagram of `message` with the code `code`. Options are sent in the order of their numbers.
QByteArray encode(const QCoapMessage &message, quint8 code);
// Parses a datagram. Returns false if it is no well-formed CoAP message of version 1.
bool decode(const QByteArray &datagram, QCoapMessage *message, quint8 *code);
// Reads the message ID of a datagram whose header is at least four bytes long, to answer one that decode() refused.
bool peekHeader(const QByteArray &datagram, QCoapMessage::Type *type, quint16 *messageId);

// A Block1 or Block2 option: the number of the block, whether more follow, and its size as 2^(szx + 4) bytes.
struct Block {
    quint32 number = 0;
    bool more = false;
    int szx = 6;
    int size() const { return 16 << szx; }
};
Block parseBlock(const QCoapOption &option);
QCoapOption blockOption(QCoapOption::OptionName name, quint32 number, bool more, int szx);
// The szx for a block size in bytes, rounded down to a power of two between 16 and 1024.
int szxForSize(int size);

// The resources of a CoRE Link Format document, each with `host` as its host.
QList<QCoapResource> parseLinkFormat(const QByteArray &document, const QHostAddress &host);

} // namespace QtCoapPrivate
