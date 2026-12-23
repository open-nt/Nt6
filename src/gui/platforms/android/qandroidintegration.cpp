// MIT License - see LICENSE
#include "qandroidintegration_p.h"
#include "qandroidtouchroute_p.h"

#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qmimedata.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qwindow.h>

#if QT_CONFIG(vulkan)
#include "qvulkan_p.h"

#include <vulkan/vulkan_android.h>
#endif

#include <android/input.h>
#include <android/keycodes.h>

#include <algorithm>
#include <map>
#include <utility>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

using QtAndroid::Event;
using QtAndroid::Glue;

QAndroidScreen::QAndroidScreen() = default;

bool QAndroidScreen::update(ANativeWindow *window) {
    if (!window)
        return false;
    m_dpi = Glue::instance().density();
    m_ratio = static_cast<qreal>(m_dpi) / 160.0;
    const QSize pixels(ANativeWindow_getWidth(window), ANativeWindow_getHeight(window));
    const QRect geometry(0, 0, qRound(pixels.width() / m_ratio), qRound(pixels.height() / m_ratio));
    // The window is what the system bars leave free.
    QRect available = geometry;
    int barsBottom = 0;
    const ARect insets = Glue::instance().systemInsets(&barsBottom);
    const QRect free = QRect(QPoint(0, 0), pixels).adjusted(insets.left, insets.top, -insets.right, -insets.bottom);
    if (!free.isEmpty())
        available = QRect(qRound(free.x() / m_ratio), qRound(free.y() / m_ratio), qRound(free.width() / m_ratio),
                          qRound(free.height() / m_ratio));
    QRect unobstructed = available;
    if (!free.isEmpty())
        unobstructed.setHeight(
            std::max(available.height(), qRound((pixels.height() - insets.top - barsBottom) / m_ratio)));
    const bool changed =
        pixels != m_pixels || geometry != m_geometry || available != m_available || unobstructed != m_unobstructed;
    m_unobstructed = unobstructed;
    m_pixels = pixels;
    m_geometry = geometry;
    m_available = available;
    return changed;
}

QSizeF QAndroidScreen::physicalSize() const {
    return QSizeF(m_pixels.width() * 25.4 / m_dpi, m_pixels.height() * 25.4 / m_dpi);
}

std::vector<QAndroidWindow *> &QAndroidWindow::stack() {
    static std::vector<QAndroidWindow *> windows;
    return windows;
}

QAndroidWindow *QAndroidWindow::top() { return stack().empty() ? nullptr : stack().back(); }

QAndroidWindow *QAndroidWindow::touchTarget(const QPointF &at, bool *dismiss) {
    const auto &windows = stack();
    std::vector<QtAndroidPrivate::TouchLayer> layers;
    layers.reserve(windows.size());
    for (const QAndroidWindow *w : windows) {
        QtAndroidPrivate::TouchLayer layer;
        layer.geometry = w->geometry();
        layer.fillsScreen = !w->isOverlay();
        // Nt Widgets says whether a window that it shows is modal (QWidget::windowModality()); a window that does not
        // say blocks what is below it, as every window on top did before.
        const QVariant modal = w->window()->property("_nt_modal");
        layer.modal = !modal.isValid() || modal.toBool();
        layer.sheet = !w->window()->property("_nt_sheet").toString().isEmpty();
        layer.transparent = w->window()->flags().testFlag(Qt::WindowTransparentForInput);
        layers.push_back(layer);
    }
    const QtAndroidPrivate::TouchRoute route = QtAndroidPrivate::routeTouch(layers, at);
    *dismiss = route.dismiss;
    return route.index < 0 ? nullptr : windows[static_cast<std::size_t>(route.index)];
}

QAndroidWindow::QAndroidWindow(QWindow *window, QAndroidScreen *screen)
    : QPlatformWindow(window), m_screen(screen), m_topLevel(window->parent() == nullptr) {
    static std::atomic<quintptr> counter{1};
    m_id = counter.fetch_add(1);
    // A top-level window fills the screen, as every window does on Android.
    if (m_topLevel)
        QPlatformWindow::setGeometry(screen->availableGeometry());
    else
        QPlatformWindow::setGeometry(window->geometry());
}

QAndroidWindow::~QAndroidWindow() {
    auto &s = stack();
    s.erase(std::remove(s.begin(), s.end(), this), s.end());
    QAndroidBackingStore::forgetWindow(window());
    QAndroidCompositor::instance().forget(window());
}

bool QAndroidWindow::isDialog() const {
    const auto type = window()->flags() & Qt::WindowType_Mask;
    return m_topLevel && (type == Qt::Dialog || type == Qt::Sheet) &&
           !window()->windowStates().testFlag(Qt::WindowFullScreen);
}

bool QAndroidWindow::isOverlay() const {
    if (!isDialog())
        return false;
    // Something has to show behind it: a window below that fills the screen. (Not yet in the stack, it is on top.)
    for (const QAndroidWindow *other : stack()) {
        if (other == this)
            break;
        if (!other->isDialog())
            return true;
    }
    return false;
}

QRect QAndroidWindow::dialogGeometry(const QRect &wanted) const {
    // The widths of a Material dialog are 280 to 560 dp, and it keeps clear of the edges.
    const QRect screen = m_screen->availableGeometry();
    // A sheet lies against an edge (QMaterialStyle says which).
    const QString sheet = window()->property("_nt_sheet").toString();
    // While it slides in, it is lower, or further left, than where it rests, by as much as the style says.
    const int away = std::max(0, window()->property("_nt_sheetOffset").toInt());
    if (sheet == QLatin1String("bottom")) {
        const int width = std::max(1, std::min(640, screen.width()));
        // It leaves a gap above it. Where the keyboard leaves less room than it needs, as in landscape, it is not
        // squeezed: its top goes to the top of the room and the rest of it behind the keyboard.
        const int whole = std::max(screen.height(), m_screen->unobstructedGeometry().height());
        const int height = std::clamp(wanted.height(), 1, std::max(1, whole - 72));
        const int top = std::max(screen.y(), screen.y() + screen.height() - height);
        // A sheet that is made shorter than it asked keeps as much of it showing as the style meant (the peek of a
        // standard sheet that is collapsed).
        const int lower = std::clamp(away - std::max(0, wanted.height() - height), 0, height);
        return QRect(screen.x() + (screen.width() - width) / 2, top + lower, width, height);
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

QRect QAndroidWindow::baseGeometry() const {
    QRect area = m_screen->availableGeometry();
    area.setHeight(
        std::clamp(m_minimumHeight, area.height(), std::max(area.height(), m_screen->unobstructedGeometry().height())));
    return area;
}

bool QAndroidWindow::setInput(int minimumHeight, const QRect &item) {
    const bool other = minimumHeight != m_minimumHeight;
    m_minimumHeight = minimumHeight;
    m_inputItem = item;
    return other && m_topLevel && !isOverlay();
}

int QAndroidWindow::pan() const {
    if (!m_topLevel || m_inputItem.isNull() || isOverlay())
        return 0;
    const int shown = m_screen->availableGeometry().height();
    const int excess = geometry().height() - shown;
    if (excess <= 0)
        return 0;
    constexpr int margin = 12;
    // Far enough for the field to clear the keyboard, but not so far that its top goes out of sight.
    const int wanted = std::min(m_inputItem.y() + m_inputItem.height() + margin - shown, m_inputItem.y() - margin);
    return std::clamp(wanted, 0, excess);
}

void QAndroidWindow::setGeometry(const QRect &rect) {
    if (!m_topLevel) {
        QPlatformWindow::setGeometry(rect);
        return;
    }
    // A size other than the one the window has is the application's; the same size is the window being placed again.
    if (rect.size() != geometry().size() || m_wantedSize.isEmpty())
        m_wantedSize = rect.size();
    const QRect screenRect = isOverlay() ? dialogGeometry(QRect(rect.topLeft(), m_wantedSize)) : baseGeometry();
    const QPoint before = geometry().topLeft();
    QPlatformWindow::setGeometry(screenRect);
    if (rect != screenRect)
        QWindowSystemInterface::handleGeometryChange(window(), screenRect);
    // A dialog that moved, as a sheet that slides in, is put on the screen again where it now is.
    const auto &s = stack();
    if (isOverlay() && screenRect.topLeft() != before && std::find(s.begin(), s.end(), this) != s.end())
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), screenRect.size())));
}

void QAndroidWindow::setVisible(bool visible) {
    auto &s = stack();
    if (!m_topLevel) {
        QWindowSystemInterface::handleExposeEvent(window(),
                                                  visible ? QRegion(QRect(QPoint(0, 0), window()->size())) : QRegion());
        return;
    }
    s.erase(std::remove(s.begin(), s.end(), this), s.end());
    if (visible) {
        s.push_back(this);
        // A dialog keeps the size that it asks for; other windows fill the screen.
        setGeometry(window()->geometry());
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), window()->size())));
        QWindowSystemInterface::handleWindowActivated(window());
    } else {
        QWindowSystemInterface::handleExposeEvent(window(), QRegion());
        if (QGuiApplication::focusWindow() == window())
            QWindowSystemInterface::handleWindowActivated(nullptr);
        // The windows below show again, from the one that fills the screen up.
        std::size_t first = s.size();
        while (first > 0 && s[--first]->isOverlay()) {
        }
        for (std::size_t i = first; i < s.size(); ++i)
            QWindowSystemInterface::handleExposeEvent(s[i]->window(),
                                                      QRegion(QRect(QPoint(0, 0), s[i]->window()->size())));
        if (QAndroidWindow *below = top())
            QWindowSystemInterface::handleWindowActivated(below->window());
    }
}

void QAndroidWindow::requestActivateWindow() {
    if (m_topLevel)
        QWindowSystemInterface::handleWindowActivated(window());
}

void QAndroidWindow::raise() {
    auto &s = stack();
    const auto it = std::find(s.begin(), s.end(), this);
    if (it == s.end())
        return;
    s.erase(it);
    s.push_back(this);
    QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), window()->size())));
}

void *QAndroidWindow::eglNativeWindow() const { return Glue::instance().window(); }

QAndroidBackingStore::QAndroidBackingStore(QWindow *window, QAndroidScreen *screen)
    : QPlatformBackingStore(window), m_screen(screen) {
    stores().push_back(this);
}

QAndroidBackingStore::~QAndroidBackingStore() {
    auto &all = stores();
    all.erase(std::remove(all.begin(), all.end(), this), all.end());
}

std::vector<QAndroidBackingStore *> &QAndroidBackingStore::stores() {
    static std::vector<QAndroidBackingStore *> all;
    return all;
}

const QAndroidBackingStore *QAndroidBackingStore::storeOf(const QWindow *window) {
    for (const QAndroidBackingStore *store : stores()) {
        if (store->window() == window)
            return store;
    }
    return nullptr;
}

namespace {

// A pixel of an image, 0xAARRGGBB, which memory holds as B, G, R, A, as an opaque pixel of the screen.
std::uint32_t screenPixel(std::uint32_t p) {
    return 0xff000000u | (p & 0x0000ff00u) | ((p >> 16) & 0xffu) | ((p & 0xffu) << 16);
}

// Mixes two screen pixels: `amount` of 256 of the second.
std::uint32_t mixPixels(std::uint32_t below, std::uint32_t above, std::uint32_t amount) {
    const std::uint32_t rest = 256 - amount;
    const std::uint32_t outer = (((below & 0x00ff00ffu) * rest + (above & 0x00ff00ffu) * amount) >> 8) & 0x00ff00ffu;
    const std::uint32_t green = (((below & 0x0000ff00u) * rest + (above & 0x0000ff00u) * amount) >> 8) & 0x0000ff00u;
    return 0xff000000u | outer | green;
}

// A run of pixels of an image as pixels of the screen. A plain loop, so that the compiler does several at a time.
void copyPixels(const std::uint32_t *source, std::uint32_t *row, int count) {
    for (int i = 0; i < count; ++i)
        row[i] = screenPixel(source[i]);
}

} // namespace

void QAndroidBackingStore::resize(const QSize &size, const QRegion &staticContents) {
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

namespace {

// What a window that is not drawn by a backing store last showed: the frame of an OpenGL window, as a texture for
// QAndroidCompositor or, where that cannot show it, as an image read back from it.
struct OpenGLFrame {
    unsigned texture = 0;
    QSize size;
    QImage image;
};

std::map<const QWindow *, OpenGLFrame> &openGLFrames() {
    static std::map<const QWindow *, OpenGLFrame> frames;
    return frames;
}

} // namespace

void QAndroidBackingStore::setOpenGLFrame(const QWindow *window, unsigned texture, const QSize &size,
                                          const QImage &image) {
    OpenGLFrame &f = openGLFrames()[window];
    f.texture = texture;
    f.size = size;
    f.image = image;
}

void QAndroidBackingStore::forgetWindow(const QWindow *window) { openGLFrames().erase(window); }

// The windows the frame is made of: the window that fills the screen and the dialogs over it, the topmost last, with
// what the layout needs of each. Windows under the one that fills the screen paint into their own images only. Empty if
// `window`, when given, is not one of them, and nothing needs to be shown again for it.
QAndroidBackingStore::Frame QAndroidBackingStore::frame(const QAndroidScreen *screen, const QWindow *window) {
    Frame f;
    const auto &windows = QAndroidWindow::stack();
    if (windows.empty())
        return f;
    std::size_t base = windows.size() - 1;
    while (base > 0 && windows[base]->isOverlay())
        --base;
    if (window && std::none_of(windows.begin() + static_cast<std::ptrdiff_t>(base), windows.end(),
                               [window](const QAndroidWindow *w) { return w->window() == window; }))
        return f;
    const qreal ratio = screen->ratio();
    f.slid = qRound(windows[base]->pan() * ratio); // in pixels
    for (std::size_t i = base; i < windows.size(); ++i) {
        const QAndroidWindow *w = windows[i];
        FrameWindow fw;
        fw.window = w;
        if (const QAndroidBackingStore *store = storeOf(w->window())) {
            fw.image = store->m_image;
        } else if (const auto it = openGLFrames().find(w->window()); it != openGLFrames().end()) {
            fw.texture = it->second.texture;
            fw.image = it->second.image;
            fw.textureSize = it->second.size;
        }
        QtAndroidPrivate::LayerWindow lw;
        lw.image = fw.texture ? fw.textureSize : fw.image.size();
        if (i > base) {
            // The scrim of Material: black at 32 percent over what is below the dialog, or as much as a style says
            // while it fades in or out (QMaterialStyle does).
            const QVariant scrim = w->window()->property("_nt_scrimOpacity");
            lw.scrim = scrim.isValid() ? scrim.toDouble() : 0.32;
            const QPoint corner = w->geometry().topLeft() - screen->availableGeometry().topLeft();
            lw.corner = QPoint(qRound(corner.x() * ratio), qRound(corner.y() * ratio));
            // A style may ask for rounded corners, in dp (QMaterialStyle does for dialogs).
            lw.radius = w->window()->property("_nt_cornerRadius").toDouble() * ratio;
            const QString sheet = w->window()->property("_nt_sheet").toString();
            lw.sheetBottom = sheet == QLatin1String("bottom");
            lw.sheetDrawer = sheet == QLatin1String("drawer");
        }
        f.windows.push_back(fw);
        f.layout.push_back(lw);
    }
    f.origin = screen->pixelOrigin();
    // A dialog that reaches below the room, as a sheet that rests half open or collapsed, stops at the bar at the
    // bottom; it may go behind the keyboard, which hides it.
    f.floor = f.origin.y() + qRound(screen->unobstructedGeometry().height() * ratio);
    return f;
}

// Makes the frame in the buffer of the native window: in software, or on the GPU once windows render with OpenGL (the
// window then belongs to EGL, and cannot be locked for the CPU).
void QAndroidBackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    (void)region;
    (void)offset;
    QAndroidCompositor &compositor = QAndroidCompositor::instance();
    if (compositor.active()) {
        compositor.compose(m_screen);
        return;
    }
    composeInSoftware(m_screen, window);
}

void QAndroidBackingStore::composeInSoftware(const QAndroidScreen *screen, const QWindow *window) {
    const Frame f = frame(screen, window);
    if (f.windows.empty())
        return;
    ANativeWindow *native = Glue::instance().window();
    if (!native)
        return;
    // Opaque 32-bit pixels, in the size of the window; the screen is not scaled by the compositor. The window itself is
    // asked every time: after the application was in the background, a new window can have the address of the old
    // one, and it starts with 16-bit pixels.
    if (ANativeWindow_getFormat(native) != WINDOW_FORMAT_RGBX_8888)
        ANativeWindow_setBuffersGeometry(native, 0, 0, WINDOW_FORMAT_RGBX_8888);
    ANativeWindow_Buffer buffer;
    if (ANativeWindow_lock(native, &buffer, nullptr) != 0)
        return;
    if (buffer.format != WINDOW_FORMAT_RGBX_8888 && buffer.format != WINDOW_FORMAT_RGBA_8888) {
        // Four bytes a pixel would not fit; leave the buffer alone.
        ANativeWindow_unlockAndPost(native);
        return;
    }
    auto *pixels = static_cast<std::uint32_t *>(buffer.bits);
    const auto line = [&](int y) { return pixels + static_cast<std::ptrdiff_t>(y) * buffer.stride; };
    const std::vector<QtAndroidPrivate::Layer> layers =
        QtAndroidPrivate::layoutLayers(QSize(buffer.width, buffer.height), f.origin, f.floor, f.slid, f.layout);
    // Black where the window that fills the screen is not: under the system bars. Every time: the buffers take turns,
    // and one may still hold a frame that was painted before the sizes of the bars were known. The whole frame is made
    // each time: to keep what has not changed, the system would copy it from the frame before, which takes longer.
    const QtAndroidPrivate::Layer &bottom = layers.front();
    const QRect under = !f.windows.front().image.isNull() && bottom.visible()
                            ? QRect(bottom.at + QPoint(bottom.left, bottom.first),
                                    QPoint(bottom.at.x() + bottom.right - 1, bottom.at.y() + bottom.last - 1))
                            : QRect();
    for (int y = 0; y < buffer.height; ++y) {
        const bool beside = y >= under.top() && y <= under.bottom();
        const int before = beside ? std::clamp(under.left(), 0, buffer.width) : buffer.width;
        const int after = beside ? std::clamp(under.right() + 1, 0, buffer.width) : buffer.width;
        std::fill(line(y), line(y) + before, 0xff000000u);
        std::fill(line(y) + after, line(y) + buffer.width, 0xff000000u);
    }
    for (std::size_t i = 0; i < layers.size(); ++i) {
        const QImage &image = f.windows[i].image;
        if (image.isNull())
            continue;
        const QtAndroidPrivate::Layer &layer = layers[i];
        const auto weight = static_cast<std::uint32_t>(std::lround(layer.scrim * 256));
        for (int y = layer.scrimRect.top(); weight > 0 && y <= layer.scrimRect.bottom(); ++y) {
            std::uint32_t *row = line(y);
            for (int x = layer.scrimRect.left(); x <= layer.scrimRect.right(); ++x)
                row[x] = mixPixels(row[x], 0xff000000u, weight);
        }
        const QPoint at = layer.at;
        for (int y = layer.first; y < layer.last; ++y) {
            const auto *source = reinterpret_cast<const std::uint32_t *>(image.constScanLine(y));
            std::uint32_t *row = line(at.y() + y) + at.x();
            // Not at a corner: the whole row is copied.
            if (QtAndroidPrivate::cornerCoverage(layer.left, y, image.width(), image.height(), layer.radius,
                                                 layer.squareBottom, layer.squareLeft) >= 1.0 &&
                QtAndroidPrivate::cornerCoverage(layer.right - 1, y, image.width(), image.height(), layer.radius,
                                                 layer.squareBottom, layer.squareLeft) >= 1.0) {
                if (layer.right > layer.left)
                    copyPixels(source + layer.left, row + layer.left, layer.right - layer.left);
                continue;
            }
            for (int x = layer.left; x < layer.right; ++x) {
                const double covered = QtAndroidPrivate::cornerCoverage(x, y, image.width(), image.height(),
                                                                        layer.radius, layer.squareBottom,
                                                                        layer.squareLeft);
                if (covered >= 1.0)
                    row[x] = screenPixel(source[x]);
                else
                    row[x] = mixPixels(row[x], screenPixel(source[x]), static_cast<std::uint32_t>(covered * 256));
            }
        }
    }
    ANativeWindow_unlockAndPost(native);
}

void *QAndroidIntegration::openGLShareContext() const { return QAndroidCompositor::instance().context(); }

bool QAndroidIntegration::presentOpenGLTexture(QWindow *window, unsigned texture, const QSize &size) {
    QAndroidBackingStore::setOpenGLFrame(window, texture, size, QImage());
    if (!texture)
        return true;
    return QAndroidCompositor::instance().compose(m_screen.get());
}

// The frame of an OpenGL window read back, where the compositor could not draw its texture (the native window was
// locked for the CPU before): the frame is made in software, as for a backing store.
void QAndroidIntegration::presentOpenGLFrame(QWindow *window, const QImage &frame) {
    QAndroidBackingStore::setOpenGLFrame(window, 0, QSize(), frame);
    QAndroidCompositor &compositor = QAndroidCompositor::instance();
    if (!compositor.active() || !compositor.compose(m_screen.get()))
        QAndroidBackingStore::composeInSoftware(m_screen.get(), window);
}

QAndroidIntegration *QAndroidIntegration::create() {
    Glue &glue = Glue::instance();
    if (!glue.activity()) {
        std::fprintf(stderr, "Nt GUI (android): the program was not started by an activity\n");
        return nullptr;
    }
    ANativeWindow *window = glue.waitForWindow(15000);
    if (!window) {
        std::fprintf(stderr, "Nt GUI (android): the activity has no window\n");
        return nullptr;
    }
    return new QAndroidIntegration(window);
}

QAndroidIntegration::QAndroidIntegration(ANativeWindow *window) : m_screen(std::make_unique<QAndroidScreen>()) {
    m_screen->update(window);
}

QAndroidIntegration::~QAndroidIntegration() = default;

void QAndroidIntegration::initialize() {
    QWindowSystemInterface::handleScreenAdded(m_screen.get());
    Glue &glue = Glue::instance();
    m_notifier = std::make_unique<QSocketNotifier>(glue.eventDescriptor(), QSocketNotifier::Read);
    QObject::connect(m_notifier.get(), &QSocketNotifier::activated, [this] { processEvents(); });
}

QPlatformWindow *QAndroidIntegration::createPlatformWindow(QWindow *window) const {
    return new QAndroidWindow(window, m_screen.get());
}

QPlatformBackingStore *QAndroidIntegration::createPlatformBackingStore(QWindow *window) const {
    return new QAndroidBackingStore(window, m_screen.get());
}

namespace {

// The clipboard of Android: plain text, kept by the system. The data of a mode other than Clipboard stays in the
// process.
class QAndroidClipboard : public QPlatformClipboard {
public:
    QMimeData *mimeData(QClipboard::Mode mode) override {
        if (mode == QClipboard::Clipboard) {
            const QString text = QString::fromUtf8(Glue::instance().clipboardText());
            QMimeData *current = m_data[mode].get();
            if (text.isEmpty() && !current)
                return nullptr;
            if (!current || (!text.isEmpty() && current->text() != text)) {
                auto *data = new QMimeData;
                if (!text.isEmpty())
                    data->setText(text);
                m_data[mode].reset(data);
            }
        }
        return m_data[mode].get();
    }
    void setMimeData(QMimeData *data, QClipboard::Mode mode) override {
        m_data[mode].reset(data);
        if (mode == QClipboard::Clipboard && data && data->hasText())
            Glue::instance().setClipboardText(data->text().toStdString());
        emitChanged(mode);
    }
    bool supportsMode(QClipboard::Mode mode) const override { return mode == QClipboard::Clipboard; }
    bool ownsMode(QClipboard::Mode mode) const override { return mode == QClipboard::Clipboard && m_data[mode]; }
};

// Tells the application that the system's theme may have changed, after this round of the platform's events.
void themeChanged() {
    if (QCoreApplication *app = QCoreApplication::instance())
        QCoreApplication::postEvent(app, new QEvent(QEvent::ThemeChange));
}
} // namespace

QPlatformClipboard *QAndroidIntegration::clipboard() const {
    if (!m_clipboard)
        m_clipboard = std::make_unique<QAndroidClipboard>();
    return m_clipboard.get();
}

void QAndroidIntegration::setInputPanelVisible(bool visible) { Glue::instance().setSoftInputVisible(visible); }

void QAndroidIntegration::setInputItem(QWindow *window, int minimumHeight, const QRect &item) {
    const auto &windows = QAndroidWindow::stack();
    bool slid = false;
    QAndroidWindow *resized = nullptr;
    for (QAndroidWindow *each : windows) {
        if (each->window() != window)
            continue;
        const int before = each->pan();
        if (each->setInput(minimumHeight, item))
            resized = each;
        slid = each->pan() != before;
    }
    if (resized) {
        const QRect before = resized->geometry();
        resized->setGeometry(resized->window()->geometry());
        if (resized->geometry() != before) {
            QWindowSystemInterface::handleGeometryChange(resized->window(), resized->geometry());
            slid = true;
        }
    }
    // The frame is made anew, from the window that fills the screen up.
    if (slid) {
        for (QAndroidWindow *each : std::vector<QAndroidWindow *>(windows))
            QWindowSystemInterface::handleExposeEvent(each->window(),
                                                      QRegion(QRect(QPoint(0, 0), each->geometry().size())));
    }
}

// As QAndroidWindow::dialogGeometry() places them.
int QAndroidIntegration::maximumDialogWidth() const {
    return std::max(1, std::min(560, m_screen->availableGeometry().width() - 48));
}

void QAndroidIntegration::setInputMethodHints(Qt::InputMethodHints hints) {
    Glue::instance().setSoftInputHints(static_cast<int>(hints.toInt()));
}

// Vulkan presents to the native window of the activity through VK_KHR_android_surface. The surface belongs to the
// platform window, and goes when the window is destroyed or when Android takes the native window away.
quint64 QAndroidIntegration::createVulkanSurface(QWindow *window, void *instance,
                                                 QVulkanGetInstanceProcAddr getInstanceProcAddr) const {
#if QT_CONFIG(vulkan)
    auto *platformWindow = static_cast<QAndroidWindow *>(QtPrivate::GuiAccess::platformWindow(window));
    ANativeWindow *native = Glue::instance().window();
    if (!platformWindow || !native || !instance || !getInstanceProcAddr)
        return 0;
    if (platformWindow->vulkanSurface)
        return platformWindow->vulkanSurface;
    auto *vkInstance = static_cast<VkInstance>(instance);
    auto getProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(getInstanceProcAddr);
    auto createSurface =
        reinterpret_cast<PFN_vkCreateAndroidSurfaceKHR>(getProcAddr(vkInstance, "vkCreateAndroidSurfaceKHR"));
    auto destroySurface = reinterpret_cast<PFN_vkDestroySurfaceKHR>(getProcAddr(vkInstance, "vkDestroySurfaceKHR"));
    if (!createSurface || !destroySurface) {
        qWarning("Nt GUI (android): the Vulkan instance has no VK_KHR_android_surface");
        return 0;
    }
    VkAndroidSurfaceCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    info.window = native;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    const VkResult result = createSurface(vkInstance, &info, nullptr, &surface);
    if (result != VK_SUCCESS) {
        qWarning("Nt GUI (android): vkCreateAndroidSurfaceKHR failed: %d", static_cast<int>(result));
        return 0;
    }
    platformWindow->vulkanSurface = QtPrivate::Vulkan::handleToU64(surface);
    platformWindow->destroyVulkanSurface = [vkInstance, destroySurface, surface] {
        destroySurface(vkInstance, surface, nullptr);
    };
    return platformWindow->vulkanSurface;
#else
    return QPlatformIntegration::createVulkanSurface(window, instance, getInstanceProcAddr);
#endif
}

// OpenGL ES through the EGL library of the system; windows get EGL window surfaces of the activity's native window.
QEglNativePlatform QAndroidIntegration::eglPlatform() const {
    QEglNativePlatform native;
    native.platform = 0x3141; // EGL_PLATFORM_ANDROID_KHR
    // Windows render into framebuffer objects, whose textures QAndroidCompositor draws into the one native window.
    native.windowSurfaces = false;
    return native;
}

void QAndroidIntegration::processEvents() {
    Glue &glue = Glue::instance();
    glue.drainDescriptor();
    Event event;
    while (glue.next(&event)) {
        switch (event.kind) {
        case Event::Touch:
            touch(event);
            break;
        case Event::Key:
            key(event);
            break;
        case Event::Text:
            text(event);
            break;
        case Event::WindowCreated:
        case Event::WindowResized:
        case Event::ConfigChanged:
            if (event.kind == Event::ConfigChanged) {
                QWindowSystemInterface::handleColorSchemeChange(colorScheme());
                themeChanged();
            }
            windowChanged();
            break;
        case Event::WindowDestroyed:
            // Nothing may draw into the window from here on; the UI thread waits for this. The EGL surfaces
            // of OpenGL windows are made of the window that is going away.
            for (QAndroidWindow *w : QAndroidWindow::stack()) {
                QWindowSystemInterface::handleExposeEvent(w->window(), QRegion());
                QtPrivate::GuiAccess::surfaceAboutToBeDestroyed(w->window());
#if QT_CONFIG(vulkan)
                QtPrivate::GuiAccess::releaseVulkanWindow(w->window());
#endif
                if (w->destroyVulkanSurface) {
                    w->destroyVulkanSurface();
                    w->destroyVulkanSurface = nullptr;
                    w->vulkanSurface = 0;
                }
            }
            QAndroidCompositor::instance().releaseSurface();
            m_surfaceLost = true;
            glue.windowReleased();
            break;
        case Event::Pause:
            QtPrivate::GuiAccess::setApplicationState(Qt::ApplicationInactive);
            break;
        case Event::Resume:
            QtPrivate::GuiAccess::setApplicationState(Qt::ApplicationActive);
            // The user may have changed the wallpaper or the theme's colors while the application was away.
            themeChanged();
            break;
        case Event::Close:
            if (QGuiApplication::instance())
                QGuiApplication::quit();
            break;
        }
    }
}

// The window was made or resized, or the screen turned: every window follows the new size of the screen.
void QAndroidIntegration::windowChanged() {
    ANativeWindow *native = Glue::instance().window();
    if (!native)
        return;
    const bool surfaceReturned = m_surfaceLost;
    m_surfaceLost = false;
    const bool changed = m_screen->update(native);
    if (changed)
        QWindowSystemInterface::handleScreenGeometryChange(m_screen.get());
    if (!changed && !surfaceReturned)
        return;
    for (QAndroidWindow *w : QAndroidWindow::stack()) {
        // A dialog is centred in the new screen; other windows take its size.
        w->setGeometry(w->window()->geometry());
        QWindowSystemInterface::handleGeometryChange(w->window(), w->geometry());
        QWindowSystemInterface::handleExposeEvent(w->window(), QRegion(QRect(QPoint(0, 0), w->geometry().size())));
    }
}

// Every finger goes, as a touch event, to the window that the first one came down on: the topmost that it is in, or
// the first modal one above that (see routeTouch()), so that what is beside a standard sheet, which is not modal, can
// still be used. A window that does not take touch events gets the first finger as the mouse.
void QAndroidIntegration::touch(const Event &event) {
    // A tap beside a modal sheet dismisses it, and is not for what is below.
    if (m_dismissingTouch) {
        if (event.action == AMOTION_EVENT_ACTION_UP || event.action == AMOTION_EVENT_ACTION_CANCEL)
            m_dismissingTouch = false;
        return;
    }
    if (event.action == AMOTION_EVENT_ACTION_DOWN) {
        m_touchWindow = nullptr;
        if (event.points.empty())
            return;
        const auto &first = event.points.front();
        const QPointF at(static_cast<qreal>(first.x) / m_screen->ratio(),
                         static_cast<qreal>(first.y) / m_screen->ratio());
        bool dismiss = false;
        QAndroidWindow *target = QAndroidWindow::touchTarget(at, &dismiss);
        if (!target)
            return;
        if (dismiss) {
            m_dismissingTouch = true;
            QWindowSystemInterface::handleCloseEvent(target->window());
            return;
        }
        m_touchWindow = target->window();
        // A press may move the focus and with it how far the window is slid: a gesture keeps the one it began with.
        m_touchPan = target->pan();
        // A window below a window that is not modal becomes the active one when it is touched, as with a click on a
        // desktop, so that the keys go to it.
        if (QGuiApplication::focusWindow() != m_touchWindow)
            QWindowSystemInterface::handleWindowActivated(m_touchWindow);
    }
    QWindow *window = m_touchWindow.data();
    if (!window)
        return;
    if (event.action == AMOTION_EVENT_ACTION_CANCEL) {
        QWindowSystemInterface::handleTouchCancel(window);
        return;
    }
    QList<QEventPoint> points;
    for (const Event::TouchPoint &p : event.points) {
        const QPointF global(static_cast<qreal>(p.x) / m_screen->ratio(), static_cast<qreal>(p.y) / m_screen->ratio());
        static const QEventPoint::State states[] = {QEventPoint::Stationary, QEventPoint::Pressed, QEventPoint::Updated,
                                                    QEventPoint::Released};
        points.append(QEventPoint(p.id, states[p.state & 3],
                                  global - QPointF(window->geometry().topLeft()) + QPointF(0, m_touchPan), global));
    }
    QWindowSystemInterface::handleTouchEvent(window, event.timeMs, points);
}

namespace {

// The Qt key, and the text it types, for an Android key code.
int qtKey(int code, bool shift, QString *text) {
    if (code >= AKEYCODE_A && code <= AKEYCODE_Z) {
        const int letter = code - AKEYCODE_A;
        *text = QString(QChar(static_cast<char16_t>((shift ? 'A' : 'a') + letter)));
        return Qt::Key_A + letter;
    }
    if (code >= AKEYCODE_0 && code <= AKEYCODE_9) {
        static const char shifted[] = ")!@#$%^&*(";
        const int digit = code - AKEYCODE_0;
        *text = QString(QChar(static_cast<char16_t>(shift ? shifted[digit] : '0' + digit)));
        return Qt::Key_0 + digit;
    }
    switch (code) {
    case AKEYCODE_SPACE:
        *text = QString(QChar(' '));
        return Qt::Key_Space;
    case AKEYCODE_ENTER:
    case AKEYCODE_NUMPAD_ENTER:
        *text = QString(QChar('\r'));
        return Qt::Key_Return;
    case AKEYCODE_TAB:
        *text = QString(QChar('\t'));
        return Qt::Key_Tab;
    case AKEYCODE_DEL:
        return Qt::Key_Backspace;
    case AKEYCODE_FORWARD_DEL:
        return Qt::Key_Delete;
    case AKEYCODE_ESCAPE:
        return Qt::Key_Escape;
    case AKEYCODE_BACK:
        return Qt::Key_Back;
    case AKEYCODE_MENU:
        return Qt::Key_Menu;
    case AKEYCODE_DPAD_LEFT:
        return Qt::Key_Left;
    case AKEYCODE_DPAD_RIGHT:
        return Qt::Key_Right;
    case AKEYCODE_DPAD_UP:
        return Qt::Key_Up;
    case AKEYCODE_DPAD_DOWN:
        return Qt::Key_Down;
    case AKEYCODE_MOVE_HOME:
        return Qt::Key_Home;
    case AKEYCODE_MOVE_END:
        return Qt::Key_End;
    case AKEYCODE_PAGE_UP:
        return Qt::Key_PageUp;
    case AKEYCODE_PAGE_DOWN:
        return Qt::Key_PageDown;
    case AKEYCODE_COMMA:
        *text = QString(QChar(shift ? '<' : ','));
        return shift ? Qt::Key_Less : Qt::Key_Comma;
    case AKEYCODE_PERIOD:
        *text = QString(QChar(shift ? '>' : '.'));
        return shift ? Qt::Key_Greater : Qt::Key_Period;
    case AKEYCODE_MINUS:
        *text = QString(QChar(shift ? '_' : '-'));
        return shift ? Qt::Key_Underscore : Qt::Key_Minus;
    case AKEYCODE_EQUALS:
        *text = QString(QChar(shift ? '+' : '='));
        return shift ? Qt::Key_Plus : Qt::Key_Equal;
    case AKEYCODE_SLASH:
        *text = QString(QChar(shift ? '?' : '/'));
        return shift ? Qt::Key_Question : Qt::Key_Slash;
    case AKEYCODE_SEMICOLON:
        *text = QString(QChar(shift ? ':' : ';'));
        return shift ? Qt::Key_Colon : Qt::Key_Semicolon;
    case AKEYCODE_APOSTROPHE:
        *text = QString(QChar(shift ? '"' : '\''));
        return shift ? Qt::Key_QuoteDbl : Qt::Key_Apostrophe;
    case AKEYCODE_AT:
        *text = QString(QChar('@'));
        return Qt::Key_At;
    case AKEYCODE_PLUS:
        *text = QString(QChar('+'));
        return Qt::Key_Plus;
    default:
        return Qt::Key_unknown;
    }
}

} // namespace

// Text from the on-screen keyboard goes to the window that has the focus, as typed characters.
void QAndroidIntegration::text(const Event &event) {
    QAndroidWindow *top = QAndroidWindow::top();
    if (!top)
        return;
    QWindow *window = QGuiApplication::focusWindow() ? QGuiApplication::focusWindow() : top->window();
    const QString text = QString::fromUtf8(event.text.c_str());
    if (text.isEmpty())
        return;
    QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, text);
    QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyRelease, Qt::Key_unknown, Qt::NoModifier, text);
}

void QAndroidIntegration::key(const Event &event) {
    QAndroidWindow *top = QAndroidWindow::top();
    if (!top)
        return;
    QWindow *window = QGuiApplication::focusWindow() ? QGuiApplication::focusWindow() : top->window();
    Qt::KeyboardModifiers modifiers;
    if (event.meta & AMETA_SHIFT_ON)
        modifiers |= Qt::ShiftModifier;
    if (event.meta & AMETA_CTRL_ON)
        modifiers |= Qt::ControlModifier;
    if (event.meta & AMETA_ALT_ON)
        modifiers |= Qt::AltModifier;
    QString text;
    const int key = qtKey(event.keyCode, modifiers.testFlag(Qt::ShiftModifier), &text);
    if (key == Qt::Key_unknown)
        return;
    const bool press = event.action == AKEY_EVENT_ACTION_DOWN;
    const bool taken = QWindowSystemInterface::handleKeyEvent(window, press ? QEvent::KeyPress : QEvent::KeyRelease,
                                                              key, modifiers, text);
    // Back closes the window on top, as it does in a Qt application whose window does not take the key; a widget
    // that took the press (a search view that closes, say) keeps the window.
    if (key == Qt::Key_Back && press)
        m_backTaken = taken;
    if (key == Qt::Key_Back && !press && !std::exchange(m_backTaken, false))
        QWindowSystemInterface::handleCloseEvent(top->window());
}
