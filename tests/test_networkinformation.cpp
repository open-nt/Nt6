// MIT License - see LICENSE
// QNetworkInformation: how the Linux backend judges made-up interfaces, loading backends, the signals, and the
// netlink backend on the machine that runs the test.
#include <QtCore>
#include <QtNetwork>

#include "qnetworkinformation_p.h"

#include <cstdio>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using Reachability = QNetworkInformation::Reachability;
using Medium = QNetworkInformation::TransportMedium;
using QtPrivate::NetworkInformation::Link;

static Link link(const char *name, bool running, Medium medium = Medium::Ethernet) {
    Link l;
    l.name = QString::fromLatin1(name);
    l.running = running;
    l.medium = medium;
    return l;
}

static void testEvaluate() {
    using QtPrivate::NetworkInformation::evaluate;
    CHECK(evaluate({}).reachability == Reachability::Disconnected);
    CHECK(evaluate({}).medium == Medium::Unknown);

    Link lo = link("lo", true, Medium::Unknown);
    lo.loopback = true;
    lo.globalAddress = true;
    lo.defaultRoute = true; // never counts
    CHECK(evaluate({lo}).reachability == Reachability::Disconnected);

    Link eth = link("eth0", false);
    eth.globalAddress = true;
    eth.defaultRoute = true;
    CHECK(evaluate({lo, eth}).reachability == Reachability::Disconnected); // no carrier

    Link bare = link("eth0", true);
    CHECK(evaluate({lo, bare}).reachability == Reachability::Local);
    bare.linkLocalAddress = true;
    CHECK(evaluate({lo, bare}).reachability == Reachability::Local);
    CHECK(evaluate({lo, bare}).medium == Medium::Unknown);

    Link site = link("eth0", true);
    site.globalAddress = true;
    CHECK(evaluate({lo, site}).reachability == Reachability::Site);

    Link online = site;
    online.defaultRoute = true;
    online.mainTable = true;
    online.metric = 100;
    CHECK(evaluate({lo, online}).reachability == Reachability::Online);
    CHECK(evaluate({lo, online}).medium == Medium::Ethernet);

    // The default route with the lower metric decides the medium.
    Link wifi = link("wlan0", true, Medium::WiFi);
    wifi.globalAddress = true;
    wifi.defaultRoute = true;
    wifi.mainTable = true;
    wifi.metric = 600;
    CHECK(evaluate({online, wifi}).medium == Medium::Ethernet);
    wifi.metric = 50;
    CHECK(evaluate({online, wifi}).medium == Medium::WiFi);

    // A default route in the table of a policy rule loses to one of the main table, whatever the metrics.
    Link vpn = link("tun0", true, Medium::Unknown);
    vpn.defaultRoute = true;
    vpn.metric = 0;
    CHECK(evaluate({online, vpn}).medium == Medium::Ethernet);
    CHECK(evaluate({vpn}).reachability == Reachability::Online);
    CHECK(evaluate({vpn}).medium == Medium::Unknown);
}

static void testMedium() {
    using QtPrivate::NetworkInformation::mediumOf;
    CHECK(mediumOf(1, "DEVTYPE=wlan\nINTERFACE=wlp2s0\n", false, "wlp2s0") == Medium::WiFi);
    CHECK(mediumOf(1, "INTERFACE=wlan0\n", true, "wlan0") == Medium::WiFi);
    CHECK(mediumOf(1, "INTERFACE=enp3s0\nIFINDEX=2\n", false, "enp3s0") == Medium::Ethernet);
    CHECK(mediumOf(1, "DEVTYPE=bridge\n", false, "br0") == Medium::Ethernet);
    CHECK(mediumOf(519, "DEVTYPE=wwan\n", false, "wwan0") == Medium::Cellular);
    CHECK(mediumOf(519, QByteArray(), false, "rmnet_data0") == Medium::Cellular);
    CHECK(mediumOf(1, "DEVTYPE=bluetooth\n", false, "bnep0") == Medium::Bluetooth);
    CHECK(mediumOf(65534, QByteArray(), false, "tun0") == Medium::Unknown);
    CHECK(mediumOf(512, QByteArray(), false, "ppp0") == Medium::Unknown);
}

// A backend that the test drives.
class FakeBackend : public QNetworkInformationBackend {
public:
    QString name() const override { return QStringLiteral("fake"); }
    QNetworkInformation::Features featuresSupported() const override {
        return QNetworkInformation::Feature::Reachability | QNetworkInformation::Feature::CaptivePortal |
               QNetworkInformation::Feature::TransportMedium | QNetworkInformation::Feature::Metered;
    }
    using QNetworkInformationBackend::setBehindCaptivePortal;
    using QNetworkInformationBackend::setMetered;
    using QNetworkInformationBackend::setReachability;
    using QNetworkInformationBackend::setTransportMedium;
};

static FakeBackend *g_fake = nullptr;

static void testLoading() {
    QtPrivate::NetworkInformation::BackendFactory factory;
    factory.name = QStringLiteral("fake");
    factory.features = QNetworkInformation::Feature::Reachability | QNetworkInformation::Feature::CaptivePortal |
                       QNetworkInformation::Feature::TransportMedium | QNetworkInformation::Feature::Metered;
    factory.create = [] {
        auto backend = std::make_unique<FakeBackend>();
        g_fake = backend.get();
        return std::unique_ptr<QNetworkInformationBackend>(std::move(backend));
    };
    QtPrivate::NetworkInformation::registerBackend(factory);
    CHECK(QNetworkInformation::availableBackends().contains("fake"));
    CHECK(!QNetworkInformation::loadBackendByName(u"no such backend"));
    CHECK(QNetworkInformation::instance() == nullptr);

    // The fake backend is the only one with a captive portal.
    CHECK(QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::CaptivePortal));
    QNetworkInformation *info = QNetworkInformation::instance();
    CHECK(info != nullptr);
    if (!info)
        return;
    CHECK(info->backendName() == "fake");
    CHECK(info->parent() == QCoreApplication::instance());
    CHECK(info->supports(QNetworkInformation::Feature::Metered | QNetworkInformation::Feature::CaptivePortal));
    CHECK(info->supportedFeatures() == factory.features);
    CHECK(info->reachability() == Reachability::Unknown);
    CHECK(info->transportMedium() == Medium::Unknown);
    CHECK(!info->isBehindCaptivePortal());
    CHECK(!info->isMetered());

    // One backend per process: asking for it again is fine, for another one is not.
    CHECK(QNetworkInformation::loadBackendByName(u"FAKE"));
    CHECK(QNetworkInformation::load(u"fake"));
    CHECK(QNetworkInformation::loadDefaultBackend());
    CHECK(!QNetworkInformation::loadBackendByName(u"netlink"));
    CHECK(QNetworkInformation::load(QNetworkInformation::Feature::Reachability));
    CHECK(QNetworkInformation::instance() == info);

    QList<Reachability> reachabilities;
    QList<Medium> media;
    QList<bool> portals, metered;
    QObject::connect(info, &QNetworkInformation::reachabilityChanged,
                     [&](Reachability r) { reachabilities.append(r); });
    QObject::connect(info, &QNetworkInformation::transportMediumChanged, [&](Medium m) { media.append(m); });
    QObject::connect(info, &QNetworkInformation::isBehindCaptivePortalChanged, [&](bool b) { portals.append(b); });
    QObject::connect(info, &QNetworkInformation::isMeteredChanged, [&](bool b) { metered.append(b); });
    g_fake->setReachability(Reachability::Online);
    g_fake->setReachability(Reachability::Online); // no change, no signal
    g_fake->setTransportMedium(Medium::Cellular);
    g_fake->setMetered(true);
    g_fake->setBehindCaptivePortal(true);
    g_fake->setBehindCaptivePortal(false);
    CHECK(reachabilities == QList<Reachability>({Reachability::Online}));
    CHECK(media == QList<Medium>({Medium::Cellular}));
    CHECK(metered == QList<bool>({true}));
    CHECK(portals == QList<bool>({true, false}));
    CHECK(info->reachability() == Reachability::Online);
    CHECK(info->transportMedium() == Medium::Cellular);
    CHECK(info->isMetered());

    // The properties and enums are in the meta-object, for QML and for property bindings.
    CHECK(info->property("reachability").value<Reachability>() == Reachability::Online);
    CHECK(info->property("isMetered").toBool());
    const QMetaObject *meta = info->metaObject();
    const QMetaEnum reach = meta->enumerator(meta->indexOfEnumerator("Reachability"));
    CHECK(reach.isValid() && QByteArray(reach.valueToKey(int(Reachability::Site))) == "Site");

    QtPrivate::NetworkInformation::unloadForTesting();
    CHECK(QNetworkInformation::instance() == nullptr);
}

static void testNetlink() {
#if defined(__linux__) && !defined(__ANDROID__)
    CHECK(QNetworkInformation::availableBackends().first() == "netlink");
    if (!QNetworkInformation::loadBackendByName(u"netlink")) {
        std::puts("SKIP netlink: the kernel refused an rtnetlink socket here");
        return;
    }
    QNetworkInformation *info = QNetworkInformation::instance();
    CHECK(info && info->backendName() == "netlink");
    if (!info)
        return;
    CHECK(info->supports(QNetworkInformation::Feature::Reachability | QNetworkInformation::Feature::TransportMedium));
    CHECK(!info->supports(QNetworkInformation::Feature::CaptivePortal));
    CHECK(!info->supports(QNetworkInformation::Feature::Metered));
    // The machine has at least a loopback interface, so the backend can always tell.
    CHECK(info->reachability() != Reachability::Unknown);
    std::printf("netlink: reachability %d, medium %d\n", int(info->reachability()), int(info->transportMedium()));
    QtPrivate::NetworkInformation::unloadForTesting();
#endif
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testEvaluate();
    testMedium();
    testNetlink();
    testLoading();
    if (g_failures == 0)
        std::puts("all network information tests passed");
    return g_failures == 0 ? 0 : 1;
}
