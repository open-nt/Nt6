// MIT License - see LICENSE
#include "qwaylandclientwire_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qsocketnotifier.h>
#include <QtCore/qtenvironmentvariables.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace QtWaylandClientPrivate {

namespace {

constexpr std::uint32_t kDisplayId = 1;
constexpr std::uint32_t kServerIdBase = 0xff000000u;
constexpr std::size_t kReadChunk = 4096;
constexpr std::size_t kMaxFdsPerMessage = 28;

std::uint32_t readU32(const char *p) {
    std::uint32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

void putU32(std::vector<char> &out, std::uint32_t v) {
    const std::size_t n = out.size();
    out.resize(n + 4);
    std::memcpy(out.data() + n, &v, 4);
}

std::size_t padded(std::size_t n) { return (n + 3) & ~std::size_t(3); }

bool isTypeChar(char c) { return c != '?' && (c < '0' || c > '9'); }

} // namespace

// ------------------------------------------------------------------------------------------------------- interfaces

const Interface kDisplayInterface = {
    "wl_display", {{"sync", "n"}, {"get_registry", "n"}}, {{"error", "ous"}, {"delete_id", "u"}}};

const Interface kRegistryInterface = {"wl_registry", {{"bind", "usun"}}, {{"global", "usu"}, {"global_remove", "u"}}};

const Interface kCallbackInterface = {"wl_callback", {}, {{"done", "u"}}};

const Interface kCompositorInterface = {"wl_compositor", {{"create_surface", "n"}, {"create_region", "n"}}, {}};

const Interface kSurfaceInterface = {
    "wl_surface",
    {{"destroy", ""},
     {"attach", "?oii"},
     {"damage", "iiii"},
     {"frame", "n"},
     {"set_opaque_region", "?o"},
     {"set_input_region", "?o"},
     {"commit", ""},
     {"set_buffer_transform", "i"},
     {"set_buffer_scale", "i"},
     {"damage_buffer", "iiii"},
     {"offset", "ii"}},
    {{"enter", "o"}, {"leave", "o"}, {"preferred_buffer_scale", "i"}, {"preferred_buffer_transform", "u"}}};

const Interface kRegionInterface = {"wl_region", {{"destroy", ""}, {"add", "iiii"}, {"subtract", "iiii"}}, {}};

const Interface kShmInterface = {"wl_shm", {{"create_pool", "nhi"}, {"release", ""}}, {{"format", "u"}}};

const Interface kShmPoolInterface = {
    "wl_shm_pool", {{"create_buffer", "niiiiu"}, {"destroy", ""}, {"resize", "i"}}, {}};

const Interface kBufferInterface = {"wl_buffer", {{"destroy", ""}}, {{"release", ""}}};

const Interface kOutputInterface = {
    "wl_output",
    {{"release", ""}},
    {{"geometry", "iiiiissi"}, {"mode", "uiii"}, {"done", ""}, {"scale", "i"}, {"name", "s"}, {"description", "s"}}};

const Interface kSeatInterface = {"wl_seat",
                                  {{"get_pointer", "n"}, {"get_keyboard", "n"}, {"get_touch", "n"}, {"release", ""}},
                                  {{"capabilities", "u"}, {"name", "s"}}};

const Interface kPointerInterface = {"wl_pointer",
                                     {{"set_cursor", "u?oii"}, {"release", ""}},
                                     {{"enter", "uoff"},
                                      {"leave", "uo"},
                                      {"motion", "uff"},
                                      {"button", "uuuu"},
                                      {"axis", "uuf"},
                                      {"frame", ""},
                                      {"axis_source", "u"},
                                      {"axis_stop", "uu"},
                                      {"axis_discrete", "ui"},
                                      {"axis_value120", "ui"},
                                      {"axis_relative_direction", "uu"}}};

const Interface kKeyboardInterface = {"wl_keyboard",
                                      {{"release", ""}},
                                      {{"keymap", "uhu"},
                                       {"enter", "uoa"},
                                       {"leave", "uo"},
                                       {"key", "uuuu"},
                                       {"modifiers", "uuuuu"},
                                       {"repeat_info", "ii"}}};

const Interface kTouchInterface = {"wl_touch",
                                   {{"release", ""}},
                                   {{"down", "uuoiff"},
                                    {"up", "uui"},
                                    {"motion", "uiff"},
                                    {"frame", ""},
                                    {"cancel", ""},
                                    {"shape", "iff"},
                                    {"orientation", "if"}}};

const Interface kSubcompositorInterface = {"wl_subcompositor", {{"destroy", ""}, {"get_subsurface", "noo"}}, {}};

const Interface kSubsurfaceInterface = {"wl_subsurface",
                                        {{"destroy", ""},
                                         {"set_position", "ii"},
                                         {"place_above", "o"},
                                         {"place_below", "o"},
                                         {"set_sync", ""},
                                         {"set_desync", ""}},
                                        {}};

const Interface kWmBaseInterface = {
    "xdg_wm_base",
    {{"destroy", ""}, {"create_positioner", "n"}, {"get_xdg_surface", "no"}, {"pong", "u"}},
    {{"ping", "u"}}};

const Interface kPositionerInterface = {"xdg_positioner",
                                        {{"destroy", ""},
                                         {"set_size", "ii"},
                                         {"set_anchor_rect", "iiii"},
                                         {"set_anchor", "u"},
                                         {"set_gravity", "u"},
                                         {"set_constraint_adjustment", "u"},
                                         {"set_offset", "ii"},
                                         {"set_reactive", ""},
                                         {"set_parent_size", "ii"},
                                         {"set_parent_configure", "u"}},
                                        {}};

const Interface kXdgSurfaceInterface = {"xdg_surface",
                                        {{"destroy", ""},
                                         {"get_toplevel", "n"},
                                         {"get_popup", "n?oo"},
                                         {"set_window_geometry", "iiii"},
                                         {"ack_configure", "u"}},
                                        {{"configure", "u"}}};

const Interface kToplevelInterface = {
    "xdg_toplevel",
    {{"destroy", ""},
     {"set_parent", "?o"},
     {"set_title", "s"},
     {"set_app_id", "s"},
     {"show_window_menu", "ouii"},
     {"move", "ou"},
     {"resize", "ouu"},
     {"set_max_size", "ii"},
     {"set_min_size", "ii"},
     {"set_maximized", ""},
     {"unset_maximized", ""},
     {"set_fullscreen", "?o"},
     {"unset_fullscreen", ""},
     {"set_minimized", ""}},
    {{"configure", "iia"}, {"close", ""}, {"configure_bounds", "ii"}, {"wm_capabilities", "a"}}};

const Interface kPopupInterface = {"xdg_popup",
                                   {{"destroy", ""}, {"grab", "ou"}, {"reposition", "ou"}},
                                   {{"configure", "iiii"}, {"popup_done", ""}, {"repositioned", "u"}}};

const Interface kDecorationManagerInterface = {
    "zxdg_decoration_manager_v1", {{"destroy", ""}, {"get_toplevel_decoration", "no"}}, {}};

const Interface kToplevelDecorationInterface = {
    "zxdg_toplevel_decoration_v1", {{"destroy", ""}, {"set_mode", "u"}, {"unset_mode", ""}}, {{"configure", "u"}}};

const Interface kCursorShapeManagerInterface = {
    "wp_cursor_shape_manager_v1", {{"destroy", ""}, {"get_pointer", "no"}, {"get_tablet_tool_v2", "no"}}, {}};

const Interface kCursorShapeDeviceInterface = {"wp_cursor_shape_device_v1", {{"destroy", ""}, {"set_shape", "uu"}}, {}};

std::int32_t toFixed(double v) { return static_cast<std::int32_t>(std::lround(v * 256.0)); }

double fromFixed(std::int32_t v) { return static_cast<double>(v) / 256.0; }

// ------------------------------------------------------------------------------------------------------------ proxy

Proxy::Proxy(Connection *connection, const Interface *interface, std::uint32_t version)
    : m_connection(connection), m_interface(interface), m_id(0), m_version(version) {
    m_id = connection->addProxy(this);
}

Proxy::~Proxy() {
    if (m_destructor >= 0 && !m_connection->isBroken())
        m_connection->queueRequest(this, static_cast<std::uint32_t>(m_destructor), {});
    m_connection->removeProxy(this);
}

void Proxy::send(std::uint32_t opcode, const Args &args) const { m_connection->queueRequest(this, opcode, args); }

// ------------------------------------------------------------------------------------------------------- connection

Connection *Connection::connectToCompositor() {
    int fd = -1;
    const QByteArray socketFd = qgetenv("WAYLAND_SOCKET");
    if (!socketFd.isEmpty()) {
        bool ok = false;
        fd = socketFd.toInt(&ok);
        // The descriptor is the program's alone: its children must not take it as theirs.
        qunsetenv("WAYLAND_SOCKET");
        if (!ok || fd < 0)
            return nullptr;
        ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    } else {
        QByteArray name = qgetenv("WAYLAND_DISPLAY");
        if (name.isEmpty())
            name = "wayland-0";
        QByteArray path = name;
        if (!name.startsWith('/')) {
            const QByteArray runtime = qgetenv("XDG_RUNTIME_DIR");
            if (runtime.isEmpty())
                return nullptr;
            path = runtime + '/' + name;
        }
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        if (static_cast<std::size_t>(path.size()) >= sizeof(address.sun_path))
            return nullptr;
        std::memcpy(address.sun_path, path.constData(), static_cast<std::size_t>(path.size()));
        fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0)
            return nullptr;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
        if (::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0) {
            ::close(fd);
            return nullptr;
        }
    }
    const int flags = ::fcntl(fd, F_GETFL);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    return new Connection(fd);
}

Connection::Connection(int fd) : m_fd(fd) {
    m_readNotifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    QObject::connect(m_readNotifier, &QSocketNotifier::activated, this, [this] { readable(); });
    m_writeNotifier = new QSocketNotifier(fd, QSocketNotifier::Write, this);
    m_writeNotifier->setEnabled(false);
    QObject::connect(m_writeNotifier, &QSocketNotifier::activated, this, [this] { flush(); });
    m_proxies[kDisplayId] = nullptr; // wl_display: its events are handled here
}

Connection::~Connection() {
    if (m_fd >= 0) {
        flush();
        ::close(m_fd);
    }
    for (const int fd : m_outFds)
        ::close(fd);
    for (const int fd : m_inFds)
        ::close(fd);
}

std::uint32_t Connection::addProxy(Proxy *proxy) {
    std::uint32_t id = 0;
    if (!m_freeIds.empty()) {
        id = m_freeIds.back();
        m_freeIds.pop_back();
    } else {
        id = m_nextId++;
    }
    m_proxies[id] = proxy;
    return id;
}

void Connection::removeProxy(Proxy *proxy) {
    const std::uint32_t id = proxy->id();
    m_proxies.erase(id);
    const auto deleted = std::find(m_deletedByCompositor.begin(), m_deletedByCompositor.end(), id);
    if (deleted != m_deletedByCompositor.end()) {
        m_deletedByCompositor.erase(deleted);
        m_freeIds.push_back(id);
    } else {
        m_zombies[id] = proxy->interface();
    }
}

Proxy *Connection::proxy(std::uint32_t id) const {
    const auto it = m_proxies.find(id);
    return it == m_proxies.end() ? nullptr : it->second;
}

void Connection::queueRequest(const Proxy *proxy, std::uint32_t opcode, const Args &args) {
    if (m_fd < 0)
        return;
    const Interface *interface = proxy ? proxy->interface() : &kDisplayInterface;
    if (opcode >= interface->requests.size())
        return;
    const Message &message = interface->requests[opcode];
    const std::size_t start = m_out.size();
    putU32(m_out, proxy ? proxy->id() : kDisplayId);
    putU32(m_out, 0); // size and opcode, filled in below
    std::size_t argIndex = 0;
    for (const char *s = message.signature; *s != '\0'; ++s) {
        if (!isTypeChar(*s))
            continue;
        if (argIndex >= args.size()) {
            qWarning("wayland: too few arguments for %s.%s", interface->name, message.name);
            m_out.resize(start);
            return;
        }
        const Arg &a = args[argIndex++];
        switch (*s) {
        case 'i':
            putU32(m_out, static_cast<std::uint32_t>(a.i));
            break;
        case 'u':
        case 'o':
        case 'n':
            putU32(m_out, a.null ? 0u : a.u);
            break;
        case 'f':
            putU32(m_out, static_cast<std::uint32_t>(toFixed(a.f)));
            break;
        case 's':
        case 'a': {
            if (*s == 's' && a.null) {
                putU32(m_out, 0);
                break;
            }
            const std::size_t len = static_cast<std::size_t>(a.bytes.size()) + (*s == 's' ? 1 : 0);
            putU32(m_out, static_cast<std::uint32_t>(len));
            const std::size_t n = m_out.size();
            m_out.resize(n + padded(len), '\0');
            std::memcpy(m_out.data() + n, a.bytes.constData(), static_cast<std::size_t>(a.bytes.size()));
            break;
        }
        case 'h':
            m_outFds.push_back(::fcntl(a.fd, F_DUPFD_CLOEXEC, 0));
            break;
        default:
            break;
        }
    }
    const auto size = static_cast<std::uint32_t>(m_out.size() - start);
    const std::uint32_t header = (size << 16) | (opcode & 0xffffu);
    std::memcpy(m_out.data() + start + 4, &header, 4);
    if (!m_dispatching)
        flush();
}

bool Connection::flush() {
    if (m_fd < 0)
        return false;
    while (!m_out.empty()) {
        msghdr msg{};
        iovec iov{m_out.data(), m_out.size()};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        std::vector<char> control;
        const std::size_t fdCount = std::min(m_outFds.size(), kMaxFdsPerMessage);
        if (fdCount > 0) {
            control.resize(CMSG_SPACE(sizeof(int) * fdCount));
            msg.msg_control = control.data();
            msg.msg_controllen = control.size();
            cmsghdr *cm = CMSG_FIRSTHDR(&msg);
            cm->cmsg_level = SOL_SOCKET;
            cm->cmsg_type = SCM_RIGHTS;
            cm->cmsg_len = CMSG_LEN(sizeof(int) * fdCount);
            std::memcpy(CMSG_DATA(cm), m_outFds.data(), sizeof(int) * fdCount);
        }
        const ssize_t n = ::sendmsg(m_fd, &msg, MSG_NOSIGNAL | MSG_DONTWAIT);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                m_writeNotifier->setEnabled(true);
                return true;
            }
            breakConnection("the connection to the compositor broke");
            return false;
        }
        for (std::size_t i = 0; i < fdCount; ++i)
            ::close(m_outFds[i]);
        m_outFds.erase(m_outFds.begin(), m_outFds.begin() + static_cast<std::ptrdiff_t>(fdCount));
        m_out.erase(m_out.begin(), m_out.begin() + n);
    }
    m_writeNotifier->setEnabled(false);
    return true;
}

bool Connection::roundtrip() {
    bool done = false;
    {
        Proxy callback(this, &kCallbackInterface, 1);
        callback.onEvent = [&done](std::uint32_t, const Args &) { done = true; };
        queueRequest(nullptr, 0, {Arg::Object(callback.id())}); // wl_display.sync
        flush();
        while (!done && m_fd >= 0) {
            if (!m_out.empty()) {
                pollfd p{m_fd, POLLOUT, 0};
                ::poll(&p, 1, -1);
                flush();
                continue;
            }
            if (!readSocket(true))
                break;
            dispatch();
        }
    }
    return done && m_fd >= 0;
}

void Connection::readable() {
    if (readSocket(false))
        dispatch();
}

bool Connection::readSocket(bool wait) {
    if (m_fd < 0)
        return false;
    for (;;) {
        char buffer[kReadChunk];
        alignas(cmsghdr) char control[CMSG_SPACE(sizeof(int) * kMaxFdsPerMessage)];
        msghdr msg{};
        iovec iov{buffer, sizeof(buffer)};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof(control);
        const ssize_t n = ::recvmsg(m_fd, &msg, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (wait) {
                    pollfd p{m_fd, POLLIN, 0};
                    if (::poll(&p, 1, -1) < 0 && errno != EINTR) {
                        breakConnection("the connection to the compositor broke");
                        return false;
                    }
                    wait = false; // whatever comes next is enough
                    continue;
                }
                return true;
            }
            breakConnection("the connection to the compositor broke");
            return false;
        }
        if (n == 0) {
            breakConnection("the compositor closed the connection");
            return false;
        }
        for (cmsghdr *cm = CMSG_FIRSTHDR(&msg); cm; cm = CMSG_NXTHDR(&msg, cm)) {
            if (cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS)
                continue;
            const std::size_t count = (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            for (std::size_t i = 0; i < count; ++i) {
                int fd = -1;
                std::memcpy(&fd, CMSG_DATA(cm) + i * sizeof(int), sizeof(int));
                m_inFds.push_back(fd);
            }
        }
        m_in.insert(m_in.end(), buffer, buffer + n);
        wait = false;
        if (static_cast<std::size_t>(n) < sizeof(buffer))
            return true;
    }
}

void Connection::dispatch() {
    const bool outer = !m_dispatching;
    m_dispatching = true;
    std::size_t offset = 0;
    while (m_fd >= 0 && m_in.size() - offset >= 8) {
        const std::uint32_t objectId = readU32(m_in.data() + offset);
        const std::uint32_t header = readU32(m_in.data() + offset + 4);
        const std::size_t size = header >> 16;
        const std::uint32_t opcode = header & 0xffffu;
        if (size < 8) {
            breakConnection("the compositor sent a malformed message");
            break;
        }
        if (m_in.size() - offset < size)
            break;
        // Take the message out of the buffer first: a handler may run a round trip, which reads more.
        const std::vector<char> message(m_in.begin() + static_cast<std::ptrdiff_t>(offset),
                                        m_in.begin() + static_cast<std::ptrdiff_t>(offset + size));
        m_in.erase(m_in.begin(), m_in.begin() + static_cast<std::ptrdiff_t>(offset + size));
        offset = 0;
        const Interface *interface = nullptr;
        Proxy *target = nullptr;
        if (objectId == kDisplayId) {
            interface = &kDisplayInterface;
        } else if (const auto it = m_proxies.find(objectId); it != m_proxies.end()) {
            target = it->second;
            interface = target->interface();
        } else if (const auto zombie = m_zombies.find(objectId); zombie != m_zombies.end()) {
            interface = zombie->second;
        } else if (objectId >= kServerIdBase) {
            // An object the compositor made (a data offer) that this client does not take: nothing to read.
            continue;
        } else {
            breakConnection("the compositor sent an event for an unknown object");
            break;
        }
        Args args;
        if (!parseEvent(message.data(), size, interface, opcode, &args)) {
            breakConnection("the compositor sent a malformed event");
            break;
        }
        if (objectId == kDisplayId) {
            handleDisplayEvent(opcode, args);
        } else if (target && target->onEvent) {
            const auto handler = target->onEvent; // the handler may delete the proxy
            handler(opcode, args);
        } else {
            for (const Arg &a : args)
                if (a.fd >= 0)
                    ::close(a.fd);
        }
    }
    if (outer) {
        m_dispatching = false;
        flush();
    }
}

bool Connection::parseEvent(const char *data, std::size_t size, const Interface *interface, std::uint32_t opcode,
                            Args *args) {
    if (opcode >= interface->events.size())
        return false;
    std::size_t p = 8;
    for (const char *s = interface->events[opcode].signature; *s != '\0'; ++s) {
        if (!isTypeChar(*s))
            continue;
        Arg a;
        switch (*s) {
        case 'i':
        case 'u':
        case 'o':
        case 'n':
        case 'f':
            if (size - p < 4)
                return false;
            a.u = readU32(data + p);
            a.i = static_cast<std::int32_t>(a.u);
            a.f = fromFixed(a.i);
            a.null = a.u == 0;
            p += 4;
            break;
        case 's':
        case 'a': {
            if (size - p < 4)
                return false;
            const std::size_t len = readU32(data + p);
            p += 4;
            if (padded(len) > size - p)
                return false;
            if (*s == 's') {
                a.null = len == 0;
                if (len > 0)
                    a.bytes = QByteArray(data + p, static_cast<qsizetype>(len - 1));
            } else {
                a.bytes = QByteArray(data + p, static_cast<qsizetype>(len));
            }
            p += padded(len);
            break;
        }
        case 'h':
            if (m_inFds.empty())
                return false;
            a.fd = m_inFds.front();
            m_inFds.erase(m_inFds.begin());
            break;
        default:
            return false;
        }
        args->push_back(a);
    }
    return true;
}

void Connection::handleDisplayEvent(std::uint32_t opcode, const Args &args) {
    if (opcode == 0) { // error
        const Proxy *object = proxy(args[0].u);
        qWarning("wayland: protocol error on %s@%u, code %u: %s", object ? object->interface()->name : "object",
                 args[0].u, args[1].u, args[2].bytes.constData());
        breakConnection("the compositor reported a protocol error");
        return;
    }
    // delete_id: the compositor has destroyed the object, and its id may be used again.
    const std::uint32_t id = args[0].u;
    if (m_zombies.erase(id) > 0) {
        m_freeIds.push_back(id);
    } else if (proxy(id)) {
        m_deletedByCompositor.push_back(id);
    }
}

void Connection::breakConnection(const char *why) {
    if (m_fd >= 0) {
        m_readNotifier->setEnabled(false);
        m_writeNotifier->setEnabled(false);
        ::close(m_fd);
        m_fd = -1;
    }
    if (m_brokenReported)
        return;
    m_brokenReported = true;
    qWarning("wayland: %s", why);
    if (onBroken)
        onBroken();
}

} // namespace QtWaylandClientPrivate
