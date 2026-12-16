// MIT License - see LICENSE
#include "qcocoacontext_p.h"

#include "qpa/qwindowsysteminterface_p.h"

#include <QtGui/qguiapplication.h>
#include <QtGui/qscreen.h>

#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <cmath>

// The window of AppKit for a window of Nt. A window without a title bar takes the keyboard too, unless the window of
// Nt does not want focus.
@interface QNtCocoaNSWindow : NSWindow
@property(nonatomic, assign) BOOL takesKey;
@end

@implementation QNtCocoaNSWindow
- (BOOL)canBecomeKeyWindow {
    return self.takesKey;
}
- (BOOL)canBecomeMainWindow {
    return self.takesKey && (self.styleMask & NSWindowStyleMaskTitled) != 0;
}
@end

// Tells the window of Nt what happens to its window of AppKit.
@interface QNtCocoaWindowDelegate : NSObject <NSWindowDelegate>
@property(nonatomic, assign) QCocoaWindow *owner;
@end

namespace {

Qt::KeyboardModifiers modifiersOf(NSEventModifierFlags flags) {
    // As in Qt: Command is Control, the key that shortcuts use, and Control is Meta.
    Qt::KeyboardModifiers result;
    if (flags & NSEventModifierFlagShift)
        result |= Qt::ShiftModifier;
    if (flags & NSEventModifierFlagCommand)
        result |= Qt::ControlModifier;
    if (flags & NSEventModifierFlagControl)
        result |= Qt::MetaModifier;
    if (flags & NSEventModifierFlagOption)
        result |= Qt::AltModifier;
    if (flags & NSEventModifierFlagNumericPad)
        result |= Qt::KeypadModifier;
    return result;
}

Qt::MouseButton buttonOf(NSInteger number) {
    switch (number) {
    case 0:
        return Qt::LeftButton;
    case 1:
        return Qt::RightButton;
    case 2:
        return Qt::MiddleButton;
    case 3:
        return Qt::BackButton;
    case 4:
        return Qt::ForwardButton;
    default:
        return Qt::NoButton;
    }
}

// The keys that do not type a character, by the code of their place on the keyboard, which is the same on every
// layout of macOS.
int specialKey(unsigned short code) {
    switch (code) {
    case 36:
        return Qt::Key_Return;
    case 76:
        return Qt::Key_Enter;
    case 48:
        return Qt::Key_Tab;
    case 49:
        return Qt::Key_Space;
    case 51:
        return Qt::Key_Backspace;
    case 53:
        return Qt::Key_Escape;
    case 117:
        return Qt::Key_Delete;
    case 114:
        return Qt::Key_Insert; // Help, where a keyboard has Insert
    case 115:
        return Qt::Key_Home;
    case 119:
        return Qt::Key_End;
    case 116:
        return Qt::Key_PageUp;
    case 121:
        return Qt::Key_PageDown;
    case 123:
        return Qt::Key_Left;
    case 124:
        return Qt::Key_Right;
    case 125:
        return Qt::Key_Down;
    case 126:
        return Qt::Key_Up;
    case 122:
        return Qt::Key_F1;
    case 120:
        return Qt::Key_F2;
    case 99:
        return Qt::Key_F3;
    case 118:
        return Qt::Key_F4;
    case 96:
        return Qt::Key_F5;
    case 97:
        return Qt::Key_F6;
    case 98:
        return Qt::Key_F7;
    case 100:
        return Qt::Key_F8;
    case 101:
        return Qt::Key_F9;
    case 109:
        return Qt::Key_F10;
    case 103:
        return Qt::Key_F11;
    case 111:
        return Qt::Key_F12;
    case 56:
    case 60:
        return Qt::Key_Shift;
    case 55:
    case 54:
        return Qt::Key_Control; // Command
    case 59:
    case 62:
        return Qt::Key_Meta; // Control
    case 58:
    case 61:
        return Qt::Key_Alt; // Option
    case 57:
        return Qt::Key_CapsLock;
    default:
        return 0;
    }
}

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

NSCursor *blankCursor() {
    static NSCursor *cursor = [[NSCursor alloc] initWithImage:[[NSImage alloc] initWithSize:NSMakeSize(16, 16)]
                                                      hotSpot:NSZeroPoint];
    return cursor;
}

NSCursor *cursorFor(Qt::CursorShape shape) {
    switch (shape) {
    case Qt::BlankCursor:
        return blankCursor();
    case Qt::IBeamCursor:
        return [NSCursor IBeamCursor];
    case Qt::PointingHandCursor:
        return [NSCursor pointingHandCursor];
    case Qt::OpenHandCursor:
        return [NSCursor openHandCursor];
    case Qt::ClosedHandCursor:
    case Qt::DragMoveCursor:
        return [NSCursor closedHandCursor];
    case Qt::CrossCursor:
        return [NSCursor crosshairCursor];
    case Qt::ForbiddenCursor:
        return [NSCursor operationNotAllowedCursor];
    case Qt::SizeHorCursor:
    case Qt::SplitHCursor:
        return [NSCursor resizeLeftRightCursor];
    case Qt::SizeVerCursor:
    case Qt::SplitVCursor:
        return [NSCursor resizeUpDownCursor];
    case Qt::DragCopyCursor:
        return [NSCursor dragCopyCursor];
    case Qt::DragLinkCursor:
        return [NSCursor dragLinkCursor];
    default:
        return [NSCursor arrowCursor];
    }
}

// Keeps an object of AppKit alive until the current event has been handled: a handler of Nt may destroy the window
// whose method AppKit is still in.
void keepUntilLater(id object) {
    if (object)
        dispatch_async(dispatch_get_main_queue(), ^{
          (void)object;
        });
}

} // namespace

@implementation QNtCocoaView {
    Qt::MouseButtons _buttons;
    NSEventModifierFlags _flags;
    NSTrackingArea *_tracking;
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawOnSetNeedsDisplay;
        self.layer.contentsGravity = kCAGravityTopLeft;
        self.layer.backgroundColor = NSColor.whiteColor.CGColor;
    }
    return self;
}

- (BOOL)wantsUpdateLayer {
    return YES;
}

// AppKit wants the view drawn: as it is shown, resized or moved to a display with another scale.
- (void)updateLayer {
    if (QCocoaWindow *owner = self.owner)
        owner->exposeAll();
}

- (BOOL)isOpaque {
    return YES;
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    if (QCocoaWindow *owner = self.owner)
        owner->reportGeometry();
}

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    if (_tracking)
        [self removeTrackingArea:_tracking];
    _tracking = [[NSTrackingArea alloc]
        initWithRect:NSZeroRect
             options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways |
                     NSTrackingInVisibleRect
               owner:self
            userInfo:nil];
    [self addTrackingArea:_tracking];
}

- (void)resetCursorRects {
    if (QCocoaWindow *owner = self.owner)
        [self addCursorRect:self.bounds cursor:cursorFor(owner->cursorShape())];
}

// The position of `event` in the view and on the desktop, in the coordinates of Nt.
- (void)positionOf:(NSEvent *)event local:(QPointF *)local global:(QPointF *)global {
    const NSPoint inView = [self convertPoint:event.locationInWindow fromView:nil];
    *local = QPointF(inView.x, self.bounds.size.height - inView.y);
    NSPoint onScreen = event.locationInWindow;
    if (event.window)
        onScreen = [event.window convertPointToScreen:event.locationInWindow];
    *global = QCocoaContext::toNt(onScreen);
}

- (void)sendMouse:(NSEvent *)event type:(QEvent::Type)type {
    QCocoaWindow *owner = self.owner;
    if (!owner)
        return;
    QPointF local;
    QPointF global;
    [self positionOf:event local:&local global:&global];
    Qt::MouseButton button = Qt::NoButton;
    if (type != QEvent::MouseMove) {
        button = buttonOf(event.buttonNumber);
        if (type == QEvent::MouseButtonRelease)
            _buttons &= ~Qt::MouseButtons(button);
        else
            _buttons |= button;
        // The second press of a double click comes as the double click alone, as on the other platforms of Nt.
        if (type == QEvent::MouseButtonPress && event.clickCount == 2)
            type = QEvent::MouseButtonDblClick;
        if (type != QEvent::MouseButtonRelease && owner->isChild() && QGuiApplication::focusWindow() != owner->window())
            owner->requestActivateWindow();
    }
    QWindowSystemInterface::handleMouseEvent(owner->window(), local, global, _buttons, button, type,
                                             modifiersOf(event.modifierFlags));
}

- (void)mouseDown:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseButtonPress];
}
- (void)mouseUp:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseButtonRelease];
}
- (void)rightMouseDown:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseButtonPress];
}
- (void)rightMouseUp:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseButtonRelease];
}
- (void)otherMouseDown:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseButtonPress];
}
- (void)otherMouseUp:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseButtonRelease];
}
- (void)mouseMoved:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseMove];
}
- (void)mouseDragged:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseMove];
}
- (void)rightMouseDragged:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseMove];
}
- (void)otherMouseDragged:(NSEvent *)event {
    [self sendMouse:event type:QEvent::MouseMove];
}

- (void)mouseEntered:(NSEvent *)event {
    QCocoaWindow *owner = self.owner;
    if (!owner)
        return;
    QPointF local;
    QPointF global;
    [self positionOf:event local:&local global:&global];
    QWindowSystemInterface::handleEnterEvent(owner->window(), local, global);
}

- (void)mouseExited:(NSEvent *)event {
    (void)event;
    if (QCocoaWindow *owner = self.owner)
        QWindowSystemInterface::handleLeaveEvent(owner->window());
}

- (void)scrollWheel:(NSEvent *)event {
    QCocoaWindow *owner = self.owner;
    if (!owner)
        return;
    QPointF local;
    QPointF global;
    [self positionOf:event local:&local global:&global];
    const qreal dx = event.scrollingDeltaX;
    const qreal dy = event.scrollingDeltaY;
    QPoint pixels;
    QPoint angle;
    if (event.hasPreciseScrollingDeltas) {
        // A trackpad or a Magic Mouse gives points. A notch of a wheel, 120 eighths of a degree, scrolls about 40.
        pixels = QPoint(static_cast<int>(std::lround(dx)), static_cast<int>(std::lround(dy)));
        angle = QPoint(static_cast<int>(std::lround(dx * 3.0)), static_cast<int>(std::lround(dy * 3.0)));
    } else {
        // A wheel gives lines, one or more to the notch as AppKit speeds it up.
        angle = QPoint(static_cast<int>(std::lround(dx * 120.0)), static_cast<int>(std::lround(dy * 120.0)));
    }
    if (pixels.isNull() && angle.isNull())
        return;
    QWindowSystemInterface::handleWheelEvent(owner->window(), local, global, pixels, angle,
                                             modifiersOf(event.modifierFlags));
}

- (void)sendKey:(NSEvent *)event press:(BOOL)press {
    QCocoaWindow *owner = self.owner;
    if (!owner)
        return;
    Qt::KeyboardModifiers modifiers = modifiersOf(event.modifierFlags);
    NSString *ignoring = event.charactersIgnoringModifiers;
    int key = specialKey(event.keyCode);
    QString text;
    if (key == Qt::Key_Tab && modifiers.testFlag(Qt::ShiftModifier))
        key = Qt::Key_Backtab;
    if (key == Qt::Key_Return || key == Qt::Key_Enter)
        text = QStringLiteral("\r");
    else if (key == Qt::Key_Tab)
        text = QStringLiteral("\t");
    else if (key == Qt::Key_Backspace)
        text = QStringLiteral("\b");
    else if (key == Qt::Key_Escape)
        text = QStringLiteral("\x1b");
    else if (key == Qt::Key_Space)
        text = QStringLiteral(" ");
    if (!key && ignoring.length > 0) {
        const unichar first = [ignoring characterAtIndex:0];
        if (first >= 0xF700 && first <= 0xF8FF) {
            key = Qt::Key_unknown; // a function key that the table does not name
        } else {
            key = static_cast<int>(QChar(static_cast<char16_t>(first)).toUpper().unicode());
            text = fromNSString(event.characters);
        }
    }
    if (!key)
        key = Qt::Key_unknown;
    // Command and Control make a shortcut, not text. Option types a character of its own, which is text: the
    // modifier is then not part of the key, as AltGr is not on other platforms.
    if (modifiers & (Qt::ControlModifier | Qt::MetaModifier)) {
        if (key != Qt::Key_Return && key != Qt::Key_Enter && key != Qt::Key_Tab && key != Qt::Key_Backtab)
            text.clear();
    } else if (modifiers.testFlag(Qt::AltModifier) && !text.isEmpty() && text.at(0).unicode() >= 0x20) {
        modifiers &= ~Qt::KeyboardModifiers(Qt::AltModifier);
    }
    if (!text.isEmpty() && (text.at(0).unicode() >= 0xF700 && text.at(0).unicode() <= 0xF8FF))
        text.clear();
    QWindowSystemInterface::handleExtendedKeyEvent(owner->window(), press ? QEvent::KeyPress : QEvent::KeyRelease, key,
                                                   modifiers, event.keyCode, event.keyCode,
                                                   static_cast<quint32>(event.modifierFlags), text,
                                                   press && event.isARepeat);
}

- (void)keyDown:(NSEvent *)event {
    [self sendKey:event press:YES];
}

- (void)keyUp:(NSEvent *)event {
    [self sendKey:event press:NO];
}

// A modifier key went down or up: AppKit says only which flags are down now.
- (void)flagsChanged:(NSEvent *)event {
    QCocoaWindow *owner = self.owner;
    if (!owner)
        return;
    const int key = specialKey(event.keyCode);
    NSEventModifierFlags flag = 0;
    switch (key) {
    case Qt::Key_Shift:
        flag = NSEventModifierFlagShift;
        break;
    case Qt::Key_Control:
        flag = NSEventModifierFlagCommand;
        break;
    case Qt::Key_Meta:
        flag = NSEventModifierFlagControl;
        break;
    case Qt::Key_Alt:
        flag = NSEventModifierFlagOption;
        break;
    case Qt::Key_CapsLock:
        flag = NSEventModifierFlagCapsLock;
        break;
    default:
        break;
    }
    const NSEventModifierFlags now = event.modifierFlags;
    const BOOL changed = flag && ((now ^ _flags) & flag) != 0;
    _flags = now;
    if (!changed)
        return;
    const bool press = (now & flag) != 0;
    QWindowSystemInterface::handleExtendedKeyEvent(owner->window(), press ? QEvent::KeyPress : QEvent::KeyRelease, key,
                                                   modifiersOf(now), event.keyCode, event.keyCode,
                                                   static_cast<quint32>(now));
}

@end

@implementation QNtCocoaWindowDelegate

- (BOOL)windowShouldClose:(NSWindow *)sender {
    keepUntilLater(sender);
    if (QCocoaWindow *owner = self.owner)
        QWindowSystemInterface::handleCloseEvent(owner->window());
    return NO; // the application hides or destroys the window itself
}

- (void)windowDidMove:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner)
        owner->reportGeometry();
}

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner)
        owner->reportGeometry();
}

- (void)windowDidChangeScreen:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner)
        owner->reportGeometry();
}

- (void)windowDidBecomeKey:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner) {
        [owner->nativeWindow() makeFirstResponder:owner->view()];
        QWindowSystemInterface::handleWindowActivated(owner->window());
    }
}

- (void)windowDidResignKey:(NSNotification *)notification {
    (void)notification;
    QCocoaWindow *owner = self.owner;
    if (!owner)
        return;
    // A key window of ours that takes over reports itself.
    NSWindow *key = NSApp.keyWindow;
    if (key && [key isKindOfClass:[QNtCocoaNSWindow class]])
        return;
    if (QGuiApplication::focusWindow() == owner->window())
        QWindowSystemInterface::handleWindowActivated(nullptr);
}

- (void)windowDidMiniaturize:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner)
        QWindowSystemInterface::handleExposeEvent(owner->window(), QRegion());
}

- (void)windowDidDeminiaturize:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner)
        owner->exposeAll();
}

- (void)windowDidEnterFullScreen:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner)
        owner->reportGeometry();
}

- (void)windowDidExitFullScreen:(NSNotification *)notification {
    (void)notification;
    if (QCocoaWindow *owner = self.owner)
        owner->reportGeometry();
}

@end

QCocoaWindow::QCocoaWindow(QWindow *window, QCocoaContext *context)
    : QPlatformWindow(window), m_context(context), m_geometry(window->geometry()), m_flags(window->flags()) {
    if (m_geometry.width() < 1 || m_geometry.height() < 1)
        m_geometry.setSize(QSize(std::max(1, m_geometry.width()), std::max(1, m_geometry.height())));
    if (const QCocoaScreen *screen = m_context->screenFor(m_geometry))
        if (QScreen *s = screen->screen())
            window->setScreen(s);
    m_view = [[QNtCocoaView alloc] initWithFrame:NSMakeRect(0, 0, m_geometry.width(), m_geometry.height())];
    m_view.owner = this;
    createNativeWindow();
    m_context->add(this);
}

QCocoaWindow::~QCocoaWindow() {
    m_context->remove(this);
    m_view.owner = nullptr;
    keepUntilLater(m_view);
    [m_view removeFromSuperview];
    if (m_nsWindow) {
        keepUntilLater(m_nsWindow);
        m_delegate.owner = nullptr;
        m_nsWindow.delegate = nil;
        [m_nsWindow orderOut:nil];
        m_nsWindow.contentView = nil;
    }
}

void QCocoaWindow::createNativeWindow() {
    const NSRect content = QCocoaContext::toCocoa(m_geometry);
    auto *native = [[QNtCocoaNSWindow alloc] initWithContentRect:content
                                                       styleMask:styleMask()
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
    native.releasedWhenClosed = NO;
    native.acceptsMouseMovedEvents = YES;
    native.contentView = m_view;
    native.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
    auto *delegate = [[QNtCocoaWindowDelegate alloc] init];
    delegate.owner = this;
    native.delegate = delegate;
    m_delegate = delegate;
    m_nsWindow = native;
    applyFlags();
}

NSWindowStyleMask QCocoaWindow::styleMask() const {
    const int type = static_cast<int>(m_flags & Qt::WindowType_Mask);
    if (m_states.testFlag(Qt::WindowFullScreen))
        return NSWindowStyleMaskTitled | NSWindowStyleMaskResizable | NSWindowStyleMaskClosable |
               NSWindowStyleMaskMiniaturizable;
    if (m_flags.testFlag(Qt::FramelessWindowHint) || type == Qt::Popup || type == Qt::ToolTip ||
        type == Qt::SplashScreen)
        return NSWindowStyleMaskBorderless;
    NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;
    if (type != Qt::Dialog && type != Qt::Tool)
        mask |= NSWindowStyleMaskMiniaturizable;
    return mask;
}

NSWindowLevel QCocoaWindow::level() const {
    const int type = static_cast<int>(m_flags & Qt::WindowType_Mask);
    if (type == Qt::ToolTip)
        return NSStatusWindowLevel;
    if (type == Qt::Popup)
        return NSPopUpMenuWindowLevel;
    if (m_flags.testFlag(Qt::WindowStaysOnTopHint) || type == Qt::Tool)
        return NSFloatingWindowLevel;
    return NSNormalWindowLevel;
}

void QCocoaWindow::applyFlags() {
    if (!m_nsWindow)
        return;
    auto *native = static_cast<QNtCocoaNSWindow *>(m_nsWindow);
    const int type = static_cast<int>(m_flags & Qt::WindowType_Mask);
    native.takesKey = !m_flags.testFlag(Qt::WindowDoesNotAcceptFocus) && type != Qt::ToolTip;
    if (native.styleMask != styleMask() && !(native.styleMask & NSWindowStyleMaskFullScreen))
        native.styleMask = styleMask();
    native.level = level();
    native.hasShadow = type != Qt::ToolTip;
    native.hidesOnDeactivate = type == Qt::Popup || type == Qt::ToolTip;
}

quintptr QCocoaWindow::winId() const { return reinterpret_cast<quintptr>((__bridge void *)m_view); }

NSRect QCocoaWindow::childFrame(const QRect &rect) const {
    NSView *parent = m_view.superview;
    const CGFloat height = parent ? parent.bounds.size.height : 0;
    return NSMakeRect(rect.x(), height - rect.y() - rect.height(), rect.width(), rect.height());
}

void QCocoaWindow::setGeometry(const QRect &rect) {
    m_geometry = rect;
    if (m_child) {
        m_view.frame = childFrame(rect);
        QWindowSystemInterface::handleGeometryChange(window(), rect);
        return;
    }
    if (!m_nsWindow || m_nsWindow.miniaturized || (m_nsWindow.styleMask & NSWindowStyleMaskFullScreen))
        return;
    const NSRect frame = [m_nsWindow frameRectForContentRect:QCocoaContext::toCocoa(rect)];
    m_inSetGeometry = true;
    [m_nsWindow setFrame:frame display:NO];
    m_inSetGeometry = false;
    // AppKit may keep the window from being as small, or as large, as it was asked to be.
    reportGeometry();
}

void QCocoaWindow::reportGeometry() {
    if (m_inSetGeometry)
        return;
    QRect rect;
    if (m_child) {
        const NSRect frame = m_view.frame;
        const CGFloat height = m_view.superview ? m_view.superview.bounds.size.height : frame.size.height;
        rect = QRect(static_cast<int>(std::lround(frame.origin.x)),
                     static_cast<int>(std::lround(height - frame.origin.y - frame.size.height)),
                     static_cast<int>(std::lround(frame.size.width)), static_cast<int>(std::lround(frame.size.height)));
    } else {
        if (!m_nsWindow || m_nsWindow.miniaturized)
            return;
        rect = QCocoaContext::toNt([m_nsWindow contentRectForFrameRect:m_nsWindow.frame]);
        if (NSScreen *nsScreen = m_nsWindow.screen)
            if (const QCocoaScreen *screen = m_context->screenOf(nsScreen))
                if (screen->screen() && screen->screen() != window()->screen())
                    window()->setScreen(screen->screen());
    }
    rect.setSize(QSize(std::max(1, rect.width()), std::max(1, rect.height())));
    const bool resized = rect.size() != m_geometry.size();
    m_geometry = rect;
    QCocoaContext *context = m_context;
    QWindow *target = window();
    QWindowSystemInterface::handleGeometryChange(target, rect);
    // A resized window is drawn again at once, so that AppKit shows no stretched or empty frame.
    if (resized && m_visible && context->contains(this))
        exposeAll();
}

void QCocoaWindow::exposeAll() {
    if (!m_visible)
        return;
    QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(), m_geometry.size())));
}

void QCocoaWindow::setVisible(bool visible) {
    m_visible = visible;
    if (m_child) {
        m_view.hidden = !visible;
        if (visible)
            exposeAll();
        else
            QWindowSystemInterface::handleExposeEvent(window(), QRegion());
        return;
    }
    if (!m_nsWindow)
        return;
    if (!visible) {
        [m_nsWindow orderOut:nil];
        QWindowSystemInterface::handleExposeEvent(window(), QRegion());
        return;
    }
    m_context->activateOnce();
    applyFlags();
    setGeometry(m_geometry);
    const int type = static_cast<int>(m_flags & Qt::WindowType_Mask);
    const bool activate = static_cast<QNtCocoaNSWindow *>(m_nsWindow).takesKey && type != Qt::Popup;
    if (activate)
        [m_nsWindow makeKeyAndOrderFront:nil];
    else
        [m_nsWindow orderFront:nil];
    if (m_states.testFlag(Qt::WindowMinimized))
        [m_nsWindow miniaturize:nil];
    else if (m_states.testFlag(Qt::WindowMaximized) && !m_nsWindow.zoomed)
        [m_nsWindow zoom:nil];
    if (m_states.testFlag(Qt::WindowFullScreen) && !(m_nsWindow.styleMask & NSWindowStyleMaskFullScreen))
        [m_nsWindow toggleFullScreen:nil];
    // The first paint happens before setVisible() returns.
    exposeAll();
}

void QCocoaWindow::setWindowTitle(const QString &title) {
    if (m_nsWindow)
        m_nsWindow.title = toNSString(title);
}

void QCocoaWindow::requestActivateWindow() {
    if (!m_visible)
        return;
    if (m_child) {
        if (NSWindow *host = m_view.window)
            [host makeFirstResponder:m_view];
        QWindowSystemInterface::handleWindowActivated(window());
        return;
    }
    if (m_nsWindow && static_cast<QNtCocoaNSWindow *>(m_nsWindow).takesKey)
        [m_nsWindow makeKeyAndOrderFront:nil];
}

void QCocoaWindow::setParent(const QPlatformWindow *parent) {
    const auto *platformParent = static_cast<const QCocoaWindow *>(parent);
    if (platformParent) {
        if (m_nsWindow) {
            [m_nsWindow orderOut:nil];
            m_nsWindow.contentView = [[NSView alloc] initWithFrame:NSZeroRect];
        }
        m_child = true;
        [m_view removeFromSuperview];
        [platformParent->view() addSubview:m_view];
        // The parent's view is not flipped: the child keeps its distance to the top as the parent is resized.
        m_view.autoresizingMask = NSViewMinYMargin;
        m_view.hidden = !m_visible;
    } else {
        m_child = false;
        [m_view removeFromSuperview];
        m_view.autoresizingMask = NSViewNotSizable;
        m_view.hidden = NO;
        if (m_nsWindow)
            m_nsWindow.contentView = m_view;
        if (m_visible)
            setVisible(true);
    }
    setGeometry(m_geometry);
}

void QCocoaWindow::setTransientParent(const QPlatformWindow *parent) {
    // AppKit's child windows move with their parent, which a dialog of Nt does not; its level keeps it above.
    (void)parent;
}

void QCocoaWindow::setWindowStates(Qt::WindowStates states) {
    const Qt::WindowStates previous = m_states;
    m_states = states;
    // A hidden window takes its state as it is shown.
    if (!m_nsWindow || !m_visible || m_child)
        return;
    const bool full = states.testFlag(Qt::WindowFullScreen);
    if (full != ((m_nsWindow.styleMask & NSWindowStyleMaskFullScreen) != 0))
        [m_nsWindow toggleFullScreen:nil];
    if (states.testFlag(Qt::WindowMinimized)) {
        [m_nsWindow miniaturize:nil];
        return;
    }
    if (m_nsWindow.miniaturized)
        [m_nsWindow deminiaturize:nil];
    if (!full && states.testFlag(Qt::WindowMaximized) != previous.testFlag(Qt::WindowMaximized) &&
        states.testFlag(Qt::WindowMaximized) != static_cast<bool>(m_nsWindow.zoomed))
        [m_nsWindow zoom:nil];
}

void QCocoaWindow::setWindowFlags(Qt::WindowFlags flags) {
    m_flags = flags;
    applyFlags();
    if (!m_child)
        setGeometry(m_geometry); // the frame may be another
}

void QCocoaWindow::raise() {
    if (m_child) {
        NSView *parent = m_view.superview;
        if (parent) {
            [m_view removeFromSuperview];
            [parent addSubview:m_view positioned:NSWindowAbove relativeTo:nil];
        }
    } else if (m_nsWindow && m_visible) {
        [m_nsWindow orderFront:nil];
    }
}

void QCocoaWindow::lower() {
    if (m_child) {
        NSView *parent = m_view.superview;
        if (parent) {
            [m_view removeFromSuperview];
            [parent addSubview:m_view positioned:NSWindowBelow relativeTo:nil];
        }
    } else if (m_nsWindow && m_visible) {
        [m_nsWindow orderBack:nil];
    }
}

void QCocoaWindow::setCursor(Qt::CursorShape shape) {
    m_cursor = shape;
    NSWindow *host = m_view.window;
    if (!host)
        return;
    [host invalidateCursorRectsForView:m_view];
    // The cursor rectangles only apply as the mouse moves; a pointer that rests over the view changes now.
    const NSPoint at = [m_view convertPoint:[host mouseLocationOutsideOfEventStream] fromView:nil];
    if (NSPointInRect(at, m_view.bounds))
        [cursorFor(shape) set];
}

void QCocoaWindow::setContents(const QImage &image, qreal ratio) {
    if (image.isNull())
        return;
    // The layer keeps the image after flush() returns, so it gets a copy of the pixels.
    NSData *data = [NSData dataWithBytes:image.constBits() length:static_cast<NSUInteger>(image.sizeInBytes())];
    CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    // Format_RGB32 is 0xffRRGGBB in a 32-bit word of the machine's order, which is little endian.
    const auto info = static_cast<CGBitmapInfo>(static_cast<uint32_t>(kCGBitmapByteOrder32Little) |
                                                static_cast<uint32_t>(kCGImageAlphaNoneSkipFirst));
    CGImageRef picture = CGImageCreate(static_cast<size_t>(image.width()), static_cast<size_t>(image.height()), 8, 32,
                                       static_cast<size_t>(image.bytesPerLine()), space, info, provider, nullptr, false,
                                       kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(provider);
    if (!picture)
        return;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    CALayer *layer = m_view.layer;
    layer.contentsScale = ratio;
    layer.contentsGravity = kCAGravityTopLeft;
    layer.contents = (__bridge id)picture;
    [CATransaction commit];
    CGImageRelease(picture);
}

QCocoaBackingStore::QCocoaBackingStore(QWindow *window) : QPlatformBackingStore(window) {}

QCocoaBackingStore::~QCocoaBackingStore() = default;

void QCocoaBackingStore::resize(const QSize &size, const QRegion &staticContents) {
    (void)staticContents;
    const qreal ratio = window()->devicePixelRatio();
    const QSize native(static_cast<int>(std::lround(size.width() * ratio)),
                       static_cast<int>(std::lround(size.height() * ratio)));
    if (m_image.size() == native && m_image.devicePixelRatio() == ratio)
        return;
    if (native.isEmpty()) {
        m_image = QImage();
        return;
    }
    QImage image(native, QImage::Format_RGB32);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::white);
    m_image = image;
}

void QCocoaBackingStore::flush(QWindow *target, const QRegion &region, const QPoint &offset) {
    (void)region; // the layer takes the whole image
    if (m_image.isNull() || !target || !target->handle())
        return;
    auto *platformWindow = static_cast<QCocoaWindow *>(target->handle());
    const qreal ratio = m_image.devicePixelRatio();
    if (target == window() && offset.isNull()) {
        platformWindow->setContents(m_image, ratio);
        return;
    }
    // A child window that shares the backing store of its top-level window shows its part of it.
    const QSize size = target->geometry().size();
    const QRect part(static_cast<int>(std::lround(offset.x() * ratio)),
                     static_cast<int>(std::lround(offset.y() * ratio)),
                     static_cast<int>(std::lround(size.width() * ratio)),
                     static_cast<int>(std::lround(size.height() * ratio)));
    platformWindow->setContents(m_image.copy(part.intersected(m_image.rect())), ratio);
}
