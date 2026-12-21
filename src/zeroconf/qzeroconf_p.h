// MIT License - see LICENSE
#pragma once

// The part of QZeroConf that depends on the platform. On Linux it asks the Avahi daemon over D-Bus
// (qzeroconf_avahi.cpp); a port to another service of DNS-SD implements the same class in a file of its own.

#include <QtZeroConf/qzeroconf.h>

#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qmap.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusmessage.h>

#include <functional>

class QDBusServiceWatcher;

class QZeroConfPrivate : public QObject {
    Q_OBJECT

public:
    explicit QZeroConfPrivate(QZeroConf *owner);
    ~QZeroConfPrivate() override;

    void publish(const QString &name, const QString &type, const QString &domain, quint16 port, quint32 interface);
    void unpublish();
    void browse(const QString &type, QAbstractSocket::NetworkLayerProtocol protocol);
    void stopBrowsing();

    QList<QByteArray> txtRecords; // for the next publish()
    bool publishing = false;
    bool browsing = false;

private Q_SLOTS:
    void avahiSignal(const QDBusMessage &message);

private:
    // An instance as the daemon's browser reports it, once for each network interface and protocol.
    struct Instance {
        int interface = 0;
        int protocol = 0;
        QString name;
        QString type;
        QString domain;
        QString resolver; // the path of its resolver, which is empty until the daemon has made it
        quint64 id = 0;
    };
    // What the application sees: the instances of one name on one network interface, together.
    struct Service {
        QZeroConfService data;
        QMap<int, QHostAddress> addresses; // by protocol
    };

    bool connectToDaemon();
    void call(const QString &path, const char *interface, const char *method, const QVariantList &arguments,
              const std::function<void(const QDBusMessage &)> &finished);
    void create(const char *method, const QVariantList &arguments,
                const std::function<void(const QString &path, const QString &problem)> &finished);
    void release(QString *path, const char *interface);

    void daemonLost();
    void daemonFound();
    void serverState(int state);

    void registerService();
    void groupState(int state);
    void withdrawService();
    void renameService();
    void publishFailed(QZeroConf::error_t reason);

    void openBrowser();
    void closeBrowser();
    void browserFailed(const QString &problem);
    void instanceFound(const QVariantList &arguments);
    void instanceGone(const QVariantList &arguments);
    void instanceResolved(const QString &resolver, const QVariantList &arguments);

    QZeroConf *q;
    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    bool m_daemonLost = false;

    // A signal can arrive before the reply that says which object sent it: it is kept while such a reply is due.
    int m_creating = 0;
    QList<QDBusMessage> m_early;

    QString m_name;
    QString m_type;
    QString m_domain;
    QString m_reportedName; // the name the application knows
    quint16 m_port = 0;
    int m_interface = -1;
    QList<QByteArray> m_txt;
    QString m_group;
    int m_renames = 0;
    bool m_published = false;
    bool m_withdrawn = false;
    quint64 m_publishRound = 0; // tells the replies to an earlier attempt apart

    QString m_browseType;
    int m_browseProtocol = 0;
    QString m_browser;
    quint64 m_browseRound = 0;
    quint64 m_nextInstance = 0;
    QHash<QString, Instance> m_instances;
    QHash<QString, Service> m_services;
};
