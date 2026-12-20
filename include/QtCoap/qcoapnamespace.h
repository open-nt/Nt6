// MIT License - see LICENSE
#pragma once

#include <QtCore/qtmetamacros.h>

class QRandomGenerator;

/*!
    \namespace QtCoap
    \inmodule NtCoap
    \brief The QtCoap namespace holds the enums and helpers of Nt CoAP.

    It names the response codes of the Constrained Application Protocol (RFC 7252), the errors a QCoapReply can
    report, the request methods, the default ports, the security modes and the multicast groups that
    QCoapClient::discover() can ask.

    \differences
    Only QtCoap::SecurityMode::NoSecurity is implemented: a QCoapClient made with another mode refuses its requests.
    \enddifferences

    \sa QCoapClient
*/
namespace QtCoap {
Q_NAMESPACE

/*!
    \enum QtCoap::ResponseCode

    This enum holds the codes of CoAP responses: the class times 32 plus the detail, so that \c Content, 2.05, is
    0x45.

    \value EmptyMessage 0.00, an empty message, such as an acknowledgment of a confirmable message.
    \value Created 2.01, the resource was created.
    \value Deleted 2.02, the resource was deleted.
    \value Valid 2.03, the cached response is still valid.
    \value Changed 2.04, the resource was changed.
    \value Content 2.05, the response carries the resource.
    \value Continue 2.31, the server wants the next block of a block-wise request.
    \value BadRequest 4.00, the server could not understand the request.
    \value Unauthorized 4.01, the client is not authorized.
    \value BadOption 4.02, the server did not recognize a critical option.
    \value Forbidden 4.03, the request is not allowed.
    \value NotFound 4.04, there is no such resource.
    \value MethodNotAllowed 4.05, the resource does not allow the method.
    \value NotAcceptable 4.06, the server has no representation in the content format asked for.
    \value RequestEntityIncomplete 4.08, blocks of a block-wise request are missing.
    \value PreconditionFailed 4.12, a precondition of the request did not hold.
    \value RequestEntityTooLarge 4.13, the payload is larger than the server accepts.
    \value UnsupportedContentFormat 4.15, the server does not support the content format of the payload.
    \value InternalServerFault 5.00, the server failed.
    \value NotImplemented 5.01, the server does not implement the method.
    \value BadGateway 5.02, a proxy received a bad response.
    \value ServiceUnavailable 5.03, the server cannot handle the request now.
    \value GatewayTimeout 5.04, a proxy received no response in time.
    \value ProxyingNotSupported 5.05, the server is no proxy for the URL asked for.
    \value HopLimitReached 5.08, the request went through too many proxies (RFC 8768).
*/
enum ResponseCode {
    EmptyMessage = 0x00,
    Created = 0x41,
    Deleted = 0x42,
    Valid = 0x43,
    Changed = 0x44,
    Content = 0x45,
    Continue = 0x5F,
    BadRequest = 0x80,
    Unauthorized = 0x81,
    BadOption = 0x82,
    Forbidden = 0x83,
    NotFound = 0x84,
    MethodNotAllowed = 0x85,
    NotAcceptable = 0x86,
    RequestEntityIncomplete = 0x88,
    PreconditionFailed = 0x8C,
    RequestEntityTooLarge = 0x8D,
    UnsupportedContentFormat = 0x8F,
    InternalServerFault = 0xA0,
    NotImplemented = 0xA1,
    BadGateway = 0xA2,
    ServiceUnavailable = 0xA3,
    GatewayTimeout = 0xA4,
    ProxyingNotSupported = 0xA5,
    HopLimitReached = 0xA8
};
Q_ENUM_NS(ResponseCode)

/*!
    \enum QtCoap::Error

    This enum holds the errors that a QCoapReply reports.

    \value Ok No error.
    \value HostNotFound The host name of the URL could not be resolved.
    \value AddressInUse The local socket could not be bound.
    \value TimeOut No response came in time.
    \value BadRequest The server answered 4.00.
    \value Unauthorized The server answered 4.01.
    \value BadOption The server answered 4.02.
    \value Forbidden The server answered 4.03.
    \value NotFound The server answered 4.04.
    \value MethodNotAllowed The server answered 4.05.
    \value NotAcceptable The server answered 4.06.
    \value RequestEntityIncomplete The server answered 4.08.
    \value PreconditionFailed The server answered 4.12.
    \value RequestEntityTooLarge The server answered 4.13.
    \value UnsupportedContentFormat The server answered 4.15.
    \value InternalServerFault The server answered 5.00.
    \value NotImplemented The server answered 5.01.
    \value BadGateway The server answered 5.02.
    \value ServiceUnavailable The server answered 5.03.
    \value GatewayTimeout The server answered 5.04.
    \value ProxyingNotSupported The server answered 5.05.
    \value HopLimitReached The server answered 5.08.
    \value Unknown Another failure, such as a reset message from the server or an unknown error code.
*/
enum class Error {
    Ok,
    HostNotFound,
    AddressInUse,
    TimeOut,
    BadRequest,
    Unauthorized,
    BadOption,
    Forbidden,
    NotFound,
    MethodNotAllowed,
    NotAcceptable,
    RequestEntityIncomplete,
    PreconditionFailed,
    RequestEntityTooLarge,
    UnsupportedContentFormat,
    InternalServerFault,
    NotImplemented,
    BadGateway,
    ServiceUnavailable,
    GatewayTimeout,
    ProxyingNotSupported,
    HopLimitReached,
    Unknown
};
Q_ENUM_NS(Error)

/*!
    \enum QtCoap::Method

    This enum holds the request methods.

    \value Invalid No method.
    \value Get GET, 0.01.
    \value Post POST, 0.02.
    \value Put PUT, 0.03.
    \value Delete DELETE, 0.04.
    \value Other Another method code.
*/
enum class Method { Invalid, Get, Post, Put, Delete, Other };
Q_ENUM_NS(Method)

/*!
    \enum QtCoap::Port

    This enum holds the ports that RFC 7252 assigns to CoAP.

    \value DefaultPort 5683, for \c coap URLs.
    \value DefaultSecurePort 5684, for \c coaps URLs.
*/
enum Port { DefaultPort = 5683, DefaultSecurePort = 5684 };
Q_ENUM_NS(Port)

/*!
    \enum QtCoap::SecurityMode

    This enum holds the security modes of a QCoapClient.

    \value NoSecurity Plain UDP, for \c coap URLs.
    \value PreSharedKey DTLS with a pre-shared key. Not implemented.
    \value RawPublicKey DTLS with raw public keys. Not implemented.
    \value Certificate DTLS with X.509 certificates. Not implemented.
*/
enum class SecurityMode { NoSecurity = 0, PreSharedKey, RawPublicKey, Certificate };
Q_ENUM_NS(SecurityMode)

/*!
    \enum QtCoap::MulticastGroup

    This enum holds the "All CoAP Nodes" multicast groups of RFC 7252 and RFC 7390.

    \value AllCoapNodesIPv4 224.0.1.187.
    \value AllCoapNodesIPv6LinkLocal ff02::fd.
    \value AllCoapNodesIPv6SiteLocal ff05::fd.
*/
enum class MulticastGroup { AllCoapNodesIPv4, AllCoapNodesIPv6LinkLocal, AllCoapNodesIPv6SiteLocal };
Q_ENUM_NS(MulticastGroup)

bool isError(QtCoap::ResponseCode code);
QtCoap::Error errorForResponseCode(QtCoap::ResponseCode code);
QRandomGenerator &randomGenerator();

} // namespace QtCoap
