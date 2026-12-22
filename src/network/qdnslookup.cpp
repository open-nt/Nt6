// MIT License - see LICENSE
#include <QtCore/qfile.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrandom.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtCore/qtimer.h>
#include <QtCore/qurl.h>
#include <QtNetwork/qdnslookup.h>
#include <QtNetwork/qnetworkdatagram.h>
#include <QtNetwork/qtcpsocket.h>
#include <QtNetwork/qudpsocket.h>

#ifndef QT_NO_SSL
#include <QtNetwork/qsslsocket.h>
#endif

#include <algorithm>

namespace {

constexpr int kHeaderSize = 12;
constexpr quint16 kFlagResponse = 0x8000;
constexpr quint16 kFlagTruncated = 0x0200;
constexpr quint16 kFlagRecursionDesired = 0x0100;
constexpr quint16 kFlagAuthenticData = 0x0020;
constexpr quint16 kClassIn = 1;

struct ResolverConfig {
    QList<QHostAddress> servers;
    int timeoutMs = 5000;
    int attempts = 2;
};

void applyOptions(const QString &options, ResolverConfig *config) {
    for (const QString &option : options.split(QChar(u' '), Qt::SkipEmptyParts)) {
        bool ok = false;
        if (option.startsWith(QStringLiteral("timeout:"))) {
            const int seconds = option.mid(8).toInt(&ok);
            if (ok)
                config->timeoutMs = qBound(1, seconds, 30) * 1000;
        } else if (option.startsWith(QStringLiteral("attempts:"))) {
            const int attempts = option.mid(9).toInt(&ok);
            if (ok)
                config->attempts = qBound(1, attempts, 5);
        }
    }
}

// The name servers and options of /etc/resolv.conf, with the options of the RES_OPTIONS environment variable on
// top, as the C library reads them.
ResolverConfig readResolverConfig() {
    ResolverConfig config;
    QFile file(QStringLiteral("/etc/resolv.conf"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QList<QByteArray> lines = file.readAll().split('\n');
        for (QByteArray line : lines) {
            const qsizetype comment = qMax(line.indexOf('#'), line.indexOf(';'));
            if (comment >= 0)
                line = line.left(comment);
            const QList<QByteArray> words = line.simplified().split(' ');
            if (words.size() >= 2 && words.at(0) == "nameserver" && config.servers.size() < 3) {
                const QHostAddress address(QString::fromLatin1(words.at(1)));
                if (!address.isNull())
                    config.servers.append(address);
            } else if (words.size() >= 2 && words.at(0) == "options") {
                applyOptions(QString::fromLatin1(line.simplified().mid(8)), &config);
            }
        }
    }
    applyOptions(qEnvironmentVariable("RES_OPTIONS"), &config);
    return config;
}

void putUint16(QByteArray *out, quint16 v) {
    out->append(char(v >> 8));
    out->append(char(v & 0xff));
}

quint16 getUint16(const QByteArray &m, qsizetype at) {
    return quint16((quint16(quint8(m.at(at))) << 8) | quint8(m.at(at + 1)));
}

quint32 getUint32(const QByteArray &m, qsizetype at) {
    return (quint32(getUint16(m, at)) << 16) | getUint16(m, at + 2);
}

// Encodes `name` as a sequence of labels; false if it is not a valid domain name.
bool encodeName(const QString &name, QByteArray *out) {
    QString text = name;
    if (text.endsWith(QChar(u'.')))
        text.chop(1);
    if (text.isEmpty())
        return name == QStringLiteral(".") ? (out->append('\0'), true) : false;
    const QByteArray ace = QUrl::toAce(text);
    if (ace.isEmpty() || ace.size() > 253)
        return false;
    for (const QByteArray &label : ace.split('.')) {
        if (label.isEmpty() || label.size() > 63)
            return false;
        out->append(char(label.size()));
        out->append(label);
    }
    out->append('\0');
    return true;
}

// Reads a possibly compressed name at `*pos` and moves `*pos` past it; false if the message is malformed.
bool decodeName(const QByteArray &m, qsizetype *pos, QString *name) {
    QByteArray result;
    qsizetype at = *pos;
    qsizetype end = -1;
    int jumps = 0;
    for (;;) {
        if (at >= m.size())
            return false;
        const auto length = quint8(m.at(at));
        if ((length & 0xC0) == 0xC0) {
            if (at + 1 >= m.size() || ++jumps > 64)
                return false;
            if (end < 0)
                end = at + 2;
            at = qsizetype(((length & 0x3F) << 8) | quint8(m.at(at + 1)));
            continue;
        }
        if (length & 0xC0)
            return false;
        if (length == 0) {
            if (end < 0)
                end = at + 1;
            break;
        }
        if (at + 1 + length > m.size())
            return false;
        if (!result.isEmpty())
            result.append('.');
        result.append(m.constData() + at + 1, length);
        if (result.size() > 255)
            return false;
        at += 1 + length;
    }
    *pos = end;
    *name = QUrl::fromAce(result);
    if (name->isEmpty() && !result.isEmpty())
        *name = QString::fromLatin1(result);
    return true;
}

template <typename Record> void shuffleEqual(QList<Record> *records, quint16 (Record::*key)() const) {
    std::stable_sort(records->begin(), records->end(),
                     [key](const Record &a, const Record &b) { return (a.*key)() < (b.*key)(); });
    qsizetype start = 0;
    while (start < records->size()) {
        qsizetype stop = start + 1;
        while (stop < records->size() && ((*records)[stop].*key)() == ((*records)[start].*key)())
            ++stop;
        for (qsizetype i = stop - 1; i > start; --i) {
            const auto j = start + qsizetype(QRandomGenerator::global()->bounded(quint32(i - start + 1)));
            std::swap((*records)[i], (*records)[j]);
        }
        start = stop;
    }
}

// Orders service records as RFC 2782 asks: by priority, and within a priority at random weighted by weight.
void orderServices(QList<QDnsServiceRecord> *records) {
    std::stable_sort(records->begin(), records->end(), [](const QDnsServiceRecord &a, const QDnsServiceRecord &b) {
        return a.priority() < b.priority();
    });
    QList<QDnsServiceRecord> ordered;
    qsizetype start = 0;
    while (start < records->size()) {
        qsizetype stop = start + 1;
        while (stop < records->size() && records->at(stop).priority() == records->at(start).priority())
            ++stop;
        QList<QDnsServiceRecord> group = records->mid(start, stop - start);
        while (!group.isEmpty()) {
            quint32 total = 0;
            for (const QDnsServiceRecord &r : std::as_const(group))
                total += r.weight();
            qsizetype pick = 0;
            if (total > 0) {
                const quint32 target = QRandomGenerator::global()->bounded(total + 1);
                quint32 running = 0;
                for (qsizetype i = 0; i < group.size(); ++i) {
                    running += group.at(i).weight();
                    if (running >= target && (group.at(i).weight() > 0 || target == 0)) {
                        pick = i;
                        break;
                    }
                }
            }
            ordered.append(group.takeAt(pick));
        }
        start = stop;
    }
    *records = ordered;
}

} // namespace

namespace QtPrivate {

// One lookup in progress: sends the query to each name server in turn, over UDP and then TCP if the answer was
// truncated, or over TLS.
class DnsQuery : public QObject {
public:
    DnsQuery(QDnsLookup *lookup, const QByteArray &query, quint16 id, const QList<QHostAddress> &servers, quint16 port,
             bool tls, int timeoutMs, int attempts)
        : QObject(lookup), m_lookup(lookup), m_query(query), m_id(id), m_servers(servers), m_port(port), m_tls(tls),
          m_timeoutMs(timeoutMs), m_tries(qsizetype(attempts) * servers.size()) {
        m_timer.setSingleShot(true);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { next(); });
    }

    void start() { send(); }

private:
    QHostAddress server() const { return m_servers.at(m_index % m_servers.size()); }

    void send() {
        dropSockets();
        if (m_index >= m_tries) {
            m_lookup->done(m_lastError, m_lastText);
            return;
        }
        m_timer.start(m_timeoutMs);
        if (m_tls || m_overTcp) {
            sendStream();
            return;
        }
        m_udp = new QUdpSocket(this);
        const QHostAddress address = server();
        const bool v6 = address.protocol() == QAbstractSocket::IPv6Protocol;
        if (!m_udp->bind(v6 ? QHostAddress(QHostAddress::AnyIPv6) : QHostAddress(QHostAddress::AnyIPv4), 0)) {
            fail(QDnsLookup::ResolverError, m_udp->errorString());
            return;
        }
        QObject::connect(m_udp, &QIODevice::readyRead, this, [this] { readUdp(); });
        if (m_udp->writeDatagram(m_query, address, m_port) != m_query.size())
            fail(QDnsLookup::ResolverError, m_udp->errorString());
    }

    void sendStream() {
#ifndef QT_NO_SSL
        if (m_tls) {
            auto *secure = new QSslSocket(this);
            secure->setPeerVerifyName(server().toString());
            m_stream = secure;
        } else
#endif
        {
            m_stream = new QTcpSocket(this);
        }
        QObject::connect(m_stream, &QIODevice::readyRead, this, [this] { readStream(); });
        QObject::connect(m_stream, &QAbstractSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
            fail(QDnsLookup::ResolverError, m_stream->errorString());
        });
        QByteArray framed;
        putUint16(&framed, quint16(m_query.size()));
        framed += m_query;
#ifndef QT_NO_SSL
        if (m_tls) {
            auto *secure = static_cast<QSslSocket *>(m_stream);
            QObject::connect(secure, &QSslSocket::encrypted, this, [this, framed] { m_stream->write(framed); });
            QObject::connect(secure, &QSslSocket::sslErrors, this, [this](const QList<QSslError> &) {
                fail(QDnsLookup::ResolverError, m_stream->errorString());
            });
            QObject::connect(secure, &QAbstractSocket::connected, this, [secure] { secure->startClientEncryption(); });
        } else
#endif
        {
            QObject::connect(m_stream, &QAbstractSocket::connected, this, [this, framed] { m_stream->write(framed); });
        }
        m_stream->connectToHost(server(), m_port);
    }

    void readUdp() {
        while (m_udp && m_udp->hasPendingDatagrams()) {
            const QNetworkDatagram datagram = m_udp->receiveDatagram();
            if (!QHostAddress(datagram.senderAddress()).isEqual(server(), QHostAddress::ConvertV4MappedToIPv4) ||
                datagram.senderPort() != m_port)
                continue; // not from the server asked
            const QByteArray reply = datagram.data();
            if (reply.size() < kHeaderSize || getUint16(reply, 0) != m_id)
                continue;
            if (getUint16(reply, 2) & kFlagTruncated) {
                m_overTcp = true;
                m_timer.stop();
                QTimer::singleShot(0, this, [this] { send(); });
                return;
            }
            answer(reply);
            return;
        }
    }

    void readStream() {
        m_in += m_stream->readAll();
        if (m_in.size() < 2)
            return;
        const quint16 length = getUint16(m_in, 0);
        if (m_in.size() < 2 + length)
            return;
        answer(m_in.mid(2, length));
    }

    void answer(const QByteArray &reply) {
        m_timer.stop();
        QDnsLookup::Error error = QDnsLookup::NoError;
        QString text;
        QDnsLookup *lookup = m_lookup;
        const bool ok = lookup->parseReply(reply, m_id, &error, &text);
        if (!ok && (error == QDnsLookup::ServerFailureError || error == QDnsLookup::ServerRefusedError) &&
            m_index + 1 < m_tries && m_servers.size() > 1) {
            m_lastError = error;
            m_lastText = text;
            next(); // another server may answer
            return;
        }
        lookup->done(error, text);
    }

    void fail(QDnsLookup::Error error, const QString &text) {
        m_lastError = error;
        m_lastText = text;
        m_timer.stop();
        QTimer::singleShot(0, this, [this] { next(); });
    }

    void next() {
        if (m_lastError == QDnsLookup::NoError) {
            m_lastError = QDnsLookup::TimeoutError;
            m_lastText = QStringLiteral("Request timed out");
        }
        ++m_index;
        send();
    }

    void dropSockets() {
        if (m_udp) {
            m_udp->disconnect(this);
            m_udp->deleteLater();
            m_udp = nullptr;
        }
        if (m_stream) {
            m_stream->disconnect(this);
            m_stream->abort();
            m_stream->deleteLater();
            m_stream = nullptr;
        }
        m_in.clear();
    }

    QDnsLookup *m_lookup;
    QByteArray m_query;
    quint16 m_id;
    QList<QHostAddress> m_servers;
    quint16 m_port;
    bool m_tls;
    bool m_overTcp = false;
    int m_timeoutMs;
    qsizetype m_tries;
    qsizetype m_index = 0;
    QTimer m_timer;
    QUdpSocket *m_udp = nullptr;
    QTcpSocket *m_stream = nullptr;
    QByteArray m_in;
    QDnsLookup::Error m_lastError = QDnsLookup::NoError;
    QString m_lastText;
};

} // namespace QtPrivate

/*!
    \class QDnsDomainNameRecord
    \brief The QDnsDomainNameRecord class holds a DNS record that names a domain: CNAME, NS or PTR.

    \differences
    The class is not implicitly shared.
    \enddifferences

    \sa QDnsLookup
*/

/*!
    \fn QDnsDomainNameRecord::QDnsDomainNameRecord()
    Constructs an empty record.
*/

/*!
    \class QDnsHostAddressRecord
    \brief The QDnsHostAddressRecord class holds a DNS address record: A or AAAA.

    \differences
    The class is not implicitly shared.
    \enddifferences

    \sa QDnsLookup
*/

/*!
    \fn QDnsHostAddressRecord::QDnsHostAddressRecord()
    Constructs an empty record.
*/

/*!
    \class QDnsMailExchangeRecord
    \brief The QDnsMailExchangeRecord class holds a DNS MX record.

    \differences
    The class is not implicitly shared.
    \enddifferences

    \sa QDnsLookup
*/

/*!
    \fn QDnsMailExchangeRecord::QDnsMailExchangeRecord()
    Constructs an empty record.
*/

/*!
    \class QDnsServiceRecord
    \brief The QDnsServiceRecord class holds a DNS SRV record.

    \differences
    The class is not implicitly shared.
    \enddifferences

    \sa QDnsLookup
*/

/*!
    \fn QDnsServiceRecord::QDnsServiceRecord()
    Constructs an empty record.
*/

/*!
    \class QDnsTextRecord
    \brief The QDnsTextRecord class holds a DNS TXT record.

    \differences
    The class is not implicitly shared.
    \enddifferences

    \sa QDnsLookup
*/

/*!
    \fn QDnsTextRecord::QDnsTextRecord()
    Constructs an empty record.
*/

/*!
    \class QDnsTlsAssociationRecord
    \brief The QDnsTlsAssociationRecord class holds a DNS TLSA record (DANE, RFC 6698).

    A TLSA record says which certificate a TLS server at a port of a host may present. Trust it only if the lookup
    was authenticated: see QDnsLookup::isAuthenticData().

    \differences
    The class is not implicitly shared.
    \enddifferences

    \sa QDnsLookup
*/

/*!
    \fn QDnsTlsAssociationRecord::QDnsTlsAssociationRecord()
    Constructs an empty record.
*/

/*!
    \enum QDnsTlsAssociationRecord::CertificateUsage

    How the certificate data of the record is used. The second names are those of RFC 7218.

    \value CertificateAuthorityConstrait The data names a certificate authority that must be in the chain, which
           must also be valid by the usual rules.
    \value ServiceCertificateConstraint The data names the server's certificate, which must also be valid by the
           usual rules.
    \value TrustAnchorAssertion The data names the trust anchor of the chain.
    \value DomainIssuedCertificate The data names the server's certificate, which needs no other validation.
    \value PrivateUse A private use.
    \value PKIX_TA Same as CertificateAuthorityConstrait.
    \value PKIX_EE Same as ServiceCertificateConstraint.
    \value DANE_TA Same as TrustAnchorAssertion.
    \value DANE_EE Same as DomainIssuedCertificate.
    \value PrivCert Same as PrivateUse.
*/

/*!
    \enum QDnsTlsAssociationRecord::Selector

    Which part of the certificate the data matches.

    \value FullCertificate The whole certificate.
    \value SubjectPublicKeyInfo Its public key.
    \value PrivateUse A private use.
    \value Cert Same as FullCertificate.
    \value SPKI Same as SubjectPublicKeyInfo.
    \value PrivSel Same as PrivateUse.
*/

/*!
    \enum QDnsTlsAssociationRecord::MatchingType

    How the data is compared with the selected part of the certificate.

    \value Exact The data is that part itself.
    \value Sha256 The data is its SHA-256 hash.
    \value Sha512 The data is its SHA-512 hash.
    \value PrivateUse A private use.
    \value PrivMatch Same as PrivateUse.
*/

/*!
    \class QDnsLookup
    \brief The QDnsLookup class looks up DNS records.

    Use it for the records that QHostInfo does not give: mail exchanges, services, text records and more. Set the
    type and the name, call lookup(), and read the records when finished() is emitted:

    \code
    auto *dns = new QDnsLookup(QDnsLookup::SRV, "_xmpp-client._tcp.example.com", this);
    connect(dns, &QDnsLookup::finished, this, [dns] {
        if (dns->error() == QDnsLookup::NoError) {
            for (const QDnsServiceRecord &record : dns->serviceRecords())
                qDebug() << record.target() << record.port();
        }
        dns->deleteLater();
    });
    dns->lookup();
    \endcode

    The query goes to the name server set with setNameserver(), or else to the name servers of
    \c /etc/resolv.conf, with its \c timeout and \c attempts options and those of the \c RES_OPTIONS environment
    variable. A truncated answer is asked for again over TCP. Mail exchange records come sorted by preference and
    service records by priority and weight, as RFC 2782 asks.

    \differences
    Nt sends the DNS queries itself rather than through the C library, so the search domains of
    \c /etc/resolv.conf are not used and names are looked up as given. Without a name server set, a system without
    \c /etc/resolv.conf (such as Zephyr) fails with ResolverError. There are no bindable properties.
    \enddifferences

    \sa QHostInfo
*/

/*!
    \enum QDnsLookup::Error

    What went wrong with a lookup.

    \value NoError The lookup succeeded.
    \value ResolverError No name server could be reached or none is known.
    \value OperationCancelledError abort() was called.
    \value InvalidRequestError The name is not a valid domain name, or the server could not read the query.
    \value InvalidReplyError The answer could not be read.
    \value ServerFailureError The server failed to answer.
    \value ServerRefusedError The server refused to answer.
    \value NotFoundError The name does not exist, or has no record of the type asked for.
    \value TimeoutError No server answered in time.
*/

/*!
    \enum QDnsLookup::Type

    The type of record to look up.

    \value A IPv4 address records.
    \value AAAA IPv6 address records.
    \value ANY Any records the server has.
    \value CNAME Canonical name records.
    \value MX Mail exchange records.
    \value NS Name server records.
    \value PTR Pointer records, for names such as \c{4.3.2.1.in-addr.arpa}.
    \value SRV Service records.
    \value TLSA TLS association records.
    \value TXT Text records.
*/

/*!
    \enum QDnsLookup::Protocol

    How the name server is reached.

    \value Standard Plain DNS over UDP, and TCP for long answers (port 53).
    \value DnsOverTls DNS over TLS, RFC 7858 (port 853). It needs a build with TLS support.
*/

/*!
    Constructs a lookup of A records with the given \a parent. Set the name with setName().
*/
QDnsLookup::QDnsLookup(QObject *parent) : QObject(parent) {}

/*!
    Constructs a lookup of the records of \a type for \a name, with the given \a parent.
*/
QDnsLookup::QDnsLookup(Type type, const QString &name, QObject *parent) : QObject(parent), m_name(name), m_type(type) {}

/*!
    Constructs a lookup of the records of \a type for \a name that asks \a nameserver, with the given \a parent.
*/
QDnsLookup::QDnsLookup(Type type, const QString &name, const QHostAddress &nameserver, QObject *parent)
    : QObject(parent), m_name(name), m_type(type), m_nameserver(nameserver) {}

/*!
    Constructs a lookup of the records of \a type for \a name that asks \a nameserver on \a port, with the given
    \a parent.
*/
QDnsLookup::QDnsLookup(Type type, const QString &name, const QHostAddress &nameserver, quint16 port, QObject *parent)
    : QObject(parent), m_name(name), m_type(type), m_nameserver(nameserver), m_port(port) {}

/*!
    Constructs a lookup of the records of \a type for \a name that asks \a nameserver on \a port with \a protocol,
    with the given \a parent. A \a port of 0 means the default port of the protocol.
*/
QDnsLookup::QDnsLookup(Type type, const QString &name, Protocol protocol, const QHostAddress &nameserver, quint16 port,
                       QObject *parent)
    : QObject(parent), m_name(name), m_type(type), m_nameserver(nameserver), m_port(port), m_protocol(protocol) {}

/*!
    Destroys the lookup, aborting it if it is running; finished() is not emitted then.
*/
QDnsLookup::~QDnsLookup() = default;

/*!
    Returns the error of the last lookup.

    \sa errorString()
*/
QDnsLookup::Error QDnsLookup::error() const { return m_error; }

/*!
    Returns a description of the error of the last lookup.
*/
QString QDnsLookup::errorString() const { return m_errorString; }

/*!
    Returns \c true if the name server said that it checked the answer with DNSSEC (the AD bit). Trust that only
    for a name server that you trust and reach over a trusted path, such as one on this computer or one reached with
    DnsOverTls.
*/
bool QDnsLookup::isAuthenticData() const { return m_authentic; }

/*!
    Returns \c true once the last lookup has finished or was aborted.
*/
bool QDnsLookup::isFinished() const { return m_finished; }

/*!
    Returns the name to look up.

    \sa setName()
*/
QString QDnsLookup::name() const { return m_name; }

/*!
    Sets the name to look up to \a name. An internationalized name is sent in its ASCII form.
*/
void QDnsLookup::setName(const QString &name) {
    if (m_name == name)
        return;
    m_name = name;
    nameChanged(m_name);
}

/*!
    Returns the type of record to look up.

    \sa setType()
*/
QDnsLookup::Type QDnsLookup::type() const { return m_type; }

/*!
    Sets the type of record to look up to \a type.
*/
void QDnsLookup::setType(Type type) {
    if (m_type == type)
        return;
    m_type = type;
    typeChanged(m_type);
}

/*!
    Returns the name server to ask, or a null address for those of the system.

    \sa setNameserver()
*/
QHostAddress QDnsLookup::nameserver() const { return m_nameserver; }

/*!
    Sets the name server to ask to \a nameserver. A null address means the name servers of the system.
*/
void QDnsLookup::setNameserver(const QHostAddress &nameserver) {
    if (m_nameserver == nameserver)
        return;
    m_nameserver = nameserver;
    nameserverChanged(m_nameserver);
}

/*!
    \overload
    Sets the name server to ask to \a nameserver on \a port.
*/
void QDnsLookup::setNameserver(const QHostAddress &nameserver, quint16 port) {
    setNameserver(nameserver);
    setNameserverPort(port);
}

/*!
    \overload
    Sets the name server to ask to \a nameserver on \a port with \a protocol. A \a port of 0 means the default port
    of the protocol.
*/
void QDnsLookup::setNameserver(Protocol protocol, const QHostAddress &nameserver, quint16 port) {
    setNameserverProtocol(protocol);
    setNameserver(nameserver);
    setNameserverPort(port);
}

/*!
    Returns the port of the name server, or 0 for the default port of the protocol.

    \sa setNameserverPort()
*/
quint16 QDnsLookup::nameserverPort() const { return m_port; }

/*!
    Sets the port of the name server to \a port; 0 means the default port of the protocol.
*/
void QDnsLookup::setNameserverPort(quint16 port) {
    if (m_port == port)
        return;
    m_port = port;
    nameserverPortChanged(m_port);
}

/*!
    Returns the protocol used to reach the name server.

    \sa setNameserverProtocol()
*/
QDnsLookup::Protocol QDnsLookup::nameserverProtocol() const { return m_protocol; }

/*!
    Sets the protocol used to reach the name server to \a protocol.
*/
void QDnsLookup::setNameserverProtocol(Protocol protocol) {
    if (m_protocol == protocol)
        return;
    m_protocol = protocol;
    nameserverProtocolChanged(m_protocol);
}

/*!
    Returns \c true if this build can reach name servers with \a protocol. DnsOverTls needs TLS support.
*/
bool QDnsLookup::isProtocolSupported(Protocol protocol) {
#ifndef QT_NO_SSL
    return protocol == Standard || protocol == DnsOverTls;
#else
    return protocol == Standard;
#endif
}

/*!
    Returns the default port of \a protocol: 53 for Standard and 853 for DnsOverTls.
*/
quint16 QDnsLookup::defaultPortForProtocol(Protocol protocol) noexcept { return protocol == DnsOverTls ? 853 : 53; }

/*!
    Returns the CNAME records of the last lookup.
*/
QList<QDnsDomainNameRecord> QDnsLookup::canonicalNameRecords() const { return m_canonical; }

/*!
    Returns the A and AAAA records of the last lookup.
*/
QList<QDnsHostAddressRecord> QDnsLookup::hostAddressRecords() const { return m_addresses; }

/*!
    Returns the MX records of the last lookup, by preference; those of equal preference come in random order.
*/
QList<QDnsMailExchangeRecord> QDnsLookup::mailExchangeRecords() const { return m_mail; }

/*!
    Returns the NS records of the last lookup.
*/
QList<QDnsDomainNameRecord> QDnsLookup::nameServerRecords() const { return m_nameServers; }

/*!
    Returns the PTR records of the last lookup.
*/
QList<QDnsDomainNameRecord> QDnsLookup::pointerRecords() const { return m_pointers; }

/*!
    Returns the SRV records of the last lookup, in the order to try them: by priority, and within a priority in a
    random order weighted by weight.
*/
QList<QDnsServiceRecord> QDnsLookup::serviceRecords() const { return m_services; }

/*!
    Returns the TXT records of the last lookup.
*/
QList<QDnsTextRecord> QDnsLookup::textRecords() const { return m_texts; }

/*!
    Returns the TLSA records of the last lookup.
*/
QList<QDnsTlsAssociationRecord> QDnsLookup::tlsAssociationRecords() const { return m_tls; }

void QDnsLookup::reset() {
    if (m_query) {
        m_query->deleteLater();
        m_query = nullptr;
    }
    m_error = NoError;
    m_errorString.clear();
    m_authentic = false;
    m_canonical.clear();
    m_addresses.clear();
    m_mail.clear();
    m_nameServers.clear();
    m_pointers.clear();
    m_services.clear();
    m_texts.clear();
    m_tls.clear();
}

/*!
    Aborts the running lookup, which finishes with OperationCancelledError. It does nothing if no lookup is
    running.
*/
void QDnsLookup::abort() {
    if (!m_query)
        return;
    done(OperationCancelledError, QStringLiteral("Operation cancelled"));
}

/*!
    Starts the lookup; finished() is emitted when it is done, also if it fails at once. A lookup that is running is
    abandoned first.
*/
void QDnsLookup::lookup() {
    reset();
    m_finished = false;
    QByteArray query;
    const auto id = quint16(QRandomGenerator::global()->generate() & 0xffff);
    putUint16(&query, id);
    putUint16(&query, kFlagRecursionDesired | kFlagAuthenticData);
    putUint16(&query, 1);
    putUint16(&query, 0);
    putUint16(&query, 0);
    putUint16(&query, 0);
    const bool validName = encodeName(m_name, &query);
    putUint16(&query, quint16(m_type));
    putUint16(&query, kClassIn);

    ResolverConfig config = readResolverConfig();
    if (!m_nameserver.isNull())
        config.servers = {m_nameserver};
    const quint16 port = m_port ? m_port : defaultPortForProtocol(m_protocol);

    auto *dnsQuery = new QtPrivate::DnsQuery(this, query, id, config.servers, port, m_protocol == DnsOverTls,
                                             config.timeoutMs, config.attempts);
    m_query = dnsQuery;
    QPointer<QtPrivate::DnsQuery> guard(dnsQuery);
    QTimer::singleShot(0, dnsQuery, [this, guard, validName, config] {
        if (!guard || m_query != guard)
            return;
        if (!validName)
            done(InvalidRequestError, QStringLiteral("Invalid domain name"));
        else if (!isProtocolSupported(m_protocol))
            done(ResolverError, QStringLiteral("Protocol not supported"));
        else if (config.servers.isEmpty())
            done(ResolverError, QStringLiteral("No name server is known"));
        else
            guard->start();
    });
}

void QDnsLookup::done(Error error, const QString &text) {
    if (m_query) {
        m_query->deleteLater();
        m_query = nullptr;
    }
    m_error = error;
    m_errorString = text;
    m_finished = true;
    finished();
}

bool QDnsLookup::parseReply(const QByteArray &reply, quint16 id, Error *error, QString *text) {
    const auto invalid = [&] {
        *error = InvalidReplyError;
        *text = QStringLiteral("Invalid reply received");
        return false;
    };
    if (reply.size() < kHeaderSize || getUint16(reply, 0) != id)
        return invalid();
    const quint16 flags = getUint16(reply, 2);
    if (!(flags & kFlagResponse) || ((flags >> 11) & 0xF) != 0)
        return invalid();
    switch (flags & 0xF) {
    case 0:
        break;
    case 1:
        *error = InvalidRequestError;
        *text = QStringLiteral("Server could not process query");
        return false;
    case 2:
    case 4:
        *error = ServerFailureError;
        *text = QStringLiteral("Server failure");
        return false;
    case 3:
        *error = NotFoundError;
        *text = QStringLiteral("Non existent domain");
        return false;
    case 5:
        *error = ServerRefusedError;
        *text = QStringLiteral("Server refused to answer");
        return false;
    default:
        return invalid();
    }
    const quint16 questions = getUint16(reply, 4);
    const quint16 answers = getUint16(reply, 6);
    qsizetype pos = kHeaderSize;
    for (quint16 i = 0; i < questions; ++i) {
        QString ignored;
        if (!decodeName(reply, &pos, &ignored) || pos + 4 > reply.size())
            return invalid();
        pos += 4;
    }
    for (quint16 i = 0; i < answers; ++i) {
        QString owner;
        if (!decodeName(reply, &pos, &owner) || pos + 10 > reply.size())
            return invalid();
        const quint16 type = getUint16(reply, pos);
        const quint16 klass = getUint16(reply, pos + 2);
        const quint32 ttl = getUint32(reply, pos + 4);
        const quint16 length = getUint16(reply, pos + 8);
        pos += 10;
        const qsizetype end = pos + length;
        if (end > reply.size())
            return invalid();
        if (klass != kClassIn) {
            pos = end;
            continue;
        }
        switch (type) {
        case A:
        case AAAA: {
            if ((type == A && length != 4) || (type == AAAA && length != 16))
                return invalid();
            QDnsHostAddressRecord record;
            record.m_name = owner;
            record.m_ttl = ttl;
            if (type == A)
                record.m_value = QHostAddress(getUint32(reply, pos));
            else
                record.m_value = QHostAddress(reinterpret_cast<const quint8 *>(reply.constData() + pos));
            m_addresses.append(record);
            break;
        }
        case CNAME:
        case NS:
        case PTR: {
            QDnsDomainNameRecord record;
            record.m_name = owner;
            record.m_ttl = ttl;
            qsizetype at = pos;
            if (!decodeName(reply, &at, &record.m_value) || at != end)
                return invalid();
            (type == CNAME ? m_canonical : type == NS ? m_nameServers : m_pointers).append(record);
            break;
        }
        case MX: {
            if (length < 3)
                return invalid();
            QDnsMailExchangeRecord record;
            record.m_name = owner;
            record.m_ttl = ttl;
            record.m_preference = getUint16(reply, pos);
            qsizetype at = pos + 2;
            if (!decodeName(reply, &at, &record.m_exchange) || at != end)
                return invalid();
            m_mail.append(record);
            break;
        }
        case SRV: {
            if (length < 7)
                return invalid();
            QDnsServiceRecord record;
            record.m_name = owner;
            record.m_ttl = ttl;
            record.m_priority = getUint16(reply, pos);
            record.m_weight = getUint16(reply, pos + 2);
            record.m_port = getUint16(reply, pos + 4);
            qsizetype at = pos + 6;
            if (!decodeName(reply, &at, &record.m_target) || at != end)
                return invalid();
            m_services.append(record);
            break;
        }
        case TXT: {
            QDnsTextRecord record;
            record.m_name = owner;
            record.m_ttl = ttl;
            qsizetype at = pos;
            while (at < end) {
                const auto size = quint8(reply.at(at));
                if (at + 1 + size > end)
                    return invalid();
                record.m_values.append(reply.mid(at + 1, size));
                at += 1 + size;
            }
            m_texts.append(record);
            break;
        }
        case TLSA: {
            if (length < 3)
                return invalid();
            QDnsTlsAssociationRecord record;
            record.m_name = owner;
            record.m_ttl = ttl;
            record.m_usage = static_cast<QDnsTlsAssociationRecord::CertificateUsage>(quint8(reply.at(pos)));
            record.m_selector = static_cast<QDnsTlsAssociationRecord::Selector>(quint8(reply.at(pos + 1)));
            record.m_matchType = static_cast<QDnsTlsAssociationRecord::MatchingType>(quint8(reply.at(pos + 2)));
            record.m_value = reply.mid(pos + 3, length - 3);
            m_tls.append(record);
            break;
        }
        default:
            break;
        }
        pos = end;
    }
    shuffleEqual(&m_mail, &QDnsMailExchangeRecord::preference);
    orderServices(&m_services);
    m_authentic = (flags & kFlagAuthenticData) != 0;
    if (answers == 0) {
        *error = NotFoundError;
        *text = QStringLiteral("No records of this type");
        return false;
    }
    *error = NoError;
    text->clear();
    return true;
}

#include "moc_qdnslookup.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
