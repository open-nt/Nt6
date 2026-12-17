// MIT License - see LICENSE
#pragma once

// The eglfs platform: the screen of a DRM/KMS display, with OpenGL through EGL on GBM, as Qt's eglfs with its KMS
// backend (eglfs_kms). As there, the first top-level window takes the whole screen, and an OpenGL window that fills
// the screen is shown straight from its buffers, which the display flips to. Other windows (widgets, dialogs,
// popups, and an OpenGL window while a popup covers it) are composed in memory and shown in buffers of the display,
// with the mouse cursor on the display's cursor plane when it has one.
//
// The display is chosen and configured as Qt's eglfs_kms does it, with QT_QPA_EGLFS_KMS_CONFIG (see
// qkmsdevice_p.h). The other variables are Qt's: QT_QPA_EGLFS_PHYSICAL_WIDTH and QT_QPA_EGLFS_PHYSICAL_HEIGHT (the
// size in millimetres), QT_QPA_EGLFS_HIDECURSOR and QT_QPA_EGLFS_DISABLE_INPUT. Without libgbm, or with an EGL
// library that cannot drive the device, OpenGL renders without a window system and its frames are composed with
// the other windows.

#include "platforms/fb/qfbintegration_p.h"

#include <atomic>
#include <memory>
#include <mutex>

class QFbTty;
class QEglFsWindow;
struct QEglFsGbm;

namespace QtKmsPrivate {
class Device;
class DumbPresenter;
} // namespace QtKmsPrivate

class QEglFsIntegration : public QFbIntegration {
public:
    static QEglFsIntegration *create(const QString &options);
    ~QEglFsIntegration() override;

    void initialize() override;
    QEglNativePlatform eglPlatform() const override;
    void windowSurfaceSwapped(QWindow *window) override;

    // The GBM surface of a window that renders with OpenGL, made the first time EGL asks for it.
    void *gbmSurfaceFor(QEglFsWindow *window);
    void releaseGbmSurface(QEglFsWindow *window);
    // Whether OpenGL windows get GBM surfaces (libgbm was found).
    bool hasGbm() const { return m_gbm != nullptr; }

protected:
    void present(const QImage &frame, const QRegion &region) override;
    const char *platformKey() const override { return "eglfs"; }
    QFbWindow *createFbWindow(QWindow *window) override;
    bool screenTaken() const override { return m_direct.load() != nullptr; }
    QRegion aboutToCompose() override;
    bool updateHardwareCursor(const QPointF &pos, bool visible) override;

private:
    QEglFsIntegration() = default;

    std::unique_ptr<QtKmsPrivate::Device> m_kms;
    std::unique_ptr<QtKmsPrivate::DumbPresenter> m_presenter;
    std::unique_ptr<QFbTty> m_tty;
    std::unique_ptr<QEglFsGbm> m_gbm;
    std::mutex m_displayMutex; // the display, which a render thread flips while the GUI thread may present
    // The OpenGL window shown straight from its buffers: the topmost window, filling the screen, with a GBM surface.
    std::atomic<QWindow *> m_direct{nullptr};
    bool m_cursorPlane = false;
};

class QEglFsWindow : public QFbWindow {
public:
    QEglFsWindow(QWindow *window, QEglFsIntegration *integration) : QFbWindow(window, integration) {}
    ~QEglFsWindow() override;

    void *eglNativeWindow() const override;

    void *gbmSurface = nullptr;
    void *frontBuffer = nullptr; // the gbm_bo on the screen, or last read back
    QSize surfaceSize;
};
