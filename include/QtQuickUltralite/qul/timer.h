// MIT License - see LICENSE
#pragma once

#include <qul/property.h>
#include <qul/signal.h>

#include <cstdint>

namespace Qul {
namespace Private {

// A timer that the engine runs: the Timer of QML, and the clock of animations.
struct TimerBase {
    TimerBase();
    virtual ~TimerBase();
    TimerBase(const TimerBase &) = delete;
    TimerBase &operator=(const TimerBase &) = delete;

    // Called when the timer is due; time is the engine's time in milliseconds.
    virtual void fire(uint64_t time) = 0;

    // Makes the timer due at time; stops it with a time of UINT64_MAX.
    void setDueTime(uint64_t time);
    uint64_t dueTime() const { return m_due; }

    // Fires every timer that is due at now. Returns the next due time.
    static uint64_t processTimers(uint64_t now);
    // The engine's time of the update in progress.
    static uint64_t now();
    static void setNow(uint64_t time);

private:
    uint64_t m_due = UINT64_MAX;
    TimerBase *m_next = nullptr;
    TimerBase *m_prev = nullptr;
};

} // namespace Private
} // namespace Qul
