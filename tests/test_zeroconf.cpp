// MIT License - see LICENSE
//
// Nt ZeroConf against a stand-in for the Avahi daemon on a private bus, so that nothing depends on the network that
// the tests run in, and nothing is announced on it.
#include <QtCore>
#include <QtDBus/QtDBus>
#include <QtZeroConf/QtZeroConf>
#include <QTest>

#include <cstdio>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

static const QString kAvahi = QStringLiteral("org.freedesktop.Avahi");

static bool waitFor(const std::function<bool()> &done, int ms = 5000) { return QTest::qWaitFor(done, ms); }

struct Bus {
    QProcess daemon;
    QTemporaryDir dir;

    QString start() {
#ifndef NT_DBUS_DAEMON
        return QString();
#else
        if (!dir.isValid())
            return QString();
        const QString config = dir.path() + "/bus.conf";
        QFile f(config);
        if (!f.open(QIODevice::WriteOnly))
            return QString();
        f.write(QStringLiteral("<busconfig><type>session</type><listen>unix:dir=%1</listen>"
                               "<auth>EXTERNAL</auth><policy context=\"default\">"
                               "<allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/>"
                               "<allow own=\"*\"/></policy></busconfig>")
                    .arg(dir.path())
                    .toUtf8());
        f.close();
        daemon.start(QStringLiteral(NT_DBUS_DAEMON), {QStringLiteral("--config-file=") + config,
                                                      QStringLiteral("--nofork"), QStringLiteral("--print-address=1")});
        if (!daemon.waitForStarted(5000))
            return QString();
        while (!daemon.canReadLine())
            if (!daemon.waitForReadyRead(5000))
                return QString();
        return QString::fromUtf8(daemon.readLine().trimmed());
#endif
    }
    ~Bus() {
        if (daemon.state() != QProcess::NotRunning) {
            daemon.kill();
            daemon.waitForFinished(5000);
        }
    }
};

// Answers the calls of Avahi's D-Bus interface that Nt ZeroConf makes, and records them.
class FakeAvahi : public QDBusVirtualObject {
public:
    explicit FakeAvahi(const QDBusConnection &connection) : bus(connection) {}

    QString introspect(const QString &) const override { return QString(); }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override {
        const QString member = message.member();
        const QVariantList args = message.arguments();
        client = message.service();
        if (member == QLatin1String("Free")) {
            freed.append(message.path());
        } else if (member == QLatin1String("ServiceBrowserNew")) {
            browserSignature = message.signature();
            browseProtocol = args.at(1).toInt();
            browseType = args.at(2).toString();
            if (browseType == QLatin1String("bad"))
                return bus.send(message.createErrorReply("org.freedesktop.Avahi.InvalidServiceTypeError", "Bad type"));
            browser = newPath("ServiceBrowser");
            if (early) // as a daemon may that is quicker than its reply
                item("ItemNew", 2, 0, "Early");
            return bus.send(message.createReply(QVariant::fromValue(QDBusObjectPath(browser))));
        } else if (member == QLatin1String("ServiceResolverNew")) {
            const QString path = newPath("ServiceResolver");
            resolvers.insert(resolverKey(args.at(0).toInt(), args.at(1).toInt(), args.at(2).toString()), path);
            return bus.send(message.createReply(QVariant::fromValue(QDBusObjectPath(path))));
        } else if (member == QLatin1String("EntryGroupNew")) {
            group = newPath("EntryGroup");
            return bus.send(message.createReply(QVariant::fromValue(QDBusObjectPath(group))));
        } else if (member == QLatin1String("AddService")) {
            serviceSignature = message.signature();
            service = args;
            names.append(args.at(3).toString());
            if (taken.contains(names.last()))
                return bus.send(message.createErrorReply("org.freedesktop.Avahi.CollisionError", "Local collision"));
            if (args.at(4).toString() == QLatin1String("bad"))
                return bus.send(message.createErrorReply("org.freedesktop.Avahi.InvalidServiceTypeError", "Bad type"));
        } else if (member == QLatin1String("Commit")) {
            bus.send(message.createReply());
            groupState(1);
            groupState(takenElsewhere.contains(names.last()) ? 3 : 2);
            return true;
        } else if (member == QLatin1String("GetAlternativeServiceName")) {
            return bus.send(message.createReply(args.at(0).toString() + "+"));
        }
        return bus.send(message.createReply());
    }

    QString newPath(const char *kind) { return QStringLiteral("/Client1/%1%2").arg(kind, QString::number(++count)); }
    static QString resolverKey(int interface, int protocol, const QString &name) {
        return QStringLiteral("%1/%2/%3").arg(QString::number(interface), QString::number(protocol), name);
    }
    void emitSignal(const QString &path, const char *interface, const char *name, const QVariantList &args) {
        QDBusMessage signal = QDBusMessage::createTargetedSignal(client, path, kAvahi + "." + interface, name);
        signal.setArguments(args);
        bus.send(signal);
    }
    void item(const char *signal, int interface, int protocol, const QString &name) {
        emitSignal(browser, "ServiceBrowser", signal, {interface, protocol, name, browseType, "local", 0U});
    }
    void found(int interface, int protocol, const QString &name, const QString &address, ushort port,
               const QList<QByteArray> &txt = {}) {
        emitSignal(resolvers.value(resolverKey(interface, protocol, name)), "ServiceResolver", "Found",
                   {interface, protocol, name, browseType, "local", "pbx.local", protocol, address,
                    QVariant::fromValue(port), QVariant::fromValue(txt), 0U});
    }
    bool resolving(int interface, int protocol, const QString &name) const {
        return resolvers.contains(resolverKey(interface, protocol, name));
    }
    void groupState(int state) { emitSignal(group, "EntryGroup", "StateChanged", {state, ""}); }
    void serverState(int state) { emitSignal("/", "Server", "StateChanged", {state, ""}); }

    QDBusConnection bus;
    QString client;
    int count = 0;
    bool early = false;
    QString browser, browseType, browserSignature;
    int browseProtocol = -2;
    QHash<QString, QString> resolvers;
    QString group, serviceSignature;
    QVariantList service;
    QStringList names, taken, takenElsewhere, freed;
};

struct Log {
    explicit Log(QZeroConf &z) {
        QObject::connect(&z, &QZeroConf::serviceAdded, &z, [this](const QZeroConfService &s) { added.append(s); });
        QObject::connect(&z, &QZeroConf::serviceUpdated, &z, [this](const QZeroConfService &s) { updated.append(s); });
        QObject::connect(&z, &QZeroConf::serviceRemoved, &z, [this](const QZeroConfService &s) { removed.append(s); });
        QObject::connect(&z, &QZeroConf::error, &z, [this](QZeroConf::error_t e) { errors.append(e); });
        QObject::connect(&z, &QZeroConf::servicePublished, &z, [this] { ++published; });
        QObject::connect(&z, &QZeroConf::serviceNameChanged, &z, [this](const QString &n) { renamed.append(n); });
    }
    QList<QZeroConfService> added, updated, removed;
    QList<QZeroConf::error_t> errors;
    int published = 0;
    QStringList renamed;
};

static void testBrowse(FakeAvahi &avahi) {
    QZeroConf z;
    Log log(z);
    CHECK(!z.browserExists());
    z.startBrowser("_sip._udp");
    CHECK(z.browserExists());
    CHECK(waitFor([&] { return !avahi.browser.isEmpty(); }));
    CHECK(avahi.browserSignature == "iissu" && avahi.browseType == "_sip._udp" && avahi.browseProtocol == 0);

    // A second browser is refused, and the first goes on.
    z.startBrowser("_http._tcp");
    CHECK(log.errors == QList<QZeroConf::error_t>{QZeroConf::browserFailed});
    CHECK(z.browserExists());

    avahi.item("ItemNew", 2, 0, QStringLiteral("Büro PBX"));
    CHECK(waitFor([&] { return avahi.resolving(2, 0, QStringLiteral("Büro PBX")); }));
    CHECK(log.added.isEmpty());
    avahi.found(2, 0, QStringLiteral("Büro PBX"), "192.0.2.10", 5060,
                {"transport=udp", "secure", "empty=", "a=b=c", "transport=tcp", "=x", QByteArray("bin=\0\xff", 6)});
    CHECK(waitFor([&] { return log.added.size() == 1; }));
    const QZeroConfService pbx = log.added.value(0);
    if (pbx.isNull())
        return;
    CHECK(pbx->name() == QStringLiteral("Büro PBX") && pbx->type() == "_sip._udp" && pbx->domain() == "local");
    CHECK(pbx->host() == "pbx.local" && pbx->ip() == QHostAddress("192.0.2.10") && pbx->port() == 5060);
    CHECK(pbx->interfaceIndex() == 2);
    const QMap<QByteArray, QByteArray> txt = pbx->txt();
    CHECK(txt.size() == 5 && txt.value("transport") == "udp" && txt.value("a") == "b=c");
    CHECK(txt.contains("secure") && txt.value("secure").isEmpty() && txt.contains("empty"));
    CHECK(txt.value("bin") == QByteArray("\0\xff", 2));
    CHECK(QZeroConfServiceData::staticMetaObject.indexOfProperty("host") >= 0);
    QString text;
    QDebug(&text) << pbx;
    CHECK(text.contains("192.0.2.10") && text.contains("5060"));

    // The same again says nothing; a new port is an update of the same object.
    avahi.found(2, 0, QStringLiteral("Büro PBX"), "192.0.2.10", 5060,
                {"transport=udp", "secure", "empty=", "a=b=c", QByteArray("bin=\0\xff", 6)});
    avahi.found(2, 0, QStringLiteral("Büro PBX"), "192.0.2.10", 5070);
    CHECK(waitFor([&] { return !log.updated.isEmpty(); }));
    CHECK(log.updated.size() == 1 && log.updated.first() == pbx && pbx->port() == 5070 && pbx->txt().isEmpty());

    // One that is never resolved is not reported, neither when it comes nor when it goes.
    avahi.item("ItemNew", 2, 0, "Silent");
    CHECK(waitFor([&] { return avahi.resolving(2, 0, "Silent"); }));
    const QString silent = avahi.resolvers.value(FakeAvahi::resolverKey(2, 0, "Silent"));
    avahi.item("ItemRemove", 2, 0, "Silent");
    CHECK(waitFor([&] { return avahi.freed.contains(silent); }));

    avahi.item("ItemRemove", 2, 0, QStringLiteral("Büro PBX"));
    CHECK(waitFor([&] { return !log.removed.isEmpty(); }));
    CHECK(log.removed == QList<QZeroConfService>{pbx} && log.added.size() == 1);

    const QString browser = avahi.browser;
    z.stopBrowser();
    CHECK(!z.browserExists());
    CHECK(waitFor([&] { return avahi.freed.contains(browser); }));

    z.startBrowser("bad");
    CHECK(waitFor([&] { return log.errors.size() == 2; }));
    CHECK(log.errors.last() == QZeroConf::browserFailed && !z.browserExists());

    // Stopped before the daemon has answered: the object that it makes is given back.
    avahi.browser.clear();
    z.startBrowser("_sip._udp");
    z.stopBrowser();
    CHECK(waitFor([&] { return !avahi.browser.isEmpty() && avahi.freed.contains(avahi.browser); }));
}

static void testBothProtocols(FakeAvahi &avahi) {
    QZeroConf z;
    Log log(z);
    avahi.early = true; // the signal is sent before the reply that names the browser
    z.startBrowser("_sip._udp", QAbstractSocket::AnyIPProtocol);
    CHECK(waitFor([&] { return avahi.resolving(2, 0, "Early"); }));
    avahi.early = false;
    CHECK(avahi.browseProtocol == -1);
    avahi.item("ItemNew", 2, 1, "Early");
    avahi.item("ItemNew", 3, 0, "Early");
    CHECK(waitFor([&] { return avahi.resolving(2, 1, "Early") && avahi.resolving(3, 0, "Early"); }));
    avahi.found(2, 0, "Early", "192.0.2.10", 5060);
    CHECK(waitFor([&] { return log.added.size() == 1; }));
    avahi.found(2, 1, "Early", "2001:db8::10", 5060);
    CHECK(waitFor([&] { return log.updated.size() == 1; }));
    CHECK(log.updated.value(0) == log.added.value(0));
    if (log.added.isEmpty())
        return;
    CHECK(log.added.value(0)->ip() == QHostAddress("2001:db8::10"));
    // The same service on another network interface is another one.
    avahi.found(3, 0, "Early", "198.51.100.10", 5060);
    CHECK(waitFor([&] { return log.added.size() == 2; }));
    CHECK(log.added.last()->interfaceIndex() == 3);

    // It is gone when both protocols are.
    avahi.item("ItemRemove", 2, 1, "Early");
    CHECK(waitFor([&] { return log.updated.size() == 2; }));
    CHECK(log.removed.isEmpty() && log.added.first()->ip() == QHostAddress("192.0.2.10"));
    avahi.item("ItemRemove", 2, 0, "Early");
    CHECK(waitFor([&] { return log.removed.size() == 1; }));
    CHECK(log.removed.value(0) == log.added.value(0));
}

static void testPublish(FakeAvahi &avahi) {
    QZeroConf z;
    Log log(z);
    z.addServiceTxtRecord("dropped", "x");
    z.clearServiceTxtRecords();
    z.addServiceTxtRecord("Qt", "The Best!");
    z.addServiceTxtRecord("nameOnly");
    z.addServiceTxtRecord("", "no name");
    z.addServiceTxtRecord("long", QString(300, 'x'));
    z.startServicePublish("Test", "_test._tcp", "local", 12345);
    CHECK(z.publishExists() && log.published == 0);
    CHECK(waitFor([&] { return log.published == 1; }));
    CHECK(avahi.serviceSignature == "iiussssqaay");
    CHECK(avahi.service.value(0).toInt() == -1 && avahi.service.value(3).toString() == "Test" &&
          avahi.service.value(4).toString() == "_test._tcp" && avahi.service.value(5).toString() == "local" &&
          avahi.service.value(7).toUInt() == 12345);
    CHECK(qdbus_cast<QList<QByteArray>>(avahi.service.value(8)) == QList<QByteArray>({"Qt=The Best!", "nameOnly"}));

    // Only one at a time.
    z.startServicePublish("Other", "_test._tcp", "local", 1);
    CHECK(log.errors == QList<QZeroConf::error_t>{QZeroConf::serviceRegistrationFailed} && z.publishExists());

    // The host changes its name: the service is withdrawn, and registered again without a word.
    const QString first = avahi.group;
    avahi.serverState(1);
    CHECK(waitFor([&] { return avahi.freed.contains(first); }));
    avahi.serverState(2);
    CHECK(waitFor([&] { return avahi.names.size() == 2 && avahi.group != first; }));
    QTest::qWait(50);
    CHECK(log.published == 1 && log.renamed.isEmpty());

    const QString second = avahi.group;
    z.stopServicePublish();
    CHECK(!z.publishExists());
    CHECK(waitFor([&] { return avahi.freed.contains(second); }));

    // Taken on this host, then on the network, then free.
    avahi.names.clear();
    avahi.taken = QStringList{"Test"};
    avahi.takenElsewhere = QStringList{"Test+"};
    z.startServicePublish("Test", "_test._tcp", nullptr, 12345, 4);
    CHECK(waitFor([&] { return log.published == 2; }));
    CHECK(log.renamed == QStringList{"Test++"} && avahi.names == QStringList({"Test", "Test+", "Test++"}));
    CHECK(avahi.service.value(0).toInt() == 4 && avahi.service.value(5).toString().isEmpty());
    z.stopServicePublish();

    // No name is free.
    avahi.takenElsewhere.clear();
    for (QString name = "Test"; name.size() < 30; name += '+')
        avahi.taken.append(name);
    z.startServicePublish("Test", "_test._tcp", "local", 12345);
    CHECK(waitFor([&] { return log.errors.size() == 2; }));
    CHECK(log.errors.last() == QZeroConf::serviceNameCollision && !z.publishExists());
    avahi.taken.clear();

    z.startServicePublish("Test", "bad", "local", 12345);
    CHECK(waitFor([&] { return log.errors.size() == 3; }));
    CHECK(log.errors.last() == QZeroConf::serviceRegistrationFailed && !z.publishExists());
    z.startServicePublish(nullptr, "_test._tcp", "local", 12345);
    CHECK(log.errors.size() == 4 && !z.publishExists());
}

static void testDaemonRestart(FakeAvahi &avahi) {
    QZeroConf z;
    Log log(z);
    z.startServicePublish("Test", "_test._tcp", "local", 1);
    z.startBrowser("_sip._udp");
    avahi.browser.clear();
    CHECK(waitFor([&] { return log.published == 1 && !avahi.browser.isEmpty(); }));
    avahi.resolvers.clear();
    avahi.item("ItemNew", 2, 0, "PBX");
    CHECK(waitFor([&] { return avahi.resolving(2, 0, "PBX"); }));
    avahi.found(2, 0, "PBX", "192.0.2.10", 5060);
    CHECK(waitFor([&] { return log.added.size() == 1; }));

    CHECK(avahi.bus.unregisterService(kAvahi));
    CHECK(waitFor([&] { return log.removed.size() == 1; }));
    CHECK(z.browserExists() && z.publishExists() && log.errors.isEmpty());
    avahi.browser.clear();
    avahi.names.clear();
    CHECK(avahi.bus.registerService(kAvahi));
    CHECK(waitFor([&] { return !avahi.browser.isEmpty() && avahi.names.size() == 1; }));
    avahi.resolvers.clear();
    avahi.item("ItemNew", 2, 0, "PBX");
    CHECK(waitFor([&] { return avahi.resolving(2, 0, "PBX"); }));
    avahi.found(2, 0, "PBX", "192.0.2.10", 5060);
    CHECK(waitFor([&] { return log.added.size() == 2; }));
    CHECK(log.published == 1);
}

// The object may be deleted by what its signals are connected to.
static void testDeleteInSlot(FakeAvahi &avahi) {
    auto *z = new QZeroConf;
    bool deleted = false;
    QObject::connect(z, &QZeroConf::serviceAdded, [&](const QZeroConfService &) {
        delete z;
        deleted = true;
    });
    avahi.browser.clear();
    avahi.resolvers.clear();
    z->startBrowser("_sip._udp");
    CHECK(waitFor([&] { return !avahi.browser.isEmpty(); }));
    avahi.item("ItemNew", 2, 0, "PBX");
    CHECK(waitFor([&] { return avahi.resolving(2, 0, "PBX"); }));
    avahi.found(2, 0, "PBX", "192.0.2.10", 5060);
    CHECK(waitFor([&] { return deleted; }));
    CHECK(waitFor([&] { return avahi.freed.contains(avahi.browser); }));
}

static void testNoDaemon() {
    QZeroConf z;
    Log log(z);
    z.startBrowser("_sip._udp");
    z.startServicePublish("Test", "_test._tcp", "local", 1);
    CHECK(waitFor([&] { return log.errors.size() == 2; }));
    CHECK(log.errors.contains(QZeroConf::browserFailed) && log.errors.contains(QZeroConf::serviceRegistrationFailed));
    CHECK(!z.browserExists() && !z.publishExists());
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Bus bus;
    const QString address = bus.start();
    if (address.isEmpty()) {
        std::printf("SKIP the Nt ZeroConf tests: they need dbus-daemon\n");
        return 0;
    }
    // Nt ZeroConf uses the system bus, which is this one from here on.
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", address.toUtf8());
    testNoDaemon();
    FakeAvahi avahi(QDBusConnection::connectToBus(address, "avahi"));
    CHECK(avahi.bus.registerVirtualObject("/", &avahi, QDBusConnection::SubPath));
    CHECK(avahi.bus.registerService(kAvahi));
    if (g_failures != 0)
        return 1; // nothing below can work
    testBrowse(avahi);
    testBothProtocols(avahi);
    testPublish(avahi);
    testDaemonRestart(avahi);
    testDeleteInSlot(avahi);
    if (g_failures == 0)
        std::printf("All Nt ZeroConf tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
