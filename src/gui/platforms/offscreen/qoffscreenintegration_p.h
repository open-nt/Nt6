// MIT License - see LICENSE
#pragma once

#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtGui/qimage.h>

// Headless platform: windows are not shown anywhere, and their contents live in a QImage. Used
// by the tests and wherever there is no display.
class QOffscreenScreen : public QPlatformScreen {
public:
    // 800x600 at the origin, or the first screen of a Qt offscreen configfile (see QOffscreenIntegration).
    explicit QOffscreenScreen(const QRect &geometry = QRect(0, 0, 800, 600));

    QRect geometry() const override { return m_geometry; }
    QString name() const override { return QString::fromLatin1("offscreen"); }
    // 1, or QT_SCALE_FACTOR if that is set.
    qreal devicePixelRatio() const override { return m_ratio; }

private:
    QRect m_geometry;
    qreal m_ratio = 1.0;
};

class QOffscreenWindow : public QPlatformWindow {
public:
    explicit QOffscreenWindow(QWindow *window) : QPlatformWindow(window) {}

    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    quintptr winId() const override { return m_id; }
    void setCursor(Qt::CursorShape shape) override { m_cursor = shape; }
    // The cursor that `window` shows, for tests: its own, or the override cursor of the application.
    static Qt::CursorShape cursorOf(const QWindow *window);
    void setWindowFlags(Qt::WindowFlags flags) override { m_flags = flags; }
    // A maximized or full screen window takes the geometry of its screen, and gets its own back when it is normal.
    void setWindowStates(Qt::WindowStates states) override;
    void setParent(const QPlatformWindow *parent) override { m_parent = parent; }
    // The platform window of the parent window, for tests; null for a top-level window.
    const QPlatformWindow *parent() const { return m_parent; }
    void raise() override { m_stacking = 1; }
    void lower() override { m_stacking = -1; }
    // What reached the platform, for tests: the flags, and 1 or -1 after the last raise() or lower().
    Qt::WindowFlags flags() const { return m_flags; }
    int stacking() const { return m_stacking; }

private:
    Qt::CursorShape m_cursor = Qt::ArrowCursor;
    Qt::WindowFlags m_flags = Qt::Window;
    int m_stacking = 0;
    const QPlatformWindow *m_parent = nullptr;
    QRect m_normalGeometry;
    bool m_filling = false; // the window has the geometry of its screen
    bool m_visible = false;
    quintptr m_id = nextId();
    static quintptr nextId();
};

class QOffscreenBackingStore : public QPlatformBackingStore {
public:
    explicit QOffscreenBackingStore(QWindow *window);
    ~QOffscreenBackingStore() override;

    // The pixels that `window` painted, for tests; null if the window has no backing store.
    static QImage imageOf(const QWindow *window);

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    QImage toImage() const override { return m_image; }

private:
    QImage m_image;
};

class QOffscreenIntegration : public QPlatformIntegration {
public:
    // `options` is what follows "offscreen:" in the platform name. As Qt's offscreen platform,
    // "configfile=<file.json>" gives the screen: the first entry of its "screens" array, with "x", "y",
    // "width" and "height" (QT_QPA_PLATFORM="offscreen:configfile=screens.json"). Without it, or when the
    // file cannot be read, the screen is 800x600. Only the first screen is used.
    explicit QOffscreenIntegration(const QString &options = QString());
    // The screen geometry `options` asks for (above); 800x600 at the origin otherwise.
    static QRect screenGeometryFromOptions(const QString &options);
    ~QOffscreenIntegration() override;

    void initialize() override;
    QPlatformWindow *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    QEglNativePlatform eglPlatform() const override;

    // For tests of what the widgets tell a platform with an on-screen keyboard: made present, this one records it.
    struct InputPanel {
        bool present = false;
        bool visible = false;
        int requests = 0; // to show it
        Qt::InputMethodHints hints;
        QWindow *window = nullptr;
        int minimumHeight = 0;
        QRect item;
    };
    InputPanel inputPanel;
    // For tests of how the application follows the settings of a desktop: what this one says. A test changes them and
    // calls QWindowSystemInterface::handleDesktopSettingsChange().
    struct Desktop {
        QColor accent;
        QString font, iconTheme;
        bool highContrast = false, reducedMotion = false, animations = true;
        QHighContrastColors highContrastColors; // what highContrastColors() says while highContrast is true
        qreal textScale = 1.0;
        bool transparency = true;
    };
    Desktop desktop;
    QColor accentColor() const override { return desktop.accent; }
    QString interfaceFont() const override { return desktop.font; }
    QString iconThemeName() const override { return desktop.iconTheme; }
    bool highContrast() const override { return desktop.highContrast; }
    QHighContrastColors highContrastColors() const override { return desktop.highContrastColors; }
    bool reducedMotion() const override { return desktop.reducedMotion; }
    bool animationsEnabled() const override { return desktop.animations; }
    qreal textScaleFactor() const override { return desktop.textScale; }
    bool transparencyEnabled() const override { return desktop.transparency; }
    int dialogWidthLimit = 0; // for tests of a platform that narrows its dialogs
    bool dialogTitles = true; // and of one that does not show their titles
    bool showsDialogTitles() const override { return dialogTitles; }
    int maximumDialogWidth() const override { return dialogWidthLimit; }
    // The panel of tests that set inputPanel.present, or else that of the input method that QT_IM_MODULE names.
    bool hasInputPanel() const override { return inputPanel.present || QPlatformIntegration::hasInputPanel(); }
    void setInputPanelVisible(bool visible) override {
        inputPanel.visible = visible;
        inputPanel.requests += visible ? 1 : 0;
        QPlatformIntegration::setInputPanelVisible(visible);
    }
    void setInputMethodHints(Qt::InputMethodHints hints) override {
        inputPanel.hints = hints;
        QPlatformIntegration::setInputMethodHints(hints);
    }
    void setInputItem(QWindow *window, int minimumHeight, const QRect &item) override {
        inputPanel.window = window;
        inputPanel.minimumHeight = minimumHeight;
        inputPanel.item = item;
        QPlatformIntegration::setInputItem(window, minimumHeight, item);
    }

private:
    QOffscreenScreen *m_screen;
};
