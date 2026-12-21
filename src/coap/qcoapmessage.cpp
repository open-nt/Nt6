// MIT License - see LICENSE
#include <QtCoap/qcoapmessage.h>
#include <QtCoap/qcoapnamespace.h>
#include <QtCoap/qcoapoption.h>
#include <QtCoap/qcoaprequest.h>
#include <QtCoap/qcoapresource.h>
#include <QtCoap/qcoapsecurityconfiguration.h>
#include <QtCore/qrandom.h>

#include <algorithm>
#include <utility>

/*!
    \module NtCoap
    \title Nt CoAP
    \brief A client of the Constrained Application Protocol (RFC 7252).
    \cmaketarget Nt::Coap

    Nt CoAP talks to the small devices of the Internet of Things: QCoapClient sends GET, PUT, POST and DELETE
    requests over UDP, retransmits confirmable messages, moves large payloads block by block (RFC 7959), observes
    resources (RFC 7641) and discovers them, at one server or at every node of a multicast group (RFC 6690).

    \code
    find_package(Qt6 REQUIRED COMPONENTS Coap)
    target_link_libraries(app PRIVATE Qt6::Coap)
    \endcode

    See \l{Using Nt CoAP} for an introduction.
*/

/*!
    Returns \c true if \a code is an error response: one of class 4 (client errors) or class 5 (server errors).
*/
bool QtCoap::isError(QtCoap::ResponseCode code) { return (static_cast<int>(code) >> 5) >= 4; }

/*!
    Returns the error that the response code \a code stands for: QtCoap::Error::Ok for a code that is no error, and
    QtCoap::Error::Unknown for an error code that has no error of its own.
*/
QtCoap::Error QtCoap::errorForResponseCode(QtCoap::ResponseCode code) {
    if (!isError(code))
        return Error::Ok;
    switch (code) {
    case BadRequest:
        return Error::BadRequest;
    case Unauthorized:
        return Error::Unauthorized;
    case BadOption:
        return Error::BadOption;
    case Forbidden:
        return Error::Forbidden;
    case NotFound:
        return Error::NotFound;
    case MethodNotAllowed:
        return Error::MethodNotAllowed;
    case NotAcceptable:
        return Error::NotAcceptable;
    case RequestEntityIncomplete:
        return Error::RequestEntityIncomplete;
    case PreconditionFailed:
        return Error::PreconditionFailed;
    case RequestEntityTooLarge:
        return Error::RequestEntityTooLarge;
    case UnsupportedContentFormat:
        return Error::UnsupportedContentFormat;
    case InternalServerFault:
        return Error::InternalServerFault;
    case NotImplemented:
        return Error::NotImplemented;
    case BadGateway:
        return Error::BadGateway;
    case ServiceUnavailable:
        return Error::ServiceUnavailable;
    case GatewayTimeout:
        return Error::GatewayTimeout;
    case ProxyingNotSupported:
        return Error::ProxyingNotSupported;
    case HopLimitReached:
        return Error::HopLimitReached;
    default:
        return Error::Unknown;
    }
}

/*!
    Returns the random generator that Nt CoAP draws message IDs, tokens and retransmission timeouts from. It is
    seeded from the system's secure source.
*/
QRandomGenerator &QtCoap::randomGenerator() {
    static QRandomGenerator generator(QRandomGenerator::system()->generate());
    return generator;
}

// --- QCoapOption -------------------------------------------------------------------------------------------------

/*!
    \class QCoapOption
    \inmodule NtCoap
    \brief The QCoapOption class holds one option of a CoAP message.

    An option has a number, its name, and a value of up to a few hundred bytes: opaque bytes, a UTF-8 string or an
    unsigned integer sent in as few bytes as it needs.

    \code
    QCoapRequest request(QUrl("coap://sensor.local/temperature"));
    request.addOption(QCoapOption(QCoapOption::Accept, quint32(50))); // application/json
    \endcode

    \differences
    None.
    \enddifferences

    \sa QCoapMessage
*/

/*!
    \enum QCoapOption::OptionName

    This enum holds the options that RFC 7252 and its extensions register.

    \value Invalid No option.
    \value IfMatch If-Match, 1: an entity tag that the resource must have.
    \value UriHost Uri-Host, 3: the host of the target resource.
    \value Etag ETag, 4: an entity tag.
    \value IfNoneMatch If-None-Match, 5: the request applies only if the resource does not exist.
    \value Observe Observe, 6: registers an observation, or numbers a notification (RFC 7641).
    \value UriPort Uri-Port, 7: the port of the target resource.
    \value LocationPath Location-Path, 8: a path segment of a created resource.
    \value Oscore OSCORE, 9: object security (RFC 8613).
    \value UriPath Uri-Path, 11: a segment of the path of the target resource.
    \value ContentFormat Content-Format, 12: the format of the payload.
    \value MaxAge Max-Age, 14: how many seconds a response stays fresh.
    \value UriQuery Uri-Query, 15: one argument of the query.
    \value HopLimit Hop-Limit, 16: the hops a request may still make (RFC 8768).
    \value Accept Accept, 17: the content format that the client wants.
    \value LocationQuery Location-Query, 20: an argument of the query of a created resource.
    \value Block2 Block2, 23: a block of a response (RFC 7959).
    \value Block1 Block1, 27: a block of a request (RFC 7959).
    \value Size2 Size2, 28: the size of the whole response payload.
    \value ProxyUri Proxy-Uri, 35: the absolute URI that a proxy should forward to.
    \value ProxyScheme Proxy-Scheme, 39: the scheme that a proxy should use.
    \value Size1 Size1, 60: the size of the whole request payload.
*/

/*!
    Constructs an option named \a name with the bytes \a opaqueValue.
*/
QCoapOption::QCoapOption(OptionName name, const QByteArray &opaqueValue) : m_name(name), m_value(opaqueValue) {}

/*!
    Constructs an option named \a name whose value is \a stringValue in UTF-8.
*/
QCoapOption::QCoapOption(OptionName name, const QString &stringValue) : m_name(name), m_value(stringValue.toUtf8()) {}

/*!
    Constructs an option named \a name whose value is the unsigned integer \a intValue, in network byte order and
    without leading zero bytes; zero is the empty value.
*/
QCoapOption::QCoapOption(OptionName name, quint32 intValue) : m_name(name) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        const auto byte = static_cast<char>((intValue >> shift) & 0xFF);
        if (!m_value.isEmpty() || byte != 0)
            m_value.append(byte);
    }
}

/*!
    Swaps this option with \a other.
*/
void QCoapOption::swap(QCoapOption &other) noexcept {
    std::swap(m_name, other.m_name);
    m_value.swap(other.m_value);
}

/*!
    Returns the name of the option.
*/
QCoapOption::OptionName QCoapOption::name() const { return m_name; }

/*!
    Returns the length of the value in bytes.
*/
int QCoapOption::length() const { return static_cast<int>(m_value.size()); }

/*!
    Returns the value as bytes.
*/
QByteArray QCoapOption::opaqueValue() const { return m_value; }

/*!
    Returns the value as an unsigned integer in network byte order. A value longer than four bytes gives its last
    four.
*/
quint32 QCoapOption::uintValue() const {
    quint32 value = 0;
    for (char byte : m_value)
        value = (value << 8) | static_cast<quint8>(byte);
    return value;
}

/*!
    Returns the value as a string, read as UTF-8.
*/
QString QCoapOption::stringValue() const { return QString::fromUtf8(m_value); }

/*!
    Returns \c true unless the option is QCoapOption::Invalid.
*/
bool QCoapOption::isValid() const { return m_name != Invalid; }

/*!
    Returns \c true if this option and \a other have the same name and value.
*/
bool QCoapOption::operator==(const QCoapOption &other) const {
    return m_name == other.m_name && m_value == other.m_value;
}

/*!
    Returns \c true if this option and \a other differ in name or value.
*/
bool QCoapOption::operator!=(const QCoapOption &other) const { return !(*this == other); }

// --- QCoapMessage ------------------------------------------------------------------------------------------------

/*!
    \class QCoapMessage
    \inmodule NtCoap
    \brief The QCoapMessage class holds a CoAP message: its header, options and payload.

    QCoapRequest is the message that a QCoapClient sends; QCoapReply::message() is the response it got. The
    options are kept in the order of their numbers, as they go on the wire.

    \differences
    None.
    \enddifferences

    \sa QCoapRequest, QCoapReply
*/

/*!
    \enum QCoapMessage::Type

    This enum holds the four types of CoAP messages.

    \value Confirmable The receiver must acknowledge the message; the sender retransmits it until it does.
    \value NonConfirmable The message needs no acknowledgment.
    \value Acknowledgment An acknowledgment of a confirmable message, which may carry the response.
    \value Reset The receiver could not process the message.
*/

/*!
    Constructs an empty non-confirmable message of version 1.
*/
QCoapMessage::QCoapMessage() = default;

/*!
    Constructs a copy of \a other.
*/
QCoapMessage::QCoapMessage(const QCoapMessage &other) = default;

/*!
    Move-constructs a message from \a other.
*/
QCoapMessage::QCoapMessage(QCoapMessage &&other) noexcept = default;

/*!
    Copies \a other into this message.
*/
QCoapMessage &QCoapMessage::operator=(const QCoapMessage &other) = default;

/*!
    Moves \a other into this message.
*/
QCoapMessage &QCoapMessage::operator=(QCoapMessage &&other) noexcept = default;

/*!
    Destroys the message.
*/
QCoapMessage::~QCoapMessage() = default;

/*!
    Swaps this message with \a other.
*/
void QCoapMessage::swap(QCoapMessage &other) noexcept {
    std::swap(m_version, other.m_version);
    std::swap(m_type, other.m_type);
    std::swap(m_messageId, other.m_messageId);
    m_token.swap(other.m_token);
    m_options.swap(other.m_options);
    m_payload.swap(other.m_payload);
}

/*!
    Returns the protocol version, 1.
*/
quint8 QCoapMessage::version() const { return m_version; }

/*!
    Returns the type of the message.
*/
QCoapMessage::Type QCoapMessage::type() const { return m_type; }

/*!
    Returns the token.
*/
QByteArray QCoapMessage::token() const { return m_token; }

/*!
    Returns the length of the token, zero to eight bytes.
*/
quint8 QCoapMessage::tokenLength() const { return static_cast<quint8>(m_token.size()); }

/*!
    Returns the message ID.
*/
quint16 QCoapMessage::messageId() const { return m_messageId; }

/*!
    Returns the payload.
*/
QByteArray QCoapMessage::payload() const { return m_payload; }

/*!
    Sets the protocol version to \a version.
*/
void QCoapMessage::setVersion(quint8 version) { m_version = version; }

/*!
    Sets the type of the message to \a type.
*/
void QCoapMessage::setType(const Type &type) { m_type = type; }

/*!
    Sets the token to \a token. A token longer than eight bytes is cut to eight.
*/
void QCoapMessage::setToken(const QByteArray &token) { m_token = token.left(8); }

/*!
    Sets the message ID to \a id.
*/
void QCoapMessage::setMessageId(quint16 id) { m_messageId = id; }

/*!
    Sets the payload to \a payload.
*/
void QCoapMessage::setPayload(const QByteArray &payload) { m_payload = payload; }

/*!
    Returns the option at \a index, or an invalid option if there is none.
*/
QCoapOption QCoapMessage::optionAt(int index) const {
    return index >= 0 && index < m_options.size() ? m_options.at(index) : QCoapOption();
}

/*!
    Returns the first option named \a name, or an invalid option if there is none.
*/
QCoapOption QCoapMessage::option(QCoapOption::OptionName name) const {
    for (const QCoapOption &o : m_options) {
        if (o.name() == name)
            return o;
    }
    return QCoapOption();
}

/*!
    Returns \c true if the message has an option named \a name.
*/
bool QCoapMessage::hasOption(QCoapOption::OptionName name) const { return option(name).isValid(); }

/*!
    Returns the options, in the order of their numbers.
*/
const QList<QCoapOption> &QCoapMessage::options() const { return m_options; }

/*!
    Returns the options named \a name, in the order they were added.
*/
QList<QCoapOption> QCoapMessage::options(QCoapOption::OptionName name) const {
    QList<QCoapOption> result;
    for (const QCoapOption &o : m_options) {
        if (o.name() == name)
            result.append(o);
    }
    return result;
}

/*!
    Returns the number of options.
*/
int QCoapMessage::optionCount() const { return static_cast<int>(m_options.size()); }

/*!
    Returns \c true if the message has no options.
*/
bool QCoapMessage::isOptionsEmpty() const { return m_options.isEmpty(); }

/*!
    Adds an option named \a name with the bytes \a value.
*/
void QCoapMessage::addOption(QCoapOption::OptionName name, const QByteArray &value) {
    addOption(QCoapOption(name, value));
}

/*!
    \overload

    Adds \a option after the options with a number no larger than its own.
*/
void QCoapMessage::addOption(const QCoapOption &option) {
    const auto it = std::upper_bound(m_options.begin(), m_options.end(), option,
                                     [](const QCoapOption &a, const QCoapOption &b) { return a.name() < b.name(); });
    m_options.insert(it, option);
}

/*!
    Removes the first option equal to \a option.
*/
void QCoapMessage::removeOption(const QCoapOption &option) { m_options.removeOne(option); }

/*!
    \overload

    Removes every option named \a name.
*/
void QCoapMessage::removeOption(QCoapOption::OptionName name) {
    m_options.removeIf([name](const QCoapOption &o) { return o.name() == name; });
}

/*!
    Removes every option.
*/
void QCoapMessage::clearOptions() { m_options.clear(); }

// --- QCoapRequest ------------------------------------------------------------------------------------------------

/*!
    \class QCoapRequest
    \inmodule NtCoap
    \brief The QCoapRequest class holds a request for a QCoapClient.

    The URL names the resource, as in \c{coap://host:port/path?query}; the client turns it into Uri-Host,
    Uri-Port, Uri-Path and Uri-Query options when it sends the request. A request is non-confirmable unless it is
    made confirmable, and a proxy URL sends it through a forward proxy with a Proxy-Uri option.

    \code
    QCoapRequest request(QUrl("coap://192.168.1.20/lights/1"), QCoapMessage::Type::Confirmable);
    request.addOption(QCoapOption::ContentFormat, QByteArray()); // text/plain
    client.put(request, "on");
    \endcode

    \differences
    None.
    \enddifferences

    \sa QCoapClient
*/

/*!
    Constructs a request for \a url of the message type \a type, sent through the proxy at \a proxyUrl if it is
    not empty.
*/
QCoapRequest::QCoapRequest(const QUrl &url, Type type, const QUrl &proxyUrl) : m_url(url), m_proxyUrl(proxyUrl) {
    setType(type);
}

/*!
    \overload

    Constructs a request for the URL \a url, in UTF-8, of the message type \a type.
*/
QCoapRequest::QCoapRequest(const char *url, Type type) : QCoapRequest(QUrl(QString::fromUtf8(url)), type) {}

/*!
    Constructs a copy of \a other.
*/
QCoapRequest::QCoapRequest(const QCoapRequest &other) = default;

/*!
    Move-constructs a request from \a other.
*/
QCoapRequest::QCoapRequest(QCoapRequest &&other) noexcept = default;

/*!
    Copies \a other into this request.
*/
QCoapRequest &QCoapRequest::operator=(const QCoapRequest &other) = default;

/*!
    Moves \a other into this request.
*/
QCoapRequest &QCoapRequest::operator=(QCoapRequest &&other) noexcept = default;

/*!
    Destroys the request.
*/
QCoapRequest::~QCoapRequest() = default;

/*!
    Swaps this request with \a other.
*/
void QCoapRequest::swap(QCoapRequest &other) noexcept {
    QCoapMessage::swap(other);
    m_url.swap(other.m_url);
    m_proxyUrl.swap(other.m_proxyUrl);
    std::swap(m_method, other.m_method);
}

/*!
    Returns the URL of the target resource.
*/
QUrl QCoapRequest::url() const { return m_url; }

/*!
    Returns the URL of the proxy, or an empty URL if the request goes straight to the server.
*/
QUrl QCoapRequest::proxyUrl() const { return m_proxyUrl; }

/*!
    Returns the method of the request: QtCoap::Method::Invalid until a QCoapClient sends it.
*/
QtCoap::Method QCoapRequest::method() const { return m_method; }

/*!
    Returns \c true if the request registers an observation: it has an Observe option of value 0.

    \sa enableObservation()
*/
bool QCoapRequest::isObserve() const {
    const QCoapOption o = option(QCoapOption::Observe);
    return o.isValid() && o.uintValue() == 0;
}

/*!
    Sets the URL of the target resource to \a url.
*/
void QCoapRequest::setUrl(const QUrl &url) { m_url = url; }

/*!
    Sets the URL of the proxy to \a proxyUrl.
*/
void QCoapRequest::setProxyUrl(const QUrl &proxyUrl) { m_proxyUrl = proxyUrl; }

/*!
    Makes the request register an observation, with an Observe option of value 0. QCoapClient::observe() does
    this itself.
*/
void QCoapRequest::enableObservation() {
    removeOption(QCoapOption::Observe);
    addOption(QCoapOption(QCoapOption::Observe, quint32(0)));
}

// --- QCoapResource -----------------------------------------------------------------------------------------------

/*!
    \class QCoapResource
    \inmodule NtCoap
    \brief The QCoapResource class describes a resource that a discovery found.

    QCoapResourceDiscoveryReply::resources() lists them, read from the CoRE Link Format (RFC 6690) of a
    \c{/.well-known/core} response: the path, and the \c title, \c rt, \c if, \c sz, \c ct and \c obs attributes.

    \differences
    None.
    \enddifferences

    \sa QCoapClient::discover()
*/

/*!
    Constructs an empty resource description.
*/
QCoapResource::QCoapResource() = default;

/*!
    Constructs a copy of \a other.
*/
QCoapResource::QCoapResource(const QCoapResource &other) = default;

/*!
    Move-constructs a resource description from \a other.
*/
QCoapResource::QCoapResource(QCoapResource &&other) noexcept = default;

/*!
    Copies \a other into this resource description.
*/
QCoapResource &QCoapResource::operator=(const QCoapResource &other) = default;

/*!
    Moves \a other into this resource description.
*/
QCoapResource &QCoapResource::operator=(QCoapResource &&other) noexcept = default;

/*!
    Destroys the resource description.
*/
QCoapResource::~QCoapResource() = default;

/*!
    Swaps this resource description with \a other.
*/
void QCoapResource::swap(QCoapResource &other) noexcept {
    std::swap(m_host, other.m_host);
    m_path.swap(other.m_path);
    m_title.swap(other.m_title);
    std::swap(m_observable, other.m_observable);
    m_resourceType.swap(other.m_resourceType);
    m_interface.swap(other.m_interface);
    std::swap(m_maximumSize, other.m_maximumSize);
    std::swap(m_contentFormat, other.m_contentFormat);
}

/*!
    Returns the address of the node that has the resource.
*/
QHostAddress QCoapResource::host() const { return m_host; }

/*!
    Returns the path of the resource.
*/
QString QCoapResource::path() const { return m_path; }

/*!
    Returns the title of the resource, its \c title attribute.
*/
QString QCoapResource::title() const { return m_title; }

/*!
    Returns \c true if the resource can be observed: it has the \c obs attribute.
*/
bool QCoapResource::observable() const { return m_observable; }

/*!
    Returns the resource type, its \c rt attribute.
*/
QString QCoapResource::resourceType() const { return m_resourceType; }

/*!
    Returns the interface description, its \c if attribute.
*/
QString QCoapResource::interface() const { return m_interface; }

/*!
    Returns the estimated size of the resource in bytes, its \c sz attribute, or -1 if it has none.
*/
int QCoapResource::maximumSize() const { return m_maximumSize; }

/*!
    Returns the content format of the resource, its \c ct attribute; 0, text/plain, if it has none.
*/
uint QCoapResource::contentFormat() const { return m_contentFormat; }

/*!
    Sets the address of the node to \a host.
*/
void QCoapResource::setHost(const QHostAddress &host) { m_host = host; }

/*!
    Sets the path to \a path.
*/
void QCoapResource::setPath(const QString &path) { m_path = path; }

/*!
    Sets the title to \a title.
*/
void QCoapResource::setTitle(const QString &title) { m_title = title; }

/*!
    Sets whether the resource can be observed to \a observable.
*/
void QCoapResource::setObservable(bool observable) { m_observable = observable; }

/*!
    Sets the resource type to \a resourceType.
*/
void QCoapResource::setResourceType(const QString &resourceType) { m_resourceType = resourceType; }

/*!
    Sets the interface description to \a interface.
*/
void QCoapResource::setInterface(const QString &interface) { m_interface = interface; }

/*!
    Sets the estimated size to \a maximumSize bytes.
*/
void QCoapResource::setMaximumSize(int maximumSize) { m_maximumSize = maximumSize; }

/*!
    Sets the content format to \a contentFormat.
*/
void QCoapResource::setContentFormat(uint contentFormat) { m_contentFormat = contentFormat; }

// --- QCoapPrivateKey ---------------------------------------------------------------------------------------------

/*!
    \class QCoapPrivateKey
    \inmodule NtCoap
    \brief The QCoapPrivateKey class holds the private key of a DTLS client that uses certificates.

    \differences
    The key is only stored: QCoapClient does not implement DTLS.
    \enddifferences

    \sa QCoapSecurityConfiguration
*/

/*!
    Constructs a null key.
*/
QCoapPrivateKey::QCoapPrivateKey() = default;

/*!
    Constructs a key from the encoded \a key of the algorithm \a algorithm in the encoding \a format, protected by
    \a passPhrase if it is not empty.
*/
QCoapPrivateKey::QCoapPrivateKey(const QByteArray &key, QSsl::KeyAlgorithm algorithm, QSsl::EncodingFormat format,
                                 const QByteArray &passPhrase)
    : m_key(key), m_algorithm(algorithm), m_format(format), m_passPhrase(passPhrase) {}

/*!
    Constructs a key from the native handle \a opaqueKey.
*/
QCoapPrivateKey::QCoapPrivateKey(const Qt::HANDLE &opaqueKey) : m_handle(opaqueKey) {}

/*!
    Constructs a copy of \a other.
*/
QCoapPrivateKey::QCoapPrivateKey(const QCoapPrivateKey &other) = default;

/*!
    Move-constructs a key from \a other.
*/
QCoapPrivateKey::QCoapPrivateKey(QCoapPrivateKey &&other) noexcept = default;

/*!
    Copies \a other into this key.
*/
QCoapPrivateKey &QCoapPrivateKey::operator=(const QCoapPrivateKey &other) = default;

/*!
    Moves \a other into this key.
*/
QCoapPrivateKey &QCoapPrivateKey::operator=(QCoapPrivateKey &&other) noexcept = default;

/*!
    Destroys the key.
*/
QCoapPrivateKey::~QCoapPrivateKey() = default;

/*!
    Swaps this key with \a other.
*/
void QCoapPrivateKey::swap(QCoapPrivateKey &other) noexcept {
    m_key.swap(other.m_key);
    std::swap(m_handle, other.m_handle);
    std::swap(m_algorithm, other.m_algorithm);
    std::swap(m_format, other.m_format);
    m_passPhrase.swap(other.m_passPhrase);
}

/*!
    Returns \c true if the key holds neither encoded bytes nor a handle.
*/
bool QCoapPrivateKey::isNull() const { return m_key.isEmpty() && !m_handle; }

/*!
    Returns the encoded key.
*/
QByteArray QCoapPrivateKey::key() const { return m_key; }

/*!
    Returns the native handle, or null.
*/
Qt::HANDLE QCoapPrivateKey::handle() const { return m_handle; }

/*!
    Returns the algorithm of the key.
*/
QSsl::KeyAlgorithm QCoapPrivateKey::algorithm() const { return m_algorithm; }

/*!
    Returns the encoding of the key.
*/
QSsl::EncodingFormat QCoapPrivateKey::encodingFormat() const { return m_format; }

/*!
    Returns the pass phrase that protects the key.
*/
QByteArray QCoapPrivateKey::passPhrase() const { return m_passPhrase; }

// --- QCoapSecurityConfiguration ----------------------------------------------------------------------------------

/*!
    \class QCoapSecurityConfiguration
    \inmodule NtCoap
    \brief The QCoapSecurityConfiguration class holds the DTLS settings of a secure QCoapClient.

    It names the pre-shared key and its identity, or the certificates and private key, that a client in one of
    the DTLS security modes would use.

    \differences
    The settings are only stored: QCoapClient does not implement DTLS.
    \enddifferences

    \sa QCoapClient::setSecurityConfiguration()
*/

/*!
    Constructs an empty configuration.
*/
QCoapSecurityConfiguration::QCoapSecurityConfiguration() = default;

/*!
    Constructs a copy of \a other.
*/
QCoapSecurityConfiguration::QCoapSecurityConfiguration(const QCoapSecurityConfiguration &other) = default;

/*!
    Move-constructs a configuration from \a other.
*/
QCoapSecurityConfiguration::QCoapSecurityConfiguration(QCoapSecurityConfiguration &&other) noexcept = default;

/*!
    Copies \a other into this configuration.
*/
QCoapSecurityConfiguration &QCoapSecurityConfiguration::operator=(const QCoapSecurityConfiguration &other) = default;

/*!
    Moves \a other into this configuration.
*/
QCoapSecurityConfiguration &
QCoapSecurityConfiguration::operator=(QCoapSecurityConfiguration &&other) noexcept = default;

/*!
    Destroys the configuration.
*/
QCoapSecurityConfiguration::~QCoapSecurityConfiguration() = default;

/*!
    Swaps this configuration with \a other.
*/
void QCoapSecurityConfiguration::swap(QCoapSecurityConfiguration &other) noexcept {
    m_identity.swap(other.m_identity);
    m_preSharedKey.swap(other.m_preSharedKey);
    m_cipherString.swap(other.m_cipherString);
#ifndef QT_NO_SSL
    m_caCertificates.swap(other.m_caCertificates);
    m_localChain.swap(other.m_localChain);
#endif
    m_privateKey.swap(other.m_privateKey);
}

/*!
    Sets the identity of the pre-shared key to \a preSharedKeyIdentity.
*/
void QCoapSecurityConfiguration::setPreSharedKeyIdentity(const QByteArray &preSharedKeyIdentity) {
    m_identity = preSharedKeyIdentity;
}

/*!
    Returns the identity of the pre-shared key.
*/
QByteArray QCoapSecurityConfiguration::preSharedKeyIdentity() const { return m_identity; }

/*!
    Sets the pre-shared key to \a preSharedKey.
*/
void QCoapSecurityConfiguration::setPreSharedKey(const QByteArray &preSharedKey) { m_preSharedKey = preSharedKey; }

/*!
    Returns the pre-shared key.
*/
QByteArray QCoapSecurityConfiguration::preSharedKey() const { return m_preSharedKey; }

/*!
    Sets the cipher list, in the syntax of the TLS library, to \a cipherString.
*/
void QCoapSecurityConfiguration::setDefaultCipherString(const QString &cipherString) { m_cipherString = cipherString; }

/*!
    Returns the cipher list.
*/
QString QCoapSecurityConfiguration::defaultCipherString() const { return m_cipherString; }

#ifndef QT_NO_SSL
/*!
    Sets the certificates that the server's certificate is checked against to \a certificates.
*/
void QCoapSecurityConfiguration::setCaCertificates(const QList<QSslCertificate> &certificates) {
    m_caCertificates = certificates;
}

/*!
    Returns the certificates that the server's certificate is checked against.
*/
QList<QSslCertificate> QCoapSecurityConfiguration::caCertificates() const { return m_caCertificates; }

/*!
    Sets the client's certificate chain, its own certificate first, to \a localChain.
*/
void QCoapSecurityConfiguration::setLocalCertificateChain(const QList<QSslCertificate> &localChain) {
    m_localChain = localChain;
}

/*!
    Returns the client's certificate chain.
*/
QList<QSslCertificate> QCoapSecurityConfiguration::localCertificateChain() const { return m_localChain; }

#endif // QT_NO_SSL

/*!
    Sets the client's private key to \a key.
*/
void QCoapSecurityConfiguration::setPrivateKey(const QCoapPrivateKey &key) { m_privateKey = key; }

/*!
    Returns the client's private key.
*/
QCoapPrivateKey QCoapSecurityConfiguration::privateKey() const { return m_privateKey; }

#include "moc_qcoapnamespace.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qcoapoption.cpp"    // NOLINT(bugprone-suspicious-include): generated by ntmoc
