// MIT License - see LICENSE
#pragma once

// What the platforms that own a whole screen have in common (linuxfb and eglfs): there is no window system, so the
// platform composes the visible windows into one frame itself, the topmost last, and sends the mouse, touch and keys
// that its input devices read to the window under the pointer or the one with the focus. The platform gives the
// screen and shows the composed frame (QFbIntegration::present()).

#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtCore/qcoreevent.h>
#include <QtCore/qlist.h>
#include <QtGui/qevent.h>
#include <QtGui/qimage.h>
#include <QtGui/qregion.h>

#include <map>
#include <memory>
#include <vector>

class QFbIntegration;
class QTimer;

namespace QtEvdevPrivate {
class InputManager;
}

class QFbScreen : public QPlatformScreen {
public:
    QFbScreen(const QString &name, const QRect &geometry, int depth, const QSizeF &physicalSize)
        : m_name(name), m_geometry(geometry), m_depth(depth), m_physical(physicalSize) {}

    QRect geometry() const override { return m_geometry; }
    int depth() const override { return m_depth; }
    QString name() const override { return m_name; }
    // The size the platform measured or was told (QT_QPA_EGLFS_PHYSICAL_WIDTH and the others); otherwise from a
    // density of 100 dots per inch, as Qt takes for a screen that does not say.
    QSizeF physicalSize() const override;
    qreal logicalDpiX() const override;
    qreal logicalDpiY() const override;

private:
    QString m_name;
    QRect m_geometry;
    int m_depth;
    QSizeF m_physical;
};

class QFbWindow : public QPlatformWindow {
public:
    QFbWindow(QWindow *window, QFbIntegration *integration);
    ~QFbWindow() override;

    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void requestActivateWindow() override;
    void setParent(const QPlatformWindow *parent) override;
    void setWindowStates(Qt::WindowStates states) override;
    quintptr winId() const override { return m_id; }
    void raise() override;
    void lower() override;
    void setCursor(Qt::CursorShape shape) override { m_cursor = shape; }

    bool isVisible() const { return m_visible; }
    // Whether the window and its parents are visible.
    bool isShown() const;
    const QFbWindow *parentWindow() const { return m_parent; }
    // Where the window is on the screen: its geometry, moved by those of its parents.
    QRect screenGeometry() const;
    // A window that fills the screen takes its geometry again: called when the screen changes.
    void fitScreen();
    Qt::CursorShape cursor() const { return m_cursor; }
    QFbIntegration *integration() const { return m_integration; }

protected:
    QFbIntegration *m_integration;

private:
    const QFbWindow *m_parent = nullptr;
    QRect m_normalGeometry;
    Qt::CursorShape m_cursor = Qt::ArrowCursor;
    bool m_visible = false;
    bool m_filling = false; // maximized or full screen
    quintptr m_id;
};

class QFbBackingStore : public QPlatformBackingStore {
public:
    QFbBackingStore(QWindow *window, QFbIntegration *integration);
    ~QFbBackingStore() override;

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    QImage toImage() const override { return m_image; }
    const QImage &image() const { return m_image; }

private:
    QFbIntegration *m_integration;
    QImage m_image;
};

// One finger, as an input device reports it: where it is on the screen.
struct QFbTouchPoint {
    int id = 0;
    QEventPoint::State state = QEventPoint::Stationary;
    QPointF position; // on the screen
    qreal pressure = 1.0;
};

class QFbIntegration : public QPlatformIntegration {
public:
    QFbIntegration();
    ~QFbIntegration() override;

    // Announces the screen and starts the input devices; a platform calls it from its own initialize() once it
    // made the screen.
    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    QEglNativePlatform eglPlatform() const override;
    bool showsOpenGLFrames() const override { return true; }
    void presentOpenGLFrame(QWindow *window, const QImage &frame) override;
    QPoint cursorPosition() const override { return m_cursorPos.toPoint(); }
    // QCursor::setPos() moves the cursor that the screen shows, and the windows get the move.
    void setCursorPosition(const QPoint &pos) override;

    QFbScreen *screen() const { return m_screen.get(); }

    // The windows, the lowest first.
    void addWindow(QFbWindow *window);
    void removeWindow(QFbWindow *window);
    void raise(QFbWindow *window);
    void lower(QFbWindow *window);
    void addBackingStore(QFbBackingStore *store);
    void removeBackingStore(QFbBackingStore *store);
    // The screen has to be drawn again in `region` (screen coordinates; the whole screen if empty). The frame is
    // composed when the events of the moment are handled, so that several flushes give one frame.
    void scheduleCompose(const QRegion &region = QRegion());
    // Composes and presents now what is waiting.
    void composeNow();
    // The composed frame, for tests: ARGB32 premultiplied, the size of the screen.
    const QImage &frame() const { return m_frame; }
    // Whether the first top-level window takes the whole screen when it shows, as on eglfs.
    bool firstWindowFillsScreen() const { return m_firstWindowFills; }
    // The window that took the screen that way, if it is still there.
    const QFbWindow *fillingWindow() const { return m_fillingWindow; }
    void setFillingWindow(const QFbWindow *window) { m_fillingWindow = window; }

    // What the input devices read, in screen coordinates.
    void mouseMoved(const QPointF &global, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers);
    void mouseButton(const QPointF &global, Qt::MouseButtons buttons, Qt::MouseButton button, bool pressed,
                     Qt::KeyboardModifiers modifiers);
    void wheel(const QPointF &global, const QPoint &pixelDelta, const QPoint &angleDelta,
               Qt::KeyboardModifiers modifiers);
    void touch(const QList<QFbTouchPoint> &points, Qt::KeyboardModifiers modifiers);
    void touchCancel();
    void key(QEvent::Type type, int key, Qt::KeyboardModifiers modifiers, quint32 scanCode, const QString &text,
             bool autorep);
    // A mouse is connected: the screen shows a cursor, unless it is hidden (QT_QPA_FB_HIDECURSOR and the others).
    void setMousePresent(bool present);
    QPointF cursorPos() const { return m_cursorPos; }

protected:
    // Makes the screen; the platform calls it before initialize().
    void setScreen(std::unique_ptr<QFbScreen> screen);
    // Shows `region` (in screen coordinates) of `frame` on the screen.
    virtual void present(const QImage &frame, const QRegion &region) = 0;
    // The name for messages and the environment variables: "linuxfb" or "eglfs".
    virtual const char *platformKey() const = 0;
    // Makes the window of the platform; the default is a QFbWindow.
    virtual QFbWindow *createFbWindow(QWindow *window);
    // Whether the screen is presented by something else now (an OpenGL window that took it on eglfs), so that the
    // composed frame need not be presented.
    virtual bool screenTaken() const { return false; }
    // Called before each frame is composed, after the windows changed or drew; returns a region that has to be
    // composed too (the whole screen after an OpenGL window gave it back).
    virtual QRegion aboutToCompose() { return QRegion(); }
    // Shows the cursor at `pos` (hidden if not `visible`) on a cursor plane of the display; returns false if the
    // display has none, and the cursor is drawn into the frame instead.
    virtual bool updateHardwareCursor(const QPointF &pos, bool visible) {
        (void)pos;
        (void)visible;
        return false;
    }
    // The picture of the arrow cursor, with its hot spot at the top left: for a cursor plane.
    static QImage cursorImage();
    // The topmost visible top-level window, if any.
    const QFbWindow *topWindow() const;
    void setFirstWindowFillsScreen(bool fills) { m_firstWindowFills = fills; }
    // Whether the variable is set to a value other than 0, for the variables of this platform.
    static bool envFlag(const char *name);

private:
    QFbWindow *windowAt(const QPoint &pos) const;
    QFbWindow *topLevelOf(QFbWindow *window) const;
    void activateFromInput(QFbWindow *window);
    void drawCursor(QImage &frame, const QRect &clip) const;
    QRect cursorRect(const QPointF &pos) const;

    std::unique_ptr<QFbScreen> m_screen;
    std::vector<QFbWindow *> m_windows;
    std::vector<QFbBackingStore *> m_stores;
    std::map<const QWindow *, QImage> m_openGLFrames; // the last frame of each OpenGL window
    QImage m_frame;
    QRegion m_dirty;
    QTimer *m_composeTimer = nullptr;
    std::unique_ptr<QtEvdevPrivate::InputManager> m_input;
    const QFbWindow *m_fillingWindow = nullptr;
    QFbWindow *m_grab = nullptr;  // the window that got the press, which gets the moves and the release
    QFbWindow *m_hover = nullptr; // the window under the pointer
    QFbWindow *m_touchWindow = nullptr;
    QPointF m_cursorPos;
    Qt::MouseButtons m_buttons;
    bool m_firstWindowFills = false;
    bool m_mousePresent = false;
    bool m_hideCursor = false;
    bool m_composing = false;
    bool m_hardwareCursor = false;
};
