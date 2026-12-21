// MIT License - see LICENSE
//
// QSystemTrayIcon on Windows: an icon in the notification area of the taskbar, through Shell_NotifyIcon(). The shell
// reports clicks on the icon with a message to a window, so all the icons of the program share one hidden window.
// src/widgets/qsystemtrayicon.cpp is the one of Linux, and has the documentation.
#include <QtWidgets/qsystemtrayicon.h>

#include <QtGui/qcursor.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtGui/qpixmap.h>
#include <QtGui/qscreen.h>
#include <QtWidgets/qmenu.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include <windows.h>

#include <shellapi.h>

struct QSystemTrayIconPrivate {
    explicit QSystemTrayIconPrivate(QSystemTrayIcon *trayIcon) : q(trayIcon) {}
    ~QSystemTrayIconPrivate();

    bool add();
    void remove();
    void update(UINT flags);
    void balloon(const QString &title, const QString &text, DWORD flags, HICON icon);
    void handle(UINT event);
    NOTIFYICONDATAW data(UINT flags) const;

    static HWND window();
    static QSystemTrayIconPrivate *find(UINT id);
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

    QSystemTrayIcon *q;
    UINT id = 0;
    HICON icon = nullptr; // what the notification area shows; ours to destroy
    bool added = false;
    bool version4 = false; // the shell took NOTIFYICON_VERSION_4, which changes what its messages hold
};

namespace {

const UINT kTrayMessage = WM_APP + 1;
const wchar_t kWindowClass[] = L"NtSystemTrayIconWindow";

std::vector<QSystemTrayIconPrivate *> &icons() {
    static std::vector<QSystemTrayIconPrivate *> list;
    return list;
}

HWND &sharedWindow() {
    static HWND window = nullptr;
    return window;
}

// The message that the shell sends to every top-level window when the taskbar is made again, after Explorer was
// restarted: the icons are gone then and have to be added again.
UINT taskbarCreatedMessage() {
    static const UINT message = ::RegisterWindowMessageW(L"TaskbarCreated");
    return message;
}

// An icon of Windows with the pixels and the transparency of `image`. The caller destroys it.
HICON createIcon(const QImage &image) {
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    if (argb.isNull())
        return nullptr;
    BITMAPV5HEADER header = {};
    header.bV5Size = sizeof header;
    header.bV5Width = argb.width();
    header.bV5Height = -argb.height(); // from the top down
    header.bV5Planes = 1;
    header.bV5BitCount = 32;
    header.bV5Compression = BI_BITFIELDS;
    header.bV5RedMask = 0x00ff0000;
    header.bV5GreenMask = 0x0000ff00;
    header.bV5BlueMask = 0x000000ff;
    header.bV5AlphaMask = 0xff000000;
    void *bits = nullptr;
    const HBITMAP color =
        ::CreateDIBSection(nullptr, reinterpret_cast<const BITMAPINFO *>(&header), DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color)
        return nullptr;
    const std::size_t stride = static_cast<std::size_t>(argb.width()) * 4;
    for (int y = 0; y < argb.height(); ++y)
        std::memcpy(static_cast<unsigned char *>(bits) + static_cast<std::size_t>(y) * stride, argb.constScanLine(y),
                    stride);
    // The alpha of the color bitmap decides what shows; the mask only has to be there.
    // All zero: where Windows draws the icon with the mask and not the alpha, a bit that is set shows the color
    // inverted over what is behind. A bitmap made without bits has whatever was in memory. Rows are 16-bit aligned.
    const std::vector<uchar> clear(static_cast<std::size_t>((argb.width() + 15) / 16 * 2) *
                                   static_cast<std::size_t>(argb.height()));
    const HBITMAP mask = ::CreateBitmap(argb.width(), argb.height(), 1, 1, clear.data());
    ICONINFO info = {};
    info.fIcon = TRUE;
    info.hbmColor = color;
    info.hbmMask = mask;
    const HICON icon = ::CreateIconIndirect(&info);
    ::DeleteObject(color);
    ::DeleteObject(mask);
    return icon;
}

HICON createIcon(const QIcon &icon, int width, int height) {
    return icon.isNull() ? nullptr : createIcon(icon.pixmap(QSize(width, height)).toImage());
}

// Copies `text` into a field of a NOTIFYICONDATA, cut to the size of the field.
template <std::size_t N> void copyText(wchar_t (&target)[N], const QString &text) {
    const std::size_t length = std::min(static_cast<std::size_t>(text.size()), N - 1);
    std::memcpy(target, text.utf16(), length * sizeof(wchar_t));
    target[length] = L'\0';
}

// A rectangle of pixels of the desktop in the coordinates of the application: the origin of a monitor stays where
// it is and distances on it are divided by its scale factor, as the windows platform lays the screens out.
QRect toLogical(const RECT &pixels) {
    MONITORINFO info = {};
    info.cbSize = sizeof info;
    const HMONITOR monitor = ::MonitorFromRect(&pixels, MONITOR_DEFAULTTONEAREST);
    qreal ratio = 1;
    QPoint origin;
    if (monitor && ::GetMonitorInfoW(monitor, &info)) {
        origin = QPoint(info.rcMonitor.left, info.rcMonitor.top);
        for (const QScreen *screen : QGuiApplication::screens()) {
            if (screen->geometry().topLeft() == origin) {
                ratio = screen->devicePixelRatio();
                break;
            }
        }
    }
    if (ratio <= 0)
        ratio = 1;
    const auto scale = [ratio](long value) { return qRound(qreal(value) / ratio); };
    return QRect(origin.x() + scale(pixels.left - origin.x()), origin.y() + scale(pixels.top - origin.y()),
                 scale(pixels.right - pixels.left), scale(pixels.bottom - pixels.top));
}

} // namespace

QSystemTrayIconPrivate::~QSystemTrayIconPrivate() {
    remove();
    auto &list = icons();
    list.erase(std::remove(list.begin(), list.end(), this), list.end());
    // The window goes with the last icon, and is made again for the next one.
    if (list.empty() && sharedWindow()) {
        ::DestroyWindow(sharedWindow());
        sharedWindow() = nullptr;
    }
}

// The window that the shell sends the messages of the icons to. It is an ordinary top-level window that is never
// shown, not a message-only window, because those do not get the "TaskbarCreated" broadcast.
HWND QSystemTrayIconPrivate::window() {
    HWND &window = sharedWindow();
    if (window)
        return window;
    const HINSTANCE instance = ::GetModuleHandleW(nullptr);
    static bool registered = false;
    if (!registered) {
        WNDCLASSW windowClass = {};
        windowClass.lpfnWndProc = &QSystemTrayIconPrivate::procedure;
        windowClass.hInstance = instance;
        windowClass.lpszClassName = kWindowClass;
        registered = ::RegisterClassW(&windowClass) != 0;
    }
    taskbarCreatedMessage();
    window = ::CreateWindowExW(WS_EX_TOOLWINDOW, kWindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance,
                               nullptr);
    return window;
}

QSystemTrayIconPrivate *QSystemTrayIconPrivate::find(UINT id) {
    for (QSystemTrayIconPrivate *icon : icons())
        if (icon->id == id)
            return icon;
    return nullptr;
}

LRESULT CALLBACK QSystemTrayIconPrivate::procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == kTrayMessage) {
        // Version 4 puts the event and the identifier of the icon in lParam; before it, lParam is the event and
        // wParam the identifier.
        QSystemTrayIconPrivate *byNew = find(HIWORD(lParam));
        if (byNew && byNew->version4)
            byNew->handle(LOWORD(lParam));
        else if (QSystemTrayIconPrivate *byOld = find(static_cast<UINT>(wParam)); byOld && !byOld->version4)
            byOld->handle(static_cast<UINT>(lParam));
        return 0;
    }
    if (message == taskbarCreatedMessage() && message != 0) {
        const std::vector<QSystemTrayIconPrivate *> list = icons();
        for (QSystemTrayIconPrivate *icon : list) {
            if (icon->added) {
                icon->added = false;
                icon->add();
            }
        }
        return 0;
    }
    if (message == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) {
        // The user went to another program while a context menu was open: the menu closes, as a menu of Windows
        // does. Activation that moves to a window of this program, such as the menu itself, is not that.
        DWORD process = 0;
        if (lParam)
            ::GetWindowThreadProcessId(reinterpret_cast<HWND>(lParam), &process);
        if (process != ::GetCurrentProcessId()) {
            const std::vector<QSystemTrayIconPrivate *> list = icons();
            for (QSystemTrayIconPrivate *icon : list)
                if (icon->q->m_menu && icon->q->m_menu->isVisible())
                    icon->q->m_menu->close();
        }
    }
    return ::DefWindowProcW(window, message, wParam, lParam);
}

void QSystemTrayIconPrivate::handle(UINT event) {
    switch (event) {
    case NIN_SELECT:    // a click, as version 4 reports it
    case NIN_KEYSELECT: // Enter or the space bar on the icon
        emit q->activated(QSystemTrayIcon::Trigger);
        break;
    case WM_LBUTTONUP:
        if (!version4) // version 4 sends NIN_SELECT as well
            emit q->activated(QSystemTrayIcon::Trigger);
        break;
    case WM_LBUTTONDBLCLK:
        emit q->activated(QSystemTrayIcon::DoubleClick);
        break;
    case WM_MBUTTONUP:
        emit q->activated(QSystemTrayIcon::MiddleClick);
        break;
    case WM_RBUTTONUP:
        if (version4) // version 4 sends WM_CONTEXTMENU as well, also for the keyboard
            break;
        Q_FALLTHROUGH();
    case WM_CONTEXTMENU: {
        // activated() may delete the icon.
        const QPointer<QSystemTrayIcon> guard(q);
        emit q->activated(QSystemTrayIcon::Context);
        if (guard && q->m_menu) {
            // Windows only lets a menu take the keyboard, and tells us when the user clicks elsewhere, if the
            // program that opens it is in the foreground.
            ::SetForegroundWindow(window());
            q->m_menu->popup(QCursor::pos());
        }
        break;
    }
    case NIN_BALLOONUSERCLICK:
        emit q->messageClicked();
        break;
    default:
        break;
    }
}

NOTIFYICONDATAW QSystemTrayIconPrivate::data(UINT flags) const {
    NOTIFYICONDATAW data = {};
    data.cbSize = sizeof data;
    data.hWnd = window();
    data.uID = id;
    data.uFlags = flags;
    data.uCallbackMessage = kTrayMessage;
    data.hIcon = icon;
    copyText(data.szTip, q->m_toolTip);
    return data;
}

bool QSystemTrayIconPrivate::add() {
    if (added)
        return true;
    if (!id) {
        static UINT nextId = 0;
        id = ++nextId;
        icons().push_back(this);
    }
    if (!window())
        return false;
    if (!icon)
        icon = createIcon(q->m_icon, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON));
    // NIF_SHOWTIP: with version 4 the shell leaves the tool tip to the program unless it is asked to show it.
    NOTIFYICONDATAW add = data(NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP);
    if (!::Shell_NotifyIconW(NIM_ADD, &add)) {
        // An icon that an earlier run of the taskbar still has under this identifier.
        ::Shell_NotifyIconW(NIM_DELETE, &add);
        if (!::Shell_NotifyIconW(NIM_ADD, &add))
            return false;
    }
    add.uVersion = NOTIFYICON_VERSION_4;
    version4 = ::Shell_NotifyIconW(NIM_SETVERSION, &add) != FALSE;
    added = true;
    return true;
}

void QSystemTrayIconPrivate::remove() {
    if (added) {
        NOTIFYICONDATAW gone = data(0);
        ::Shell_NotifyIconW(NIM_DELETE, &gone);
        added = false;
    }
    if (icon) {
        ::DestroyIcon(icon);
        icon = nullptr;
    }
}

void QSystemTrayIconPrivate::update(UINT flags) {
    if (!added)
        return;
    NOTIFYICONDATAW changed = data(flags | NIF_SHOWTIP);
    ::Shell_NotifyIconW(NIM_MODIFY, &changed);
}

void QSystemTrayIconPrivate::balloon(const QString &title, const QString &text, DWORD flags, HICON balloonIcon) {
    if (!added)
        return;
    NOTIFYICONDATAW message = data(NIF_INFO | NIF_SHOWTIP);
    copyText(message.szInfoTitle, title);
    // An empty text takes the notification away, so a message with only a title gets a space.
    copyText(message.szInfo, text.isEmpty() && !title.isEmpty() ? QStringLiteral(" ") : text);
    message.dwInfoFlags = flags;
    message.hBalloonIcon = balloonIcon;
    ::Shell_NotifyIconW(NIM_MODIFY, &message);
}

QSystemTrayIcon::QSystemTrayIcon(QObject *parent)
    : QObject(parent), d(std::make_unique<QSystemTrayIconPrivate>(this)) {}

QSystemTrayIcon::QSystemTrayIcon(const QIcon &icon, QObject *parent) : QSystemTrayIcon(parent) { m_icon = icon; }

QSystemTrayIcon::~QSystemTrayIcon() = default;

void QSystemTrayIcon::setContextMenu(QMenu *menu) { m_menu = menu; }

QMenu *QSystemTrayIcon::contextMenu() const { return m_menu.data(); }

void QSystemTrayIcon::setIcon(const QIcon &icon) {
    m_icon = icon;
    const HICON previous = d->icon;
    d->icon = d->added ? createIcon(icon, ::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON)) : nullptr;
    d->update(NIF_ICON);
    if (previous)
        ::DestroyIcon(previous);
}

void QSystemTrayIcon::setToolTip(const QString &tip) {
    m_toolTip = tip;
    d->update(NIF_TIP);
}

// Where the icon is on the screen; an empty rectangle while it is hidden, or in the overflow of the taskbar.
QRect QSystemTrayIcon::geometry() const {
    if (!d->added)
        return QRect();
    NOTIFYICONIDENTIFIER identifier = {};
    identifier.cbSize = sizeof identifier;
    identifier.hWnd = QSystemTrayIconPrivate::window();
    identifier.uID = d->id;
    RECT pixels = {};
    if (FAILED(::Shell_NotifyIconGetRect(&identifier, &pixels)))
        return QRect();
    return toLogical(pixels);
}

void QSystemTrayIcon::setVisible(bool visible) {
    if (visible == m_visible)
        return;
    if (visible) {
        if (m_icon.isNull())
            qWarning("QSystemTrayIcon::setVisible: No Icon set");
        // Without a taskbar the icon is added when one starts ("TaskbarCreated").
        if (!d->add())
            d->added = true;
    } else {
        d->remove();
    }
    m_visible = visible;
}

// True if there is a taskbar, which is the window of Explorer that holds the notification area.
bool QSystemTrayIcon::isSystemTrayAvailable() { return ::FindWindowW(L"Shell_TrayWnd", nullptr) != nullptr; }

bool QSystemTrayIcon::supportsMessages() { return true; }

// Shows the message as a notification of Windows that belongs to the icon, so the icon has to be visible. Windows
// decides how long it stays: `msecs` is not used.
void QSystemTrayIcon::showMessage(const QString &title, const QString &msg, QSystemTrayIcon::MessageIcon icon, int) {
    DWORD flags = NIIF_NONE;
    if (icon == Information)
        flags = NIIF_INFO;
    else if (icon == Warning)
        flags = NIIF_WARNING;
    else if (icon == Critical)
        flags = NIIF_ERROR;
    d->balloon(title, msg, flags, nullptr);
}

void QSystemTrayIcon::showMessage(const QString &title, const QString &msg, const QIcon &icon, int) {
    if (icon.isNull()) {
        d->balloon(title, msg, NIIF_NONE, nullptr);
        return;
    }
    const HICON large = createIcon(icon, ::GetSystemMetrics(SM_CXICON), ::GetSystemMetrics(SM_CYICON));
    d->balloon(title, msg, large ? NIIF_USER | NIIF_LARGE_ICON : NIIF_NONE, large);
    // The shell has copied the icon by the time Shell_NotifyIcon() returns.
    if (large)
        ::DestroyIcon(large);
}

// These two belong to the tray icon of Linux, which sends its messages over D-Bus.
void QSystemTrayIcon::notify(const QString &, const QString &, const QString &, int) {}

void QSystemTrayIcon::notificationAction(uint, const QString &) {}

#include "moc_qsystemtrayicon.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
