// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtNetwork/qabstractsocket.h>
#include <QtNetwork/qhostaddress.h>
#include <QtZeroConf/qzeroconfservice.h>

#include <memory>

class QZeroConfPrivate;

class QZeroConf : public QObject {
    Q_OBJECT

public:
    enum error_t {
        noError = 0,
        serviceRegistrationFailed = -1,
        serviceNameCollision = -2,
        browserFailed = -3,
    };
    Q_ENUM(error_t)

    explicit QZeroConf(QObject *parent = nullptr);
    ~QZeroConf() override;

    void startServicePublish(const char *name, const char *type, const char *domain, quint16 port,
                             quint32 interface = 0);
    void stopServicePublish();
    bool publishExists() const;

    void startBrowser(const QString &type,
                      QAbstractSocket::NetworkLayerProtocol protocol = QAbstractSocket::IPv4Protocol);
    void stopBrowser();
    bool browserExists() const;

    void addServiceTxtRecord(const QString &nameOnly);
    void addServiceTxtRecord(const QString &name, const QString &value);
    void clearServiceTxtRecords();

Q_SIGNALS:
    void servicePublished();
    void serviceNameChanged(const QString &newName);
    void error(QZeroConf::error_t error);
    void serviceAdded(QZeroConfService service);
    void serviceUpdated(QZeroConfService service);
    void serviceRemoved(QZeroConfService service);

private:
    friend class QZeroConfPrivate;
    std::unique_ptr<QZeroConfPrivate> d;
};
