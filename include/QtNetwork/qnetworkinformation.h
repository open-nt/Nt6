// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qstringview.h>

#include <memory>

namespace QtNetworkPrivate {
class NetworkInformationBackend;
}

class QNetworkInformation : public QObject {
    Q_OBJECT
    Q_PROPERTY(Reachability reachability READ reachability NOTIFY reachabilityChanged)
    Q_PROPERTY(bool isBehindCaptivePortal READ isBehindCaptivePortal NOTIFY isBehindCaptivePortalChanged)
    Q_PROPERTY(TransportMedium transportMedium READ transportMedium NOTIFY transportMediumChanged)
    Q_PROPERTY(bool isMetered READ isMetered NOTIFY isMeteredChanged)

public:
    enum class Reachability { Unknown, Disconnected, Local, Site, Online };
    Q_ENUM(Reachability)

    enum class TransportMedium { Unknown, Ethernet, Cellular, WiFi, Bluetooth };
    Q_ENUM(TransportMedium)

    enum class Feature { Reachability = 0x1, CaptivePortal = 0x2, TransportMedium = 0x4, Metered = 0x8 };
    Q_DECLARE_FLAGS(Features, Feature)
    Q_FLAG(Features)

    ~QNetworkInformation() override;

    Reachability reachability() const;
    bool isBehindCaptivePortal() const;
    TransportMedium transportMedium() const;
    bool isMetered() const;

    QString backendName() const;
    bool supports(Features features) const;
    Features supportedFeatures() const;

    static bool loadDefaultBackend();
    static bool loadBackendByFeatures(Features features);
    static bool loadBackendByName(QStringView backend);
    static QStringList availableBackends();
    static QNetworkInformation *instance();

signals:
    /*!
        This signal is emitted when the reachability of the network changes to \a newReachability.
    */
    void reachabilityChanged(QNetworkInformation::Reachability newReachability) {
        emitSignal(&QNetworkInformation::reachabilityChanged, newReachability);
    }
    /*!
        This signal is emitted when the system finds itself behind a captive portal, or no longer, as
        \a state tells.
    */
    void isBehindCaptivePortalChanged(bool state) {
        emitSignal(&QNetworkInformation::isBehindCaptivePortalChanged, state);
    }
    /*!
        This signal is emitted when the medium of the connection in use changes to \a current.
    */
    void transportMediumChanged(QNetworkInformation::TransportMedium current) {
        emitSignal(&QNetworkInformation::transportMediumChanged, current);
    }
    /*!
        This signal is emitted when the connection in use becomes metered, or no longer, as \a isMetered tells.
    */
    void isMeteredChanged(bool isMetered) { emitSignal(&QNetworkInformation::isMeteredChanged, isMetered); }

private:
    explicit QNetworkInformation(std::unique_ptr<QtNetworkPrivate::NetworkInformationBackend> backend);
    friend class QtNetworkPrivate::NetworkInformationBackend;

    std::unique_ptr<QtNetworkPrivate::NetworkInformationBackend> m_backend;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QNetworkInformation::Features)
