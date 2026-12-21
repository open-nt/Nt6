// MIT License - see LICENSE
#pragma once

// The parts of QDtlsClientVerifier that need no TLS library: reading a ClientHello, writing a HelloVerifyRequest
// (RFC 6347, section 4.2.1) and the address that a cookie is bound to. tests/test_dtls.cpp tests them directly.

#include <QtCore/qbytearray.h>
#include <QtNetwork/qhostaddress.h>

namespace QtPrivate {
namespace Dtls {

// What a HelloVerifyRequest needs from the ClientHello that it answers.
struct ClientHello {
    QByteArray recordSequence; // the six bytes of the record's sequence number
    quint16 messageSequence = 0;
    QByteArray cookie;
};

// Reads the first record of `datagram` as an unencrypted, unfragmented ClientHello of DTLS. Returns false if it is
// not one.
bool parseClientHello(const QByteArray &datagram, ClientHello *hello);
// A datagram with the HelloVerifyRequest that answers `hello` with `cookie`.
QByteArray helloVerifyRequest(const ClientHello &hello, const QByteArray &cookie);
// The address and port that a cookie is bound to: 16 bytes of the address (an IPv4 address mapped into IPv6) and
// the port, most significant byte first.
QByteArray transportId(const QHostAddress &address, quint16 port);
// The secret of the cookies of QDtls and QDtlsClientVerifier that were given none: random, made once per process.
QByteArray defaultSecret();

} // namespace Dtls
} // namespace QtPrivate
