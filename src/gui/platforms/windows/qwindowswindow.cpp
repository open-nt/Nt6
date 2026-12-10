// MIT License - see LICENSE
#include "qwindowscontext_p.h"

#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"
#include "windows/qwindowswait_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qscreen.h>
#include <QtGui/qstylehints.h>

#include <windowsx.h>

#include <dwmapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// The timer of a window that runs the events of Nt while Windows moves or resizes it.
constexpr UINT_PTR kModalLoopTimer = 1;

// DWMWA_USE_IMMERSIVE_DARK_MODE, which older headers do not name.
constexpr DWORD kDarkTitleBar = 20;

const wchar_t *wide(const QString &text) { return reinterpret_cast<const wchar_t *>(text.utf16()); }

LPCWSTR cursorResource(Qt::CursorShape shape) {
    const auto id = [](int n) { return MAKEINTRESOURCEW(n); };
    switch (shape) {
    case Qt::UpArrowCursor:
        return id(32516); // IDC_UPARROW
    case Qt::CrossCursor:
        return id(32515); // IDC_CROSS
    case Qt::WaitCursor:
        return id(32514); // IDC_WAIT
    case Qt::IBeamCursor:
        return id(32513); // IDC_IBEAM
    case Qt::SizeVerCursor:
    case Qt::SplitVCursor:
        return id(32645); // IDC_SIZENS
    case Qt::SizeHorCursor:
    case Qt::SplitHCursor:
        return id(32644); // IDC_SIZEWE
    case Qt::SizeBDiagCursor:
        return id(32643); // IDC_SIZENESW
    case Qt::SizeFDiagCursor:
        return id(32642); // IDC_SIZENWSE
    case Qt::SizeAllCursor:
    case Qt::OpenHandCursor:
    case Qt::ClosedHandCursor:
    case Qt::DragMoveCursor:
        return id(32646); // IDC_SIZEALL
    case Qt::PointingHandCursor:
        return id(32649); // IDC_HAND
    case Qt::ForbiddenCursor:
        return id(32648); // IDC_NO
    case Qt::WhatsThisCursor:
        return id(32651); // IDC_HELP
    case Qt::BusyCursor:
        return id(32650); // IDC_APPSTARTING
    default:
        return id(32512); // IDC_ARROW
    }
}

Qt::KeyboardModifiers keyboardModifiers() {
    const auto down = [](int key) { return (::GetKeyState(key) & 0x8000) != 0; };
    Qt::KeyboardModifiers modifiers;
    if (down(VK_SHIFT))
        modifiers |= Qt::ShiftModifier;
    if (down(VK_CONTROL))
        modifiers |= Qt::ControlModifier;
    if (down(VK_MENU))
        modifiers |= Qt::AltModifier;
    if (down(VK_LWIN) || down(VK_RWIN))
        modifiers |= Qt::MetaModifier;
    return modifiers;
}

Qt::MouseButtons mouseButtons(WPARAM state) {
    Qt::MouseButtons buttons;
    if (state & MK_LBUTTON)
        buttons |= Qt::LeftButton;
    if (state & MK_RBUTTON)
        buttons |= Qt::RightButton;
    if (state & MK_MBUTTON)
        buttons |= Qt::MiddleButton;
    if (state & MK_XBUTTON1)
        buttons |= Qt::BackButton;
    if (state & MK_XBUTTON2)
        buttons |= Qt::ForwardButton;
    return buttons;
}

// The Qt::Key of a virtual key of Windows; `extended` tells the keys of the number pad from their twins.
int translateKey(WPARAM key, bool extended, Qt::KeyboardModifiers modifiers) {
    if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z'))
        return static_cast<int>(key);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)
        return Qt::Key_0 + static_cast<int>(key - VK_NUMPAD0);
    if (key >= VK_F1 && key <= VK_F24)
        return Qt::Key_F1 + static_cast<int>(key - VK_F1);
    switch (key) {
    case VK_ESCAPE:
        return Qt::Key_Escape;
    case VK_TAB:
        return modifiers.testFlag(Qt::ShiftModifier) ? Qt::Key_Backtab : Qt::Key_Tab;
    case VK_BACK:
        return Qt::Key_Backspace;
    case VK_RETURN:
        return extended ? Qt::Key_Enter : Qt::Key_Return;
    case VK_INSERT:
        return Qt::Key_Insert;
    case VK_DELETE:
        return Qt::Key_Delete;
    case VK_PAUSE:
        return Qt::Key_Pause;
    case VK_SNAPSHOT:
        return Qt::Key_Print;
    case VK_CLEAR:
        return Qt::Key_Clear;
    case VK_HOME:
        return Qt::Key_Home;
    case VK_END:
        return Qt::Key_End;
    case VK_LEFT:
        return Qt::Key_Left;
    case VK_UP:
        return Qt::Key_Up;
    case VK_RIGHT:
        return Qt::Key_Right;
    case VK_DOWN:
        return Qt::Key_Down;
    case VK_PRIOR:
        return Qt::Key_PageUp;
    case VK_NEXT:
        return Qt::Key_PageDown;
    case VK_SHIFT:
        return Qt::Key_Shift;
    case VK_CONTROL:
        return Qt::Key_Control;
    case VK_MENU:
        return Qt::Key_Alt;
    case VK_LWIN:
    case VK_RWIN:
        return Qt::Key_Meta;
    case VK_CAPITAL:
        return Qt::Key_CapsLock;
    case VK_NUMLOCK:
        return Qt::Key_NumLock;
    case VK_SCROLL:
        return Qt::Key_ScrollLock;
    case VK_APPS:
        return Qt::Key_Menu;
    case VK_HELP:
        return Qt::Key_Help;
    case VK_SPACE:
        return Qt::Key_Space;
    case VK_MULTIPLY:
        return Qt::Key_Asterisk;
    case VK_ADD:
        return Qt::Key_Plus;
    case VK_SUBTRACT:
        return Qt::Key_Minus;
    case VK_DIVIDE:
        return Qt::Key_Slash;
    case VK_DECIMAL:
        return Qt::Key_Period;
    case VK_BROWSER_BACK:
        return Qt::Key_Back;
    default:
        break;
    }
    // Punctuation depends on the layout: the character of the key without modifiers is its Qt::Key.
    const UINT character = ::MapVirtualKeyW(static_cast<UINT>(key), MAPVK_VK_TO_CHAR) & 0xFFFFu;
    if (character < 0x20)
        return Qt::Key_unknown;
    return static_cast<int>(reinterpret_cast<std::uintptr_t>(
        ::CharUpperW(reinterpret_cast<LPWSTR>(static_cast<std::uintptr_t>(character)))));
}

// An icon of Windows with the pixels of `image`, which has premultiplied alpha removed.
HICON createIcon(const QImage &image) {
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    if (argb.isNull())
        return nullptr;
    BITMAPV5HEADER header{};
    header.bV5Size = sizeof header;
    header.bV5Width = argb.width();
    header.bV5Height = -argb.height(); // the first row is the top one
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5RedMask = 0x00FF0000;
    header.bV5GreenMask = 0x0000FF00;
    header.bV5BlueMask = 0x000000FF;
    header.bV5AlphaMask = 0xFF000000;
    void *bits = nullptr;
    const HBITMAP color =
        ::CreateDIBSection(nullptr, reinterpret_cast<const BITMAPINFO *>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color)
        return nullptr;
    for (int y = 0; y < argb.height(); ++y)
        std::memcpy(static_cast<uchar *>(bits) +
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(argb.width()) * 4,
                    argb.constScanLine(y), static_cast<std::size_t>(argb.width()) * 4);
    const HBITMAP mask = ::CreateBitmap(argb.width(), argb.height(), 1, 1, nullptr);
    ICONINFO info{};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    const HICON icon = ::CreateIconIndirect(&info);
    ::DeleteObject(color);
    ::DeleteObject(mask);
    return icon;
}

} // namespace

QWindowsWindow::QWindowsWindow(QWindow *window, QWindowsContext *context)
    : QPlatformWindow(window), m_context(context), m_geometry(window->geometry()), m_flags(window->flags()) {
    m_normalPlacement.length = sizeof m_normalPlacement;
    if (const QWindowsScreen *screen = m_context->screenFor(m_geometry))
        if (QScreen *s = screen->screen())
            window->setScreen(s);
    // A dialog that the application has not placed goes over the middle of the window it belongs to.
    if (QWindow *owner = window->transientParent();
        owner && owner->isVisible() && QtPrivate::GuiAccess::positionAutomatic(window) &&
        !(style() & (WS_POPUP | WS_CHILD))) {
        QPoint at = owner->geometry().center() - QPoint(m_geometry.width() / 2, m_geometry.height() / 2);
        if (const QScreen *s = owner->screen()) {
            // the title bar stays on the screen
            const QRect area = s->availableGeometry();
            at.setX(std::max(at.x(), area.left()));
            at.setY(std::max(at.y(), area.top() + 32));
        }
        m_geometry.moveTopLeft(at);
        QtPrivate::GuiAccess::applyGeometry(window, m_geometry);
        QtPrivate::GuiAccess::setPositionAutomatic(window, false);
    }
    const RECT frame = frameRect(m_geometry);
    // A window that the application has not placed would have its client area at (0, 0), and so its title bar
    // above the screen. Windows places such a window instead, as a window manager does on X11. Only an
    // overlapped window can be made at CW_USEDEFAULT.
    m_placedByWindows = QtPrivate::GuiAccess::positionAutomatic(window) && !(style() & (WS_POPUP | WS_CHILD));
    m_handle = ::CreateWindowExW(extendedStyle(), QWindowsContext::windowClassName(), L"", style(),
                                 m_placedByWindows ? CW_USEDEFAULT : frame.left, frame.top, frame.right - frame.left,
                                 frame.bottom - frame.top, nullptr, nullptr, m_context->instance(), nullptr);
    if (!m_handle) {
        qWarning("Nt GUI (windows): CreateWindowEx failed: %lu", ::GetLastError());
        return;
    }
    // Messages sent while the window was being made went to DefWindowProc().
    ::SetWindowLongPtrW(m_handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    m_context->add(this);
    applyDarkTitleBar(QWindowsContext::systemColorScheme() == Qt::ColorScheme::Dark);
}

QWindowsWindow::~QWindowsWindow() {
    m_context->remove(this);
    if (m_handle) {
        ::SetWindowLongPtrW(m_handle, GWLP_USERDATA, 0);
        ::DestroyWindow(m_handle);
    }
    if (m_icon)
        ::DestroyIcon(m_icon);
}

qreal QWindowsWindow::ratio() const { return window()->devicePixelRatio(); }

DWORD QWindowsWindow::style() const {
    DWORD result = WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
    if (m_child)
        return result | WS_CHILD;
    if (m_fullScreen)
        return result | WS_POPUP;
    const int type = static_cast<int>(m_flags & Qt::WindowType_Mask);
    if (m_flags.testFlag(Qt::FramelessWindowHint) || type == Qt::Popup || type == Qt::ToolTip ||
        type == Qt::SplashScreen)
        return result | WS_POPUP;
    if (type == Qt::Dialog || type == Qt::Tool)
        return result | WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME;
    return result | WS_OVERLAPPEDWINDOW;
}

DWORD QWindowsWindow::extendedStyle() const {
    DWORD result = 0;
    const int type = static_cast<int>(m_flags & Qt::WindowType_Mask);
    if (type == Qt::Tool || type == Qt::Popup || type == Qt::ToolTip)
        result |= WS_EX_TOOLWINDOW;
    if (m_flags.testFlag(Qt::WindowDoesNotAcceptFocus) || type == Qt::ToolTip)
        result |= WS_EX_NOACTIVATE;
    return result;
}

RECT QWindowsWindow::frameRect(const QRect &rect) const {
    const qreal scale = ratio();
    POINT origin;
    if (m_child) {
        origin =
            POINT{static_cast<LONG>(std::lround(rect.x() * scale)), static_cast<LONG>(std::lround(rect.y() * scale))};
    } else {
        origin = m_context->toPixels(QPointF(rect.topLeft()));
    }
    RECT frame{origin.x, origin.y, origin.x + static_cast<LONG>(std::lround(rect.width() * scale)),
               origin.y + static_cast<LONG>(std::lround(rect.height() * scale))};
    ::AdjustWindowRectExForDpi(&frame, style(), FALSE, extendedStyle(), static_cast<UINT>(std::lround(scale * 96.0)));
    return frame;
}

void QWindowsWindow::applyStyle() {
    if (!m_handle)
        return;
    const DWORD visible = m_visible ? WS_VISIBLE : 0;
    ::SetWindowLongPtrW(m_handle, GWL_STYLE, static_cast<LONG_PTR>(style() | visible));
    ::SetWindowLongPtrW(m_handle, GWL_EXSTYLE, static_cast<LONG_PTR>(extendedStyle()));
}

void QWindowsWindow::setGeometry(const QRect &rect) {
    m_geometry = rect;
    if (!m_handle || m_fullScreen || ::IsZoomed(m_handle) || ::IsIconic(m_handle))
        return;
    const RECT frame = frameRect(rect);
    // The first geometry of a window that Windows placed still has the position that was never set: keep the
    // place Windows chose and report it. From then on the window has a position like any other.
    const bool keepPosition = m_placedByWindows && !m_child && QtPrivate::GuiAccess::positionAutomatic(window());
    m_placedByWindows = false;
    m_inSetGeometry = true;
    ::SetWindowPos(m_handle, nullptr, frame.left, frame.top, frame.right - frame.left, frame.bottom - frame.top,
                   SWP_NOZORDER | SWP_NOACTIVATE | (keepPosition ? SWP_NOMOVE : 0));
    m_inSetGeometry = false;
    if (keepPosition)
        QtPrivate::GuiAccess::setPositionAutomatic(window(), false);
    // Windows may keep the window from being as small, or as large, as it was asked to be.
    reportGeometry();
}

void QWindowsWindow::reportGeometry() {
    if (!m_handle || ::IsIconic(m_handle))
        return;
    RECT client{};
    ::GetClientRect(m_handle, &client);
    POINT origin{0, 0};
    ::ClientToScreen(m_handle, &origin);
    if (!m_child) {
        const QWindowsScreen *screen = m_context->screenOf(::MonitorFromWindow(m_handle, MONITOR_DEFAULTTONEAREST));
        if (screen && screen->screen() && screen->screen() != window()->screen())
            window()->setScreen(screen->screen());
    }
    const qreal scale = ratio();
    QPoint position;
    if (m_child) {
        POINT inParent = origin;
        ::ScreenToClient(::GetParent(m_handle), &inParent);
        position = QPoint(static_cast<int>(std::lround(inParent.x / scale)),
                          static_cast<int>(std::lround(inParent.y / scale)));
    } else {
        position = m_context->toLogical(origin).toPoint();
    }
    const QRect rect(position, QSize(std::max(1, static_cast<int>(std::lround(client.right / scale))),
                                     std::max(1, static_cast<int>(std::lround(client.bottom / scale)))));
    m_geometry = rect;
    QWindowSystemInterface::handleGeometryChange(window(), rect);
}

void QWindowsWindow::setVisible(bool visible) {
    m_visible = visible;
    if (!m_handle)
        return;
    if (!visible) {
        ::ShowWindow(m_handle, SW_HIDE);
        QWindowSystemInterface::handleExposeEvent(window(), QRegion());
        return;
    }
    const bool activate = !(extendedStyle() & WS_EX_NOACTIVATE);
    int command = activate ? SW_SHOW : SW_SHOWNA;
    if (m_states.testFlag(Qt::WindowMinimized))
        command = SW_SHOWMINIMIZED;
    else if (m_states.testFlag(Qt::WindowMaximized) && !m_fullScreen)
        command = SW_SHOWMAXIMIZED;
    ::ShowWindow(m_handle, command);
    // The first paint happens before setVisible() returns.
    ::InvalidateRect(m_handle, nullptr, FALSE);
    ::UpdateWindow(m_handle);
}

void QWindowsWindow::setWindowTitle(const QString &title) {
    if (m_handle)
        ::SetWindowTextW(m_handle, wide(title));
}

void QWindowsWindow::setWindowIcon(const QIcon &icon) {
    if (!m_handle)
        return;
    const HICON previous = m_icon;
    m_icon = icon.isNull() ? nullptr : createIcon(icon.pixmap(QSize(64, 64)).toImage());
    ::SendMessageW(m_handle, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(m_icon));
    ::SendMessageW(m_handle, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(m_icon));
    if (previous)
        ::DestroyIcon(previous);
}

void QWindowsWindow::requestActivateWindow() {
    if (!m_handle || !m_visible || (extendedStyle() & WS_EX_NOACTIVATE))
        return;
    if (m_child)
        ::SetFocus(m_handle);
    else
        ::SetForegroundWindow(m_handle);
}

void QWindowsWindow::setParent(const QPlatformWindow *parent) {
    const auto *platformParent = static_cast<const QWindowsWindow *>(parent);
    m_child = platformParent != nullptr;
    if (!m_handle)
        return;
    // WS_CHILD has to be set before the window gets a parent, and cleared after it loses it.
    if (m_child)
        applyStyle();
    ::SetParent(m_handle, platformParent ? platformParent->handle() : nullptr);
    if (!m_child)
        applyStyle();
    setGeometry(m_geometry);
}

void QWindowsWindow::setTransientParent(const QPlatformWindow *parent) {
    if (!m_handle || m_child)
        return;
    const auto *owner = static_cast<const QWindowsWindow *>(parent);
    ::SetWindowLongPtrW(m_handle, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(owner ? owner->handle() : nullptr));
}

void QWindowsWindow::setFullScreen(bool fullScreen) {
    if (!m_handle || m_child || fullScreen == m_fullScreen)
        return;
    if (fullScreen) {
        ::GetWindowPlacement(m_handle, &m_normalPlacement);
        m_fullScreen = true;
        applyStyle();
        MONITORINFO info{};
        info.cbSize = sizeof info;
        ::GetMonitorInfoW(::MonitorFromWindow(m_handle, MONITOR_DEFAULTTONEAREST), &info);
        const RECT &r = info.rcMonitor;
        ::SetWindowPos(m_handle, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                       SWP_FRAMECHANGED | SWP_NOACTIVATE);
    } else {
        m_fullScreen = false;
        applyStyle();
        WINDOWPLACEMENT placement = m_normalPlacement;
        if (!m_visible)
            placement.showCmd = SW_HIDE;
        ::SetWindowPlacement(m_handle, &placement);
        ::SetWindowPos(m_handle, nullptr, 0, 0, 0, 0,
                       SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    reportGeometry();
}

void QWindowsWindow::setWindowStates(Qt::WindowStates states) {
    m_states = states;
    setFullScreen(states.testFlag(Qt::WindowFullScreen));
    // A hidden window takes its state as it is shown.
    if (!m_handle || !m_visible || m_child)
        return;
    if (states.testFlag(Qt::WindowMinimized))
        ::ShowWindow(m_handle, SW_MINIMIZE);
    else if (states.testFlag(Qt::WindowMaximized) && !m_fullScreen)
        ::ShowWindow(m_handle, SW_MAXIMIZE);
    else if (!m_fullScreen && (::IsIconic(m_handle) || ::IsZoomed(m_handle)))
        ::ShowWindow(m_handle, SW_RESTORE);
}

void QWindowsWindow::setWindowFlags(Qt::WindowFlags flags) {
    m_flags = flags;
    if (!m_handle)
        return;
    applyStyle();
    const HWND order = flags.testFlag(Qt::WindowStaysOnTopHint) || (flags & Qt::WindowType_Mask) == Qt::ToolTip
                           ? HWND_TOPMOST
                           : HWND_NOTOPMOST;
    ::SetWindowPos(m_handle, order, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    setGeometry(m_geometry); // the frame may be another
}

void QWindowsWindow::raise() {
    if (m_handle)
        ::SetWindowPos(m_handle, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void QWindowsWindow::lower() {
    if (m_handle)
        ::SetWindowPos(m_handle, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void QWindowsWindow::setCursor(Qt::CursorShape shape) {
    m_cursor = shape;
    // WM_SETCURSOR only comes when the mouse moves; a pointer that rests over the window changes now.
    POINT at{};
    if (m_handle && ::GetCursorPos(&at) && ::WindowFromPoint(at) == m_handle)
        ::SetCursor(shape == Qt::BlankCursor ? nullptr : ::LoadCursorW(nullptr, cursorResource(shape)));
}

void QWindowsWindow::applyDarkTitleBar(bool dark) {
    if (!m_handle || m_child)
        return;
    const BOOL value = dark ? TRUE : FALSE;
    ::DwmSetWindowAttribute(m_handle, kDarkTitleBar, &value, sizeof value);
}

void QWindowsWindow::handleMouse(UINT message, WPARAM wParam, LPARAM lParam) {
    POINT client{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    const qreal scale = ratio();
    const QPointF local(client.x / scale, client.y / scale);
    POINT screen = client;
    ::ClientToScreen(m_handle, &screen);
    const QPointF global = m_context->toLogical(screen);

    if (!m_trackingLeave) {
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, m_handle, 0};
        m_trackingLeave = ::TrackMouseEvent(&track) != 0;
        QWindowSystemInterface::handleEnterEvent(window(), local, global);
    }

    Qt::MouseButton button = Qt::NoButton;
    QEvent::Type type = QEvent::MouseMove;
    const auto extra = [wParam] { return GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? Qt::BackButton : Qt::ForwardButton; };
    switch (message) {
    case WM_LBUTTONDOWN:
        button = Qt::LeftButton;
        type = QEvent::MouseButtonPress;
        break;
    case WM_LBUTTONDBLCLK:
        button = Qt::LeftButton;
        type = QEvent::MouseButtonDblClick;
        break;
    case WM_LBUTTONUP:
        button = Qt::LeftButton;
        type = QEvent::MouseButtonRelease;
        break;
    case WM_RBUTTONDOWN:
        button = Qt::RightButton;
        type = QEvent::MouseButtonPress;
        break;
    case WM_RBUTTONDBLCLK:
        button = Qt::RightButton;
        type = QEvent::MouseButtonDblClick;
        break;
    case WM_RBUTTONUP:
        button = Qt::RightButton;
        type = QEvent::MouseButtonRelease;
        break;
    case WM_MBUTTONDOWN:
        button = Qt::MiddleButton;
        type = QEvent::MouseButtonPress;
        break;
    case WM_MBUTTONDBLCLK:
        button = Qt::MiddleButton;
        type = QEvent::MouseButtonDblClick;
        break;
    case WM_MBUTTONUP:
        button = Qt::MiddleButton;
        type = QEvent::MouseButtonRelease;
        break;
    case WM_XBUTTONDOWN:
        button = extra();
        type = QEvent::MouseButtonPress;
        break;
    case WM_XBUTTONDBLCLK:
        button = extra();
        type = QEvent::MouseButtonDblClick;
        break;
    case WM_XBUTTONUP:
        button = extra();
        type = QEvent::MouseButtonRelease;
        break;
    default:
        break;
    }
    const Qt::MouseButtons buttons = mouseButtons(GET_KEYSTATE_WPARAM(wParam));
    // The window keeps the mouse while a button is down, so that a drag that leaves it still ends in it.
    if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) {
        ::SetCapture(m_handle);
        const QWindow *focus = QGuiApplication::focusWindow();
        if (m_child && focus != window())
            requestActivateWindow();
    } else if (type == QEvent::MouseButtonRelease && !buttons && ::GetCapture() == m_handle) {
        ::ReleaseCapture();
    }
    QWindowSystemInterface::handleMouseEvent(window(), local, global, buttons, button, type, keyboardModifiers());
}

void QWindowsWindow::handleWheel(UINT message, WPARAM wParam, LPARAM lParam) {
    const POINT screen{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    POINT client = screen;
    ::ScreenToClient(m_handle, &client);
    const qreal scale = ratio();
    const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
    // Windows counts a turn to the right as positive, Qt a turn to the left.
    const QPoint angle = message == WM_MOUSEWHEEL ? QPoint(0, delta) : QPoint(-delta, 0);
    QWindowSystemInterface::handleWheelEvent(window(), QPointF(client.x / scale, client.y / scale),
                                             m_context->toLogical(screen), QPoint(), angle, keyboardModifiers());
}

bool QWindowsWindow::handleKey(UINT message, WPARAM wParam, LPARAM lParam) {
    const bool press = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    const bool extended = (lParam & (1 << 24)) != 0;
    const bool repeat = press && (lParam & (1 << 30)) != 0;
    Qt::KeyboardModifiers modifiers = keyboardModifiers();
    const int key = translateKey(wParam, extended, modifiers);
    if (wParam >= VK_NUMPAD0 && wParam <= VK_DIVIDE)
        modifiers |= Qt::KeypadModifier;

    // The loop has translated the key into characters, which wait in the queue: they are the text of this press.
    QString text;
    if (press) {
        const UINT characters = message == WM_KEYDOWN ? WM_CHAR : WM_SYSCHAR;
        MSG next;
        while (::PeekMessageW(&next, m_handle, characters, characters, PM_REMOVE)) {
            const auto unit = static_cast<char16_t>(next.wParam);
            text.append(QChar(unit));
        }
        // AltGr arrives as Ctrl and Alt: the character it typed is text, not a shortcut.
        const bool altGr = (::GetKeyState(VK_RMENU) & 0x8000) != 0;
        if (altGr && !text.isEmpty() && text.at(0).unicode() >= 0x20)
            modifiers &= ~Qt::KeyboardModifiers(Qt::ControlModifier | Qt::AltModifier);
    }
    const auto scanCode = static_cast<quint32>((lParam >> 16) & 0x1FF);
    return QWindowSystemInterface::handleExtendedKeyEvent(window(), press ? QEvent::KeyPress : QEvent::KeyRelease, key,
                                                          modifiers, scanCode, static_cast<quint32>(wParam), 0, text,
                                                          repeat);
}

// A character that no key press brought: what an input method composed, or one that another program sent.
void QWindowsWindow::handleCharacter(WPARAM wParam) {
    const auto unit = static_cast<wchar_t>(wParam);
    if (IS_HIGH_SURROGATE(unit)) {
        m_highSurrogate = unit;
        return;
    }
    QString text;
    if (IS_LOW_SURROGATE(unit) && m_highSurrogate)
        text.append(QChar(static_cast<char16_t>(m_highSurrogate)));
    m_highSurrogate = 0;
    text.append(QChar(static_cast<char16_t>(unit)));
    QWindowSystemInterface::handleKeyEvent(window(), QEvent::KeyPress, 0, Qt::NoModifier, text);
    QWindowSystemInterface::handleKeyEvent(window(), QEvent::KeyRelease, 0, Qt::NoModifier, text);
}

// A handler can close and delete the window it was told about. After calling one, a branch returns without using
// members, or checks first that the window is still there.
LRESULT QWindowsWindow::handleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    const HWND handle = m_handle;
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint;
        ::BeginPaint(handle, &paint);
        const RECT dirty = paint.rcPaint;
        ::EndPaint(handle, &paint);
        const qreal scale = ratio();
        const int left = static_cast<int>(std::floor(dirty.left / scale));
        const int top = static_cast<int>(std::floor(dirty.top / scale));
        const QRect rect(left, top, static_cast<int>(std::ceil(dirty.right / scale)) - left,
                         static_cast<int>(std::ceil(dirty.bottom / scale)) - top);
        if (!rect.isEmpty())
            QWindowSystemInterface::handleExposeEvent(window(), QRegion(rect));
        return 0;
    }
    case WM_ERASEBKGND:
        return 1; // every pixel comes from the backing store
    case WM_MOVE:
    case WM_SIZE:
        // setGeometry() reports the result itself, once both are done.
        if (!m_inSetGeometry && !(message == WM_SIZE && wParam == SIZE_MINIMIZED))
            reportGeometry();
        return 0;
    case WM_DPICHANGED: {
        const RECT *suggested = reinterpret_cast<const RECT *>(lParam);
        // The monitor, and with it the ratio, has to be the new one before the window takes its new size.
        if (const QWindowsScreen *screen = m_context->screenOf(::MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST)))
            if (screen->screen())
                window()->setScreen(screen->screen());
        ::SetWindowPos(handle, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                       suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
        if (m_context->windowOf(handle))
            ::InvalidateRect(handle, nullptr, FALSE);
        return 0;
    }
    case WM_CLOSE:
        QWindowSystemInterface::handleCloseEvent(window());
        return 0;
    case WM_SETFOCUS:
        QWindowSystemInterface::handleWindowActivated(window());
        return 0;
    case WM_KILLFOCUS:
        // Focus that moves to another of our windows is reported by that one.
        if (!m_context->windowOf(reinterpret_cast<HWND>(wParam)) && QGuiApplication::focusWindow() == window())
            QWindowSystemInterface::handleWindowActivated(nullptr);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            ::SetCursor(m_cursor == Qt::BlankCursor ? nullptr : ::LoadCursorW(nullptr, cursorResource(m_cursor)));
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONDBLCLK:
    case WM_MBUTTONUP:
        handleMouse(message, wParam, lParam);
        return 0;
    case WM_XBUTTONDOWN:
    case WM_XBUTTONDBLCLK:
    case WM_XBUTTONUP:
        handleMouse(message, wParam, lParam);
        return TRUE;
    case WM_MOUSELEAVE:
        m_trackingLeave = false;
        QWindowSystemInterface::handleLeaveEvent(window());
        return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        handleWheel(message, wParam, lParam);
        return 0;
    case WM_KEYDOWN:
    case WM_KEYUP:
        handleKey(message, wParam, lParam);
        return 0;
    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP: {
        // A key that the application does not take goes on to Windows: Alt+F4, Alt+Space.
        const QWindowsContext *context = m_context;
        if (handleKey(message, wParam, lParam) || !context->windowOf(handle))
            return 0;
        break;
    }
    case WM_CHAR:
        handleCharacter(wParam);
        return 0;
    case WM_ENTERSIZEMOVE:
    case WM_ENTERMENULOOP:
        ::SetTimer(handle, kModalLoopTimer, USER_TIMER_MINIMUM, nullptr);
        break;
    case WM_EXITSIZEMOVE:
    case WM_EXITMENULOOP:
        ::KillTimer(handle, kModalLoopTimer);
        break;
    case WM_TIMER:
        if (wParam == kModalLoopTimer) {
            QtPrivate::setMessageDispatchEnabled(false);
            QCoreApplication::processEvents();
            QtPrivate::setMessageDispatchEnabled(true);
            return 0;
        }
        break;
    default:
        break;
    }
    return ::DefWindowProcW(handle, message, wParam, lParam);
}
