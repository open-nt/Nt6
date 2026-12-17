// MIT License - see LICENSE
#pragma once

// What the sources of the cocoa platform share. Includes <AppKit/AppKit.h>, so only the Objective-C++ sources of this
// directory include it. They are compiled with ARC: an Objective-C pointer held by a C++ object is a strong reference.

// AssertMacros.h, which AppKit brings in, otherwise defines check(), verify() and require() as macros.
#ifndef __ASSERT_MACROS_DEFINE_VERSIONS_WITHOUT_UNDERSCORES
#define __ASSERT_MACROS_DEFINE_VERSIONS_WITHOUT_UNDERSCORES 0
#endif
#import <AppKit/AppKit.h>

#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformclipboard_p.h"
#include "qpa/qplatformscreen_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtCore/qrect.h>
#include <QtGui/qimage.h>
#include <QtGui/qwindow.h>

#include <memory>
#include <vector>

class QCocoaContext;
class QCocoaWindow;
class QMimeData;
@class QNtCocoaWindowDelegate;

// The view that shows one window: its layer holds the pixels of the backing store, and it takes the mouse and the
// keyboard. Not flipped: AppKit's y grows upwards, Nt's downwards.
@interface QNtCocoaView : NSView
@property(nonatomic, assign) QCocoaWindow *owner; // null once the window of Nt is gone
@end

// One display. Window coordinates are points, as AppKit's are, with the origin at the top left of the primary display;
// a display with a Retina panel has two pixels to the point.
class QCocoaScreen : public QPlatformScreen {
public:
    QRect geometry() const override { return m_geometry; }
    QRect availableGeometry() const override { return m_available; }
    QString name() const override { return m_name; }
    QSizeF physicalSize() const override { return m_physicalSize; }
    qreal logicalDpiX() const override { return 72.0; }
    qreal logicalDpiY() const override { return 72.0; }
    qreal devicePixelRatio() const override { return m_ratio; }

    quint32 display = 0; // CGDirectDisplayID
    QString m_name;
    QRect m_geometry;
    QRect m_available;
    QSizeF m_physicalSize;
    qreal m_ratio = 1.0;
};

class QCocoaWindow : public QPlatformWindow {
public:
    QCocoaWindow(QWindow *window, QCocoaContext *context);
    ~QCocoaWindow() override;

    QRect geometry() const override { return m_geometry; }
    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void setWindowTitle(const QString &title) override;
    void requestActivateWindow() override;
    void setParent(const QPlatformWindow *parent) override;
    void setTransientParent(const QPlatformWindow *parent) override;
    void setWindowStates(Qt::WindowStates states) override;
    void setWindowFlags(Qt::WindowFlags flags) override;
    void raise() override;
    void lower() override;
    quintptr winId() const override;
    void setCursor(Qt::CursorShape shape) override;

    QNtCocoaView *view() const { return m_view; }
    NSWindow *nativeWindow() const { return m_nsWindow; }
    QCocoaContext *context() const { return m_context; }
    Qt::CursorShape cursorShape() const { return m_cursor; }
    bool isChild() const { return m_child; }
    // Shows `image`, whose pixels are `ratio` to the point, in the view.
    void setContents(const QImage &image, qreal ratio);
    // Reads where the view is now, and the display it is on, and tells the application.
    void reportGeometry();
    // Asks the application to paint the whole window, if it is shown.
    void exposeAll();

private:
    void createNativeWindow();
    NSWindowStyleMask styleMask() const;
    NSWindowLevel level() const;
    void applyFlags();
    // Where the view goes in its parent's view, which is not flipped, for the geometry `rect`.
    NSRect childFrame(const QRect &rect) const;

    QCocoaContext *m_context;
    QNtCocoaView *m_view = nil;
    NSWindow *m_nsWindow = nil;
    QNtCocoaWindowDelegate *m_delegate = nil;
    QRect m_geometry;
    Qt::WindowFlags m_flags;
    Qt::WindowStates m_states;
    Qt::CursorShape m_cursor = Qt::ArrowCursor;
    bool m_visible = false;
    bool m_child = false;
    bool m_inSetGeometry = false;
};

// Holds the pixels of one window as a QImage of 32 bits a pixel, which flush() gives to the layer of its view.
class QCocoaBackingStore : public QPlatformBackingStore {
public:
    explicit QCocoaBackingStore(QWindow *window);
    ~QCocoaBackingStore() override;

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    QImage toImage() const override { return m_image; }

private:
    QImage m_image;
};

// The general pasteboard of macOS, for plain text. Keeps what the application put there, with all its formats, while
// nobody else has written to it since.
class QCocoaClipboard : public QPlatformClipboard {
public:
    QCocoaClipboard();
    ~QCocoaClipboard() override;

    QMimeData *mimeData(QClipboard::Mode mode) override;
    void setMimeData(QMimeData *data, QClipboard::Mode mode) override;
    bool supportsMode(QClipboard::Mode mode) const override { return mode == QClipboard::Clipboard; }
    bool ownsMode(QClipboard::Mode mode) const override;
    // Tells the application if another program wrote to the pasteboard; called as the application becomes active.
    void checkForeignChange();

private:
    std::unique_ptr<QMimeData> m_foreign;
    long m_ownChangeCount = -1;
    long m_seenChangeCount = -1;
};

class QCocoaContext {
public:
    QCocoaContext();
    ~QCocoaContext();
    QCocoaContext(const QCocoaContext &) = delete;
    QCocoaContext &operator=(const QCocoaContext &) = delete;

    // Starts NSApplication, its menu and the observers of the desktop, and makes the event loop wait in AppKit.
    void start();
    void updateScreens();
    QCocoaScreen *primaryScreen() const;
    QCocoaScreen *screenOf(NSScreen *screen) const;
    QCocoaScreen *screenFor(const QRect &rect) const;

    // From AppKit's coordinates of the desktop, whose origin is the bottom left of the primary display, to Nt's.
    static qreal primaryHeight();
    static QRect toNt(NSRect rect);
    static NSRect toCocoa(const QRect &rect);
    static QPointF toNt(NSPoint point);

    void add(QCocoaWindow *window) { m_windows.push_back(window); }
    void remove(QCocoaWindow *window);
    bool contains(const QCocoaWindow *window) const;
    QCocoaClipboard *clipboard();
    // Makes the application the active one, once, as its first window is shown: a program started from a terminal is
    // not otherwise.
    void activateOnce();

    static Qt::ColorScheme systemColorScheme();

private:
    std::vector<std::unique_ptr<QCocoaScreen>> m_screens;
    std::vector<QCocoaWindow *> m_windows;
    std::unique_ptr<QCocoaClipboard> m_clipboard;
    id m_observer = nil;
    bool m_activated = false;
};
