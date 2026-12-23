// MIT License - see LICENSE
#include <QtGui/qcursor.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qicon.h>

#include "qaccessible_p.h"
#include "qcoreapplication_p.h"
#include "qfont_p.h"
#include "qicon_p.h"
#include "qpa/qplatforminputcontext_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformwindow_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qwindow_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qpointer.h>
#include <QtGui/qevent.h>
#include <QtGui/qscreen.h>
#include <QtGui/qstylehints.h>
#include <QtGui/qwindow.h>

#include <QtCore/qfileinfo.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
#if defined(__linux__) && !defined(__ZEPHYR__)
#include <fcntl.h>
#include <linux/kd.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

/*!
    \module NtGui
    \title Nt GUI C++ Classes
    \brief Windows, events, painting and images.
    \cmaketarget Nt::Gui

    Nt GUI provides the classes for graphical applications: QGuiApplication,
    QWindow and its input events, and QPainter with QImage for drawing. It talks
    to the window system through a platform integration, as Qt does. The
    platforms are \c xcb (X11, also through XWayland), \c android (see \l{Nt on Android}), \c wasm (see
    \l{Nt on the Web}) and \c offscreen, a
    headless platform for tests. Choose one with the \c{-platform} option or
    the \c QT_QPA_PLATFORM environment variable.

    Link with \c Nt::Gui and include \c{<QGuiApplication>}.
*/

namespace {

struct GuiState {
    std::unique_ptr<QPlatformIntegration> integration;
    QList<QScreen *> screens;
    QList<QWindow *> windows;
    QWindow *focus = nullptr;
    Qt::MouseButtons buttons;
    Qt::KeyboardModifiers modifiers;
    bool quitOnLastWindowClosed = true;
    QPoint cursorPosition;
    QList<QCursor> overrideCursors; // the last one is the one that shows
    QString platformName;
    QStyleHints *styleHints = nullptr;
    std::unique_ptr<QPlatformInputContext> inputContext; // the default one, see GuiAccess::defaultInputContext()
    bool inputContextMade = false;
    QPointer<QObject> focusObject; // what GuiAccess::focusObjectChanged() last told
};

GuiState *g_state = nullptr;
// What Nt Widgets does about changed desktop settings; it outlives g_state.
QtPrivate::DesktopSettingsHandler g_desktopSettingsHandler = nullptr;
QGuiApplication *g_app = nullptr;

bool envSet(const char *name) {
    const char *v = std::getenv(name);
    return v && *v;
}

#if defined(__linux__) && !defined(__ZEPHYR__)
// True when the foreground virtual console shows text, so that no display server is drawing on the screen and the
// framebuffer is free to take; false also when the console cannot be read.
bool consoleIsFree() {
    const int fd = ::open("/dev/tty0", O_RDONLY | O_CLOEXEC | O_NOCTTY);
    if (fd < 0)
        return false;
    int mode = -1;
    const bool text = ioctl(fd, KDGETMODE, &mode) == 0 && mode == KD_TEXT;
    ::close(fd);
    return text;
}
#elif !defined(__ZEPHYR__)
bool consoleIsFree() { return false; }
#endif

QString chooseDefaultPlatform() {
    const QStringList names = QtPrivate::availablePlatforms();
    if (names.contains(QString::fromLatin1("android")))
        return QString::fromLatin1("android");
    // Zephyr: the display of the devicetree, if it chooses one.
    if (names.contains(QString::fromLatin1("zephyr")))
        return QString::fromLatin1("zephyr");
    if (names.contains(QString::fromLatin1("windows")))
        return QString::fromLatin1("windows");
    if (names.contains(QString::fromLatin1("cocoa")))
        return QString::fromLatin1("cocoa");
    if (names.contains(QString::fromLatin1("wasm")))
        return QString::fromLatin1("wasm");
    const bool haveDisplay = envSet("DISPLAY");
    if (haveDisplay && names.contains(QString::fromLatin1("xcb")))
        return QString::fromLatin1("xcb");
#ifdef __ZEPHYR__
    std::fputs("Nt GUI: the devicetree chooses no display (zephyr,display); using the offscreen platform\n", stderr);
    return QString::fromLatin1("offscreen");
#else
    // A Wayland session without XWayland: wayland, or offscreen if the compositor cannot be reached.
    if (envSet("WAYLAND_DISPLAY") && names.contains(QString::fromLatin1("wayland")))
        return QString::fromLatin1("wayland;offscreen");
    // No window system: the device's own display. eglfs where there is a DRM device (without EGL or GBM it still
    // shows the windows through DRM, drawn in memory), linuxfb where there is only a framebuffer and its console
    // shows text (no display server has it), then offscreen. eglfs refuses a DRM device that a display server holds.
    QString platforms;
    bool drm = envSet("QT_QPA_EGLFS_KMS_CONFIG");
    for (int i = 0; i < 8 && !drm; ++i)
        drm = QFileInfo::exists(QStringLiteral("/dev/dri/card%1").arg(i));
    if (drm && names.contains(QString::fromLatin1("eglfs")))
        platforms += QStringLiteral("eglfs;");
    if (names.contains(QString::fromLatin1("linuxfb")) && QFileInfo::exists(QStringLiteral("/dev/fb0")) &&
        consoleIsFree())
        platforms += QStringLiteral("linuxfb;");
    return platforms + QStringLiteral("offscreen");
#endif
}

} // namespace

/*!
    \class QGuiApplication
    \brief The QGuiApplication class manages the GUI application's control flow and main settings.

    QGuiApplication adds to QCoreApplication what graphical programs need: it
    connects to the window system, owns the screens, and delivers input
    events to windows. Create one in \c main() before any QWindow:

    \code
    int main(int argc, char *argv[])
    {
        QGuiApplication app(argc, argv);
        MyWindow window;
        window.show();
        return app.exec();
    }
    \endcode

    The platform is chosen from the \c{-platform} command line option, then from
    the \c QT_QPA_PLATFORM environment variable, and otherwise it is \c windows on Windows,
    \c wasm in a browser (see \l{Nt on the Web}), \c xcb if \c DISPLAY is set, \c wayland (then \c offscreen) if only
    \c WAYLAND_DISPLAY is set. With neither, on Linux it is \c eglfs when there is a DRM device, then \c linuxfb when
    there is a framebuffer whose console no display server holds, and \c offscreen when neither starts (see
    \l{Nt GUI on Embedded Linux}). On Zephyr it is \c zephyr when the devicetree chooses a display (see \l{Nt on Zephyr}).
    A value may list platforms separated by semicolons,
    tried in turn, as in Qt. An unknown or unavailable platform aborts the program, as in Qt.

    The options that QGuiApplication reads are taken out of \c argc and \c argv, and so out of arguments(), as in
    Qt: a program that parses its command line, with QCommandLineParser for one, does not see them. \c{-reverse}
    sets the layout direction to Qt::RightToLeft.

    \differences
    Only the functions below exist. There is no clipboard, no style hints, no
    palette or font, no translators, no high-DPI settings, no \c queryKeyboardModifiers()
    and no session management. Of the command line options of QGuiApplication, only \c{-platform} and \c{-reverse}
    have an effect; the others (\c{-platformpluginpath}, \c{-platformtheme}, \c{-plugin}, \c{-qwindowtitle},
    \c{-qwindowgeometry}, \c{-qwindowicon}, \c{-session}, \c{-testability} and \c{-qmljsdebugger=}) are only
    taken out of the command line. Nt also reads \c{-platform=name}, and leaves the arguments after \c{--} alone, where Qt takes its options
    from them too.
    Platform options after a colon are read by the \c ssd1322 and \c linuxfb platforms and ignored by the others
    (\c{xcb:foo}); \c eglfs takes its settings from environment variables, as in Qt (see
    \l{Nt GUI on Embedded Linux}). There are no platform plugins:
    the platforms are built in. \c qApp is not redefined by Nt GUI; use \c qGuiApp.
    \enddifferences

    \sa QCoreApplication, QWindow, QScreen
*/

/*!
    Constructs a GUI application from \a argc and \a argv, as QCoreApplication
    does, and connects to the window system. The program aborts if the platform
    cannot be started.
*/
QGuiApplication::QGuiApplication(int &argc, char **argv) : QCoreApplication(argc, argv) {
    g_state = new GuiState;
    g_app = this;
    // The options of QGuiApplication leave the command line, as in Qt; only -platform and -reverse do something.
    const QHash<QString, QString> taken = QtPrivate::takeApplicationOptions(argc, argv,
                                                                            {{"platform", true, true, true},
                                                                             {"platformpluginpath", true, false, true},
                                                                             {"platformtheme", true, false, true},
                                                                             {"plugin", true, false, true},
                                                                             {"qwindowtitle", true, false, true},
                                                                             {"qwindowgeometry", true, false, true},
                                                                             {"qwindowicon", true, false, true},
                                                                             {"session", true, false, false},
                                                                             {"reverse", false, false, false},
                                                                             {"testability", false, false, false},
                                                                             {"qmljsdebugger", false, true, false}});
    QString name = taken.value(QStringLiteral("platform"));
    if (name.isEmpty()) {
        const char *env = std::getenv("QT_QPA_PLATFORM");
        if (env)
            name = QString::fromLocal8Bit(env);
    }
    const bool chosenByDefault = name.isEmpty();
    if (chosenByDefault)
        name = chooseDefaultPlatform();
    g_state->styleHints = new QStyleHints;
    // As in Qt, the name may list platforms to try in turn ("wayland;xcb"); each may have options after a colon.
    const QStringList candidates = name.split(QChar(';'), Qt::SkipEmptyParts);
    for (const QString &candidate : candidates) {
        QString key = candidate.trimmed();
        QString options;
        const qsizetype colon = key.indexOf(QChar(':'));
        if (colon >= 0) {
            options = key.mid(colon + 1);
            key = key.left(colon);
        }
        g_state->platformName = key.toLower();
        g_state->integration.reset(QtPrivate::createPlatformIntegration(g_state->platformName, argc, argv, options));
        if (g_state->integration)
            break;
    }
    if (!g_state->integration) {
        std::fprintf(stderr, "Nt GUI: could not start the platform \"%s\". Available platforms: %s\n",
                     name.toUtf8().constData(),
                     QtPrivate::availablePlatforms().join(QString::fromLatin1(", ")).toUtf8().constData());
        std::abort();
    }
#ifndef __ZEPHYR__
    // On Zephyr, chooseDefaultPlatform() has already said why.
    if (chosenByDefault && g_state->platformName == QLatin1String("offscreen"))
        std::fputs("Nt GUI: no display found (no DISPLAY or WAYLAND_DISPLAY, and no display device to take); using the "
                   "offscreen platform\n",
                   stderr);
#endif
    g_state->integration->initialize();
    QtPrivate::GuiAccess::setPlatformColorScheme(g_state->integration->colorScheme());
    QtPrivate::GuiAccess::applyDesktopSettings();
    if (taken.contains(QStringLiteral("reverse")))
        setLayoutDirection(Qt::RightToLeft);
    QtPrivate::initializePlatformAccessibility();
}

/*!
    Destroys the application object: the platform windows are released and the
    connection to the window system is closed.
*/
QGuiApplication::~QGuiApplication() {
    QAccessible::cleanup();
    for (QWindow *w : g_state->windows)
        w->destroy();
    QtPrivate::GuiAccess::shutdown();
    g_app = nullptr;
}

/*!
    Returns the application object, or \c nullptr if there is none or it is
    not a QGuiApplication.
*/
QGuiApplication *QGuiApplication::instance() { return g_app; }

/*!
    Returns the style hints of the application, such as its color scheme. They exist as long as the
    application object does.
*/
QStyleHints *QGuiApplication::styleHints() { return g_state ? g_state->styleHints : nullptr; }

/*!
    Returns the name of the platform, such as \c{"xcb"} or \c{"offscreen"}.
*/
QString QGuiApplication::platformName() { return g_state ? g_state->platformName : QString(); }

/*!
    Returns the primary screen, or \c nullptr if there are none.

    \sa screens()
*/
QScreen *QGuiApplication::primaryScreen() {
    return g_state && !g_state->screens.isEmpty() ? g_state->screens.first() : nullptr;
}

/*!
    Returns all screens; the primary screen comes first.
*/
QList<QScreen *> QGuiApplication::screens() { return g_state ? g_state->screens : QList<QScreen *>(); }

/*!
    Returns all windows of the application, visible or not.

    \sa topLevelWindows()
*/
QList<QWindow *> QGuiApplication::allWindows() { return g_state ? g_state->windows : QList<QWindow *>(); }

/*!
    Returns the top-level windows of the application: allWindows() without the child windows.

    \sa QWindow::isTopLevel()
*/
QList<QWindow *> QGuiApplication::topLevelWindows() {
    QList<QWindow *> list;
    for (QWindow *window : allWindows()) {
        if (window->isTopLevel())
            list.append(window);
    }
    return list;
}

/*!
    Returns the window that has the keyboard focus, or \c nullptr.
*/
QWindow *QGuiApplication::focusWindow() { return g_state ? g_state->focus : nullptr; }

/*!
    \since 5.0

    Returns the object that takes the keyboard input, which an input method sends its events to: the
    QWindow::focusObject() of focusWindow(), such as the widget with the focus. \c nullptr if no window has the focus.

    \sa focusObjectChanged()
*/
QObject *QGuiApplication::focusObject() {
    QWindow *window = focusWindow();
    return window ? window->focusObject() : nullptr;
}

/*!
    Returns the modifier keys that were down at the last key or mouse event.
*/
Qt::KeyboardModifiers QGuiApplication::keyboardModifiers() {
    return g_state ? g_state->modifiers : Qt::KeyboardModifiers();
}

/*!
    \since 6.0

    Returns the screen whose geometry contains \a point, in virtual desktop coordinates, or \c nullptr if no
    screen does.

    \sa screens(), QScreen::geometry()
*/
QScreen *QGuiApplication::screenAt(const QPoint &point) {
    for (QScreen *screen : screens())
        if (screen->geometry().contains(point))
            return screen;
    return nullptr;
}

namespace {
QString &desktopFile() {
    static QString name;
    return name;
}
} // namespace

namespace {
QIcon &applicationIcon() {
    static QIcon *icon = new QIcon; // never destroyed: windows can be made during static destruction
    return *icon;
}
} // namespace

/*!
    \since 6.0

    Returns the icon of the application, which windows without an icon of their own show; a null icon until
    setWindowIcon() sets it.
*/
QIcon QGuiApplication::windowIcon() { return applicationIcon(); }

/*!
    \since 6.0

    Sets the icon of the application to \a icon. The windows that have no icon of their own show it in the task bar
    and title bar.

    \sa QWindow::setIcon()
*/
void QGuiApplication::setWindowIcon(const QIcon &icon) {
    applicationIcon() = icon;
    for (QWindow *window : allWindows())
        if (window->icon().isNull())
            window->setIcon(QIcon()); // shows the icon of the application
}

/*!
    \since 6.0

    Sets the name of the desktop entry of the application, such as \c org.example.App, without the
    \c .desktop suffix, to \a name. Desktop environments use it to find the icon and name of the application.

    \sa desktopFileName()
*/
void QGuiApplication::setDesktopFileName(const QString &name) {
    QString n = name;
    if (n.endsWith(QLatin1String(".desktop")))
        n.chop(8);
    desktopFile() = n;
}

/*!
    \since 6.0

    Returns the name of the desktop entry of the application, empty until setDesktopFileName() sets it.
*/
QString QGuiApplication::desktopFileName() { return desktopFile(); }

namespace {
Qt::LayoutDirection g_layoutDirection = Qt::LeftToRight;
Qt::ApplicationState g_applicationState = Qt::ApplicationActive;
} // namespace

/*!
    \since 5.2

    Returns the current state of the application. It is Qt::ApplicationActive on desktop platforms; on Android it
    is Qt::ApplicationInactive while the activity is paused, for example when the user has gone to the home screen.

    \sa applicationStateChanged()
*/
Qt::ApplicationState QGuiApplication::applicationState() { return g_applicationState; }

void QtPrivate::GuiAccess::setApplicationState(Qt::ApplicationState state) {
    if (state == g_applicationState)
        return;
    g_applicationState = state;
    if (QGuiApplication *app = QGuiApplication::instance()) {
        emit app->applicationStateChanged(state);
        QEvent change(QEvent::ApplicationStateChange);
        QCoreApplication::sendEvent(app, &change);
    }
}

/*!
    \since 6.0

    Sets the layout direction of the application to \a direction. Widgets
    that have no layout direction of their own follow it.

    \sa layoutDirection()
*/
void QGuiApplication::setLayoutDirection(Qt::LayoutDirection direction) {
    if (direction == Qt::LayoutDirectionAuto)
        direction = Qt::LeftToRight;
    if (direction == g_layoutDirection)
        return;
    g_layoutDirection = direction;
    if (QGuiApplication *app = instance()) {
        emit app->layoutDirectionChanged(direction);
        QEvent change(QEvent::ApplicationLayoutDirectionChange);
        QCoreApplication::sendEvent(app, &change);
    }
}

/*!
    \since 6.0

    Returns the layout direction of the application; Qt::LeftToRight unless
    setLayoutDirection() changed it.
*/
Qt::LayoutDirection QGuiApplication::layoutDirection() { return g_layoutDirection; }

/*!
    \fn bool QGuiApplication::isLeftToRight()
    \since 6.0

    Returns \c true if the layout direction of the application is Qt::LeftToRight.
*/

/*!
    \fn bool QGuiApplication::isRightToLeft()
    \since 6.0

    Returns \c true if the layout direction of the application is Qt::RightToLeft.
*/

namespace {
QString &displayName() {
    static QString name;
    return name;
}
} // namespace

/*!
    \since 6.0

    Sets the name of the application that people read, such as in the title of its windows, to \a name.

    \sa applicationDisplayName()
*/
void QGuiApplication::setApplicationDisplayName(const QString &name) { displayName() = name; }

/*!
    \since 6.0

    Returns the name of the application that people read: the one setApplicationDisplayName() set, or
    QCoreApplication::applicationName().
*/
QString QGuiApplication::applicationDisplayName() {
    return displayName().isEmpty() ? QCoreApplication::applicationName() : displayName();
}

/*!
    Returns the mouse buttons that were down at the last mouse event.
*/
Qt::MouseButtons QGuiApplication::mouseButtons() { return g_state ? g_state->buttons : Qt::MouseButtons(); }

/*!
    Returns the default font of the application: the font that QFont() constructs. It is the desktop's interface
    font where the platform knows it, and otherwise \c{"Sans Serif"} at 9 points, as in Qt, until setFont() changes
    it.

    \sa setFont()
*/
QFont QGuiApplication::font() { return QtPrivate::applicationFont(); }

/*!
    Sets the default font of the application to \a font. It applies to fonts constructed afterwards.

    \sa font()
*/
void QGuiApplication::setFont(const QFont &font) { QtPrivate::setApplicationFont(font); }

namespace {
QtPrivate::PaletteGetter g_paletteGetter = nullptr;
QtPrivate::PaletteSetter g_paletteSetter = nullptr;
QPalette *g_guiPalette = nullptr;
} // namespace

/*!
    \since 6.0

    Returns the default palette of the application: what setPalette() set, or the standard palette. In a
    QApplication it is QApplication::palette(), the standard palette of the style.

    \sa setPalette()
*/
QPalette QGuiApplication::palette() {
    if (g_paletteGetter)
        return g_paletteGetter();
    return g_guiPalette ? *g_guiPalette : QPalette();
}

/*!
    \since 6.0

    Sets the default palette of the application to \a palette; a default-constructed QPalette restores the standard
    one. In a QApplication it is QApplication::setPalette().

    \sa palette()
*/
void QGuiApplication::setPalette(const QPalette &palette) {
    if (g_paletteSetter) {
        g_paletteSetter(palette);
        return;
    }
    delete g_guiPalette;
    g_guiPalette = palette == QPalette() ? nullptr : new QPalette(palette);
}

/*!
    Sets whether the application quits when its last visible window closes to
    \a quit. The default is \c true.

    \sa quitOnLastWindowClosed(), lastWindowClosed()
*/
void QGuiApplication::setQuitOnLastWindowClosed(bool quit) {
    if (g_state)
        g_state->quitOnLastWindowClosed = quit;
}

/*!
    Returns whether the application quits when its last visible window closes.
    The default is \c true.

    \sa setQuitOnLastWindowClosed()
*/
bool QGuiApplication::quitOnLastWindowClosed() { return g_state && g_state->quitOnLastWindowClosed; }

namespace {
void applyCursorToAllWindows() {
    for (QWindow *window : g_state->windows)
        QtPrivate::GuiAccess::applyCursor(window);
}
} // namespace

/*!
    Sets the cursor of the whole application to \a cursor: it shows over
    every window, whatever cursors the windows and their widgets have,
    until restoreOverrideCursor() takes it away again. Override cursors
    stack: each call needs a restoreOverrideCursor() of its own, and the
    cursor of the last call is the one that shows.

    \code
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    compute();
    QGuiApplication::restoreOverrideCursor();
    \endcode

    \sa restoreOverrideCursor(), changeOverrideCursor(), overrideCursor()
*/
void QGuiApplication::setOverrideCursor(const QCursor &cursor) {
    if (!g_state)
        return;
    g_state->overrideCursors.append(cursor);
    applyCursorToAllWindows();
}

/*!
    Replaces the override cursor that shows with \a cursor. Nothing happens
    if there is no override cursor.

    \sa setOverrideCursor()
*/
void QGuiApplication::changeOverrideCursor(const QCursor &cursor) {
    if (!g_state || g_state->overrideCursors.isEmpty())
        return;
    g_state->overrideCursors.last() = cursor;
    applyCursorToAllWindows();
}

/*!
    Takes away the override cursor that was set last. The one before it
    shows again, or, after the last one, the cursors of the windows.
    Nothing happens if there is no override cursor.

    \sa setOverrideCursor()
*/
void QGuiApplication::restoreOverrideCursor() {
    if (!g_state || g_state->overrideCursors.isEmpty())
        return;
    g_state->overrideCursors.removeLast();
    applyCursorToAllWindows();
}

/*!
    Returns the override cursor that shows, or \c nullptr if there is
    none. The pointer is valid until the override cursors change.

    \sa setOverrideCursor()
*/
QCursor *QGuiApplication::overrideCursor() {
    return g_state && !g_state->overrideCursors.isEmpty() ? &g_state->overrideCursors.last() : nullptr;
}

namespace QtPrivate {

QPlatformIntegration *GuiAccess::integration() { return g_state ? g_state->integration.get() : nullptr; }

void GuiAccess::registerWindow(QWindow *window) { g_state->windows.append(window); }

void GuiAccess::unregisterWindow(QWindow *window) {
    if (!g_state)
        return;
    g_state->windows.removeAll(window);
    if (g_state->focus == window) {
        g_state->focus = nullptr;
        focusObjectChanged();
    }
}

void GuiAccess::maybeQuitOnLastWindowClosed(QWindow *closed) {
    if (!g_state || !g_app)
        return;
    // Only the windows that keep the application running count: a tool window that is left open does not
    // keep it alive, and closing one does not end it.
    // Child windows neither keep it running nor end it: their top-level window does.
    if (closed && (!closed->isTopLevel() || !quitOnClose(closed)))
        return;
    for (QWindow *w : g_state->windows) {
        if (w->isVisible() && w->isTopLevel() && quitOnClose(w))
            return;
    }
    emit g_app->lastWindowClosed();
    if (g_state->quitOnLastWindowClosed)
        QCoreApplication::quit();
}

bool GuiAccess::inputWindowActivated(QWindow *window) {
    if (!g_state || g_state->focus == window)
        return false;
    QWindow *old = g_state->focus;
    if (old) {
        QFocusEvent out(QEvent::FocusOut);
        QCoreApplication::sendEvent(old, &out);
        setActive(old, false);
    }
    g_state->focus = window;
    if (window) {
        setActive(window, true);
        QFocusEvent in(QEvent::FocusIn);
        QCoreApplication::sendEvent(window, &in);
    }
    emit g_app->focusWindowChanged(window);
    focusObjectChanged();
    return true;
}

void GuiAccess::addScreen(QPlatformScreen *screen) {
    auto *s = new QScreen(screen);
    g_state->screens.append(s);
    if (g_app)
        emit g_app->screenAdded(s);
}

void GuiAccess::removeScreen(QPlatformScreen *screen) {
    QScreen *s = screen->screen();
    if (!s || !g_state)
        return;
    if (g_app)
        emit g_app->screenRemoved(s);
    g_state->screens.removeAll(s);
    delete s;
}

void GuiAccess::screenGeometryChanged(QPlatformScreen *screen) {
    if (QScreen *s = screen->screen())
        emit s->geometryChanged(screen->geometry());
}

void GuiAccess::setPlatformColorScheme(Qt::ColorScheme scheme) {
    if (g_state && g_state->styleHints)
        g_state->styleHints->setPlatformColorScheme(scheme);
}

bool GuiAccess::applyDesktopSettings() {
    if (!g_state || !g_state->integration)
        return false;
    const QFont before = applicationFont();
    QFont interfaceFont;
    if (fontFromDescription(g_state->integration->interfaceFont(), &interfaceFont))
        setPlatformFont(interfaceFont);
    else
        resetPlatformFont();
    setPlatformIconTheme(g_state->integration->iconThemeName());
    return applicationFont() != before;
}

void GuiAccess::desktopSettingsChanged() {
    const bool fontChanged = applyDesktopSettings();
    if (g_desktopSettingsHandler)
        g_desktopSettingsHandler(fontChanged);
    if (QCoreApplication *app = QCoreApplication::instance()) {
        QEvent change(QEvent::ThemeChange);
        QCoreApplication::sendEvent(app, &change);
    }
    if (g_state) {
        for (QWindow *window : g_state->windows)
            window->requestUpdate();
    }
}

QColor platformAccentColor() {
    return g_state && g_state->integration ? g_state->integration->accentColor() : QColor();
}

bool platformHighContrast() { return g_state && g_state->integration && g_state->integration->highContrast(); }

QHighContrastColors platformHighContrastColors() {
    return g_state && g_state->integration ? g_state->integration->highContrastColors() : QHighContrastColors();
}

bool platformReducedMotion() { return g_state && g_state->integration && g_state->integration->reducedMotion(); }

bool platformTransparencyEnabled() {
    return !g_state || !g_state->integration || g_state->integration->transparencyEnabled();
}

qreal platformTextScaleFactor() {
    return g_state && g_state->integration ? g_state->integration->textScaleFactor() : 1.0;
}

bool platformAnimationsEnabled() {
    return !g_state || !g_state->integration || g_state->integration->animationsEnabled();
}

void setDesktopSettingsHandler(DesktopSettingsHandler handler) { g_desktopSettingsHandler = handler; }

void setApplicationPaletteHandlers(PaletteGetter getter, PaletteSetter setter) {
    g_paletteGetter = getter;
    g_paletteSetter = setter;
}

QString withoutMnemonics(const QString &text) {
    QString plain;
    plain.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == QChar('&') && i + 1 < text.size())
            ++i;
        plain += text.at(i);
    }
    return plain;
}

void GuiAccess::setFocusWindow(QWindow *window) {
    g_state->focus = window;
    focusObjectChanged();
}

QPlatformInputContext *GuiAccess::inputContext() {
    QPlatformIntegration *platform = integration();
    return platform ? platform->inputContext() : nullptr;
}

QPlatformInputContext *GuiAccess::defaultInputContext() {
    if (!g_state)
        return nullptr;
    if (!g_state->inputContextMade) {
        g_state->inputContextMade = true; // once, even if there is none, and not again while it is being made
        QString key = qEnvironmentVariable("QT_IM_MODULE");
#ifdef __ZEPHYR__
        // A Zephyr device has no environment to set: with Nt Virtual Keyboard linked in, it is the input method.
        if (!qEnvironmentVariableIsSet("QT_IM_MODULE"))
            key = QStringLiteral("qtvirtualkeyboard");
#endif
        g_state->inputContext.reset(createPlatformInputContext(key));
    }
    return g_state->inputContext.get();
}

void GuiAccess::focusObjectChanged() {
    if (!g_state || !g_app)
        return;
    QObject *now = QGuiApplication::focusObject();
    if (now == g_state->focusObject)
        return;
    g_state->focusObject = now;
    if (QPlatformInputContext *context = inputContext())
        context->setFocusObject(now);
    emit g_app->focusObjectChanged(now);
}

void GuiAccess::setInput(Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers) {
    g_state->buttons = buttons;
    g_state->modifiers = modifiers;
}

void GuiAccess::setCursorPosition(const QPoint &pos) {
    if (g_state)
        g_state->cursorPosition = pos;
}

QPoint GuiAccess::cursorPosition() { return g_state ? g_state->cursorPosition : QPoint(); }

void GuiAccess::applyCursor(QWindow *window) {
    QPlatformWindow *platform = platformWindow(window);
    if (!platform || !g_state)
        return;
    platform->setCursor(g_state->overrideCursors.isEmpty() ? window->cursor().shape()
                                                           : g_state->overrideCursors.last().shape());
}

void GuiAccess::shutdown() {
    if (!g_state)
        return;
    // The input method goes first: it can have windows of its own, such as the panel of a virtual keyboard.
    g_state->inputContext.reset();
    const QList<QScreen *> screens = g_state->screens;
    for (QScreen *s : screens)
        removeScreen(s->m_platform);
    g_state->integration.reset();
    resetPlatformFont();
    setPlatformIconTheme(QString());
    delete g_state->styleHints;
    delete g_state;
    g_state = nullptr;
}

} // namespace QtPrivate

namespace {
Qt::HighDpiScaleFactorRoundingPolicy g_roundingPolicy = Qt::HighDpiScaleFactorRoundingPolicy::PassThrough;
} // namespace

/*!
    \since 6.0

    Sets how a scale factor between whole numbers is rounded to \a policy; call it before the application is
    constructed. Nt keeps the value and passes scale factors through.
*/
void QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy policy) {
    g_roundingPolicy = policy;
}

/*!
    \since 6.0

    Returns how a scale factor between whole numbers is rounded; PassThrough by default, as in Qt 6.
*/
Qt::HighDpiScaleFactorRoundingPolicy QGuiApplication::highDpiScaleFactorRoundingPolicy() { return g_roundingPolicy; }

#include "moc_qguiapplication.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
