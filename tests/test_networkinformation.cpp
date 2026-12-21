// MIT License - see LICENSE
//
// Tests for QNetworkInformation: the state worked out from routing tables and interfaces, and the backend of
// this system when it has one.
#include "qnetworkinformation_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtNetwork/qnetworkinformation.h>

#include <cstdio>
#include <cstdlib>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

using QtNetworkPrivate::NetworkInterfaceInfo;
using QtNetworkPrivate::networkStateFrom;
using Reach = QNetworkInformation::Reachability;
using Medium = QNetworkInformation::TransportMedium;

static NetworkInterfaceInfo iface(const char *name, bool up, const char *type = "", bool address = true) {
    NetworkInterfaceInfo i;
    i.name = QString::fromLatin1(name);
    i.up = up;
    i.loopback = i.name == QLatin1String("lo");
    i.deviceType = QString::fromLatin1(type);
    i.hasAddress = address;
    return i;
}

static const char *kHeader = "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n";

static void testRoutes() {
    const QList<NetworkInterfaceInfo> ifaces = {iface("lo", true), iface("enp1s0", true), iface("wlp2s0", true, "wlan"),
                                                iface("docker0", true, "bridge"), iface("wwan0", true, "wwan")};
    // Two default routes: the one with the lower metric wins.
    QByteArray route = QByteArray(kHeader) + "wlp2s0\t00000000\t0101A8C0\t0003\t0\t0\t600\t00000000\t0\t0\t0\n"
                                             "enp1s0\t00000000\t0101A8C0\t0003\t0\t0\t100\t00000000\t0\t0\t0\n"
                                             "docker0\t000011AC\t00000000\t0001\t0\t0\t0\t0000FFFF\t0\t0\t0\n";
    auto s = networkStateFrom(route, QByteArray(), ifaces);
    CHECK(s.reachability == Reach::Online && s.transportMedium == Medium::Ethernet);

    route = QByteArray(kHeader) + "wlp2s0\t00000000\t0101A8C0\t0003\t0\t0\t600\t00000000\t0\t0\t0\n";
    s = networkStateFrom(route, QByteArray(), ifaces);
    CHECK(s.reachability == Reach::Online && s.transportMedium == Medium::WiFi);

    // A default route through an interface that is down does not count; a network route is local only.
    const QList<NetworkInterfaceInfo> down = {iface("lo", true), iface("wlp2s0", false, "wlan"), iface("enp1s0", true)};
    route = QByteArray(kHeader) + "wlp2s0\t00000000\t0101A8C0\t0003\t0\t0\t600\t00000000\t0\t0\t0\n"
                                  "enp1s0\t0001A8C0\t00000000\t0001\t0\t0\t100\t00FFFFFF\t0\t0\t0\n";
    s = networkStateFrom(route, QByteArray(), down);
    CHECK(s.reachability == Reach::Local && s.transportMedium == Medium::Ethernet);

    // Only the loopback interface and a bridge: disconnected.
    s = networkStateFrom(QByteArray(kHeader), QByteArray(), {iface("lo", true), iface("docker0", true, "bridge")});
    CHECK(s.reachability == Reach::Disconnected && s.transportMedium == Medium::Unknown);
    // An interface that is up without an address is not on a network.
    s = networkStateFrom(QByteArray(kHeader), QByteArray(), {iface("lo", true), iface("enp1s0", true, "", false)});
    CHECK(s.reachability == Reach::Disconnected);

    // IPv6 only: the default route through wwan0, not the unreachable one on lo.
    const QByteArray v6 = "00000000000000000000000000000000 00 00000000000000000000000000000000 00 "
                          "00000000000000000000000000000000 ffffffff 00000001 00000000 00200200       lo\n"
                          "00000000000000000000000000000000 00 00000000000000000000000000000000 00 "
                          "fe800000000000000000000000000001 00000400 00000001 00000000 00000003    wwan0\n";
    s = networkStateFrom(QByteArray(kHeader), v6, ifaces);
    CHECK(s.reachability == Reach::Online && s.transportMedium == Medium::Cellular);
}

static void testMedia() {
    CHECK(QtNetworkPrivate::transportMediumOf(iface("bnep0", true)) == Medium::Bluetooth);
    CHECK(QtNetworkPrivate::transportMediumOf(iface("tun0", true)) == Medium::Unknown);
    CHECK(QtNetworkPrivate::transportMediumOf(iface("eth0", true)) == Medium::Ethernet);
    NetworkInterfaceInfo w = iface("wlan0", true);
    w.wireless = true;
    CHECK(QtNetworkPrivate::transportMediumOf(w) == Medium::WiFi);
}

static void testBackend() {
    CHECK(QNetworkInformation::instance() == nullptr);
    CHECK(!QNetworkInformation::loadBackendByName(u"nonexistent"));
    if (!QFile::exists(QStringLiteral("/proc/net/route"))) {
        CHECK(!QNetworkInformation::loadDefaultBackend());
        CHECK(QNetworkInformation::availableBackends().isEmpty());
        return;
    }
    CHECK(QNetworkInformation::availableBackends() == QStringList{QStringLiteral("netlink")});
    CHECK(!QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::CaptivePortal));
    CHECK(QNetworkInformation::loadBackendByName(u"NetLink"));
    QNetworkInformation *info = QNetworkInformation::instance();
    CHECK(info != nullptr);
    if (!info)
        return;
    CHECK(QNetworkInformation::loadDefaultBackend());
    CHECK(QNetworkInformation::instance() == info);
    CHECK(info->backendName() == QLatin1String("netlink"));
    CHECK(info->supports(QNetworkInformation::Feature::Reachability | QNetworkInformation::Feature::TransportMedium));
    CHECK(!info->supports(QNetworkInformation::Feature::Metered));
    CHECK(info->reachability() != Reach::Unknown);
    CHECK(!info->isMetered() && !info->isBehindCaptivePortal());
    CHECK(info->property("reachability").isValid());
    std::printf("this system: reachability %d, medium %d\n", static_cast<int>(info->reachability()),
                static_cast<int>(info->transportMedium()));
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    testRoutes();
    testMedia();
    testBackend();
    if (g_failures) {
        std::printf("%d failure(s)\n", g_failures);
        return EXIT_FAILURE;
    }
    std::printf("all QNetworkInformation tests passed\n");
    return EXIT_SUCCESS;
}
