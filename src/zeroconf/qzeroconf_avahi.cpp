// MIT License - see LICENSE
//
// QZeroConf on the Avahi daemon, through its D-Bus interface (org.freedesktop.Avahi, /usr/share/dbus-1/interfaces).
// Every call is asynchronous, so that a daemon that is slow to start does not hold up the application.
#include "qzeroconf_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qpointer.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtDBus/qdbusservicewatcher.h>

#include <algorithm>
#include <utility>

namespace {

constexpr char avahiService[] = "org.freedesktop.Avahi";
constexpr char serverInterface[] = "org.freedesktop.Avahi.Server";
constexpr char groupInterface[] = "org.freedesktop.Avahi.EntryGroup";
constexpr char browserInterface[] = "org.freedesktop.Avahi.ServiceBrowser";
constexpr char resolverInterface[] = "org.freedesktop.Avahi.ServiceResolver";
constexpr char collisionError[] = "org.freedesktop.Avahi.CollisionError";

// The numbers of Avahi's enumerations.
constexpr int protocolAny = -1;
constexpr int protocolIPv4 = 0;
constexpr int protocolIPv6 = 1;
constexpr int interfaceAny = -1;
constexpr int serverRegistering = 1;
constexpr int serverRunning = 2;
constexpr int serverCollision = 3;
constexpr int groupEstablished = 2;
constexpr int groupCollision = 3;
constexpr int groupFailure = 4;

// How many names are tried when the wanted one is taken.
constexpr int maximumRenames = 10;

// The arguments of Avahi's Found, ItemNew and ItemRemove signals that name an instance.
QString instanceKey(const QVariantList &arguments) {
    return QStringLiteral("%1\n%2\n%3\n%4\n%5")
        .arg(QString::number(arguments.at(0).toInt()), QString::number(arguments.at(1).toInt()),
             arguments.at(2).toString(), arguments.at(3).toString(), arguments.at(4).toString());
}

QString serviceKey(int interface, const QString &name, const QString &type, const QString &domain) {
    return QStringLiteral("%1\n%2\n%3\n%4").arg(QString::number(interface), name, type, domain);
}

// The strings of a TXT record as a map. RFC 6763, 6.4: a string without a key is ignored, and only the first of
// those with the same key counts.
QMap<QByteArray, QByteArray> txtMap(const QList<QByteArray> &strings) {
    QMap<QByteArray, QByteArray> map;
    for (const QByteArray &string : strings) {
        const qsizetype equals = string.indexOf('=');
        const QByteArray key = equals < 0 ? string : string.left(equals);
        if (!key.isEmpty() && !map.contains(key))
            map.insert(key, equals < 0 ? QByteArray() : string.mid(equals + 1));
    }
    return map;
}

} // namespace

QZeroConfPrivate::QZeroConfPrivate(QZeroConf *owner) : q(owner), m_bus(QString()) {
    qDBusRegisterMetaType<QList<QByteArray>>();
}

QZeroConfPrivate::~QZeroConfPrivate() {
    stopBrowsing();
    unpublish();
}

// ---- the daemon ----------------------------------------------------------------------------

bool QZeroConfPrivate::connectToDaemon() {
    if (m_watcher && m_bus.isConnected())
        return true;
    m_bus = QDBusConnection::systemBus();
    if (!m_bus.isConnected())
        return false;
    delete m_watcher;
    const QString service = QString::fromLatin1(avahiService);
    m_watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    QObject::connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this,
                     [this](const QString &) { daemonLost(); });
    QObject::connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this,
                     [this](const QString &) { daemonFound(); });
    // The signals of all of the daemon's objects: the ones that belong to someone else are told by their path.
    m_bus.disconnect(service, QString(), QString(), QString(), this, SLOT(avahiSignal(QDBusMessage)));
    return m_bus.connect(service, QString(), QString(), QString(), this, SLOT(avahiSignal(QDBusMessage)));
}

void QZeroConfPrivate::call(const QString &path, const char *interface, const char *method,
                            const QVariantList &arguments, const std::function<void(const QDBusMessage &)> &finished) {
    QDBusMessage message = QDBusMessage::createMethodCall(QString::fromLatin1(avahiService), path,
                                                          QString::fromLatin1(interface), QString::fromLatin1(method));
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message), this);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, this, [finished](QDBusPendingCallWatcher *self) {
        const QDBusMessage reply = self->reply();
        self->deleteLater();
        finished(reply);
    });
}

// Makes an object in the daemon, with one of the methods of its server that return the path of it.
void QZeroConfPrivate::create(const char *method, const QVariantList &arguments,
                              const std::function<void(const QString &, const QString &)> &finished) {
    ++m_creating;
    call(QStringLiteral("/"), serverInterface, method, arguments, [this, finished](const QDBusMessage &reply) {
        --m_creating;
        const QPointer<QZeroConfPrivate> alive(this);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            finished(QString(), reply.errorMessage());
            if (alive && m_creating == 0)
                m_early.clear();
            return;
        }
        const QString path = reply.arguments().value(0).value<QDBusObjectPath>().path();
        finished(path, QString());
        if (!alive)
            return;
        QList<QDBusMessage> mine;
        QList<QDBusMessage> others;
        for (const QDBusMessage &message : std::as_const(m_early))
            (message.path() == path ? mine : others).append(message);
        m_early = m_creating > 0 ? others : QList<QDBusMessage>();
        for (const QDBusMessage &message : std::as_const(mine)) {
            avahiSignal(message);
            if (!alive)
                return;
        }
    });
}

// Tells the daemon that the object at `path` is no longer needed.
void QZeroConfPrivate::release(QString *path, const char *interface) {
    if (path->isEmpty())
        return;
    QDBusMessage message = QDBusMessage::createMethodCall(QString::fromLatin1(avahiService), *path,
                                                          QString::fromLatin1(interface), QStringLiteral("Free"));
    message.setAutoStartService(false);
    m_bus.call(message, QDBus::NoBlock);
    path->clear();
}

void QZeroConfPrivate::avahiSignal(const QDBusMessage &message) {
    const QString path = message.path();
    const QString member = message.member();
    const QVariantList arguments = message.arguments();
    if (path == QLatin1String("/")) {
        if (member == QLatin1String("StateChanged") && !arguments.isEmpty())
            serverState(arguments.at(0).toInt());
    } else if (!m_group.isEmpty() && path == m_group) {
        if (member == QLatin1String("StateChanged") && !arguments.isEmpty())
            groupState(arguments.at(0).toInt());
    } else if (!m_browser.isEmpty() && path == m_browser) {
        if (member == QLatin1String("ItemNew") && arguments.size() >= 5)
            instanceFound(arguments);
        else if (member == QLatin1String("ItemRemove") && arguments.size() >= 5)
            instanceGone(arguments);
        else if (member == QLatin1String("Failure"))
            browserFailed(arguments.value(0).toString());
    } else if (member == QLatin1String("Found") && arguments.size() >= 10 &&
               message.interface() == QLatin1String(resolverInterface) &&
               std::any_of(m_instances.cbegin(), m_instances.cend(),
                           [&path](const Instance &instance) { return instance.resolver == path; })) {
        instanceResolved(path, arguments);
    } else if (m_creating > 0) {
        m_early.append(message);
    }
}

// The daemon stopped, and its objects are gone with it. It may be a restart: everything is asked for again when the
// daemon is back.
void QZeroConfPrivate::daemonLost() {
    m_daemonLost = true;
    m_group.clear();
    ++m_publishRound;
    m_browser.clear();
    ++m_browseRound;
    m_instances.clear();
    const QHash<QString, Service> gone = m_services;
    m_services.clear();
    const QPointer<QZeroConfPrivate> alive(this);
    for (const Service &service : gone) {
        emit q->serviceRemoved(service.data);
        if (!alive)
            return;
    }
}

void QZeroConfPrivate::daemonFound() {
    if (!m_daemonLost)
        return; // the first call started the daemon
    m_daemonLost = false;
    if (publishing)
        registerService();
    if (browsing)
        openBrowser();
}

// While the daemon establishes the name of the host, which another host may have taken, the services that refer to it
// are to be withdrawn, and registered again under the name that results.
void QZeroConfPrivate::serverState(int state) {
    if (!publishing)
        return;
    if (state == serverRegistering || state == serverCollision) {
        withdrawService();
        m_withdrawn = true;
    } else if (state == serverRunning && m_withdrawn) {
        registerService();
    }
}

// ---- publishing ----------------------------------------------------------------------------

void QZeroConfPrivate::publish(const QString &name, const QString &type, const QString &domain, quint16 port,
                               quint32 interface) {
    if (publishing || name.isEmpty() || type.isEmpty() || !connectToDaemon()) {
        emit q->error(QZeroConf::serviceRegistrationFailed);
        return;
    }
    publishing = true;
    m_published = false;
    m_renames = 0;
    m_name = name;
    m_reportedName = name;
    m_type = type;
    m_domain = domain;
    m_port = port;
    m_interface = interface == 0 ? interfaceAny : static_cast<int>(interface);
    m_txt = txtRecords;
    if (!m_daemonLost)
        registerService();
}

void QZeroConfPrivate::unpublish() {
    publishing = false;
    m_withdrawn = false;
    withdrawService();
}

void QZeroConfPrivate::withdrawService() {
    ++m_publishRound;
    release(&m_group, groupInterface);
}

void QZeroConfPrivate::registerService() {
    withdrawService();
    m_withdrawn = false;
    const quint64 round = m_publishRound;
    create("EntryGroupNew", {}, [this, round](const QString &path, const QString &problem) {
        if (round != m_publishRound) {
            QString unwanted = path;
            release(&unwanted, groupInterface);
            return;
        }
        if (path.isEmpty()) {
            qWarning("QZeroConf: the Avahi daemon cannot publish a service: %s", qPrintable(problem));
            publishFailed(QZeroConf::serviceRegistrationFailed);
            return;
        }
        m_group = path;
        const QVariantList service = {m_interface,
                                      protocolAny,
                                      0U,
                                      m_name,
                                      m_type,
                                      m_domain,
                                      QString(),
                                      QVariant::fromValue(m_port),
                                      QVariant::fromValue(m_txt)};
        call(m_group, groupInterface, "AddService", service, [this, round](const QDBusMessage &added) {
            if (round != m_publishRound)
                return;
            if (added.type() == QDBusMessage::ErrorMessage) {
                if (added.errorName() == QLatin1String(collisionError)) {
                    renameService();
                    return;
                }
                qWarning("QZeroConf: the Avahi daemon rejected the service: %s", qPrintable(added.errorMessage()));
                publishFailed(QZeroConf::serviceRegistrationFailed);
                return;
            }
            call(m_group, groupInterface, "Commit", {}, [this, round](const QDBusMessage &committed) {
                if (round == m_publishRound && committed.type() == QDBusMessage::ErrorMessage)
                    publishFailed(QZeroConf::serviceRegistrationFailed);
            });
        });
    });
}

void QZeroConfPrivate::groupState(int state) {
    if (state == groupCollision) {
        renameService();
    } else if (state == groupFailure) {
        publishFailed(QZeroConf::serviceRegistrationFailed);
    } else if (state == groupEstablished) {
        const bool first = !m_published;
        m_published = true;
        m_renames = 0;
        const QPointer<QZeroConfPrivate> alive(this);
        if (m_name != m_reportedName) {
            m_reportedName = m_name;
            const quint64 round = m_publishRound;
            emit q->serviceNameChanged(m_name);
            if (!alive || round != m_publishRound)
                return;
        }
        if (first)
            emit q->servicePublished();
    }
}

// The name is taken on this network: tries the next one, as in "Printer #2".
void QZeroConfPrivate::renameService() {
    withdrawService();
    if (++m_renames > maximumRenames) {
        publishFailed(QZeroConf::serviceNameCollision);
        return;
    }
    const quint64 round = m_publishRound;
    call(QStringLiteral("/"), serverInterface, "GetAlternativeServiceName", {m_name},
         [this, round](const QDBusMessage &reply) {
             if (round != m_publishRound)
                 return;
             const QString name = reply.arguments().value(0).toString();
             if (reply.type() == QDBusMessage::ErrorMessage || name.isEmpty()) {
                 publishFailed(QZeroConf::serviceNameCollision);
                 return;
             }
             m_name = name;
             registerService();
         });
}

void QZeroConfPrivate::publishFailed(QZeroConf::error_t reason) {
    unpublish();
    emit q->error(reason);
}

// ---- browsing ------------------------------------------------------------------------------

void QZeroConfPrivate::browse(const QString &type, QAbstractSocket::NetworkLayerProtocol protocol) {
    if (browsing || type.isEmpty() || !connectToDaemon()) {
        emit q->error(QZeroConf::browserFailed);
        return;
    }
    browsing = true;
    m_browseType = type;
    m_browseProtocol = protocolAny;
    if (protocol == QAbstractSocket::IPv4Protocol)
        m_browseProtocol = protocolIPv4;
    else if (protocol == QAbstractSocket::IPv6Protocol)
        m_browseProtocol = protocolIPv6;
    if (!m_daemonLost)
        openBrowser();
}

void QZeroConfPrivate::stopBrowsing() {
    browsing = false;
    closeBrowser();
}

void QZeroConfPrivate::openBrowser() {
    closeBrowser();
    const quint64 round = m_browseRound;
    create("ServiceBrowserNew", {interfaceAny, m_browseProtocol, m_browseType, QString(), 0U},
           [this, round](const QString &path, const QString &problem) {
               if (round != m_browseRound) {
                   QString unwanted = path;
                   release(&unwanted, browserInterface);
               } else if (path.isEmpty()) {
                   browserFailed(problem);
               } else {
                   m_browser = path;
               }
           });
}

void QZeroConfPrivate::closeBrowser() {
    ++m_browseRound;
    release(&m_browser, browserInterface);
    for (Instance &instance : m_instances)
        release(&instance.resolver, resolverInterface);
    m_instances.clear();
    m_services.clear();
}

void QZeroConfPrivate::browserFailed(const QString &problem) {
    qWarning("QZeroConf: the Avahi daemon cannot browse for %s: %s", qPrintable(m_browseType), qPrintable(problem));
    stopBrowsing();
    emit q->error(QZeroConf::browserFailed);
}

// The resolver of an instance stays for as long as the instance: it reports a change of its address, port or TXT
// record, and the answer of a host that was too slow at first.
void QZeroConfPrivate::instanceFound(const QVariantList &arguments) {
    const QString key = instanceKey(arguments);
    if (m_instances.contains(key))
        return;
    Instance instance;
    instance.interface = arguments.at(0).toInt();
    instance.protocol = arguments.at(1).toInt();
    instance.name = arguments.at(2).toString();
    instance.type = arguments.at(3).toString();
    instance.domain = arguments.at(4).toString();
    instance.id = ++m_nextInstance;
    m_instances.insert(key, instance);
    // An address of the protocol that the instance was found with.
    const QVariantList wanted = {
        instance.interface, instance.protocol, instance.name, instance.type, instance.domain, instance.protocol, 0U};
    create("ServiceResolverNew", wanted, [this, key, id = instance.id](const QString &path, const QString &problem) {
        const auto it = m_instances.find(key);
        if (it == m_instances.end() || it->id != id) {
            QString unwanted = path;
            release(&unwanted, resolverInterface);
            return;
        }
        if (path.isEmpty())
            qWarning("QZeroConf: the Avahi daemon cannot resolve %s: %s", qPrintable(it->name), qPrintable(problem));
        it->resolver = path;
    });
}

void QZeroConfPrivate::instanceResolved(const QString &resolver, const QVariantList &arguments) {
    const auto it = std::find_if(m_instances.cbegin(), m_instances.cend(),
                                 [&resolver](const Instance &instance) { return instance.resolver == resolver; });
    if (it == m_instances.cend())
        return;
    const QHostAddress address(arguments.at(7).toString());
    if (address.isNull())
        return;
    const QString host = arguments.at(5).toString();
    const auto port = static_cast<quint16>(arguments.at(8).toUInt());
    const QMap<QByteArray, QByteArray> txt = txtMap(qdbus_cast<QList<QByteArray>>(arguments.at(9)));

    Service &service = m_services[serviceKey(it->interface, it->name, it->type, it->domain)];
    const bool added = service.data.isNull();
    if (added)
        service.data = QZeroConfService(
            new QZeroConfServiceData(it->name, it->type, it->domain, static_cast<quint32>(it->interface)));
    bool changed = service.addresses.value(it->protocol) != address;
    service.addresses.insert(it->protocol, address);
    const QZeroConfService data = service.data;
    {
        const QMutexLocker locker(&data->m_mutex);
        changed = changed || data->m_host != host || data->m_port != port || data->m_txt != txt;
        data->m_host = host;
        data->m_port = port;
        data->m_txt = txt;
        if (changed)
            data->m_ip = address;
    }
    if (added)
        emit q->serviceAdded(data);
    else if (changed)
        emit q->serviceUpdated(data);
}

void QZeroConfPrivate::instanceGone(const QVariantList &arguments) {
    const auto it = m_instances.find(instanceKey(arguments));
    if (it == m_instances.end())
        return;
    Instance instance = it.value();
    m_instances.erase(it);
    release(&instance.resolver, resolverInterface);

    const auto known = m_services.find(serviceKey(instance.interface, instance.name, instance.type, instance.domain));
    if (known == m_services.end())
        return; // it was never resolved, so the application does not know it
    if (known->addresses.remove(instance.protocol) == 0)
        return;
    const QZeroConfService data = known->data;
    if (known->addresses.isEmpty()) {
        m_services.erase(known);
        emit q->serviceRemoved(data);
        return;
    }
    // The service is still there with its other protocol.
    {
        const QMutexLocker locker(&data->m_mutex);
        data->m_ip = known->addresses.first();
    }
    emit q->serviceUpdated(data);
}

#include "moc_qzeroconf_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
