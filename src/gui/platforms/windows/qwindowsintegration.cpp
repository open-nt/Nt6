// MIT License - see LICENSE
#include "qwindowsintegration_p.h"

#include "qwindowscontext_p.h"

#include "qpa/qwindowsysteminterface_p.h"

#include <QtGui/qscreen.h>

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr const wchar_t *kSystemClassName = L"NtSystemWindow";

QWindowsContext *g_context = nullptr;

LRESULT CALLBACK windowProcedure(HWND handle, UINT message, WPARAM wParam, LPARAM lParam) {
    auto *window = reinterpret_cast<QWindowsWindow *>(::GetWindowLongPtrW(handle, GWLP_USERDATA));
    return window ? window->handleMessage(message, wParam, lParam) : ::DefWindowProcW(handle, message, wParam, lParam);
}

LRESULT CALLBACK systemProcedure(HWND handle, UINT message, WPARAM wParam, LPARAM lParam) {
    return g_context ? g_context->handleSystemMessage(handle, message, wParam, lParam)
                     : ::DefWindowProcW(handle, message, wParam, lParam);
}

struct Monitor {
    HMONITOR handle;
    MONITORINFOEXW info;
};

BOOL CALLBACK addMonitor(HMONITOR handle, HDC, LPRECT, LPARAM data) {
    Monitor monitor{handle, {}};
    monitor.info.cbSize = sizeof monitor.info;
    if (::GetMonitorInfoW(handle, &monitor.info))
        reinterpret_cast<std::vector<Monitor> *>(data)->push_back(monitor);
    return TRUE;
}

QString fromWide(const wchar_t *text) { return QString::fromUtf16(reinterpret_cast<const char16_t *>(text)); }

} // namespace

const wchar_t *QWindowsContext::windowClassName() { return L"NtWindow"; }

QWindowsContext::QWindowsContext() : m_instance(::GetModuleHandleW(nullptr)) {
    g_context = this;
    // The manifest already asks for it; this covers a program built without the manifest, and fails harmlessly
    // when the awareness is set.
    ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WNDCLASSEXW window{};
    window.cbSize = sizeof window;
    window.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    window.lpfnWndProc = windowProcedure;
    window.hInstance = m_instance;
    window.hIcon = ::LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
    window.lpszClassName = windowClassName();
    ::RegisterClassExW(&window);

    WNDCLASSEXW system{};
    system.cbSize = sizeof system;
    system.lpfnWndProc = systemProcedure;
    system.hInstance = m_instance;
    system.lpszClassName = kSystemClassName;
    ::RegisterClassExW(&system);
    // A top-level window that is never shown: a message-only window would not hear WM_DISPLAYCHANGE and
    // WM_SETTINGCHANGE, which are broadcast.
    m_systemWindow = ::CreateWindowExW(WS_EX_TOOLWINDOW, kSystemClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                       m_instance, nullptr);
    if (m_systemWindow)
        ::AddClipboardFormatListener(m_systemWindow);
}

QWindowsContext::~QWindowsContext() {
    m_clipboard.reset();
    if (m_systemWindow) {
        ::RemoveClipboardFormatListener(m_systemWindow);
        ::DestroyWindow(m_systemWindow);
    }
    g_context = nullptr;
    ::UnregisterClassW(kSystemClassName, m_instance);
    ::UnregisterClassW(windowClassName(), m_instance);
}

void QWindowsContext::updateScreens() {
    std::vector<Monitor> monitors;
    ::EnumDisplayMonitors(nullptr, nullptr, addMonitor, reinterpret_cast<LPARAM>(&monitors));
    // The primary monitor is announced first, which makes it the primary screen of the application.
    std::stable_sort(monitors.begin(), monitors.end(), [](const Monitor &a, const Monitor &b) {
        return (a.info.dwFlags & MONITORINFOF_PRIMARY) > (b.info.dwFlags & MONITORINFOF_PRIMARY);
    });

    std::vector<std::unique_ptr<QWindowsScreen>> old = std::move(m_screens);
    m_screens.clear();
    std::vector<QWindowsScreen *> added;
    std::vector<QWindowsScreen *> changed;
    for (const Monitor &monitor : monitors) {
        const QString name = fromWide(monitor.info.szDevice);
        std::unique_ptr<QWindowsScreen> screen;
        for (auto &candidate : old)
            if (candidate && candidate->m_name == name)
                screen = std::move(candidate);
        const bool isNew = !screen;
        if (isNew)
            screen = std::make_unique<QWindowsScreen>();
        UINT dpiX = 96;
        UINT dpiY = 96;
        if (::GetDpiForMonitor(monitor.handle, MDT_EFFECTIVE_DPI, &dpiX, &dpiY) != S_OK)
            dpiX = 96;
        const qreal ratio = dpiX / 96.0;
        const RECT &r = monitor.info.rcMonitor;
        const RECT &w = monitor.info.rcWork;
        const auto scaled = [ratio](LONG pixels) { return static_cast<int>(std::lround(pixels / ratio)); };
        const QRect geometry(r.left, r.top, scaled(r.right - r.left), scaled(r.bottom - r.top));
        const QRect available(r.left + scaled(w.left - r.left), r.top + scaled(w.top - r.top), scaled(w.right - w.left),
                              scaled(w.bottom - w.top));
        const bool differs = geometry != screen->m_geometry || available != screen->m_available;
        screen->monitor = monitor.handle;
        screen->m_name = name;
        screen->pixels = r;
        screen->m_geometry = geometry;
        screen->m_available = available;
        screen->m_ratio = ratio;
        screen->primary = (monitor.info.dwFlags & MONITORINFOF_PRIMARY) != 0;
        if (const HDC dc = ::CreateDCW(L"DISPLAY", monitor.info.szDevice, nullptr, nullptr)) {
            screen->m_physicalSize = QSizeF(::GetDeviceCaps(dc, HORZSIZE), ::GetDeviceCaps(dc, VERTSIZE));
            ::DeleteDC(dc);
        }
        if (isNew)
            added.push_back(screen.get());
        else if (differs)
            changed.push_back(screen.get());
        m_screens.push_back(std::move(screen));
    }
    for (QWindowsScreen *screen : added)
        QWindowSystemInterface::handleScreenAdded(screen);
    for (QWindowsScreen *screen : changed)
        QWindowSystemInterface::handleScreenGeometryChange(screen);
    for (auto &gone : old)
        if (gone)
            QWindowSystemInterface::handleScreenRemoved(gone.get());
}

QWindowsScreen *QWindowsContext::primaryScreen() const { return m_screens.empty() ? nullptr : m_screens.front().get(); }

QWindowsScreen *QWindowsContext::screenOf(HMONITOR monitor) const {
    for (const auto &screen : m_screens)
        if (screen->monitor == monitor)
            return screen.get();
    return primaryScreen();
}

QWindowsScreen *QWindowsContext::screenFor(const QRect &logical) const {
    QWindowsScreen *best = nullptr;
    long long bestArea = 0;
    for (const auto &screen : m_screens) {
        const QRect common = screen->m_geometry.intersected(logical);
        const long long area =
            common.isEmpty() ? 0 : static_cast<long long>(common.width()) * static_cast<long long>(common.height());
        if (area > bestArea) {
            best = screen.get();
            bestArea = area;
        }
    }
    return best ? best : primaryScreen();
}

QPointF QWindowsContext::toLogical(const POINT &pixel) const {
    const QWindowsScreen *screen = screenOf(::MonitorFromPoint(pixel, MONITOR_DEFAULTTONEAREST));
    if (!screen)
        return QPointF(pixel.x, pixel.y);
    const RECT &r = screen->pixels;
    return QPointF(r.left + (pixel.x - r.left) / screen->m_ratio, r.top + (pixel.y - r.top) / screen->m_ratio);
}

POINT QWindowsContext::toPixels(const QPointF &logical) const {
    const QPoint at = logical.toPoint();
    const QWindowsScreen *screen = screenFor(QRect(at, QSize(1, 1)));
    if (!screen)
        return POINT{at.x(), at.y()};
    const RECT &r = screen->pixels;
    return POINT{static_cast<LONG>(r.left + std::lround((logical.x() - r.left) * screen->m_ratio)),
                 static_cast<LONG>(r.top + std::lround((logical.y() - r.top) * screen->m_ratio))};
}

QWindowsWindow *QWindowsContext::windowOf(HWND handle) const {
    for (QWindowsWindow *window : m_windows)
        if (window->handle() == handle)
            return window;
    return nullptr;
}

void QWindowsContext::remove(QWindowsWindow *window) {
    m_windows.erase(std::remove(m_windows.begin(), m_windows.end(), window), m_windows.end());
}

QPlatformClipboard *QWindowsContext::clipboard() {
    if (!m_clipboard)
        m_clipboard = std::make_unique<QWindowsClipboard>(m_systemWindow);
    return m_clipboard.get();
}

Qt::ColorScheme QWindowsContext::systemColorScheme() {
    DWORD light = 1;
    DWORD size = sizeof light;
    if (::RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                       L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) != ERROR_SUCCESS)
        return Qt::ColorScheme::Unknown;
    return light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark;
}

LRESULT QWindowsContext::handleSystemMessage(HWND handle, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CLIPBOARDUPDATE:
        // Our own changes were announced by setMimeData().
        if (m_clipboard && !m_clipboard->ownsMode(QClipboard::Clipboard))
            QPlatformClipboard::emitChanged(QClipboard::Clipboard);
        return 0;
    case WM_DISPLAYCHANGE:
        updateScreens();
        break;
    case WM_SYSCOLORCHANGE:
        // The colors of a theme, high contrast or not, changed.
        QWindowSystemInterface::handleDesktopSettingsChange();
        break;
    case WM_SETTINGCHANGE:
        if (wParam == SPI_SETHIGHCONTRAST) {
            QWindowSystemInterface::handleDesktopSettingsChange();
        } else if (wParam == SPI_SETWORKAREA) {
            updateScreens();
        } else if (lParam && ::lstrcmpW(reinterpret_cast<LPCWSTR>(lParam), L"ImmersiveColorSet") == 0) {
            const Qt::ColorScheme scheme = systemColorScheme();
            for (QWindowsWindow *window : m_windows)
                window->applyDarkTitleBar(scheme == Qt::ColorScheme::Dark);
            QWindowSystemInterface::handleColorSchemeChange(scheme);
            // The accent changes with the same message.
            QWindowSystemInterface::handleDesktopSettingsChange();
        }
        break;
    default:
        break;
    }
    return ::DefWindowProcW(handle, message, wParam, lParam);
}

QWindowsIntegration::QWindowsIntegration() : m_context(std::make_unique<QWindowsContext>()) {}

QWindowsIntegration::~QWindowsIntegration() = default;

void QWindowsIntegration::initialize() { m_context->updateScreens(); }

QPlatformWindow *QWindowsIntegration::createPlatformWindow(QWindow *window) const {
    return new QWindowsWindow(window, m_context.get());
}

QPlatformBackingStore *QWindowsIntegration::createPlatformBackingStore(QWindow *window) const {
    return new QWindowsBackingStore(window);
}

Qt::ColorScheme QWindowsIntegration::colorScheme() const { return QWindowsContext::systemColorScheme(); }

// The accent that the user chose in Settings, which Windows keeps as ABGR in the registry; invalid if the user has not
// chosen one, as on a new installation, or for a program that runs where there is no desktop.
QColor QWindowsIntegration::accentColor() const {
    DWORD value = 0;
    DWORD size = sizeof value;
    if (::RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD,
                       nullptr, &value, &size) != ERROR_SUCCESS)
        return QColor();
    return QColor(static_cast<int>(value & 0xFF), static_cast<int>((value >> 8) & 0xFF),
                  static_cast<int>((value >> 16) & 0xFF));
}

// The font of Windows 11 for the interface, at the size that its desktop uses: 9 points, which is 12 pixels at 100%.
QString QWindowsIntegration::interfaceFont() const { return QStringLiteral("Segoe UI 9"); }

bool QWindowsIntegration::highContrast() const {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof contrast;
    return ::SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
}

// The colors of the theme, which Windows keeps as the system colors: the same eight in every theme, high contrast or not,
// so they are only asked for while highContrast() is true.
// Settings, Accessibility, Text size: a percentage from 100 to 225 in the registry, which is absent until the user
// has moved the slider.
qreal QWindowsIntegration::textScaleFactor() const {
    DWORD percent = 100;
    DWORD size = sizeof percent;
    if (::RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility", L"TextScaleFactor", RRF_RT_REG_DWORD,
                       nullptr, &percent, &size) != ERROR_SUCCESS ||
        percent < 100 || percent > 400)
        return 1.0;
    return percent / 100.0;
}

// Settings, Personalization, Colors, Transparency effects: a value that is absent until the user has changed it, and
// then means that they are on.
bool QWindowsIntegration::transparencyEnabled() const {
    DWORD on = 1;
    DWORD size = sizeof on;
    if (::RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                       L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &on, &size) != ERROR_SUCCESS)
        return true;
    return on != 0;
}

QHighContrastColors QWindowsIntegration::highContrastColors() const {
    const auto color = [](int index) {
        const DWORD value = ::GetSysColor(index);
        return QColor(GetRValue(value), GetGValue(value), GetBValue(value));
    };
    QHighContrastColors colors;
    colors.window = color(COLOR_WINDOW);
    colors.text = color(COLOR_WINDOWTEXT);
    colors.disabledText = color(COLOR_GRAYTEXT);
    colors.hotlight = color(COLOR_HOTLIGHT);
    colors.highlight = color(COLOR_HIGHLIGHT);
    colors.highlightedText = color(COLOR_HIGHLIGHTTEXT);
    colors.buttonFace = color(COLOR_BTNFACE);
    colors.buttonText = color(COLOR_BTNTEXT);
    return colors;
}

bool QWindowsIntegration::animationsEnabled() const {
    BOOL on = TRUE;
    return !::SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0) || on;
}

QPoint QWindowsIntegration::cursorPosition() const {
    POINT at{};
    return ::GetCursorPos(&at) ? m_context->toLogical(at).toPoint() : QPlatformIntegration::cursorPosition();
}

void QWindowsIntegration::setCursorPosition(const QPoint &pos) {
    const POINT at = m_context->toPixels(QPointF(pos));
    ::SetCursorPos(at.x, at.y);
    QPlatformIntegration::setCursorPosition(pos);
}

QPlatformClipboard *QWindowsIntegration::clipboard() const { return m_context->clipboard(); }
