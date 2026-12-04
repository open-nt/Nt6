// MIT License - see LICENSE
#pragma once

#include <QtCore/qdatetime.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qhostaddress.h>

#include <memory>

namespace QtCast {

struct DeviceInfo {
    QString id;
    QString name;
    QString model;
    QString statusText;
    QHostAddress address;
    quint16 port = 8009;

    bool isValid() const { return !address.isNull() && port != 0; }
};

class DiscoveryPrivate;

class Discovery : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(int interval READ interval WRITE setInterval)

public:
    explicit Discovery(QObject *parent = nullptr);
    ~Discovery() override;

    bool isActive() const;
    int interval() const;
    void setInterval(int milliseconds);
    QList<DeviceInfo> devices() const;
    DeviceInfo device(const QString &id) const;

public Q_SLOTS:
    void start();
    void stop();
    void refresh();

Q_SIGNALS:
    void activeChanged(bool active);
    void deviceFound(const QtCast::DeviceInfo &device);
    void deviceChanged(const QtCast::DeviceInfo &device);
    void deviceLost(const QString &id);

private:
    friend class DiscoveryPrivate;
    std::unique_ptr<DiscoveryPrivate> d;
};

} // namespace QtCast
