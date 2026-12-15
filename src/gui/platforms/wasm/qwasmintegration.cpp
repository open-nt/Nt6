// MIT License - see LICENSE
#include "qwasmintegration_p.h"

#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"

#include <QtGui/qguiapplication.h>
#include <QtGui/qscreen.h>
#include <QtGui/qwindow.h>

#include <emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

// The JavaScript of the platform. EM_JS puts each body on one line, so there are no // comments inside them.
// clang-format off
EM_JS_DEPS(nt_wasm, "$UTF8ToString");

// Finds the canvas of the screen, Module.canvas or a new one that covers the page, gives it an id if it has none and
// writes "#<id>" into `buf`.
EM_JS(void, nt_wasm_setup_canvas, (char *buf, int len), {
    let c = (typeof Module !== 'undefined' && Module.canvas) || null;
    if (!c) {
        c = document.createElement('canvas');
        c.style.cssText = 'position:fixed;left:0;top:0;width:100vw;height:100vh;display:block;outline:none';
        document.body.style.margin = '0';
        document.body.appendChild(c);
    }
    if (!c.id) c.id = 'ntscreen';
    if (!c.hasAttribute('tabindex')) c.tabIndex = 0;
    c.addEventListener('contextmenu', e => e.preventDefault());
    Module.ntCanvas = c;
    Module.ntContext = c.getContext('2d');
    const s = '#' + c.id;
    const n = Math.min(s.length, len - 1);
    for (let i = 0; i < n; i++) HEAPU8[buf + i] = s.charCodeAt(i) & 127;
    HEAPU8[buf + n] = 0;
});

EM_JS(void, nt_wasm_present, (const unsigned char *rgba, int w, int h), {
    const ctx = Module.ntContext;
    if (!ctx || w <= 0 || h <= 0) return;
    let img = Module.ntImage;
    if (!img || img.width !== w || img.height !== h) img = Module.ntImage = ctx.createImageData(w, h);
    img.data.set(HEAPU8.subarray(rgba, rgba + w * h * 4));
    ctx.putImageData(img, 0, 0);
});

EM_JS(void, nt_wasm_set_cursor, (int shape), {
    const names = ['default', 'default', 'crosshair', 'wait', 'text', 'ns-resize', 'ew-resize', 'nesw-resize',
                   'nwse-resize', 'move', 'none', 'row-resize', 'col-resize', 'pointer', 'not-allowed', 'help',
                   'progress', 'grab', 'grabbing', 'copy', 'move', 'alias'];
    if (Module.ntCanvas) Module.ntCanvas.style.cursor = names[shape] || 'default';
});

EM_JS(void, nt_wasm_set_title, (const char *title), {
    document.title = UTF8ToString(title);
});

EM_JS(int, nt_wasm_media, (int which), {
    const query = which === 0 ? '(prefers-color-scheme: dark)' : '(prefers-reduced-motion: reduce)';
    return window.matchMedia && window.matchMedia(query).matches ? 1 : 0;
});

EM_JS(void, nt_wasm_focus_canvas, (), {
    if (Module.ntCanvas && document.activeElement !== Module.ntCanvas) Module.ntCanvas.focus({preventScroll: true});
});
// clang-format on

namespace {

QWasmIntegration *g_integration = nullptr;

enum MouseType { Press, Release, Move, Leave };

quintptr nextWindowId() {
    static std::atomic<quintptr> counter{1};
    return counter.fetch_add(1);
}

Qt::KeyboardModifiers modifiersOf(bool shift, bool ctrl, bool alt, bool meta) {
    Qt::KeyboardModifiers m;
    if (shift)
        m |= Qt::ShiftModifier;
    if (ctrl)
        m |= Qt::ControlModifier;
    if (alt)
        m |= Qt::AltModifier;
    if (meta)
        m |= Qt::MetaModifier;
    return m;
}

Qt::MouseButton buttonOf(int domButton) {
    switch (domButton) {
    case 0:
        return Qt::LeftButton;
    case 1:
        return Qt::MiddleButton;
    case 2:
        return Qt::RightButton;
    case 3:
        return Qt::BackButton;
    case 4:
        return Qt::ForwardButton;
    default:
        return Qt::NoButton;
    }
}

Qt::MouseButtons buttonsOf(int domButtons) {
    Qt::MouseButtons b;
    if (domButtons & 1)
        b |= Qt::LeftButton;
    if (domButtons & 2)
        b |= Qt::RightButton;
    if (domButtons & 4)
        b |= Qt::MiddleButton;
    if (domButtons & 8)
        b |= Qt::BackButton;
    if (domButtons & 16)
        b |= Qt::ForwardButton;
    return b;
}

// The Qt key of a KeyboardEvent: its `key` names the key as the layout has it ("a", "A", "Enter", "ArrowLeft").
int qtKey(const char *key, const char *code) {
    static const struct {
        const char *name;
        int key;
    } named[] = {{"Escape", Qt::Key_Escape},
                 {"Tab", Qt::Key_Tab},
                 {"Backspace", Qt::Key_Backspace},
                 {"Enter", Qt::Key_Return},
                 {"Insert", Qt::Key_Insert},
                 {"Delete", Qt::Key_Delete},
                 {"Pause", Qt::Key_Pause},
                 {"PrintScreen", Qt::Key_Print},
                 {"Home", Qt::Key_Home},
                 {"End", Qt::Key_End},
                 {"ArrowLeft", Qt::Key_Left},
                 {"ArrowUp", Qt::Key_Up},
                 {"ArrowRight", Qt::Key_Right},
                 {"ArrowDown", Qt::Key_Down},
                 {"PageUp", Qt::Key_PageUp},
                 {"PageDown", Qt::Key_PageDown},
                 {"Shift", Qt::Key_Shift},
                 {"Control", Qt::Key_Control},
                 {"Meta", Qt::Key_Meta},
                 {"Alt", Qt::Key_Alt},
                 {"CapsLock", Qt::Key_CapsLock},
                 {"NumLock", Qt::Key_NumLock},
                 {"ScrollLock", Qt::Key_ScrollLock},
                 {"ContextMenu", Qt::Key_Menu},
                 {" ", Qt::Key_Space}};
    for (const auto &n : named)
        if (std::strcmp(key, n.name) == 0)
            return std::strcmp(code, "NumpadEnter") == 0 && n.key == Qt::Key_Return ? Qt::Key_Enter : n.key;
    if (key[0] == 'F' && key[1] >= '1' && key[1] <= '9') {
        const int number = std::atoi(key + 1);
        if (number >= 1 && number <= 35)
            return Qt::Key_F1 + number - 1;
    }
    const QString text = QString::fromUtf8(key);
    if (text.size() == 1 || (text.size() == 2 && text.at(0).isHighSurrogate())) {
        const uint u = text.toUcs4().value(0);
        if (u >= 'a' && u <= 'z')
            return static_cast<int>(u - 'a' + 'A'); // Qt names the letters by their capitals
        return static_cast<int>(QChar::toUpper(static_cast<char32_t>(u)));
    }
    return Qt::Key_unknown;
}

EM_BOOL onMouse(int type, const EmscriptenMouseEvent *e, void *) {
    const Qt::KeyboardModifiers mods = modifiersOf(e->shiftKey, e->ctrlKey, e->altKey, e->metaKey);
    int kind = Move;
    if (type == EMSCRIPTEN_EVENT_MOUSEDOWN)
        kind = Press;
    else if (type == EMSCRIPTEN_EVENT_MOUSEUP)
        kind = Release;
    else if (type == EMSCRIPTEN_EVENT_MOUSELEAVE)
        kind = Leave;
    if (kind == Press)
        nt_wasm_focus_canvas();
    g_integration->mouse(kind, double(e->targetX), double(e->targetY), e->button, e->buttons, mods);
    return EM_TRUE;
}

EM_BOOL onWheel(int, const EmscriptenWheelEvent *e, void *) {
    const EmscriptenMouseEvent &m = e->mouse;
    g_integration->wheel(double(m.targetX), double(m.targetY), e->deltaX, e->deltaY, e->deltaMode,
                         modifiersOf(m.shiftKey, m.ctrlKey, m.altKey, m.metaKey));
    return EM_TRUE;
}

EM_BOOL onTouch(int type, const EmscriptenTouchEvent *e, void *) {
    // The first finger is the mouse.
    const EmscriptenTouchPoint *point = nullptr;
    for (int i = 0; i < e->numTouches && !point; ++i)
        if (e->touches[i].isChanged)
            point = &e->touches[i];
    if (!point)
        return EM_TRUE;
    int kind = 1;
    if (type == EMSCRIPTEN_EVENT_TOUCHSTART)
        kind = 0;
    else if (type == EMSCRIPTEN_EVENT_TOUCHEND || type == EMSCRIPTEN_EVENT_TOUCHCANCEL)
        kind = 2;
    if (kind == 0)
        nt_wasm_focus_canvas();
    g_integration->touch(kind, double(point->targetX), double(point->targetY),
                         modifiersOf(e->shiftKey, e->ctrlKey, e->altKey, e->metaKey));
    return EM_TRUE; // and no mouse events, scrolling or zooming of the page
}

EM_BOOL onKey(int type, const EmscriptenKeyboardEvent *e, void *) {
    return g_integration->key(type == EMSCRIPTEN_EVENT_KEYDOWN, e->key, e->code, e->repeat,
                              modifiersOf(e->shiftKey, e->ctrlKey, e->altKey, e->metaKey))
               ? EM_TRUE
               : EM_FALSE;
}

EM_BOOL onResize(int, const EmscriptenUiEvent *, void *) {
    g_integration->screenResized();
    return EM_FALSE;
}

} // namespace

// ------------------------------------------------------------------------------------------------------------ window

QWasmWindow::QWasmWindow(QWindow *window, QWasmIntegration *integration)
    : QPlatformWindow(window), m_integration(integration), m_id(nextWindowId()) {
    m_integration->addWindow(this);
}

QWasmWindow::~QWasmWindow() { m_integration->removeWindow(this); }

QRect QWasmWindow::screenGeometry() const {
    QRect r = geometry();
    for (const QWasmWindow *p = m_parent; p; p = p->m_parent)
        r.translate(p->geometry().topLeft());
    return r;
}

void QWasmWindow::setGeometry(const QRect &rect) {
    QPlatformWindow::setGeometry(rect);
    if (m_visible) {
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), rect.size())));
        m_integration->compose();
    }
}

void QWasmWindow::setVisible(bool visible) {
    m_visible = visible;
    if (visible) {
        // A top-level window that was given no position is centred on the canvas the first time it shows.
        if (!m_placed && !m_parent && !m_filling && geometry().topLeft() == QPoint(0, 0)) {
            const QRect screen = m_integration->screen()->geometry();
            QRect r = geometry();
            r.moveTo(std::max(0, (screen.width() - r.width()) / 2), std::max(0, (screen.height() - r.height()) / 2));
            QPlatformWindow::setGeometry(r);
            QWindowSystemInterface::handleGeometryChange(window(), r);
        }
        m_placed = true;
        if (!m_parent)
            m_integration->raise(this);
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), geometry().size())));
        if (!m_parent && window()->type() != Qt::Popup && window()->type() != Qt::ToolTip)
            QWindowSystemInterface::handleWindowActivated(window());
    } else {
        QWindowSystemInterface::handleExposeEvent(window(), QRegion());
        if (QGuiApplication::focusWindow() == window())
            QWindowSystemInterface::handleWindowActivated(nullptr);
    }
    m_integration->compose();
    m_integration->updateTitle();
}

void QWasmWindow::setWindowTitle(const QString &title) {
    m_title = title;
    m_integration->updateTitle();
}

void QWasmWindow::requestActivateWindow() {
    if (m_visible)
        QWindowSystemInterface::handleWindowActivated(window());
    m_integration->updateTitle();
}

void QWasmWindow::setParent(const QPlatformWindow *parent) { m_parent = static_cast<const QWasmWindow *>(parent); }

void QWasmWindow::setWindowStates(Qt::WindowStates states) {
    const bool fill = states & (Qt::WindowMaximized | Qt::WindowFullScreen);
    if (fill == m_filling)
        return;
    if (fill)
        m_normalGeometry = geometry();
    m_filling = fill;
    const QRect target = fill ? m_integration->screen()->geometry() : m_normalGeometry;
    setGeometry(target);
    QWindowSystemInterface::handleGeometryChange(window(), target);
}

void QWasmWindow::fitScreen() {
    if (!m_filling)
        return;
    const QRect target = m_integration->screen()->geometry();
    setGeometry(target);
    QWindowSystemInterface::handleGeometryChange(window(), target);
}

void QWasmWindow::raise() { m_integration->raise(this); }
void QWasmWindow::lower() { m_integration->lower(this); }

void QWasmWindow::setCursor(Qt::CursorShape shape) {
    m_cursor = shape;
    m_integration->updateCursor();
}

// ----------------------------------------------------------------------------------------------------- backing store

QWasmBackingStore::QWasmBackingStore(QWindow *window, QWasmIntegration *integration)
    : QPlatformBackingStore(window), m_integration(integration) {
    m_integration->addBackingStore(this);
}

QWasmBackingStore::~QWasmBackingStore() { m_integration->removeBackingStore(this); }

void QWasmBackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    (void)window;
    (void)region;
    (void)offset;
    m_integration->compose();
}

void QWasmBackingStore::resize(const QSize &size, const QRegion &staticContents) {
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

QWasmIntegration::QWasmIntegration() : m_screen(new QWasmScreen) { g_integration = this; }

QWasmIntegration::~QWasmIntegration() {
    const char *target = m_selector.c_str();
    emscripten_set_mousedown_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_mouseup_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_mousemove_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_mouseleave_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_wheel_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_touchstart_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_touchmove_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_touchend_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_touchcancel_callback(target, nullptr, EM_TRUE, nullptr);
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, nullptr);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, nullptr);
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, nullptr);
    g_integration = nullptr;
    delete m_screen;
}

void QWasmIntegration::initialize() {
    char selector[128];
    nt_wasm_setup_canvas(selector, static_cast<int>(sizeof selector));
    m_selector = selector;
    const char *target = m_selector.c_str();
    emscripten_set_mousedown_callback(target, nullptr, EM_TRUE, onMouse);
    emscripten_set_mouseup_callback(target, nullptr, EM_TRUE, onMouse);
    emscripten_set_mousemove_callback(target, nullptr, EM_TRUE, onMouse);
    emscripten_set_mouseleave_callback(target, nullptr, EM_TRUE, onMouse);
    emscripten_set_wheel_callback(target, nullptr, EM_TRUE, onWheel);
    emscripten_set_touchstart_callback(target, nullptr, EM_TRUE, onTouch);
    emscripten_set_touchmove_callback(target, nullptr, EM_TRUE, onTouch);
    emscripten_set_touchend_callback(target, nullptr, EM_TRUE, onTouch);
    emscripten_set_touchcancel_callback(target, nullptr, EM_TRUE, onTouch);
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, onKey);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, onKey);
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, onResize);
    screenResized();
    QWindowSystemInterface::handleScreenAdded(m_screen);
}

QPlatformWindow *QWasmIntegration::createPlatformWindow(QWindow *window) const {
    return new QWasmWindow(window, const_cast<QWasmIntegration *>(this));
}

QPlatformBackingStore *QWasmIntegration::createPlatformBackingStore(QWindow *window) const {
    return new QWasmBackingStore(window, const_cast<QWasmIntegration *>(this));
}

Qt::ColorScheme QWasmIntegration::colorScheme() const {
    return nt_wasm_media(0) ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light;
}

bool QWasmIntegration::reducedMotion() const { return nt_wasm_media(1) != 0; }

void QWasmIntegration::addWindow(QWasmWindow *window) { m_windows.push_back(window); }

void QWasmIntegration::removeWindow(QWasmWindow *window) {
    m_windows.erase(std::remove(m_windows.begin(), m_windows.end(), window), m_windows.end());
    if (m_grab == window)
        m_grab = nullptr;
    if (m_hover == window)
        m_hover = nullptr;
    compose();
}

void QWasmIntegration::raise(QWasmWindow *window) {
    auto it = std::find(m_windows.begin(), m_windows.end(), window);
    if (it == m_windows.end())
        return;
    m_windows.erase(it);
    m_windows.push_back(window);
    compose();
}

void QWasmIntegration::lower(QWasmWindow *window) {
    auto it = std::find(m_windows.begin(), m_windows.end(), window);
    if (it == m_windows.end())
        return;
    m_windows.erase(it);
    m_windows.insert(m_windows.begin(), window);
    compose();
}

void QWasmIntegration::addBackingStore(QWasmBackingStore *store) { m_stores.push_back(store); }

void QWasmIntegration::removeBackingStore(QWasmBackingStore *store) {
    m_stores.erase(std::remove(m_stores.begin(), m_stores.end(), store), m_stores.end());
}

QWasmBackingStore *QWasmIntegration::storeOf(const QWindow *window) const {
    for (QWasmBackingStore *s : m_stores)
        if (s->window() == window)
            return s;
    return nullptr;
}

void QWasmIntegration::compose() {
    if (m_composing)
        return;
    m_composing = true;
    const qreal ratio = m_screen->m_ratio;
    const int fw = qRound(m_screen->m_geometry.width() * ratio), fh = qRound(m_screen->m_geometry.height() * ratio);
    m_frame.assign(static_cast<std::size_t>(fw) * static_cast<std::size_t>(fh) * 4u, 0);

    // Each top-level window, the lowest first, followed by the windows inside it.
    std::vector<const QWasmWindow *> order;
    std::vector<const QWasmWindow *> pending;
    for (const QWasmWindow *w : m_windows)
        if (!w->parentWindow())
            pending.push_back(w);
    for (const QWasmWindow *top : pending) {
        const std::size_t first = order.size();
        order.push_back(top);
        for (std::size_t i = first; i < order.size(); ++i)
            for (const QWasmWindow *w : m_windows)
                if (w->parentWindow() == order[i])
                    order.push_back(w);
    }

    for (const QWasmWindow *w : order) {
        bool shown = w->isVisible();
        for (const QWasmWindow *p = w->parentWindow(); p && shown; p = p->parentWindow())
            shown = p->isVisible();
        const QWasmBackingStore *store = shown ? storeOf(w->window()) : nullptr;
        if (!store || store->image().isNull())
            continue;
        const QImage &image = store->image();
        const QRect g = w->screenGeometry();
        const int ox = qRound(g.x() * ratio), oy = qRound(g.y() * ratio);
        const int iw = std::min(image.width(), qRound(g.width() * ratio));
        const int ih = std::min(image.height(), qRound(g.height() * ratio));
        for (int y = std::max(0, -oy); y < ih && oy + y < fh; ++y) {
            const auto *src = reinterpret_cast<const quint32 *>(image.constBits() + image.bytesPerLine() * y);
            std::uint8_t *dst = m_frame.data() + (static_cast<std::size_t>(oy + y) * static_cast<std::size_t>(fw)) * 4u;
            for (int x = std::max(0, -ox); x < iw && ox + x < fw; ++x) {
                const quint32 p = src[x];
                const quint32 a = p >> 24;
                if (!a)
                    continue;
                quint32 r = (p >> 16) & 0xffu, gr = (p >> 8) & 0xffu, b = p & 0xffu;
                if (a < 255u) { // the canvas takes colors that are not premultiplied
                    r = std::min(255u, r * 255u / a);
                    gr = std::min(255u, gr * 255u / a);
                    b = std::min(255u, b * 255u / a);
                }
                std::uint8_t *d = dst + static_cast<std::size_t>(ox + x) * 4u;
                d[0] = static_cast<std::uint8_t>(r);
                d[1] = static_cast<std::uint8_t>(gr);
                d[2] = static_cast<std::uint8_t>(b);
                d[3] = static_cast<std::uint8_t>(a);
            }
        }
    }
    nt_wasm_present(m_frame.data(), fw, fh);
    m_composing = false;
}

QWasmWindow *QWasmIntegration::windowAt(const QPoint &pos) const {
    for (auto it = m_windows.rbegin(); it != m_windows.rend(); ++it) {
        QWasmWindow *w = *it;
        if (w->parentWindow() || !w->isVisible() || !w->screenGeometry().contains(pos))
            continue;
        // The innermost visible child under the point.
        QWasmWindow *found = w;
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

void QWasmIntegration::updateCursor() {
    nt_wasm_set_cursor(m_hover ? static_cast<int>(m_hover->cursor()) : static_cast<int>(Qt::ArrowCursor));
}

void QWasmIntegration::updateTitle() {
    QWindow *active = QGuiApplication::focusWindow();
    for (auto it = m_windows.rbegin(); it != m_windows.rend(); ++it) {
        const QWasmWindow *w = *it;
        if (!w->parentWindow() && w->isVisible() && (w->window() == active || !active) && !w->title().isEmpty()) {
            nt_wasm_set_title(w->title().toUtf8().constData());
            return;
        }
    }
}

void QWasmIntegration::mouse(int type, double x, double y, int button, int buttons, Qt::KeyboardModifiers modifiers) {
    const QPointF global(x, y);
    QtPrivate::GuiAccess::setCursorPosition(global.toPoint());
    if (type == Leave) {
        if (m_hover && !m_grab)
            QWindowSystemInterface::handleLeaveEvent(m_hover->window());
        if (!m_grab)
            m_hover = nullptr;
        return;
    }
    QWasmWindow *under = windowAt(global.toPoint());
    if (!m_grab && under != m_hover) {
        if (m_hover)
            QWindowSystemInterface::handleLeaveEvent(m_hover->window());
        m_hover = under;
        if (m_hover)
            QWindowSystemInterface::handleEnterEvent(m_hover->window(),
                                                     global - QPointF(m_hover->screenGeometry().topLeft()), global);
        updateCursor();
    }
    QWasmWindow *target = m_grab ? m_grab : under;
    m_buttons = buttonsOf(buttons);
    if (type == Press) {
        m_grab = under;
        target = under;
        if (target) {
            QWasmWindow *top = target;
            while (top->parentWindow())
                top = const_cast<QWasmWindow *>(top->parentWindow());
            if (top->window()->type() != Qt::Popup && top->window()->type() != Qt::ToolTip) {
                raise(top);
                if (QGuiApplication::focusWindow() != top->window())
                    QWindowSystemInterface::handleWindowActivated(top->window());
            }
        }
    }
    if (target) {
        const QPointF local = global - QPointF(target->screenGeometry().topLeft());
        const QEvent::Type kind = type == Press     ? QEvent::MouseButtonPress
                                  : type == Release ? QEvent::MouseButtonRelease
                                                    : QEvent::MouseMove;
        QWindowSystemInterface::handleMouseEvent(target->window(), local, global, m_buttons,
                                                 type == Move ? Qt::NoButton : buttonOf(button), kind, modifiers);
    }
    if (type == Release && !m_buttons)
        m_grab = nullptr;
}

void QWasmIntegration::wheel(double x, double y, double dx, double dy, unsigned long mode,
                             Qt::KeyboardModifiers modifiers) {
    const QPointF global(x, y);
    QWasmWindow *target = windowAt(global.toPoint());
    if (!target)
        return;
    // deltaMode: 0 pixels, 1 lines, 2 pages. A notch of a wheel is 120 in angleDelta, and about 100 pixels or 3 lines
    // in a browser.
    const double toPixels = mode == 1 ? 33.0 : mode == 2 ? 800.0 : 1.0;
    const QPoint pixels(qRound(-dx * toPixels), qRound(-dy * toPixels));
    const QPoint angle(qRound(-dx * toPixels * 1.2), qRound(-dy * toPixels * 1.2));
    QWindowSystemInterface::handleWheelEvent(target->window(), global - QPointF(target->screenGeometry().topLeft()),
                                             global, pixels, angle, modifiers);
}

void QWasmIntegration::touch(int type, double x, double y, Qt::KeyboardModifiers modifiers) {
    const int kind = type == 0 ? Press : type == 2 ? Release : Move;
    const int buttons = kind == Release ? 0 : 1;
    mouse(kind, x, y, 0, buttons, modifiers);
    if (kind == Release)
        mouse(Leave, x, y, 0, 0, modifiers);
}

bool QWasmIntegration::key(bool press, const char *key, const char *code, bool repeat,
                           Qt::KeyboardModifiers modifiers) {
    QWindow *focus = QGuiApplication::focusWindow();
    if (!focus)
        return false;
    // The keys of the browser itself: reload, the developer tools, full screen, zoom and the tabs and windows.
    const bool command = modifiers & (Qt::ControlModifier | Qt::MetaModifier);
    if (std::strcmp(key, "F5") == 0 || std::strcmp(key, "F11") == 0 || std::strcmp(key, "F12") == 0)
        return false;
    if (command && std::strchr("rRlLtTwWnNqQ+-=0", key[0]) && key[1] == 0)
        return false;
    const int qt = qtKey(key, code);
    QString text;
    const QString k = QString::fromUtf8(key);
    if (press && !command && (k.size() == 1 || (k.size() == 2 && k.at(0).isHighSurrogate())))
        text = k;
    else if (press && qt == Qt::Key_Return)
        text = QString(QChar('\r'));
    else if (press && qt == Qt::Key_Tab)
        text = QString(QChar('\t'));
    QWindowSystemInterface::handleKeyEvent(focus, press ? QEvent::KeyPress : QEvent::KeyRelease, qt, modifiers, text,
                                           repeat);
    return true;
}

void QWasmIntegration::screenResized() {
    double w = 0, h = 0;
    emscripten_get_element_css_size(m_selector.c_str(), &w, &h);
    const qreal ratio = emscripten_get_device_pixel_ratio();
    m_screen->m_geometry = QRect(0, 0, std::max(1, qRound(w)), std::max(1, qRound(h)));
    m_screen->m_ratio = ratio > 0 ? ratio : 1.0;
    emscripten_set_canvas_element_size(m_selector.c_str(), qRound(m_screen->m_geometry.width() * m_screen->m_ratio),
                                       qRound(m_screen->m_geometry.height() * m_screen->m_ratio));
    if (m_screen->screen()) {
        QWindowSystemInterface::handleScreenGeometryChange(m_screen);
        for (QWasmWindow *window : std::vector<QWasmWindow *>(m_windows))
            window->fitScreen();
    }
    compose();
}
