// MIT License - see LICENSE
#pragma once

#include <QtCore/qcoreapplication.h>
#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtGui/qfont.h>
#include <QtGui/qpalette.h>

class QClipboard;
class QInputMethod;
class QIcon;
class QScreen;
class QStyleHints;
class QWindow;

class QCursor;
class QGuiApplication : public QCoreApplication {
    Q_OBJECT
    Q_PROPERTY(bool quitOnLastWindowClosed READ quitOnLastWindowClosed WRITE setQuitOnLastWindowClosed)
public:
    QGuiApplication(int &argc, char **argv);
    ~QGuiApplication() override;

    static QGuiApplication *instance();
    static QString platformName();
    static QScreen *primaryScreen();
    static QList<QScreen *> screens();
    static QScreen *screenAt(const QPoint &point);
    static void setDesktopFileName(const QString &name);
    static void setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy policy);
    static Qt::HighDpiScaleFactorRoundingPolicy highDpiScaleFactorRoundingPolicy();
    static QClipboard *clipboard();
    static QInputMethod *inputMethod();
    static QIcon windowIcon();
    static void setWindowIcon(const QIcon &icon);
    static QString desktopFileName();
    static void setApplicationDisplayName(const QString &name);
    static QString applicationDisplayName();
    static QList<QWindow *> allWindows();
    static QList<QWindow *> topLevelWindows();
    static QWindow *focusWindow();
    static QObject *focusObject();
    static Qt::KeyboardModifiers keyboardModifiers();
    static Qt::MouseButtons mouseButtons();
    static QStyleHints *styleHints();
    static QFont font();
    static void setFont(const QFont &font);
    static QPalette palette();
    static void setPalette(const QPalette &palette);
    static void setQuitOnLastWindowClosed(bool quit);
    static bool quitOnLastWindowClosed();
    static Qt::ApplicationState applicationState();

    static void setOverrideCursor(const QCursor &cursor);
    static void changeOverrideCursor(const QCursor &cursor);
    static void restoreOverrideCursor();
    static QCursor *overrideCursor();
    static void setLayoutDirection(Qt::LayoutDirection direction);
    static Qt::LayoutDirection layoutDirection();
    static bool isLeftToRight() { return layoutDirection() == Qt::LeftToRight; }
    static bool isRightToLeft() { return layoutDirection() == Qt::RightToLeft; }

signals:
    /*!
        This signal is emitted from the application when the last visible
        window is closed, before the application quits if
        quitOnLastWindowClosed() is \c true.
    */
    void lastWindowClosed() { emitSignal(&QGuiApplication::lastWindowClosed); }
    /*!
        This signal is emitted when \a screen is added.
    */
    void screenAdded(QScreen *screen) { emitSignal(&QGuiApplication::screenAdded, screen); }
    /*!
        This signal is emitted when \a screen is removed.
    */
    void screenRemoved(QScreen *screen) { emitSignal(&QGuiApplication::screenRemoved, screen); }
    /*!
        This signal is emitted when the window that has the keyboard focus
        changes to \a focusWindow.
    */
    void focusWindowChanged(QWindow *focusWindow) { emitSignal(&QGuiApplication::focusWindowChanged, focusWindow); }
    /*!
        \since 5.0
        This signal is emitted when the object that takes the keyboard input changes to \a focusObject, which can
        be \c nullptr.

        \sa focusObject()
    */
    void focusObjectChanged(QObject *focusObject) { emitSignal(&QGuiApplication::focusObjectChanged, focusObject); }
    /*!
        \since 6.0
        This signal is emitted when the layout direction of the application changes to \a direction.
    */
    void layoutDirectionChanged(Qt::LayoutDirection direction) {
        emitSignal(&QGuiApplication::layoutDirectionChanged, direction);
    }
    /*!
        \since 5.2
        This signal is emitted when the state of the application changes to \a state.

        \sa applicationState()
    */
    void applicationStateChanged(Qt::ApplicationState state) {
        emitSignal(&QGuiApplication::applicationStateChanged, state);
    }
};

#define qGuiApp QGuiApplication::instance()
