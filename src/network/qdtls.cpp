// MIT License - see LICENSE
#include <QtNetwork/qdtls.h>

#include "qdtls_p.h"
#include "qtlsbackend_p.h"

#include <QtCore/qrandom.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qudpsocket.h>

#include <algorithm>

namespace QtPrivate {

namespace Tls {

QByteArray dtlsCookie(const QByteArray &secret, int hash, const QByteArray &transportId) {
    if (secret.isEmpty())
        return QByteArray();
    QMessageAuthenticationCode code(static_cast<QCryptographicHash::Algorithm>(hash), secret);
    code.addData(transportId);
    return code.result();
}

} // namespace Tls

namespace Dtls {

namespace {

constexpr int RecordHeader = 13;    // type, version, epoch, sequence number, length
constexpr int HandshakeHeader = 12; // type, length, message sequence, fragment offset, fragment length
constexpr char Handshake = 22;
constexpr char ClientHelloType = 1;
constexpr char HelloVerifyRequestType = 3;

quint32 bigEndian(const QByteArray &data, qsizetype at, int bytes) {
    quint32 value = 0;
    for (int i = 0; i < bytes; ++i)
        value = (value << 8) | static_cast<quint8>(data.at(at + i));
    return value;
}

void appendBigEndian(QByteArray *out, quint32 value, int bytes) {
    for (int i = bytes - 1; i >= 0; --i)
        out->append(static_cast<char>((value >> (8 * i)) & 0xff));
}

} // namespace

bool parseClientHello(const QByteArray &datagram, ClientHello *hello) {
    if (datagram.size() < RecordHeader + HandshakeHeader || datagram.at(0) != Handshake)
        return false;
    // Version 254.x is DTLS; the epoch of an unencrypted hello is 0.
    if (static_cast<quint8>(datagram.at(1)) != 254 || bigEndian(datagram, 3, 2) != 0)
        return false;
    const quint32 recordLength = bigEndian(datagram, 11, 2);
    if (RecordHeader + static_cast<qsizetype>(recordLength) > datagram.size() || recordLength < HandshakeHeader)
        return false;
    const qsizetype h = RecordHeader;
    if (datagram.at(h) != ClientHelloType)
        return false;
    const quint32 length = bigEndian(datagram, h + 1, 3);
    const quint32 offset = bigEndian(datagram, h + 6, 3);
    const quint32 fragment = bigEndian(datagram, h + 9, 3);
    // Only a whole ClientHello in this record can be checked.
    if (offset != 0 || fragment != length || HandshakeHeader + length > recordLength)
        return false;
    qsizetype p = h + HandshakeHeader;
    const qsizetype end = p + static_cast<qsizetype>(length);
    p += 2 + 32; // client_version, random
    if (p + 1 > end)
        return false;
    p += 1 + static_cast<quint8>(datagram.at(p)); // session_id
    if (p + 1 > end)
        return false;
    const int cookieLength = static_cast<quint8>(datagram.at(p));
    if (p + 1 + cookieLength > end)
        return false;
    if (hello) {
        hello->recordSequence = datagram.mid(5, 6);
        hello->messageSequence = static_cast<quint16>(bigEndian(datagram, h + 4, 2));
        hello->cookie = datagram.mid(p + 1, cookieLength);
    }
    return true;
}

QByteArray helloVerifyRequest(const ClientHello &hello, const QByteArray &cookie) {
    QByteArray body;
    body.append(static_cast<char>(254)); // DTLS 1.0, which RFC 6347 recommends here whatever the version in use
    body.append(static_cast<char>(255));
    body.append(static_cast<char>(cookie.size()));
    body.append(cookie);

    QByteArray handshake;
    handshake.append(HelloVerifyRequestType);
    appendBigEndian(&handshake, static_cast<quint32>(body.size()), 3);
    appendBigEndian(&handshake, hello.messageSequence, 2);
    appendBigEndian(&handshake, 0, 3);
    appendBigEndian(&handshake, static_cast<quint32>(body.size()), 3);
    handshake.append(body);

    QByteArray record;
    record.append(Handshake);
    record.append(static_cast<char>(254));
    record.append(static_cast<char>(255));
    appendBigEndian(&record, 0, 2); // epoch
    // The record carries the sequence number of the ClientHello, so that the server keeps no state.
    record.append(hello.recordSequence.leftJustified(6, '\0', true));
    appendBigEndian(&record, static_cast<quint32>(handshake.size()), 2);
    record.append(handshake);
    return record;
}

QByteArray transportId(const QHostAddress &address, quint16 port) {
    QByteArray id;
    if (address.protocol() == QAbstractSocket::IPv4Protocol) {
        id = QByteArray(10, '\0') + QByteArray(2, static_cast<char>(0xff));
        appendBigEndian(&id, address.toIPv4Address(), 4);
    } else {
        const Q_IPV6ADDR bytes = address.toIPv6Address();
        for (int i = 0; i < 16; ++i)
            id.append(static_cast<char>(bytes[i]));
    }
    appendBigEndian(&id, port, 2);
    return id;
}

QByteArray defaultSecret() {
    // From the generator of the TLS library, which works wherever the handshake does: a Zephyr board can have
    // Mbed TLS's random numbers and no entropy driver for QRandomGenerator::system().
    static const QByteArray secret = [] {
        quint32 words[4];
        if (!Tls::randomBytes(words, sizeof words))
            QRandomGenerator::system()->fillRange(words);
        return QByteArray(reinterpret_cast<const char *>(words), sizeof words);
    }();
    return secret;
}

} // namespace Dtls
} // namespace QtPrivate

/*!
    \class QDtlsClientVerifier
    \brief The QDtlsClientVerifier class checks that a client of a DTLS server owns the address it sends from.
    \since 5.12

    A DTLS server answers each new client before the client has proved anything, and an attacker can send a
    ClientHello with someone else's address to make the server flood that address. RFC 6347 has the server answer
    a ClientHello with a HelloVerifyRequest that carries a cookie; the client must send its ClientHello again with
    that cookie, which only arrives if the address is the client's. The verifier does that without keeping any state
    per client: the cookie is a message authentication code of the address and port, made with a secret.

    A server reads every datagram from a client that it does not know yet with it, and starts a QDtls with the
    verified ClientHello:

    \code
    QDtlsClientVerifier verifier;
    connect(&socket, &QUdpSocket::readyRead, [&] {
        const QNetworkDatagram d = socket.receiveDatagram();
        if (verifier.verifyClient(&socket, d.data(), d.senderAddress(), quint16(d.senderPort()))) {
            auto *dtls = new QDtls(QSslSocket::SslServerMode);
            dtls->setDtlsConfiguration(serverConfiguration);
            dtls->setPeer(d.senderAddress(), quint16(d.senderPort()));
            dtls->doHandshake(&socket, verifier.verifiedHello());
        }
    });
    \endcode

    A QDtls of the server checks the cookie again with the same secret, so the two must have the same
    cookieGeneratorParameters(). They do unless one of them is changed: both start with a secret that is made at
    random once per process.

    \differences
    Only DTLS 1.2 ClientHellos are checked, and only one that fits in one record. The verifier needs no TLS library,
    so it does not use one.
    \enddifferences

    \sa QDtls, QSslConfiguration::setDtlsCookieVerificationEnabled()
*/

/*!
    \class QDtlsClientVerifier::GeneratorParameters
    \brief The GeneratorParameters struct holds the hash algorithm and the secret of DTLS cookies.
    \since 5.12

    \sa QDtlsClientVerifier::setCookieGeneratorParameters(), QDtls::setCookieGeneratorParameters()
*/

/*!
    \variable QDtlsClientVerifier::GeneratorParameters::hash

    The hash algorithm of the message authentication code.
*/

/*!
    \variable QDtlsClientVerifier::GeneratorParameters::secret

    The secret of the message authentication code.
*/

/*!
    Constructs parameters with QCryptographicHash::Sha1 and an empty secret.
*/
QDtlsClientVerifier::GeneratorParameters::GeneratorParameters() = default;

/*!
    Constructs parameters with the hash algorithm \a a and the secret \a s.
*/
QDtlsClientVerifier::GeneratorParameters::GeneratorParameters(QCryptographicHash::Algorithm a, const QByteArray &s)
    : hash(a), secret(s) {}

/*!
    Constructs a verifier with the given \a parent. Its cookies are made with QCryptographicHash::Sha1 and the
    secret of the process.
*/
QDtlsClientVerifier::QDtlsClientVerifier(QObject *parent)
    : QObject(parent), m_params(QCryptographicHash::Sha1, QtPrivate::Dtls::defaultSecret()) {}

/*!
    Destroys the verifier.
*/
QDtlsClientVerifier::~QDtlsClientVerifier() = default;

/*!
    Sets the hash algorithm and the secret of the cookies to \a params. Returns \c false, and changes nothing, if
    the secret is empty.

    Changing the secret makes every cookie sent before it invalid, so a server may change it from time to time.
    A QDtls of the server needs the same parameters.

    \sa cookieGeneratorParameters()
*/
bool QDtlsClientVerifier::setCookieGeneratorParameters(const GeneratorParameters &params) {
    if (params.secret.isEmpty()) {
        m_error = QDtlsError::InvalidInputParameters;
        m_errorString = QString("The secret of the cookies is empty");
        return false;
    }
    m_params = params;
    m_error = QDtlsError::NoError;
    m_errorString.clear();
    return true;
}

/*!
    Returns the hash algorithm and the secret of the cookies.

    \sa setCookieGeneratorParameters()
*/
QDtlsClientVerifier::GeneratorParameters QDtlsClientVerifier::cookieGeneratorParameters() const { return m_params; }

/*!
    Checks the ClientHello in \a dgram, which came from \a address and \a port. Returns \c true if it carries the
    cookie of that address: verifiedHello() then returns it, for QDtls::doHandshake(). Otherwise returns \c false and,
    if \a dgram is a ClientHello, sends a HelloVerifyRequest with the right cookie through \a socket.

    A datagram that is not a ClientHello is ignored, with the error QDtlsError::TlsNonFatalError.

    \sa verifiedHello()
*/
bool QDtlsClientVerifier::verifyClient(QUdpSocket *socket, const QByteArray &dgram, const QHostAddress &address,
                                       quint16 port) {
    m_verifiedHello.clear();
    m_error = QDtlsError::NoError;
    m_errorString.clear();
    if (!socket || dgram.isEmpty() || address.isNull() || port == 0) {
        m_error = QDtlsError::InvalidInputParameters;
        m_errorString = QString("A socket, a datagram and the address and port of its sender are needed");
        return false;
    }
    QtPrivate::Dtls::ClientHello hello;
    if (!QtPrivate::Dtls::parseClientHello(dgram, &hello)) {
        m_error = QDtlsError::TlsNonFatalError;
        m_errorString = QString("The datagram is not a ClientHello of DTLS");
        return false;
    }
    const QByteArray expected = QtPrivate::Tls::dtlsCookie(m_params.secret, static_cast<int>(m_params.hash),
                                                           QtPrivate::Dtls::transportId(address, port));
    if (expected.isEmpty() || expected.size() > 255) {
        m_error = QDtlsError::InvalidInputParameters;
        m_errorString = QString("The hash algorithm cannot make a cookie");
        return false;
    }
    if (!hello.cookie.isEmpty() && hello.cookie == expected) {
        m_verifiedHello = dgram;
        return true;
    }
    if (socket->writeDatagram(QtPrivate::Dtls::helloVerifyRequest(hello, expected), address, port) < 0) {
        m_error = QDtlsError::UnderlyingSocketError;
        m_errorString = socket->errorString();
    }
    return false;
}

/*!
    Returns the ClientHello that the last call of verifyClient() verified, or an empty array if it verified none.
*/
QByteArray QDtlsClientVerifier::verifiedHello() const { return m_verifiedHello; }

/*!
    Returns the error of the last call, or QDtlsError::NoError.

    \sa dtlsErrorString()
*/
QDtlsError QDtlsClientVerifier::dtlsError() const { return m_error; }

/*!
    Returns a description of the error of the last call, or an empty string.

    \sa dtlsError()
*/
QString QDtlsClientVerifier::dtlsErrorString() const { return m_errorString; }

struct QDtls::Private {
    QSslSocket::SslMode mode = QSslSocket::SslClientMode;
    QHostAddress address;
    quint16 port = 0;
    QString verificationName;
    quint16 mtu = 0;
    GeneratorParameters cookies{QCryptographicHash::Sha1, QtPrivate::Dtls::defaultSecret()};
    QSslConfiguration configuration = QSslConfiguration::defaultDtlsConfiguration();
    HandshakeState state = HandshakeNotStarted;
    std::unique_ptr<QtPrivate::Tls::Session> session;
    bool encrypted = false;
    QList<QSslError> errors;
    QList<QSslError> ignored;
    QDtlsError error = QDtlsError::NoError;
    QString errorString;
    QTimer timer;
};

/*!
    \class QDtls
    \brief The QDtls class encrypts the datagrams between two peers with DTLS.
    \since 5.12

    DTLS is TLS for datagrams: it secures UDP the way QSslSocket secures TCP, keeping each datagram whole. A QDtls
    is one connection with one peer. It does not own a socket: every call that sends something takes the QUdpSocket
    to send through, and the application reads the datagrams itself and hands those of this peer to it, during the
    handshake with doHandshake() and then with decryptDatagram():

    \code
    QUdpSocket socket;
    QDtls dtls(QSslSocket::SslClientMode);
    dtls.setPeer(serverAddress, 4433, "sensor.example");
    connect(&socket, &QUdpSocket::readyRead, [&] {
        const QByteArray d = socket.receiveDatagram().data();
        if (dtls.isConnectionEncrypted())
            handle(dtls.decryptDatagram(&socket, d));
        else
            dtls.doHandshake(&socket, d);
    });
    connect(&dtls, &QDtls::handshakeTimeout, [&] { dtls.handleTimeout(&socket); });
    dtls.doHandshake(&socket);
    \endcode

    Datagrams get lost. When a flight of the handshake goes unanswered, handshakeTimeout() is emitted, and
    handleTimeout() sends the flight again, waiting twice as long each time. Encrypted datagrams are not resent: as
    with plain UDP, the application deals with loss.

    A server reads the first datagram of each new client with a QDtlsClientVerifier, and gives the verified
    ClientHello to a new server-side QDtls with setPeer() set to the client. Without the verifier, a server-side
    QDtls answers a ClientHello that has no valid cookie with a HelloVerifyRequest itself, unless
    QSslConfiguration::setDtlsCookieVerificationEnabled() turned that off.

    \differences
    Only certificates are supported: there is no \c pskRequired() signal and no pre-shared keys. Only DTLS 1.2 is
    supported, so QSsl::DtlsV1_2OrLater gives DTLS 1.2 also with OpenSSL 4, which has DTLS 1.3. On Zephyr QDtls runs on
    Mbed TLS (\c CONFIG_NT_DTLS), whose client also takes a second HelloVerifyRequest, as from a server-side QDtls
    whose cookie secret differs from the verifier's, where OpenSSL's client stops. mtuHint() is the largest
    datagram that the handshake writes, and \c 0 stands for 1200 bytes. Datagrams are sent with
    QUdpSocket::writeDatagram() to the address of setPeer() also when the socket is connected. dtlsConfiguration()
    has the peer's certificates, cipher and protocol once the handshake has finished.
    \enddifferences

    When a call fails, dtlsError() returns one of the values of the enum \c QDtlsError, which QDtlsClientVerifier
    shares:

    \list
    \li \c NoError: no error.
    \li \c InvalidInputParameters: a parameter was not valid, such as a null socket or an empty secret.
    \li \c InvalidOperation: the call does not fit the state, such as writing before the handshake has finished.
    \li \c UnderlyingSocketError: the QUdpSocket could not send a datagram.
    \li \c RemoteClosedConnectionError: the peer closed the connection with a close_notify alert.
    \li \c PeerVerificationError: the certificate of the peer could not be verified.
    \li \c TlsInitializationError: the TLS library could not be set up with the configuration.
    \li \c TlsFatalError: the connection failed and cannot go on.
    \li \c TlsNonFatalError: a datagram was dropped, or could not be encrypted, and the connection goes on.
    \endlist

    \sa QDtlsClientVerifier, QSslConfiguration::defaultDtlsConfiguration(), QUdpSocket
*/

/*!
    \enum QDtls::HandshakeState

    Describes how far the handshake has come.

    \value HandshakeNotStarted Nothing has been sent, or the connection has ended.
    \value HandshakeInProgress The handshake has started and is waiting for the peer.
    \value PeerVerificationFailed The handshake has finished, but the peer's certificate could not be verified.
        Call ignoreVerificationErrors() and resumeHandshake() to go on, or abortHandshake().
    \value HandshakeComplete The connection is encrypted.
*/

/*!
    \typedef QDtls::GeneratorParameters

    The parameters of the cookies of a server, as QDtlsClientVerifier::GeneratorParameters.
*/

/*!
    \fn void QDtls::handshakeTimeout()

    This signal is emitted when a flight of the handshake has gone unanswered for its time. Call handleTimeout() to
    send it again.
*/

/*!
    Constructs a connection for the side \a mode, QSslSocket::SslClientMode or QSslSocket::SslServerMode, with the
    given \a parent. Its configuration is QSslConfiguration::defaultDtlsConfiguration().
*/
QDtls::QDtls(QSslSocket::SslMode mode, QObject *parent) : QObject(parent), d(std::make_unique<Private>()) {
    d->mode = mode == QSslSocket::SslServerMode ? QSslSocket::SslServerMode : QSslSocket::SslClientMode;
    d->timer.setSingleShot(true);
    connect(&d->timer, &QTimer::timeout, this, &QDtls::handshakeTimeout);
}

/*!
    Destroys the connection. Nothing is sent: call shutdown() first to tell the peer.
*/
QDtls::~QDtls() = default;

void QDtls::setError(QDtlsError error, const QString &text) {
    d->error = error;
    d->errorString = text;
}

void QDtls::clearError() { setError(QDtlsError::NoError, QString()); }

void QDtls::resetSession() {
    d->timer.stop();
    d->session.reset();
    d->encrypted = false;
    d->state = HandshakeNotStarted;
}

/*!
    Sets the peer to \a address and \a port, and the name that its certificate must have to \a verificationName.
    Without a name, a client checks the certificate against \a address. Returns \c false if the handshake has started
    or if \a address is null, broadcast or multicast.

    \sa peerAddress(), peerPort(), setPeerVerificationName()
*/
bool QDtls::setPeer(const QHostAddress &address, quint16 port, const QString &verificationName) {
    if (d->state != HandshakeNotStarted || d->encrypted) {
        setError(QDtlsError::InvalidOperation, QString("The peer cannot change once the handshake has started"));
        return false;
    }
    if (address.isNull() || address.isMulticast() || address == QHostAddress(QHostAddress::Broadcast)) {
        setError(QDtlsError::InvalidInputParameters, QString("The peer's address must be a unicast address"));
        return false;
    }
    clearError();
    d->address = address;
    d->port = port;
    d->verificationName = verificationName;
    return true;
}

/*!
    Sets the name that the certificate of the peer must have to \a name. Returns \c false if the handshake has
    started.

    \sa peerVerificationName(), setPeer()
*/
bool QDtls::setPeerVerificationName(const QString &name) {
    if (d->state != HandshakeNotStarted || d->encrypted) {
        setError(QDtlsError::InvalidOperation, QString("The name cannot change once the handshake has started"));
        return false;
    }
    clearError();
    d->verificationName = name;
    return true;
}

/*!
    Returns the address of the peer.

    \sa setPeer()
*/
QHostAddress QDtls::peerAddress() const { return d->address; }

/*!
    Returns the port of the peer.

    \sa setPeer()
*/
quint16 QDtls::peerPort() const { return d->port; }

/*!
    Returns the name that the certificate of the peer must have, or an empty string.

    \sa setPeerVerificationName()
*/
QString QDtls::peerVerificationName() const { return d->verificationName; }

/*!
    Returns the side of the connection, QSslSocket::SslClientMode or QSslSocket::SslServerMode.
*/
QSslSocket::SslMode QDtls::sslMode() const { return d->mode; }

/*!
    Sets the largest datagram that the handshake writes to \a mtuHint bytes; \c 0, the default, stands for 1200
    bytes, which fits the path of nearly any network. A handshake message that is larger is sent in fragments. It
    takes effect at the next handshake.

    \sa mtuHint()
*/
void QDtls::setMtuHint(quint16 mtuHint) { d->mtu = mtuHint; }

/*!
    Returns the hint of setMtuHint(), or \c 0.
*/
quint16 QDtls::mtuHint() const { return d->mtu; }

/*!
    Sets the hash algorithm and the secret of the cookies of a server to \a params; they must be those of the
    QDtlsClientVerifier that verified the client. Returns \c false if the secret is empty or the handshake has
    started.

    \sa cookieGeneratorParameters()
*/
bool QDtls::setCookieGeneratorParameters(const GeneratorParameters &params) {
    if (d->state != HandshakeNotStarted || d->encrypted) {
        setError(QDtlsError::InvalidOperation, QString("The cookies cannot change once the handshake has started"));
        return false;
    }
    if (params.secret.isEmpty()) {
        setError(QDtlsError::InvalidInputParameters, QString("The secret of the cookies is empty"));
        return false;
    }
    clearError();
    d->cookies = params;
    return true;
}

/*!
    Returns the hash algorithm and the secret of the cookies. Both start as those of a new QDtlsClientVerifier.

    \sa setCookieGeneratorParameters()
*/
QDtls::GeneratorParameters QDtls::cookieGeneratorParameters() const { return d->cookies; }

/*!
    Sets the configuration of the connection to \a configuration. Returns \c false if the handshake has started or
    if its protocol is not one of QSsl::DtlsV1_2, QSsl::DtlsV1_2OrLater, QSsl::SecureProtocols and
    QSsl::AnyProtocol.

    \sa dtlsConfiguration()
*/
bool QDtls::setDtlsConfiguration(const QSslConfiguration &configuration) {
    if (d->state != HandshakeNotStarted || d->encrypted) {
        setError(QDtlsError::InvalidOperation,
                 QString("The configuration cannot change once the handshake has started"));
        return false;
    }
    switch (configuration.protocol()) {
    case QSsl::DtlsV1_2:
    case QSsl::DtlsV1_2OrLater:
    case QSsl::SecureProtocols:
    case QSsl::AnyProtocol:
        break;
    default:
        setError(QDtlsError::InvalidInputParameters, QString("The protocol is not a version of DTLS"));
        return false;
    }
    clearError();
    d->configuration = configuration;
    return true;
}

/*!
    Returns the configuration of the connection. Once the handshake has finished, it also has the certificates of
    the peer, the cipher and the protocol.

    \sa setDtlsConfiguration()
*/
QSslConfiguration QDtls::dtlsConfiguration() const { return d->configuration; }

/*!
    Returns how far the handshake has come.
*/
QDtls::HandshakeState QDtls::handshakeState() const { return d->state; }

bool QDtls::sendPending(QUdpSocket *socket) {
    if (!d->session)
        return true;
    const QList<QByteArray> datagrams = d->session->takeDatagrams();
    for (const QByteArray &datagram : datagrams) {
        if (socket->writeDatagram(datagram, d->address, d->port) < 0) {
            setError(QDtlsError::UnderlyingSocketError, socket->errorString());
            return false;
        }
    }
    return true;
}

void QDtls::armTimer() {
    const qint64 wait = d->session ? d->session->retransmitTimeout() : -1;
    if (wait < 0 || d->state != HandshakeInProgress) {
        d->timer.stop();
        return;
    }
    d->timer.start(static_cast<int>(std::clamp<qint64>(wait, 1, 60 * 60 * 1000)));
}

/*!
    Starts the handshake, or goes on with it, through \a socket. A client starts it with an empty \a dgram. A server
    starts it with the ClientHello of the peer, usually QDtlsClientVerifier::verifiedHello(). Then every datagram
    from the peer goes to this function until handshakeState() is HandshakeComplete.

    Returns \c false if something failed; dtlsError() says what. A failed handshake goes back to
    HandshakeNotStarted, except when the peer's certificate is the problem: handshakeState() is then
    PeerVerificationFailed.

    \sa handshakeState(), resumeHandshake(), handleTimeout()
*/
bool QDtls::doHandshake(QUdpSocket *socket, const QByteArray &dgram) {
    if (!socket) {
        setError(QDtlsError::InvalidInputParameters, QString("The socket is null"));
        return false;
    }
    switch (d->state) {
    case HandshakeNotStarted:
        return startHandshake(socket, dgram);
    case HandshakeInProgress:
        if (dgram.isEmpty()) {
            setError(QDtlsError::InvalidInputParameters, QString("The datagram is empty"));
            return false;
        }
        clearError();
        d->session->feed(dgram.constData(), dgram.size());
        return continueHandshake(socket);
    case PeerVerificationFailed:
        setError(QDtlsError::InvalidOperation,
                 QString("The peer could not be verified: call resumeHandshake() or abortHandshake()"));
        return false;
    case HandshakeComplete:
        break;
    }
    setError(QDtlsError::InvalidOperation, QString("The handshake has already finished"));
    return false;
}

bool QDtls::startHandshake(QUdpSocket *socket, const QByteArray &dgram) {
    const bool server = d->mode == QSslSocket::SslServerMode;
    if (d->address.isNull()) {
        setError(QDtlsError::InvalidOperation, QString("The peer is not set: call setPeer() first"));
        return false;
    }
    if (server == dgram.isEmpty()) {
        setError(QDtlsError::InvalidInputParameters,
                 server ? QString("A server starts the handshake with the ClientHello of the peer")
                        : QString("A client starts the handshake with no datagram"));
        return false;
    }
    const QSslConfiguration &config = d->configuration;
    if (server && (config.localCertificate().isNull() || config.privateKey().isNull())) {
        setError(QDtlsError::TlsInitializationError, QString("A server needs a certificate and its private key"));
        return false;
    }
    QSslSocket::PeerVerifyMode verify = config.peerVerifyMode();
    if (verify == QSslSocket::AutoVerifyPeer)
        verify = server ? QSslSocket::VerifyNone : QSslSocket::VerifyPeer;

    QtPrivate::Tls::SessionSetup setup;
    setup.server = server;
    setup.protocol = config.protocol();
    setup.verify = verify;
    setup.verifyDepth = config.peerVerifyDepth();
    if (!server)
        setup.peerName = d->verificationName.isEmpty() ? d->address.toString() : d->verificationName;
    setup.localChain = config.localCertificateChain();
    setup.privateKey = config.privateKey().toDer();
    setup.caCertificates = config.caCertificates();
    setup.systemCaCertificates = config.usesSystemCaCertificates();
    setup.ciphersSet = config.m_ciphersSet;
    setup.ciphers = config.m_ciphers;
    setup.nextProtocols = config.allowedNextProtocols();
    setup.backendOptions = config.m_backend;
    setup.datagram = true;
    setup.mtu = d->mtu;
    setup.cookieExchange = server && config.dtlsCookieVerificationEnabled();
    setup.cookieSecret = d->cookies.secret;
    setup.cookieHash = static_cast<int>(d->cookies.hash);
    setup.transportId = QtPrivate::Dtls::transportId(d->address, d->port);

    QAbstractSocket::SocketError socketError = QAbstractSocket::SslInternalError;
    QString text;
    d->session = QtPrivate::Tls::createSession(setup, &socketError, &text);
    if (!d->session) {
        setError(QDtlsError::TlsInitializationError, text);
        return false;
    }
    clearError();
    d->errors.clear();
    d->configuration.m_peerChain.clear();
    d->configuration.m_cipher = QSslCipher();
    d->configuration.m_sessionProtocol = QSsl::UnknownProtocol;
    d->configuration.m_negotiatedAlpn.clear();
    d->state = HandshakeInProgress;
    if (server)
        d->session->feed(dgram.constData(), dgram.size());
    return continueHandshake(socket);
}

bool QDtls::continueHandshake(QUdpSocket *socket) {
    using QtPrivate::Tls::Session;
    QString text;
    const Session::Status status = d->session->handshake(&text);
    const bool sent = sendPending(socket);
    if (status == Session::Failed) {
        resetSession();
        setError(QDtlsError::TlsFatalError, text);
        return false;
    }
    if (!sent) {
        armTimer(); // the flight is sent again on the timeout
        return false;
    }
    if (status == Session::Done)
        return finishHandshake();
    armTimer();
    return true;
}

bool QDtls::finishHandshake() {
    d->timer.stop();
    QSslConfiguration &config = d->configuration;
    QSslSocket::PeerVerifyMode verify = config.peerVerifyMode();
    if (verify == QSslSocket::AutoVerifyPeer)
        verify = d->mode == QSslSocket::SslClientMode ? QSslSocket::VerifyPeer : QSslSocket::VerifyNone;

    const QList<QSslCertificate> chain = d->session->peerChain();
    config.m_peerChain = chain;
    config.m_sessionProtocol = d->session->protocol();
    config.m_cipher = d->session->cipher();
    config.m_negotiatedAlpn = d->session->nextProtocol();

    QList<QSslError> errors;
    if (verify == QSslSocket::VerifyPeer) {
        errors = d->session->verifyErrors();
        if (chain.isEmpty())
            errors.append(QSslError(QSslError::NoPeerCertificate));
    }
    d->errors = errors;
    const bool accepted =
        std::all_of(errors.cbegin(), errors.cend(), [this](const QSslError &e) { return d->ignored.contains(e); });
    if (!accepted) {
        d->state = PeerVerificationFailed;
        setError(QDtlsError::PeerVerificationError, errors.first().errorString());
        return false;
    }
    d->state = HandshakeComplete;
    d->encrypted = true;
    return true;
}

/*!
    Sends the last flight of the handshake again through \a socket, after handshakeTimeout(). Returns \c false if no
    handshake is in progress, or if the peer stayed silent too long: the handshake then fails.

    \sa handshakeTimeout()
*/
bool QDtls::handleTimeout(QUdpSocket *socket) {
    if (!socket) {
        setError(QDtlsError::InvalidInputParameters, QString("The socket is null"));
        return false;
    }
    if (d->state != HandshakeInProgress) {
        setError(QDtlsError::InvalidOperation, QString("No handshake is in progress"));
        return false;
    }
    clearError();
    QString text;
    if (d->session->handleTimeout(&text) == QtPrivate::Tls::Session::Failed) {
        resetSession();
        setError(QDtlsError::TlsFatalError, text);
        return false;
    }
    const bool sent = sendPending(socket);
    armTimer();
    return sent;
}

/*!
    Goes on with a handshake whose peer could not be verified, after ignoreVerificationErrors() was called with the
    errors of peerVerificationErrors(). Returns \c true if the connection is now encrypted. \a socket is not used.

    \sa abortHandshake(), PeerVerificationFailed
*/
bool QDtls::resumeHandshake(QUdpSocket *socket) {
    if (!socket) {
        setError(QDtlsError::InvalidInputParameters, QString("The socket is null"));
        return false;
    }
    if (d->state != PeerVerificationFailed) {
        setError(QDtlsError::InvalidOperation, QString("The handshake is not waiting for verification errors"));
        return false;
    }
    const bool accepted = std::all_of(d->errors.cbegin(), d->errors.cend(),
                                      [this](const QSslError &e) { return d->ignored.contains(e); });
    if (!accepted) {
        setError(QDtlsError::PeerVerificationError, d->errors.first().errorString());
        return false;
    }
    clearError();
    d->state = HandshakeComplete;
    d->encrypted = true;
    return true;
}

/*!
    Stops a handshake that is in progress or waiting after PeerVerificationFailed. A handshake that had finished
    tells the peer through \a socket. Returns \c false if there is no such handshake.

    \sa resumeHandshake()
*/
bool QDtls::abortHandshake(QUdpSocket *socket) {
    if (!socket) {
        setError(QDtlsError::InvalidInputParameters, QString("The socket is null"));
        return false;
    }
    if (d->state != HandshakeInProgress && d->state != PeerVerificationFailed) {
        setError(QDtlsError::InvalidOperation, QString("No handshake is in progress"));
        return false;
    }
    clearError();
    if (d->state == PeerVerificationFailed) {
        d->session->shutdown();
        sendPending(socket);
    }
    resetSession();
    return true;
}

/*!
    Ends the encrypted connection: sends the close_notify alert through \a socket and returns to
    HandshakeNotStarted. Returns \c false if the connection is not encrypted or the alert could not be sent.

    \sa isConnectionEncrypted()
*/
bool QDtls::shutdown(QUdpSocket *socket) {
    if (!socket) {
        setError(QDtlsError::InvalidInputParameters, QString("The socket is null"));
        return false;
    }
    if (!d->encrypted) {
        setError(QDtlsError::InvalidOperation, QString("The connection is not encrypted"));
        return false;
    }
    clearError();
    d->session->shutdown();
    const bool sent = sendPending(socket);
    resetSession();
    return sent;
}

/*!
    Returns \c true if the handshake has finished and the connection is encrypted.
*/
bool QDtls::isConnectionEncrypted() const { return d->encrypted; }

/*!
    Returns the cipher of the connection, or a null cipher before the handshake has finished.

    \sa sessionProtocol()
*/
QSslCipher QDtls::sessionCipher() const { return d->configuration.sessionCipher(); }

/*!
    Returns the protocol of the connection, such as QSsl::DtlsV1_2, or QSsl::UnknownProtocol before the handshake
    has finished.

    \sa sessionCipher()
*/
QSsl::SslProtocol QDtls::sessionProtocol() const { return d->configuration.sessionProtocol(); }

/*!
    Encrypts \a dgram and sends it to the peer through \a socket, as one datagram. Returns the number of bytes that
    the socket sent, or -1 if the connection is not encrypted or sending failed.

    \sa decryptDatagram()
*/
qint64 QDtls::writeDatagramEncrypted(QUdpSocket *socket, const QByteArray &dgram) {
    if (!socket) {
        setError(QDtlsError::InvalidInputParameters, QString("The socket is null"));
        return -1;
    }
    if (!d->encrypted) {
        setError(QDtlsError::InvalidOperation, QString("The connection is not encrypted"));
        return -1;
    }
    clearError();
    QString text;
    if (d->session->write(dgram.constData(), dgram.size(), &text) != dgram.size()) {
        d->session->takeDatagrams(); // nothing half written goes out
        setError(QDtlsError::TlsNonFatalError, text);
        return -1;
    }
    qint64 total = 0;
    const QList<QByteArray> datagrams = d->session->takeDatagrams();
    for (const QByteArray &datagram : datagrams) {
        const qint64 n = socket->writeDatagram(datagram, d->address, d->port);
        if (n < 0) {
            setError(QDtlsError::UnderlyingSocketError, socket->errorString());
            return -1;
        }
        total += n;
    }
    return total;
}

/*!
    Decrypts \a dgram, a datagram from the peer, and returns what it carries; a datagram that does not decrypt, such
    as one that was forged or replayed, gives an empty array. What the connection must answer, such as a flight of
    the handshake that the peer did not get, is sent through \a socket.

    When the peer has closed the connection, the error is QDtlsError::RemoteClosedConnectionError and the connection
    is no longer encrypted.

    \sa writeDatagramEncrypted()
*/
QByteArray QDtls::decryptDatagram(QUdpSocket *socket, const QByteArray &dgram) {
    if (!socket) {
        setError(QDtlsError::InvalidInputParameters, QString("The socket is null"));
        return QByteArray();
    }
    if (!d->encrypted) {
        setError(QDtlsError::InvalidOperation, QString("The connection is not encrypted"));
        return QByteArray();
    }
    clearError();
    if (dgram.isEmpty())
        return QByteArray();
    using QtPrivate::Tls::Session;
    d->session->feed(dgram.constData(), dgram.size());
    QByteArray plain;
    QString text;
    const Session::Status status = d->session->read(&plain, &text);
    sendPending(socket);
    if (status == Session::Closed) {
        resetSession();
        setError(QDtlsError::RemoteClosedConnectionError, QString("The peer has closed the DTLS connection"));
    } else if (status == Session::Failed) {
        resetSession();
        setError(QDtlsError::TlsFatalError, text);
    }
    return plain;
}

/*!
    Returns the error of the last call, or QDtlsError::NoError.

    \sa dtlsErrorString()
*/
QDtlsError QDtls::dtlsError() const { return d->error; }

/*!
    Returns a description of the error of the last call, or an empty string.

    \sa dtlsError()
*/
QString QDtls::dtlsErrorString() const { return d->errorString; }

/*!
    Returns the problems found with the peer's certificate in the last handshake.

    \sa ignoreVerificationErrors()
*/
QList<QSslError> QDtls::peerVerificationErrors() const { return d->errors; }

/*!
    Lets the handshake accept a peer whose certificate has the problems in \a errorsToIgnore, and only those. Call
    it before doHandshake() for problems that are known in advance, or after PeerVerificationFailed with
    peerVerificationErrors(), followed by resumeHandshake().

    \sa peerVerificationErrors(), resumeHandshake()
*/
void QDtls::ignoreVerificationErrors(const QList<QSslError> &errorsToIgnore) { d->ignored = errorsToIgnore; }

#include "moc_qdtls.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
