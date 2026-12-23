// MIT License - see LICENSE
#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// How the android platform turns one motion event of Android into the touch events of Nt. Kept apart from the
// platform, which needs the NDK, so that the tests can run it on any platform.
namespace QtAndroidPrivate {

// The AMOTION_EVENT_ACTION_* values that matter here (android/input.h).
enum MotionAction : int {
    MotionDown = 0,
    MotionUp = 1,
    MotionMove = 2,
    MotionCancel = 3,
    MotionPointerDown = 5,
    MotionPointerUp = 6,
};

// A finger of a touch frame, in pixels.
struct TouchSample {
    int id = 0;
    float x = 0;
    float y = 0;
    int state = 0; // 0 stationary, 1 pressed, 2 moved, 3 released
};

// What the application sees as one touch event: every finger that is down, with what it did, and when.
struct TouchFrame {
    int action = 0;          // the masked AMOTION_EVENT_ACTION_* value
    std::uint64_t timeMs = 0; // when it happened, in milliseconds of the monotonic clock
    std::vector<TouchSample> points;
};

// Android batches the moves that come between two frames of the display into one event: the newest position is the
// event's own, and the ones before are its history, each with its own time. Every one becomes a frame here, oldest
// first, so that the speed of a drag is measured from when the finger was where, not from when the application got
// round to it; otherwise a busy UI thread bunches the moves and a flick ends with a speed of nothing.
//
// `Motion` reads the event: action() (the raw AMotionEvent_getAction() value, with the pointer index), pointerCount(),
// pointerId(i), historySize(), and x(i, h), y(i, h) and timeNs(h) for history sample h, where h == historySize() is
// the event itself.
template <typename Motion>
std::vector<TouchFrame> touchFrames(const Motion &motion) {
    constexpr int actionMask = 0xff;
    constexpr int pointerIndexMask = 0xff00;
    constexpr int pointerIndexShift = 8;
    const int raw = motion.action();
    const int masked = raw & actionMask;
    const std::size_t changedIndex = static_cast<std::size_t>((raw & pointerIndexMask) >> pointerIndexShift);
    const std::size_t count = motion.pointerCount();
    const std::size_t history = masked == MotionMove ? motion.historySize() : 0;

    std::vector<TouchFrame> frames;
    frames.reserve(history + 1);
    for (std::size_t h = 0; h <= history; ++h) {
        const std::size_t sample = masked == MotionMove ? h : motion.historySize();
        TouchFrame frame;
        frame.action = masked;
        frame.timeMs = static_cast<std::uint64_t>(motion.timeNs(sample) / 1000000);
        frame.points.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            TouchSample p;
            p.id = motion.pointerId(i);
            p.x = motion.x(i, sample);
            p.y = motion.y(i, sample);
            const bool changed = i == changedIndex;
            if (masked == MotionMove)
                p.state = 2;
            else if (changed && (masked == MotionDown || masked == MotionPointerDown))
                p.state = 1;
            else if (changed && (masked == MotionUp || masked == MotionPointerUp))
                p.state = 3;
            frame.points.push_back(p);
        }
        frames.push_back(std::move(frame));
    }
    return frames;
}

} // namespace QtAndroidPrivate
