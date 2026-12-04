// MIT License - see LICENSE
#pragma once

#include "qandroidglue_p.h"
#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformclipboard_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtCore/qpointer.h>
#include <QtCore/qsocketnotifier.h>
#include <QtGui/qimage.h>

#include <memory>
#include <vector>

// The Android platform: one screen, which is the native window of the activity, and software rendering into it. The
// windows of the application share that surface. A window fills it, except a dialog over another window, which keeps
// its size, centred, with the windows below dimmed.
class QAndroidScreen : public QPlatformScreen {
public:
    QAndroidScreen();

    QRect geometry() const override { return m_geometry; }
    // Without the system bars; where the windows are.
    QRect availableGeometry() const override { return m_available; }
    // The same as if there were no keyboard (the same as availableGeometry() before Android 11, which does not say).
    QRect unobstructedGeometry() const { return m_unobstructed; }
    QString name() const override { return QString::fromLatin1("android"); }
    qreal logicalDpiX() const override { return 120.0; }
    qreal logicalDpiY() const override { return 120.0; }
    qreal devicePixelRatio() const override { return m_ratio; }
    QSizeF physicalSize() const override;

    // Reads the size of the native window again; returns whether it changed.
    bool update(ANativeWindow *window);
    QSize pixelSize() const { return m_pixels; }
    // Where the window of the screen begins, in pixels.
    QPoint pixelOrigin() const { return QPoint(qRound(m_available.x() * m_ratio), qRound(m_available.y() * m_ratio)); }
    qreal ratio() const { return m_ratio; }

private:
    QSize m_pixels;
    QRect m_geometry;
    QRect m_available;
    QRect m_unobstructed;
    qreal m_ratio = 1.0;
    int m_dpi = 160;
};

class QAndroidWindow : public QPlatformWindow {
public:
    QAndroidWindow(QWindow *window, QAndroidScreen *screen);
    ~QAndroidWindow() override;

    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void requestActivateWindow() override;
    void raise() override;
    quintptr winId() const override { return m_id; }
    void *eglNativeWindow() const override;
    bool isTopLevel() const { return m_topLevel; }
    // Whether the window is a dialog that is shown over a window that fills the screen.
    bool isOverlay() const;

    // What the window that fills the screen needs, and where its field with the keyboard's text is; returns whether
    // its height may be another.
    bool setInput(int minimumHeight, const QRect &item);
    // How far up the window that fills the screen is slid, so that the field is above the keyboard. A window that is
    // too short for its contents above the keyboard keeps the height it needs, and is slid instead of squeezed.
    int pan() const;

    // Every visible top-level window, the topmost last.
    static std::vector<QAndroidWindow *> &stack();
    static QAndroidWindow *top();
    // The window that a finger coming down at `at` (in dp) goes to, or null; `dismiss` says that it closes that window
    // instead (a tap beside a modal sheet). See routeTouch().
    static QAndroidWindow *touchTarget(const QPointF &at, bool *dismiss);

private:
    bool isDialog() const;
    // Where a dialog of the size that is asked for goes: centred, inside the screen with a margin.
    QRect dialogGeometry(const QRect &wanted) const;
    // Where the window that fills the screen goes: above the keyboard, or as high as its contents need.
    QRect baseGeometry() const;

    QAndroidScreen *m_screen;
    quintptr m_id;
    bool m_topLevel;
    int m_minimumHeight = 0;
    QRect m_inputItem;
    // The size the application last asked a dialog to have. Where the screen leaves less room, as with the keyboard
    // up, the dialog is made smaller, and it takes this size again when the room comes back.
    QSize m_wantedSize;
};

class QAndroidBackingStore : public QPlatformBackingStore {
public:
    QAndroidBackingStore(QWindow *window, QAndroidScreen *screen);
    ~QAndroidBackingStore() override;

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    QImage toImage() const override { return m_image; }

private:
    // The backing store of each window, for the frame is made of those of the windows that show.
    static std::vector<QAndroidBackingStore *> &stores();
    static const QAndroidBackingStore *storeOf(const QWindow *window);

    QAndroidScreen *m_screen;
    QImage m_image;
};

class QAndroidIntegration : public QPlatformIntegration {
public:
    // Waits for the activity's window; returns null if there is no activity (the program was not started by one).
    static QAndroidIntegration *create();
    ~QAndroidIntegration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    QEglNativePlatform eglPlatform() const override;
    QPlatformClipboard *clipboard() const override;
    int maximumDialogWidth() const override;
    bool showsDialogTitles() const override { return false; }
    bool hasInputPanel() const override { return true; }
    Qt::ColorScheme colorScheme() const override {
        return QtAndroid::Glue::instance().nightMode() ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light;
    }
    void setInputPanelVisible(bool visible) override;
    void setInputMethodHints(Qt::InputMethodHints hints) override;
    void setInputItem(QWindow *window, int minimumHeight, const QRect &item) override;
    const char *vulkanSurfaceExtension() const override { return "VK_KHR_android_surface"; }
    quint64 createVulkanSurface(QWindow *window, void *instance,
                                QVulkanGetInstanceProcAddr getInstanceProcAddr) const override;
    // The document picker of the system; see qandroidfiledialog.cpp.
    bool runFileDialog(const QPlatformFileDialogOptions &options, QPlatformFileDialogResult *result) override;

private:
    explicit QAndroidIntegration(ANativeWindow *window);
    void processEvents();
    void touch(const QtAndroid::Event &event);
    void key(const QtAndroid::Event &event);
    void text(const QtAndroid::Event &event);
    void windowChanged();

    std::unique_ptr<QAndroidScreen> m_screen;
    mutable std::unique_ptr<QPlatformClipboard> m_clipboard;
    std::unique_ptr<QSocketNotifier> m_notifier;
    bool m_surfaceLost = false;
    bool m_backTaken = false; // whether the application took the press of Back, so that its release closes nothing
    int m_touchPan = 0; // how far the window was slid when the first finger came down; kept until the last is up
    bool m_dismissingTouch = false; // the fingers that dismissed a sheet are still down
    QPointer<QWindow> m_touchWindow; // the window that the first finger went to; the gesture stays with it
};
