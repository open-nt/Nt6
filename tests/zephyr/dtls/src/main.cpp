// MIT License - see LICENSE
// QDtls on Zephyr, on Mbed TLS: a DTLS server and client in one program, talking over the loopback interface of an
// emulated board. It checks the handshake with a QDtlsClientVerifier, the session's protocol and certificate,
// encrypted datagrams both ways, a forged datagram, the cookie exchange of the server's own QDtls, a handshake in
// small datagrams and the closing alert, and prints "Nt DTLS on Zephyr: PASS" when every check passes.
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtNetwork/QDtls>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkDatagram>
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslConfiguration>
#include <QtNetwork/QSslKey>
#include <QtNetwork/QUdpSocket>

#include <cstdio>
#include <functional>
#include <memory>

#ifdef QT_NO_DTLS
#error "The test needs CONFIG_NT_DTLS"
#endif

namespace {

// A certificate for localhost and 127.0.0.1 with its P-256 key, made for this test only and valid until 2126.
const char kCertificate[] = "-----BEGIN CERTIFICATE-----\n"
                            "MIIBvjCCAWWgAwIBAgIUYRLOLBjUa1ETtK4yQ5Qvy+qDVV8wCgYIKoZIzj0EAwIw\n"
                            "JjESMBAGA1UEAwwJbG9jYWxob3N0MRAwDgYDVQQKDAdOdCB0ZXN0MCAXDTI2MTIy\n"
                            "MDIyMzUxMloYDzIxMjYxMTI2MjIzNTEyWjAmMRIwEAYDVQQDDAlsb2NhbGhvc3Qx\n"
                            "EDAOBgNVBAoMB050IHRlc3QwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAATCNCKB\n"
                            "rN0+ZQSAYd/MkKcopfFVC77wyyLOwQUO8ZcBWfaWlQn9dPm+5sC768rqKqY+6ikG\n"
                            "hG7HpIFauKnYg+q3o28wbTAdBgNVHQ4EFgQUy9Oe4nl69efh6+zfn8HbvpCkqfYw\n"
                            "HwYDVR0jBBgwFoAUy9Oe4nl69efh6+zfn8HbvpCkqfYwDwYDVR0TAQH/BAUwAwEB\n"
                            "/zAaBgNVHREEEzARgglsb2NhbGhvc3SHBH8AAAEwCgYIKoZIzj0EAwIDRwAwRAIg\n"
                            "J0lfGA5UA8Axn3hZvV6eFlKv1Luo6H8HKLU8linpveYCID6HHZvdlOZK+FzQ+CcX\n"
                            "+LN+JNHGQx1372uuGnnDFKuw\n"
                            "-----END CERTIFICATE-----\n";

const char kPrivateKey[] = "-----BEGIN PRIVATE KEY-----\n"
                           "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgvn5+RZOePjnATbz/\n"
                           "LF6nBvmeV1446xbmzej+Z8xgzd6hRANCAATCNCKBrN0+ZQSAYd/MkKcopfFVC77w\n"
                           "yyLOwQUO8ZcBWfaWlQn9dPm+5sC768rqKqY+6ikGhG7HpIFauKnYg+q3\n"
                           "-----END PRIVATE KEY-----\n";

int failures = 0;

void check(bool ok, const char *what) {
    std::printf("  %-44s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok)
        ++failures;
}

// Runs the event loop until `done` returns true or `ms` have passed. Elliptic curves are slow on the emulated
// core, so the handshakes get a generous time.
bool waitFor(const std::function<bool()> &done, int ms = 60000) {
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

QSslCertificate certificate() { return QSslCertificate(QByteArray(kCertificate), QSsl::Pem); }

// A server on 127.0.0.1 that echoes each datagram in upper case. With `useVerifier` it reads the first datagram of
// the client with a QDtlsClientVerifier; otherwise its QDtls asks for the cookie itself.
struct Server {
    QUdpSocket socket;
    QDtlsClientVerifier verifier;
    std::unique_ptr<QDtls> dtls;
    bool useVerifier = true;
    quint16 mtu = 0;
    int helloVerifyRequests = 0;
    QList<QByteArray> received;
    QDtlsError lastError = QDtlsError::NoError;

    explicit Server(quint16 port) {
        socket.bind(QHostAddress(QString("127.0.0.1")), port);
        QObject::connect(&socket, &QUdpSocket::readyRead, [this] { read(); });
    }

    void read() {
        while (socket.hasPendingDatagrams()) {
            const QNetworkDatagram d = socket.receiveDatagram();
            const QHostAddress from = d.senderAddress();
            const auto fromPort = static_cast<quint16>(d.senderPort());
            if (!dtls) {
                QByteArray hello = d.data();
                if (useVerifier) {
                    if (!verifier.verifyClient(&socket, d.data(), from, fromPort)) {
                        ++helloVerifyRequests;
                        continue;
                    }
                    hello = verifier.verifiedHello();
                }
                QSslConfiguration configuration = QSslConfiguration::defaultDtlsConfiguration();
                configuration.setLocalCertificate(certificate());
                configuration.setPrivateKey(QSslKey(QByteArray(kPrivateKey), QSsl::Ec, QSsl::Pem));
                dtls = std::make_unique<QDtls>(QSslSocket::SslServerMode);
                dtls->setDtlsConfiguration(configuration);
                dtls->setMtuHint(mtu);
                dtls->setPeer(from, fromPort);
                QObject::connect(dtls.get(), &QDtls::handshakeTimeout, [this] { dtls->handleTimeout(&socket); });
                dtls->doHandshake(&socket, hello);
            } else if (!dtls->isConnectionEncrypted()) {
                dtls->doHandshake(&socket, d.data());
            } else {
                const QByteArray plain = dtls->decryptDatagram(&socket, d.data());
                if (!plain.isEmpty()) {
                    received.append(plain);
                    dtls->writeDatagramEncrypted(&socket, plain.toUpper());
                }
            }
            if (dtls)
                lastError = dtls->dtlsError();
        }
    }
};

// A client that trusts exactly the server's certificate.
struct Client {
    QUdpSocket socket;
    QDtls dtls{QSslSocket::SslClientMode};
    QList<QByteArray> received;
    QList<qsizetype> handshakeSizes; // of the datagrams that arrived during the handshake

    explicit Client(quint16 serverPort) {
        socket.bind(QHostAddress(QString("127.0.0.1")), 0);
        QSslConfiguration configuration = QSslConfiguration::defaultDtlsConfiguration();
        configuration.setCaCertificates({certificate()});
        dtls.setDtlsConfiguration(configuration);
        dtls.setPeer(QHostAddress(QString("127.0.0.1")), serverPort, QString("localhost"));
        QObject::connect(&socket, &QUdpSocket::readyRead, [this] { read(); });
        QObject::connect(&dtls, &QDtls::handshakeTimeout, [this] { dtls.handleTimeout(&socket); });
    }

    void read() {
        while (socket.hasPendingDatagrams()) {
            const QByteArray d = socket.receiveDatagram().data();
            if (dtls.isConnectionEncrypted()) {
                const QByteArray plain = dtls.decryptDatagram(&socket, d);
                if (!plain.isEmpty())
                    received.append(plain);
            } else if (dtls.handshakeState() == QDtls::HandshakeInProgress) {
                handshakeSizes.append(d.size());
                dtls.doHandshake(&socket, d);
            }
        }
    }

    bool encrypted() const { return dtls.isConnectionEncrypted(); }
};

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    std::printf("Nt DTLS on Zephyr, %s\n", QSslSocket::sslLibraryVersionString().toUtf8().constData());
    check(QSslSocket::supportsSsl(), "TLS library");
    check(!certificate().isNull(), "certificate from PEM");

    {
        Server server(5684);
        Client client(5684);
        check(client.dtls.doHandshake(&client.socket), "client starts the handshake");
        check(waitFor([&] { return client.encrypted() && server.dtls && server.dtls->isConnectionEncrypted(); }),
              "handshake with QDtlsClientVerifier");
        check(server.helloVerifyRequests == 1, "one HelloVerifyRequest");
        check(client.dtls.sessionProtocol() == QSsl::DtlsV1_2, "DTLS 1.2");
        check(!client.dtls.sessionCipher().isNull(), "session cipher");
        check(client.dtls.dtlsConfiguration().peerCertificate() == certificate(), "server certificate");
        check(client.dtls.writeDatagramEncrypted(&client.socket, "ping") > 4 &&
                  client.dtls.writeDatagramEncrypted(&client.socket, "second") > 6,
              "encrypted datagrams sent");
        check(waitFor([&] { return client.received.size() == 2; }, 10000) &&
                  server.received == QList<QByteArray>({"ping", "second"}) &&
                  client.received == QList<QByteArray>({"PING", "SECOND"}),
              "echo, each datagram whole");

        QUdpSocket intruder;
        intruder.bind(QHostAddress(QString("127.0.0.1")), 0);
        intruder.writeDatagram(QByteArray(40, 'x'), QHostAddress(QString("127.0.0.1")), client.socket.localPort());
        waitFor([] { return false; }, 300);
        check(client.encrypted() && client.received.size() == 2, "forged datagram dropped");

        check(client.dtls.shutdown(&client.socket) && !client.encrypted(), "client closes");
        check(waitFor([&] { return !server.dtls->isConnectionEncrypted(); }, 10000) &&
                  server.lastError == QDtlsError::RemoteClosedConnectionError,
              "server sees close_notify");
    }

    {
        // The server's QDtls asks for the cookie itself, and its certificate comes in datagrams of 300 bytes.
        Server server(5685);
        server.useVerifier = false;
        server.mtu = 300;
        Client client(5685);
        check(client.dtls.doHandshake(&client.socket), "second client starts");
        check(waitFor([&] { return client.encrypted(); }), "cookie exchange of the server's QDtls");
        bool small = client.handshakeSizes.size() > 3;
        for (qsizetype size : client.handshakeSizes)
            small = small && size <= 300;
        check(small, "handshake in datagrams of 300 bytes");
    }

    std::printf("Nt DTLS on Zephyr: %s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
