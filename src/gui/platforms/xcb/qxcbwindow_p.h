// MIT License - see LICENSE
#pragma once

#include "qpa/qplatformbackingstore_p.h"
#include "qpa/qplatformwindow_p.h"

#include <QtGui/qimage.h>

#include <xcb/xcb.h>

#include <vector>

class QXcbConnection;

class QXcbWindow : public QPlatformWindow {
public:
    QXcbWindow(QWindow *window, QXcbConnection *connection);
    ~QXcbWindow() override;

    QRect geometry() const override { return m_geometry; }
    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void setWindowTitle(const QString &title) override;
    void setWindowIcon(const QIcon &icon) override;
    void requestActivateWindow() override;
    void setParent(const QPlatformWindow *parent) override;
    void setTransientParent(const QPlatformWindow *parent) override;
    void setFullScreen(bool fullScreen) override;
    void setWindowStates(Qt::WindowStates states) override;
    void setWindowFlags(Qt::WindowFlags flags) override;
    void raise() override;
    void lower() override;
    quintptr winId() const override { return m_id; }
    void setCursor(Qt::CursorShape shape) override;

    xcb_window_t id() const { return m_id; }
    // Whether the window has an alpha channel, so that what is not painted shows what is behind the window.
    bool hasAlpha() const { return m_argb; }
    // Whether the window is inside another window of the application (QWindow::setParent()).
    bool isChild() const { return m_child; }
    // The geometry that the X server reported.
    void setServerGeometry(const QRect &rect) { m_geometry = rect; }

private:
    QRect toNative(const QRect &logical) const;

    QXcbConnection *m_connection;
    xcb_window_t m_id;
    QRect m_geometry;
    bool m_mapped = false;
    bool m_child = false;
    bool m_argb = false;
    xcb_colormap_t m_colormap = 0; // of the ARGB visual; the default one needs none
    std::vector<xcb_atom_t> m_netWmState; // the _NET_WM_STATE atoms asked for, read by the window manager on map

    void setNetWmState(xcb_atom_t atom, bool on);
    void restack(uint32_t mode);
};

class QXcbBackingStore : public QPlatformBackingStore {
public:
    QXcbBackingStore(QWindow *window, QXcbConnection *connection);
    ~QXcbBackingStore() override;

    QPaintDevice *paintDevice() override { return &m_image; }
    void flush(QWindow *window, const QRegion &region, const QPoint &offset) override;
    void resize(const QSize &size, const QRegion &staticContents) override;
    void beginPaint(const QRegion &region) override;
    QImage toImage() const override;

private:
    QXcbConnection *m_connection;
    QImage m_image;
    bool m_argb = false; // the window has an alpha channel: pixels are premultiplied ARGB, depth 32
    xcb_gcontext_t m_gc = 0;
    xcb_window_t m_gcWindow = 0;
    std::vector<uchar> m_flushBuffer; // rows gathered for PutImage; kept, so that it is not cleared each time

    // The pixels in a System V shared memory segment that the X server has attached too (MIT-SHM), so that a
    // flush tells the server which part to copy instead of sending the pixels through the socket. Without the
    // extension, on a display of another machine or when attaching fails, the image has its own memory and
    // flush() sends it with PutImage.
    bool attachShm(const QSize &native);
    void releaseShm();
    uint32_t m_shmSeg = 0;      // the segment as the server knows it; 0 without shared memory
    uchar *m_shmData = nullptr; // where the segment is mapped here
    bool m_shmUnavailable = false;
};
