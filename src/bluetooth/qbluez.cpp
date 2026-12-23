// MIT License - see LICENSE
//
// The shared connection to the BlueZ daemon; see qbluez_p.h.
#include "qbluez_p.h"

#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusmetatype.h>
#include <QtDBus/qdbuspendingcall.h>
#include <QtDBus/qdbusservicewatcher.h>

#include <algorithm>
#include <utility>

namespace NtBluez {

namespace {

// How long the first look at the daemon's objects may take. bluetoothd answers in milliseconds; a daemon that is not
// there is reported by the bus at once.
constexpr int loadTimeout = 5000;

QVariant readArgument(const QDBusArgument &argument) {
    switch (argument.currentType()) {
    case QDBusArgument::ArrayType: {
        QVariantList list;
        argument.beginArray();
        bool bytes = true;
        while (!argument.atEnd()) {
            list.append(normalize(argument.asVariant()));
            bytes = bytes && list.constLast().metaType() == QMetaType::fromType<uchar>();
        }
        argument.endArray();
        // A byte array that Nt D-Bus did not read as one, as for the first argument of a call: "ay" followed by more.
        if (bytes && !list.isEmpty()) {
            QByteArray array;
            array.reserve(list.size());
            for (const QVariant &byte : std::as_const(list))
                array.append(static_cast<char>(byte.value<uchar>()));
            return array;
        }
        return list;
    }
    case QDBusArgument::MapType: {
        QVariantMap map;
        argument.beginMap();
        while (!argument.atEnd()) {
            argument.beginMapEntry();
            const QVariant key = normalize(argument.asVariant());
            const QVariant value = normalize(argument.asVariant());
            argument.endMapEntry();
            map.insert(key.toString(), value);
        }
        argument.endMap();
        return map;
    }
    case QDBusArgument::StructureType: {
        QVariantList list;
        argument.beginStructure();
        while (!argument.atEnd())
            list.append(normalize(argument.asVariant()));
        argument.endStructure();
        return list;
    }
    case QDBusArgument::BasicType:
    case QDBusArgument::VariantType:
        return normalize(argument.asVariant());
    default:
        return QVariant();
    }
}

} // namespace

void registerTypes() {
    static const bool registered = [] {
        qDBusRegisterMetaType<Interfaces>();
        qDBusRegisterMetaType<ManagedObjects>();
        qDBusRegisterMetaType<ManufacturerData>();
        qDBusRegisterMetaType<QList<QDBusObjectPath>>();
        return true;
    }();
    Q_UNUSED(registered)
}

QVariant normalize(const QVariant &value) {
    const QMetaType type = value.metaType();
    if (type == QMetaType::fromType<QDBusVariant>())
        return normalize(value.value<QDBusVariant>().variant());
    if (type == QMetaType::fromType<QDBusArgument>())
        return readArgument(value.value<QDBusArgument>());
    if (type == QMetaType::fromType<QDBusObjectPath>())
        return value.value<QDBusObjectPath>().path();
    return value;
}

QBluetoothAddress addressFromString(const QString &text) { return QBluetoothAddress(text); }

bool isBelow(const QString &path, const QString &parent) {
    if (parent.isEmpty())
        return false;
    if (path == parent)
        return true;
    return path.startsWith(parent) && path.size() > parent.size() && path.at(parent.size()) == QLatin1Char('/');
}

QList<QBluetoothUuid> uuidList(const QVariant &value) {
    QList<QBluetoothUuid> uuids;
    const QVariantList items = value.toList();
    for (const QVariant &item : items) {
        const QBluetoothUuid uuid(item.toString());
        if (!uuid.isNull() && !uuids.contains(uuid))
            uuids.append(uuid);
    }
    return uuids;
}

QBluetoothDeviceInfo deviceInfo(const QVariantMap &properties) {
    const QBluetoothAddress address(properties.value(QStringLiteral("Address")).toString());
    QString name = properties.value(QStringLiteral("Alias")).toString();
    if (name.isEmpty())
        name = properties.value(QStringLiteral("Name")).toString();
    const bool hasClass = properties.contains(QStringLiteral("Class"));
    QBluetoothDeviceInfo info(address, name, properties.value(QStringLiteral("Class")).toUInt());
    if (properties.contains(QStringLiteral("RSSI")))
        info.setRssi(static_cast<qint16>(properties.value(QStringLiteral("RSSI")).toInt()));
    else
        info.setCached(true); // known to the daemon, but not seen by this discovery
    info.setServiceUuids(uuidList(properties.value(QStringLiteral("UUIDs"))));
    const QVariantMap manufacturer = properties.value(QStringLiteral("ManufacturerData")).toMap();
    for (auto it = manufacturer.cbegin(); it != manufacturer.cend(); ++it)
        info.setManufacturerData(static_cast<quint16>(it.key().toUInt()), it.value().toByteArray());
    const QVariantMap serviceData = properties.value(QStringLiteral("ServiceData")).toMap();
    for (auto it = serviceData.cbegin(); it != serviceData.cend(); ++it)
        info.setServiceData(QBluetoothUuid(it.key()), it.value().toByteArray());
    // BlueZ does not say which radios a device has: a class of device comes from BR/EDR inquiry, and an appearance,
    // a random address or advertising data come from LE.
    const bool lowEnergy = properties.contains(QStringLiteral("Appearance")) ||
                           properties.value(QStringLiteral("AddressType")).toString() == QLatin1String("random") ||
                           !manufacturer.isEmpty() || !serviceData.isEmpty() || !hasClass;
    QBluetoothDeviceInfo::CoreConfigurations configurations;
    if (hasClass)
        configurations |= QBluetoothDeviceInfo::BaseRateCoreConfiguration;
    if (lowEnergy)
        configurations |= QBluetoothDeviceInfo::LowEnergyCoreConfiguration;
    info.setCoreConfigurations(configurations);
    return info;
}

int changedFields(const QVariantMap &changed) {
    QBluetoothDeviceInfo::Fields fields;
    if (changed.contains(QStringLiteral("RSSI")))
        fields |= QBluetoothDeviceInfo::Field::RSSI;
    if (changed.contains(QStringLiteral("ManufacturerData")))
        fields |= QBluetoothDeviceInfo::Field::ManufacturerData;
    if (changed.contains(QStringLiteral("ServiceData")))
        fields |= QBluetoothDeviceInfo::Field::ServiceData;
    return fields.toInt();
}

// ---- Manager -------------------------------------------------------------------------------

Manager *Manager::instance() {
    // Made once and kept: the classes share it, and it holds no resources but the bus connection.
    static Manager *const manager = new Manager;
    return manager;
}

Manager::Manager() : m_bus(QDBusConnection::systemBus()) {
    registerTypes();
    if (!m_bus.isConnected())
        return;
    const QString name = QString::fromLatin1(service);
    m_watcher = new QDBusServiceWatcher(name, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &) {
        clear();
        emit daemonLost();
    });
    connect(m_watcher, &QDBusServiceWatcher::serviceRegistered, this, [this](const QString &) {
        clear();
        load();
        emit daemonFound();
    });
    m_bus.connect(name, QString(), QString::fromLatin1(objectManagerInterface), QStringLiteral("InterfacesAdded"), this,
                  SLOT(onInterfacesAdded(QDBusMessage)));
    m_bus.connect(name, QString(), QString::fromLatin1(objectManagerInterface), QStringLiteral("InterfacesRemoved"),
                  this, SLOT(onInterfacesRemoved(QDBusMessage)));
    m_bus.connect(name, QString(), QString::fromLatin1(propertiesInterface), QStringLiteral("PropertiesChanged"), this,
                  SLOT(onPropertiesChanged(QDBusMessage)));
    load();
}

void Manager::load() {
    QDBusMessage message = QDBusMessage::createMethodCall(QString::fromLatin1(service), QStringLiteral("/"),
                                                          QString::fromLatin1(objectManagerInterface),
                                                          QStringLiteral("GetManagedObjects"));
    message.setAutoStartService(false);
    const QDBusMessage reply = m_bus.call(message, QDBus::Block, loadTimeout);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        m_available = false;
        return;
    }
    m_available = true;
    const QVariantMap objects = normalize(reply.arguments().at(0)).toMap();
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        Interfaces &interfaces = m_objects[it.key()];
        const QVariantMap map = it.value().toMap();
        for (auto i = map.cbegin(); i != map.cend(); ++i)
            interfaces.insert(i.key(), i.value().toMap());
    }
}

void Manager::clear() {
    const QMap<QString, Interfaces> gone = std::exchange(m_objects, {});
    m_available = false;
    for (auto it = gone.cbegin(); it != gone.cend(); ++it)
        emit interfacesRemoved(it.key(), it.value().keys());
}

void Manager::onInterfacesAdded(const QDBusMessage &message) {
    const QVariantList arguments = message.arguments();
    if (arguments.size() < 2)
        return;
    m_available = true;
    const QString path = normalize(arguments.at(0)).toString();
    const QVariantMap map = normalize(arguments.at(1)).toMap();
    Interfaces &interfaces = m_objects[path];
    QStringList added;
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        QVariantMap &properties = interfaces[it.key()];
        const QVariantMap values = it.value().toMap();
        for (auto v = values.cbegin(); v != values.cend(); ++v)
            properties.insert(v.key(), v.value());
        added.append(it.key());
    }
    emit interfacesAdded(path, added);
}

void Manager::onInterfacesRemoved(const QDBusMessage &message) {
    const QVariantList arguments = message.arguments();
    if (arguments.size() < 2)
        return;
    const QString path = normalize(arguments.at(0)).toString();
    const QStringList removed = normalize(arguments.at(1)).toStringList();
    auto it = m_objects.find(path);
    if (it == m_objects.end())
        return;
    for (const QString &interface : removed)
        it->remove(interface);
    if (it->isEmpty())
        m_objects.erase(it);
    emit interfacesRemoved(path, removed);
}

void Manager::onPropertiesChanged(const QDBusMessage &message) {
    const QVariantList arguments = message.arguments();
    if (arguments.size() < 2)
        return;
    const QString path = message.path();
    const QString interface = arguments.at(0).toString();
    const QVariantMap changed = normalize(arguments.at(1)).toMap();
    const QStringList invalidated = arguments.size() > 2 ? normalize(arguments.at(2)).toStringList() : QStringList();
    auto it = m_objects.find(path);
    if (it == m_objects.end() || !it->contains(interface))
        return; // an object that the daemon has not announced
    QVariantMap &properties = (*it)[interface];
    for (auto v = changed.cbegin(); v != changed.cend(); ++v)
        properties.insert(v.key(), v.value());
    for (const QString &name : invalidated)
        properties.remove(name);
    emit propertiesChanged(path, interface, changed, invalidated);
}

QStringList Manager::adapters() const {
    QStringList paths;
    for (auto it = m_objects.cbegin(); it != m_objects.cend(); ++it)
        if (it->contains(QLatin1String(adapterInterface)))
            paths.append(it.key());
    std::sort(paths.begin(), paths.end());
    return paths;
}

QString Manager::adapterPath(const QBluetoothAddress &address) const {
    const QStringList paths = adapters();
    if (address.isNull())
        return paths.value(0);
    for (const QString &path : paths)
        if (QBluetoothAddress(property(path, adapterInterface, "Address").toString()) == address)
            return path;
    return QString();
}

QString Manager::devicePath(const QString &adapter, const QBluetoothAddress &address) const {
    if (adapter.isEmpty() || address.isNull())
        return QString();
    for (auto it = m_objects.cbegin(); it != m_objects.cend(); ++it) {
        if (!isBelow(it.key(), adapter))
            continue;
        const auto device = it->constFind(QLatin1String(deviceInterface));
        if (device != it->cend() && QBluetoothAddress(device->value(QStringLiteral("Address")).toString()) == address)
            return it.key();
    }
    return QString();
}

QStringList Manager::objectsBelow(const QString &parent, const char *interface) const {
    QStringList paths;
    const QString name = QString::fromLatin1(interface);
    for (auto it = m_objects.cbegin(); it != m_objects.cend(); ++it)
        if (it.key() != parent && isBelow(it.key(), parent) && it->contains(name))
            paths.append(it.key());
    return paths; // QMap keeps them sorted
}

bool Manager::hasInterface(const QString &path, const char *interface) const {
    const auto it = m_objects.constFind(path);
    return it != m_objects.cend() && it->contains(QLatin1String(interface));
}

QVariantMap Manager::properties(const QString &path, const char *interface) const {
    const auto it = m_objects.constFind(path);
    return it == m_objects.cend() ? QVariantMap() : it->value(QLatin1String(interface));
}

QVariant Manager::property(const QString &path, const char *interface, const char *name) const {
    return properties(path, interface).value(QLatin1String(name));
}

void Manager::call(const QString &path, const char *interface, const char *method, const QVariantList &arguments,
                   const std::function<void(const QDBusMessage &)> &finished, int timeout) {
    QDBusMessage message = QDBusMessage::createMethodCall(QString::fromLatin1(service), path,
                                                          QString::fromLatin1(interface), QString::fromLatin1(method));
    message.setArguments(arguments);
    message.setAutoStartService(false);
    if (!finished) {
        m_bus.call(message, QDBus::NoBlock, timeout);
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(message, timeout), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [finished](QDBusPendingCallWatcher *self) {
        const QDBusMessage reply = self->reply();
        self->deleteLater();
        finished(reply);
    });
}

void Manager::setProperty(const QString &path, const char *interface, const char *name, const QVariant &value,
                          const std::function<void(const QDBusMessage &)> &finished) {
    call(path, propertiesInterface, "Set",
         {QString::fromLatin1(interface), QString::fromLatin1(name), QVariant::fromValue(QDBusVariant(value))},
         finished);
}

} // namespace NtBluez

#include "moc_qbluez_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
