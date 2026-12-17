// MIT License - see LICENSE
#pragma once

// The wayland platform: Nt as a client of a Wayland compositor (Weston, a desktop's own, Nt Wayland Compositor). Each
// top-level window is an xdg_toplevel, each menu or tool tip an xdg_popup, each child window a wl_subsurface. The
// windows are drawn in shared memory (wl_shm) and OpenGL frames are read back into it; the pointer, keyboard and
// touch of the first seat give the input, with keys as Linux key codes in the US layout.

#include "platforms/evdev/qevdevkeymap_p.h"
#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"
#include "qwaylandclientwire_p.h"

#include <QtCore/qpoint.h>
#include <QtGui/qevent.h>
#include <QtGui/qimage.h>
#include <QtGui/qregion.h>

#include <map>
#include <memory>
#include <vector>

class QTimer;

namespace QtWaylandClientPrivate {

class Integration;
class Window;

// One wl_output.
class Screen : public QPlatformScreen {
public:
    Screen(Integration *integration, std::uint32_t globalName, std::uint32_t version);
    ~Screen() override;

    QRect geometry() const override;
    QString name() const override { return m_name; }
    QSizeF physicalSize() const override;
    qreal devicePixelRatio() const override { return m_scale; }

    std::uint32_t globalName() const { return m_globalName; }
    // Null for the placeholder screen of a compositor that has no outputs.
    Proxy *output() const { return m_output.get(); }
    bool isAnnounced() const { return m_announced; }
    void setAnnounced(bool announced) { m_announced = announced; }
    // A placeholder screen, for a compositor that announces no output.
    static Screen *placeholder(Integration *integration);

private:
    Screen() = default;
    void event(std::uint32_t opcode, const Args &args);
    void changed();

    Integration *m_integration = nullptr;
    std::uint32_t m_globalName = 0;
    std::unique_ptr<Proxy> m_output;
    QPoint m_position;
    QSize m_modeSize{1920, 1080};
    QSize m_physicalMm;
    int m_transform = 0;
    int m_scale = 1;
    QString m_name;
    QString m_makeModel;
    bool m_announced = false;
};

// A buffer of shared memory that holds one frame of a window.
class ShmBuffer {
public:
    ShmBuffer(Integration *integration, const QSize &size);
    ShmBuffer(const ShmBuffer &) = delete;
    ShmBuffer &operator=(const ShmBuffer &) = delete;
    ~ShmBuffer();

    bool isValid() const { return m_buffer != nullptr; }
    QSize size() const { return m_size; }
    Proxy *buffer() const { return m_buffer.get(); }
    // The pixels, as premultiplied ARGB32 (wl_shm's ARGB8888) that writes into the shared memory.
    QImage image() const;
    // The compositor holds the buffer until it releases it; the client must not draw into it meanwhile.
    bool busy = false;
    // The part that is older than the window's latest frame, in pixels.
    QRegion stale;
    // Called when the compositor releases the buffer.
    std::function<void()> onRelease;

private:
    QSize m_size;
    int m_fd = -1;
    void *m_data = nullptr;
    std::size_t m_bytes = 0;
    std::unique_ptr<Proxy> m_pool;
    std::unique_ptr<Proxy> m_buffer;
};

class Window : public QPlatformWindow {
public:
    Window(QWindow *window, Integration *integration);
    ~Window() override;

    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void setWindowTitle(const QString &title) override;
    void setParent(const QPlatformWindow *parent) override;
    void setTransientParent(const QPlatformWindow *parent) override;
    void setWindowStates(Qt::WindowStates states) override;
    void setWindowFlags(Qt::WindowFlags flags) override;
    void setCursor(Qt::CursorShape shape) override;
    quintptr winId() const override { return m_surface ? m_surface->id() : 0; }

    // Shows `image` (the whole window, in pixels at its device pixel ratio), of which `region` (in window
    // coordinates) changed since the last frame.
    void present(const QImage &image, const QRegion &region);

    Proxy *surface() const { return m_surface.get(); }
    // The xdg_surface of a shown top-level window or popup; null otherwise.
    Proxy *xdgSurface() const { return m_xdgSurface.get(); }
    // The nearest window up the parents that is a top-level window or a popup, this one included.
    const Window *roleWindow() const;
    Window *parentWindow() const { return m_parent; }
    Window *popupParent() const { return m_popupParent; }
    Qt::CursorShape cursorShape() const { return m_cursor; }
    bool isShown() const { return m_visible; }
    // Whether the window is see-through (the _nt_translucent property, as on xcb); otherwise it is opaque.
    bool isTranslucent() const;
    // Drops every pointer to `gone`, a window that is being deleted.
    void forgetWindow(const Window *gone);

private:
    void createRole();
    void destroyRole();
    void createToplevel();
    void createPopup(Window *parent);
    void createSubsurface();
    void toplevelEvent(std::uint32_t opcode, const Args &args);
    void popupEvent(std::uint32_t opcode, const Args &args);
    void configured(std::uint32_t serial);
    void applyStates();
    void tryCommit();
    ShmBuffer *freeBuffer(const QSize &size);
    void commitParent() const;
    int bufferScale() const;

    Integration *m_integration;
    std::unique_ptr<Proxy> m_surface;
    std::unique_ptr<Proxy> m_xdgSurface;
    std::unique_ptr<Proxy> m_toplevel;
    std::unique_ptr<Proxy> m_popup;
    std::unique_ptr<Proxy> m_subsurface;
    std::unique_ptr<Proxy> m_decoration;
    std::vector<std::unique_ptr<ShmBuffer>> m_buffers;
    Window *m_parent = nullptr;
    Window *m_transientParent = nullptr;
    Window *m_popupParent = nullptr;
    bool m_visible = false;
    bool m_configured = false;
    QSize m_pendingSize;
    QPoint m_pendingPosition;
    QString m_title;
    Qt::WindowStates m_states;
    Qt::CursorShape m_cursor = Qt::ArrowCursor;
    int m_committedScale = 1;
    QSize m_committedSize;
    Qt::WindowStates m_appliedStates;
    // The latest frame that could not be shown yet (no free buffer, or not configured), and what changed in it.
    QImage m_waitingImage;
    QRegion m_waitingRegion;
};

class BackingStore : public QPlatformBackingStore {
public:
    explicit BackingStore(QWindow *window) : QPlatformBackingStore(window) {}

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    void beginPaint(const QRegion &region) override;
    QImage toImage() const override { return m_image; }

private:
    QImage m_image;
};

class Integration : public QPlatformIntegration {
public:
    // Connects to the compositor; null if there is none, or it lacks what Nt needs (wl_compositor, wl_shm and
    // xdg_wm_base).
    static QPlatformIntegration *create(const QStringList &options);
    ~Integration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    QPoint cursorPosition() const override { return m_globalPointer.toPoint(); }
    QEglNativePlatform eglPlatform() const override;
    bool showsOpenGLFrames() const override { return true; }
    void presentOpenGLFrame(QWindow *window, const QImage &frame) override;

    Connection *connection() const { return m_connection.get(); }
    Proxy *compositor() const { return m_compositor.get(); }
    Proxy *shm() const { return m_shm.get(); }
    Proxy *wmBase() const { return m_wmBase.get(); }
    Proxy *subcompositor() const { return m_subcompositor.get(); }
    Proxy *decorationManager() const { return m_decorationManager.get(); }
    Proxy *seat() const { return m_seat.get(); }
    std::uint32_t compositorVersion() const { return m_compositor->version(); }

    // The serial of the latest press of a button, key or finger, which a popup's grab needs; 0 if none.
    std::uint32_t inputSerial() const { return m_inputSerial; }
    // The window that took input last, for a popup that has no parent of its own.
    Window *lastInputWindow() const { return m_lastInputWindow; }

    void addWindow(Window *window);
    void removeWindow(Window *window);
    const std::vector<Window *> &windows() const { return m_windows; }
    Window *windowForSurface(std::uint32_t surfaceId) const;
    // A window's cursor changed: show it if the pointer is over that window.
    void cursorChanged(const Window *window);
    void screenChanged(Screen *screen);

private:
    Integration() = default;
    bool connect();
    void registryEvent(std::uint32_t opcode, const Args &args);
    void bindSeat(std::uint32_t name, std::uint32_t version);
    void seatEvent(std::uint32_t opcode, const Args &args);
    void pointerEvent(std::uint32_t opcode, const Args &args);
    void keyboardEvent(std::uint32_t opcode, const Args &args);
    void touchEvent(std::uint32_t opcode, const Args &args);
    void sendKey(std::uint32_t code, bool pressed, bool repeat);
    void flushWheel();
    void applyCursor(Qt::CursorShape shape);
    void setPointerWindow(Window *window);

    // The connection goes last: every proxy above must be deleted before it.
    std::unique_ptr<Connection> m_connection;
    std::unique_ptr<Proxy> m_registry;
    std::unique_ptr<Proxy> m_compositor;
    std::unique_ptr<Proxy> m_shm;
    std::unique_ptr<Proxy> m_wmBase;
    std::unique_ptr<Proxy> m_subcompositor;
    std::unique_ptr<Proxy> m_decorationManager;
    std::unique_ptr<Proxy> m_cursorShapeManager;
    std::unique_ptr<Proxy> m_seat;
    std::unique_ptr<Proxy> m_pointer;
    std::unique_ptr<Proxy> m_keyboard;
    std::unique_ptr<Proxy> m_touch;
    std::unique_ptr<Proxy> m_cursorShapeDevice;
    std::unique_ptr<Proxy> m_cursorSurface;
    std::unique_ptr<ShmBuffer> m_cursorBuffer;
    std::uint32_t m_seatName = 0;
    std::vector<std::unique_ptr<Screen>> m_screens;
    std::vector<Window *> m_windows;
    bool m_initialized = false;

    std::uint32_t m_inputSerial = 0;
    Window *m_lastInputWindow = nullptr;

    // Pointer
    Window *m_pointerWindow = nullptr;
    std::uint32_t m_enterSerial = 0;
    QPointF m_pointerPosition; // in the window
    QPointF m_globalPointer;
    Qt::MouseButtons m_buttons;
    bool m_cursorShown = false;
    Qt::CursorShape m_shownCursor = Qt::ArrowCursor;
    // The scrolling of one pointer frame.
    QPointF m_axisValue;
    QPoint m_axis120;
    bool m_axisFinger = false;
    bool m_axisPending = false;

    // Keyboard
    Window *m_keyboardWindow = nullptr;
    QtEvdevPrivate::KeyboardState m_keys;
    std::unique_ptr<QTimer> m_repeatTimer;
    std::uint32_t m_repeatCode = 0;
    int m_repeatRate = 25;   // keys a second; 0 for none
    int m_repeatDelay = 400; // milliseconds

    // Touch
    struct TouchPoint {
        Window *window = nullptr;
        QPointF position; // in the window
        QEventPoint::State state = QEventPoint::Stationary;
    };
    std::map<std::int32_t, TouchPoint> m_touchPoints;
};

} // namespace QtWaylandClientPrivate
