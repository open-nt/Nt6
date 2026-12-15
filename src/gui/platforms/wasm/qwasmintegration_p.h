// MIT License - see LICENSE
#pragma once

#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtGui/qimage.h>

#include <cstdint>
#include <string>
#include <vector>

class QWasmIntegration;

// The platform of the web ("wasm"), for programs built with Emscripten. The screen is a canvas of the page: the
// canvas that Module.canvas names, or one that covers the whole page if there is none. Every window is drawn into
// its backing store, and the visible windows are composed into the canvas, the topmost last. The mouse, touch and
// keyboard events of the browser go to the window under the pointer, or to the window with the focus. See
// doc/wasm.h.

class QWasmScreen : public QPlatformScreen {
public:
    QRect geometry() const override { return m_geometry; }
    QString name() const override { return QString::fromLatin1("canvas"); }
    qreal devicePixelRatio() const override { return m_ratio; }

private:
    friend class QWasmIntegration;
    QRect m_geometry{0, 0, 800, 600};
    qreal m_ratio = 1.0;
};

class QWasmWindow : public QPlatformWindow {
public:
    QWasmWindow(QWindow *window, QWasmIntegration *integration);
    ~QWasmWindow() override;

    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void setWindowTitle(const QString &title) override;
    void requestActivateWindow() override;
    void setParent(const QPlatformWindow *parent) override;
    void setWindowStates(Qt::WindowStates states) override;
    quintptr winId() const override { return m_id; }
    void raise() override;
    void lower() override;
    void setCursor(Qt::CursorShape shape) override;

    bool isVisible() const { return m_visible; }
    const QWasmWindow *parentWindow() const { return m_parent; }
    // Where the window is on the screen, in logical pixels: its geometry, moved by those of its parents.
    QRect screenGeometry() const;
    // The window takes the screen's geometry while it is maximized or full screen: called when the screen changes.
    void fitScreen();
    Qt::CursorShape cursor() const { return m_cursor; }
    QString title() const { return m_title; }

private:
    QWasmIntegration *m_integration;
    const QWasmWindow *m_parent = nullptr;
    QRect m_normalGeometry;
    QString m_title;
    Qt::CursorShape m_cursor = Qt::ArrowCursor;
    bool m_visible = false;
    bool m_filling = false; // maximized or full screen
    bool m_placed = false;  // shown once, and centred then if it had no position of its own
    quintptr m_id;
};

class QWasmBackingStore : public QPlatformBackingStore {
public:
    QWasmBackingStore(QWindow *window, QWasmIntegration *integration);
    ~QWasmBackingStore() override;

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    QImage toImage() const override { return m_image; }
    const QImage &image() const { return m_image; }

private:
    QWasmIntegration *m_integration;
    QImage m_image;
};

class QWasmIntegration : public QPlatformIntegration {
public:
    QWasmIntegration();
    ~QWasmIntegration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    Qt::ColorScheme colorScheme() const override;
    bool reducedMotion() const override;

    // The windows, the lowest first; and their backing stores.
    void addWindow(QWasmWindow *window);
    void removeWindow(QWasmWindow *window);
    void raise(QWasmWindow *window);
    void lower(QWasmWindow *window);
    void addBackingStore(QWasmBackingStore *store);
    void removeBackingStore(QWasmBackingStore *store);
    // Draws the visible windows into the canvas.
    void compose();
    // The canvas shows `window`'s cursor and title while it is the window under the pointer, or the active one.
    void updateCursor();
    void updateTitle();
    QWasmScreen *screen() const { return m_screen; }

    // The handlers of the browser's events, called from the callbacks of Emscripten.
    void mouse(int type, double x, double y, int button, int buttons, Qt::KeyboardModifiers modifiers);
    void wheel(double x, double y, double dx, double dy, unsigned long mode, Qt::KeyboardModifiers modifiers);
    void touch(int type, double x, double y, Qt::KeyboardModifiers modifiers);
    bool key(bool press, const char *key, const char *code, bool repeat, Qt::KeyboardModifiers modifiers);
    void screenResized();

private:
    QWasmWindow *windowAt(const QPoint &pos) const;
    QWasmBackingStore *storeOf(const QWindow *window) const;

    QWasmScreen *m_screen;
    std::string m_selector; // "#" and the id of the canvas
    std::vector<QWasmWindow *> m_windows;
    std::vector<QWasmBackingStore *> m_stores;
    std::vector<std::uint8_t> m_frame; // RGBA, as the canvas takes it
    QWasmWindow *m_grab = nullptr;     // the window that got the press, which gets the moves and the release
    QWasmWindow *m_hover = nullptr;    // the window under the pointer
    Qt::MouseButtons m_buttons;
    bool m_composing = false;
};
