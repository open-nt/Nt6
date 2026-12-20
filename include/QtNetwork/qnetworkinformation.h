// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qstringview.h>

class QNetworkInformationBackend;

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

    Reachability reachability() const;
    bool isBehindCaptivePortal() const;
    TransportMedium transportMedium() const;
    bool isMetered() const;

    QString backendName() const;
    bool supports(Features features) const;
    Features supportedFeatures() const;

    static bool loadDefaultBackend();
    static bool loadBackendByName(QStringView backend);
    static bool loadBackendByFeatures(Features features);
    static bool load(QStringView backend);
    static bool load(Features features);
    static QStringList availableBackends();
    static QNetworkInformation *instance();

signals:
    void reachabilityChanged(QNetworkInformation::Reachability newReachability);
    void isBehindCaptivePortalChanged(bool state);
    void transportMediumChanged(QNetworkInformation::TransportMedium current);
    void isMeteredChanged(bool isMetered);

private:
    explicit QNetworkInformation(QNetworkInformationBackend *backend);
    ~QNetworkInformation() override;
    friend class QNetworkInformationBackend;
    friend struct QNetworkInformationHolder;

    QNetworkInformationBackend *m_backend;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QNetworkInformation::Features)
