// MIT License - see LICENSE
//
// The zephyr platform. Each window paints into a 32-bit image of its own; a flush composes what the screen shows where
// the window changed, from the window that fills the screen up, a band of rows at a time, converts the band to the
// pixel format of the display, and writes it with display_write(). The input subsystem calls its callbacks in its own
// thread (or in the driver's, without CONFIG_INPUT_MODE_THREAD); the events wait in a message queue, and an eventfd
// wakes the event loop of the GUI thread, which takes them.
#include "qzephyrintegration_p.h"

#include "platforms/android/qandroidtouchroute_p.h"
#include "qpa/qwindowsysteminterface_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qwindow.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#ifdef CONFIG_INPUT
#include <zephyr/input/input.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <sys/eventfd.h>
#include <unistd.h>

using QtZephyrPrivate::DisplayLayout;
using QtZephyrPrivate::Layer;
using QtZephyrPrivate::PixelFormat;

namespace {

// The display of the devicetree, or null.
const device *chosenDisplay() {
#if DT_HAS_CHOSEN(zephyr_display)
    const device *display = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
    return device_is_ready(display) ? display : nullptr;
#else
    return nullptr;
#endif
}

struct FormatName {
    display_pixel_format zephyr;
    PixelFormat format;
};

// The formats that the platform writes, the one it likes best first: the one that takes least work.
constexpr FormatName kFormats[] = {
    {PIXEL_FORMAT_ARGB_8888, PixelFormat::Argb8888}, {PIXEL_FORMAT_XRGB_8888, PixelFormat::Xrgb8888},
    {PIXEL_FORMAT_RGB_565, PixelFormat::Rgb565},     {PIXEL_FORMAT_RGB_565X, PixelFormat::Rgb565X},
    {PIXEL_FORMAT_RGB_888, PixelFormat::Rgb888},     {PIXEL_FORMAT_BGR_888, PixelFormat::Bgr888},
    {PIXEL_FORMAT_ABGR_8888, PixelFormat::Abgr8888}, {PIXEL_FORMAT_RGBA_8888, PixelFormat::Rgba8888},
    {PIXEL_FORMAT_BGRA_8888, PixelFormat::Bgra8888}, {PIXEL_FORMAT_L_8, PixelFormat::L8},
    {PIXEL_FORMAT_AL_88, PixelFormat::Al88},         {PIXEL_FORMAT_L_4, PixelFormat::L4},
    {PIXEL_FORMAT_MONO01, PixelFormat::Mono01},      {PIXEL_FORMAT_MONO10, PixelFormat::Mono10},
};

const FormatName *findFormat(display_pixel_format zephyr) {
    for (const FormatName &f : kFormats) {
        if (f.zephyr == zephyr)
            return &f;
    }
    return nullptr;
}

#ifdef CONFIG_INPUT
// The events of the input subsystem on their way to the GUI thread.
k_msgq g_inputQueue;
alignas(4) char g_inputBuffer[sizeof(input_event) * CONFIG_NT_GUI_INPUT_QUEUE_SIZE];
k_work g_wakeWork;
std::atomic<int> g_wakeFd{-1};
// Set from the first event after the GUI thread took the queue until it takes it again, so that a burst of events
// wakes it once.
std::atomic<bool> g_wakePending{false};
std::atomic<bool> g_dropped{false};

void wake() {
    const int fd = g_wakeFd.load(std::memory_order_acquire);
    if (fd >= 0)
        eventfd_write(fd, 1);
}

void onWakeWork(k_work *) { wake(); }

void onInputEvent(input_event *event, void *) {
    if (g_wakeFd.load(std::memory_order_acquire) < 0)
        return;
    if (k_msgq_put(&g_inputQueue, event, K_NO_WAIT) != 0)
        g_dropped.store(true, std::memory_order_relaxed);
    if (g_wakePending.exchange(true, std::memory_order_acq_rel))
        return;
    // An eventfd is not written from an interrupt; the system work queue does it then.
    if (k_is_in_isr())
        k_work_submit(&g_wakeWork);
    else
        wake();
}
#endif

} // namespace

#ifdef CONFIG_INPUT
INPUT_CALLBACK_DEFINE(nullptr, onInputEvent, nullptr);
#endif

// --- QZephyrScreen ---

QZephyrScreen::QZephyrScreen(const device *display, const DisplayLayout &layout, qreal ratio)
    : m_display(display), m_layout(layout), m_ratio(ratio),
      m_geometry(0, 0, static_cast<int>(std::floor(layout.size.width() / ratio)),
                 static_cast<int>(std::floor(layout.size.height() / ratio))) {}

QString QZephyrScreen::name() const { return QString::fromLatin1(m_display->name); }

int QZephyrScreen::depth() const {
    const int bits = QtZephyrPrivate::bitsPerPixel(m_layout.format);
    return bits == 32 ? 24 : bits;
}

QRect QZephyrScreen::toPixels(const QRect &logical) const {
    const int left = static_cast<int>(std::floor(logical.left() * m_ratio));
    const int top = static_cast<int>(std::floor(logical.top() * m_ratio));
    const int right = static_cast<int>(std::ceil((logical.right() + 1) * m_ratio));
    const int bottom = static_cast<int>(std::ceil((logical.bottom() + 1) * m_ratio));
    return QRect(QPoint(left, top), QPoint(right - 1, bottom - 1));
}

void QZephyrScreen::write(const std::vector<Layer> &layers, const QRect &rect) {
    const QRect area = QtZephyrPrivate::alignedRect(rect, m_layout);
    if (area.isEmpty())
        return;
    // A band holds at least one tile of whole rows of the display.
    if (m_band.empty()) {
        const std::size_t least = static_cast<std::size_t>(m_layout.size.width()) *
                                  static_cast<std::size_t>(QtZephyrPrivate::rowUnit(m_layout));
        m_band.resize(std::max<std::size_t>(CONFIG_NT_GUI_FLUSH_BUFFER_SIZE / 4, least));
    }
    const int rows = QtZephyrPrivate::bandRows(area.width(), m_band.size() * 4, m_layout);
    for (int y = area.top(); y <= area.bottom(); y += rows) {
        const int height = std::min(rows, area.bottom() + 1 - y);
        const QRect band(area.left(), y, area.width(), height);
        QtZephyrPrivate::compose(layers, band, m_band.data());
        const std::size_t bytes = QtZephyrPrivate::convertInPlace(m_band.data(), band.width(), height, m_layout);
        display_buffer_descriptor descriptor{};
        descriptor.buf_size = static_cast<uint32_t>(bytes);
        descriptor.width = static_cast<uint16_t>(band.width());
        descriptor.height = static_cast<uint16_t>(height);
        descriptor.pitch = static_cast<uint16_t>(band.width());
        // The display may wait for the last band before it shows the frame.
        descriptor.frame_incomplete = y + height <= area.bottom();
        const int result = display_write(m_display, static_cast<uint16_t>(band.left()), static_cast<uint16_t>(y),
                                         &descriptor, m_band.data());
        if (result != 0) {
            std::fprintf(stderr, "Nt GUI (zephyr): writing to the display failed (%d)\n", result);
            return;
        }
    }
}

// --- QZephyrWindow ---

std::vector<QZephyrWindow *> &QZephyrWindow::stack() {
    static std::vector<QZephyrWindow *> windows;
    return windows;
}

QZephyrWindow *QZephyrWindow::top() { return stack().empty() ? nullptr : stack().back(); }

std::size_t QZephyrWindow::base() {
    const auto &s = stack();
    if (s.empty())
        return 0;
    std::size_t i = s.size() - 1;
    while (i > 0 && (s[i]->isOverlay() || s[i]->isFloating()))
        --i;
    return i;
}

QZephyrWindow *QZephyrWindow::touchTarget(const QPointF &at, bool *dismiss) {
    const auto &windows = stack();
    std::vector<QtAndroidPrivate::TouchLayer> layers;
    layers.reserve(windows.size());
    for (const QZephyrWindow *w : windows) {
        QtAndroidPrivate::TouchLayer layer;
        layer.geometry = w->geometry();
        layer.fillsScreen = !w->isOverlay() && !w->isFloating();
        // Nt Widgets says whether a dialog is modal (QWidget::windowModality()); a popup takes every touch, so that a
        // touch beside it closes it, as a click beside a menu does.
        const QVariant modal = w->window()->property("_nt_modal");
        // A panel, as an on-screen keyboard, lets a touch beside it through to the window below.
        layer.modal = !w->isPanel() && (w->isFloating() || !modal.isValid() || modal.toBool());
        layer.sheet = !w->window()->property("_nt_sheet").toString().isEmpty();
        const auto type = w->window()->flags() & Qt::WindowType_Mask;
        layer.transparent = w->window()->flags().testFlag(Qt::WindowTransparentForInput) || type == Qt::ToolTip;
        layers.push_back(layer);
    }
    const QtAndroidPrivate::TouchRoute route = QtAndroidPrivate::routeTouch(layers, at);
    *dismiss = route.dismiss;
    return route.index < 0 ? nullptr : windows[static_cast<std::size_t>(route.index)];
}

QZephyrWindow::QZephyrWindow(QWindow *window, QZephyrScreen *screen)
    : QPlatformWindow(window), m_screen(screen), m_topLevel(window->parent() == nullptr) {
    static std::atomic<quintptr> counter{1};
    m_id = counter.fetch_add(1);
    QPlatformWindow::setGeometry(m_topLevel && !isFloating() ? screen->geometry() : window->geometry());
}

QZephyrWindow::~QZephyrWindow() {
    auto &s = stack();
    const auto it = std::find(s.begin(), s.end(), this);
    if (it != s.end()) {
        s.erase(it);
        showStack();
    }
}

bool QZephyrWindow::isDialog() const {
    const auto type = window()->flags() & Qt::WindowType_Mask;
    return m_topLevel && (type == Qt::Dialog || type == Qt::Sheet || type == Qt::Tool) &&
           !window()->windowStates().testFlag(Qt::WindowFullScreen);
}

bool QZephyrWindow::isFloating() const {
    const auto type = window()->flags() & Qt::WindowType_Mask;
    return m_topLevel && (type == Qt::Popup || type == Qt::ToolTip || type == Qt::SplashScreen || isPanel());
}

bool QZephyrWindow::isPanel() const {
    const auto type = window()->flags() & Qt::WindowType_Mask;
    return m_topLevel && window()->flags().testFlag(Qt::WindowDoesNotAcceptFocus) && type != Qt::Popup &&
           type != Qt::ToolTip;
}

// The windows that stay on top (Qt::WindowStaysOnTopHint), as an on-screen keyboard does, are kept above the others.
static void keepOnTop(std::vector<QZephyrWindow *> &s) {
    std::stable_partition(s.begin(), s.end(), [](const QZephyrWindow *w) {
        return !w->window()->flags().testFlag(Qt::WindowStaysOnTopHint);
    });
}

bool QZephyrWindow::isOverlay() const {
    if (!isDialog())
        return false;
    // Something has to show behind it: a window below that fills the screen. (Not yet in the stack, it is on top.)
    for (const QZephyrWindow *other : stack()) {
        if (other == this)
            break;
        if (!other->isDialog() && !other->isFloating())
            return true;
    }
    return false;
}

QRect QZephyrWindow::placedGeometry(const QRect &wanted) const {
    const QRect screen = m_screen->geometry();
    if (isFloating()) {
        // Inside the screen, as near as it can be to where it was put.
        const int width = std::max(1, std::min(wanted.width(), screen.width()));
        const int height = std::max(1, std::min(wanted.height(), screen.height()));
        const int x = std::clamp(wanted.x(), screen.left(), screen.right() + 1 - width);
        const int y = std::clamp(wanted.y(), screen.top(), screen.bottom() + 1 - height);
        return QRect(x, y, width, height);
    }
    if (!isOverlay()) {
        // Shorter, or slid up, while an on-screen keyboard (Nt Virtual Keyboard) shows below it.
        const QRect fitted = window()->property("_nt_inputPanelGeometry").toRect();
        return fitted.isValid() ? fitted : screen;
    }
    // As the android platform places them (QMaterialStyle asks for sheets with _nt_sheet).
    const QString sheet = window()->property("_nt_sheet").toString();
    const int away = std::max(0, window()->property("_nt_sheetOffset").toInt());
    if (sheet == QLatin1String("bottom")) {
        const int width = std::max(1, std::min(640, screen.width()));
        const int height = std::clamp(wanted.height(), 1, std::max(1, screen.height() - 72));
        const int lower = std::clamp(away, 0, height);
        return QRect(screen.x() + (screen.width() - width) / 2, screen.bottom() + 1 - height + lower, width, height);
    }
    if (sheet == QLatin1String("drawer")) {
        const int width = std::max(1, std::min(360, screen.width() - 56));
        return QRect(screen.x() - std::min(away, width), screen.y(), width, screen.height());
    }
    const int margin = 24;
    const int widest = std::max(1, std::min(560, screen.width() - 2 * margin));
    const int width = std::clamp(wanted.width(), std::min(280, widest), widest);
    const int height = std::clamp(wanted.height(), 1, std::max(1, screen.height() - 2 * margin));
    return QRect(screen.x() + (screen.width() - width) / 2, screen.y() + (screen.height() - height) / 2, width, height);
}

std::uint32_t QZephyrWindow::scrim() const {
    if (!isOverlay())
        return 0;
    // The scrim of Material: black at 32 percent, or as much as a style says while it fades in or out.
    const QVariant scrim = window()->property("_nt_scrimOpacity");
    const double opacity = scrim.isValid() ? std::clamp(scrim.toDouble(), 0.0, 1.0) : 0.32;
    return static_cast<std::uint32_t>(std::lround(opacity * 256));
}

Layer QZephyrWindow::layer(const QImage *image) const {
    Layer layer;
    layer.image = image;
    layer.at = m_screen->toPixels(geometry()).topLeft();
    layer.scrim = scrim();
    if (isOverlay() || isFloating()) {
        // A style may ask for rounded corners, in logical pixels (QMaterialStyle does for dialogs).
        layer.radius = window()->property("_nt_cornerRadius").toDouble() * m_screen->ratio();
        const QString sheet = window()->property("_nt_sheet").toString();
        layer.squareBottom = sheet == QLatin1String("bottom");
        layer.squareLeft = sheet == QLatin1String("drawer");
    }
    return layer;
}

bool QZephyrWindow::takeMoved() {
    const std::uint32_t now = scrim();
    const bool moved = now != m_drawnScrim || geometry() != m_drawnGeometry;
    m_drawnScrim = now;
    m_drawnGeometry = geometry();
    return moved;
}

void QZephyrWindow::setGeometry(const QRect &rect) {
    if (!m_topLevel) {
        QPlatformWindow::setGeometry(rect);
        return;
    }
    if (rect.size() != geometry().size() || m_wantedSize.isEmpty())
        m_wantedSize = rect.size();
    const QRect placed = placedGeometry(QRect(rect.topLeft(), m_wantedSize));
    const QRect before = geometry();
    QPlatformWindow::setGeometry(placed);
    if (rect != placed)
        QWindowSystemInterface::handleGeometryChange(window(), placed);
    // A window that shows and moved, as a sheet that slides in, leaves the place where it was.
    const auto &s = stack();
    if (placed != before && std::find(s.begin(), s.end(), this) != s.end()) {
        m_screen->invalidate();
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), placed.size())));
    }
}

// The windows that show are drawn again, from the one that fills the screen up.
void QZephyrWindow::showStack() {
    m_screen->invalidate();
    const auto &s = stack();
    for (std::size_t i = base(); i < s.size(); ++i)
        QWindowSystemInterface::handleExposeEvent(s[i]->window(),
                                                  QRegion(QRect(QPoint(0, 0), s[i]->geometry().size())));
}

void QZephyrWindow::setVisible(bool visible) {
    if (!m_topLevel) {
        QWindowSystemInterface::handleExposeEvent(window(),
                                                  visible ? QRegion(QRect(QPoint(0, 0), window()->size())) : QRegion());
        return;
    }
    auto &s = stack();
    s.erase(std::remove(s.begin(), s.end(), this), s.end());
    if (visible) {
        s.push_back(this);
        keepOnTop(s);
        setGeometry(window()->geometry());
        m_screen->invalidate();
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), geometry().size())));
        // A tooltip or a menu does not take the keys from the window that has them.
        if (!isFloating())
            QWindowSystemInterface::handleWindowActivated(window());
        return;
    }
    QWindowSystemInterface::handleExposeEvent(window(), QRegion());
    if (QGuiApplication::focusWindow() == window())
        QWindowSystemInterface::handleWindowActivated(nullptr);
    showStack();
    for (auto it = s.rbegin(); it != s.rend(); ++it) {
        if (!(*it)->isFloating()) {
            QWindowSystemInterface::handleWindowActivated((*it)->window());
            break;
        }
    }
}

void QZephyrWindow::requestActivateWindow() {
    if (m_topLevel)
        QWindowSystemInterface::handleWindowActivated(window());
}

void QZephyrWindow::raise() {
    auto &s = stack();
    const auto it = std::find(s.begin(), s.end(), this);
    if (it == s.end() || it + 1 == s.end())
        return;
    s.erase(it);
    s.push_back(this);
    keepOnTop(s);
    setGeometry(window()->geometry());
    showStack();
}

void QZephyrWindow::lower() {
    auto &s = stack();
    const auto it = std::find(s.begin(), s.end(), this);
    if (it == s.end() || it == s.begin())
        return;
    s.erase(it);
    s.insert(s.begin(), this);
    keepOnTop(s);
    showStack();
}

// --- QZephyrBackingStore ---

QZephyrBackingStore::QZephyrBackingStore(QWindow *window, QZephyrScreen *screen)
    : QPlatformBackingStore(window), m_screen(screen) {
    stores().push_back(this);
}

QZephyrBackingStore::~QZephyrBackingStore() {
    auto &all = stores();
    all.erase(std::remove(all.begin(), all.end(), this), all.end());
}

std::vector<QZephyrBackingStore *> &QZephyrBackingStore::stores() {
    static std::vector<QZephyrBackingStore *> all;
    return all;
}

const QZephyrBackingStore *QZephyrBackingStore::storeOf(const QWindow *window) {
    for (const QZephyrBackingStore *store : stores()) {
        if (store->window() == window)
            return store;
    }
    return nullptr;
}

void QZephyrBackingStore::resize(const QSize &size, const QRegion &staticContents) {
    (void)staticContents;
    const qreal ratio = m_screen->ratio();
    const QSize native(qRound(size.width() * ratio), qRound(size.height() * ratio));
    if (m_image.size() == native && m_image.devicePixelRatio() == ratio)
        return;
    QImage image(native, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::white);
    m_image = image;
}

// Draws again the part of the screen that the window changed, with what shows over it. When the windows that show,
// or the dimming or the place of one of them, changed, the whole screen is drawn.
void QZephyrBackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    (void)offset;
    const auto &windows = QZephyrWindow::stack();
    if (windows.empty())
        return;
    const std::size_t base = QZephyrWindow::base();
    const QZephyrWindow *flushed = nullptr;
    for (std::size_t i = base; i < windows.size(); ++i) {
        if (windows[i]->window() == window)
            flushed = windows[i];
    }
    if (!flushed)
        return;
    bool whole = m_screen->takeInvalidated();
    std::vector<Layer> layers;
    layers.reserve(windows.size() - base);
    for (std::size_t i = base; i < windows.size(); ++i) {
        // Each is asked, so that each remembers how it was drawn.
        if (windows[i]->takeMoved())
            whole = true;
        const QZephyrBackingStore *store = storeOf(windows[i]->window());
        if (store && !store->m_image.isNull())
            layers.push_back(windows[i]->layer(&store->m_image));
    }
    const QRect pixels(QPoint(0, 0), m_screen->layout().size);
    if (whole) {
        m_screen->write(layers, pixels);
        return;
    }
    const QRect changed = region.boundingRect().translated(flushed->geometry().topLeft());
    m_screen->write(layers, m_screen->toPixels(changed) & pixels);
}

// --- QZephyrIntegration ---

bool QZephyrIntegration::hasDisplay() { return chosenDisplay() != nullptr; }

QZephyrIntegration *QZephyrIntegration::create() {
    const device *display = chosenDisplay();
    if (!display) {
        std::fputs("Nt GUI (zephyr): the devicetree chooses no display (zephyr,display), or it is not ready\n", stderr);
        return nullptr;
    }
    display_capabilities caps{};
    display_get_capabilities(display, &caps);
    const FormatName *format = findFormat(caps.current_pixel_format);
    if (!format) {
        // Another format that the display has, which the platform writes.
        for (const FormatName &f : kFormats) {
            if ((caps.supported_pixel_formats & static_cast<uint32_t>(f.zephyr)) != 0 &&
                display_set_pixel_format(display, f.zephyr) == 0) {
                format = &f;
                break;
            }
        }
    }
    if (!format) {
        std::fprintf(stderr, "Nt GUI (zephyr): the pixel format of %s (0x%x) is not one that Nt writes\n",
                     display->name, static_cast<unsigned>(caps.current_pixel_format));
        return nullptr;
    }
    DisplayLayout layout;
    layout.size = QSize(caps.x_resolution, caps.y_resolution);
    layout.format = format->format;
    layout.monoVtiled = (caps.screen_info & SCREEN_INFO_MONO_VTILED) != 0;
    layout.monoMsbFirst = (caps.screen_info & SCREEN_INFO_MONO_MSB_FIRST) != 0;
    layout.fullWidth = (caps.screen_info & SCREEN_INFO_X_ALIGNMENT_WIDTH) != 0;
    if (layout.size.isEmpty()) {
        std::fprintf(stderr, "Nt GUI (zephyr): %s has no size\n", display->name);
        return nullptr;
    }
    const qreal ratio = CONFIG_NT_GUI_SCALE_PERCENT / 100.0;
    display_blanking_off(display);
    return new QZephyrIntegration(std::make_unique<QZephyrScreen>(display, layout, ratio));
}

QZephyrIntegration::QZephyrIntegration(std::unique_ptr<QZephyrScreen> screen)
    : m_screen(std::move(screen)), m_cursor(QPointF(m_screen->geometry().center())) {}

QZephyrIntegration::~QZephyrIntegration() {
#ifdef CONFIG_INPUT
    g_wakeFd.store(-1, std::memory_order_release);
    if (m_eventFd >= 0) {
        k_work_sync sync;
        k_work_cancel_sync(&g_wakeWork, &sync);
    }
#endif
    m_notifier.reset();
    if (m_eventFd >= 0)
        ::close(m_eventFd);
}

void QZephyrIntegration::initialize() {
    QWindowSystemInterface::handleScreenAdded(m_screen.get());
#ifdef CONFIG_INPUT
    m_eventFd = eventfd(0, EFD_NONBLOCK);
    if (m_eventFd < 0) {
        std::fputs("Nt GUI (zephyr): no eventfd for the input (raise CONFIG_ZVFS_EVENTFD_ADD_SIZE_NT); touch and keys "
                   "are ignored\n",
                   stderr);
        return;
    }
    k_msgq_init(&g_inputQueue, g_inputBuffer, sizeof(input_event), CONFIG_NT_GUI_INPUT_QUEUE_SIZE);
    k_work_init(&g_wakeWork, onWakeWork);
    m_notifier = std::make_unique<QSocketNotifier>(m_eventFd, QSocketNotifier::Read);
    QObject::connect(m_notifier.get(), &QSocketNotifier::activated, [this] { processInput(); });
    g_wakeFd.store(m_eventFd, std::memory_order_release);
#endif
}

QPlatformWindow *QZephyrIntegration::createPlatformWindow(QWindow *window) const {
    return new QZephyrWindow(window, m_screen.get());
}

QPlatformBackingStore *QZephyrIntegration::createPlatformBackingStore(QWindow *window) const {
    return new QZephyrBackingStore(window, m_screen.get());
}

// As QZephyrWindow places dialogs.
int QZephyrIntegration::maximumDialogWidth() const {
    return std::max(1, std::min(560, m_screen->geometry().width() - 48));
}

void QZephyrIntegration::processInput() {
#ifdef CONFIG_INPUT
    eventfd_t count = 0;
    eventfd_read(m_eventFd, &count);
    // Cleared before the queue is taken: an event that comes after it wakes the loop again.
    g_wakePending.store(false, std::memory_order_release);
    input_event event{};
    while (k_msgq_get(&g_inputQueue, &event, K_NO_WAIT) == 0)
        handle(event);
    if (g_dropped.exchange(false, std::memory_order_relaxed))
        std::fputs("Nt GUI (zephyr): input events were dropped (raise CONFIG_NT_GUI_INPUT_QUEUE_SIZE)\n", stderr);
#endif
}

void QZephyrIntegration::handle(const input_event &event) {
#ifdef CONFIG_INPUT
    const bool touchEvent = event.type == INPUT_EV_ABS || (event.type == INPUT_EV_KEY && event.code == INPUT_BTN_TOUCH);
    if (touchEvent) {
        auto it = std::find_if(m_touchDevices.begin(), m_touchDevices.end(),
                               [&](const TouchDevice &d) { return d.dev == event.dev; });
        if (it == m_touchDevices.end()) {
            m_touchDevices.push_back(TouchDevice{event.dev, {}, false});
            it = m_touchDevices.end() - 1;
        }
        if (event.type == INPUT_EV_KEY)
            it->tracker.contact(event.value != 0);
        else if (event.code == INPUT_ABS_MT_SLOT)
            it->tracker.slot(event.value);
        else if (event.code == INPUT_ABS_X || event.code == INPUT_ABS_Y)
            it->tracker.position(event.code == INPUT_ABS_X ? 0 : 1, event.value);
        it->changed = true;
    } else if (event.type == INPUT_EV_REL) {
        if (event.code == INPUT_REL_X)
            m_motion.rx() += event.value;
        else if (event.code == INPUT_REL_Y)
            m_motion.ry() += event.value;
        else if (event.code == INPUT_REL_WHEEL)
            m_wheel.ry() += event.value;
        else if (event.code == INPUT_REL_HWHEEL)
            m_wheel.rx() += event.value;
    } else if (event.type == INPUT_EV_KEY) {
        static const std::pair<uint16_t, Qt::MouseButton> buttons[] = {
            {INPUT_BTN_LEFT, Qt::LeftButton}, {INPUT_BTN_RIGHT, Qt::RightButton}, {INPUT_BTN_MIDDLE, Qt::MiddleButton}};
        bool isButton = false;
        for (const auto &b : buttons) {
            if (event.code == b.first) {
                m_buttons.setFlag(b.second, event.value != 0);
                isButton = true;
            }
        }
        if (!isButton && event.code < 0x100)
            key(event.code, event.value);
    }
    if (!event.sync)
        return;
    for (TouchDevice &d : m_touchDevices) {
        if (d.dev == event.dev && d.changed) {
            d.changed = false;
            touchReport(d.tracker);
        }
    }
    pointerReport();
#else
    (void)event;
#endif
}

// Every finger goes, as a touch event, to the window that the first one came down on: the topmost that it is in, or
// the first modal one above that (see routeTouch()). A window that does not take touch events gets the first finger
// as the mouse.
void QZephyrIntegration::touchReport(QtZephyrPrivate::TouchTracker &tracker) {
    const std::vector<QtZephyrPrivate::TouchPoint> points = tracker.sync();
    if (points.empty())
        return;
    const qreal ratio = m_screen->ratio();
    const auto logical = [ratio](const QPoint &p) { return QPointF(p.x() / ratio, p.y() / ratio); };
    const bool first = std::all_of(points.begin(), points.end(), [](const QtZephyrPrivate::TouchPoint &p) {
        return p.state == QtZephyrPrivate::TouchState::Pressed;
    });
    const bool last = !tracker.anyDown();
    if (m_dismissingTouch) {
        // A tap beside a modal sheet or a popup closed it, and is not for what is below.
        if (last)
            m_dismissingTouch = false;
        return;
    }
    if (first) {
        m_touchWindow = nullptr;
        bool dismiss = false;
        QZephyrWindow *target = QZephyrWindow::touchTarget(logical(points.front().position), &dismiss);
        if (!target)
            return;
        if (dismiss) {
            m_dismissingTouch = !last;
            QWindowSystemInterface::handleCloseEvent(target->window());
            return;
        }
        m_touchWindow = target->window();
        if (!target->isFloating() && QGuiApplication::focusWindow() != m_touchWindow)
            QWindowSystemInterface::handleWindowActivated(m_touchWindow);
    }
    QWindow *window = m_touchWindow.data();
    if (!window)
        return;
    QList<QEventPoint> list;
    for (const QtZephyrPrivate::TouchPoint &p : points) {
        static const QEventPoint::State states[] = {QEventPoint::Pressed, QEventPoint::Updated, QEventPoint::Stationary,
                                                    QEventPoint::Released};
        const QPointF global = logical(p.position);
        list.append(QEventPoint(p.id, states[static_cast<int>(p.state)], global - QPointF(window->geometry().topLeft()),
                                global));
    }
    QWindowSystemInterface::handleTouchEvent(window, list, m_modifiers);
    if (last)
        m_touchWindow = nullptr;
}

// A mouse or another pointer: it moves by what it reports, and a press goes to the window under it, which keeps the
// pointer until every button is up.
void QZephyrIntegration::pointerReport() {
    const QRect screen = m_screen->geometry();
    const bool moved = !m_motion.isNull();
    if (moved) {
        const qreal ratio = m_screen->ratio();
        m_cursor =
            QPointF(std::clamp(m_cursor.x() + m_motion.x() / ratio, 0.0, static_cast<qreal>(screen.width() - 1)),
                    std::clamp(m_cursor.y() + m_motion.y() / ratio, 0.0, static_cast<qreal>(screen.height() - 1)));
        m_motion = QPoint();
    }
    const Qt::MouseButtons changed = m_buttons ^ m_reportedButtons;
    if (!moved && changed == Qt::NoButton && m_wheel.isNull())
        return;
    QWindow *window = m_pointerWindow.data();
    if (!window || m_reportedButtons == Qt::NoButton) {
        bool dismiss = false;
        QZephyrWindow *target = QZephyrWindow::touchTarget(m_cursor, &dismiss);
        window = target ? target->window() : nullptr;
        if (target && dismiss && (m_buttons & changed) != Qt::NoButton) {
            QWindowSystemInterface::handleCloseEvent(window);
            m_reportedButtons = m_buttons;
            m_wheel = QPoint();
            return;
        }
    }
    if (!window) {
        m_reportedButtons = m_buttons;
        m_wheel = QPoint();
        return;
    }
    const QPointF local = m_cursor - QPointF(window->geometry().topLeft());
    if (moved)
        QWindowSystemInterface::handleMouseEvent(window, local, m_cursor, m_reportedButtons, Qt::NoButton,
                                                 QEvent::MouseMove, m_modifiers);
    for (const Qt::MouseButton button : {Qt::LeftButton, Qt::RightButton, Qt::MiddleButton}) {
        if (!changed.testFlag(button))
            continue;
        const bool press = m_buttons.testFlag(button);
        m_reportedButtons.setFlag(button, press);
        if (press && m_reportedButtons == button) {
            m_pointerWindow = window;
            QZephyrWindow *top = QZephyrWindow::top();
            if (QGuiApplication::focusWindow() != window && top && (!top->isFloating() || top->isPanel()) &&
                !window->flags().testFlag(Qt::WindowDoesNotAcceptFocus))
                QWindowSystemInterface::handleWindowActivated(window);
        }
        QWindowSystemInterface::handleMouseEvent(window, local, m_cursor, m_reportedButtons, button,
                                                 press ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease,
                                                 m_modifiers);
    }
    if (m_reportedButtons == Qt::NoButton)
        m_pointerWindow = nullptr;
    if (!m_wheel.isNull()) {
        QWindowSystemInterface::handleWheelEvent(window, local, m_cursor, QPoint(), m_wheel * 120, m_modifiers);
        m_wheel = QPoint();
    }
}

// A key goes to the window that has the focus, or the one on top. Its text is that of a US keyboard.
void QZephyrIntegration::key(int code, int value) {
    QString text;
    const int qtKey = QtZephyrPrivate::qtKeyForCode(code, m_modifiers.testFlag(Qt::ShiftModifier), &text);
    if (qtKey == Qt::Key_unknown)
        return;
    const bool press = value != 0;
    Qt::KeyboardModifier modifier = Qt::NoModifier;
    if (qtKey == Qt::Key_Shift)
        modifier = Qt::ShiftModifier;
    else if (qtKey == Qt::Key_Control)
        modifier = Qt::ControlModifier;
    else if (qtKey == Qt::Key_Alt)
        modifier = Qt::AltModifier;
    else if (qtKey == Qt::Key_Meta)
        modifier = Qt::MetaModifier;
    if (modifier != Qt::NoModifier)
        m_modifiers.setFlag(modifier, press);
    if (m_modifiers.testFlag(Qt::ControlModifier) || m_modifiers.testFlag(Qt::AltModifier))
        text.clear();
    QZephyrWindow *top = QZephyrWindow::top();
    QWindow *window = QGuiApplication::focusWindow() ? QGuiApplication::focusWindow() : (top ? top->window() : nullptr);
    if (!window)
        return;
    QWindowSystemInterface::handleKeyEvent(window, press ? QEvent::KeyPress : QEvent::KeyRelease, qtKey, m_modifiers,
                                           text, value == 2);
}
