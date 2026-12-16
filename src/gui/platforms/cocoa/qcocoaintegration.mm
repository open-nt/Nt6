// MIT License - see LICENSE
#include "qcocoaintegration_p.h"

#include "qcocoacontext_p.h"

#include "dispatcher.h"
#include "qpa/qwindowsysteminterface_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qmimedata.h>
#include <QtGui/qcolor.h>

#import <CoreGraphics/CoreGraphics.h>

#include <algorithm>
#include <cmath>
#include <poll.h>

// The subtype of the event of AppKit that only wakes the wait of the event loop up.
static const short kNtWakeSubtype = 0x4E74; // "Nt"

namespace {

QString fromNSString(NSString *string) {
    if (!string)
        return QString();
    const NSUInteger length = string.length;
    QString result(static_cast<qsizetype>(length), Qt::Uninitialized);
    [string getCharacters:reinterpret_cast<unichar *>(result.data()) range:NSMakeRange(0, length)];
    return result;
}

NSString *toNSString(const QString &string) {
    return [NSString stringWithCharacters:reinterpret_cast<const unichar *>(string.utf16())
                                   length:static_cast<NSUInteger>(string.size())];
}

QCocoaContext *g_context = nullptr;

void postWakeEvent() {
    NSEvent *wake = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                       location:NSZeroPoint
                                  modifierFlags:0
                                      timestamp:0
                                   windowNumber:0
                                        context:nil
                                        subtype:kNtWakeSubtype
                                          data1:0
                                          data2:0];
    [NSApp postEvent:wake atStart:NO];
}

bool isWakeEvent(NSEvent *event) {
    return event.type == NSEventTypeApplicationDefined && event.subtype == kNtWakeSubtype;
}

void descriptorReady(CFFileDescriptorRef descriptor, CFOptionFlags flags, void *info) {
    (void)descriptor;
    (void)flags;
    (void)info;
    postWakeEvent();
}

// Hands the events of AppKit that are waiting to their windows, a bounded number of them so that the loop of Nt keeps
// its turn. Returns whether any went to a window.
bool dispatchPending() {
    bool dispatched = false;
    for (int i = 0; i < 64; ++i) {
        NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                            untilDate:[NSDate distantPast]
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];
        if (!event)
            break;
        if (isWakeEvent(event))
            continue;
        [NSApp sendEvent:event];
        dispatched = true;
    }
    if (dispatched)
        [NSApp updateWindows];
    return dispatched;
}

// The wait of the event loop of Nt. On the main thread it waits in AppKit, which delivers the events of macOS, and
// AppKit watches the descriptors of Nt for it; any other thread polls.
int cocoaWait(pollfd *fds, unsigned long count, int timeoutMs, bool *dispatched) {
    if (!NSApp || ![NSThread isMainThread])
        return ::poll(fds, static_cast<nfds_t>(count), timeoutMs);
    @autoreleasepool {
        if (dispatchPending()) {
            *dispatched = true;
            return ::poll(fds, static_cast<nfds_t>(count), 0);
        }
        const int ready = ::poll(fds, static_cast<nfds_t>(count), 0);
        if (ready != 0 || timeoutMs == 0)
            return ready;

        // Each descriptor posts the event that wakes the wait when it is ready.
        std::vector<CFFileDescriptorRef> descriptors;
        std::vector<CFRunLoopSourceRef> sources;
        CFRunLoopRef loop = CFRunLoopGetCurrent();
        for (unsigned long i = 0; i < count; ++i) {
            CFOptionFlags callbacks = 0;
            if (fds[i].events & (POLLIN | POLLPRI))
                callbacks |= kCFFileDescriptorReadCallBack;
            if (fds[i].events & POLLOUT)
                callbacks |= kCFFileDescriptorWriteCallBack;
            if (!callbacks)
                continue;
            CFFileDescriptorRef descriptor =
                CFFileDescriptorCreate(kCFAllocatorDefault, fds[i].fd, false, descriptorReady, nullptr);
            if (!descriptor)
                continue;
            CFFileDescriptorEnableCallBacks(descriptor, callbacks);
            CFRunLoopSourceRef source = CFFileDescriptorCreateRunLoopSource(kCFAllocatorDefault, descriptor, 0);
            if (source)
                CFRunLoopAddSource(loop, source, kCFRunLoopDefaultMode);
            descriptors.push_back(descriptor);
            sources.push_back(source);
        }

        NSDate *until = timeoutMs < 0 ? [NSDate distantFuture]
                                      : [NSDate dateWithTimeIntervalSinceNow:static_cast<double>(timeoutMs) / 1000.0];
        NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                            untilDate:until
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];

        for (std::size_t i = 0; i < descriptors.size(); ++i) {
            if (sources[i]) {
                CFRunLoopRemoveSource(loop, sources[i], kCFRunLoopDefaultMode);
                CFRelease(sources[i]);
            }
            CFFileDescriptorInvalidate(descriptors[i]);
            CFRelease(descriptors[i]);
        }
        if (event && !isWakeEvent(event)) {
            [NSApp sendEvent:event];
            dispatchPending();
            *dispatched = true;
        }
        return ::poll(fds, static_cast<nfds_t>(count), 0);
    }
}

QCocoaScreen *makeScreen(NSScreen *screen) {
    auto *result = new QCocoaScreen;
    NSNumber *number = screen.deviceDescription[@"NSScreenNumber"];
    result->display = number.unsignedIntValue;
    result->m_name = fromNSString(screen.localizedName);
    result->m_geometry = QCocoaContext::toNt(screen.frame);
    result->m_available = QCocoaContext::toNt(screen.visibleFrame);
    result->m_ratio = screen.backingScaleFactor > 0 ? screen.backingScaleFactor : 1.0;
    const CGSize millimetres = CGDisplayScreenSize(result->display);
    if (millimetres.width > 0 && millimetres.height > 0)
        result->m_physicalSize = QSizeF(millimetres.width, millimetres.height);
    else
        result->m_physicalSize = QSizeF(result->m_geometry.width() * 25.4 / 72.0,
                                        result->m_geometry.height() * 25.4 / 72.0);
    return result;
}

} // namespace

// Quits the application of Nt when macOS asks it to quit: Quit in the menu, the Dock, logging out.
@interface QNtCocoaAppDelegate : NSObject <NSApplicationDelegate>
@end

@implementation QNtCocoaAppDelegate
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    (void)sender;
    QCoreApplication::quit();
    return NSTerminateCancel; // the loop of Nt ends, and main() returns
}

- (void)applicationDidBecomeActive:(NSNotification *)notification {
    (void)notification;
    if (g_context)
        g_context->clipboard()->checkForeignChange();
}
@end

// Follows the appearance, the colors and the accessibility settings of macOS, and its displays.
@interface QNtCocoaObserver : NSObject
- (void)start;
- (void)stop;
@end

@implementation QNtCocoaObserver

- (void)start {
    [NSApp addObserver:self forKeyPath:@"effectiveAppearance" options:NSKeyValueObservingOptionNew context:nullptr];
    NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
    [center addObserver:self
               selector:@selector(screensChanged:)
                   name:NSApplicationDidChangeScreenParametersNotification
                 object:nil];
    [center addObserver:self selector:@selector(settingsChanged:) name:NSSystemColorsDidChangeNotification object:nil];
    NSNotificationCenter *workspace = NSWorkspace.sharedWorkspace.notificationCenter;
    [workspace addObserver:self
                  selector:@selector(settingsChanged:)
                      name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                    object:nil];
}

- (void)stop {
    [NSApp removeObserver:self forKeyPath:@"effectiveAppearance"];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:self];
}

- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary<NSKeyValueChangeKey, id> *)change
                       context:(void *)context {
    (void)keyPath;
    (void)object;
    (void)change;
    (void)context;
    QWindowSystemInterface::handleColorSchemeChange(QCocoaContext::systemColorScheme());
    QWindowSystemInterface::handleDesktopSettingsChange();
}

- (void)screensChanged:(NSNotification *)notification {
    (void)notification;
    if (g_context)
        g_context->updateScreens();
}

- (void)settingsChanged:(NSNotification *)notification {
    (void)notification;
    QWindowSystemInterface::handleDesktopSettingsChange();
}

@end

QCocoaContext::QCocoaContext() { g_context = this; }

QCocoaContext::~QCocoaContext() {
    QtPrivate::setNativeWait(nullptr);
    if (m_observer)
        [static_cast<QNtCocoaObserver *>(m_observer) stop];
    // QGuiApplication has removed the screens already.
    m_clipboard.reset();
    if (g_context == this)
        g_context = nullptr;
}

void QCocoaContext::start() {
    @autoreleasepool {
        [NSApplication sharedApplication];
        // A program that is not in an app bundle is otherwise a background one, without a Dock icon or a menu.
        if (NSApp.activationPolicy != NSApplicationActivationPolicyRegular)
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        static QNtCocoaAppDelegate *delegate = [[QNtCocoaAppDelegate alloc] init];
        if (!NSApp.delegate)
            NSApp.delegate = delegate;

        if (!NSApp.mainMenu) {
            NSString *name = NSProcessInfo.processInfo.processName;
            NSMenu *bar = [[NSMenu alloc] init];
            NSMenuItem *appItem = [[NSMenuItem alloc] init];
            [bar addItem:appItem];
            NSMenu *appMenu = [[NSMenu alloc] initWithTitle:name];
            [appMenu addItemWithTitle:[@"Hide " stringByAppendingString:name]
                               action:@selector(hide:)
                        keyEquivalent:@"h"];
            NSMenuItem *others = [appMenu addItemWithTitle:@"Hide Others"
                                                    action:@selector(hideOtherApplications:)
                                             keyEquivalent:@"h"];
            others.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
            [appMenu addItemWithTitle:@"Show All" action:@selector(unhideAllApplications:) keyEquivalent:@""];
            [appMenu addItem:[NSMenuItem separatorItem]];
            [appMenu addItemWithTitle:[@"Quit " stringByAppendingString:name]
                               action:@selector(terminate:)
                        keyEquivalent:@"q"];
            appItem.submenu = appMenu;
            NSApp.mainMenu = bar;
        }
        [NSApp finishLaunching];

        auto *observer = [[QNtCocoaObserver alloc] init];
        [observer start];
        m_observer = observer;
    }
    updateScreens();
    QtPrivate::setNativeWait(cocoaWait);
}

void QCocoaContext::activateOnce() {
    if (m_activated)
        return;
    m_activated = true;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    [NSApp activateIgnoringOtherApps:YES];
#pragma clang diagnostic pop
}

qreal QCocoaContext::primaryHeight() {
    NSArray<NSScreen *> *screens = NSScreen.screens;
    return screens.count > 0 ? screens.firstObject.frame.size.height : 0.0;
}

QRect QCocoaContext::toNt(NSRect rect) {
    const qreal top = primaryHeight() - rect.origin.y - rect.size.height;
    return QRect(static_cast<int>(std::lround(rect.origin.x)), static_cast<int>(std::lround(top)),
                 static_cast<int>(std::lround(rect.size.width)), static_cast<int>(std::lround(rect.size.height)));
}

NSRect QCocoaContext::toCocoa(const QRect &rect) {
    return NSMakeRect(rect.x(), primaryHeight() - rect.y() - rect.height(), rect.width(), rect.height());
}

QPointF QCocoaContext::toNt(NSPoint point) { return QPointF(point.x, primaryHeight() - point.y); }

void QCocoaContext::updateScreens() {
    // AppKit lists the primary display, the one with the menu bar, first.
    std::vector<std::unique_ptr<QCocoaScreen>> old = std::move(m_screens);
    m_screens.clear();
    std::vector<QCocoaScreen *> added;
    std::vector<QCocoaScreen *> changed;
    for (NSScreen *nsScreen in NSScreen.screens) {
        std::unique_ptr<QCocoaScreen> fresh(makeScreen(nsScreen));
        const auto same = std::find_if(old.begin(), old.end(), [&](const std::unique_ptr<QCocoaScreen> &s) {
            return s && s->display == fresh->display;
        });
        if (same != old.end()) {
            std::unique_ptr<QCocoaScreen> kept = std::move(*same);
            const bool differs = kept->m_geometry != fresh->m_geometry || kept->m_available != fresh->m_available ||
                                 kept->m_ratio != fresh->m_ratio;
            kept->m_name = fresh->m_name;
            kept->m_geometry = fresh->m_geometry;
            kept->m_available = fresh->m_available;
            kept->m_ratio = fresh->m_ratio;
            kept->m_physicalSize = fresh->m_physicalSize;
            if (differs)
                changed.push_back(kept.get());
            m_screens.push_back(std::move(kept));
        } else {
            added.push_back(fresh.get());
            m_screens.push_back(std::move(fresh));
        }
    }
    for (QCocoaScreen *screen : added)
        QWindowSystemInterface::handleScreenAdded(screen);
    for (QCocoaScreen *screen : changed)
        QWindowSystemInterface::handleScreenGeometryChange(screen);
    for (auto &gone : old)
        if (gone)
            QWindowSystemInterface::handleScreenRemoved(gone.get());
}

QCocoaScreen *QCocoaContext::primaryScreen() const { return m_screens.empty() ? nullptr : m_screens.front().get(); }

QCocoaScreen *QCocoaContext::screenOf(NSScreen *screen) const {
    NSNumber *number = screen.deviceDescription[@"NSScreenNumber"];
    for (const auto &s : m_screens)
        if (s->display == number.unsignedIntValue)
            return s.get();
    return primaryScreen();
}

QCocoaScreen *QCocoaContext::screenFor(const QRect &rect) const {
    QCocoaScreen *best = nullptr;
    long long bestArea = 0;
    for (const auto &screen : m_screens) {
        const QRect common = screen->m_geometry.intersected(rect);
        const long long area =
            common.isEmpty() ? 0 : static_cast<long long>(common.width()) * static_cast<long long>(common.height());
        if (area > bestArea) {
            best = screen.get();
            bestArea = area;
        }
    }
    return best ? best : primaryScreen();
}

void QCocoaContext::remove(QCocoaWindow *window) {
    m_windows.erase(std::remove(m_windows.begin(), m_windows.end(), window), m_windows.end());
}

bool QCocoaContext::contains(const QCocoaWindow *window) const {
    return std::find(m_windows.begin(), m_windows.end(), window) != m_windows.end();
}

QCocoaClipboard *QCocoaContext::clipboard() {
    if (!m_clipboard)
        m_clipboard = std::make_unique<QCocoaClipboard>();
    return m_clipboard.get();
}

Qt::ColorScheme QCocoaContext::systemColorScheme() {
    if (!NSApp)
        return Qt::ColorScheme::Unknown;
    NSArray<NSAppearanceName> *names = @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ];
    NSAppearanceName match = [NSApp.effectiveAppearance bestMatchFromAppearancesWithNames:names];
    if ([match isEqualToString:NSAppearanceNameDarkAqua])
        return Qt::ColorScheme::Dark;
    if ([match isEqualToString:NSAppearanceNameAqua])
        return Qt::ColorScheme::Light;
    return Qt::ColorScheme::Unknown;
}

QCocoaClipboard::QCocoaClipboard() = default;

QCocoaClipboard::~QCocoaClipboard() = default;

bool QCocoaClipboard::ownsMode(QClipboard::Mode mode) const {
    return mode == QClipboard::Clipboard && m_ownChangeCount >= 0 &&
           m_ownChangeCount == static_cast<long>(NSPasteboard.generalPasteboard.changeCount);
}

QMimeData *QCocoaClipboard::mimeData(QClipboard::Mode mode) {
    if (mode != QClipboard::Clipboard)
        return nullptr;
    if (ownsMode(mode))
        return QPlatformClipboard::mimeData(mode);
    m_foreign = std::make_unique<QMimeData>();
    @autoreleasepool {
        NSPasteboard *board = NSPasteboard.generalPasteboard;
        m_seenChangeCount = static_cast<long>(board.changeCount);
        if (NSString *text = [board stringForType:NSPasteboardTypeString])
            m_foreign->setText(fromNSString(text));
    }
    return m_foreign.get();
}

void QCocoaClipboard::setMimeData(QMimeData *data, QClipboard::Mode mode) {
    if (mode != QClipboard::Clipboard) {
        delete data;
        return;
    }
    @autoreleasepool {
        NSPasteboard *board = NSPasteboard.generalPasteboard;
        [board clearContents];
        if (data && data->hasText())
            [board setString:toNSString(data->text()) forType:NSPasteboardTypeString];
        m_ownChangeCount = static_cast<long>(board.changeCount);
        m_seenChangeCount = m_ownChangeCount;
    }
    // Keeps the data, with all its formats, and announces the change.
    QPlatformClipboard::setMimeData(data, mode);
}

void QCocoaClipboard::checkForeignChange() {
    const auto count = static_cast<long>(NSPasteboard.generalPasteboard.changeCount);
    if (count == m_seenChangeCount)
        return;
    m_seenChangeCount = count;
    if (!ownsMode(QClipboard::Clipboard))
        QPlatformClipboard::emitChanged(QClipboard::Clipboard);
}

QCocoaIntegration::QCocoaIntegration() : m_context(std::make_unique<QCocoaContext>()) {}

QCocoaIntegration::~QCocoaIntegration() = default;

void QCocoaIntegration::initialize() { m_context->start(); }

QPlatformWindow *QCocoaIntegration::createPlatformWindow(QWindow *window) const {
    return new QCocoaWindow(window, m_context.get());
}

QPlatformBackingStore *QCocoaIntegration::createPlatformBackingStore(QWindow *window) const {
    return new QCocoaBackingStore(window);
}

Qt::ColorScheme QCocoaIntegration::colorScheme() const { return QCocoaContext::systemColorScheme(); }

// The accent that the user chose in System Settings, Appearance; macOS gives one even if the user has not chosen.
QColor QCocoaIntegration::accentColor() const {
    @autoreleasepool {
        NSColor *accent = [NSColor.controlAccentColor colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
        if (!accent)
            return QColor();
        return QColor::fromRgbF(accent.redComponent, accent.greenComponent, accent.blueComponent);
    }
}

// The font of the interface of macOS, at the size of its controls: 13 points, which are 13 pixels at 72 dots an inch.
QString QCocoaIntegration::interfaceFont() const { return QStringLiteral("Helvetica Neue 13"); }

// System Settings, Accessibility, Display: Increase contrast.
bool QCocoaIntegration::highContrast() const {
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast;
}

// System Settings, Accessibility, Display: Reduce motion.
bool QCocoaIntegration::reducedMotion() const {
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
}

// System Settings, Accessibility, Display: Reduce transparency.
bool QCocoaIntegration::transparencyEnabled() const {
    return !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency;
}

QPoint QCocoaIntegration::cursorPosition() const {
    return QCocoaContext::toNt(NSEvent.mouseLocation).toPoint();
}

void QCocoaIntegration::setCursorPosition(const QPoint &pos) {
    // The coordinates of Core Graphics have their origin at the top left of the primary display, as Nt's do.
    CGWarpMouseCursorPosition(CGPointMake(pos.x(), pos.y()));
    CGAssociateMouseAndMouseCursorPosition(true);
    QPlatformIntegration::setCursorPosition(pos);
}

QPlatformClipboard *QCocoaIntegration::clipboard() const { return m_context->clipboard(); }
