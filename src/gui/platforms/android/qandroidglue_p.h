// MIT License - see LICENSE
#pragma once

#include <android/configuration.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/rect.h>
#include <jni.h>

#include "qandroidmotion_p.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace QtAndroid {

// What the UI thread of the activity tells the thread that runs main().
struct Event {
    enum Kind {
        Touch,         // action is an AMOTION_EVENT_ACTION_* value; points are in pixels
        Key,           // action is AKEY_EVENT_ACTION_*; keyCode and meta as Android has them
        WindowCreated, // the native window is available (Glue::window())
        WindowDestroyed,
        WindowResized,
        ConfigChanged,
        Text, // text typed on the on-screen keyboard (text)
        Pause,
        Resume,
        Close // the activity is being destroyed
    };
    // The fingers of a touch event: every finger that is down, with what it did.
    using TouchPoint = QtAndroidPrivate::TouchSample;
    Kind kind = Touch;
    int action = 0;
    int keyCode = 0;
    int meta = 0;
    float x = 0;
    float y = 0;
    std::uint64_t timeMs = 0; // when a touch event happened, in milliseconds of the monotonic clock
    std::vector<TouchPoint> points;
    std::string text;
};

// The bridge between android.app.NativeActivity, whose callbacks run on the UI thread, and the thread that runs
// the application's main(). The events cross in a queue, and a pipe that the event loop of Nt watches tells the
// application thread that the queue has something in it.
class Glue {
public:
    static Glue &instance();

    // Called by the integration on the application thread.
    int eventDescriptor() const { return m_pipe[0]; }
    void drainDescriptor();
    bool next(Event *event);
    // Waits until a native window exists, for at most timeoutMs; returns null if none appeared.
    ANativeWindow *waitForWindow(int timeoutMs);
    ANativeWindow *window();
    // Tells the UI thread that the application has stopped using the window it was told is going away.
    void windowReleased();
    int density() const; // dots per inch of the screen, or 160
    bool nightMode() const; // whether the system uses its dark theme
    // The part of the window that is not under the system bars, in pixels; empty until the activity says.
    ARect contentRect();
    // The space that the system bars and cut-outs take at each edge, in pixels.
    // If `bottomWithoutKeyboard` is given, it gets what the bottom inset would be with no keyboard (Android 11 and
    // later; before that it is the inset as it is).
    ARect systemInsets(int *bottomWithoutKeyboard = nullptr);
    // The text on the clipboard of the system (empty if there is none, or the application may not read it), and
    // replacing it. Through JNI, on any thread.
    std::string clipboardText();
    void setClipboardText(const std::string &text);
    // What the keyboard is to type, as Qt::InputMethodHints; NtActivity picks the kind of keyboard for it.
    void setSoftInputHints(int hints);
    // Shows or hides the soft keyboard.
    void setSoftInputVisible(bool visible);
    // Whether the activity is the NtActivity of Nt, whose keyboard view delivers text and keys.
    bool hasNtActivity() const { return m_ntActivity; }
    void registerNtActivity();
    void setContentRect(const ARect &rect);
    // The activity, or null while the application runs without one (see detach()).
    ANativeActivity *activity();
    void finish();

    // Called by the callbacks of the activity, on the UI thread. attach() takes an activity: the first, or a new one
    // that takes over the running application; detach() lets the activity go while the application goes on.
    void attach(ANativeActivity *activity);
    void detach(JNIEnv *env);
    void post(const Event &event);
    void setWindow(ANativeWindow *window);
    void windowGoingAway(ANativeWindow *window);
    void setInputQueue(AInputQueue *queue);
    void configurationChanged();
    bool applicationRunning() const { return m_running; }
    void setApplicationRunning(bool running) { m_running = running; }

private:
    Glue() = default;
    // A local reference to the activity's Java object for the calling thread, or null if there is no activity.
    jobject activityObject(JNIEnv *env);

    // The application thread reads the activity while the UI thread may let it go: m_activityMutex guards it.
    std::mutex m_activityMutex;
    ANativeActivity *m_activity = nullptr;
    jobject m_object = nullptr; // global reference to the activity's Java object
    JavaVM *m_vm = nullptr;
    AConfiguration *m_config = nullptr;
    // Night mode (1 dark, 0 light) and density (dots per inch) as the activity's resources said at the last
    // configuration change; -1 before one (then m_config says). The configuration read from the activity's first
    // AssetManager does not follow changes.
    std::atomic<int> m_night{-1};
    std::atomic<int> m_density{-1};
    int m_pipe[2] = {-1, -1};
    std::mutex m_mutex;
    std::condition_variable m_changed;
    std::deque<Event> m_events;
    ANativeWindow *m_window = nullptr;
    bool m_windowGone = true; // the application has let go of the previous window
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_ntActivity{false};
    ARect m_content = {0, 0, 0, 0};
    AInputQueue *m_queue = nullptr;
};

} // namespace QtAndroid
