// MIT License - see LICENSE
#include "qxcbwindow_p.h"

#include "qxcbconnection_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qicon.h>
#include <QtGui/qpainter.h>
#include <QtGui/qimage.h>
#include <QtGui/qwindow.h>

#include <unistd.h>

#ifdef NT_HAVE_XCB_SHM
#include <sys/ipc.h>
#include <sys/shm.h>
#include <xcb/shm.h>
#endif

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <cstring>
#include <vector>

QXcbWindow::QXcbWindow(QWindow *window, QXcbConnection *connection)
    : QPlatformWindow(window), m_connection(connection), m_id(xcb_generate_id(connection->xcb())),
      m_geometry(window->geometry()) {
    xcb_connection_t *c = connection->xcb();
    const uint32_t events = XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_KEY_PRESS |
                            XCB_EVENT_MASK_KEY_RELEASE | XCB_EVENT_MASK_BUTTON_PRESS | XCB_EVENT_MASK_BUTTON_RELEASE |
                            XCB_EVENT_MASK_POINTER_MOTION | XCB_EVENT_MASK_ENTER_WINDOW | XCB_EVENT_MASK_LEAVE_WINDOW |
                            XCB_EVENT_MASK_FOCUS_CHANGE;
    const QRect r = toNative(m_geometry);
    // A window that asks to be see-through (the "_nt_translucent" property, which QWidget sets for
    // Qt::WA_TranslucentBackground) is made on a 32 bit ARGB visual, if the X server has one. A window of another
    // depth than its parent needs a colormap and a border pixel of its own.
    m_argb = window->property("_nt_translucent").toBool() && connection->argbVisual() != XCB_NONE;
    if (m_argb) {
        m_colormap = xcb_generate_id(c);
        xcb_create_colormap(c, XCB_COLORMAP_ALLOC_NONE, m_colormap, connection->screen()->root,
                            connection->argbVisual());
        const uint32_t mask = XCB_CW_BIT_GRAVITY | XCB_CW_BORDER_PIXEL | XCB_CW_EVENT_MASK | XCB_CW_COLORMAP;
        const uint32_t values[] = {XCB_GRAVITY_NORTH_WEST, 0, events, m_colormap};
        xcb_create_window(c, 32, m_id, connection->screen()->root, static_cast<int16_t>(r.x()),
                          static_cast<int16_t>(r.y()), static_cast<uint16_t>(std::max(1, r.width())),
                          static_cast<uint16_t>(std::max(1, r.height())), 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                          connection->argbVisual(), mask, values);
    } else {
        const uint32_t mask = XCB_CW_BIT_GRAVITY | XCB_CW_EVENT_MASK;
        const uint32_t values[] = {XCB_GRAVITY_NORTH_WEST, events};
        xcb_create_window(c, XCB_COPY_FROM_PARENT, m_id, connection->screen()->root, static_cast<int16_t>(r.x()),
                          static_cast<int16_t>(r.y()), static_cast<uint16_t>(std::max(1, r.width())),
                          static_cast<uint16_t>(std::max(1, r.height())), 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                          connection->visual(), mask, values);
    }

    const xcb_atom_t protocols[] = {connection->wmDeleteWindow(), connection->netWmPing()};
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, connection->wmProtocols(), XCB_ATOM_ATOM, 32, 2, protocols);
    const uint32_t pid = static_cast<uint32_t>(::getpid());
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, connection->netWmPid(), XCB_ATOM_CARDINAL, 32, 1, &pid);

    // WM_CLASS: instance name and class name, each ended by a null byte.
    const QByteArray name = QCoreApplication::applicationName().toUtf8();
    QByteArray wmClass = name;
    wmClass.append('\0');
    wmClass.append(name);
    wmClass.append('\0');
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8,
                        static_cast<uint32_t>(wmClass.size()), wmClass.constData());
    connection->registerWindow(m_id, this);
    connection->flush();
}

QXcbWindow::~QXcbWindow() {
    m_connection->unregisterWindow(m_id);
    xcb_destroy_window(m_connection->xcb(), m_id);
    if (m_colormap)
        xcb_free_colormap(m_connection->xcb(), m_colormap);
    m_connection->flush();
}

void QXcbWindow::setCursor(Qt::CursorShape shape) {
    const xcb_cursor_t cursor = m_connection->cursor(shape);
    xcb_change_window_attributes(m_connection->xcb(), m_id, XCB_CW_CURSOR, &cursor);
    m_connection->flush();
}

void QXcbWindow::setGeometry(const QRect &rect) {
    m_geometry = rect;
    const QRect native = toNative(rect);
    const uint32_t values[] = {static_cast<uint32_t>(native.x()), static_cast<uint32_t>(native.y()),
                               static_cast<uint32_t>(std::max(1, native.width())),
                               static_cast<uint32_t>(std::max(1, native.height()))};
    xcb_configure_window(m_connection->xcb(), m_id,
                         XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT,
                         values);
    m_connection->flush();
}

QRect QXcbWindow::toNative(const QRect &logical) const {
    return QRect(m_connection->toNative(logical.x()), m_connection->toNative(logical.y()),
                 m_connection->toNative(logical.width()), m_connection->toNative(logical.height()));
}

void QXcbWindow::setVisible(bool visible) {
    m_mapped = visible;
    if (visible)
        xcb_map_window(m_connection->xcb(), m_id);
    else
        xcb_unmap_window(m_connection->xcb(), m_id);
    m_connection->flush();
}

// A child window is a subwindow of its parent's native window, which the window manager never sees; a top-level one
// is a child of the root window again.
void QXcbWindow::setParent(const QPlatformWindow *parent) {
    m_child = parent != nullptr;
    const xcb_window_t target = parent ? static_cast<xcb_window_t>(parent->winId()) : m_connection->rootWindow();
    const QRect native = toNative(m_geometry);
    xcb_reparent_window(m_connection->xcb(), m_id, target, static_cast<int16_t>(native.x()),
                        static_cast<int16_t>(native.y()));
    m_connection->flush();
}

void QXcbWindow::setTransientParent(const QPlatformWindow *parent) {
    xcb_connection_t *c = m_connection->xcb();
    const xcb_atom_t windowType = m_connection->atom("_NET_WM_WINDOW_TYPE");
    if (parent) {
        const xcb_window_t parentId = static_cast<xcb_window_t>(parent->winId());
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 32, 1,
                            &parentId);
        const xcb_atom_t dialog = m_connection->atom("_NET_WM_WINDOW_TYPE_DIALOG");
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, windowType, XCB_ATOM_ATOM, 32, 1, &dialog);
    } else {
        xcb_delete_property(c, m_id, XCB_ATOM_WM_TRANSIENT_FOR);
        xcb_delete_property(c, m_id, windowType);
    }
    m_connection->flush();
}

// A window that is not mapped yet gets its states as a property, as the window manager reads it when it maps the
// window; a mapped one asks the window manager through the root window.
void QXcbWindow::setNetWmState(xcb_atom_t atom, bool on) {
    const auto it = std::find(m_netWmState.begin(), m_netWmState.end(), atom);
    if (on && it == m_netWmState.end())
        m_netWmState.push_back(atom);
    else if (!on && it != m_netWmState.end())
        m_netWmState.erase(it);
    xcb_connection_t *c = m_connection->xcb();
    const xcb_atom_t state = m_connection->atom("_NET_WM_STATE");
    if (m_mapped) {
        xcb_client_message_event_t event{};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.format = 32;
        event.window = m_id;
        event.type = state;
        event.data.data32[0] = on ? 1 : 0; // _NET_WM_STATE_ADD or _NET_WM_STATE_REMOVE
        event.data.data32[1] = atom;
        event.data.data32[3] = 1; // sent by an application
        xcb_send_event(c, 0, m_connection->rootWindow(),
                       XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
                       reinterpret_cast<const char *>(&event));
    } else if (!m_netWmState.empty()) {
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, state, XCB_ATOM_ATOM, 32,
                            static_cast<uint32_t>(m_netWmState.size()), m_netWmState.data());
    } else {
        xcb_delete_property(c, m_id, state);
    }
    m_connection->flush();
}

void QXcbWindow::setFullScreen(bool fullScreen) {
    setNetWmState(m_connection->atom("_NET_WM_STATE_FULLSCREEN"), fullScreen);
}

void QXcbWindow::setWindowStates(Qt::WindowStates states) {
    setFullScreen(states.testFlag(Qt::WindowFullScreen));
    const bool maximized = states.testFlag(Qt::WindowMaximized);
    setNetWmState(m_connection->atom("_NET_WM_STATE_MAXIMIZED_VERT"), maximized);
    setNetWmState(m_connection->atom("_NET_WM_STATE_MAXIMIZED_HORZ"), maximized);
    if (states.testFlag(Qt::WindowMinimized)) {
        // ICCCM 4.1.4: a WM_CHANGE_STATE message with IconicState asks the window manager to iconify the window.
        xcb_client_message_event_t event = {};
        event.response_type = XCB_CLIENT_MESSAGE;
        event.format = 32;
        event.window = m_id;
        event.type = m_connection->atom("WM_CHANGE_STATE");
        event.data.data32[0] = 3; // IconicState
        const xcb_window_t root = m_connection->rootWindow();
        xcb_send_event(m_connection->xcb(), 0, root,
                       XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
                       reinterpret_cast<const char *>(&event));
        m_connection->flush();
    }
}

void QXcbWindow::setWindowFlags(Qt::WindowFlags flags) {
    xcb_connection_t *c = m_connection->xcb();
    // Frameless: the Motif hints, which window managers read for decorations (flags = decorations given).
    const xcb_atom_t motif = m_connection->atom("_MOTIF_WM_HINTS");
    if (flags & Qt::FramelessWindowHint) {
        const uint32_t hints[5] = {2u, 0u, 0u, 0u, 0u};
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, motif, motif, 32, 5, hints);
    } else {
        xcb_delete_property(c, m_id, motif);
    }
    // No focus: WM_HINTS with the input field false.
    uint32_t wmHints[9] = {};
    wmHints[0] = 1u; // InputHint: the second field says whether the window takes the keyboard focus
    wmHints[1] = (flags & Qt::WindowDoesNotAcceptFocus) ? 0u : 1u;
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 32, 9, wmHints);
    // Bypassing the window manager needs override-redirect, which takes effect at the next map.
    const uint32_t overrideRedirect = (flags & Qt::BypassWindowManagerHint) ? 1u : 0u;
    xcb_change_window_attributes(c, m_id, XCB_CW_OVERRIDE_REDIRECT, &overrideRedirect);
    setNetWmState(m_connection->atom("_NET_WM_STATE_ABOVE"), flags.testFlag(Qt::WindowStaysOnTopHint));
    setNetWmState(m_connection->atom("_NET_WM_STATE_BELOW"), flags.testFlag(Qt::WindowStaysOnBottomHint));
    m_connection->flush();
}

void QXcbWindow::restack(uint32_t mode) {
    xcb_configure_window(m_connection->xcb(), m_id, XCB_CONFIG_WINDOW_STACK_MODE, &mode);
    m_connection->flush();
}

void QXcbWindow::raise() { restack(XCB_STACK_MODE_ABOVE); }

void QXcbWindow::lower() { restack(XCB_STACK_MODE_BELOW); }

void QXcbWindow::setWindowTitle(const QString &title) {
    const QByteArray utf8 = title.toUtf8();
    xcb_connection_t *c = m_connection->xcb();
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, m_connection->netWmName(), m_connection->utf8String(), 8,
                        static_cast<uint32_t>(utf8.size()), utf8.constData());
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, XCB_ATOM_WM_NAME, m_connection->utf8String(), 8,
                        static_cast<uint32_t>(utf8.size()), utf8.constData());
    m_connection->flush();
}

// _NET_WM_ICON is a list of images, each its width, its height and then its pixels as 0xAARRGGBB.
void QXcbWindow::setWindowIcon(const QIcon &icon) {
    xcb_connection_t *c = m_connection->xcb();
    const xcb_atom_t netWmIcon = m_connection->atom("_NET_WM_ICON");
    if (icon.isNull()) {
        xcb_delete_property(c, m_id, netWmIcon);
        m_connection->flush();
        return;
    }
    std::vector<uint32_t> data;
    for (int extent : {16, 24, 32, 48, 64, 128}) {
        const QImage image = icon.pixmap(QSize(extent, extent)).toImage().convertToFormat(QImage::Format_ARGB32);
        if (image.isNull())
            continue;
        data.push_back(static_cast<uint32_t>(image.width()));
        data.push_back(static_cast<uint32_t>(image.height()));
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                data.push_back(image.pixel(x, y));
    }
    if (!data.empty())
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, m_id, netWmIcon, XCB_ATOM_CARDINAL, 32,
                            static_cast<uint32_t>(data.size()), data.data());
    m_connection->flush();
}

void QXcbWindow::requestActivateWindow() {
    xcb_set_input_focus(m_connection->xcb(), XCB_INPUT_FOCUS_POINTER_ROOT, m_id, XCB_CURRENT_TIME);
    m_connection->flush();
}

QXcbBackingStore::QXcbBackingStore(QWindow *window, QXcbConnection *connection)
    : QPlatformBackingStore(window), m_connection(connection) {}

QXcbBackingStore::~QXcbBackingStore() {
    m_image = QImage(); // before the memory it may point into goes
    releaseShm();
    if (m_gc)
        xcb_free_gc(m_connection->xcb(), m_gc);
}

bool QXcbBackingStore::attachShm(const QSize &native) {
#ifdef NT_HAVE_XCB_SHM
    if (m_shmUnavailable || native.isEmpty())
        return false;
    xcb_connection_t *c = m_connection->xcb();
    const xcb_query_extension_reply_t *extension = xcb_get_extension_data(c, &xcb_shm_id);
    if (!extension || !extension->present) {
        m_shmUnavailable = true;
        return false;
    }
    const size_t bytes = static_cast<size_t>(native.width()) * 4 * static_cast<size_t>(native.height());
    const int id = shmget(IPC_PRIVATE, bytes, IPC_CREAT | 0600);
    if (id < 0)
        return false;
    void *address = shmat(id, nullptr, 0);
    // shmat() says that it failed with the address -1.
    if (reinterpret_cast<std::intptr_t>(address) == -1) {
        shmctl(id, IPC_RMID, nullptr);
        return false;
    }
    const xcb_shm_seg_t segment = xcb_generate_id(c);
    xcb_generic_error_t *error = xcb_request_check(c, xcb_shm_attach_checked(c, segment, static_cast<uint32_t>(id), 0));
    // Marked for removal now: the segment lives until the server and this process have both let go of it, also
    // when the process dies.
    shmctl(id, IPC_RMID, nullptr);
    if (error) {
        // The server cannot reach the segment: it runs on another machine. Not tried again.
        std::free(error);
        shmdt(address);
        m_shmUnavailable = true;
        return false;
    }
    m_shmSeg = segment;
    m_shmData = static_cast<uchar *>(address);
    return true;
#else
    (void)native;
    return false;
#endif
}

void QXcbBackingStore::releaseShm() {
#ifdef NT_HAVE_XCB_SHM
    if (m_shmSeg)
        xcb_shm_detach(m_connection->xcb(), m_shmSeg);
    if (m_shmData)
        shmdt(m_shmData);
#endif
    m_shmSeg = 0;
    m_shmData = nullptr;
}

// A copy with memory of its own: a QImage that shared the segment would make the next QPainter on the backing
// store move its pixels out of it.
QImage QXcbBackingStore::toImage() const { return m_shmData ? m_image.copy() : m_image; }

void QXcbBackingStore::resize(const QSize &size, const QRegion &staticContents) {
    (void)staticContents;
    const qreal ratio = m_connection->scale();
    const QSize native(m_connection->toNative(size.width()), m_connection->toNative(size.height()));
    if (m_image.size() == native && m_image.devicePixelRatio() == ratio)
        return;
    m_image = QImage(); // before the memory it may point into goes
    releaseShm();
    const auto *handle = dynamic_cast<const QXcbWindow *>(window() ? window()->handle() : nullptr);
    m_argb = handle && handle->hasAlpha();
    const QImage::Format format = m_argb ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32;
    QImage image = attachShm(native) ? QImage(m_shmData, native.width(), native.height(),
                                              static_cast<qsizetype>(native.width()) * 4, format)
                                     : QImage(native, format);
    image.setDevicePixelRatio(ratio);
    image.fill(m_argb ? Qt::transparent : Qt::white);
    m_image = image;
}

// What is painted over a see-through window replaces what was there, so the region starts out clear.
void QXcbBackingStore::beginPaint(const QRegion &region) {
    if (!m_argb || m_image.isNull())
        return;
    QPainter painter(&m_image);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    for (const QRect &rect : region.rects())
        painter.fillRect(rect, Qt::transparent);
}

void QXcbBackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    if (m_image.isNull() || !window || !window->handle())
        return;
    xcb_connection_t *c = m_connection->xcb();
    const xcb_window_t target = static_cast<xcb_window_t>(window->winId());
    if (!m_gc || m_gcWindow != target) {
        if (m_gc)
            xcb_free_gc(c, m_gc);
        m_gc = xcb_generate_id(c);
        m_gcWindow = target;
        const uint32_t noExposures = 0;
        xcb_create_gc(c, m_gc, target, XCB_GC_GRAPHICS_EXPOSURES, &noExposures);
    }
    // 24 bytes of the request are the header of PutImage.
    const size_t maxBytes = m_connection->maxRequestBytes() - 24;
    bool shared = false; // a rectangle was left for the server to copy out of the shared segment
    // The region is in window coordinates; the image has the pixels of the screen.
    const QPoint nativeOffset(m_connection->toNative(offset.x()), m_connection->toNative(offset.y()));
    for (const QRect &logical : region.rects()) {
        const QRect shifted = logical.translated(offset);
        const int left = m_connection->toNative(shifted.x());
        const int top = m_connection->toNative(shifted.y());
        const QRect rectIn(left, top, m_connection->toNative(shifted.x() + shifted.width()) - left,
                           m_connection->toNative(shifted.y() + shifted.height()) - top);
        const QRect rect = rectIn.intersected(m_image.rect());
        if (rect.isEmpty())
            continue;
#ifdef NT_HAVE_XCB_SHM
        // The server copies the rectangle out of the shared segment. Only while the image still has its pixels
        // there: a copy of it that was written to would have moved them.
        if (m_shmSeg && m_image.constBits() == m_shmData) {
            xcb_shm_put_image(c, target, m_gc, static_cast<uint16_t>(m_image.width()),
                              static_cast<uint16_t>(m_image.height()), static_cast<uint16_t>(rect.left()),
                              static_cast<uint16_t>(rect.top()), static_cast<uint16_t>(rect.width()),
                              static_cast<uint16_t>(rect.height()),
                              static_cast<int16_t>(rect.left() - nativeOffset.x()),
                              static_cast<int16_t>(rect.top() - nativeOffset.y()), m_argb ? 32 : m_connection->depth(),
                              XCB_IMAGE_FORMAT_Z_PIXMAP, 0, m_shmSeg, 0);
            shared = true;
            continue;
        }
#endif
        const size_t rowBytes = static_cast<size_t>(rect.width()) * 4;
        const int rowsPerRequest = static_cast<int>(std::max<size_t>(1, std::min<size_t>(maxBytes / rowBytes, 0xffff)));
        for (int y = rect.top(); y <= rect.bottom(); y += rowsPerRequest) {
            const int rows = std::min(rowsPerRequest, rect.bottom() - y + 1);
            const size_t bytes = rowBytes * static_cast<size_t>(rows);
            // Rows as wide as the image follow one another in it and are sent as they are; narrower ones are
            // gathered first.
            const uchar *data = m_image.constScanLine(y);
            if (rect.width() != m_image.width() || static_cast<size_t>(m_image.bytesPerLine()) != rowBytes) {
                if (m_flushBuffer.size() < bytes)
                    m_flushBuffer.resize(bytes);
                for (int r = 0; r < rows; ++r)
                    std::memcpy(m_flushBuffer.data() + rowBytes * static_cast<size_t>(r),
                                m_image.constScanLine(y + r) + static_cast<size_t>(rect.left()) * 4, rowBytes);
                data = m_flushBuffer.data();
            }
            xcb_put_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, target, m_gc, static_cast<uint16_t>(rect.width()),
                          static_cast<uint16_t>(rows), static_cast<int16_t>(rect.left() - nativeOffset.x()),
                          static_cast<int16_t>(y - nativeOffset.y()), 0, m_argb ? 32 : m_connection->depth(),
                          static_cast<uint32_t>(bytes), data);
        }
    }
    // The server copies shared pixels when it gets to the request, not now. The next paint would change them
    // under it (cleared for the next frame of a video, it showed as black flashes), so wait until the server has
    // dealt with everything sent: a request with a reply, answered after the copies.
    if (shared) {
        std::free(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr));
        return;
    }
    m_connection->flush();
}
