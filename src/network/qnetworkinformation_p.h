// MIT License - see LICENSE
#pragma once

// The backends of QNetworkInformation. A backend finds out the state of the network and reports changes with the
// set*() functions, which emit the signals of the QNetworkInformation that owns it. The Linux backend
// (qnetworkinformation_netlink.cpp) reads it from the kernel over rtnetlink; what it makes of what it reads is in
// evaluate() and mediumOf(), which tests/test_networkinformation.cpp tests with made-up interfaces.

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qnetworkinformation.h>

#include <functional>
#include <memory>

class QNetworkInformationBackend : public QObject {
public:
    QNetworkInformationBackend() = default;
    ~QNetworkInformationBackend() override;

    virtual QString name() const = 0;
    virtual QNetworkInformation::Features featuresSupported() const = 0;

    QNetworkInformation::Reachability reachability() const { return m_reachability; }
    bool behindCaptivePortal() const { return m_captivePortal; }
    QNetworkInformation::TransportMedium transportMedium() const { return m_medium; }
    bool metered() const { return m_metered; }

protected:
    void setReachability(QNetworkInformation::Reachability reachability);
    void setBehindCaptivePortal(bool behind);
    void setTransportMedium(QNetworkInformation::TransportMedium medium);
    void setMetered(bool metered);

private:
    friend class QNetworkInformation;
    QNetworkInformation *m_frontend = nullptr;
    QNetworkInformation::Reachability m_reachability = QNetworkInformation::Reachability::Unknown;
    bool m_captivePortal = false;
    QNetworkInformation::TransportMedium m_medium = QNetworkInformation::TransportMedium::Unknown;
    bool m_metered = false;
};

namespace QtPrivate {
namespace NetworkInformation {

struct BackendFactory {
    QString name;
    QNetworkInformation::Features features;
    // Returns null if the backend cannot work here, as when the kernel refuses the socket it needs.
    std::function<std::unique_ptr<QNetworkInformationBackend>()> create;
};

// Adds a backend after the built-in ones. For the tests.
void registerBackend(const BackendFactory &factory);
// Deletes the loaded backend, so that the next load*() call loads one again. For the tests.
void unloadForTesting();

// One network interface as the Linux backend sees it.
struct Link {
    int index = 0;
    QString name;
    bool running = false; // up, with a carrier
    bool loopback = false;
    QNetworkInformation::TransportMedium medium = QNetworkInformation::TransportMedium::Unknown;
    bool globalAddress = false;    // an address that reaches beyond the link (IPv4 other than 169.254/16, IPv6 global)
    bool linkLocalAddress = false; // an address of the link only
    bool defaultRoute = false;
    bool mainTable = false; // the default route is in the main table, not a table of a policy rule
    quint32 metric = 0;     // of the default route
};

struct State {
    QNetworkInformation::Reachability reachability = QNetworkInformation::Reachability::Unknown;
    QNetworkInformation::TransportMedium medium = QNetworkInformation::TransportMedium::Unknown;
};

// The reachability of the interfaces and the medium of the one whose default route the system prefers.
State evaluate(const QList<Link> &links);
// The medium of an interface from its ARPHRD_ type, the text of its sysfs uevent file, whether it has a wireless
// directory in sysfs, and its name.
QNetworkInformation::TransportMedium mediumOf(int hardwareType, const QByteArray &uevent, bool wireless,
                                              const QString &name);

#if defined(__linux__) && !defined(__ANDROID__) && !defined(__ZEPHYR__)
// The factory of the netlink backend.
BackendFactory netlinkBackend();
#endif

} // namespace NetworkInformation
} // namespace QtPrivate
