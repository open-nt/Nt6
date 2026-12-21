// MIT License - see LICENSE
// QDtls and QDtlsClientVerifier: handshakes over the loopback interface, the cookie exchange, verification, loss of
// datagrams, closing, and the parts of the verifier that read and write DTLS records (src/network/qdtls_p.h).
#include <QtCore>
#include <QtNetwork>

#include "qdtls_p.h"
#include "test_certificates.h"

#include <cstdio>
#include <functional>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static TestPki *g_pki;

// Runs the event loop until `done` returns true or `ms` have passed. Returns `done()`.
static bool waitFor(const std::function<bool()> &done, int ms = 5000) {
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < ms)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return done();
}

static QSslConfiguration serverConfiguration(const Identity &id) {
    QSslConfiguration c = QSslConfiguration::defaultDtlsConfiguration();
    c.setLocalCertificate(id.certificate);
    c.setPrivateKey(id.key);
    return c;
}

static QSslConfiguration clientConfiguration() {
    QSslConfiguration c = QSslConfiguration::defaultDtlsConfiguration();
    c.setCaCertificates({g_pki->ca.certificate});
    return c;
}

// A DTLS server on 127.0.0.1 that verifies each new client with a QDtlsClientVerifier (unless `verify` is false)
// and echoes what it receives in upper case.
struct Server {
    QUdpSocket socket;
    QDtlsClientVerifier verifier;
    std::unique_ptr<QDtls> dtls;
    QSslConfiguration configuration = serverConfiguration(g_pki->server);
    bool useVerifier = true;
    quint16 mtu = 0;
    int helloVerifyRequests = 0; // ClientHellos that the verifier answered
    QList<QByteArray> received;
    QDtlsError lastError = QDtlsError::NoError;

    Server() {
        socket.bind(QHostAddress::LocalHost, 0);
        QObject::connect(&socket, &QUdpSocket::readyRead, [this] { read(); });
    }
    quint16 port() const { return socket.localPort(); }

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
                lastError = dtls->dtlsError();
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

struct Client {
    QUdpSocket socket;
    QDtls dtls{QSslSocket::SslClientMode};
    QList<QByteArray> received;
    QList<qsizetype> handshakeSizes; // of the datagrams that arrived during the handshake

    explicit Client(quint16 serverPort, const QString &name = QString("localhost")) {
        socket.bind(QHostAddress::LocalHost, 0);
        dtls.setPeer(QHostAddress::LocalHost, serverPort, name);
        dtls.setDtlsConfiguration(clientConfiguration());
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
};

static void testRecords() {
    using namespace QtPrivate::Dtls;
    // A ClientHello as OpenSSL's client sends it first, without a cookie.
    QSslConfiguration config = clientConfiguration();
    QUdpSocket sink;
    sink.bind(QHostAddress::LocalHost, 0);
    QUdpSocket sender;
    sender.bind(QHostAddress::LocalHost, 0);
    QDtls client(QSslSocket::SslClientMode);
    CHECK(client.setPeer(QHostAddress::LocalHost, sink.localPort()));
    CHECK(client.setDtlsConfiguration(config));
    CHECK(client.doHandshake(&sender));
    CHECK(waitFor([&] { return sink.hasPendingDatagrams(); }));
    const QNetworkDatagram first = sink.receiveDatagram();

    ClientHello hello;
    CHECK(parseClientHello(first.data(), &hello));
    CHECK(hello.cookie.isEmpty());
    CHECK(hello.recordSequence.size() == 6);
    CHECK(hello.messageSequence == 0);
    CHECK(!parseClientHello(QByteArray(), &hello));
    CHECK(!parseClientHello(first.data().left(20), &hello));
    QByteArray tls = first.data();
    tls[1] = 3; // a TLS record, not DTLS
    CHECK(!parseClientHello(tls, &hello));
    QByteArray notHello = first.data();
    notHello[13] = 2; // ServerHello
    CHECK(!parseClientHello(notHello, &hello));

    // The HelloVerifyRequest echoes the record sequence and carries the cookie.
    const QByteArray cookie("0123456789abcdef");
    const QByteArray hvr = helloVerifyRequest(hello, cookie);
    CHECK(hvr.size() == 13 + 12 + 3 + cookie.size());
    CHECK(hvr.at(0) == 22 && hvr.at(13) == 3);
    CHECK(hvr.mid(5, 6) == hello.recordSequence);
    CHECK(hvr.endsWith(cookie));

    // The address a cookie is bound to.
    const QByteArray v4 = transportId(QHostAddress("192.0.2.7"), 0x1234);
    CHECK(v4.size() == 18);
    CHECK(v4.mid(10, 6) == QByteArray::fromHex("ffffc0000207"));
    CHECK(v4.right(2) == QByteArray::fromHex("1234"));
    const QByteArray v6 = transportId(QHostAddress("2001:db8::1"), 443);
    CHECK(v6.size() == 18);
    CHECK(v6.left(4) == QByteArray::fromHex("20010db8"));
    CHECK(transportId(QHostAddress("192.0.2.7"), 1) != transportId(QHostAddress("192.0.2.7"), 2));
    CHECK(defaultSecret().size() == 16 && defaultSecret() == defaultSecret());
    client.abortHandshake(&sender);
}

static void testConfiguration() {
    const QSslConfiguration dtls = QSslConfiguration::defaultDtlsConfiguration();
    CHECK(dtls.protocol() == QSsl::DtlsV1_2OrLater);
    CHECK(dtls.dtlsCookieVerificationEnabled());
    CHECK(QSslConfiguration().dtlsCookieVerificationEnabled());

    QSslConfiguration changed = dtls;
    changed.setDtlsCookieVerificationEnabled(false);
    CHECK(!changed.dtlsCookieVerificationEnabled());
    CHECK(changed != dtls);
    QSslConfiguration::setDefaultDtlsConfiguration(changed);
    CHECK(!QSslConfiguration::defaultDtlsConfiguration().dtlsCookieVerificationEnabled());
    CHECK(!QDtls(QSslSocket::SslServerMode).dtlsConfiguration().dtlsCookieVerificationEnabled());
    QSslConfiguration::setDefaultDtlsConfiguration(dtls);
    CHECK(QSslConfiguration::defaultDtlsConfiguration() == dtls);
    CHECK(QSslConfiguration::defaultConfiguration().protocol() == QSsl::SecureProtocols);

    using Params = QDtlsClientVerifier::GeneratorParameters;
    CHECK(Params().hash == QCryptographicHash::Sha1 && Params().secret.isEmpty());
    CHECK(Params(QCryptographicHash::Sha256, "s") == Params(QCryptographicHash::Sha256, "s"));
    CHECK(Params(QCryptographicHash::Sha256, "s") != Params(QCryptographicHash::Sha1, "s"));
    QDtlsClientVerifier verifier;
    QDtls server(QSslSocket::SslServerMode);
    CHECK(verifier.cookieGeneratorParameters() == server.cookieGeneratorParameters());
    CHECK(!verifier.cookieGeneratorParameters().secret.isEmpty());
    CHECK(!verifier.setCookieGeneratorParameters(Params(QCryptographicHash::Sha256, QByteArray())));
    CHECK(verifier.dtlsError() == QDtlsError::InvalidInputParameters);
    CHECK(verifier.setCookieGeneratorParameters(Params(QCryptographicHash::Sha256, "secret")));
    CHECK(verifier.dtlsError() == QDtlsError::NoError);
    CHECK(verifier.cookieGeneratorParameters().hash == QCryptographicHash::Sha256);
}

static void testApi() {
    QUdpSocket socket;
    socket.bind(QHostAddress::LocalHost, 0);
    QDtls dtls(QSslSocket::SslClientMode);
    CHECK(dtls.sslMode() == QSslSocket::SslClientMode);
    CHECK(dtls.handshakeState() == QDtls::HandshakeNotStarted);
    CHECK(!dtls.isConnectionEncrypted());
    CHECK(dtls.sessionProtocol() == QSsl::UnknownProtocol);
    CHECK(dtls.sessionCipher().isNull());
    CHECK(dtls.mtuHint() == 0);
    dtls.setMtuHint(1400);
    CHECK(dtls.mtuHint() == 1400);

    CHECK(!dtls.doHandshake(&socket)); // no peer
    CHECK(dtls.dtlsError() == QDtlsError::InvalidOperation);
    CHECK(!dtls.doHandshake(nullptr));
    CHECK(dtls.dtlsError() == QDtlsError::InvalidInputParameters);
    CHECK(!dtls.setPeer(QHostAddress(), 4433));
    CHECK(dtls.dtlsError() == QDtlsError::InvalidInputParameters);
    CHECK(!dtls.setPeer(QHostAddress("239.1.2.3"), 4433));
    CHECK(!dtls.setPeer(QHostAddress::Broadcast, 4433));
    CHECK(dtls.setPeer(QHostAddress::LocalHost, 4433, "name.example"));
    CHECK(dtls.dtlsError() == QDtlsError::NoError);
    CHECK(dtls.peerAddress() == QHostAddress(QHostAddress::LocalHost));
    CHECK(dtls.peerPort() == 4433);
    CHECK(dtls.peerVerificationName() == "name.example");
    CHECK(dtls.setPeerVerificationName("other.example"));
    CHECK(dtls.peerVerificationName() == "other.example");

    QSslConfiguration tls = QSslConfiguration::defaultDtlsConfiguration();
    tls.setProtocol(QSsl::TlsV1_3);
    CHECK(!dtls.setDtlsConfiguration(tls));
    CHECK(dtls.dtlsError() == QDtlsError::InvalidInputParameters);
    CHECK(dtls.dtlsConfiguration().protocol() == QSsl::DtlsV1_2OrLater);
    CHECK(!dtls.doHandshake(&socket, "not empty")); // a client starts with no datagram
    CHECK(dtls.dtlsError() == QDtlsError::InvalidInputParameters);

    CHECK(dtls.writeDatagramEncrypted(&socket, "x") == -1);
    CHECK(dtls.dtlsError() == QDtlsError::InvalidOperation);
    CHECK(dtls.decryptDatagram(&socket, "x").isEmpty());
    CHECK(dtls.dtlsError() == QDtlsError::InvalidOperation);
    CHECK(!dtls.shutdown(&socket));
    CHECK(!dtls.handleTimeout(&socket));
    CHECK(!dtls.resumeHandshake(&socket));
    CHECK(!dtls.abortHandshake(&socket));

    // A server needs a certificate, and starts with the ClientHello.
    QDtls server(QSslSocket::SslServerMode);
    CHECK(server.setPeer(QHostAddress::LocalHost, 4433));
    CHECK(!server.doHandshake(&socket));
    CHECK(server.dtlsError() == QDtlsError::InvalidInputParameters);
    CHECK(!server.doHandshake(&socket, "hello"));
    CHECK(server.dtlsError() == QDtlsError::TlsInitializationError);
    CHECK(server.handshakeState() == QDtls::HandshakeNotStarted);

    // The handshake has started: the peer and the configuration are fixed.
    CHECK(dtls.doHandshake(&socket));
    CHECK(dtls.handshakeState() == QDtls::HandshakeInProgress);
    CHECK(!dtls.setPeer(QHostAddress::LocalHost, 4434));
    CHECK(dtls.dtlsError() == QDtlsError::InvalidOperation);
    CHECK(!dtls.setDtlsConfiguration(QSslConfiguration::defaultDtlsConfiguration()));
    CHECK(!dtls.setPeerVerificationName("x"));
    CHECK(!dtls.doHandshake(&socket)); // going on needs a datagram
    CHECK(dtls.abortHandshake(&socket));
    CHECK(dtls.handshakeState() == QDtls::HandshakeNotStarted);
}

static void testVerifier() {
    QUdpSocket server;
    server.bind(QHostAddress::LocalHost, 0);
    QUdpSocket clientSocket;
    clientSocket.bind(QHostAddress::LocalHost, 0);
    QDtlsClientVerifier verifier;

    CHECK(!verifier.verifyClient(nullptr, "x", QHostAddress::LocalHost, 1));
    CHECK(verifier.dtlsError() == QDtlsError::InvalidInputParameters);
    CHECK(!verifier.verifyClient(&server, QByteArray(), QHostAddress::LocalHost, 1));
    CHECK(!verifier.verifyClient(&server, "garbage", QHostAddress::LocalHost, clientSocket.localPort()));
    CHECK(verifier.dtlsError() == QDtlsError::TlsNonFatalError);

    QDtls client(QSslSocket::SslClientMode);
    client.setPeer(QHostAddress::LocalHost, server.localPort());
    client.setDtlsConfiguration(clientConfiguration());
    CHECK(client.doHandshake(&clientSocket));
    CHECK(waitFor([&] { return server.hasPendingDatagrams(); }));
    const QNetworkDatagram hello = server.receiveDatagram();
    const auto port = static_cast<quint16>(hello.senderPort());

    // No cookie: the verifier answers with one.
    CHECK(!verifier.verifyClient(&server, hello.data(), hello.senderAddress(), port));
    CHECK(verifier.dtlsError() == QDtlsError::NoError);
    CHECK(verifier.verifiedHello().isEmpty());
    CHECK(waitFor([&] { return clientSocket.hasPendingDatagrams(); }));
    const QByteArray request = clientSocket.receiveDatagram().data();
    CHECK(request.at(13) == 3); // HelloVerifyRequest

    // The client sends its ClientHello again with the cookie, which passes.
    CHECK(client.doHandshake(&clientSocket, request));
    CHECK(waitFor([&] { return server.hasPendingDatagrams(); }));
    const QNetworkDatagram second = server.receiveDatagram();
    QtPrivate::Dtls::ClientHello parsed;
    CHECK(QtPrivate::Dtls::parseClientHello(second.data(), &parsed));
    CHECK(!parsed.cookie.isEmpty());
    CHECK(verifier.verifyClient(&server, second.data(), second.senderAddress(), port));
    CHECK(verifier.verifiedHello() == second.data());

    // The cookie belongs to that address and port, and to that secret.
    CHECK(!verifier.verifyClient(&server, second.data(), second.senderAddress(), static_cast<quint16>(port + 1)));
    QDtlsClientVerifier other;
    other.setCookieGeneratorParameters({QCryptographicHash::Sha256, "another secret"});
    CHECK(!other.verifyClient(&server, second.data(), second.senderAddress(), port));
    client.abortHandshake(&clientSocket);
}

static void testHandshake() {
    Server server;
    Client client(server.port());
    CHECK(client.dtls.doHandshake(&client.socket));
    CHECK(waitFor(
        [&] { return client.dtls.isConnectionEncrypted() && server.dtls && server.dtls->isConnectionEncrypted(); }));
    CHECK(server.helloVerifyRequests == 1);
    if (!server.dtls)
        return;
    CHECK(client.dtls.handshakeState() == QDtls::HandshakeComplete);
    CHECK(client.dtls.dtlsError() == QDtlsError::NoError);
    CHECK(client.dtls.peerVerificationErrors().isEmpty());
    CHECK(client.dtls.sessionProtocol() == QSsl::DtlsV1_2);
    CHECK(!client.dtls.sessionCipher().isNull());
    CHECK(client.dtls.dtlsConfiguration().peerCertificate() == g_pki->server.certificate);
    CHECK(server.dtls->sessionProtocol() == QSsl::DtlsV1_2);
    CHECK(server.dtls->sessionCipher().name() == client.dtls.sessionCipher().name());

    // Each datagram stays whole.
    CHECK(client.dtls.writeDatagramEncrypted(&client.socket, "ping") > 4);
    CHECK(client.dtls.writeDatagramEncrypted(&client.socket, "second") > 6);
    CHECK(waitFor([&] { return client.received.size() == 2; }));
    CHECK(server.received == QList<QByteArray>({"ping", "second"}));
    CHECK(client.received == QList<QByteArray>({"PING", "SECOND"}));

    // A forged datagram is dropped.
    QUdpSocket intruder;
    intruder.writeDatagram(QByteArray(40, 'x'), QHostAddress::LocalHost, client.socket.localPort());
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    CHECK(client.dtls.isConnectionEncrypted());

    // Closing: the server learns of it from the close_notify alert.
    CHECK(client.dtls.shutdown(&client.socket));
    CHECK(!client.dtls.isConnectionEncrypted());
    CHECK(client.dtls.handshakeState() == QDtls::HandshakeNotStarted);
    CHECK(waitFor([&] { return !server.dtls->isConnectionEncrypted(); }));
    CHECK(server.lastError == QDtlsError::RemoteClosedConnectionError);
}

static void testServerCookies() {
    // Without the verifier, the server's QDtls asks for the cookie itself.
    {
        Server server;
        server.useVerifier = false;
        Client client(server.port());
        CHECK(client.dtls.doHandshake(&client.socket));
        CHECK(waitFor([&] { return client.dtls.isConnectionEncrypted(); }));
        CHECK(server.dtls && server.dtls->isConnectionEncrypted());
        CHECK(server.helloVerifyRequests == 0);
    }
    // And with cookies turned off, the first ClientHello starts the handshake.
    {
        Server server;
        server.useVerifier = false;
        server.configuration.setDtlsCookieVerificationEnabled(false);
        Client client(server.port());
        CHECK(client.dtls.doHandshake(&client.socket));
        CHECK(waitFor([&] { return client.dtls.isConnectionEncrypted(); }));
        CHECK(server.dtls && server.dtls->isConnectionEncrypted());
    }
    // A verifier whose secret the server's QDtls does not have: the server's QDtls does not accept the cookie and
    // asks for its own. A client on OpenSSL, which has had its HelloVerifyRequest, does not take a second one; one
    // on Mbed TLS does, and the handshake then finishes with the cookie of the server's QDtls.
    {
        const bool mbedTls = QSslSocket::sslLibraryVersionString().startsWith(QString("Mbed TLS"));
        Server server;
        server.verifier.setCookieGeneratorParameters({QCryptographicHash::Sha256, "verifier only"});
        Client client(server.port());
        CHECK(client.dtls.doHandshake(&client.socket));
        if (mbedTls) {
            CHECK(waitFor([&] { return client.dtls.isConnectionEncrypted(); }));
            CHECK(server.helloVerifyRequests == 1);
            CHECK(server.dtls && server.dtls->isConnectionEncrypted());
        } else {
            CHECK(!waitFor([&] { return client.dtls.isConnectionEncrypted(); }, 800));
            CHECK(client.dtls.handshakeState() == QDtls::HandshakeInProgress);
            CHECK(server.dtls && !server.dtls->isConnectionEncrypted());
            client.dtls.abortHandshake(&client.socket);
        }
    }
}

static void testVerification() {
    // A name that the certificate does not have.
    Server server;
    Client client(server.port(), QString("wrong.example"));
    CHECK(client.dtls.doHandshake(&client.socket));
    CHECK(waitFor([&] { return client.dtls.handshakeState() == QDtls::PeerVerificationFailed; }));
    CHECK(client.dtls.dtlsError() == QDtlsError::PeerVerificationError);
    CHECK(!client.dtls.isConnectionEncrypted());
    const QList<QSslError> errors = client.dtls.peerVerificationErrors();
    CHECK(!errors.isEmpty());
    CHECK(errors.first().error() == QSslError::HostNameMismatch);
    CHECK(!client.dtls.doHandshake(&client.socket, "x"));
    CHECK(client.dtls.dtlsError() == QDtlsError::InvalidOperation);
    CHECK(!client.dtls.resumeHandshake(&client.socket)); // nothing ignored yet
    client.dtls.ignoreVerificationErrors(errors);
    CHECK(client.dtls.resumeHandshake(&client.socket));
    CHECK(client.dtls.isConnectionEncrypted());
    CHECK(client.dtls.writeDatagramEncrypted(&client.socket, "after") > 0);
    CHECK(waitFor([&] { return client.received == QList<QByteArray>({"AFTER"}); }));

    // An unknown authority, aborted.
    Server second;
    second.configuration = serverConfiguration(g_pki->selfSigned);
    Client stranger(second.port());
    CHECK(stranger.dtls.doHandshake(&stranger.socket));
    CHECK(waitFor([&] { return stranger.dtls.handshakeState() == QDtls::PeerVerificationFailed; }));
    CHECK(stranger.dtls.abortHandshake(&stranger.socket));
    CHECK(stranger.dtls.handshakeState() == QDtls::HandshakeNotStarted);

    // The same, with the error ignored in advance.
    Server third;
    third.configuration = serverConfiguration(g_pki->selfSigned);
    Client trusting(third.port());
    QSslConfiguration none = QSslConfiguration::defaultDtlsConfiguration();
    none.setPeerVerifyMode(QSslSocket::VerifyNone);
    CHECK(trusting.dtls.setDtlsConfiguration(none));
    CHECK(trusting.dtls.doHandshake(&trusting.socket));
    CHECK(waitFor([&] { return trusting.dtls.isConnectionEncrypted(); }));
}

static void testLossAndMtu() {
    // Nobody answers: the handshake times out, and handleTimeout() sends the ClientHello again.
    QUdpSocket silent;
    silent.bind(QHostAddress::LocalHost, 0);
    QUdpSocket socket;
    socket.bind(QHostAddress::LocalHost, 0);
    QDtls dtls(QSslSocket::SslClientMode);
    dtls.setPeer(QHostAddress::LocalHost, silent.localPort());
    int timeouts = 0;
    QObject::connect(&dtls, &QDtls::handshakeTimeout, [&] {
        ++timeouts;
        CHECK(dtls.handleTimeout(&socket));
    });
    CHECK(dtls.doHandshake(&socket));
    CHECK(waitFor([&] { return timeouts >= 1; }, 4000));
    int hellos = 0;
    CHECK(waitFor([&] {
        while (silent.hasPendingDatagrams()) {
            silent.receiveDatagram();
            ++hellos;
        }
        return hellos >= 2;
    }));
    CHECK(dtls.handshakeState() == QDtls::HandshakeInProgress);
    dtls.abortHandshake(&socket);

    // A small MTU: the server's certificate is sent in fragments, and the handshake still finishes.
    Server server;
    server.mtu = 300;
    Client client(server.port());
    CHECK(client.dtls.doHandshake(&client.socket));
    CHECK(waitFor([&] { return client.dtls.isConnectionEncrypted(); }));
    CHECK(client.handshakeSizes.size() > 3);
    for (qsizetype size : client.handshakeSizes)
        CHECK(size <= 300);
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    TestPki pki;
    g_pki = &pki;
    testRecords();
    testConfiguration();
    testApi();
    testVerifier();
    testHandshake();
    testServerCookies();
    testVerification();
    testLossAndMtu();
    if (g_failures == 0)
        std::puts("all dtls tests passed");
    return g_failures == 0 ? 0 : 1;
}
