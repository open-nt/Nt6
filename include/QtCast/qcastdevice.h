// MIT License - see LICENSE
#pragma once

#include <QtCast/qcastdiscovery.h>

#include <QtCore/qjsonobject.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>

#include <memory>

namespace QtCast {

struct Application {
    QString appId;
    QString displayName;
    QString sessionId;
    QString transportId;
    QString statusText;
    QStringList namespaces;
};

class DevicePrivate;

class Device : public QObject {
    Q_OBJECT
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY statusChanged)
    Q_PROPERTY(bool muted READ isMuted WRITE setMuted NOTIFY statusChanged)

public:
    enum State { Disconnected, Connecting, Connected };
    Q_ENUM(State)
    enum Error { NoError, ConnectionError, TimeoutError, ProtocolError, LaunchError };
    Q_ENUM(Error)

    explicit Device(QObject *parent = nullptr);
    ~Device() override;

    void connectToDevice(const DeviceInfo &device);
    void connectToHost(const QString &hostName, quint16 port = 8009);
    void disconnectFromDevice();

    State state() const;
    DeviceInfo deviceInfo() const;
    Error error() const;
    QString errorString() const;

    double volume() const;
    bool isMuted() const;
    QList<Application> applications() const;
    Application application(const QString &appId) const;

    void setVolume(double level);
    void setMuted(bool muted);
    void launch(const QString &appId);
    void stopApplication(const QString &sessionId = QString());
    void requestStatus();

    QString senderId() const;
    void connectToTransport(const QString &transportId);
    void sendMessage(const QString &destination, const QString &nameSpace, const QJsonObject &payload);

Q_SIGNALS:
    void stateChanged(QtCast::Device::State state);
    void connected();
    void disconnected();
    void statusChanged();
    void messageReceived(const QString &source, const QString &nameSpace, const QJsonObject &payload);
    void errorOccurred(QtCast::Device::Error error, const QString &message);

private:
    friend class DevicePrivate;
    std::unique_ptr<DevicePrivate> d;
};

} // namespace QtCast
