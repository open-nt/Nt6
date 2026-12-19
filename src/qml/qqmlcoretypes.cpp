// MIT License - see LICENSE
//
// The QtCore module of QML: Settings, StandardPaths and the permission types.
#include "qqmlcoretypes_p.h"

#include "qqmlengine_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qcoreevent.h>
#include <QtCore/qdebug.h>
#include <QtCore/qsettings.h>

namespace {

QVariantList toUrls(const QStringList &paths) {
    QVariantList urls;
    urls.reserve(paths.size());
    for (const QString &path : paths)
        urls.append(QUrl::fromLocalFile(path));
    return urls;
}

QUrl toUrl(const QString &path) { return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path); }

} // namespace

// ---- Settings ----

QQmlSettings::QQmlSettings(QObject *parent) : QObject(parent) {
    // Written a moment after a change, so that a property that changes often is written once.
    m_storeTimer.setSingleShot(true);
    m_storeTimer.setInterval(500);
    connect(&m_storeTimer, &QTimer::timeout, this, [this] { store(); });
}

QQmlSettings::~QQmlSettings() {
    if (m_storeTimer.isActive())
        store();
}

void QQmlSettings::setCategory(const QString &category) {
    if (m_category == category)
        return;
    if (m_storeTimer.isActive())
        store();
    m_category = category;
    emit categoryChanged(category);
    reset();
}

void QQmlSettings::setLocation(const QUrl &location) {
    if (m_location == location)
        return;
    if (m_storeTimer.isActive())
        store();
    m_location = location;
    m_settings.reset();
    emit locationChanged(location);
    reset();
}

QSettings *QQmlSettings::settings() const {
    if (!m_settings) {
        if (m_location.isEmpty())
            m_settings = std::make_unique<QSettings>();
        else
            m_settings = std::make_unique<QSettings>(
                m_location.isLocalFile() ? m_location.toLocalFile() : m_location.toString(), QSettings::IniFormat);
    }
    return m_settings.get();
}

QString QQmlSettings::key(const QString &name) const {
    return m_category.isEmpty() ? name : m_category + QLatin1Char('/') + name;
}

QVariant QQmlSettings::value(const QString &key, const QVariant &defaultValue) const {
    return settings()->value(this->key(key), defaultValue);
}

void QQmlSettings::setValue(const QString &key, const QVariant &value) { settings()->setValue(this->key(key), value); }

void QQmlSettings::sync() {
    if (m_storeTimer.isActive())
        store();
    settings()->sync();
}

void QQmlSettings::componentComplete() {
    m_complete = true;
    load();
}

void QQmlSettings::reset() {
    if (m_complete)
        load();
}

namespace {

// The properties declared in QML on `object`, with their types.
QList<QPair<QString, QString>> declaredProperties(QObject *object) {
    QList<QPair<QString, QString>> names;
    QtQmlPrivate::EngineData *data = QtQmlPrivate::EngineData::of(object);
    QtQmlPrivate::ObjectData *o = data ? data->data(object, false) : nullptr;
    if (!o)
        return names;
    for (const QtQmlPrivate::DeclaredProperty &p : o->properties)
        names.append({p.name, p.type});
    return names;
}

// A value read from the settings in the type the property was declared with: an INI file gives strings back.
QVariant typed(QVariant value, const QString &type) {
    QMetaType target;
    if (type == QLatin1String("bool"))
        target = QMetaType::fromType<bool>();
    else if (type == QLatin1String("int"))
        target = QMetaType::fromType<int>();
    else if (type == QLatin1String("real") || type == QLatin1String("double"))
        target = QMetaType::fromType<double>();
    else if (type == QLatin1String("string") || type == QLatin1String("url"))
        target = QMetaType::fromType<QString>();
    if (target.isValid() && value.metaType() != target && value.canConvert(target))
        value.convert(target);
    return value;
}

} // namespace

void QQmlSettings::load() {
    QtQmlPrivate::EngineData *data = QtQmlPrivate::EngineData::of(this);
    if (!data)
        return;
    QSettings *s = settings();
    m_loading = true;
    for (const auto &[name, type] : declaredProperties(this)) {
        const QString k = key(name);
        if (!s->contains(k))
            continue;
        data->setDeclared(this, name, data->rt->fromVariant(typed(s->value(k), type)), false);
    }
    m_loading = false;
}

void QQmlSettings::store() {
    m_storeTimer.stop();
    QtQmlPrivate::EngineData *data = QtQmlPrivate::EngineData::of(this);
    if (!data)
        return;
    QSettings *s = settings();
    for (const auto &[name, type] : declaredProperties(this)) {
        QtJSPrivate::Value value;
        if (data->getDeclared(this, name, &value))
            s->setValue(key(name), data->rt->toVariant(value));
    }
    s->sync();
}

bool QQmlSettings::event(QEvent *event) {
    if (event->type() == QEvent::DynamicPropertyChange && m_complete && !m_loading)
        m_storeTimer.start();
    return QObject::event(event);
}

// ---- StandardPaths ----

QString QQmlStandardPaths::displayName(int type) const {
    return QStandardPaths::displayName(static_cast<QStandardPaths::StandardLocation>(type));
}

QUrl QQmlStandardPaths::findExecutable(const QString &executableName, const QStringList &paths) const {
    return toUrl(QStandardPaths::findExecutable(executableName, paths));
}

QUrl QQmlStandardPaths::locate(int type, const QString &fileName, int options) const {
    return toUrl(
        QStandardPaths::locate(static_cast<QStandardPaths::StandardLocation>(type), fileName,
                               QStandardPaths::LocateOptions(static_cast<QStandardPaths::LocateOption>(options))));
}

QVariantList QQmlStandardPaths::locateAll(int type, const QString &fileName, int options) const {
    return toUrls(
        QStandardPaths::locateAll(static_cast<QStandardPaths::StandardLocation>(type), fileName,
                                  QStandardPaths::LocateOptions(static_cast<QStandardPaths::LocateOption>(options))));
}

QVariantList QQmlStandardPaths::standardLocations(int type) const {
    return toUrls(QStandardPaths::standardLocations(static_cast<QStandardPaths::StandardLocation>(type)));
}

QUrl QQmlStandardPaths::writableLocation(int type) const {
    return toUrl(QStandardPaths::writableLocation(static_cast<QStandardPaths::StandardLocation>(type)));
}

// ---- Permissions ----

void QQmlPermission::updateStatus() {
    QCoreApplication *app = QCoreApplication::instance();
    const Qt::PermissionStatus status = app ? app->checkPermission(permission()) : Qt::PermissionStatus::Undetermined;
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void QQmlPermission::request() {
    QCoreApplication *app = QCoreApplication::instance();
    if (!app)
        return;
    app->requestPermission(permission(), this, [this](const QPermission &) { updateStatus(); });
}

void QQmlBluetoothPermission::setCommunicationModes(int modes) {
    if (m_modes == modes)
        return;
    m_modes = modes;
    emit communicationModesChanged();
    updateStatus();
}

QPermission QQmlBluetoothPermission::permission() const {
    QBluetoothPermission p;
    p.setCommunicationModes(
        QBluetoothPermission::CommunicationModes(static_cast<QBluetoothPermission::CommunicationMode>(m_modes)));
    return p;
}

void QQmlLocationPermission::setAccuracy(Accuracy accuracy) {
    if (m_accuracy == accuracy)
        return;
    m_accuracy = accuracy;
    emit accuracyChanged();
    updateStatus();
}

void QQmlLocationPermission::setAvailability(Availability availability) {
    if (m_availability == availability)
        return;
    m_availability = availability;
    emit availabilityChanged();
    updateStatus();
}

QPermission QQmlLocationPermission::permission() const {
    QLocationPermission p;
    p.setAccuracy(static_cast<QLocationPermission::Accuracy>(m_accuracy));
    p.setAvailability(static_cast<QLocationPermission::Availability>(m_availability));
    return p;
}

void QQmlCalendarPermission::setAccessMode(AccessMode mode) {
    if (m_mode == mode)
        return;
    m_mode = mode;
    emit accessModeChanged();
    updateStatus();
}

QPermission QQmlCalendarPermission::permission() const {
    QCalendarPermission p;
    p.setAccessMode(static_cast<QCalendarPermission::AccessMode>(m_mode));
    return p;
}

void QQmlContactsPermission::setAccessMode(AccessMode mode) {
    if (m_mode == mode)
        return;
    m_mode = mode;
    emit accessModeChanged();
    updateStatus();
}

QPermission QQmlContactsPermission::permission() const {
    QContactsPermission p;
    p.setAccessMode(static_cast<QContactsPermission::AccessMode>(m_mode));
    return p;
}

// ---- Registration ----

namespace QtQmlPrivate {

namespace {

template <typename T> TypeInfo coreType(const char *name) {
    TypeInfo t;
    t.module = QStringLiteral("QtCore");
    t.major = 6;
    t.minor = 0;
    t.name = QString::fromLatin1(name);
    t.metaObject = &T::staticMetaObject;
    t.create = [] { return static_cast<QObject *>(new T); };
    return t;
}

} // namespace

void registerCoreModule(TypeRegistry *registry) {
    registry->add(coreType<QQmlSettings>("Settings"));
    TypeInfo paths = coreType<QQmlStandardPaths>("StandardPaths");
    paths.create = nullptr;
    paths.singleton = true;
    paths.singletonFactory = [](QQmlEngine *, QJSEngine *) { return static_cast<QObject *>(new QQmlStandardPaths); };
    registry->add(paths);
    registry->add(coreType<QQmlCameraPermission>("CameraPermission"));
    registry->add(coreType<QQmlMicrophonePermission>("MicrophonePermission"));
    registry->add(coreType<QQmlBluetoothPermission>("BluetoothPermission"));
    registry->add(coreType<QQmlLocationPermission>("LocationPermission"));
    registry->add(coreType<QQmlCalendarPermission>("CalendarPermission"));
    registry->add(coreType<QQmlContactsPermission>("ContactsPermission"));
}

} // namespace QtQmlPrivate

#include "moc_qqmlcoretypes_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
