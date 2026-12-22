// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>

class QDnsDomainNameRecord {
public:
    QDnsDomainNameRecord() = default;
    /*!
        Returns the name that the record belongs to.
    */
    QString name() const { return m_name; }
    /*!
        Returns the time, in seconds, that the record may be cached for.
    */
    quint32 timeToLive() const { return m_ttl; }
    /*!
        Returns the domain name that the record holds.
    */
    QString value() const { return m_value; }
    /*!
        Swaps this record with \a other.
    */
    void swap(QDnsDomainNameRecord &other) noexcept { std::swap(*this, other); }

private:
    friend class QDnsLookup;
    QString m_name;
    quint32 m_ttl = 0;
    QString m_value;
};

class QDnsHostAddressRecord {
public:
    QDnsHostAddressRecord() = default;
    /*!
        Returns the name that the record belongs to.
    */
    QString name() const { return m_name; }
    /*!
        Returns the time, in seconds, that the record may be cached for.
    */
    quint32 timeToLive() const { return m_ttl; }
    /*!
        Returns the address that the record holds.
    */
    QHostAddress value() const { return m_value; }
    /*!
        Swaps this record with \a other.
    */
    void swap(QDnsHostAddressRecord &other) noexcept { std::swap(*this, other); }

private:
    friend class QDnsLookup;
    QString m_name;
    quint32 m_ttl = 0;
    QHostAddress m_value;
};

class QDnsMailExchangeRecord {
public:
    QDnsMailExchangeRecord() = default;
    /*!
        Returns the domain name of the mail exchange.
    */
    QString exchange() const { return m_exchange; }
    /*!
        Returns the name that the record belongs to.
    */
    QString name() const { return m_name; }
    /*!
        Returns the preference of the mail exchange: lower values are tried first.
    */
    quint16 preference() const { return m_preference; }
    /*!
        Returns the time, in seconds, that the record may be cached for.
    */
    quint32 timeToLive() const { return m_ttl; }
    /*!
        Swaps this record with \a other.
    */
    void swap(QDnsMailExchangeRecord &other) noexcept { std::swap(*this, other); }

private:
    friend class QDnsLookup;
    QString m_name;
    quint32 m_ttl = 0;
    QString m_exchange;
    quint16 m_preference = 0;
};

class QDnsServiceRecord {
public:
    QDnsServiceRecord() = default;
    /*!
        Returns the name that the record belongs to, such as \c{_xmpp-client._tcp.example.com}.
    */
    QString name() const { return m_name; }
    /*!
        Returns the port that the service listens on.
    */
    quint16 port() const { return m_port; }
    /*!
        Returns the priority of the service: lower values are tried first.
    */
    quint16 priority() const { return m_priority; }
    /*!
        Returns the host name of the server.
    */
    QString target() const { return m_target; }
    /*!
        Returns the time, in seconds, that the record may be cached for.
    */
    quint32 timeToLive() const { return m_ttl; }
    /*!
        Returns the weight of the record among those with the same priority: higher values are picked more often.
    */
    quint16 weight() const { return m_weight; }
    /*!
        Swaps this record with \a other.
    */
    void swap(QDnsServiceRecord &other) noexcept { std::swap(*this, other); }

private:
    friend class QDnsLookup;
    QString m_name;
    quint32 m_ttl = 0;
    QString m_target;
    quint16 m_port = 0;
    quint16 m_priority = 0;
    quint16 m_weight = 0;
};

class QDnsTextRecord {
public:
    QDnsTextRecord() = default;
    /*!
        Returns the name that the record belongs to.
    */
    QString name() const { return m_name; }
    /*!
        Returns the time, in seconds, that the record may be cached for.
    */
    quint32 timeToLive() const { return m_ttl; }
    /*!
        Returns the strings of the record, as bytes.
    */
    QList<QByteArray> values() const { return m_values; }
    /*!
        Swaps this record with \a other.
    */
    void swap(QDnsTextRecord &other) noexcept { std::swap(*this, other); }

private:
    friend class QDnsLookup;
    QString m_name;
    quint32 m_ttl = 0;
    QList<QByteArray> m_values;
};

class QDnsTlsAssociationRecord {
    Q_GADGET
public:
    enum class CertificateUsage : quint8 {
        CertificateAuthorityConstrait = 0,
        ServiceCertificateConstraint = 1,
        TrustAnchorAssertion = 2,
        DomainIssuedCertificate = 3,
        PrivateUse = 255,
        PKIX_TA = 0,
        PKIX_EE = 1,
        DANE_TA = 2,
        DANE_EE = 3,
        PrivCert = 255
    };
    Q_ENUM(CertificateUsage)
    enum class Selector : quint8 {
        FullCertificate = 0,
        SubjectPublicKeyInfo = 1,
        PrivateUse = 255,
        Cert = 0,
        SPKI = 1,
        PrivSel = 255
    };
    Q_ENUM(Selector)
    enum class MatchingType : quint8 { Exact = 0, Sha256 = 1, Sha512 = 2, PrivateUse = 255, PrivMatch = 255 };
    Q_ENUM(MatchingType)

    QDnsTlsAssociationRecord() = default;
    /*!
        Returns the name that the record belongs to, such as \c{_443._tcp.example.com}.
    */
    QString name() const { return m_name; }
    /*!
        Returns the time, in seconds, that the record may be cached for.
    */
    quint32 timeToLive() const { return m_ttl; }
    /*!
        Returns how the certificate data is to be used.
    */
    CertificateUsage usage() const { return m_usage; }
    /*!
        Returns which part of the certificate the data matches.
    */
    Selector selector() const { return m_selector; }
    /*!
        Returns how the data is compared with the certificate.
    */
    MatchingType matchType() const { return m_matchType; }
    /*!
        Returns the certificate association data.
    */
    QByteArray value() const { return m_value; }
    /*!
        Swaps this record with \a other.
    */
    void swap(QDnsTlsAssociationRecord &other) noexcept { std::swap(*this, other); }

private:
    friend class QDnsLookup;
    QString m_name;
    quint32 m_ttl = 0;
    CertificateUsage m_usage = CertificateUsage::PKIX_TA;
    Selector m_selector = Selector::Cert;
    MatchingType m_matchType = MatchingType::Exact;
    QByteArray m_value;
};

namespace QtPrivate {
class DnsQuery;
}

class QDnsLookup : public QObject {
    Q_OBJECT
    Q_PROPERTY(Error error READ error NOTIFY finished)
    Q_PROPERTY(bool authenticData READ isAuthenticData NOTIFY finished)
    Q_PROPERTY(QString errorString READ errorString NOTIFY finished)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(Type type READ type WRITE setType NOTIFY typeChanged)
    Q_PROPERTY(QHostAddress nameserver READ nameserver WRITE setNameserver NOTIFY nameserverChanged)
    Q_PROPERTY(quint16 nameserverPort READ nameserverPort WRITE setNameserverPort NOTIFY nameserverPortChanged)
    Q_PROPERTY(Protocol nameserverProtocol READ nameserverProtocol WRITE setNameserverProtocol NOTIFY
                   nameserverProtocolChanged)
public:
    enum Error {
        NoError = 0,
        ResolverError,
        OperationCancelledError,
        InvalidRequestError,
        InvalidReplyError,
        ServerFailureError,
        ServerRefusedError,
        NotFoundError,
        TimeoutError
    };
    Q_ENUM(Error)
    enum Type { A = 1, AAAA = 28, ANY = 255, CNAME = 5, MX = 15, NS = 2, PTR = 12, SRV = 33, TLSA = 52, TXT = 16 };
    Q_ENUM(Type)
    enum Protocol : quint8 { Standard = 0, DnsOverTls };
    Q_ENUM(Protocol)

    explicit QDnsLookup(QObject *parent = nullptr);
    QDnsLookup(Type type, const QString &name, QObject *parent = nullptr);
    QDnsLookup(Type type, const QString &name, const QHostAddress &nameserver, QObject *parent = nullptr);
    QDnsLookup(Type type, const QString &name, const QHostAddress &nameserver, quint16 port, QObject *parent = nullptr);
    QDnsLookup(Type type, const QString &name, Protocol protocol, const QHostAddress &nameserver, quint16 port = 0,
               QObject *parent = nullptr);
    ~QDnsLookup() override;

    Error error() const;
    QString errorString() const;
    bool isAuthenticData() const;
    bool isFinished() const;

    QString name() const;
    void setName(const QString &name);
    Type type() const;
    void setType(Type type);
    QHostAddress nameserver() const;
    void setNameserver(const QHostAddress &nameserver);
    void setNameserver(const QHostAddress &nameserver, quint16 port);
    void setNameserver(Protocol protocol, const QHostAddress &nameserver, quint16 port = 0);
    quint16 nameserverPort() const;
    void setNameserverPort(quint16 port);
    Protocol nameserverProtocol() const;
    void setNameserverProtocol(Protocol protocol);

    static bool isProtocolSupported(Protocol protocol);
    static quint16 defaultPortForProtocol(Protocol protocol) noexcept;

    QList<QDnsDomainNameRecord> canonicalNameRecords() const;
    QList<QDnsHostAddressRecord> hostAddressRecords() const;
    QList<QDnsMailExchangeRecord> mailExchangeRecords() const;
    QList<QDnsDomainNameRecord> nameServerRecords() const;
    QList<QDnsDomainNameRecord> pointerRecords() const;
    QList<QDnsServiceRecord> serviceRecords() const;
    QList<QDnsTextRecord> textRecords() const;
    QList<QDnsTlsAssociationRecord> tlsAssociationRecords() const;

public slots:
    void abort();
    void lookup();

signals:
    /*!
        This signal is emitted when the lookup has finished, whether it succeeded, failed or was aborted.

        \sa error(), isFinished()
    */
    void finished() { emitSignal(&QDnsLookup::finished); }
    /*!
        This signal is emitted when the name to look up changes to \a name.
    */
    void nameChanged(const QString &name) { emitSignal(&QDnsLookup::nameChanged, name); }
    /*!
        This signal is emitted when the type of record to look up changes to \a type.
    */
    void typeChanged(QDnsLookup::Type type) { emitSignal(&QDnsLookup::typeChanged, type); }
    /*!
        This signal is emitted when the name server changes to \a nameserver.
    */
    void nameserverChanged(const QHostAddress &nameserver) { emitSignal(&QDnsLookup::nameserverChanged, nameserver); }
    /*!
        This signal is emitted when the port of the name server changes to \a port.
    */
    void nameserverPortChanged(quint16 port) { emitSignal(&QDnsLookup::nameserverPortChanged, port); }
    /*!
        This signal is emitted when the protocol used to reach the name server changes to \a protocol.
    */
    void nameserverProtocolChanged(QDnsLookup::Protocol protocol) {
        emitSignal(&QDnsLookup::nameserverProtocolChanged, protocol);
    }

private:
    friend class QtPrivate::DnsQuery;
    void reset();
    void done(Error error, const QString &text);
    bool parseReply(const QByteArray &reply, quint16 id, Error *error, QString *text);

    QString m_name;
    Type m_type = A;
    QHostAddress m_nameserver;
    quint16 m_port = 0;
    Protocol m_protocol = Standard;
    Error m_error = NoError;
    QString m_errorString;
    bool m_authentic = false;
    bool m_finished = false;
    QtPrivate::DnsQuery *m_query = nullptr;

    QList<QDnsDomainNameRecord> m_canonical;
    QList<QDnsHostAddressRecord> m_addresses;
    QList<QDnsMailExchangeRecord> m_mail;
    QList<QDnsDomainNameRecord> m_nameServers;
    QList<QDnsDomainNameRecord> m_pointers;
    QList<QDnsServiceRecord> m_services;
    QList<QDnsTextRecord> m_texts;
    QList<QDnsTlsAssociationRecord> m_tls;
};
