// MIT License - see LICENSE
#include "qpa/qdesktopportal_p.h"

#include "qpa/qplatformintegration_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qurl.h>
#include <QtDBus/qdbusargument.h>
#include <QtDBus/qdbusconnection.h>
#include <QtDBus/qdbusextratypes.h>
#include <QtDBus/qdbusmessage.h>
#include <QtDBus/qdbusmetatype.h>

#include <atomic>

namespace QtPrivate {

inline QDBusArgument &operator<<(QDBusArgument &argument, const PortalFilterRule &rule) {
    argument.beginStructure();
    argument << rule.type << rule.pattern;
    argument.endStructure();
    return argument;
}

inline const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFilterRule &rule) {
    argument.beginStructure();
    argument >> rule.type >> rule.pattern;
    argument.endStructure();
    return argument;
}

inline QDBusArgument &operator<<(QDBusArgument &argument, const PortalFilter &filter) {
    argument.beginStructure();
    argument << filter.name << filter.rules;
    argument.endStructure();
    return argument;
}

inline const QDBusArgument &operator>>(const QDBusArgument &argument, PortalFilter &filter) {
    argument.beginStructure();
    argument >> filter.name >> filter.rules;
    argument.endStructure();
    return argument;
}

} // namespace QtPrivate

namespace {

const char *const kService = "org.freedesktop.portal.Desktop";
const char *const kPath = "/org/freedesktop/portal/desktop";
const char *const kInterface = "org.freedesktop.portal.Settings";
const char *const kAppearance = "org.freedesktop.appearance";
const char *const kColorScheme = "color-scheme";
const char *const kGnomeInterface = "org.gnome.desktop.interface";

// The portal wraps the value of Read() in a variant of its own; peel off every layer.
QVariant unwrap(QVariant value) {
    while (value.canConvert<QDBusVariant>())
        value = value.value<QDBusVariant>().variant();
    return value;
}

const char *const kFileChooser = "org.freedesktop.portal.FileChooser";
const char *const kRequest = "org.freedesktop.portal.Request";

void registerFilterTypes() {
    static const bool done = [] {
        qDBusRegisterMetaType<QtPrivate::PortalFilterRule>();
        qDBusRegisterMetaType<QList<QtPrivate::PortalFilterRule>>();
        qDBusRegisterMetaType<QtPrivate::PortalFilter>();
        qDBusRegisterMetaType<QList<QtPrivate::PortalFilter>>();
        return true;
    }();
    (void)done;
}

// A path as the portal takes it: the bytes of the name, ending with a zero byte.
QByteArray portalPath(const QString &path) {
    QByteArray bytes = path.toUtf8();
    bytes.append('\0');
    return bytes;
}

// The accent color is (ddd), red, green and blue from 0 to 1; anything else means that none is set.
QColor accentFrom(const QVariant &value) {
    double red = -1, green = -1, blue = -1;
    if (value.canConvert<QDBusArgument>()) {
        const QDBusArgument argument = value.value<QDBusArgument>();
        if (argument.currentSignature() != QLatin1String("(ddd)"))
            return QColor();
        argument.beginStructure();
        argument >> red >> green >> blue;
        argument.endStructure();
    } else if (const QVariantList parts = value.toList(); parts.size() == 3) {
        red = parts.at(0).toDouble();
        green = parts.at(1).toDouble();
        blue = parts.at(2).toDouble();
    }
    for (const double part : {red, green, blue}) {
        if (!(part >= 0 && part <= 1))
            return QColor();
    }
    return QColor::fromRgbF(red, green, blue);
}

QStringList stringsOf(const QVariant &value) {
    const QVariant inner = unwrap(value);
    if (inner.canConvert<QDBusArgument>())
        return qdbus_cast<QStringList>(inner.value<QDBusArgument>());
    return inner.toStringList();
}

} // namespace

QDesktopPortalSettings::QDesktopPortalSettings(QObject *parent) : QObject(parent) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    const std::pair<const char *, const char *> settings[] = {
        {kAppearance, kColorScheme},     {kAppearance, "accent-color"},  {kAppearance, "contrast"},
        {kAppearance, "reduced-motion"}, {kGnomeInterface, "font-name"}, {kGnomeInterface, "enable-animations"},
        {kGnomeInterface, "icon-theme"},
    };
    for (const auto &[nameSpace, key] : settings) {
        QDBusMessage call =
            QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                           QString::fromLatin1(kInterface), QString::fromLatin1("Read"));
        call << QString::fromLatin1(nameSpace) << QString::fromLatin1(key);
        const QDBusMessage reply = bus.call(call, QDBus::Block, 500);
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            apply(QString::fromLatin1(nameSpace), QString::fromLatin1(key), reply.arguments().at(0));
            continue;
        }
        // A portal that is not there or does not answer would hold up the start once for every setting.
        const QString error = reply.errorName();
        if (error == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown") ||
            error == QLatin1String("org.freedesktop.DBus.Error.NoReply"))
            break;
    }
    bus.connect(QString::fromLatin1(kService), QString::fromLatin1(kPath), QString::fromLatin1(kInterface),
                QString::fromLatin1("SettingChanged"), this, SLOT(settingChanged(QString, QString, QDBusVariant)));
}

Qt::ColorScheme QDesktopPortalSettings::schemeFromValue(unsigned value) {
    switch (value) {
    case 1:
        return Qt::ColorScheme::Dark;
    case 2:
        return Qt::ColorScheme::Light;
    default:
        return Qt::ColorScheme::Unknown; // "no preference"
    }
}

void QDesktopPortalSettings::settingChanged(const QString &nameSpace, const QString &key, const QDBusVariant &value) {
    apply(nameSpace, key, value.variant());
}

void QDesktopPortalSettings::apply(const QString &nameSpace, const QString &key, const QVariant &value) {
    const QVariant inner = unwrap(value);
    // Stores `next` in `member` and tells whether that changed it.
    const auto take = [](auto &member, const auto &next) {
        if (member == next)
            return false;
        member = next;
        return true;
    };
    bool changed = false;
    if (nameSpace == QLatin1String(kAppearance)) {
        if (key == QLatin1String(kColorScheme)) {
            if (inner.canConvert<unsigned>() && take(m_scheme, schemeFromValue(inner.toUInt())))
                colorSchemeChanged(m_scheme);
        } else if (key == QLatin1String("accent-color")) {
            changed = take(m_accent, accentFrom(inner));
        } else if (key == QLatin1String("contrast")) {
            changed = take(m_highContrast, inner.toUInt() == 1); // 1 asks for more contrast
        } else if (key == QLatin1String("reduced-motion")) {
            changed = take(m_reducedMotion, inner.toUInt() == 1); // 1 asks for less motion
        }
    } else if (nameSpace == QLatin1String(kGnomeInterface)) {
        if (key == QLatin1String("font-name"))
            changed = take(m_font, inner.toString());
        else if (key == QLatin1String("enable-animations"))
            changed = take(m_animations, inner.toBool());
        else if (key == QLatin1String("icon-theme"))
            changed = take(m_iconTheme, inner.toString());
    }
    if (changed)
        settingsChanged();
}

QDesktopPortalFileChooser::QDesktopPortalFileChooser(QObject *parent) : QObject(parent) {}

QList<QtPrivate::PortalFilter> QDesktopPortalFileChooser::filtersFor(const QStringList &nameFilters) {
    QList<QtPrivate::PortalFilter> filters;
    for (const QString &nameFilter : nameFilters) {
        QtPrivate::PortalFilter filter;
        // The whole filter is its name, so that the filter the user chose can be told from the answer.
        filter.name = nameFilter;
        for (const QString &pattern : QtPrivate::nameFilterPatterns(nameFilter))
            filter.rules.append({0, pattern});
        filters.append(filter);
    }
    return filters;
}

QString QDesktopPortalFileChooser::requestPath(const QString &uniqueName, const QString &token) {
    QString sender = uniqueName.startsWith(QLatin1Char(':')) ? uniqueName.mid(1) : uniqueName;
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    return QStringLiteral("/org/freedesktop/portal/desktop/request/") + sender + QLatin1Char('/') + token;
}

QStringList QDesktopPortalFileChooser::filesOf(const QStringList &uris) {
    QStringList files;
    for (const QString &uri : uris) {
        const QUrl url(uri);
        if (url.isLocalFile())
            files.append(url.toLocalFile());
    }
    return files;
}

bool QDesktopPortalFileChooser::run(const QPlatformFileDialogOptions &options, const QString &parentWindow,
                                    QPlatformFileDialogResult *result) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    // The version says whether there is a file chooser at all, and what it can do: choosing a directory came with
    // version 3, the starting directory of OpenFile with version 4.
    QDBusMessage get = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                      QStringLiteral("org.freedesktop.DBus.Properties"),
                                                      QStringLiteral("Get"));
    get << QString::fromLatin1(kFileChooser) << QStringLiteral("version");
    // The portal may be started by the call, which takes a moment.
    const QDBusMessage version = bus.call(get, QDBus::Block, 5000);
    if (version.type() != QDBusMessage::ReplyMessage || version.arguments().isEmpty())
        return false;
    const uint level = unwrap(version.arguments().constFirst()).toUInt();
    if (level == 0 || (options.mode == QPlatformFileDialogOptions::Directory && level < 3))
        return false;

    registerFilterTypes();
    static std::atomic<int> counter{0};
    const QString token = QStringLiteral("nt%1_%2").arg(QCoreApplication::applicationPid()).arg(++counter);
    QString path = requestPath(bus.baseService(), token);
    const QString service = QString::fromLatin1(kService);
    const QString request = QString::fromLatin1(kRequest);
    const QString signal = QStringLiteral("Response");
    const char *slot = SLOT(response(uint, QVariantMap));
    // Listen before calling, so that an answer that comes at once is not missed.
    bus.connect(service, path, request, signal, this, slot);

    QVariantMap map;
    map.insert(QStringLiteral("handle_token"), token);
    map.insert(QStringLiteral("modal"), true);
    if (!options.acceptLabel.isEmpty())
        map.insert(QStringLiteral("accept_label"), options.acceptLabel);
    const bool save = options.mode == QPlatformFileDialogOptions::SaveFile;
    if (save) {
        if (!options.fileName.isEmpty())
            map.insert(QStringLiteral("current_name"), options.fileName);
        if (!options.directory.isEmpty())
            map.insert(QStringLiteral("current_folder"), portalPath(options.directory));
    } else {
        map.insert(QStringLiteral("multiple"), options.mode == QPlatformFileDialogOptions::OpenFiles);
        map.insert(QStringLiteral("directory"), options.mode == QPlatformFileDialogOptions::Directory);
        if (level >= 4 && !options.directory.isEmpty())
            map.insert(QStringLiteral("current_folder"), portalPath(options.directory));
    }
    if (options.mode != QPlatformFileDialogOptions::Directory) {
        const QList<QtPrivate::PortalFilter> filters = filtersFor(options.nameFilters);
        map.insert(QStringLiteral("filters"), QVariant::fromValue(filters));
        const qsizetype chosen = options.nameFilters.indexOf(options.selectedNameFilter);
        if (chosen >= 0)
            map.insert(QStringLiteral("current_filter"), QVariant::fromValue(filters.at(chosen)));
    }

    QDBusMessage call = QDBusMessage::createMethodCall(service, QString::fromLatin1(kPath),
                                                       QString::fromLatin1(kFileChooser),
                                                       save ? QStringLiteral("SaveFile") : QStringLiteral("OpenFile"));
    call << parentWindow << options.title << map;
    m_answered = false;
    m_code = 2;
    m_results.clear();
    const QDBusMessage reply = bus.call(call, QDBus::Block, 5000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        bus.disconnect(service, path, request, signal, this, slot);
        return false;
    }
    // A portal older than version 0.9 ignores the token and makes a request of its own name.
    const QString handle = qvariant_cast<QDBusObjectPath>(reply.arguments().constFirst()).path();
    if (!handle.isEmpty() && handle != path) {
        bus.disconnect(service, path, request, signal, this, slot);
        path = handle;
        bus.connect(service, path, request, signal, this, slot);
    }
    if (!m_answered) {
        QEventLoop loop;
        m_loop = &loop;
        loop.exec();
        m_loop = nullptr;
    }
    bus.disconnect(service, path, request, signal, this, slot);

    // 0 is a choice, 1 that the user canceled and 2 that the chooser went away in some other way.
    result->accepted = m_code == 0;
    result->files = filesOf(stringsOf(m_results.value(QStringLiteral("uris"))));
    if (result->files.isEmpty())
        result->accepted = false;
    const QVariant current = unwrap(m_results.value(QStringLiteral("current_filter")));
    if (current.canConvert<QDBusArgument>()) {
        const auto filter = qdbus_cast<QtPrivate::PortalFilter>(current.value<QDBusArgument>());
        if (options.nameFilters.contains(filter.name))
            result->selectedNameFilter = filter.name;
    }
    return true;
}

void QDesktopPortalFileChooser::response(uint code, const QVariantMap &results) {
    m_answered = true;
    m_code = code;
    m_results = results;
    if (m_loop)
        m_loop->quit();
}

#include "moc_qdesktopportal_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
