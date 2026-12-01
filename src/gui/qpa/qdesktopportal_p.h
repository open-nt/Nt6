// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>

class QDBusVariant;
class QEventLoop;
struct QPlatformFileDialogOptions;
struct QPlatformFileDialogResult;

// Reads the appearance settings of the desktop from the XDG desktop portal
// (org.freedesktop.portal.Settings) and follows them as they change.
class QDesktopPortalSettings : public QObject {
    Q_OBJECT
public:
    explicit QDesktopPortalSettings(QObject *parent = nullptr);

    // Unknown if there is no session bus or no portal, or it has no color scheme.
    Qt::ColorScheme colorScheme() const { return m_scheme; }

    // Converts the value of org.freedesktop.appearance color-scheme: 1 is dark and 2 is light.
    static Qt::ColorScheme schemeFromValue(unsigned value);

    // The accent color, the interface font and the icon theme; invalid and empty without them.
    QColor accentColor() const { return m_accent; }
    QString interfaceFont() const { return m_font; }
    QString iconThemeName() const { return m_iconTheme; }
    // Whether the user asks for more contrast or less motion, and whether the desktop animates (it does unless it
    // says not to).
    bool highContrast() const { return m_highContrast; }
    bool reducedMotion() const { return m_reducedMotion; }
    bool animationsEnabled() const { return m_animations; }

    // Takes the value of the setting `key` of `nameSpace`, as read or as the portal says it changed to, and emits the
    // signal for it if that changed anything. Settings that are not known are ignored. A test calls this in the place
    // of the portal, and may give the accent color as a list of three numbers.
    void apply(const QString &nameSpace, const QString &key, const QVariant &value);

signals:
    void colorSchemeChanged(Qt::ColorScheme scheme) { emitSignal(&QDesktopPortalSettings::colorSchemeChanged, scheme); }
    // One of the other settings changed.
    void settingsChanged() { emitSignal(&QDesktopPortalSettings::settingsChanged); }

private slots:
    void settingChanged(const QString &nameSpace, const QString &key, const QDBusVariant &value);

private:
    Qt::ColorScheme m_scheme = Qt::ColorScheme::Unknown;
    QColor m_accent;
    QString m_font;
    QString m_iconTheme;
    bool m_highContrast = false;
    bool m_reducedMotion = false;
    bool m_animations = true;
};

namespace QtPrivate {

// A rule of a filter of the FileChooser portal: (us), a glob pattern (type 0) or a MIME type (type 1).
struct PortalFilterRule {
    uint type = 0;
    QString pattern;
};

// A filter of the FileChooser portal: (sa(us)), a name and its rules.
struct PortalFilter {
    QString name;
    QList<PortalFilterRule> rules;
};

} // namespace QtPrivate

// Shows the file chooser of the desktop through the XDG desktop portal (org.freedesktop.portal.FileChooser): the
// GNOME or KDE dialog, or whichever the desktop provides, even to a program in a sandbox.
class QDesktopPortalFileChooser : public QObject {
    Q_OBJECT
public:
    explicit QDesktopPortalFileChooser(QObject *parent = nullptr);

    // Shows the chooser for `options` over the window with the handle `parentWindow` ("x11:<hex id>", or empty) and
    // waits for the user. Returns false, having shown nothing, if there is no session bus or no portal with a file
    // chooser that can do what the options ask.
    bool run(const QPlatformFileDialogOptions &options, const QString &parentWindow, QPlatformFileDialogResult *result);

    // The portal filters of name filters such as "Images (*.png *.jpg)"; a filter without patterns matches "*".
    static QList<QtPrivate::PortalFilter> filtersFor(const QStringList &nameFilters);
    // The object path of the request that the portal makes for a call with `token` from the connection with the unique
    // name `uniqueName` (":1.42"), on which its Response signal comes.
    static QString requestPath(const QString &uniqueName, const QString &token);
    // The local files of the URIs that the portal answered with; URIs that are not file: URIs are left out.
    static QStringList filesOf(const QStringList &uris);

private slots:
    void response(uint code, const QVariantMap &results);

private:
    QEventLoop *m_loop = nullptr;
    bool m_answered = false;
    uint m_code = 2;
    QVariantMap m_results;
};
