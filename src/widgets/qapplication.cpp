// MIT License - see LICENSE
#include <QtWidgets/qstylefactory.h>

#include "gui/qpa/qplatformintegration_p.h"
#include "qcoreapplication_p.h"
#include "gui/qshortcut_p.h"
#include <QtWidgets/qapplication.h>

#include "gui/qaccessible_p.h"
#include "qaccessiblewidgets_p.h"
#include "qwidget_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtGui/qevent.h>
#include <QtGui/qstylehints.h>
#include <QtWidgets/qmessagebox.h>
#include <QtWidgets/qstyle.h>
#include <QtWidgets/qwidget.h>

#include <algorithm>
#include <memory>
#include <vector>

namespace {

QApplication *g_app = nullptr;
std::unique_ptr<QStyle> g_style;
// The style that the user asked for, with -style or QT_STYLE_OVERRIDE; empty if neither names one that there is.
QString g_userStyle;

// What the user asks for: the -style option, or else the environment variable; empty without either.
QString styleAskedFor(const QString &option) {
    if (!option.isEmpty())
        return option;
    return QString::fromLocal8Bit(qgetenv("QT_STYLE_OVERRIDE"));
}
QPalette *g_palette = nullptr;
std::vector<QWidget *> g_topLevels;
std::vector<QWidget *> g_modals; // the modal windows that are shown, in the order they were shown

// Tells the widgets that use the application palette that it changed.
void sendPaletteChange() {
    for (QWidget *w : QApplication::allWidgets()) {
        if (!QtPrivate::WidgetAccess::data(w).paletteSet) {
            QEvent change(QEvent::PaletteChange);
            QCoreApplication::sendEvent(w, &change);
        }
    }
}

// The desktop's settings changed while the application runs. The widgets take a new interface font, unless they or an
// ancestor have their own, and the palette of the style again (the accent color is part of it).
void desktopSettingsChanged(bool fontChanged) {
    if (fontChanged) {
        for (QWidget *w : QApplication::allWidgets()) {
            const QWidget *owner = w;
            while (owner && !QtPrivate::WidgetAccess::data(owner).fontSet)
                owner = owner->parentWidget();
            if (!owner) {
                QEvent change(QEvent::FontChange);
                QCoreApplication::sendEvent(w, &change);
            }
        }
    }
    if (!g_palette)
        sendPaletteChange();
    for (QWidget *w : QApplication::allWidgets())
        w->update();
}

// The widgets that the old style polished are unpolished by it, and polished by `style`, which becomes the style
// of the application (it may be the same one, which changed its looks); then they are told.
void restyle(QStyle *style) {
    const QList<QWidget *> widgets = QApplication::allWidgets();
    const auto usesApplicationStyle = [](QWidget *w) { return w->style() == g_style.get(); };
    auto *app = qobject_cast<QApplication *>(QCoreApplication::instance());
    if (g_style) {
        for (QWidget *w : widgets) {
            if (QtPrivate::WidgetAccess::data(w).polished && usesApplicationStyle(w))
                g_style->unpolish(w);
        }
        g_style->unpolish(app);
    }
    if (style != g_style.get())
        g_style.reset(style);
    g_style->polish(app);
    for (QWidget *w : widgets) {
        if (QtPrivate::WidgetAccess::data(w).polished && usesApplicationStyle(w))
            g_style->polish(w);
    }
    for (QWidget *w : QApplication::allWidgets()) {
        QEvent change(QEvent::StyleChange);
        QCoreApplication::sendEvent(w, &change);
    }
    if (!g_palette)
        sendPaletteChange();
}

} // namespace

namespace QtPrivate {

bool desktopIsGnome(const QString &desktop) {
    // XDG_CURRENT_DESKTOP is a list ("ubuntu:GNOME"), of which GNOME's own session names the desktop.
    const QStringList names = desktop.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString &name : names) {
        if (name.compare(QLatin1String("GNOME"), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

bool runsOnGnomeDesktop() {
    static const bool gnome = QGuiApplication::platformName() == QLatin1String("xcb") &&
                              desktopIsGnome(QString::fromLocal8Bit(qgetenv("XDG_CURRENT_DESKTOP")));
    return gnome;
}

QStyle *createDefaultStyle() {
    if (!g_userStyle.isEmpty()) {
        if (QStyle *style = QStyleFactory::create(g_userStyle))
            return style;
    }
    // On GNOME, in a program that shows windows of the desktop (not the offscreen platform, which has no desktop),
    // the default is NtAdwaita: Fusion on every other desktop.
    if (QGuiApplication::platformName() == QLatin1String("xcb") &&
        desktopIsGnome(QString::fromLocal8Bit(qgetenv("XDG_CURRENT_DESKTOP")))) {
        if (QStyle *style = QStyleFactory::create(QStringLiteral("NtAdwaita")))
            return style;
    }
    // On Windows, in a program that has windows of the desktop: the style for Windows 11.
    if (QGuiApplication::platformName() == QLatin1String("windows")) {
        if (QStyle *style = QStyleFactory::create(QStringLiteral("windows11")))
            return style;
    }
    // On Apple's platforms (Nt has cocoa on macOS, no ios platform yet): the Liquid Glass styles.
    if (QGuiApplication::platformName() == QLatin1String("cocoa")) {
        if (QStyle *style = QStyleFactory::create(QStringLiteral("macOS")))
            return style;
    }
    if (QGuiApplication::platformName() == QLatin1String("ios")) {
        if (QStyle *style = QStyleFactory::create(QStringLiteral("iOS")))
            return style;
    }
    return QStyleFactory::create(QStringLiteral("Fusion"));
}

void WidgetAccess::restyleApplication() {
    if (g_style)
        restyle(g_style.get());
}

void WidgetAccess::registerTopLevel(QWidget *w) { g_topLevels.push_back(w); }

void WidgetAccess::unregisterTopLevel(QWidget *w) {
    g_topLevels.erase(std::remove(g_topLevels.begin(), g_topLevels.end(), w), g_topLevels.end());
    modalHidden(w);
}

void WidgetAccess::modalShown(QWidget *top) {
    modalHidden(top);
    g_modals.push_back(top);
}

void WidgetAccess::modalHidden(QWidget *top) {
    g_modals.erase(std::remove(g_modals.begin(), g_modals.end(), top), g_modals.end());
}

bool WidgetAccess::blockedByModal(const QWidget *top) {
    // A window is not blocked by a modal window that it belongs to (a dialog of the dialog), nor by one shown before
    // a modal window that it belongs to.
    const auto belongsTo = [](const QWidget *w, const QWidget *owner) {
        for (; w; w = w->parentWidget() ? w->parentWidget()->window() : nullptr)
            if (w == owner)
                return true;
        return false;
    };
    for (auto it = g_modals.rbegin(); it != g_modals.rend(); ++it) {
        const QWidget *modal = *it;
        if (belongsTo(top, modal))
            return false;
        if (modal->windowModality() == Qt::ApplicationModal)
            return true;
        // A window-modal window blocks the windows that it belongs to.
        if (belongsTo(modal, top))
            return true;
    }
    return false;
}

} // namespace QtPrivate

/*!
    \module NtWidgets
    \title Nt Widgets C++ Classes
    \brief Widgets, layouts and styles for desktop user interfaces.
    \cmaketarget Nt::Widgets

    Nt Widgets builds user interfaces from widgets: QWidget and its subclasses such as QLabel, QPushButton and
    QCheckBox, arranged by layouts (QVBoxLayout, QHBoxLayout) and drawn by a QStyle. Create a QApplication,
    then a window, add widgets to it, and show it. See \l{Using Nt Widgets}.

    Link with \c Nt::Widgets and include \c{<QApplication>} and the widget headers you use.
*/

/*!
    \class QApplication
    \brief The QApplication class manages the GUI application's control flow and main settings.

    QApplication is a QGuiApplication that also knows about widgets: it owns the style and the default
    palette, and lists the top-level widgets. Create it before any widget:

    \code
    int main(int argc, char *argv[])
    {
        QApplication app(argc, argv);
        QPushButton button("Quit");
        QObject::connect(&button, &QPushButton::clicked, &app, &QApplication::quit);
        button.show();
        return app.exec();
    }
    \endcode

    The application quits when the last window is closed, as QGuiApplication does.

    The default style is Fusion, NtAdwaita on GNOME (the platform is \c xcb and \c XDG_CURRENT_DESKTOP lists
    \c GNOME), the Fluent style, \c windows11, on Windows, and the \l{Liquid Glass styles}, \c macOS and \c iOS,
    on the platforms \c cocoa and \c ios (which Nt has no plugins for yet). The user chooses another with the \c{-style} command line option (\c{-style Fusion} or
    \c{-style=Fusion}) or the \c QT_STYLE_OVERRIDE environment variable; the option wins. Either replaces the default
    style, and one that the program set before it made the application. A call of setStyle() after that wins over
    both. QStyleFactory::keys() has the names; for any other name there is a warning, and the default stays.

    \c{-stylesheet file} (or \c{-stylesheet=file}) sets the application's style sheet from a file. QApplication
    takes the options it reads (\c{-style}, \c{-stylesheet} and \c{-widgetcount}) out of \c argc and \c argv, and so
    out of arguments(), as in Qt.

    \differences
    \c{-widgetcount} is taken out of the command line but prints nothing, and the arguments after \c{--} are left
    alone, where Qt takes its options from them too.
    Style sheets are a subset of Qt's (see QWidget::setStyleSheet()), the effects of
    setEffectEnabled() and the navigation mode are only kept, and beep() makes no sound. There are no
    \c setActiveWindow() and \c setFont() for classes.
    \enddifferences

    \sa QGuiApplication, QWidget
*/

namespace {

// When a QShortcut of a widget is active: the widget is shown, enabled and not blocked by a modal window, and the
// context relates it to the window the key was pressed in.
bool widgetShortcutMatcher(QObject *parent, Qt::ShortcutContext context, QWindow *window) {
    QWidget *widget = nullptr;
    for (QObject *o = parent; o && !widget; o = o->parent())
        widget = qobject_cast<QWidget *>(o);
    if (!widget) {
        if (context == Qt::ApplicationShortcut)
            return true;
        for (QObject *o = parent; o; o = o->parent()) {
            if (auto *w = qobject_cast<QWindow *>(o))
                return w == window;
        }
        return false;
    }
    if (!widget->isVisible() || !widget->isEnabled())
        return false;
    QWidget *top = widget->window();
    if (QtPrivate::WidgetAccess::blockedByModal(top))
        return false;
    switch (context) {
    case Qt::ApplicationShortcut:
        return true;
    case Qt::WindowShortcut:
        return top->windowHandle() == window;
    case Qt::WidgetShortcut:
        return top->windowHandle() == window && QApplication::focusWidget() == widget;
    case Qt::WidgetWithChildrenShortcut:
        if (top->windowHandle() != window)
            return false;
        for (QWidget *f = QApplication::focusWidget(); f; f = f->parentWidget()) {
            if (f == widget)
                return true;
        }
        return false;
    }
    return false;
}

} // namespace

/*!
    Constructs a widget application from \a argc and \a argv, as QGuiApplication does.
*/
QApplication::QApplication(int &argc, char **argv) : QGuiApplication(argc, argv) {
    g_app = this;
    QtPrivate::registerWidgetAccessibility();
    QtPrivate::setShortcutContextMatcher(widgetShortcutMatcher);
    QtPrivate::setDesktopSettingsHandler(desktopSettingsChanged);
    QtPrivate::setApplicationPaletteHandlers(
        [] { return QApplication::palette(); }, [](const QPalette &palette) { QApplication::setPalette(palette); });
    // The options of QApplication leave the command line, as in Qt; -widgetcount does nothing.
    const QHash<QString, QString> taken = QtPrivate::takeApplicationOptions(
        argc, argv,
        {{"style", true, true, false}, {"stylesheet", true, true, false}, {"widgetcount", false, false, false}});
    // The user's choice of style replaces one that the program set before it made the application.
    const QString asked = styleAskedFor(taken.value(QStringLiteral("style")));
    if (!asked.isEmpty()) {
        if (std::unique_ptr<QStyle> there{QStyleFactory::create(asked)}) {
            g_userStyle = asked;
            if (g_style)
                restyle(QtPrivate::createDefaultStyle());
        } else {
            qWarning("QApplication: there is no style \"%s\"; the styles are %s", qPrintable(asked),
                     qPrintable(QStyleFactory::keys().join(QStringLiteral(", "))));
        }
    }
    // -stylesheet names a file that holds the application's style sheet.
    if (const QString sheet = taken.value(QStringLiteral("stylesheet")); !sheet.isEmpty()) {
        QFile file(sheet);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
            setStyleSheet(QString::fromUtf8(file.readAll()));
        else
            qWarning("QApplication: cannot read the style sheet %s", qPrintable(sheet));
    }
    // The default palette follows the color scheme, unless the application set its own.
    QObject::connect(styleHints(), &QStyleHints::colorSchemeChanged, this, [] {
        if (!g_palette)
            sendPaletteChange();
    });
}

/*!
    Destroys the application object and the style.
*/
QApplication::~QApplication() {
    QtPrivate::setShortcutContextMatcher(nullptr);
    QtPrivate::setDesktopSettingsHandler(nullptr);
    QtPrivate::setApplicationPaletteHandlers(nullptr, nullptr);
    g_app = nullptr;
    g_style.reset();
    g_userStyle.clear();
    delete g_palette;
    g_palette = nullptr;
}

/*!
    Returns the application object, or \c nullptr if there is none or it is not a QApplication.
*/
QApplication *QApplication::instance() { return g_app; }

/*!
    Returns the style of the application, which draws every widget that has no style of its own. It is
    the default style until setStyle() changes it.

    \sa setStyle(), QWidget::style()
*/
QStyle *QApplication::style() {
    if (!g_style) {
        g_style.reset(QtPrivate::createDefaultStyle());
        g_style->polish(qobject_cast<QApplication *>(QCoreApplication::instance()));
    }
    return g_style.get();
}

/*!
    Makes \a style the style of the application, which takes ownership of it. A \c nullptr restores the default
    style. Widgets are drawn again.

    \sa style()
*/
void QApplication::setStyle(QStyle *style) {
    if (style && style == g_style.get())
        return;
    restyle(style ? style : QtPrivate::createDefaultStyle());
}

/*!
    \overload

    Makes the style called \a style the style of the application, and
    returns it; QStyleFactory::keys() lists the names. Returns \c nullptr,
    and leaves the style as it is, if there is no style of that name.

    \sa QStyleFactory::create()
*/
QStyle *QApplication::setStyle(const QString &style) {
    QStyle *created = QStyleFactory::create(style);
    if (created)
        setStyle(created);
    return created;
}

/*!
    Returns the default palette, which widgets use unless they or an ancestor have their own. Unless
    setPalette() set one, it is the standardPalette() of the style, which follows the color scheme of the
    desktop: widgets turn dark when the desktop does.

    \sa setPalette(), QStyle::standardPalette(), QStyleHints::colorScheme()
*/
QPalette QApplication::palette() {
    if (g_palette)
        return *g_palette;
    QPalette standard = style()->standardPalette();
    style()->polish(standard);
    return standard;
}

/*!
    Sets the default palette to \a palette. Widgets that have no palette of their own are painted again.
    Passing a default-constructed QPalette restores the standard palette of the style, which follows the
    color scheme of the desktop again.

    \sa palette(), QStyle::standardPalette()
*/
void QApplication::setPalette(const QPalette &palette) {
    delete g_palette;
    g_palette = palette == QPalette() ? nullptr : new QPalette(palette);
    sendPaletteChange();
}

/*!
    Returns the widgets that have no parent, windows, whether they are visible or not.

    \sa allWidgets()
*/
QList<QWidget *> QApplication::topLevelWidgets() {
    QList<QWidget *> list;
    for (QWidget *w : g_topLevels)
        list.append(w);
    return list;
}

/*!
    \reimp

    A QEvent::LanguageChange event, which QCoreApplication::installTranslator() and removeTranslator() send, is
    posted on to every window, once however many arrive before it is delivered; each window passes it to its
    children (see QWidget::changeEvent()).
*/
bool QApplication::event(QEvent *e) {
    if (e->type() == QEvent::LanguageChange) {
        for (QWidget *w : g_topLevels) {
            QCoreApplication::removePostedEvents(w, QEvent::LanguageChange);
            QCoreApplication::postEvent(w, new QEvent(QEvent::LanguageChange));
        }
    }
    return QGuiApplication::event(e);
}

/*!
    Returns all widgets of the application, windows and their descendants.

    \sa topLevelWidgets()
*/
QList<QWidget *> QApplication::allWidgets() {
    std::vector<QWidget *> all(g_topLevels.begin(), g_topLevels.end());
    for (std::size_t i = 0; i < all.size(); ++i)
        for (QWidget *c : QtPrivate::WidgetAccess::childWidgets(all[i]))
            all.push_back(c);
    QList<QWidget *> list;
    for (QWidget *w : all)
        list.append(w);
    return list;
}

/*!
    Returns the top-level widget whose window is the active window, or \c nullptr.

    \sa focusWidget()
*/
QWidget *QApplication::activeWindow() {
    for (QWidget *w : g_topLevels)
        if (w->isActiveWindow())
            return w;
    return nullptr;
}

/*!
    Returns the modal window that was shown last and is still shown, or \c nullptr if no modal window is shown.

    \sa QWidget::setWindowModality()
*/
QWidget *QApplication::activeModalWidget() { return g_modals.empty() ? nullptr : g_modals.back(); }

/*!
    Returns the widget that has the keyboard focus: the focus widget of the active window, or \c nullptr.

    \sa activeWindow()
*/
QWidget *QApplication::focusWidget() {
    QWidget *active = activeWindow();
    return active ? active->focusWidget() : nullptr;
}

/*!
    Returns the visible widget at \a point, in screen coordinates, or \c nullptr if there is none.
*/
QWidget *QApplication::widgetAt(const QPoint &point) {
    for (auto it = g_topLevels.rbegin(); it != g_topLevels.rend(); ++it) {
        QWidget *top = *it;
        if (top->isVisible() && top->geometry().contains(point))
            return QtPrivate::WidgetAccess::widgetAt(top, point - top->geometry().topLeft());
    }
    return nullptr;
}

/*!
    \since 6.0

    Returns how many pixels the mouse must move with a button held before a drag starts.

    \sa QStyleHints::startDragDistance()
*/
int QApplication::startDragDistance() { return styleHints()->startDragDistance(); }

/*!
    \since 6.0

    Sets how many pixels the mouse must move before a drag starts to \a l.
*/
void QApplication::setStartDragDistance(int l) { styleHints()->setStartDragDistance(l); }

/*!
    \since 6.0

    Returns how many milliseconds a button must be held before a drag starts without moving.
*/
int QApplication::startDragTime() { return styleHints()->startDragTime(); }

/*!
    \since 6.0

    Sets how long a button must be held before a drag starts to \a ms milliseconds.
*/
void QApplication::setStartDragTime(int ms) { styleHints()->setStartDragTime(ms); }

/*!
    \since 6.0

    Asks for the user's attention to the window of \a widget, for \a msec milliseconds or until it is activated if
    \a msec is 0. Nt has no window system call for it yet, so nothing visible happens; the window is not raised.
*/
void QApplication::alert(QWidget *widget, int msec) {
    (void)widget;
    (void)msec;
}

/*!
    Closes all top-level windows. The application quits if the last one closed and
    QGuiApplication::quitOnLastWindowClosed() is \c true.

    \sa QWidget::close()
*/
void QApplication::closeAllWindows() {
    const std::vector<QWidget *> windows = g_topLevels;
    for (QWidget *w : windows)
        if (w->isVisible())
            w->close();
}

namespace {
std::vector<bool> &effects() {
    static auto *list = new std::vector<bool>(7, false);
    return *list;
}
Qt::NavigationMode g_navigationMode = Qt::NavigationModeNone;
} // namespace

/*!
    \since 6.0

    Returns how many milliseconds a blink of the text cursor takes; see QStyleHints::cursorFlashTime().
*/
int QApplication::cursorFlashTime() { return styleHints()->cursorFlashTime(); }

/*!
    \since 6.0

    Sets how long a blink of the text cursor takes to \a msecs milliseconds.
*/
void QApplication::setCursorFlashTime(int msecs) { styleHints()->setCursorFlashTime(msecs); }

/*!
    \since 6.0

    Returns how many milliseconds may pass between the clicks of a double click.
*/
int QApplication::doubleClickInterval() { return styleHints()->mouseDoubleClickInterval(); }

/*!
    \since 6.0

    Sets how long may pass between the clicks of a double click to \a ms milliseconds.
*/
void QApplication::setDoubleClickInterval(int ms) { styleHints()->setMouseDoubleClickInterval(ms); }

/*!
    \since 6.0

    Returns how many milliseconds may pass between the key presses of one keyboard search.
*/
int QApplication::keyboardInputInterval() { return styleHints()->keyboardInputInterval(); }

/*!
    \since 6.0

    Sets how long may pass between the key presses of one keyboard search to \a ms milliseconds.
*/
void QApplication::setKeyboardInputInterval(int ms) { styleHints()->setKeyboardInputInterval(ms); }

/*!
    \since 6.0

    Returns how many lines a notch of the mouse wheel scrolls.
*/
int QApplication::wheelScrollLines() { return styleHints()->wheelScrollLines(); }

/*!
    \since 6.0

    Sets how many lines a notch of the mouse wheel scrolls to \a lines.
*/
void QApplication::setWheelScrollLines(int lines) { styleHints()->setWheelScrollLines(lines); }

/*!
    \since 6.0

    Returns \c true if \a effect is enabled. All effects are off by default.
*/
bool QApplication::isEffectEnabled(Qt::UIEffect effect) {
    const auto index = static_cast<std::size_t>(effect);
    return index < effects().size() && (effects()[0] || effects()[index]);
}

/*!
    \since 6.0

    Enables \a effect if \a enable is \c true, and disables it otherwise. Nt keeps the value; menus and tool tips
    are not animated.
*/
void QApplication::setEffectEnabled(Qt::UIEffect effect, bool enable) {
    const auto index = static_cast<std::size_t>(effect);
    if (index < effects().size())
        effects()[index] = enable;
}

/*!
    \since 6.0

    Returns how the keys move the focus, Qt::NavigationModeNone by default.
*/
Qt::NavigationMode QApplication::navigationMode() { return g_navigationMode; }

/*!
    \since 6.0

    Sets how the keys move the focus to \a mode. Nt keeps the value; Tab moves the focus whatever it is.
*/
void QApplication::setNavigationMode(Qt::NavigationMode mode) { g_navigationMode = mode; }

/*!
    \since 6.0

    Returns the popup, such as an open menu, of the active window, or else of another window, or \c nullptr if
    no popup is open.
*/
QWidget *QApplication::activePopupWidget() {
    const auto popupOf = [](QWidget *top) -> QWidget * {
        const auto &window = QtPrivate::WidgetAccess::data(top).window;
        QWidget *popup = window ? window->popup() : nullptr;
        return popup && popup->isVisible() ? popup : nullptr;
    };
    if (QWidget *active = activeWindow())
        if (QWidget *popup = popupOf(active))
            return popup;
    for (QWidget *top : topLevelWidgets())
        if (QWidget *popup = popupOf(top))
            return popup;
    return nullptr;
}

/*!
    \since 6.0

    Returns the visible window at \a point on the screen, or \c nullptr. Of windows that overlap there, the one
    shown last is returned.
*/
QWidget *QApplication::topLevelAt(const QPoint &point) {
    const QList<QWidget *> tops = topLevelWidgets();
    for (auto it = tops.rbegin(); it != tops.rend(); ++it)
        if ((*it)->isVisible() && (*it)->geometry().contains(point))
            return *it;
    return nullptr;
}

/*!
    \since 6.0

    Sounds the bell of the system. Nt has no sound, so this does nothing.
*/
void QApplication::beep() {}

/*!
    \since 6.0

    Shows a message box about Nt; see QMessageBox::aboutQt().
*/
void QApplication::aboutQt() { QMessageBox::aboutQt(activeWindow()); }

/*!
    \since 6.0

    Sets the style sheet of the application to \a sheet, which applies to every widget as described for
    QWidget::setStyleSheet(); a widget's own sheet wins over it. A QEvent::StyleChange goes to the windows.
*/
void QApplication::setStyleSheet(const QString &sheet) {
    if (m_styleSheet == sheet)
        return;
    m_styleSheet = sheet;
    QtPrivate::noteStyleSheet(sheet);
    for (QWidget *top : topLevelWidgets()) {
        if (QtPrivate::styleSheetsInUse())
            QtPrivate::WidgetAccess::polishStyleSheetTree(top);
        QEvent change(QEvent::StyleChange);
        QCoreApplication::sendEvent(top, &change);
    }
}

/*!
    \fn QString QApplication::styleSheet() const
    \since 6.0

    Returns the style sheet of the application.
*/

/*!
    \fn bool QApplication::autoSipEnabled() const
    \since 6.0

    Returns whether a software input panel opens for an editor that gets the focus. Nt keeps the value.
*/

/*!
    \fn void QApplication::setAutoSipEnabled(const bool enabled)
    \since 6.0

    Sets whether a software input panel opens for an editor that gets the focus to \a enabled.
*/

/*!
    \fn QWidget *QApplication::topLevelAt(int x, int y)
    \since 6.0
    \overload

    Returns the visible window at (\a x, \a y) on the screen.
*/

#include "moc_qapplication.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
