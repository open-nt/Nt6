// MIT License - see LICENSE
#pragma once

// What the event loop of Nt Core waits on under Windows, instead of poll(): an event that any thread signals to wake
// the loop, and the message queue of the thread, which the windows of Nt GUI receive their input through. Kept apart
// from the dispatcher so that <windows.h> and its macros stay out of it.

namespace QtPrivate {

void *createWakeEvent();
void closeWakeEvent(void *event);
void signalWakeEvent(void *event);

// Waits up to `timeoutMs` (forever if negative) for the event or for a message, then dispatches the messages of the
// thread to their window procedures. Returns whether it dispatched any. WM_QUIT calls `quit`.
bool waitAndDispatchMessages(void *event, int timeoutMs, void (*quit)());

// While Windows moves or resizes a window, it takes the messages in a loop of its own, inside DispatchMessage(). The
// window platform then runs the timers and posted events of Nt from a timer of the window, and must not let that take
// messages away from the loop of Windows: while `on` is false, a call of waitAndDispatchMessages() that would not wait
// leaves the queue of this thread alone. A call that waits is that of an event loop started from one of those events,
// such as the exec() of a dialog; it dispatches as usual, as the dialog would get no input otherwise.
void setMessageDispatchEnabled(bool on);

} // namespace QtPrivate
