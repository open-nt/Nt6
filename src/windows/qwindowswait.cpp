// MIT License - see LICENSE
#include <winsock2.h>

#include <windows.h>

#include "qwindowswait_p.h"

#include <vector>

namespace QtPrivate {

namespace {

thread_local bool g_dispatch = true;

} // namespace

void setMessageDispatchEnabled(bool on) { g_dispatch = on; }

void *createWakeEvent() { return ::CreateEventW(nullptr, FALSE, FALSE, nullptr); } // resets itself

void closeWakeEvent(void *event) { ::CloseHandle(event); }

void signalWakeEvent(void *event) { ::SetEvent(event); }

namespace {

// Which of the sockets are ready now, without waiting. Returns how many.
int pollSockets(SocketWatch *sockets, std::size_t count) {
    std::vector<WSAPOLLFD> fds(count);
    for (std::size_t i = 0; i < count; ++i) {
        fds[i].fd = static_cast<SOCKET>(sockets[i].socket);
        fds[i].events = static_cast<SHORT>((sockets[i].read ? POLLRDNORM : 0) | (sockets[i].write ? POLLWRNORM : 0) |
                                           (sockets[i].exception ? POLLRDBAND : 0));
    }
    int ready = 0;
    if (::WSAPoll(fds.data(), static_cast<ULONG>(count), 0) > 0) {
        for (std::size_t i = 0; i < count; ++i) {
            // An error or a hang-up is told whatever was asked for, as with poll().
            if (fds[i].revents & (fds[i].events | POLLERR | POLLHUP | POLLNVAL)) {
                sockets[i].ready = true;
                ++ready;
            }
        }
    }
    return ready;
}

// The event of this thread that Winsock signals when something happens on a watched socket.
HANDLE socketEvent() {
    thread_local struct Holder {
        HANDLE event = ::WSACreateEvent();
        ~Holder() {
            if (event != WSA_INVALID_EVENT)
                ::WSACloseEvent(event);
        }
    } holder;
    return holder.event;
}

} // namespace

bool waitSocketsAndDispatchMessages(void *event, int timeoutMs, void (*quit)(), SocketWatch *sockets,
                                    std::size_t count) {
    if (count == 0)
        return waitAndDispatchMessages(event, timeoutMs, quit);
    {
        // Winsock has to be started for the calls below; the program may not have used a socket of Nt Network.
        static const bool started = [] {
            WSADATA data;
            return ::WSAStartup(MAKEWORD(2, 2), &data) == 0;
        }();
        (void)started;
    }
    // What is ready already is reported without waiting; the messages still get their turn.
    if (pollSockets(sockets, count) > 0)
        return waitAndDispatchMessages(event, 0, quit);
    if (timeoutMs == 0)
        return waitAndDispatchMessages(event, 0, quit);
    // A loop that waits dispatches, and so does what runs inside it; see waitAndDispatchMessages().
    struct Restore {
        bool previous = g_dispatch;
        ~Restore() { g_dispatch = previous; }
    } restore;
    g_dispatch = true;
    // Winsock signals one event for all the sockets; which of them it was is asked afterwards. A socket has one
    // selection, so the notifiers of a socket are put together.
    const HANDLE sockets_event = socketEvent();
    ::WSAResetEvent(sockets_event);
    for (std::size_t i = 0; i < count; ++i) {
        long mask = 0;
        for (std::size_t j = 0; j < count; ++j) {
            if (sockets[j].socket != sockets[i].socket)
                continue;
            if (sockets[j].read)
                mask |= FD_READ | FD_ACCEPT | FD_CLOSE;
            if (sockets[j].write)
                mask |= FD_WRITE | FD_CONNECT | FD_CLOSE;
            if (sockets[j].exception)
                mask |= FD_OOB;
        }
        ::WSAEventSelect(static_cast<SOCKET>(sockets[i].socket), sockets_event, mask);
    }
    HANDLE handles[2] = {event, sockets_event};
    ::MsgWaitForMultipleObjectsEx(2, handles, timeoutMs < 0 ? INFINITE : static_cast<DWORD>(timeoutMs), QS_ALLINPUT,
                                  MWMO_INPUTAVAILABLE);
    // The selection is taken back, so that a socket that is no longer watched does not wake the next wait.
    for (std::size_t i = 0; i < count; ++i)
        ::WSAEventSelect(static_cast<SOCKET>(sockets[i].socket), nullptr, 0);
    pollSockets(sockets, count);
    return waitAndDispatchMessages(event, 0, quit);
}

bool waitAndDispatchMessages(void *event, int timeoutMs, void (*quit)()) {
    if (!g_dispatch && timeoutMs == 0)
        return false;
    // A loop that waits dispatches, and so does what runs inside it.
    struct Restore {
        bool previous = g_dispatch;
        ~Restore() { g_dispatch = previous; }
    } restore;
    g_dispatch = true;
    HANDLE handle = event;
    // MWMO_INPUTAVAILABLE: return for input that is already in the queue, not only for what arrives from now on.
    ::MsgWaitForMultipleObjectsEx(1, &handle, timeoutMs < 0 ? INFINITE : static_cast<DWORD>(timeoutMs), QS_ALLINPUT,
                                  MWMO_INPUTAVAILABLE);
    // A window procedure can make more messages (a paint, as the usual case), so one pass is limited: timers and
    // posted events get their turn even while messages keep coming.
    constexpr int kMaxPerPass = 256;
    bool dispatched = false;
    MSG message;
    for (int i = 0; i < kMaxPerPass && ::PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE); ++i) {
        dispatched = true;
        if (message.message == WM_QUIT) {
            if (quit)
                quit();
            continue;
        }
        ::TranslateMessage(&message);
        ::DispatchMessageW(&message);
    }
    return dispatched;
}

} // namespace QtPrivate
