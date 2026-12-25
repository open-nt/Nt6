// MIT License - see LICENSE
#pragma once

#include <QtCore/qrect.h>
#include <functional>
#include <QtGui/qwindow.h>

class QOpenGLContext;
struct QOpenGLExtraFunctionsPrivate;
struct QOpenGLFunctionsPrivate;
class QPaintDeviceWindow;
class QPlatformWindow;
class QPlatformInputContext;
class QPlatformIntegration;
class QPlatformScreen;

namespace QtPrivate {

// Reaches the private parts of QWindow, QScreen and QGuiApplication for the platform layer.
struct GuiAccess {
    static QPlatformWindow *platformWindow(const QWindow *window);
    // Makes the window full screen, or normal, when it is next shown (or now if it shows).
    static void setFullScreen(QWindow *window, bool fullScreen);
    // Sets the state of the window, applied when it is next shown (or now if it shows).
    static void setWindowStates(QWindow *window, Qt::WindowStates states);
    // Records the states that the window system gave the window, without asking the platform to apply them.
    static void windowStatesChanged(QWindow *window, Qt::WindowStates states);
    // Applies a geometry the platform reports and sends the move and resize events for it.
    static void applyGeometry(QWindow *window, const QRect &rect);
    // Whether the application has left the position of the window alone, so that a platform with no window
    // manager of its own to place windows (windows) may choose one. Moving the window ends it.
    static bool positionAutomatic(const QWindow *window);
    static void setPositionAutomatic(QWindow *window, bool automatic);
    // Whether the position of a window without a native one yet is that of its frame, which QWidget::move() gives. A
    // platform that knows the frame (windows) moves the window by it as it makes the native window, and clears this.
    static bool framePosition(const QWindow *window);
    static void setFramePosition(QWindow *window, bool frame);
    static void setExposed(QWindow *window, bool exposed);
    static void setActive(QWindow *window, bool active);

    static QPlatformIntegration *integration();
    static void registerWindow(QWindow *window);
    static void unregisterWindow(QWindow *window);
    // Called when `closed` was hidden: quits if it was the last window that keeps the application running.
    static void maybeQuitOnLastWindowClosed(QWindow *closed);
    // Whether the window keeps the application running while it shows; true unless it is set otherwise.
    static void setQuitOnClose(QWindow *window, bool quit);
    static bool quitOnClose(const QWindow *window);
    static bool inputWindowActivated(QWindow *window);
    static void addScreen(QPlatformScreen *screen);
    static void removeScreen(QPlatformScreen *screen);
    static void screenGeometryChanged(QPlatformScreen *screen);
    static void setPlatformColorScheme(Qt::ColorScheme scheme);
    // Takes the desktop's interface font and icon theme from the platform; tells whether the application font changed.
    static bool applyDesktopSettings();
    static void desktopSettingsChanged();
    // The platform reports a new state of the application: QGuiApplication::applicationState() returns it, and
    // applicationStateChanged() and an ApplicationStateChange event are sent if it changed.
    static void setApplicationState(Qt::ApplicationState state);
    static void setFocusWindow(QWindow *window);
    // The input method of the platform (QPlatformIntegration::inputContext()), or null.
    static QPlatformInputContext *inputContext();
    // The input method that QT_IM_MODULE names, made the first time that it is asked for; null if there is none.
    static QPlatformInputContext *defaultInputContext();
    // Called when the focus window, or the object with the focus in it, may have changed: emits
    // QGuiApplication::focusObjectChanged() and tells the input method if QGuiApplication::focusObject() did.
    static void focusObjectChanged();
    static void setInput(Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers);
    // The last position of the mouse that the platform reported, or that was set.
    static void setCursorPosition(const QPoint &pos);
    static QPoint cursorPosition();
    // Gives the platform window of `window` the cursor that it has to show now: the override cursor of the
    // application, or its own.
    static void applyCursor(QWindow *window);
    // The format of the buffers of an OpenGL surface, which QWindow::format() returns from then on.
    static void setActualFormat(QWindow *window, const QSurfaceFormat &format);
    // Lets `present` paint and show the whole of a paint device window instead of its
    // backing store; see QPaintDeviceWindow::m_present. An empty function removes it.
    static void setPresentHook(QPaintDeviceWindow *window, std::function<bool()> present);
    // The functions of `context`, resolved the first time they are asked for.
    static QOpenGLFunctionsPrivate *openGLFunctions(QOpenGLContext *context);
    // The OpenGL ES 3.0 functions of `context`, resolved the first time they are asked for.
    static QOpenGLExtraFunctionsPrivate *openGLExtraFunctions(QOpenGLContext *context);
    // Called before the platform window of `surface` goes away: drops what OpenGL made for it.
    static void surfaceAboutToBeDestroyed(QSurface *surface);
    // Makes a QVulkanWindow let go of its swapchain, device and window surface, for a platform that takes the native
    // window away while the QWindow lives on (Android). Does nothing for other windows.
    static void releaseVulkanWindow(QWindow *window);
    // Deletes the platform integration; the application object calls it as it goes away.
    static void shutdown();
};

} // namespace QtPrivate
