// MIT License - see LICENSE
#include <windows.h>

#include "qwindowswait_p.h"

namespace QtPrivate {

namespace {

thread_local bool g_dispatch = true;

} // namespace

void setMessageDispatchEnabled(bool on) { g_dispatch = on; }

void *createWakeEvent() { return ::CreateEventW(nullptr, FALSE, FALSE, nullptr); } // resets itself

void closeWakeEvent(void *event) { ::CloseHandle(event); }

void signalWakeEvent(void *event) { ::SetEvent(event); }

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
