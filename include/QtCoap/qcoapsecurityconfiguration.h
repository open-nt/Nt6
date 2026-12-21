// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qssl.h>
#ifndef QT_NO_SSL
#include <QtNetwork/qsslcertificate.h>
#endif

class QCoapPrivateKey {
public:
    QCoapPrivateKey();
    QCoapPrivateKey(const QByteArray &key, QSsl::KeyAlgorithm algorithm, QSsl::EncodingFormat format = QSsl::Pem,
                    const QByteArray &passPhrase = QByteArray());
    QCoapPrivateKey(const Qt::HANDLE &opaqueKey);
    QCoapPrivateKey(const QCoapPrivateKey &other);
    QCoapPrivateKey(QCoapPrivateKey &&other) noexcept;
    QCoapPrivateKey &operator=(const QCoapPrivateKey &other);
    QCoapPrivateKey &operator=(QCoapPrivateKey &&other) noexcept;
    ~QCoapPrivateKey();

    void swap(QCoapPrivateKey &other) noexcept;

    bool isNull() const;
    QByteArray key() const;
    Qt::HANDLE handle() const;
    QSsl::KeyAlgorithm algorithm() const;
    QSsl::EncodingFormat encodingFormat() const;
    QByteArray passPhrase() const;

private:
    QByteArray m_key;
    Qt::HANDLE m_handle = nullptr;
    QSsl::KeyAlgorithm m_algorithm = QSsl::Opaque;
    QSsl::EncodingFormat m_format = QSsl::Pem;
    QByteArray m_passPhrase;
};

class QCoapSecurityConfiguration {
public:
    QCoapSecurityConfiguration();
    QCoapSecurityConfiguration(const QCoapSecurityConfiguration &other);
    QCoapSecurityConfiguration(QCoapSecurityConfiguration &&other) noexcept;
    QCoapSecurityConfiguration &operator=(const QCoapSecurityConfiguration &other);
    QCoapSecurityConfiguration &operator=(QCoapSecurityConfiguration &&other) noexcept;
    ~QCoapSecurityConfiguration();

    void swap(QCoapSecurityConfiguration &other) noexcept;

    void setPreSharedKeyIdentity(const QByteArray &preSharedKeyIdentity);
    QByteArray preSharedKeyIdentity() const;
    void setPreSharedKey(const QByteArray &preSharedKey);
    QByteArray preSharedKey() const;
    void setDefaultCipherString(const QString &cipherString);
    QString defaultCipherString() const;
#ifndef QT_NO_SSL
    void setCaCertificates(const QList<QSslCertificate> &certificates);
    QList<QSslCertificate> caCertificates() const;
    void setLocalCertificateChain(const QList<QSslCertificate> &localChain);
    QList<QSslCertificate> localCertificateChain() const;
#endif
    void setPrivateKey(const QCoapPrivateKey &key);
    QCoapPrivateKey privateKey() const;

private:
    QByteArray m_identity;
    QByteArray m_preSharedKey;
    QString m_cipherString;
#ifndef QT_NO_SSL
    QList<QSslCertificate> m_caCertificates;
    QList<QSslCertificate> m_localChain;
#endif
    QCoapPrivateKey m_privateKey;
};

Q_DECLARE_METATYPE(QCoapSecurityConfiguration)
