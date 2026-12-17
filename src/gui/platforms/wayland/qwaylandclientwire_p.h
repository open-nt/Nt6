// MIT License - see LICENSE
#pragma once

// The Wayland wire protocol, client side, without libwayland: the connection to the compositor's Unix socket, the
// objects of the client (proxies) with their ids, requests written from the signature of each message and events
// read back the same way, file descriptors in ancillary data, and the blocking round trip that start-up needs. The
// interfaces the wayland platform uses are described below as signature strings, as wayland-scanner would read
// them from the protocol XML: i (int), u (uint), f (fixed), s (string), o (object), n (new id), a (array) and
// h (file descriptor), with '?' before an object or string that may be null.

#include <QtCore/qbytearray.h>
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

class QSocketNotifier;

namespace QtWaylandClientPrivate {

class Connection;

struct Message {
    const char *name;
    const char *signature;
};

struct Interface {
    const char *name;
    std::vector<Message> requests;
    std::vector<Message> events;
};

extern const Interface kDisplayInterface;
extern const Interface kRegistryInterface;
extern const Interface kCallbackInterface;
extern const Interface kCompositorInterface;
extern const Interface kSurfaceInterface;
extern const Interface kRegionInterface;
extern const Interface kShmInterface;
extern const Interface kShmPoolInterface;
extern const Interface kBufferInterface;
extern const Interface kOutputInterface;
extern const Interface kSeatInterface;
extern const Interface kPointerInterface;
extern const Interface kKeyboardInterface;
extern const Interface kTouchInterface;
extern const Interface kSubcompositorInterface;
extern const Interface kSubsurfaceInterface;
extern const Interface kWmBaseInterface;
extern const Interface kPositionerInterface;
extern const Interface kXdgSurfaceInterface;
extern const Interface kToplevelInterface;
extern const Interface kPopupInterface;
extern const Interface kDecorationManagerInterface;
extern const Interface kToplevelDecorationInterface;
extern const Interface kCursorShapeManagerInterface;
extern const Interface kCursorShapeDeviceInterface;

// One argument of a request or an event. Which member is set follows the signature character: i (i), u, o and n
// (u), f (f), s and a (bytes), h (fd). `null` marks a null object or string.
struct Arg {
    std::int32_t i = 0;
    std::uint32_t u = 0;
    double f = 0.0;
    QByteArray bytes; // a string without its terminator, or an array
    int fd = -1;
    bool null = false;

    static Arg Int(std::int32_t v) {
        Arg a;
        a.i = v;
        return a;
    }
    static Arg Uint(std::uint32_t v) {
        Arg a;
        a.u = v;
        return a;
    }
    static Arg Fixed(double v) {
        Arg a;
        a.f = v;
        return a;
    }
    static Arg String(const QByteArray &v) {
        Arg a;
        a.bytes = v;
        return a;
    }
    static Arg Object(std::uint32_t id) {
        Arg a;
        a.u = id;
        a.null = id == 0;
        return a;
    }
    static Arg Fd(int v) {
        Arg a;
        a.fd = v;
        return a;
    }
};

using Args = std::vector<Arg>;

// The fixed-point numbers of the protocol: 24 bits of integer and 8 of fraction.
std::int32_t toFixed(double v);
double fromFixed(std::int32_t v);

// One object of the client. The proxy takes an id when it is made; requests go out with send(), and the events of
// the object reach `onEvent`. Deleting a proxy sends its destructor request, if setDestructor() named one, and drops
// any event that still arrives for it, until the compositor says the id is free again.
class Proxy {
public:
    Proxy(Connection *connection, const Interface *interface, std::uint32_t version);
    Proxy(const Proxy &) = delete;
    Proxy &operator=(const Proxy &) = delete;
    ~Proxy();

    Connection *connection() const { return m_connection; }
    const Interface *interface() const { return m_interface; }
    std::uint32_t id() const { return m_id; }
    std::uint32_t version() const { return m_version; }
    // The request that destroys the object on the compositor's side, sent when the proxy is deleted; none for an
    // object that the compositor destroys itself (wl_callback) or that has no such request.
    void setDestructor(std::uint32_t opcode) { m_destructor = static_cast<std::int32_t>(opcode); }
    // Sends the request `opcode`; `args` follow its signature, with a new id given as Arg::Object of the new proxy.
    void send(std::uint32_t opcode, const Args &args = Args()) const;

    // Called with each event. The handler may delete the proxy.
    std::function<void(std::uint32_t opcode, const Args &args)> onEvent;

private:
    friend class Connection;
    Connection *m_connection;
    const Interface *m_interface;
    std::uint32_t m_id;
    std::uint32_t m_version;
    std::int32_t m_destructor = -1;
};

// The connection to the compositor.
class Connection : public QObject {
public:
    // Connects to the compositor that WAYLAND_SOCKET (an inherited descriptor) or WAYLAND_DISPLAY names, the latter
    // as an absolute path or a name in XDG_RUNTIME_DIR, "wayland-0" when it is not set. Null if it cannot connect.
    static Connection *connectToCompositor();
    ~Connection() override;

    // The wl_display object, whose events Connection handles itself.
    std::uint32_t displayId() const { return 1; }
    // Sends wl_display.sync and reads and dispatches events until the compositor answers it: every request sent
    // before has been handled, and its events have arrived. False if the connection broke.
    bool roundtrip();
    // Sends a request of wl_display: sync (0) or get_registry (1).
    void displayRequest(std::uint32_t opcode, const Args &args) { queueRequest(nullptr, opcode, args); }
    // Writes what is queued; reports whether the connection still works.
    bool flush();
    bool isBroken() const { return m_fd < 0; }
    // The proxy with this id, or null (an id of the compositor's own objects, or one that was deleted).
    Proxy *proxy(std::uint32_t id) const;

    // Called once when the connection breaks: the compositor went away or sent a protocol error.
    std::function<void()> onBroken;

private:
    friend class Proxy;
    explicit Connection(int fd);
    std::uint32_t addProxy(Proxy *proxy);
    void removeProxy(Proxy *proxy);
    void queueRequest(const Proxy *proxy, std::uint32_t opcode, const Args &args);
    void readable();
    // Reads what the socket has; blocks until something arrives when `wait` is set.
    bool readSocket(bool wait);
    void dispatch();
    bool parseEvent(const char *data, std::size_t size, const Interface *interface, std::uint32_t opcode, Args *args);
    void handleDisplayEvent(std::uint32_t opcode, const Args &args);
    void breakConnection(const char *why);

    int m_fd;
    QSocketNotifier *m_readNotifier = nullptr;
    QSocketNotifier *m_writeNotifier = nullptr;
    std::vector<char> m_out;
    std::vector<int> m_outFds;
    std::vector<char> m_in;
    std::vector<int> m_inFds;
    std::map<std::uint32_t, Proxy *> m_proxies;
    // Ids of proxies that were deleted, with their interface, until wl_display.delete_id frees them: their events
    // are read (to take their file descriptors) and dropped.
    std::map<std::uint32_t, const Interface *> m_zombies;
    // Ids that wl_display.delete_id freed while their proxy still existed (a wl_callback that is done): the id is
    // free again once the proxy is deleted.
    std::vector<std::uint32_t> m_deletedByCompositor;
    std::vector<std::uint32_t> m_freeIds;
    std::uint32_t m_nextId = 2;
    bool m_dispatching = false;
    bool m_brokenReported = false;
};

} // namespace QtWaylandClientPrivate
