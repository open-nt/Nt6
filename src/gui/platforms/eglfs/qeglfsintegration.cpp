// MIT License - see LICENSE
#include "qeglfsintegration_p.h"

#include "platforms/fb/qfbtty_p.h"
#include "platforms/kms/qkmsdevice_p.h"
#include "qwindow_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qlibrary.h>
#include <QtCore/qtenvironmentvariables.h>
#include <QtGui/qwindow.h>

#include <cstring>

namespace {

constexpr std::uint32_t gbmFormatXrgb8888 = 0x34325258; // GBM_FORMAT_XRGB8888, 'XR24'
constexpr std::uint32_t gbmUseScanout = 1U << 0;
constexpr std::uint32_t gbmUseRendering = 1U << 2;
constexpr std::uint32_t gbmTransferRead = 1U << 0;
constexpr unsigned eglPlatformGbm = 0x31D7; // EGL_PLATFORM_GBM_KHR

union GbmHandle {
    void *ptr;
    std::int32_t s32;
    std::uint32_t u32;
    std::int64_t s64;
    std::uint64_t u64;
};

QSize envSize(const char *width, const char *height) {
    bool okW = false, okH = false;
    const int w = qgetenv(width).toInt(&okW);
    const int h = qgetenv(height).toInt(&okH);
    return okW && okH && w > 0 && h > 0 ? QSize(w, h) : QSize();
}

} // namespace

// libgbm, loaded at run time as libEGL is, so that Nt builds and runs without it.
struct QEglFsGbm {
    void *(*createDevice)(int fd) = nullptr;
    void (*destroyDevice)(void *device) = nullptr;
    void *(*createSurface)(void *device, std::uint32_t width, std::uint32_t height, std::uint32_t format,
                           std::uint32_t flags) = nullptr;
    void (*destroySurface)(void *surface) = nullptr;
    void *(*lockFrontBuffer)(void *surface) = nullptr;
    void (*releaseBuffer)(void *surface, void *bo) = nullptr;
    GbmHandle (*boHandle)(void *bo) = nullptr;
    std::uint32_t (*boStride)(void *bo) = nullptr;
    std::uint32_t (*boWidth)(void *bo) = nullptr;
    std::uint32_t (*boHeight)(void *bo) = nullptr;
    void (*boSetUserData)(void *bo, void *data, void (*destroy)(void *bo, void *data)) = nullptr;
    void *(*boUserData)(void *bo) = nullptr;
    void *(*boMap)(void *bo, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height,
                   std::uint32_t flags, std::uint32_t *stride, void **mapData) = nullptr;
    void (*boUnmap)(void *bo, void *mapData) = nullptr;
    void *device = nullptr;
    QtKmsPrivate::Device *kms = nullptr;

    static std::unique_ptr<QEglFsGbm> load(QtKmsPrivate::Device *kms) {
        static QLibrary *lib = [] {
            auto *l = new QLibrary(QStringLiteral("gbm"), 1);
            if (l->load())
                return l;
            delete l;
            return static_cast<QLibrary *>(nullptr);
        }();
        if (!lib)
            return nullptr;
        auto gbm = std::make_unique<QEglFsGbm>();
        bool ok = true;
        const auto get = [&ok](auto *&function, const char *name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>( // NOLINT
                lib->resolve(name));
            ok = ok && function != nullptr;
        };
        get(gbm->createDevice, "gbm_create_device");
        get(gbm->destroyDevice, "gbm_device_destroy");
        get(gbm->createSurface, "gbm_surface_create");
        get(gbm->destroySurface, "gbm_surface_destroy");
        get(gbm->lockFrontBuffer, "gbm_surface_lock_front_buffer");
        get(gbm->releaseBuffer, "gbm_surface_release_buffer");
        get(gbm->boHandle, "gbm_bo_get_handle");
        get(gbm->boStride, "gbm_bo_get_stride");
        get(gbm->boWidth, "gbm_bo_get_width");
        get(gbm->boHeight, "gbm_bo_get_height");
        get(gbm->boSetUserData, "gbm_bo_set_user_data");
        get(gbm->boUserData, "gbm_bo_get_user_data");
        get(gbm->boMap, "gbm_bo_map");
        get(gbm->boUnmap, "gbm_bo_unmap");
        if (!ok)
            return nullptr;
        gbm->device = gbm->createDevice(kms->fd());
        if (!gbm->device)
            return nullptr;
        gbm->kms = kms;
        return gbm;
    }

    ~QEglFsGbm() {
        if (device)
            destroyDevice(device);
    }

    // The display's framebuffer of a buffer, registered the first time and dropped with the buffer.
    std::uint32_t framebufferOf(void *bo) {
        struct Data {
            QtKmsPrivate::Device *kms;
            std::uint32_t framebuffer;
        };
        if (auto *data = static_cast<Data *>(boUserData(bo)))
            return data->framebuffer;
        const std::uint32_t fb = kms->addFramebuffer(boHandle(bo).u32, static_cast<int>(boWidth(bo)),
                                                     static_cast<int>(boHeight(bo)), boStride(bo), gbmFormatXrgb8888);
        if (!fb)
            return 0;
        boSetUserData(bo, new Data{kms, fb}, [](void *, void *p) {
            auto *data = static_cast<Data *>(p);
            data->kms->removeFramebuffer(data->framebuffer);
            delete data;
        });
        return fb;
    }

    // The pixels of a buffer, for a window that is composed with the others.
    QImage read(void *bo) {
        const auto width = boWidth(bo);
        const auto height = boHeight(bo);
        std::uint32_t stride = 0;
        void *mapData = nullptr;
        void *pixels = boMap(bo, 0, 0, width, height, gbmTransferRead, &stride, &mapData);
        if (!pixels)
            return QImage();
        QImage image(static_cast<int>(width), static_cast<int>(height), QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < image.height(); ++y) {
            const auto *in = static_cast<const std::uint32_t *>(pixels) + static_cast<std::size_t>(y) * (stride / 4);
            auto *out = reinterpret_cast<std::uint32_t *>(image.scanLine(y)); // NOLINT
            for (int x = 0; x < image.width(); ++x)
                out[x] = in[x] | 0xff000000u; // XRGB: the X byte is undefined
        }
        boUnmap(bo, mapData);
        return image;
    }
};

QEglFsIntegration *QEglFsIntegration::create(const QString &options) {
    (void)options;
    std::unique_ptr<QEglFsIntegration> integration(new QEglFsIntegration);
    QString error;
    integration->m_kms = QtKmsPrivate::Device::open(&error);
    if (!integration->m_kms) {
        qWarning("eglfs: %s", qPrintable(error));
        return nullptr;
    }
    integration->m_presenter = std::make_unique<QtKmsPrivate::DumbPresenter>(integration->m_kms.get());
    if (!integration->m_presenter->create()) {
        qWarning("eglfs: %s has no buffers for %s", qPrintable(integration->m_kms->path()),
                 qPrintable(integration->m_kms->outputName()));
        return nullptr;
    }
    integration->m_gbm = QEglFsGbm::load(integration->m_kms.get());
    QSize size = integration->m_kms->size();
    QSizeF physical = integration->m_kms->physicalSize();
    const QSize physicalOverride = envSize("QT_QPA_EGLFS_PHYSICAL_WIDTH", "QT_QPA_EGLFS_PHYSICAL_HEIGHT");
    if (physicalOverride.isValid())
        physical = QSizeF(physicalOverride);
    integration->m_tty = std::make_unique<QFbTty>(QString());
    integration->setFirstWindowFillsScreen(true);
    integration->setScreen(std::make_unique<QFbScreen>(integration->m_kms->outputName(), QRect(QPoint(0, 0), size),
                                                       32, physical));
    return integration.release();
}

QEglFsIntegration::~QEglFsIntegration() {
    m_direct.store(nullptr);
    m_presenter.reset();
    m_gbm.reset();
    m_kms.reset();
}

void QEglFsIntegration::initialize() {
    // A black frame sets the mode, so that the cursor plane and the first flips have a screen to work on.
    {
        std::lock_guard<std::mutex> lock(m_displayMutex);
        QImage black(m_kms->size(), QImage::Format_ARGB32_Premultiplied);
        black.fill(Qt::black);
        m_presenter->present(black, QRegion(black.rect()));
    }
    QFbIntegration::initialize();
}

QEglNativePlatform QEglFsIntegration::eglPlatform() const {
    if (!m_gbm)
        return QFbIntegration::eglPlatform();
    QEglNativePlatform native;
    native.platform = eglPlatformGbm;
    native.display = m_gbm->device;
    native.windowSurfaces = true;
    native.visualId = gbmFormatXrgb8888;
    return native;
}

QFbWindow *QEglFsIntegration::createFbWindow(QWindow *window) { return new QEglFsWindow(window, this); }

void *QEglFsIntegration::gbmSurfaceFor(QEglFsWindow *window) {
    if (!m_gbm)
        return nullptr;
    if (!window->gbmSurface) {
        // A window that fills the screen gets a buffer the display can flip to; others are read back.
        const QSize size = window->geometry().size() * window->window()->devicePixelRatio();
        const QSize s = size.isEmpty() ? m_kms->size() : size;
        window->gbmSurface = m_gbm->createSurface(m_gbm->device, static_cast<std::uint32_t>(s.width()),
                                                  static_cast<std::uint32_t>(s.height()), gbmFormatXrgb8888,
                                                  gbmUseScanout | gbmUseRendering);
        window->surfaceSize = s;
        if (!window->gbmSurface)
            qWarning("eglfs: cannot make a GBM surface of %dx%d", s.width(), s.height());
        scheduleCompose();
    }
    return window->gbmSurface;
}

void QEglFsIntegration::releaseGbmSurface(QEglFsWindow *window) {
    if (m_direct.load() == window->window())
        m_direct.store(nullptr);
    if (!window->gbmSurface)
        return;
    std::lock_guard<std::mutex> lock(m_displayMutex);
    if (window->frontBuffer)
        m_gbm->releaseBuffer(window->gbmSurface, window->frontBuffer);
    window->frontBuffer = nullptr;
    m_gbm->destroySurface(window->gbmSurface);
    window->gbmSurface = nullptr;
    m_presenter->invalidate();
}

QRegion QEglFsIntegration::aboutToCompose() {
    // The topmost window is shown straight from its buffers when it fills the screen and renders with OpenGL.
    QWindow *direct = nullptr;
    if (const auto *top = static_cast<const QEglFsWindow *>(topWindow()))
        if (top->gbmSurface && top->screenGeometry() == screen()->geometry() &&
            top->surfaceSize == m_kms->size())
            direct = top->window();
    QWindow *before = m_direct.exchange(direct);
    if (before && !direct) {
        // The composed frames take the screen back: both buffers have to be drawn whole.
        std::lock_guard<std::mutex> lock(m_displayMutex);
        m_presenter->invalidate();
        return QRegion(screen()->geometry());
    }
    return QRegion();
}

void QEglFsIntegration::present(const QImage &frame, const QRegion &region) {
    std::lock_guard<std::mutex> lock(m_displayMutex);
    m_presenter->present(frame, region);
}

void QEglFsIntegration::windowSurfaceSwapped(QWindow *window) {
    auto *platform = static_cast<QEglFsWindow *>(QtPrivate::GuiAccess::platformWindow(window));
    if (!m_gbm || !platform || !platform->gbmSurface)
        return;
    void *bo = m_gbm->lockFrontBuffer(platform->gbmSurface);
    if (!bo)
        return;
    if (m_direct.load() == window) {
        std::lock_guard<std::mutex> lock(m_displayMutex);
        const std::uint32_t fb = m_gbm->framebufferOf(bo);
        if (fb && m_kms->show(fb)) {
            // The flip is done: the buffer shown before is free for the next frame.
            if (platform->frontBuffer)
                m_gbm->releaseBuffer(platform->gbmSurface, platform->frontBuffer);
            platform->frontBuffer = bo;
            return;
        }
    }
    // Composed with the other windows: read the frame back, and give the buffer back at once.
    QImage frame = m_gbm->read(bo);
    frame.setDevicePixelRatio(window->devicePixelRatio());
    m_gbm->releaseBuffer(platform->gbmSurface, bo);
    presentOpenGLFrame(window, frame);
}

bool QEglFsIntegration::updateHardwareCursor(const QPointF &pos, bool visible) {
    std::lock_guard<std::mutex> lock(m_displayMutex);
    if (!visible) {
        if (m_cursorPlane)
            m_kms->hideCursor();
        return m_cursorPlane;
    }
    if (!m_cursorPlane)
        m_cursorPlane = m_kms->setCursor(cursorImage());
    if (m_cursorPlane)
        m_kms->moveCursor(static_cast<int>(pos.x()), static_cast<int>(pos.y()));
    return m_cursorPlane;
}

QEglFsWindow::~QEglFsWindow() { static_cast<QEglFsIntegration *>(m_integration)->releaseGbmSurface(this); }

void *QEglFsWindow::eglNativeWindow() const {
    return static_cast<QEglFsIntegration *>(m_integration)->gbmSurfaceFor(const_cast<QEglFsWindow *>(this));
}
