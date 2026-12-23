// MIT License - see LICENSE
//
// The registration of service records with BlueZ: QBluetoothServiceInfo::registerService() and the functions that go
// with it. BlueZ keeps the SDP server of the machine; a record is given to it as a profile (ProfileManager1), whose
// "ServiceRecord" option is the record in BlueZ's XML. The profile is a small object that this process exports on the
// system bus, for BlueZ to call.
#include <QtBluetooth/qbluetoothserviceinfo.h>

#include "qbluetoothsdp_p.h"
#include "qbluez_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qmap.h>
#include <QtCore/qmutex.h>
#include <QtCore/qpointer.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusunixfiledescriptor.h>
#include <QtDBus/qdbusvirtualobject.h>

namespace {

constexpr int registrationTimeout = 5000;
QString profilePath(quint64 id) { return QStringLiteral("/org/qtproject/nt/bluetooth/profile%1").arg(id); }

// org.bluez.Profile1, as BlueZ calls it. A device that connects to the service is taken by the QBluetoothServer that
// listens on the channel of the record, not through the profile: the descriptor that NewConnection() hands over (for
// a connection that BlueZ made to the profile itself) is closed.
class Profile : public QDBusVirtualObject {
public:
    QString introspect(const QString &) const override {
        return QStringLiteral("<interface name=\"org.bluez.Profile1\">"
                              "<method name=\"Release\"/>"
                              "<method name=\"NewConnection\"><arg name=\"device\" type=\"o\" direction=\"in\"/>"
                              "<arg name=\"fd\" type=\"h\" direction=\"in\"/>"
                              "<arg name=\"fd_properties\" type=\"a{sv}\" direction=\"in\"/></method>"
                              "<method name=\"RequestDisconnection\">"
                              "<arg name=\"device\" type=\"o\" direction=\"in\"/></method>"
                              "<method name=\"Cancel\"/>"
                              "</interface>");
    }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override {
        if (!message.interface().isEmpty() && message.interface() != QLatin1String(NtBluez::profileInterface))
            return false;
        const QString member = message.member();
        if (member == QLatin1String("NewConnection")) {
            // The descriptor is owned by the QDBusUnixFileDescriptor in the message, and closed with it.
            const QList<QVariant> arguments = message.arguments();
            if (arguments.size() < 2 || !arguments.at(1).canConvert<QDBusUnixFileDescriptor>())
                return connection.send(message.createErrorReply(QStringLiteral("org.bluez.Error.Rejected"),
                                                                QStringLiteral("No file descriptor")));
        } else if (member != QLatin1String("Release") && member != QLatin1String("RequestDisconnection") &&
                   member != QLatin1String("Cancel")) {
            return false;
        }
        return connection.send(message.createReply());
    }
};

struct Registration {
    QString path;
    QPointer<Profile> profile;
    QDBusConnection bus = QDBusConnection(QString());
};

QMutex registryMutex;
QMap<quint64, Registration> registry;
quint64 lastRegistration = 0;

QDBusMessage profileManagerCall(const char *method, const QList<QVariant> &arguments) {
    QDBusMessage call =
        QDBusMessage::createMethodCall(QLatin1String(NtBluez::service), QStringLiteral("/org/bluez"),
                                       QLatin1String(NtBluez::profileManagerInterface), QLatin1String(method));
    call.setArguments(arguments);
    return call;
}

} // namespace

/*!
    Returns \c true if the record is registered with registerService(); otherwise returns \c false. Copies of the
    record that were made after it was registered share its registration.

    \sa registerService(), unregisterService()
*/
bool QBluetoothServiceInfo::isRegistered() const {
    if (m_registration == 0)
        return false;
    QMutexLocker locker(&registryMutex);
    return registry.contains(m_registration);
}

/*!
    Publishes the record on this device, so that other devices find it with service discovery, and returns \c true;
    returns \c false and warns if it cannot be published. A record that is registered already is registered anew, with
    its attributes as they are now.

    The record should describe how to connect, with a protocol descriptor list that names the channel of a listening
    QBluetoothServer, and must have a service UUID (serviceUuid()) or a service class (ServiceClassIds).

    On Linux, BlueZ publishes the record for every adapter: \a localAdapter is not used. The record is registered as
    a BlueZ profile, through an object that this process exports on the system bus (at a path below
    \c{/org/qtproject/nt/bluetooth}), with \c org.bluez.ProfileManager1.RegisterProfile(). The call waits up to five
    seconds for BlueZ, without running the event loop. Devices that connect are taken by the server that listens on
    the channel; a connection that BlueZ hands to the profile itself is closed. The record stays registered until
    unregisterService() or the end of the process; if the BlueZ daemon restarts, it is lost.

    \sa unregisterService(), isRegistered()
*/
bool QBluetoothServiceInfo::registerService(const QBluetoothAddress &localAdapter) {
    Q_UNUSED(localAdapter)
    QBluetoothUuid uuid = serviceUuid();
    if (uuid.isNull()) {
        const QList<QBluetoothUuid> classes = serviceClassUuids();
        if (!classes.isEmpty())
            uuid = classes.constFirst();
    }
    if (uuid.isNull()) {
        qWarning("QBluetoothServiceInfo::registerService: the record has neither a service UUID nor a service class");
        return false;
    }
    if (isRegistered())
        unregisterService();

    QDBusConnection bus = NtBluez::Manager::instance()->bus();
    if (!bus.isConnected()) {
        qWarning("QBluetoothServiceInfo::registerService: the system bus is not available");
        return false;
    }

    quint64 id = 0;
    {
        QMutexLocker locker(&registryMutex);
        id = ++lastRegistration;
    }
    const QString path = profilePath(id);
    auto *profile = new Profile;
    if (!bus.registerVirtualObject(path, profile)) {
        delete profile;
        qWarning("QBluetoothServiceInfo::registerService: cannot export the profile object");
        return false;
    }

    QVariantMap options;
    options.insert(QStringLiteral("ServiceRecord"), NtSdp::recordXml(*this));
    options.insert(QStringLiteral("Role"), QStringLiteral("server"));
    options.insert(QStringLiteral("RequireAuthentication"), false);
    options.insert(QStringLiteral("RequireAuthorization"), false);
    if (!serviceName().isEmpty())
        options.insert(QStringLiteral("Name"), serviceName());
    const QDBusMessage reply =
        bus.call(profileManagerCall("RegisterProfile", {QVariant::fromValue(QDBusObjectPath(path)),
                                                        uuid.toString(QUuid::WithoutBraces), QVariant(options)}),
                 QDBus::Block, registrationTimeout);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        bus.unregisterObject(path);
        profile->deleteLater();
        qWarning("QBluetoothServiceInfo::registerService: BlueZ did not register the record: %s",
                 qPrintable(reply.errorMessage().isEmpty() ? reply.errorName() : reply.errorMessage()));
        return false;
    }

    QMutexLocker locker(&registryMutex);
    registry.insert(id, Registration{path, profile, bus});
    m_registration = id;
    return true;
}

/*!
    Withdraws the record that registerService() published, from this copy and every copy that shares its
    registration. Returns \c true if it was registered; otherwise returns \c false. If BlueZ cannot be told, a warning
    says so, and the record counts as withdrawn all the same.

    \sa registerService(), isRegistered()
*/
bool QBluetoothServiceInfo::unregisterService() {
    Registration registration;
    {
        QMutexLocker locker(&registryMutex);
        if (m_registration == 0 || !registry.contains(m_registration)) {
            m_registration = 0;
            return false;
        }
        registration = registry.take(m_registration);
    }
    m_registration = 0;
    const QDBusMessage reply = registration.bus.call(
        profileManagerCall("UnregisterProfile", {QVariant::fromValue(QDBusObjectPath(registration.path))}),
        QDBus::Block, registrationTimeout);
    if (reply.type() != QDBusMessage::ReplyMessage)
        qWarning("QBluetoothServiceInfo::unregisterService: BlueZ did not withdraw the record: %s",
                 qPrintable(reply.errorMessage().isEmpty() ? reply.errorName() : reply.errorMessage()));
    registration.bus.unregisterObject(registration.path);
    if (registration.profile)
        registration.profile->deleteLater();
    return true;
}
