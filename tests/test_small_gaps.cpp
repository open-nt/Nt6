// MIT License - see LICENSE
//
// Small pieces of the Qt 6 API: QModelRoleData and multiData(), QHashSeed, the QFlags additions, QIncompatibleFlag,
// QVariantConstPointer, QPasswordDigestor, QHttp1Configuration, QHstsPolicy with QNetworkAccessManager's strict
// transport security, and QSqlDriverPlugin.
#include <QtCore>
#include <QtNetwork>
#include <QtSql>

#include "sqldriverplugin.h"

#include <array>
#include <cstdio>
#include <vector>

Q_IMPORT_PLUGIN(FakeSqlDriverPlugin)

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

// A model that counts how often data() and multiData() are called.
class CountingModel : public QAbstractListModel {
public:
    int dataCalls = 0;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override { return parent.isValid() ? 0 : 3; }
    QVariant data(const QModelIndex &index, int role) const override {
        ++const_cast<CountingModel *>(this)->dataCalls;
        if (role == Qt::DisplayRole)
            return QStringLiteral("row %1").arg(index.row());
        if (role == Qt::UserRole)
            return index.row() * 10;
        return QVariant();
    }
};

// A model that fills all roles in one go.
class BulkModel : public CountingModel {
public:
    int multiCalls = 0;
    void multiData(const QModelIndex &index, QModelRoleDataSpan span) const override {
        ++const_cast<BulkModel *>(this)->multiCalls;
        for (QModelRoleData &rd : span)
            rd.setData(QStringLiteral("bulk %1/%2").arg(index.row()).arg(rd.role()));
    }
};

void testModelRoleData() {
    QModelRoleData rd(Qt::ToolTipRole);
    CHECK(rd.role() == Qt::ToolTipRole);
    CHECK(!rd.data().isValid());
    rd.setData(42);
    CHECK(rd.data().toInt() == 42);
    rd.clearData();
    CHECK(!rd.data().isValid());

    std::array<QModelRoleData, 3> roles = {QModelRoleData(Qt::DisplayRole), QModelRoleData(Qt::UserRole),
                                           QModelRoleData(Qt::DecorationRole)};
    QModelRoleDataSpan span(roles);
    CHECK(span.size() == 3);
    CHECK(span.length() == 3);
    CHECK(span.data() == roles.data());
    CHECK(span.end() - span.begin() == 3);
    CHECK(span[1].role() == Qt::UserRole);
    CHECK(span.dataForRole(Qt::UserRole) == &roles[1].data());
    CHECK(span.dataForRole(Qt::ToolTipRole) == nullptr);

    QModelRoleDataSpan single(rd);
    CHECK(single.size() == 1 && single.data() == &rd);
    CHECK(QModelRoleDataSpan().size() == 0);
    std::vector<QModelRoleData> vec{QModelRoleData(Qt::DisplayRole)};
    CHECK(QModelRoleDataSpan(vec).size() == 1);
    QList<QModelRoleData> list{QModelRoleData(Qt::DisplayRole), QModelRoleData(Qt::EditRole)};
    CHECK(QModelRoleDataSpan(list).size() == 2);
    CHECK(QModelRoleDataSpan(list.data(), 1).size() == 1);

    // The default multiData() calls data() once per role.
    CountingModel model;
    const QModelIndex index = model.index(2, 0);
    index.multiData(span);
    CHECK(model.dataCalls == 3);
    CHECK(roles[0].data().toString() == QStringLiteral("row 2"));
    CHECK(roles[1].data().toInt() == 20);
    CHECK(!roles[2].data().isValid());

    // A persistent index forwards to the model too, and an invalid index changes nothing.
    QPersistentModelIndex persistent(model.index(1, 0));
    persistent.multiData(span);
    CHECK(roles[1].data().toInt() == 10);
    QModelIndex().multiData(span);
    CHECK(roles[1].data().toInt() == 10);

    // A model's own multiData() is used.
    BulkModel bulk;
    bulk.index(0, 0).multiData(span);
    CHECK(bulk.multiCalls == 1);
    CHECK(bulk.dataCalls == 0);
    CHECK(roles[2].data().toString() == QStringLiteral("bulk 0/%1").arg(int(Qt::DecorationRole)));

    // Through a proxy, the source model's data arrives.
    QIdentityProxyModel proxy;
    proxy.setSourceModel(&model);
    proxy.index(0, 0).multiData(span);
    CHECK(roles[0].data().toString() == QStringLiteral("row 0"));
}

void testHashSeed() {
    QHashSeed seed(1234);
    CHECK(std::size_t(seed) == 1234);
    CHECK(std::size_t(QHashSeed()) == 0);
    QHashSeed::resetRandomGlobalSeed();
    const std::size_t first = QHashSeed::globalSeed();
    CHECK(first != 0);
    CHECK(QHashSeed::globalSeed() == first); // stays the same
    QHashSeed::setDeterministicGlobalSeed();
    CHECK(QHashSeed::globalSeed() == 0);
    CHECK(qHash(QStringLiteral("abc"), QHashSeed::globalSeed()) == qHash(QStringLiteral("abc"), 0));
    QHashSeed::resetRandomGlobalSeed();
    CHECK(QHashSeed::globalSeed() != 0);
}

enum class Option { A = 0x1, B = 0x2, C = 0x4 };
Q_DECLARE_FLAGS(Options, Option)
Q_DECLARE_OPERATORS_FOR_FLAGS(Options)

struct Legacy {
    enum Mode { Read = 0x1, Write = 0x2 };
    Q_DECLARE_FLAGS(Modes, Mode)
};
Q_DECLARE_OPERATORS_FOR_FLAGS(Legacy::Modes)
Q_DECLARE_INCOMPATIBLE_FLAGS(Legacy::Modes)

void testFlags() {
    constexpr Options list{Option::A, Option::C};
    static_assert(list.testFlag(Option::A) && !list.testFlag(Option::B) && list.testFlag(Option::C));
    CHECK(Options({}) == Options());
    Options toggled = list ^ Option::A;
    CHECK(toggled == Option::C);
    toggled ^= Option::B;
    CHECK(toggled.toInt() == 0x6);
    const Options fromFlag = Options(QFlag(0x3));
    CHECK(fromFlag.testFlag(Option::A) && fromFlag.testFlag(Option::B));
    const Legacy::Modes modes = Legacy::Read | Legacy::Write;
    CHECK(modes.toInt() == 3);

    // Combining an enum value with an int gives a QIncompatibleFlag: an int, but not a QFlags.
    const auto mixed = Legacy::Read | 0x8;
    static_assert(std::is_same_v<std::remove_const_t<decltype(mixed)>, QIncompatibleFlag>);
    static_assert(!std::is_convertible_v<QIncompatibleFlag, Legacy::Modes>);
    CHECK(int(mixed) == 0x9);
    constexpr QIncompatibleFlag explicitFlag(5);
    static_assert(int(explicitFlag) == 5);
}

void testVariantConstPointer() {
    const QVariantConstPointer p(QVariant(QStringLiteral("hello")));
    CHECK((*p).toString() == QStringLiteral("hello"));
    CHECK(p->toString().size() == 5);
    CHECK(p->metaType() == QMetaType::fromType<QString>());
}

void testPasswordDigestor() {
    using QPasswordDigestor::deriveKeyPbkdf1;
    using QPasswordDigestor::deriveKeyPbkdf2;
    // RFC 6070.
    CHECK(deriveKeyPbkdf2(QCryptographicHash::Sha1, "password", "salt", 1, 20).toHex() ==
          "0c60c80f961f0e71f3a9b524af6012062fe037a6");
    CHECK(deriveKeyPbkdf2(QCryptographicHash::Sha1, "password", "salt", 2, 20).toHex() ==
          "ea6c014dc72d6f8ccd1ed92ace1d41f0d8de8957");
    CHECK(deriveKeyPbkdf2(QCryptographicHash::Sha1, "password", "salt", 4096, 20).toHex() ==
          "4b007901b765489abead49d926f721d065a429c1");
    CHECK(deriveKeyPbkdf2(QCryptographicHash::Sha1, "passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt",
                          4096, 25)
              .toHex() == "3d2eec4fe41c849b80c8d83662c0e44a8b291a964cf2f07038");
    CHECK(deriveKeyPbkdf2(QCryptographicHash::Sha256, "password", "salt", 4096, 32).toHex() ==
          "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    CHECK(deriveKeyPbkdf2(QCryptographicHash::Sha1, "password", "salt", 0, 20).isEmpty());
    CHECK(deriveKeyPbkdf2(QCryptographicHash::Sha1, "password", "salt", 1, 0).isEmpty());

    CHECK(deriveKeyPbkdf1(QCryptographicHash::Sha1, "password", "salt", 2, 16).toHex() ==
          "47e97e39e2b32b15eb9278e53f7bfca5");
    CHECK(deriveKeyPbkdf1(QCryptographicHash::Md5, "password", "saltsalt", 1000, 16).toHex() ==
          "8006de5d2a5d15f9bbdb8f40196d5af1");
    CHECK(deriveKeyPbkdf1(QCryptographicHash::Sha1, "password", "salt", 1, 21).isEmpty()); // longer than SHA-1
    CHECK(deriveKeyPbkdf1(QCryptographicHash::Sha256, "password", "salt", 1, 16).isEmpty());
    CHECK(deriveKeyPbkdf1(QCryptographicHash::Md5, "password", "salt", -1, 16).isEmpty());
}

void testHttp1Configuration() {
    QHttp1Configuration config;
    CHECK(config.numberOfConnectionsPerHost() == 6);
    config.setNumberOfConnectionsPerHost(2);
    CHECK(config.numberOfConnectionsPerHost() == 2);
    config.setNumberOfConnectionsPerHost(0);
    config.setNumberOfConnectionsPerHost(256);
    CHECK(config.numberOfConnectionsPerHost() == 2);
    QHttp1Configuration other;
    CHECK(config != other);
    CHECK(qHash(other) == qHash(QHttp1Configuration()));
    other.swap(config);
    CHECK(other.numberOfConnectionsPerHost() == 2 && config.numberOfConnectionsPerHost() == 6);

    QNetworkRequest request(QUrl(QStringLiteral("http://example.com/")));
    CHECK(request.http1Configuration() == QHttp1Configuration());
    request.setHttp1Configuration(other);
    CHECK(request.http1Configuration().numberOfConnectionsPerHost() == 2);
}

void testHstsPolicy() {
    const QDateTime later = QDateTime::currentDateTimeUtc().addDays(1);
    QHstsPolicy policy(later, QHstsPolicy::IncludeSubDomains, QStringLiteral("Example.COM"));
    CHECK(policy.host() == QStringLiteral("example.com"));
    CHECK(policy.includesSubDomains());
    CHECK(policy.expiry() == later);
    CHECK(!policy.isExpired());
    QHstsPolicy copy = policy;
    CHECK(copy == policy);
    copy.setIncludesSubDomains(false);
    CHECK(copy != policy);
    copy.setExpiry(QDateTime::currentDateTimeUtc().addSecs(-1));
    CHECK(copy.isExpired());
    CHECK(QHstsPolicy().isExpired());
    CHECK(QHstsPolicy().host().isEmpty());
    copy.setHost(QStringLiteral("other.org"));
    CHECK(copy.host() == QStringLiteral("other.org"));
    copy.swap(policy);
    CHECK(policy.host() == QStringLiteral("other.org") && copy.host() == QStringLiteral("example.com"));
}

// A one-shot HTTP server that records the request line it got and answers with a redirect to the given URL.
class RedirectServer : public QTcpServer {
public:
    QByteArray requestLine;
    QByteArray location;
    RedirectServer() {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                const QByteArray all = socket->readAll();
                if (requestLine.isEmpty())
                    requestLine = all.left(all.indexOf("\r\n"));
                socket->write("HTTP/1.1 302 Found\r\nLocation: " + location +
                              "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                socket->disconnectFromHost();
            });
        });
    }
};

void testStrictTransportSecurity() {
    QNetworkAccessManager manager;
    CHECK(!manager.isStrictTransportSecurityEnabled());
    CHECK(manager.strictTransportSecurityHosts().isEmpty());

    const QDateTime later = QDateTime::currentDateTimeUtc().addDays(30);
    manager.addStrictTransportSecurityHosts(
        {QHstsPolicy(later, QHstsPolicy::IncludeSubDomains, QStringLiteral("secure.test")),
         QHstsPolicy(later, {}, QStringLiteral("exact.test")),
         QHstsPolicy(QDateTime(), {}, QStringLiteral("gone.test"))});
    CHECK(manager.strictTransportSecurityHosts().size() == 2);
    // A newer policy replaces the one for the same host, an expired one removes it.
    manager.addStrictTransportSecurityHosts({QHstsPolicy(later, {}, QStringLiteral("SECURE.test"))});
    CHECK(manager.strictTransportSecurityHosts().size() == 2);
    manager.addStrictTransportSecurityHosts(
        {QHstsPolicy(later, QHstsPolicy::IncludeSubDomains, QStringLiteral("secure.test"))});
    manager.addStrictTransportSecurityHosts({QHstsPolicy(QDateTime(), {}, QStringLiteral("exact.test"))});
    CHECK(manager.strictTransportSecurityHosts().size() == 1);
    manager.addStrictTransportSecurityHosts({QHstsPolicy(later, {}, QStringLiteral("exact.test"))});

    // Disabled, URLs are left alone.
    {
        QNetworkReply *reply = manager.get(QNetworkRequest(QUrl(QStringLiteral("http://secure.test/a"))));
        CHECK(reply->url().scheme() == QStringLiteral("http"));
        reply->abort();
        delete reply;
    }
    manager.setStrictTransportSecurityEnabled(true);
    CHECK(manager.isStrictTransportSecurityEnabled());
    const auto upgraded = [&manager](const char *url) {
        QNetworkReply *reply = manager.get(QNetworkRequest(QUrl(QString::fromLatin1(url))));
        const QUrl result = reply->url();
        reply->abort();
        delete reply;
        return result;
    };
    CHECK(upgraded("http://secure.test/a") == QUrl(QStringLiteral("https://secure.test/a")));
    CHECK(upgraded("http://www.secure.test:80/b") == QUrl(QStringLiteral("https://www.secure.test:443/b")));
    CHECK(upgraded("http://secure.test:8080/") == QUrl(QStringLiteral("https://secure.test:8080/")));
    CHECK(upgraded("http://exact.test/") == QUrl(QStringLiteral("https://exact.test/")));
    CHECK(upgraded("http://sub.exact.test/").scheme() == QStringLiteral("http")); // no subdomains
    CHECK(upgraded("http://notsecure.test/").scheme() == QStringLiteral("http"));
    CHECK(upgraded("http://127.0.0.1/").scheme() == QStringLiteral("http"));

    // A redirect to a host with a policy is upgraded too: here to https on a port where nothing answers TLS, so the
    // reply fails, but after the redirect it was sent to https.
    RedirectServer server;
    CHECK(server.listen(QHostAddress::LocalHost));
    server.location = "http://localhost.secure.test:" + QByteArray::number(server.serverPort()) + "/next";
    QNetworkReply *reply =
        manager.get(QNetworkRequest(QUrl(QStringLiteral("http://127.0.0.1:%1/start").arg(server.serverPort()))));
    QList<QUrl> redirects;
    QObject::connect(reply, &QNetworkReply::redirected, [&redirects](const QUrl &url) { redirects.append(url); });
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK(reply->isFinished());
    CHECK(server.requestLine == "GET /start HTTP/1.1");
#ifndef QT_NO_SSL
    CHECK(redirects.size() == 1);
    if (!redirects.isEmpty())
        CHECK(redirects.first().scheme() == QStringLiteral("https"));
#else
    // Without TLS the upgraded target's scheme is not supported, so the redirect is refused rather than followed
    // over plain http.
    CHECK(redirects.isEmpty());
    CHECK(reply->error() == QNetworkReply::InsecureRedirectError);
#endif
    delete reply;
}

void testSqlDriverPlugin() {
    CHECK(QSqlDatabase::drivers().contains(QStringLiteral("NTFAKEDB")));
    CHECK(QSqlDatabase::isDriverAvailable(QStringLiteral("NTFAKEDB")));
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("NTFAKEDB"), QStringLiteral("fake"));
        CHECK(db.isValid());
        CHECK(dynamic_cast<NtTest::FakeSqlDriver *>(db.driver()) != nullptr);
        CHECK(db.open());
        db.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("fake"));
    // A plugin whose key does not match makes nothing.
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("NTNOSUCHDB"), QStringLiteral("none"));
        CHECK(!db.isValid() || dynamic_cast<NtTest::FakeSqlDriver *>(db.driver()) == nullptr);
    }
    QSqlDatabase::removeDatabase(QStringLiteral("none"));
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testModelRoleData();
    testHashSeed();
    testFlags();
    testVariantConstPointer();
    testPasswordDigestor();
    testHttp1Configuration();
    testHstsPolicy();
    testStrictTransportSecurity();
    testSqlDriverPlugin();
    if (g_failures == 0)
        std::printf("All small gap tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
