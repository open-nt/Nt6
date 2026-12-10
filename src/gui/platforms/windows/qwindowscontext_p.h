// MIT License - see LICENSE
#pragma once

// What the sources of the windows platform share. Includes <windows.h>, so nothing outside this directory includes it.

#include <windows.h>

#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformclipboard_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtGui/qimage.h>
#include <QtGui/qwindow.h>

#include <memory>
#include <vector>

class QWindowsContext;

// One monitor. Window coordinates are logical: on each monitor, `ratio` pixels to the unit. The origin of a monitor on
// the desktop stays where it is in pixels and its size is divided by the ratio, as Qt lays screens out.
class QWindowsScreen : public QPlatformScreen {
public:
    QRect geometry() const override { return m_geometry; }
    QRect availableGeometry() const override { return m_available; }
    QString name() const override { return m_name; }
    qreal devicePixelRatio() const override { return m_ratio; }
    QSizeF physicalSize() const override { return m_physicalSize; }
    qreal refreshRate() const override;
    QPixmap grabWindow(quintptr window, int x, int y, int width, int height) const override;

    HMONITOR monitor = nullptr;
    QString m_name;
    RECT pixels{};
    QRect m_geometry;
    QRect m_available;
    QSizeF m_physicalSize;
    qreal m_ratio = 1.0;
    bool primary = false;
};

class QWindowsWindow : public QPlatformWindow {
public:
    QWindowsWindow(QWindow *window, QWindowsContext *context);
    ~QWindowsWindow() override;

    QRect geometry() const override { return m_geometry; }
    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void setWindowTitle(const QString &title) override;
    void setWindowIcon(const QIcon &icon) override;
    void requestActivateWindow() override;
    void setParent(const QPlatformWindow *parent) override;
    void setTransientParent(const QPlatformWindow *parent) override;
    void setFullScreen(bool fullScreen) override;
    void setWindowStates(Qt::WindowStates states) override;
    void setWindowFlags(Qt::WindowFlags flags) override;
    void raise() override;
    void lower() override;
    quintptr winId() const override { return reinterpret_cast<quintptr>(m_handle); }
    void setCursor(Qt::CursorShape shape) override;
    void setOpacity(qreal level) override;
    void setSizeLimits(const QSize &minimum, const QSize &maximum) override;
    void setModal(bool modal) override;
    QMargins frameMargins() const override;

    HWND handle() const { return m_handle; }
    // The window procedure of every window of the platform.
    LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void applyDarkTitleBar(bool dark);

private:
    // Pixels for each unit of the coordinates of this window.
    qreal ratio() const;
    DWORD style() const;
    DWORD extendedStyle() const;
    // The rectangle of the whole window, frame and all, in the pixels of the desktop for the client rectangle `rect`.
    RECT frameRect(const QRect &rect) const;
    void applyStyle();
    // Reads where the client area is now, and the monitor it is on, and tells the application.
    void reportGeometry();
    void handleMouse(UINT message, WPARAM wParam, LPARAM lParam);
    void handleWheel(UINT message, WPARAM wParam, LPARAM lParam);
    bool handleKey(UINT message, WPARAM wParam, LPARAM lParam);
    void handleCharacter(WPARAM wParam);

    QWindowsContext *m_context;
    HWND m_handle = nullptr;
    QRect m_geometry;
    Qt::WindowFlags m_flags;
    Qt::WindowStates m_states;
    Qt::CursorShape m_cursor = Qt::ArrowCursor;
    HICON m_icon = nullptr;
    bool m_child = false;
    bool m_visible = false;
    bool m_inSetGeometry = false;
    bool m_placedByWindows = false; // made at CW_USEDEFAULT; the position is not reported yet
    QSize m_minimum;                // what the user may resize the window to; see setSizeLimits()
    QSize m_maximum;
    qreal m_opacity = 1.0;
    bool m_modal = false;
    quint64 m_shown = 0; // grows with each window that is shown: a modal window blocks those shown before it
    // The window has one size only: no sizing border and no maximize button.
    bool fixedSize() const;
    bool customizedButtons() const;
    void applyOpacity();
    // Tells the application the state that Windows gave the window with a WM_SIZE of this kind.
    void reportState(WPARAM kind);
    // Disables the windows that a modal window is in front of, and enables the others.
    static void updateModalBlocks(QWindowsContext *context);
    bool m_trackingLeave = false;
    bool m_fullScreen = false;
    WINDOWPLACEMENT m_normalPlacement{};
    wchar_t m_highSurrogate = 0;
};

// The pixels of a window in a section of memory that GDI can copy from (a DIB section), which the QImage paints into.
class QWindowsBackingStore : public QPlatformBackingStore {
public:
    explicit QWindowsBackingStore(QWindow *window);
    ~QWindowsBackingStore() override;

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    QImage toImage() const override { return m_image.copy(); }

private:
    void release();

    QImage m_image;
    HDC m_dc = nullptr;
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_previous = nullptr;
};

// The clipboard of Windows, for text. Other formats are kept within the process: while the clipboard is still ours,
// mimeData() returns what was set, with all its formats.
class QWindowsClipboard : public QPlatformClipboard {
public:
    explicit QWindowsClipboard(HWND owner);
    ~QWindowsClipboard() override;

    QMimeData *mimeData(QClipboard::Mode mode) override;
    void setMimeData(QMimeData *data, QClipboard::Mode mode) override;
    bool supportsMode(QClipboard::Mode mode) const override { return mode == QClipboard::Clipboard; }
    bool ownsMode(QClipboard::Mode mode) const override;

private:
    HWND m_owner;
    DWORD m_ownSequence = 0; // the clipboard sequence number after our own setMimeData(); 0 for none
    std::unique_ptr<QMimeData> m_foreign;
};

class QWindowsContext {
public:
    QWindowsContext();
    ~QWindowsContext();
    QWindowsContext(const QWindowsContext &) = delete;
    QWindowsContext &operator=(const QWindowsContext &) = delete;

    HINSTANCE instance() const { return m_instance; }
    static const wchar_t *windowClassName();

    // Reads the monitors again and tells the application what was added, changed or removed.
    void updateScreens();
    QWindowsScreen *screenOf(HMONITOR monitor) const;
    QWindowsScreen *primaryScreen() const;
    // The monitor that a rectangle of window coordinates is mostly on.
    QWindowsScreen *screenFor(const QRect &logical) const;
    // Between the pixels of the desktop and window coordinates.
    QPointF toLogical(const POINT &pixel) const;
    POINT toPixels(const QPointF &logical) const;

    QWindowsWindow *windowOf(HWND handle) const;
    void add(QWindowsWindow *window) { m_windows.push_back(window); }
    const std::vector<QWindowsWindow *> &windows() const { return m_windows; }
    void remove(QWindowsWindow *window);

    QPlatformClipboard *clipboard();
    static Qt::ColorScheme systemColorScheme();

    // The hidden window that hears about the clipboard, the monitors and the settings of the system.
    LRESULT handleSystemMessage(HWND handle, UINT message, WPARAM wParam, LPARAM lParam);

private:
    HINSTANCE m_instance;
    HWND m_systemWindow = nullptr;
    std::vector<std::unique_ptr<QWindowsScreen>> m_screens;
    std::vector<QWindowsWindow *> m_windows;
    std::unique_ptr<QWindowsClipboard> m_clipboard;
};
