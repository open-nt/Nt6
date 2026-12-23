// MIT License - see LICENSE
#pragma once

// The connection of Nt Bluetooth to the BlueZ daemon (org.bluez on the system bus), which every class on Linux
// shares. It keeps a copy of the daemon's objects and their properties, from GetManagedObjects and the
// InterfacesAdded, InterfacesRemoved and PropertiesChanged signals, so that the classes can look things up without a
// round trip, and it makes the calls. Values that arrive as nested D-Bus containers are turned into plain QVariants
// first (see normalize()). The daemon is asked for its objects once, the first time instance() is called; if it is not
// running, the copy stays empty, and it is filled in when the daemon appears on the bus.
//
// Tests point the system bus at a private bus (DBUS_SYSTEM_BUS_ADDRESS) with a stand-in for the daemon on it.

#include <QtBluetooth/qbluetoothaddress.h>
#include <QtBluetooth/qbluetoothdeviceinfo.h>
#include <QtBluetooth/qbluetoothuuid.h>
#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusmessage.h>

#include <functional>

class QDBusServiceWatcher;

namespace NtBluez {

inline constexpr char service[] = "org.bluez";
inline constexpr char adapterInterface[] = "org.bluez.Adapter1";
inline constexpr char deviceInterface[] = "org.bluez.Device1";
inline constexpr char gattServiceInterface[] = "org.bluez.GattService1";
inline constexpr char gattCharacteristicInterface[] = "org.bluez.GattCharacteristic1";
inline constexpr char gattDescriptorInterface[] = "org.bluez.GattDescriptor1";
inline constexpr char gattManagerInterface[] = "org.bluez.GattManager1";
inline constexpr char advertisingManagerInterface[] = "org.bluez.LEAdvertisingManager1";
inline constexpr char advertisementInterface[] = "org.bluez.LEAdvertisement1";
inline constexpr char profileManagerInterface[] = "org.bluez.ProfileManager1";
inline constexpr char profileInterface[] = "org.bluez.Profile1";
inline constexpr char propertiesInterface[] = "org.freedesktop.DBus.Properties";
inline constexpr char objectManagerInterface[] = "org.freedesktop.DBus.ObjectManager";

// The properties of one object, by interface.
using Interfaces = QMap<QString, QVariantMap>;
// What GetManagedObjects returns: a{oa{sa{sv}}}.
using ManagedObjects = QMap<QDBusObjectPath, Interfaces>;
// ManufacturerData of a device or an advertisement: a{qv}.
using ManufacturerData = QMap<quint16, QDBusVariant>;

// Registers the container types above with Nt D-Bus; called by instance().
void registerTypes();

// A value as it arrived from D-Bus, with every QDBusVariant unwrapped and every QDBusArgument turned into a
// QVariantList (arrays and structures) or a QVariantMap (dictionaries, whose keys become strings). Strings arrays and
// byte arrays arrive as QStringList and QByteArray already.
QVariant normalize(const QVariant &value);

// BlueZ's spelling of an address, "00:11:22:AA:BB:CC", and back.
QBluetoothAddress addressFromString(const QString &text);
// Whether `path` is `parent` or lies below it.
bool isBelow(const QString &path, const QString &parent);
// A device as its org.bluez.Device1 properties describe it.
QBluetoothDeviceInfo deviceInfo(const QVariantMap &properties);
// The fields of a device that `changed` (normalized properties of Device1) touches, as deviceUpdated() reports them.
int changedFields(const QVariantMap &changed);
// The UUIDs of a list of strings (the UUIDs property of a device, or of a service).
QList<QBluetoothUuid> uuidList(const QVariant &value);

class Manager : public QObject {
    Q_OBJECT

public:
    // The manager of the application: made on first use, in the thread that uses it first, which must have an event
    // loop for the signals.
    static Manager *instance();

    QDBusConnection bus() const { return m_bus; }
    bool isAvailable() const { return m_available; }

    // The paths of the adapters, sorted, so that the first is hci0 if there is one.
    QStringList adapters() const;
    // The adapter with this address, or the first adapter for a null address; empty if there is none.
    QString adapterPath(const QBluetoothAddress &address) const;
    // The device object below `adapter` with this address; empty if BlueZ does not know it.
    QString devicePath(const QString &adapter, const QBluetoothAddress &address) const;
    // The objects below `parent` that have `interface`, sorted by path.
    QStringList objectsBelow(const QString &parent, const char *interface) const;

    bool hasInterface(const QString &path, const char *interface) const;
    QVariantMap properties(const QString &path, const char *interface) const;
    QVariant property(const QString &path, const char *interface, const char *name) const;

    // Calls `method` asynchronously; `finished` gets the reply or the error message. A null `finished` sends the call
    // without waiting for a reply.
    void call(const QString &path, const char *interface, const char *method, const QVariantList &arguments,
              const std::function<void(const QDBusMessage &)> &finished, int timeout = -1);
    // Sets a property with org.freedesktop.DBus.Properties.Set.
    void setProperty(const QString &path, const char *interface, const char *name, const QVariant &value,
                     const std::function<void(const QDBusMessage &)> &finished);

Q_SIGNALS:
    void interfacesAdded(const QString &path, const QStringList &interfaces);
    void interfacesRemoved(const QString &path, const QStringList &interfaces);
    // `changed` holds normalized values; `invalidated` the names of properties that are no longer known.
    void propertiesChanged(const QString &path, const QString &interface, const QVariantMap &changed,
                           const QStringList &invalidated);
    // The daemon went away (every object is gone) or came back (its objects are there again).
    void daemonLost();
    void daemonFound();

private Q_SLOTS:
    void onInterfacesAdded(const QDBusMessage &message);
    void onInterfacesRemoved(const QDBusMessage &message);
    void onPropertiesChanged(const QDBusMessage &message);

private:
    Manager();
    void load();
    void clear();

    QDBusConnection m_bus;
    QDBusServiceWatcher *m_watcher = nullptr;
    QMap<QString, Interfaces> m_objects;
    bool m_available = false;
};

} // namespace NtBluez

Q_DECLARE_METATYPE(NtBluez::Interfaces)
Q_DECLARE_METATYPE(NtBluez::ManagedObjects)
Q_DECLARE_METATYPE(NtBluez::ManufacturerData)
