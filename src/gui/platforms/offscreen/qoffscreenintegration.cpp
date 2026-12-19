// MIT License - see LICENSE
#include "qoffscreenintegration_p.h"

#include <QtGui/qscreen.h>

#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qwindow.h>

#include <atomic>
#include <cstdlib>
#include <map>
#include <mutex>

quintptr QOffscreenWindow::nextId() {
    static std::atomic<quintptr> counter{1};
    return counter.fetch_add(1);
}

QOffscreenScreen::QOffscreenScreen(const QRect &geometry) : m_geometry(geometry) {
    if (const char *env = std::getenv("QT_SCALE_FACTOR")) {
        const double factor = std::atof(env);
        if (factor > 0.0)
            m_ratio = factor;
    }
}

void QOffscreenWindow::setGeometry(const QRect &rect) {
    QPlatformWindow::setGeometry(rect);
    if (m_visible)
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), rect.size())));
}

void QOffscreenWindow::setWindowStates(Qt::WindowStates states) {
    const bool fill = states & (Qt::WindowMaximized | Qt::WindowFullScreen);
    if (fill == m_filling)
        return;
    QScreen *screen = window()->screen();
    if (fill && !screen)
        return;
    if (fill) {
        m_normalGeometry = geometry();
        m_filling = true;
        const QRect target = states.testFlag(Qt::WindowFullScreen) ? screen->geometry() : screen->availableGeometry();
        setGeometry(target);
        QWindowSystemInterface::handleGeometryChange(window(), target);
    } else {
        m_filling = false;
        setGeometry(m_normalGeometry);
        QWindowSystemInterface::handleGeometryChange(window(), m_normalGeometry);
    }
}

Qt::CursorShape QOffscreenWindow::cursorOf(const QWindow *window) {
    const auto *platform = static_cast<const QOffscreenWindow *>(QtPrivate::GuiAccess::platformWindow(window));
    return platform ? platform->m_cursor : Qt::ArrowCursor;
}

void QOffscreenWindow::setVisible(bool visible) {
    m_visible = visible;
    const QRegion region = visible ? QRegion(QRect(QPoint(0, 0), window()->size())) : QRegion();
    QWindowSystemInterface::handleExposeEvent(window(), region);
    if (visible && !window()->flags().testFlag(Qt::WindowDoesNotAcceptFocus))
        QWindowSystemInterface::handleWindowActivated(window());
    else if (!visible && QGuiApplication::focusWindow() == window())
        QWindowSystemInterface::handleWindowActivated(nullptr);
}

namespace {

std::mutex g_storeMutex;

std::map<const QWindow *, QOffscreenBackingStore *> &stores() {
    static auto *map = new std::map<const QWindow *, QOffscreenBackingStore *>;
    return *map;
}

} // namespace

QOffscreenBackingStore::QOffscreenBackingStore(QWindow *window) : QPlatformBackingStore(window) {
    std::lock_guard<std::mutex> lock(g_storeMutex);
    stores()[window] = this;
}

QOffscreenBackingStore::~QOffscreenBackingStore() {
    std::lock_guard<std::mutex> lock(g_storeMutex);
    stores().erase(window());
}

QImage QOffscreenBackingStore::imageOf(const QWindow *window) {
    std::lock_guard<std::mutex> lock(g_storeMutex);
    const auto it = stores().find(window);
    return it == stores().end() ? QImage() : it->second->toImage();
}

void QOffscreenBackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    (void)window;
    (void)region;
    (void)offset;
}

void QOffscreenBackingStore::resize(const QSize &size, const QRegion &staticContents) {
    (void)staticContents;
    const qreal ratio = window()->devicePixelRatio();
    const QSize native(qRound(size.width() * ratio), qRound(size.height() * ratio));
    if (m_image.size() == native && m_image.devicePixelRatio() == ratio)
        return;
    QImage image(native, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::white);
    m_image = image;
}

QRect QOffscreenIntegration::screenGeometryFromOptions(const QString &options) {
    const QRect fallback(0, 0, 800, 600);
    for (const QString &part : options.split(QChar(':'))) {
        if (!part.startsWith(QLatin1String("configfile=")))
            continue;
        QFile file(part.mid(11));
        if (!file.open(QIODevice::ReadOnly))
            return fallback;
        const QJsonArray screens = QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("screens")).toArray();
        if (screens.isEmpty())
            return fallback;
        const QJsonObject screen = screens.at(0).toObject();
        const int width = screen.value(QLatin1String("width")).toInt();
        const int height = screen.value(QLatin1String("height")).toInt();
        if (width <= 0 || height <= 0)
            return fallback;
        return QRect(screen.value(QLatin1String("x")).toInt(), screen.value(QLatin1String("y")).toInt(), width, height);
    }
    return fallback;
}

QOffscreenIntegration::QOffscreenIntegration(const QString &options)
    : m_screen(new QOffscreenScreen(screenGeometryFromOptions(options))) {}

QOffscreenIntegration::~QOffscreenIntegration() { delete m_screen; }

void QOffscreenIntegration::initialize() { QWindowSystemInterface::handleScreenAdded(m_screen); }

QPlatformWindow *QOffscreenIntegration::createPlatformWindow(QWindow *window) const {
    return new QOffscreenWindow(window);
}

QPlatformBackingStore *QOffscreenIntegration::createPlatformBackingStore(QWindow *window) const {
    return new QOffscreenBackingStore(window);
}

// OpenGL without a window system: a display without surfaces (or of the first device), where each window renders
// into a framebuffer object.
QEglNativePlatform QOffscreenIntegration::eglPlatform() const {
    QEglNativePlatform native;
    native.platform = 0x31DD; // EGL_PLATFORM_SURFACELESS_MESA
    return native;
}
