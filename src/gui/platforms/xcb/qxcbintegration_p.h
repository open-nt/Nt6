// MIT License - see LICENSE
#pragma once

#include "qpa/qplatformintegration_p.h"

#include <memory>

class QDesktopPortalSettings;
class QXcbConnection;

// The X11 platform: talks to an X server, or XWayland, with XCB.
class QXcbClipboard;

class QXcbIntegration : public QPlatformIntegration {
public:
    // Returns null, after printing the reason, if there is no display to connect to.
    static QXcbIntegration *create();
    ~QXcbIntegration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    Qt::ColorScheme colorScheme() const override;
    QColor accentColor() const override;
    QString interfaceFont() const override;
    QString iconThemeName() const override;
    bool highContrast() const override;
    bool reducedMotion() const override;
    bool animationsEnabled() const override;
    QPoint cursorPosition() const override;
    void setCursorPosition(const QPoint &pos) override;
    QEglNativePlatform eglPlatform() const override;
    const char *vulkanSurfaceExtension() const override { return "VK_KHR_xcb_surface"; }
    quint64 createVulkanSurface(QWindow *window, void *instance,
                                QVulkanGetInstanceProcAddr getInstanceProcAddr) const override;
    void checkQueuedEvents() override;
    QPlatformClipboard *clipboard() const override;
    bool runFileDialog(const QPlatformFileDialogOptions &options, QPlatformFileDialogResult *result) override;

private:
    explicit QXcbIntegration(std::unique_ptr<QXcbConnection> connection);
    std::unique_ptr<QXcbConnection> m_connection;
    std::unique_ptr<QDesktopPortalSettings> m_portal;
    mutable std::unique_ptr<QXcbClipboard> m_clipboard;
};
