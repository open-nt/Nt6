// MIT License - see LICENSE
#include "qfbintegration_p.h"

#include "platforms/evdev/qevdevinput_p.h"
#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qthread.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainter.h>
#include <QtGui/qwindow.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

namespace {

quintptr nextWindowId() {
    static std::atomic<quintptr> counter{1};
    return counter.fetch_add(1);
}

bool isPopup(const QWindow *window) { return window->type() == Qt::Popup || window->type() == Qt::ToolTip; }

// The arrow of the cursor that the screen shows for a mouse, 12 by 19 pixels: '#' is the outline, '.' the fill.
const char *const cursorShape[] = {
    "#           ", "##          ", "#.#         ", "#..#        ", "#...#       ", "#....#      ", "#.....#     ",
    "#......#    ", "#.......#   ", "#........#  ", "#.........# ", "#......#####", "#...#..#    ", "#..# #..#   ",
    "#.#  #..#   ", "##    #..#  ", "#     #..#  ", "       #..# ", "       ###  ",
};
constexpr int cursorWidth = 12;
constexpr int cursorHeight = 19;

} // namespace

// ------------------------------------------------------------------------------------------------------------ screen

QSizeF QFbScreen::physicalSize() const {
    if (m_physical.width() > 0 && m_physical.height() > 0)
        return m_physical;
    return QSizeF(m_geometry.width() * 25.4 / 100.0, m_geometry.height() * 25.4 / 100.0);
}

// The logical density stays at 96 dots per inch, as with Qt's default of no high-DPI scaling on these platforms.
qreal QFbScreen::logicalDpiX() const { return 96.0; }
qreal QFbScreen::logicalDpiY() const { return 96.0; }

// ------------------------------------------------------------------------------------------------------------ window

QFbWindow::QFbWindow(QWindow *window, QFbIntegration *integration)
    : QPlatformWindow(window), m_integration(integration), m_id(nextWindowId()) {
    m_integration->addWindow(this);
}

QFbWindow::~QFbWindow() { m_integration->removeWindow(this); }

bool QFbWindow::isShown() const {
    for (const QFbWindow *w = this; w; w = w->m_parent)
        if (!w->m_visible)
            return false;
    return true;
}

QRect QFbWindow::screenGeometry() const {
    QRect r = geometry();
    for (const QFbWindow *p = m_parent; p; p = p->m_parent)
        r.translate(p->geometry().topLeft());
    return r;
}

void QFbWindow::setGeometry(const QRect &rect) {
    const QRect before = isShown() ? screenGeometry() : QRect();
    QPlatformWindow::setGeometry(rect);
    if (m_visible) {
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), rect.size())));
        m_integration->scheduleCompose(QRegion(before).united(screenGeometry()));
    }
}

void QFbWindow::setVisible(bool visible) {
    if (visible == m_visible)
        return;
    m_visible = visible;
    if (visible) {
        // On eglfs, the first top-level window takes the whole screen, as in Qt.
        if (!m_parent && !isPopup(window()) && m_integration->firstWindowFillsScreen() &&
            !m_integration->fillingWindow()) {
            m_integration->setFillingWindow(this);
            m_filling = true;
            const QRect target = m_integration->screen()->geometry();
            if (geometry() != target) {
                QPlatformWindow::setGeometry(target);
                QWindowSystemInterface::handleGeometryChange(window(), target);
            }
        }
        if (!m_parent)
            m_integration->raise(this);
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), geometry().size())));
        if (!m_parent && !isPopup(window()) && !window()->flags().testFlag(Qt::WindowDoesNotAcceptFocus))
            QWindowSystemInterface::handleWindowActivated(window());
    } else {
        QWindowSystemInterface::handleExposeEvent(window(), QRegion());
        if (QGuiApplication::focusWindow() == window()) {
            // The focus goes to the topmost window that is left, as a window manager would give it.
            QWindowSystemInterface::handleWindowActivated(nullptr);
        }
    }
    m_integration->scheduleCompose(screenGeometry());
}

void QFbWindow::requestActivateWindow() {
    if (m_visible)
        QWindowSystemInterface::handleWindowActivated(window());
}

void QFbWindow::setParent(const QPlatformWindow *parent) {
    m_parent = static_cast<const QFbWindow *>(parent);
    m_integration->scheduleCompose();
}

void QFbWindow::setWindowStates(Qt::WindowStates states) {
    const bool fill = states & (Qt::WindowMaximized | Qt::WindowFullScreen);
    if (fill == m_filling || m_integration->fillingWindow() == this)
        return;
    if (fill)
        m_normalGeometry = geometry();
    m_filling = fill;
    const QRect target = fill ? m_integration->screen()->geometry() : m_normalGeometry;
    setGeometry(target);
    QWindowSystemInterface::handleGeometryChange(window(), target);
}

void QFbWindow::fitScreen() {
    if (!m_filling)
        return;
    const QRect target = m_integration->screen()->geometry();
    setGeometry(target);
    QWindowSystemInterface::handleGeometryChange(window(), target);
}

void QFbWindow::raise() { m_integration->raise(this); }
void QFbWindow::lower() { m_integration->lower(this); }

// ----------------------------------------------------------------------------------------------------- backing store

QFbBackingStore::QFbBackingStore(QWindow *window, QFbIntegration *integration)
    : QPlatformBackingStore(window), m_integration(integration) {
    m_integration->addBackingStore(this);
}

QFbBackingStore::~QFbBackingStore() { m_integration->removeBackingStore(this); }

void QFbBackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    (void)offset;
    const auto *platform = static_cast<const QFbWindow *>(QtPrivate::GuiAccess::platformWindow(window));
    if (!platform)
        return;
    m_integration->scheduleCompose(region.translated(platform->screenGeometry().topLeft()));
}

void QFbBackingStore::resize(const QSize &size, const QRegion &staticContents) {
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

// ------------------------------------------------------------------------------------------------------- integration

QFbIntegration::QFbIntegration() = default;

QFbIntegration::~QFbIntegration() {
    m_input.reset();
    delete m_composeTimer;
}

bool QFbIntegration::envFlag(const char *name) {
    const char *value = std::getenv(name);
    return value && *value && std::strcmp(value, "0") != 0;
}

void QFbIntegration::setScreen(std::unique_ptr<QFbScreen> screen) {
    m_screen = std::move(screen);
    m_frame = QImage(m_screen->geometry().size(), QImage::Format_ARGB32_Premultiplied);
    m_frame.fill(Qt::black);
    m_cursorPos = QPointF(m_screen->geometry().center());
}

void QFbIntegration::initialize() {
    QWindowSystemInterface::handleScreenAdded(m_screen.get());
    m_composeTimer = new QTimer;
    m_composeTimer->setSingleShot(true);
    QObject::connect(m_composeTimer, &QTimer::timeout, [this] { composeNow(); });
    const QByteArray key = QByteArray(platformKey()).toUpper();
    // QT_QPA_FB_HIDECURSOR for linuxfb and QT_QPA_EGLFS_HIDECURSOR for eglfs.
    const QByteArray prefix = key == "LINUXFB" ? QByteArray("QT_QPA_FB") : "QT_QPA_" + key;
    m_hideCursor = envFlag((prefix + "_HIDECURSOR").constData());
    // QT_QPA_FB_DISABLE_INPUT for linuxfb and QT_QPA_EGLFS_DISABLE_INPUT for eglfs, as in Qt: the application then
    // reads its input devices itself, or gets its input another way.
    if (!envFlag((prefix + "_DISABLE_INPUT").constData()))
        m_input = std::make_unique<QtEvdevPrivate::InputManager>(this);
    scheduleCompose();
}

QPlatformWindow *QFbIntegration::createPlatformWindow(QWindow *window) const {
    return const_cast<QFbIntegration *>(this)->createFbWindow(window);
}

QFbWindow *QFbIntegration::createFbWindow(QWindow *window) { return new QFbWindow(window, this); }

QPlatformBackingStore *QFbIntegration::createPlatformBackingStore(QWindow *window) const {
    return new QFbBackingStore(window, const_cast<QFbIntegration *>(this));
}

// OpenGL without window surfaces: a display without a window system (Mesa's surfaceless platform, or the first EGL
// device), where each window renders into a framebuffer object whose frames are composed with the other windows.
QEglNativePlatform QFbIntegration::eglPlatform() const {
    QEglNativePlatform native;
    native.platform = 0x31DD; // EGL_PLATFORM_SURFACELESS_MESA
    return native;
}

void QFbIntegration::presentOpenGLFrame(QWindow *window, const QImage &frame) {
    QCoreApplication *app = QCoreApplication::instance();
    if (app && QThread::currentThread() != app->thread()) {
        // A render thread: the windows and the frame belong to the thread of the application object.
        QTimer::singleShot(0, window, [this, window, frame] { presentOpenGLFrame(window, frame); });
        return;
    }
    m_openGLFrames[window] = frame;
    const auto *platform = static_cast<const QFbWindow *>(QtPrivate::GuiAccess::platformWindow(window));
    if (platform && platform->isShown())
        scheduleCompose(platform->screenGeometry());
}

void QFbIntegration::setCursorPosition(const QPoint &pos) {
    if (!m_screen)
        return;
    const QRect screen = m_screen->geometry();
    const QPointF clamped(std::clamp(pos.x(), screen.left(), screen.right()),
                          std::clamp(pos.y(), screen.top(), screen.bottom()));
    mouseMoved(clamped, m_buttons, QGuiApplication::keyboardModifiers());
}

void QFbIntegration::addWindow(QFbWindow *window) { m_windows.push_back(window); }

void QFbIntegration::removeWindow(QFbWindow *window) {
    const QRect area = window->isShown() ? window->screenGeometry() : QRect();
    m_windows.erase(std::remove(m_windows.begin(), m_windows.end(), window), m_windows.end());
    m_openGLFrames.erase(window->window());
    if (m_grab == window)
        m_grab = nullptr;
    if (m_hover == window)
        m_hover = nullptr;
    if (m_touchWindow == window)
        m_touchWindow = nullptr;
    if (m_fillingWindow == window)
        m_fillingWindow = nullptr;
    if (!area.isEmpty())
        scheduleCompose(area);
}

// The windows that stay on top (Qt::WindowStaysOnTopHint), as an on-screen keyboard does, are kept above the others.
static void keepOnTop(std::vector<QFbWindow *> &windows) {
    std::stable_partition(windows.begin(), windows.end(),
                          [](const QFbWindow *w) { return !w->window()->flags().testFlag(Qt::WindowStaysOnTopHint); });
}

void QFbIntegration::raise(QFbWindow *window) {
    auto it = std::find(m_windows.begin(), m_windows.end(), window);
    if (it == m_windows.end() || it + 1 == m_windows.end())
        return;
    m_windows.erase(it);
    m_windows.push_back(window);
    keepOnTop(m_windows);
    if (window->isShown())
        scheduleCompose(window->screenGeometry());
}

void QFbIntegration::lower(QFbWindow *window) {
    auto it = std::find(m_windows.begin(), m_windows.end(), window);
    if (it == m_windows.end() || it == m_windows.begin())
        return;
    m_windows.erase(it);
    m_windows.insert(m_windows.begin(), window);
    keepOnTop(m_windows);
    if (window->isShown())
        scheduleCompose(window->screenGeometry());
}

void QFbIntegration::addBackingStore(QFbBackingStore *store) { m_stores.push_back(store); }

void QFbIntegration::removeBackingStore(QFbBackingStore *store) {
    m_stores.erase(std::remove(m_stores.begin(), m_stores.end(), store), m_stores.end());
}

void QFbIntegration::scheduleCompose(const QRegion &region) {
    if (!m_screen)
        return;
    const QRect screen = m_screen->geometry();
    m_dirty += region.isEmpty() ? QRegion(screen) : region.intersected(screen);
    if (m_composeTimer && !m_composeTimer->isActive())
        m_composeTimer->start(0);
}

void QFbIntegration::composeNow() {
    if (m_composing || !m_screen || m_dirty.isEmpty())
        return;
    m_composing = true;
    if (m_composeTimer)
        m_composeTimer->stop();
    const QRegion extra = aboutToCompose();
    if (!extra.isEmpty())
        m_dirty += extra.intersected(m_screen->geometry());
    const QRegion dirty = m_dirty;
    m_dirty = QRegion();

    // Each top-level window, the lowest first, followed by the windows inside it.
    std::vector<const QFbWindow *> order;
    for (const QFbWindow *w : m_windows) {
        if (w->parentWindow())
            continue;
        const std::size_t first = order.size();
        order.push_back(w);
        for (std::size_t i = first; i < order.size(); ++i)
            for (const QFbWindow *c : m_windows)
                if (c->parentWindow() == order[i])
                    order.push_back(c);
    }

    {
        QPainter painter(&m_frame);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        for (const QRect &r : dirty.rects())
            painter.fillRect(r, Qt::black);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        for (const QFbWindow *w : order) {
            if (!w->isShown())
                continue;
            const QImage *image = nullptr;
            const auto gl = m_openGLFrames.find(w->window());
            if (gl != m_openGLFrames.end()) {
                image = &gl->second;
            } else {
                for (const QFbBackingStore *s : m_stores)
                    if (s->window() == w->window())
                        image = &s->image();
            }
            if (!image || image->isNull())
                continue;
            const QRect g = w->screenGeometry();
            const qreal ratio = image->devicePixelRatio() > 0 ? image->devicePixelRatio() : 1.0;
            for (const QRect &r : dirty.rects()) {
                const QRect target = r.intersected(g);
                if (target.isEmpty())
                    continue;
                const QRect inWindow = target.translated(-g.topLeft());
                const QRect source(qRound(inWindow.x() * ratio), qRound(inWindow.y() * ratio),
                                   qRound(inWindow.width() * ratio), qRound(inWindow.height() * ratio));
                QImage part = image->copy(source.intersected(image->rect()));
                if (part.isNull())
                    continue;
                part.setDevicePixelRatio(1.0);
                painter.drawImage(QRect(target.topLeft(), part.size() / ratio), part);
            }
        }
    }
    for (const QRect &r : dirty.rects())
        drawCursor(m_frame, r);
    if (!screenTaken())
        present(m_frame, dirty);
    m_composing = false;
}

const QFbWindow *QFbIntegration::topWindow() const {
    for (auto it = m_windows.rbegin(); it != m_windows.rend(); ++it)
        if (!(*it)->parentWindow() && (*it)->isVisible())
            return *it;
    return nullptr;
}

QRect QFbIntegration::cursorRect(const QPointF &pos) const {
    return QRect(pos.toPoint(), QSize(cursorWidth, cursorHeight));
}

QImage QFbIntegration::cursorImage() {
    QImage image(cursorWidth, cursorHeight, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    for (int y = 0; y < cursorHeight; ++y)
        for (int x = 0; x < cursorWidth; ++x) {
            const char c = cursorShape[y][x];
            if (c == '#')
                image.setPixel(x, y, 0xff000000u);
            else if (c == '.')
                image.setPixel(x, y, 0xffffffffu);
        }
    return image;
}

void QFbIntegration::drawCursor(QImage &frame, const QRect &clip) const {
    if (!m_mousePresent || m_hideCursor || m_hardwareCursor)
        return;
    const QPoint at = m_cursorPos.toPoint();
    const QRect area = cursorRect(m_cursorPos).intersected(clip).intersected(frame.rect());
    for (int y = area.top(); y <= area.bottom(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(frame.scanLine(y)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        const char *row = cursorShape[y - at.y()];
        for (int x = area.left(); x <= area.right(); ++x) {
            const char c = row[x - at.x()];
            if (c == '#')
                line[x] = 0xff000000u;
            else if (c == '.')
                line[x] = 0xffffffffu;
        }
    }
}

void QFbIntegration::setMousePresent(bool present) {
    if (present == m_mousePresent)
        return;
    m_mousePresent = present;
    m_hardwareCursor = updateHardwareCursor(m_cursorPos, present && !m_hideCursor);
    scheduleCompose(cursorRect(m_cursorPos));
}

QFbWindow *QFbIntegration::windowAt(const QPoint &pos) const {
    for (auto it = m_windows.rbegin(); it != m_windows.rend(); ++it) {
        QFbWindow *w = *it;
        if (w->parentWindow() || !w->isVisible() || !w->screenGeometry().contains(pos))
            continue;
        if (w->window()->flags().testFlag(Qt::WindowTransparentForInput))
            continue;
        // The innermost visible child under the point.
        QFbWindow *found = w;
        for (bool deeper = true; deeper;) {
            deeper = false;
            for (auto c = m_windows.rbegin(); c != m_windows.rend(); ++c)
                if ((*c)->parentWindow() == found && (*c)->isVisible() && (*c)->screenGeometry().contains(pos)) {
                    found = *c;
                    deeper = true;
                    break;
                }
        }
        return found;
    }
    return nullptr;
}

QFbWindow *QFbIntegration::topLevelOf(QFbWindow *window) const {
    QFbWindow *top = window;
    while (top && top->parentWindow())
        top = const_cast<QFbWindow *>(top->parentWindow());
    return top;
}

// A press on a window that is not a popup raises it and gives it the focus, as a window manager would.
void QFbIntegration::activateFromInput(QFbWindow *window) {
    QFbWindow *top = topLevelOf(window);
    if (!top || isPopup(top->window()))
        return;
    raise(top);
    if (QGuiApplication::focusWindow() != top->window() &&
        !top->window()->flags().testFlag(Qt::WindowDoesNotAcceptFocus))
        QWindowSystemInterface::handleWindowActivated(top->window());
}

void QFbIntegration::mouseMoved(const QPointF &global, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers) {
    const QPointF previous = m_cursorPos;
    m_cursorPos = global;
    m_buttons = buttons;
    QtPrivate::GuiAccess::setCursorPosition(global.toPoint());
    if (m_hardwareCursor)
        updateHardwareCursor(global, true);
    else if (m_mousePresent && !m_hideCursor)
        scheduleCompose(QRegion(cursorRect(previous)).united(cursorRect(global)));
    QFbWindow *under = windowAt(global.toPoint());
    if (!m_grab && under != m_hover) {
        if (m_hover)
            QWindowSystemInterface::handleLeaveEvent(m_hover->window());
        m_hover = under;
        if (m_hover)
            QWindowSystemInterface::handleEnterEvent(m_hover->window(),
                                                     global - QPointF(m_hover->screenGeometry().topLeft()), global);
    }
    QFbWindow *target = m_grab ? m_grab : under;
    if (target)
        QWindowSystemInterface::handleMouseEvent(target->window(), global - QPointF(target->screenGeometry().topLeft()),
                                                 global, buttons, Qt::NoButton, QEvent::MouseMove, modifiers);
}

void QFbIntegration::mouseButton(const QPointF &global, Qt::MouseButtons buttons, Qt::MouseButton button, bool pressed,
                                 Qt::KeyboardModifiers modifiers) {
    m_buttons = buttons;
    QFbWindow *target = m_grab;
    if (pressed && !target) {
        target = windowAt(global.toPoint());
        m_grab = target;
        if (target)
            activateFromInput(target);
    }
    if (target) {
        QWindowSystemInterface::handleMouseEvent(
            target->window(), global - QPointF(target->screenGeometry().topLeft()), global, buttons, button,
            pressed ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, modifiers);
    }
    if (!pressed && !buttons)
        m_grab = nullptr;
}

void QFbIntegration::wheel(const QPointF &global, const QPoint &pixelDelta, const QPoint &angleDelta,
                           Qt::KeyboardModifiers modifiers) {
    QFbWindow *target = m_grab ? m_grab : windowAt(global.toPoint());
    if (target)
        QWindowSystemInterface::handleWheelEvent(target->window(), global - QPointF(target->screenGeometry().topLeft()),
                                                 global, pixelDelta, angleDelta, modifiers);
}

void QFbIntegration::touch(const QList<QFbTouchPoint> &points, Qt::KeyboardModifiers modifiers) {
    if (points.isEmpty())
        return;
    if (!m_touchWindow) {
        // A new sequence goes to the window under its first finger, and stays with it until every finger is up.
        const QFbTouchPoint *first = nullptr;
        for (const QFbTouchPoint &p : points)
            if (p.state == QEventPoint::Pressed && !first)
                first = &p;
        if (!first)
            return;
        m_touchWindow = windowAt(first->position.toPoint());
        if (!m_touchWindow)
            return;
        activateFromInput(m_touchWindow);
    }
    QWindow *window = m_touchWindow->window();
    const QPointF origin = QPointF(m_touchWindow->screenGeometry().topLeft());
    QList<QEventPoint> events;
    bool anyDown = false;
    for (const QFbTouchPoint &p : points) {
        QEventPoint e(p.id, p.state, p.position - origin, p.position);
        e.setPressure(p.pressure);
        events.append(e);
        if (p.state != QEventPoint::Released)
            anyDown = true;
    }
    QWindowSystemInterface::handleTouchEvent(window, events, modifiers);
    if (!anyDown)
        m_touchWindow = nullptr;
}

void QFbIntegration::touchCancel() {
    if (m_touchWindow)
        QWindowSystemInterface::handleTouchCancel(m_touchWindow->window());
    m_touchWindow = nullptr;
}

void QFbIntegration::key(QEvent::Type type, int key, Qt::KeyboardModifiers modifiers, quint32 scanCode,
                         const QString &text, bool autorep) {
    QWindow *focus = QGuiApplication::focusWindow();
    if (!focus) {
        // Without an active window, the keys go to the topmost window that takes the focus.
        for (auto it = m_windows.rbegin(); it != m_windows.rend() && !focus; ++it)
            if (!(*it)->parentWindow() && (*it)->isVisible() && !isPopup((*it)->window()))
                focus = (*it)->window();
    }
    if (!focus)
        return;
    // The native scan code is the X11 key code (the Linux code and 8), as in Qt's evdev keyboard and on xcb.
    QWindowSystemInterface::handleExtendedKeyEvent(focus, type, key, modifiers, scanCode + 8, 0,
                                                   static_cast<quint32>(modifiers), text, autorep);
}
