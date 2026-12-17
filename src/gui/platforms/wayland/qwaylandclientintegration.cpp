// MIT License - see LICENSE
#include "qwaylandclientintegration_p.h"

#include "qpa/qwindowsysteminterface_p.h"
#include "qwindow_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qthread.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qwindow.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace QtWaylandClientPrivate {

namespace {

// Requests and events by their opcodes, as the interfaces in qwaylandclientwire.cpp list them.
namespace surface {
constexpr std::uint32_t kDestroy = 0, kAttach = 1, kDamage = 2, kSetOpaqueRegion = 4, kCommit = 6, kSetBufferScale = 8,
                        kDamageBuffer = 9;
}
namespace toplevel {
constexpr std::uint32_t kDestroy = 0, kSetParent = 1, kSetTitle = 2, kSetAppId = 3, kSetMaximized = 9,
                        kUnsetMaximized = 10, kSetFullscreen = 11, kUnsetFullscreen = 12, kSetMinimized = 13;
constexpr std::uint32_t kConfigure = 0, kClose = 1;
} // namespace toplevel

constexpr std::uint32_t kShmFormatArgb8888 = 0;
constexpr std::uint32_t kSeatPointer = 1, kSeatKeyboard = 2, kSeatTouch = 4;
constexpr std::uint32_t kDecorationClientSide = 1, kDecorationServerSide = 2;
// xdg_positioner
constexpr std::uint32_t kAnchorTopLeft = 5, kGravityBottomRight = 8;
constexpr std::uint32_t kAdjustSlideX = 1, kAdjustSlideY = 2, kAdjustFlipX = 4, kAdjustFlipY = 8;
// Linux button codes (BTN_LEFT and on)
constexpr std::uint32_t kButtonLeft = 0x110, kButtonRight = 0x111, kButtonMiddle = 0x112, kButtonSide = 0x113,
                        kButtonExtra = 0x114;

// The most recent version of each interface that this client implements.
constexpr std::uint32_t kMaxCompositor = 4, kMaxWmBase = 6, kMaxOutput = 4, kMaxSeat = 9;

int createAnonymousFile(std::size_t size) {
    int fd = -1;
#ifdef MFD_CLOEXEC
    fd = ::memfd_create("nt-wayland-shm", MFD_CLOEXEC);
#endif
    if (fd < 0) {
        QByteArray path = qgetenv("XDG_RUNTIME_DIR");
        if (path.isEmpty())
            path = "/tmp";
        path += "/nt-wayland-shm-XXXXXX";
        fd = ::mkostemp(path.data(), O_CLOEXEC);
        if (fd < 0)
            return -1;
        ::unlink(path.constData());
    }
    int result = 0;
    do {
        result = ::ftruncate(fd, static_cast<off_t>(size));
    } while (result < 0 && errno == EINTR);
    if (result < 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool isPopupType(Qt::WindowFlags flags) {
    const Qt::WindowFlags type = flags & Qt::WindowType_Mask;
    return type == Qt::Popup || type == Qt::ToolTip;
}

// The shapes of the cursor-shape-v1 protocol.
std::uint32_t cursorShapeValue(Qt::CursorShape shape) {
    switch (shape) {
    case Qt::CrossCursor:
        return 8; // crosshair
    case Qt::WaitCursor:
        return 6; // wait
    case Qt::IBeamCursor:
        return 9; // text
    case Qt::SizeVerCursor:
        return 27; // ns_resize
    case Qt::SizeHorCursor:
        return 26; // ew_resize
    case Qt::SizeBDiagCursor:
        return 28; // nesw_resize
    case Qt::SizeFDiagCursor:
        return 29; // nwse_resize
    case Qt::SizeAllCursor:
        return 32; // all_scroll
    case Qt::SplitVCursor:
        return 31; // row_resize
    case Qt::SplitHCursor:
        return 30; // col_resize
    case Qt::PointingHandCursor:
        return 4; // pointer
    case Qt::ForbiddenCursor:
        return 15; // not_allowed
    case Qt::WhatsThisCursor:
        return 3; // help
    case Qt::BusyCursor:
        return 5; // progress
    case Qt::OpenHandCursor:
        return 16; // grab
    case Qt::ClosedHandCursor:
        return 17; // grabbing
    case Qt::DragCopyCursor:
        return 12; // copy
    case Qt::DragMoveCursor:
        return 13; // move
    case Qt::DragLinkCursor:
        return 11; // alias
    default:
        return 1; // default
    }
}

// The arrow that shows where the compositor has no cursor-shape protocol, from the same picture as linuxfb's.
const char *const kArrow[] = {
    "#           ", "##          ", "#.#         ", "#..#        ", "#...#       ", "#....#      ", "#.....#     ",
    "#......#    ", "#.......#   ", "#........#  ", "#.........# ", "#......#####", "#...#..#    ", "#..# #..#   ",
    "#.#  #..#   ", "##    #..#  ", "#     #..#  ", "       #..# ", "       ###  ",
};
constexpr int kArrowWidth = 12;
constexpr int kArrowHeight = 19;

bool isModifierKey(int key) {
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_ScrollLock:
        return true;
    default:
        return false;
    }
}

} // namespace

// ----------------------------------------------------------------------------------------------------------- screen

Screen::Screen(Integration *integration, std::uint32_t globalName, std::uint32_t version)
    : m_integration(integration), m_globalName(globalName) {
    m_output = std::make_unique<Proxy>(integration->connection(), &kOutputInterface, version);
    if (version >= 3)
        m_output->setDestructor(0); // release
    m_output->onEvent = [this](std::uint32_t opcode, const Args &args) { event(opcode, args); };
}

Screen::~Screen() = default;

Screen *Screen::placeholder(Integration *integration) {
    auto *screen = new Screen;
    screen->m_integration = integration;
    screen->m_name = QStringLiteral("placeholder");
    return screen;
}

QRect Screen::geometry() const {
    QSize size = m_modeSize / m_scale;
    if (m_transform % 2 == 1) // 90 and 270 degrees, flipped or not
        size.transpose();
    return QRect(m_position, size);
}

QSizeF Screen::physicalSize() const {
    if (m_physicalMm.width() > 0 && m_physicalMm.height() > 0)
        return QSizeF(m_physicalMm);
    return QPlatformScreen::physicalSize();
}

void Screen::event(std::uint32_t opcode, const Args &args) {
    switch (opcode) {
    case 0: // geometry: x, y, physical width and height, subpixel, make, model, transform
        m_position = QPoint(args[0].i, args[1].i);
        m_physicalMm = QSize(args[2].i, args[3].i);
        m_makeModel = QString::fromUtf8(args[5].bytes) + QLatin1Char(' ') + QString::fromUtf8(args[6].bytes);
        m_transform = args[7].i;
        break;
    case 1:                 // mode: flags, width, height, refresh
        if (args[0].u & 1u) // the current mode
            m_modeSize = QSize(args[1].i, args[2].i);
        break;
    case 2: // done
        changed();
        return;
    case 3: // scale
        m_scale = std::max(1, args[0].i);
        break;
    case 4: // name
        m_name = QString::fromUtf8(args[0].bytes);
        break;
    default:
        break;
    }
    if (m_output->version() < 2) // no done event: each event is complete
        changed();
}

void Screen::changed() {
    if (m_name.isEmpty())
        m_name = m_makeModel.trimmed();
    m_integration->screenChanged(this);
}

// ------------------------------------------------------------------------------------------------------- shm buffer

ShmBuffer::ShmBuffer(Integration *integration, const QSize &size) : m_size(size) {
    if (size.isEmpty())
        return;
    const int stride = size.width() * 4;
    m_bytes = static_cast<std::size_t>(stride) * static_cast<std::size_t>(size.height());
    m_fd = createAnonymousFile(m_bytes);
    if (m_fd < 0)
        return;
    void *data = ::mmap(nullptr, m_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, m_fd, 0);
    if (data == MAP_FAILED) { // NOLINT(cppcoreguidelines-pro-type-cstyle-cast)
        ::close(m_fd);
        m_fd = -1;
        return;
    }
    m_data = data;
    Connection *connection = integration->connection();
    m_pool = std::make_unique<Proxy>(connection, &kShmPoolInterface, 1);
    m_pool->setDestructor(1);
    integration->shm()->send(0,
                             {Arg::Object(m_pool->id()), Arg::Fd(m_fd), Arg::Int(static_cast<std::int32_t>(m_bytes))});
    m_buffer = std::make_unique<Proxy>(connection, &kBufferInterface, 1);
    m_buffer->setDestructor(0);
    m_pool->send(0, {Arg::Object(m_buffer->id()), Arg::Int(0), Arg::Int(size.width()), Arg::Int(size.height()),
                     Arg::Int(stride), Arg::Uint(kShmFormatArgb8888)});
    m_buffer->onEvent = [this](std::uint32_t, const Args &) {
        busy = false;
        if (onRelease)
            onRelease();
    };
}

ShmBuffer::~ShmBuffer() {
    m_buffer.reset();
    m_pool.reset();
    if (m_data)
        ::munmap(m_data, m_bytes);
    if (m_fd >= 0)
        ::close(m_fd);
}

QImage ShmBuffer::image() const {
    if (!m_data)
        return QImage();
    return QImage(static_cast<uchar *>(m_data), m_size.width(), m_size.height(),
                  static_cast<qsizetype>(m_size.width()) * 4, QImage::Format_ARGB32_Premultiplied);
}

// ----------------------------------------------------------------------------------------------------------- window

Window::Window(QWindow *window, Integration *integration) : QPlatformWindow(window), m_integration(integration) {
    m_surface = std::make_unique<Proxy>(integration->connection(), &kSurfaceInterface,
                                        std::min(integration->compositorVersion(), kMaxCompositor));
    m_surface->setDestructor(surface::kDestroy);
    integration->compositor()->send(0, {Arg::Object(m_surface->id())});
    m_states = window->windowStates();
    integration->addWindow(this);
}

Window::~Window() {
    if (m_visible)
        destroyRole();
    m_buffers.clear();
    m_surface.reset();
    m_integration->removeWindow(this);
}

bool Window::isTranslucent() const { return window()->property("_nt_translucent").toBool(); }

void Window::forgetWindow(const Window *gone) {
    if (m_parent == gone)
        m_parent = nullptr;
    if (m_transientParent == gone)
        m_transientParent = nullptr;
    if (m_popupParent == gone) {
        // The compositor already dismissed a popup whose parent went away.
        destroyRole();
        m_popupParent = nullptr;
    }
}

const Window *Window::roleWindow() const {
    const Window *w = this;
    while (w->m_parent && !w->m_xdgSurface)
        w = w->m_parent;
    return w;
}

int Window::bufferScale() const { return std::max(1, static_cast<int>(std::ceil(window()->devicePixelRatio()))); }

void Window::setGeometry(const QRect &rect) {
    const QRect before = geometry();
    QPlatformWindow::setGeometry(rect);
    if (!m_visible)
        return;
    if (m_subsurface && rect.topLeft() != before.topLeft()) {
        m_subsurface->send(1, {Arg::Int(rect.x()), Arg::Int(rect.y())}); // set_position
        commitParent();
    }
    if (m_configured && rect.size() != before.size())
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), rect.size())));
}

void Window::setVisible(bool visible) {
    if (visible == m_visible)
        return;
    m_visible = visible;
    if (visible) {
        createRole();
    } else {
        destroyRole();
        m_waitingImage = QImage();
        m_waitingRegion = QRegion();
    }
}

void Window::setWindowTitle(const QString &title) {
    m_title = title;
    if (m_toplevel)
        m_toplevel->send(toplevel::kSetTitle, {Arg::String(title.toUtf8())});
}

void Window::setParent(const QPlatformWindow *parent) {
    // Every platform window of this integration is a Window.
    m_parent = static_cast<Window *>(const_cast<QPlatformWindow *>(parent));
    if (m_visible) {
        destroyRole();
        createRole();
    }
}

void Window::setTransientParent(const QPlatformWindow *parent) {
    m_transientParent = static_cast<Window *>(const_cast<QPlatformWindow *>(parent));
    if (m_toplevel) {
        const Window *role = m_transientParent ? m_transientParent->roleWindow() : nullptr;
        const std::uint32_t id = role && role->m_toplevel ? role->m_toplevel->id() : 0;
        m_toplevel->send(toplevel::kSetParent, {Arg::Object(id)});
    }
}

void Window::setWindowStates(Qt::WindowStates states) {
    m_states = states;
    applyStates();
}

void Window::setWindowFlags(Qt::WindowFlags flags) {
    if (m_decoration)
        m_decoration->send(
            1, {Arg::Uint(flags.testFlag(Qt::FramelessWindowHint) ? kDecorationClientSide : kDecorationServerSide)});
}

void Window::setCursor(Qt::CursorShape shape) {
    m_cursor = shape;
    m_integration->cursorChanged(this);
}

void Window::applyStates() {
    if (!m_toplevel)
        return;
    const auto changed = [this](Qt::WindowState state) {
        return m_states.testFlag(state) != m_appliedStates.testFlag(state);
    };
    if (changed(Qt::WindowMaximized))
        m_toplevel->send(m_states.testFlag(Qt::WindowMaximized) ? toplevel::kSetMaximized : toplevel::kUnsetMaximized);
    if (changed(Qt::WindowFullScreen)) {
        if (m_states.testFlag(Qt::WindowFullScreen))
            m_toplevel->send(toplevel::kSetFullscreen, {Arg::Object(0u)});
        else
            m_toplevel->send(toplevel::kUnsetFullscreen);
    }
    // A window can be asked to minimize, but not to come back: the compositor brings it back.
    if (m_states.testFlag(Qt::WindowMinimized) && !m_appliedStates.testFlag(Qt::WindowMinimized))
        m_toplevel->send(toplevel::kSetMinimized);
    m_appliedStates = m_states;
}

void Window::createRole() {
    if (m_parent) {
        if (m_integration->subcompositor())
            createSubsurface();
        return;
    }
    if (isPopupType(window()->flags())) {
        Window *parent = m_transientParent ? m_transientParent : m_integration->lastInputWindow();
        if (parent && parent != this && parent->roleWindow()->m_xdgSurface) {
            createPopup(parent);
            return;
        }
        // A popup without a parent that shows is a top-level window, as in Qt.
    }
    createToplevel();
}

void Window::createToplevel() {
    Connection *connection = m_integration->connection();
    Proxy *wmBase = m_integration->wmBase();
    m_xdgSurface = std::make_unique<Proxy>(connection, &kXdgSurfaceInterface, wmBase->version());
    m_xdgSurface->setDestructor(0);
    wmBase->send(2, {Arg::Object(m_xdgSurface->id()), Arg::Object(m_surface->id())}); // get_xdg_surface
    m_xdgSurface->onEvent = [this](std::uint32_t, const Args &args) { configured(args[0].u); };
    m_toplevel = std::make_unique<Proxy>(connection, &kToplevelInterface, wmBase->version());
    m_toplevel->setDestructor(toplevel::kDestroy);
    m_xdgSurface->send(1, {Arg::Object(m_toplevel->id())}); // get_toplevel
    m_toplevel->onEvent = [this](std::uint32_t opcode, const Args &args) { toplevelEvent(opcode, args); };
    if (!m_title.isEmpty())
        m_toplevel->send(toplevel::kSetTitle, {Arg::String(m_title.toUtf8())});
    QString appId = QGuiApplication::desktopFileName();
    if (appId.isEmpty())
        appId = QCoreApplication::applicationName();
    if (!appId.isEmpty())
        m_toplevel->send(toplevel::kSetAppId, {Arg::String(appId.toUtf8())});
    if (m_transientParent) {
        const Window *role = m_transientParent->roleWindow();
        if (role->m_toplevel)
            m_toplevel->send(toplevel::kSetParent, {Arg::Object(role->m_toplevel->id())});
    }
    if (Proxy *manager = m_integration->decorationManager()) {
        m_decoration = std::make_unique<Proxy>(connection, &kToplevelDecorationInterface, 1);
        m_decoration->setDestructor(0);
        manager->send(1, {Arg::Object(m_decoration->id()), Arg::Object(m_toplevel->id())});
        setWindowFlags(window()->flags());
    }
    m_appliedStates = Qt::WindowNoState;
    applyStates();
    m_surface->send(surface::kCommit); // asks for the first configure
}

void Window::createPopup(Window *parent) {
    const Window *role = parent->roleWindow();
    m_popupParent = const_cast<Window *>(role);
    Connection *connection = m_integration->connection();
    Proxy *wmBase = m_integration->wmBase();
    // The popup is placed at its position relative to the parent's, with the anchor inside the parent (as the
    // protocol asks) and the rest as an offset; the compositor flips or slides it where it would not fit.
    const QRect parentRect = role->geometry();
    const QPoint relative = geometry().topLeft() - parentRect.topLeft();
    const QPoint anchor(std::clamp(relative.x(), 0, std::max(0, parentRect.width() - 1)),
                        std::clamp(relative.y(), 0, std::max(0, parentRect.height() - 1)));
    const QPoint offset = relative - anchor;
    Proxy positioner(connection, &kPositionerInterface, wmBase->version());
    positioner.setDestructor(0);
    wmBase->send(1, {Arg::Object(positioner.id())}); // create_positioner
    positioner.send(1, {Arg::Int(std::max(1, geometry().width())), Arg::Int(std::max(1, geometry().height()))});
    positioner.send(2, {Arg::Int(anchor.x()), Arg::Int(anchor.y()), Arg::Int(1), Arg::Int(1)});
    positioner.send(3, {Arg::Uint(kAnchorTopLeft)});
    positioner.send(4, {Arg::Uint(kGravityBottomRight)});
    positioner.send(5, {Arg::Uint(kAdjustSlideX | kAdjustSlideY | kAdjustFlipX | kAdjustFlipY)});
    if (!offset.isNull())
        positioner.send(6, {Arg::Int(offset.x()), Arg::Int(offset.y())});

    m_xdgSurface = std::make_unique<Proxy>(connection, &kXdgSurfaceInterface, wmBase->version());
    m_xdgSurface->setDestructor(0);
    wmBase->send(2, {Arg::Object(m_xdgSurface->id()), Arg::Object(m_surface->id())});
    m_xdgSurface->onEvent = [this](std::uint32_t, const Args &args) { configured(args[0].u); };
    m_popup = std::make_unique<Proxy>(connection, &kPopupInterface, wmBase->version());
    m_popup->setDestructor(0);
    m_xdgSurface->send(2, {Arg::Object(m_popup->id()), Arg::Object(role->m_xdgSurface->id()),
                           Arg::Object(positioner.id())}); // get_popup
    m_popup->onEvent = [this](std::uint32_t opcode, const Args &args) { popupEvent(opcode, args); };
    // A menu takes the input until it closes; a tool tip does not.
    const bool menu = (window()->flags() & Qt::WindowType_Mask) == Qt::Popup;
    if (menu && m_integration->seat() && m_integration->inputSerial() != 0)
        m_popup->send(1, {Arg::Object(m_integration->seat()->id()), Arg::Uint(m_integration->inputSerial())});
    m_surface->send(surface::kCommit);
}

void Window::createSubsurface() {
    m_subsurface = std::make_unique<Proxy>(m_integration->connection(), &kSubsurfaceInterface, 1);
    m_subsurface->setDestructor(0);
    m_integration->subcompositor()->send(
        1, {Arg::Object(m_subsurface->id()), Arg::Object(m_surface->id()), Arg::Object(m_parent->m_surface->id())});
    m_subsurface->send(1, {Arg::Int(geometry().x()), Arg::Int(geometry().y())});
    m_subsurface->send(5); // set_desync: the child shows its frames without waiting for the parent's
    commitParent();
    m_configured = true;
    QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), geometry().size())));
}

void Window::commitParent() const {
    // A subsurface's position and stacking are state of its parent, which takes them on its next commit.
    if (m_parent && m_parent->m_surface && m_parent->m_configured)
        m_parent->m_surface->send(surface::kCommit);
}

void Window::destroyRole() {
    // Popups go before their parent, the topmost first, as xdg-shell asks.
    for (Window *other : m_integration->windows())
        if (other != this && other->m_popupParent == this && (other->m_popup || other->m_xdgSurface))
            other->destroyRole();
    m_decoration.reset();
    m_popup.reset();
    m_toplevel.reset();
    m_xdgSurface.reset();
    const bool hadSubsurface = m_subsurface != nullptr;
    m_subsurface.reset();
    if (hadSubsurface)
        commitParent();
    m_popupParent = nullptr;
    if (m_surface && m_configured) {
        // Unmaps the surface: a later show starts again from a configure, and all of the next frame is new.
        m_surface->send(surface::kAttach, {Arg::Object(0u), Arg::Int(0), Arg::Int(0)});
        m_surface->send(surface::kCommit);
    }
    m_configured = false;
    m_committedSize = QSize();
    for (auto &buffer : m_buffers)
        buffer->stale = QRegion(QRect(QPoint(0, 0), buffer->size()));
}

void Window::toplevelEvent(std::uint32_t opcode, const Args &args) {
    if (opcode == toplevel::kConfigure) {
        // The size the compositor suggests (0 by 0: the window picks), and the states (an array of uint32).
        m_pendingSize = QSize(args[0].i, args[1].i);
    } else if (opcode == toplevel::kClose) {
        QWindowSystemInterface::handleCloseEvent(window());
    }
}

void Window::popupEvent(std::uint32_t opcode, const Args &args) {
    if (opcode == 0) { // configure: x, y relative to the parent, width, height
        m_pendingPosition = QPoint(args[0].i, args[1].i);
        m_pendingSize = QSize(args[2].i, args[3].i);
    } else if (opcode == 1) { // popup_done: the compositor dismissed it
        QWindowSystemInterface::handleCloseEvent(window());
    }
}

void Window::configured(std::uint32_t serial) {
    m_xdgSurface->send(4, {Arg::Uint(serial)}); // ack_configure
    QRect rect = geometry();
    if (m_pendingSize.width() > 0 && m_pendingSize.height() > 0)
        rect.setSize(m_pendingSize);
    if (m_popup && m_popupParent)
        rect.moveTopLeft(m_popupParent->geometry().topLeft() + m_pendingPosition);
    const bool first = !m_configured;
    m_configured = true;
    if (rect != geometry()) {
        QPlatformWindow::setGeometry(rect);
        QWindowSystemInterface::handleGeometryChange(window(), rect);
    }
    if (first || rect.size() != m_committedSize)
        QWindowSystemInterface::handleExposeEvent(window(), QRegion(QRect(QPoint(0, 0), rect.size())));
    tryCommit();
}

ShmBuffer *Window::freeBuffer(const QSize &size) {
    // Buffers of another size are of no more use; the compositor keeps what it already shows.
    m_buffers.erase(std::remove_if(m_buffers.begin(), m_buffers.end(),
                                   [&size](const std::unique_ptr<ShmBuffer> &b) { return b->size() != size; }),
                    m_buffers.end());
    for (auto &buffer : m_buffers)
        if (!buffer->busy)
            return buffer.get();
    if (m_buffers.size() >= 3)
        return nullptr; // the next release shows the frame
    auto buffer = std::make_unique<ShmBuffer>(m_integration, size);
    if (!buffer->isValid())
        return nullptr;
    buffer->stale = QRegion(QRect(QPoint(0, 0), size));
    buffer->onRelease = [this] { tryCommit(); };
    m_buffers.push_back(std::move(buffer));
    return m_buffers.back().get();
}

void Window::present(const QImage &image, const QRegion &region) {
    if (image.isNull())
        return;
    if (m_waitingImage.size() != image.size())
        m_waitingRegion = QRegion(QRect(QPoint(0, 0), geometry().size()));
    m_waitingImage = image;
    m_waitingRegion += region;
    tryCommit();
}

void Window::tryCommit() {
    if (!m_visible || !m_configured || m_waitingImage.isNull() || !m_surface)
        return;
    const QImage source = m_waitingImage.format() == QImage::Format_ARGB32_Premultiplied
                              ? m_waitingImage
                              : m_waitingImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QSize size = source.size();
    ShmBuffer *buffer = freeBuffer(size);
    if (!buffer)
        return;
    const qreal ratio = source.devicePixelRatio();
    const QRect bounds(QPoint(0, 0), size);
    QRegion damage;
    for (const QRect &r : m_waitingRegion.rects()) {
        const QRect device(
            QPoint(static_cast<int>(std::floor(r.left() * ratio)), static_cast<int>(std::floor(r.top() * ratio))),
            QPoint(static_cast<int>(std::ceil((r.right() + 1) * ratio)) - 1,
                   static_cast<int>(std::ceil((r.bottom() + 1) * ratio)) - 1));
        damage += device.intersected(bounds);
    }
    if (size != m_committedSize)
        damage = QRegion(bounds);
    for (auto &b : m_buffers)
        b->stale += damage;
    QImage target = buffer->image();
    for (const QRect &r : buffer->stale.intersected(QRegion(bounds)).rects()) {
        const std::size_t bytes = static_cast<std::size_t>(r.width()) * 4;
        for (int y = r.top(); y <= r.bottom(); ++y)
            std::memcpy(target.scanLine(y) + static_cast<std::ptrdiff_t>(r.left()) * 4,
                        source.constScanLine(y) + static_cast<std::ptrdiff_t>(r.left()) * 4, bytes);
    }
    buffer->stale = QRegion();
    buffer->busy = true;

    const int scale = std::max(1, static_cast<int>(std::lround(ratio)));
    const std::uint32_t version = m_surface->version();
    m_surface->send(surface::kAttach, {Arg::Object(buffer->buffer()->id()), Arg::Int(0), Arg::Int(0)});
    if (scale != m_committedScale && version >= 3) {
        m_surface->send(surface::kSetBufferScale, {Arg::Int(scale)});
        m_committedScale = scale;
    }
    for (const QRect &r : damage.rects()) {
        if (version >= 4) {
            m_surface->send(surface::kDamageBuffer,
                            {Arg::Int(r.x()), Arg::Int(r.y()), Arg::Int(r.width()), Arg::Int(r.height())});
        } else {
            m_surface->send(surface::kDamage,
                            {Arg::Int(r.x() / scale), Arg::Int(r.y() / scale),
                             Arg::Int((r.width() + scale - 1) / scale), Arg::Int((r.height() + scale - 1) / scale)});
        }
    }
    if (size != m_committedSize && !isTranslucent()) {
        // An opaque window says so: the compositor need not draw what is under it.
        Proxy region(m_integration->connection(), &kRegionInterface, 1);
        region.setDestructor(0);
        m_integration->compositor()->send(1, {Arg::Object(region.id())}); // create_region
        region.send(1, {Arg::Int(0), Arg::Int(0), Arg::Int(size.width() / scale), Arg::Int(size.height() / scale)});
        m_surface->send(surface::kSetOpaqueRegion, {Arg::Object(region.id())});
    }
    m_surface->send(surface::kCommit);
    m_committedSize = size;
    m_waitingImage = QImage();
    m_waitingRegion = QRegion();
}

// ---------------------------------------------------------------------------------------------------- backing store

void BackingStore::flush(QWindow *window, const QRegion &region, const QPoint &offset) {
    (void)offset;
    auto *platform = static_cast<Window *>(QtPrivate::GuiAccess::platformWindow(window));
    if (platform && !m_image.isNull())
        platform->present(m_image, region);
}

void BackingStore::resize(const QSize &size, const QRegion &staticContents) {
    (void)staticContents;
    const qreal ratio = window()->devicePixelRatio();
    const QSize native(qRound(size.width() * ratio), qRound(size.height() * ratio));
    if (m_image.size() == native && m_image.devicePixelRatio() == ratio)
        return;
    QImage image(native, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    const bool translucent = window()->property("_nt_translucent").toBool();
    image.fill(translucent ? Qt::transparent : Qt::white);
    m_image = image;
}

// What is painted over a see-through window replaces what was there, so the region starts out clear.
void BackingStore::beginPaint(const QRegion &region) {
    if (m_image.isNull() || !window()->property("_nt_translucent").toBool())
        return;
    const qreal ratio = m_image.devicePixelRatio();
    for (const QRect &r : region.rects()) {
        const QRect device =
            QRect(qRound(r.x() * ratio), qRound(r.y() * ratio), qRound(r.width() * ratio), qRound(r.height() * ratio))
                .intersected(m_image.rect());
        for (int y = device.top(); y <= device.bottom(); ++y)
            std::memset(m_image.scanLine(y) + static_cast<std::ptrdiff_t>(device.left()) * 4, 0,
                        static_cast<std::size_t>(device.width()) * 4);
    }
}

// ------------------------------------------------------------------------------------------------------ integration

QPlatformIntegration *Integration::create(const QStringList &options) {
    (void)options;
    std::unique_ptr<Integration> integration(new Integration);
    if (!integration->connect())
        return nullptr;
    return integration.release();
}

Integration::~Integration() {
    m_repeatTimer.reset();
    m_cursorShapeDevice.reset();
    m_cursorBuffer.reset();
    m_cursorSurface.reset();
    m_pointer.reset();
    m_keyboard.reset();
    m_touch.reset();
    m_seat.reset();
    m_screens.clear();
}

bool Integration::connect() {
    m_connection.reset(Connection::connectToCompositor());
    if (!m_connection)
        return false;
    m_repeatTimer = std::make_unique<QTimer>();
    QObject::connect(m_repeatTimer.get(), &QTimer::timeout, m_repeatTimer.get(), [this] {
        if (m_repeatRate > 0)
            m_repeatTimer->start(1000 / m_repeatRate);
        sendKey(m_repeatCode, true, true);
    });
    m_registry = std::make_unique<Proxy>(m_connection.get(), &kRegistryInterface, 1);
    m_registry->onEvent = [this](std::uint32_t opcode, const Args &args) { registryEvent(opcode, args); };
    m_connection->displayRequest(1, {Arg::Object(m_registry->id())}); // get_registry
    // The first round trip brings the globals, which are bound as they come; the second the events of what was
    // bound: the outputs' modes, the seat's capabilities.
    if (!m_connection->roundtrip())
        return false;
    if (!m_compositor || !m_shm || !m_wmBase) {
        qWarning("wayland: the compositor lacks wl_compositor, wl_shm or xdg_wm_base");
        return false;
    }
    if (!m_connection->roundtrip())
        return false;
    m_connection->onBroken = [] {
        // Like Qt, the application cannot go on without its compositor.
        QCoreApplication::exit(1);
    };
    return true;
}

void Integration::registryEvent(std::uint32_t opcode, const Args &args) {
    if (opcode == 1) { // global_remove
        const std::uint32_t name = args[0].u;
        const auto it = std::find_if(m_screens.begin(), m_screens.end(),
                                     [name](const std::unique_ptr<Screen> &s) { return s->globalName() == name; });
        if (it != m_screens.end()) {
            std::unique_ptr<Screen> screen = std::move(*it);
            m_screens.erase(it);
            if (screen->isAnnounced())
                QWindowSystemInterface::handleScreenRemoved(screen.get());
        }
        return;
    }
    const std::uint32_t name = args[0].u;
    const QByteArray interface = args[1].bytes;
    const std::uint32_t version = args[2].u;
    const auto bind = [this, name](std::unique_ptr<Proxy> &proxy, const Interface *iface, std::uint32_t v) {
        proxy = std::make_unique<Proxy>(m_connection.get(), iface, v);
        m_registry->send(
            0, {Arg::Uint(name), Arg::String(QByteArray(iface->name)), Arg::Uint(v), Arg::Object(proxy->id())});
    };
    if (interface == "wl_compositor" && !m_compositor) {
        bind(m_compositor, &kCompositorInterface, std::min(version, kMaxCompositor));
    } else if (interface == "wl_shm" && !m_shm) {
        bind(m_shm, &kShmInterface, 1);
    } else if (interface == "xdg_wm_base" && !m_wmBase) {
        bind(m_wmBase, &kWmBaseInterface, std::min(version, kMaxWmBase));
        m_wmBase->setDestructor(0);
        m_wmBase->onEvent = [this](std::uint32_t, const Args &ping) {
            m_wmBase->send(3, {Arg::Uint(ping[0].u)}); // pong
        };
    } else if (interface == "wl_subcompositor" && !m_subcompositor) {
        bind(m_subcompositor, &kSubcompositorInterface, 1);
        m_subcompositor->setDestructor(0);
    } else if (interface == "zxdg_decoration_manager_v1" && !m_decorationManager) {
        bind(m_decorationManager, &kDecorationManagerInterface, 1);
        m_decorationManager->setDestructor(0);
    } else if (interface == "wp_cursor_shape_manager_v1" && !m_cursorShapeManager) {
        bind(m_cursorShapeManager, &kCursorShapeManagerInterface, 1);
        m_cursorShapeManager->setDestructor(0);
    } else if (interface == "wl_seat" && !m_seat) {
        bindSeat(name, std::min(version, kMaxSeat));
    } else if (interface == "wl_output") {
        auto screen = std::make_unique<Screen>(this, name, std::min(version, kMaxOutput));
        m_registry->send(0, {Arg::Uint(name), Arg::String(QByteArray(kOutputInterface.name)),
                             Arg::Uint(screen->output()->version()), Arg::Object(screen->output()->id())});
        m_screens.push_back(std::move(screen));
    }
}

void Integration::initialize() {
    m_initialized = true;
    for (auto &screen : m_screens)
        screenChanged(screen.get());
    if (m_screens.empty()) {
        // Nt needs a screen; a compositor without outputs (a headless one) gets a placeholder.
        m_screens.emplace_back(Screen::placeholder(this));
        m_screens.back()->setAnnounced(true);
        QWindowSystemInterface::handleScreenAdded(m_screens.back().get());
    }
}

void Integration::screenChanged(Screen *screen) {
    if (!m_initialized)
        return;
    if (!screen->isAnnounced()) {
        screen->setAnnounced(true);
        QWindowSystemInterface::handleScreenAdded(screen);
        // The placeholder goes once a real output is there.
        const auto placeholder = std::find_if(m_screens.begin(), m_screens.end(),
                                              [](const std::unique_ptr<Screen> &s) { return !s->output(); });
        if (placeholder != m_screens.end()) {
            std::unique_ptr<Screen> gone = std::move(*placeholder);
            m_screens.erase(placeholder);
            QWindowSystemInterface::handleScreenRemoved(gone.get());
        }
    } else {
        QWindowSystemInterface::handleScreenGeometryChange(screen);
    }
}

QPlatformWindow *Integration::createPlatformWindow(QWindow *window) const {
    return new Window(window, const_cast<Integration *>(this));
}

QPlatformBackingStore *Integration::createPlatformBackingStore(QWindow *window) const {
    return new BackingStore(window);
}

QEglNativePlatform Integration::eglPlatform() const {
    // OpenGL renders off screen (a framebuffer object) and each frame goes to the window through shared memory.
    QEglNativePlatform native;
    native.platform = 0x31DD; // EGL_PLATFORM_SURFACELESS_MESA
    return native;
}

void Integration::presentOpenGLFrame(QWindow *window, const QImage &frame) {
    QCoreApplication *app = QCoreApplication::instance();
    if (app && QThread::currentThread() != app->thread()) {
        // A render thread: the windows and the connection belong to the thread of the application object.
        QTimer::singleShot(0, window, [this, window, frame] { presentOpenGLFrame(window, frame); });
        return;
    }
    if (auto *platform = static_cast<Window *>(QtPrivate::GuiAccess::platformWindow(window)))
        platform->present(frame, QRegion(QRect(QPoint(0, 0), window->geometry().size())));
}

void Integration::addWindow(Window *window) { m_windows.push_back(window); }

void Integration::removeWindow(Window *window) {
    m_windows.erase(std::remove(m_windows.begin(), m_windows.end(), window), m_windows.end());
    for (Window *other : m_windows)
        other->forgetWindow(window);
    if (m_pointerWindow == window)
        m_pointerWindow = nullptr;
    if (m_keyboardWindow == window) {
        m_keyboardWindow = nullptr;
        m_repeatTimer->stop();
    }
    if (m_lastInputWindow == window)
        m_lastInputWindow = nullptr;
    for (auto &point : m_touchPoints)
        if (point.second.window == window)
            point.second.window = nullptr;
}

Window *Integration::windowForSurface(std::uint32_t surfaceId) const {
    for (Window *window : m_windows)
        if (window->surface() && window->surface()->id() == surfaceId)
            return window;
    return nullptr;
}

// ------------------------------------------------------------------------------------------------------------ input

void Integration::bindSeat(std::uint32_t name, std::uint32_t version) {
    m_seatName = name;
    m_seat = std::make_unique<Proxy>(m_connection.get(), &kSeatInterface, version);
    if (version >= 5)
        m_seat->setDestructor(3); // release
    m_registry->send(0, {Arg::Uint(name), Arg::String(QByteArray(kSeatInterface.name)), Arg::Uint(version),
                         Arg::Object(m_seat->id())});
    m_seat->onEvent = [this](std::uint32_t opcode, const Args &args) { seatEvent(opcode, args); };
}

void Integration::seatEvent(std::uint32_t opcode, const Args &args) {
    if (opcode != 0) // name
        return;
    const std::uint32_t caps = args[0].u;
    const std::uint32_t version = m_seat->version();
    const auto device = [this, version](std::unique_ptr<Proxy> &proxy, const Interface *iface, std::uint32_t request) {
        proxy = std::make_unique<Proxy>(m_connection.get(), iface, version);
        if (version >= 3)
            proxy->setDestructor(iface == &kPointerInterface ? 1 : 0); // release
        m_seat->send(request, {Arg::Object(proxy->id())});
    };
    if ((caps & kSeatPointer) && !m_pointer) {
        device(m_pointer, &kPointerInterface, 0);
        m_pointer->onEvent = [this](std::uint32_t op, const Args &a) { pointerEvent(op, a); };
        if (m_cursorShapeManager) {
            m_cursorShapeDevice = std::make_unique<Proxy>(m_connection.get(), &kCursorShapeDeviceInterface, 1);
            m_cursorShapeDevice->setDestructor(0);
            m_cursorShapeManager->send(1, {Arg::Object(m_cursorShapeDevice->id()), Arg::Object(m_pointer->id())});
        }
    } else if (!(caps & kSeatPointer) && m_pointer) {
        setPointerWindow(nullptr);
        m_cursorShapeDevice.reset();
        m_pointer.reset();
    }
    if ((caps & kSeatKeyboard) && !m_keyboard) {
        device(m_keyboard, &kKeyboardInterface, 1);
        m_keyboard->onEvent = [this](std::uint32_t op, const Args &a) { keyboardEvent(op, a); };
    } else if (!(caps & kSeatKeyboard) && m_keyboard) {
        if (m_repeatTimer)
            m_repeatTimer->stop();
        m_keyboard.reset();
    }
    if ((caps & kSeatTouch) && !m_touch) {
        device(m_touch, &kTouchInterface, 2);
        m_touch->onEvent = [this](std::uint32_t op, const Args &a) { touchEvent(op, a); };
    } else if (!(caps & kSeatTouch) && m_touch) {
        m_touch.reset();
        m_touchPoints.clear();
    }
}

void Integration::setPointerWindow(Window *window) {
    if (m_pointerWindow == window)
        return;
    if (m_pointerWindow)
        QWindowSystemInterface::handleLeaveEvent(m_pointerWindow->window());
    m_pointerWindow = window;
    m_cursorShown = false;
}

void Integration::pointerEvent(std::uint32_t opcode, const Args &args) {
    const auto global = [this] {
        return m_pointerWindow ? m_pointerPosition + QPointF(m_pointerWindow->window()->mapToGlobal(QPoint(0, 0)))
                               : m_pointerPosition;
    };
    const Qt::KeyboardModifiers modifiers = m_keys.modifiers();
    switch (opcode) {
    case 0: { // enter: serial, surface, x, y
        m_enterSerial = args[0].u;
        setPointerWindow(windowForSurface(args[1].u));
        m_pointerPosition = QPointF(args[2].f, args[3].f);
        m_globalPointer = global();
        if (m_pointerWindow) {
            QWindowSystemInterface::handleEnterEvent(m_pointerWindow->window(), m_pointerPosition, m_globalPointer);
            applyCursor(m_pointerWindow->cursorShape());
        }
        break;
    }
    case 1: // leave
        setPointerWindow(nullptr);
        break;
    case 2: // motion: time, x, y
        m_pointerPosition = QPointF(args[1].f, args[2].f);
        m_globalPointer = global();
        if (m_pointerWindow)
            QWindowSystemInterface::handleMouseEvent(m_pointerWindow->window(), m_pointerPosition, m_globalPointer,
                                                     m_buttons, Qt::NoButton, QEvent::MouseMove, modifiers);
        break;
    case 3: { // button: serial, time, button, state
        Qt::MouseButton button = Qt::NoButton;
        switch (args[2].u) {
        case kButtonLeft:
            button = Qt::LeftButton;
            break;
        case kButtonRight:
            button = Qt::RightButton;
            break;
        case kButtonMiddle:
            button = Qt::MiddleButton;
            break;
        case kButtonSide:
            button = Qt::BackButton;
            break;
        case kButtonExtra:
            button = Qt::ForwardButton;
            break;
        default:
            break;
        }
        const bool pressed = args[3].u == 1;
        if (pressed) {
            m_inputSerial = args[0].u;
            m_lastInputWindow = m_pointerWindow;
        }
        if (button == Qt::NoButton || !m_pointerWindow)
            break;
        m_buttons.setFlag(button, pressed);
        QWindowSystemInterface::handleMouseEvent(
            m_pointerWindow->window(), m_pointerPosition, m_globalPointer, m_buttons, button,
            pressed ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, modifiers);
        break;
    }
    case 4: { // axis: time, axis (0 vertical, 1 horizontal), value in surface units
        const double value = args[2].f;
        if (args[1].u == 0)
            m_axisValue.ry() += value;
        else
            m_axisValue.rx() += value;
        m_axisPending = true;
        if (m_pointer->version() < 5)
            flushWheel();
        break;
    }
    case 5: // frame
        flushWheel();
        break;
    case 6: // axis_source: 1 finger, 3 continuous
        m_axisFinger = args[0].u == 1 || args[0].u == 3;
        break;
    case 8:   // axis_discrete: axis, steps (before version 8)
    case 9: { // axis_value120: axis, 120ths of a step
        const int amount = opcode == 8 ? args[1].i * 120 : args[1].i;
        if (opcode == 8 && m_pointer->version() >= 8)
            break;
        if (args[0].u == 0)
            m_axis120.ry() += amount;
        else
            m_axis120.rx() += amount;
        m_axisPending = true;
        break;
    }
    default:
        break;
    }
}

void Integration::flushWheel() {
    if (!m_axisPending)
        return;
    // Wayland counts down and right as positive, Qt up and left; a wheel step is 120 in Qt and about 10 surface
    // units in Wayland.
    const QPoint angle = !m_axis120.isNull() ? -m_axis120
                                             : QPoint(static_cast<int>(std::lround(-m_axisValue.x() * 12.0)),
                                                      static_cast<int>(std::lround(-m_axisValue.y() * 12.0)));
    const QPoint pixels = m_axisFinger ? QPoint(static_cast<int>(std::lround(-m_axisValue.x())),
                                                static_cast<int>(std::lround(-m_axisValue.y())))
                                       : QPoint();
    if (m_pointerWindow && (!angle.isNull() || !pixels.isNull()))
        QWindowSystemInterface::handleWheelEvent(m_pointerWindow->window(), m_pointerPosition, m_globalPointer, pixels,
                                                 angle, m_keys.modifiers());
    m_axisValue = QPointF();
    m_axis120 = QPoint();
    m_axisFinger = false;
    m_axisPending = false;
}

void Integration::cursorChanged(const Window *window) {
    if (window == m_pointerWindow)
        applyCursor(window->cursorShape());
}

void Integration::applyCursor(Qt::CursorShape shape) {
    if (!m_pointer || !m_pointerWindow)
        return;
    if (m_cursorShown && shape == m_shownCursor)
        return;
    m_cursorShown = true;
    m_shownCursor = shape;
    if (shape == Qt::BlankCursor) {
        m_pointer->send(0, {Arg::Uint(m_enterSerial), Arg::Object(0u), Arg::Int(0), Arg::Int(0)});
        return;
    }
    if (m_cursorShapeDevice) {
        m_cursorShapeDevice->send(1, {Arg::Uint(m_enterSerial), Arg::Uint(cursorShapeValue(shape))});
        return;
    }
    // Without the cursor-shape protocol, every shape shows as the arrow.
    if (!m_cursorSurface) {
        m_cursorBuffer = std::make_unique<ShmBuffer>(this, QSize(kArrowWidth, kArrowHeight));
        if (!m_cursorBuffer->isValid())
            return;
        QImage image = m_cursorBuffer->image();
        image.fill(Qt::transparent);
        for (int y = 0; y < kArrowHeight; ++y)
            for (int x = 0; x < kArrowWidth; ++x) {
                const char c = kArrow[y][x];
                if (c == '#')
                    image.setPixel(x, y, 0xff000000u);
                else if (c == '.')
                    image.setPixel(x, y, 0xffffffffu);
            }
        m_cursorSurface = std::make_unique<Proxy>(m_connection.get(), &kSurfaceInterface, m_compositor->version());
        m_cursorSurface->setDestructor(surface::kDestroy);
        m_compositor->send(0, {Arg::Object(m_cursorSurface->id())});
        m_cursorSurface->send(surface::kAttach,
                              {Arg::Object(m_cursorBuffer->buffer()->id()), Arg::Int(0), Arg::Int(0)});
        m_cursorSurface->send(surface::kDamage,
                              {Arg::Int(0), Arg::Int(0), Arg::Int(kArrowWidth), Arg::Int(kArrowHeight)});
        m_cursorSurface->send(surface::kCommit);
    }
    m_pointer->send(0, {Arg::Uint(m_enterSerial), Arg::Object(m_cursorSurface->id()), Arg::Int(0), Arg::Int(0)});
}

void Integration::keyboardEvent(std::uint32_t opcode, const Args &args) {
    switch (opcode) {
    case 0: // keymap: format, fd, size. Nt reads the codes in the US layout and does not need it.
        if (args[1].fd >= 0)
            ::close(args[1].fd);
        break;
    case 1: // enter: serial, surface, keys
        m_keyboardWindow = windowForSurface(args[1].u);
        if (m_keyboardWindow)
            QWindowSystemInterface::handleWindowActivated(m_keyboardWindow->window());
        break;
    case 2: // leave
        m_repeatTimer->stop();
        if (m_keyboardWindow) {
            m_keyboardWindow = nullptr;
            QWindowSystemInterface::handleWindowActivated(nullptr);
        }
        break;
    case 3: { // key: serial, time, key, state (0 released, 1 pressed, 2 repeated)
        const std::uint32_t code = args[2].u;
        const bool pressed = args[3].u != 0;
        if (pressed)
            m_inputSerial = args[0].u;
        m_lastInputWindow = m_keyboardWindow;
        sendKey(code, pressed, args[3].u == 2);
        if (pressed && args[3].u == 1 && m_repeatRate > 0 &&
            !isModifierKey(QtEvdevPrivate::keyInfo(static_cast<std::uint16_t>(code)).key)) {
            m_repeatCode = code;
            m_repeatTimer->start(m_repeatDelay);
        } else if (!pressed && code == m_repeatCode) {
            m_repeatTimer->stop();
        }
        break;
    }
    case 4: // modifiers: serial, depressed, latched, locked, group
        m_keys.setWaylandModifiers(args[1].u, args[2].u, args[3].u);
        break;
    case 5: // repeat_info: rate (keys a second), delay
        m_repeatRate = std::max(0, args[0].i);
        m_repeatDelay = std::max(0, args[1].i);
        if (m_repeatRate == 0)
            m_repeatTimer->stop();
        break;
    default:
        break;
    }
}

void Integration::sendKey(std::uint32_t code, bool pressed, bool repeat) {
    if (code > 0xffffu)
        return;
    const QtEvdevPrivate::KeyboardState::Result result = m_keys.key(static_cast<std::uint16_t>(code), pressed, repeat);
    if (!m_keyboardWindow || (result.key == 0 && result.text.isEmpty()))
        return;
    // The native scan code is the X11 key code (the Linux code and 8), as in Qt's wayland platform.
    QWindowSystemInterface::handleExtendedKeyEvent(
        m_keyboardWindow->window(), pressed ? QEvent::KeyPress : QEvent::KeyRelease, result.key, result.modifiers,
        code + 8, 0, static_cast<quint32>(result.modifiers.toInt()), result.text, repeat);
}

void Integration::touchEvent(std::uint32_t opcode, const Args &args) {
    switch (opcode) {
    case 0: { // down: serial, time, surface, id, x, y
        m_inputSerial = args[0].u;
        TouchPoint &point = m_touchPoints[args[3].i];
        point.window = windowForSurface(args[2].u);
        point.position = QPointF(args[4].f, args[5].f);
        point.state = QEventPoint::Pressed;
        m_lastInputWindow = point.window;
        break;
    }
    case 1: { // up: serial, time, id
        const auto it = m_touchPoints.find(args[2].i);
        if (it != m_touchPoints.end())
            it->second.state = QEventPoint::Released;
        break;
    }
    case 2: { // motion: time, id, x, y
        const auto it = m_touchPoints.find(args[1].i);
        if (it != m_touchPoints.end()) {
            it->second.position = QPointF(args[2].f, args[3].f);
            if (it->second.state != QEventPoint::Pressed)
                it->second.state = QEventPoint::Updated;
        }
        break;
    }
    case 3: { // frame: one event for each window with fingers on it
        std::vector<Window *> windows;
        for (const auto &point : m_touchPoints)
            if (point.second.window && std::find(windows.begin(), windows.end(), point.second.window) == windows.end())
                windows.push_back(point.second.window);
        for (Window *window : windows) {
            QList<QEventPoint> points;
            const QPointF origin(window->window()->mapToGlobal(QPoint(0, 0)));
            for (const auto &point : m_touchPoints)
                if (point.second.window == window)
                    points.append(QEventPoint(point.first, point.second.state, point.second.position,
                                              point.second.position + origin));
            QWindowSystemInterface::handleTouchEvent(window->window(), points, m_keys.modifiers());
        }
        for (auto it = m_touchPoints.begin(); it != m_touchPoints.end();) {
            if (it->second.state == QEventPoint::Released || !it->second.window) {
                it = m_touchPoints.erase(it);
            } else {
                it->second.state = QEventPoint::Stationary;
                ++it;
            }
        }
        break;
    }
    case 4: { // cancel
        std::vector<Window *> windows;
        for (const auto &point : m_touchPoints)
            if (point.second.window && std::find(windows.begin(), windows.end(), point.second.window) == windows.end())
                windows.push_back(point.second.window);
        m_touchPoints.clear();
        for (Window *window : windows)
            QWindowSystemInterface::handleTouchCancel(window->window());
        break;
    }
    default:
        break;
    }
}

} // namespace QtWaylandClientPrivate
