// MIT License - see LICENSE
#pragma once
#ifndef QT_NO_DTLS

#include <QtCore/qbytearray.h>
#include <QtCore/qcryptographichash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>
#include <QtNetwork/qssl.h>
#include <QtNetwork/qsslcipher.h>
#include <QtNetwork/qsslconfiguration.h>
#include <QtNetwork/qsslerror.h>
#include <QtNetwork/qsslsocket.h>

#include <memory>

class QUdpSocket;

enum class QDtlsError : unsigned char {
    NoError,
    InvalidInputParameters,
    InvalidOperation,
    UnderlyingSocketError,
    RemoteClosedConnectionError,
    PeerVerificationError,
    TlsInitializationError,
    TlsFatalError,
    TlsNonFatalError
};

class QDtlsClientVerifier : public QObject {
    Q_OBJECT
public:
    explicit QDtlsClientVerifier(QObject *parent = nullptr);
    ~QDtlsClientVerifier() override;

    struct GeneratorParameters {
        GeneratorParameters();
        GeneratorParameters(QCryptographicHash::Algorithm a, const QByteArray &s);

        QCryptographicHash::Algorithm hash = QCryptographicHash::Sha1;
        QByteArray secret;

        friend bool operator==(const GeneratorParameters &lhs, const GeneratorParameters &rhs) {
            return lhs.hash == rhs.hash && lhs.secret == rhs.secret;
        }
        friend bool operator!=(const GeneratorParameters &lhs, const GeneratorParameters &rhs) { return !(lhs == rhs); }
    };

    bool setCookieGeneratorParameters(const GeneratorParameters &params);
    GeneratorParameters cookieGeneratorParameters() const;

    bool verifyClient(QUdpSocket *socket, const QByteArray &dgram, const QHostAddress &address, quint16 port);
    QByteArray verifiedHello() const;

    QDtlsError dtlsError() const;
    QString dtlsErrorString() const;

private:
    GeneratorParameters m_params;
    QByteArray m_verifiedHello;
    QDtlsError m_error = QDtlsError::NoError;
    QString m_errorString;
};

class QDtls : public QObject {
    Q_OBJECT
public:
    enum HandshakeState { HandshakeNotStarted, HandshakeInProgress, PeerVerificationFailed, HandshakeComplete };
    Q_ENUM(HandshakeState)

    explicit QDtls(QSslSocket::SslMode mode, QObject *parent = nullptr);
    ~QDtls() override;

    bool setPeer(const QHostAddress &address, quint16 port, const QString &verificationName = QString());
    bool setPeerVerificationName(const QString &name);
    QHostAddress peerAddress() const;
    quint16 peerPort() const;
    QString peerVerificationName() const;
    QSslSocket::SslMode sslMode() const;

    void setMtuHint(quint16 mtuHint);
    quint16 mtuHint() const;

    using GeneratorParameters = QDtlsClientVerifier::GeneratorParameters;
    bool setCookieGeneratorParameters(const GeneratorParameters &params);
    GeneratorParameters cookieGeneratorParameters() const;

    bool setDtlsConfiguration(const QSslConfiguration &configuration);
    QSslConfiguration dtlsConfiguration() const;

    HandshakeState handshakeState() const;

    bool doHandshake(QUdpSocket *socket, const QByteArray &dgram = QByteArray());
    bool handleTimeout(QUdpSocket *socket);
    bool resumeHandshake(QUdpSocket *socket);
    bool abortHandshake(QUdpSocket *socket);
    bool shutdown(QUdpSocket *socket);

    bool isConnectionEncrypted() const;
    QSslCipher sessionCipher() const;
    QSsl::SslProtocol sessionProtocol() const;

    qint64 writeDatagramEncrypted(QUdpSocket *socket, const QByteArray &dgram);
    QByteArray decryptDatagram(QUdpSocket *socket, const QByteArray &dgram);

    QDtlsError dtlsError() const;
    QString dtlsErrorString() const;

    QList<QSslError> peerVerificationErrors() const;
    void ignoreVerificationErrors(const QList<QSslError> &errorsToIgnore);

signals:
    void handshakeTimeout();

private:
    struct Private;
    std::unique_ptr<Private> d;

    bool startHandshake(QUdpSocket *socket, const QByteArray &dgram);
    bool continueHandshake(QUdpSocket *socket);
    bool finishHandshake();
    bool sendPending(QUdpSocket *socket);
    void armTimer();
    void resetSession();
    void setError(QDtlsError error, const QString &text);
    void clearError();
};

#endif // QT_NO_DTLS
