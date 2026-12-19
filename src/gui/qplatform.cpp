// MIT License - see LICENSE
#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatforminputcontext_p.h"

#include "qwindow_p.h"
#include "qpa/qplatformintegration_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include "platforms/offscreen/qoffscreenintegration_p.h"
#ifdef NT_HAVE_XCB
#include "platforms/xcb/qxcbintegration_p.h"
#endif
#ifdef NT_HAVE_SSD1322
#include "platforms/ssd1322/qssd1322integration_p.h"
#endif
#ifdef NT_HAVE_LINUXFB
#include "platforms/linuxfb/qlinuxfbintegration_p.h"
#endif
#ifdef NT_HAVE_EGLFS
#include "platforms/eglfs/qeglfsintegration_p.h"
#endif
#ifdef NT_HAVE_WAYLAND_CLIENT
#include "platforms/wayland/qwaylandclientintegration_p.h"
#endif
#ifdef NT_HAVE_ZEPHYR_DISPLAY
#include "platforms/zephyr/qzephyrintegration_p.h"
#endif
#ifdef __ANDROID__
#include "platforms/android/qandroidintegration_p.h"
#endif
#ifdef _WIN32
#include "platforms/windows/qwindowsintegration_p.h"
#endif
#ifdef __EMSCRIPTEN__
#include "platforms/wasm/qwasmintegration_p.h"
#endif
#if defined(__APPLE__) && defined(NT_HAVE_COCOA)
#include "platforms/cocoa/qcocoaintegration_p.h"
#endif

#include <QtCore/qdebug.h>
#include <QtCore/qmimedatabase.h>

QPlatformScreen::~QPlatformScreen() = default;

QSizeF QPlatformScreen::physicalSize() const {
    const QRect g = geometry();
    return QSizeF(g.width() * 25.4 / logicalDpiX(), g.height() * 25.4 / logicalDpiY());
}

QPlatformWindow::~QPlatformWindow() = default;
QPlatformBackingStore::~QPlatformBackingStore() = default;
QPlatformIntegration::~QPlatformIntegration() = default;

QPoint QPlatformIntegration::cursorPosition() const { return QtPrivate::GuiAccess::cursorPosition(); }

QPlatformInputContext *QPlatformIntegration::inputContext() const {
    return QtPrivate::GuiAccess::defaultInputContext();
}

bool QPlatformIntegration::hasInputPanel() const {
    const QPlatformInputContext *context = inputContext();
    return context && context->hasInputPanel();
}

void QPlatformIntegration::setInputPanelVisible(bool visible) {
    if (QPlatformInputContext *context = inputContext())
        visible ? context->showInputPanel() : context->hideInputPanel();
}

void QPlatformIntegration::setInputMethodHints(Qt::InputMethodHints hints) {
    if (QPlatformInputContext *context = inputContext())
        context->setInputMethodHints(hints);
}

void QPlatformIntegration::setInputItem(QWindow *window, int minimumHeight, const QRect &item) {
    if (QPlatformInputContext *context = inputContext())
        context->setInputItem(window, minimumHeight, item);
}

void QPlatformIntegration::setCursorPosition(const QPoint &pos) { QtPrivate::GuiAccess::setCursorPosition(pos); }

quint64 QPlatformIntegration::createVulkanSurface(QWindow *window, void *instance,
                                                  QVulkanGetInstanceProcAddr getInstanceProcAddr) const {
    (void)window;
    (void)instance;
    (void)getInstanceProcAddr;
    return 0;
}

namespace QtPrivate {

QStringList nameFilterPatterns(const QString &filter) {
    QString inner = filter;
    const qsizetype open = filter.lastIndexOf(QLatin1Char('('));
    const qsizetype close = filter.lastIndexOf(QLatin1Char(')'));
    if (open >= 0 && close > open)
        inner = filter.mid(open + 1, close - open - 1);
    QStringList patterns;
    for (const QString &part : inner.split(QLatin1Char(' ')))
        if (!part.trimmed().isEmpty())
            patterns.append(part.trimmed());
    if (patterns.isEmpty())
        patterns.append(QStringLiteral("*"));
    return patterns;
}

QStringList nameFilterMimeTypes(const QString &filter) {
    const auto anyType = [] { return QStringList{QStringLiteral("*/*")}; };
    const QMimeDatabase database;
    QStringList types;
    for (const QString &pattern : nameFilterPatterns(filter)) {
        // "*.json" names the files "<anything>.json"; any other wildcard has no single type.
        QString name = pattern.startsWith(QLatin1String("*.")) ? QStringLiteral("x") + pattern.mid(1) : pattern;
        if (name.contains(QLatin1Char('*')) || name.contains(QLatin1Char('?')) || name.contains(QLatin1Char('[')))
            return anyType();
        const QList<QMimeType> found = database.mimeTypesForFileName(name);
        if (found.isEmpty())
            return anyType();
        const QString type = found.constFirst().name();
        if (!types.contains(type))
            types.append(type);
    }
    return types;
}

QStringList availablePlatforms() {
    QStringList names;
#ifdef __EMSCRIPTEN__
    names.append(QString::fromLatin1("wasm"));
#endif
#ifdef _WIN32
    names.append(QString::fromLatin1("windows"));
#endif
#if defined(__APPLE__) && defined(NT_HAVE_COCOA)
    names.append(QString::fromLatin1("cocoa"));
#endif
#ifdef NT_HAVE_XCB
    names.append(QString::fromLatin1("xcb"));
#endif
#ifdef NT_HAVE_ZEPHYR_DISPLAY
    if (QZephyrIntegration::hasDisplay())
        names.append(QString::fromLatin1("zephyr"));
#endif
#ifdef __ANDROID__
    names.append(QString::fromLatin1("android"));
#endif
#ifdef NT_HAVE_WAYLAND_CLIENT
    names.append(QString::fromLatin1("wayland"));
#endif
#ifdef NT_HAVE_EGLFS
    names.append(QString::fromLatin1("eglfs"));
#endif
#ifdef NT_HAVE_LINUXFB
    names.append(QString::fromLatin1("linuxfb"));
#endif
#ifdef NT_HAVE_SSD1322
    names.append(QString::fromLatin1("ssd1322"));
#endif
    names.append(QString::fromLatin1("offscreen"));
    return names;
}

QPlatformIntegration *createPlatformIntegration(const QString &name, int &argc, char **argv, const QString &options) {
    (void)argc;
    (void)argv;
    (void)options;
    const QString key = name.toLower();
    if (key == QString::fromLatin1("offscreen"))
        return new QOffscreenIntegration(options);
#ifdef _WIN32
    if (key == QString::fromLatin1("windows"))
        return new QWindowsIntegration;
#endif
#if defined(__APPLE__) && defined(NT_HAVE_COCOA)
    if (key == QString::fromLatin1("cocoa"))
        return new QCocoaIntegration;
#endif
#ifdef __EMSCRIPTEN__
    if (key == QString::fromLatin1("wasm"))
        return new QWasmIntegration;
#endif
#ifdef NT_HAVE_SSD1322
    if (key == QString::fromLatin1("ssd1322"))
        return QSsd1322Integration::create(options);
#endif
#ifdef NT_HAVE_LINUXFB
    if (key == QString::fromLatin1("linuxfb"))
        return QLinuxFbIntegration::create(options);
#endif
#ifdef NT_HAVE_EGLFS
    if (key == QString::fromLatin1("eglfs"))
        return QEglFsIntegration::create(options);
#endif
#ifdef NT_HAVE_WAYLAND_CLIENT
    // Qt's wayland-egl is the same platform: OpenGL there goes through the same windows.
    if (key == QString::fromLatin1("wayland") || key == QString::fromLatin1("wayland-egl"))
        return QtWaylandClientPrivate::Integration::create(options.split(QChar(','), Qt::SkipEmptyParts));
#endif
#ifdef NT_HAVE_ZEPHYR_DISPLAY
    if (key == QString::fromLatin1("zephyr"))
        return QZephyrIntegration::create();
#endif
#ifdef __ANDROID__
    if (key == QString::fromLatin1("android"))
        return QAndroidIntegration::create();
#endif
#ifdef NT_HAVE_XCB
    if (key == QString::fromLatin1("xcb"))
        return QXcbIntegration::create();
#endif
    return nullptr;
}

} // namespace QtPrivate
