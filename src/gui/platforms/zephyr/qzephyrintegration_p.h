// MIT License - see LICENSE
#pragma once

#include "qzephyrdisplay_p.h"

#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qsocketnotifier.h>
#include <QtGui/qimage.h>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

struct device;
struct input_event;

// The zephyr platform: one screen, the display that the devicetree chooses (zephyr,display), drawn in software. As on a
// phone, the window shown last fills the screen; a dialog keeps its size, centred over it, with what is below dimmed,
// and a popup (a menu, a tooltip) stays where it is put. Touch screens, pointers and keys come from Zephyr's input
// subsystem.
class QZephyrScreen : public QPlatformScreen {
public:
    QZephyrScreen(const device *display, const QtZephyrPrivate::DisplayLayout &layout, qreal ratio);

    QRect geometry() const override { return m_geometry; }
    QString name() const override;
    qreal devicePixelRatio() const override { return m_ratio; }
    int depth() const override;

    qreal ratio() const { return m_ratio; }
    const QtZephyrPrivate::DisplayLayout &layout() const { return m_layout; }
    // The part of the screen, in logical pixels, that `rect` of the display (in its pixels) covers, and the reverse.
    QRect toPixels(const QRect &logical) const;
    // Writes what the layers show in `rect` (in pixels of the display) to the display, a band at a time.
    void write(const std::vector<QtZephyrPrivate::Layer> &layers, const QRect &rect);
    // The whole screen is drawn at the next flush: the windows that show changed.
    void invalidate() { m_whole = true; }
    bool takeInvalidated() { return std::exchange(m_whole, false); }

private:
    const device *m_display;
    QtZephyrPrivate::DisplayLayout m_layout;
    qreal m_ratio;
    QRect m_geometry;
    std::vector<std::uint32_t> m_band;
    bool m_whole = true;
};

class QZephyrWindow : public QPlatformWindow {
public:
    QZephyrWindow(QWindow *window, QZephyrScreen *screen);
    ~QZephyrWindow() override;

    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void requestActivateWindow() override;
    void raise() override;
    void lower() override;
    quintptr winId() const override { return m_id; }

    // A dialog over a window that fills the screen; drawn over what is below, which is dimmed.
    bool isOverlay() const;
    // A popup, a tooltip or a panel: it keeps the place that it is given, over what is below.
    bool isFloating() const;
    // A window that does not take the focus (Qt::WindowDoesNotAcceptFocus), as an on-screen keyboard: it keeps its
    // place, and a touch beside it goes to the window below.
    bool isPanel() const;
    // The layer that the screen draws the window as, with its image.
    QtZephyrPrivate::Layer layer(const QImage *image) const;
    // Whether the dimming or the place of the window changed since it was last drawn; remembers them.
    bool takeMoved();

    // Every visible top-level window, the topmost last.
    static std::vector<QZephyrWindow *> &stack();
    static QZephyrWindow *top();
    // The index in the stack of the lowest window that shows: the topmost that is neither a dialog over another nor a
    // popup.
    static std::size_t base();
    // The window that a finger or a press at `at` (in logical pixels) goes to, or null; `dismiss` says that it closes
    // that window instead (a tap beside a modal sheet).
    static QZephyrWindow *touchTarget(const QPointF &at, bool *dismiss);

private:
    bool isDialog() const;
    QRect placedGeometry(const QRect &wanted) const;
    std::uint32_t scrim() const;
    void showStack();

    QZephyrScreen *m_screen;
    quintptr m_id;
    bool m_topLevel;
    QSize m_wantedSize;
    std::uint32_t m_drawnScrim = 0;
    QRect m_drawnGeometry;
};

class QZephyrBackingStore : public QPlatformBackingStore {
public:
    QZephyrBackingStore(QWindow *window, QZephyrScreen *screen);
    ~QZephyrBackingStore() override;

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    QImage toImage() const override { return m_image; }

private:
    static std::vector<QZephyrBackingStore *> &stores();
    static const QZephyrBackingStore *storeOf(const QWindow *window);

    QZephyrScreen *m_screen;
    QImage m_image;
};

class QZephyrIntegration : public QPlatformIntegration {
public:
    // Whether the devicetree chooses a display and its driver is ready.
    static bool hasDisplay();
    // Null if there is no display, or none of its pixel formats can be written.
    static QZephyrIntegration *create();
    ~QZephyrIntegration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    int maximumDialogWidth() const override;
    bool showsDialogTitles() const override { return false; }
    Qt::ColorScheme colorScheme() const override { return Qt::ColorScheme::Light; }
    QPoint cursorPosition() const override { return m_cursor.toPoint(); }

private:
    explicit QZephyrIntegration(std::unique_ptr<QZephyrScreen> screen);
    void processInput();
    void handle(const input_event &event);
    void touchReport(QtZephyrPrivate::TouchTracker &tracker);
    void pointerReport();
    void key(int code, int value);

    struct TouchDevice {
        const device *dev;
        QtZephyrPrivate::TouchTracker tracker;
        bool changed;
    };

    std::unique_ptr<QZephyrScreen> m_screen;
    std::unique_ptr<QSocketNotifier> m_notifier;
    int m_eventFd = -1;
    std::vector<TouchDevice> m_touchDevices;
    // The gesture: the window that the first finger went to, which keeps every finger until the last is up.
    QPointer<QWindow> m_touchWindow;
    bool m_dismissingTouch = false;
    // The pointer: where it is (logical pixels), its buttons, and what moved since the last report.
    QPointF m_cursor;
    Qt::MouseButtons m_buttons;
    Qt::MouseButtons m_reportedButtons;
    QPoint m_motion;
    QPoint m_wheel;
    QPointer<QWindow> m_pointerWindow;
    Qt::KeyboardModifiers m_modifiers;
};
