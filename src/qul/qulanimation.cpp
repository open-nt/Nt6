// MIT License - see LICENSE
#include <qul/private/animation.h>
#include <qul/private/engine.h>
#include <qul/private/states.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Qul {
namespace Private {
namespace Items {

namespace {

constexpr qreal kPi = 3.14159265358979323846;
constexpr uint64_t kFrameInterval = 16;

qreal bounceOut(qreal t, qreal a) {
    if (t < 1.0 / 2.75)
        return 7.5625 * t * t;
    if (t < 2.0 / 2.75) {
        t -= 1.5 / 2.75;
        return a * (7.5625 * t * t + 0.75) + (1.0 - a);
    }
    if (t < 2.5 / 2.75) {
        t -= 2.25 / 2.75;
        return a * (7.5625 * t * t + 0.9375) + (1.0 - a);
    }
    t -= 2.625 / 2.75;
    return a * (7.5625 * t * t + 0.984375) + (1.0 - a);
}

qreal elasticIn(qreal t, qreal a, qreal p) {
    if (t <= 0.0 || t >= 1.0)
        return t;
    qreal s;
    if (a < 1.0) {
        a = 1.0;
        s = p / 4;
    } else {
        s = p / (2 * kPi) * std::asin(1.0 / a);
    }
    t -= 1.0;
    return -(a * std::pow(2.0, 10 * t) * std::sin((t - s) * (2 * kPi) / p));
}

// The curve for t of the "in" form of a family; the out, in-out and out-in forms are made from it.
qreal inCurve(int family, qreal t, qreal amplitude, qreal overshoot, qreal period) {
    switch (family) {
    case 0:
        return t * t;
    case 1:
        return t * t * t;
    case 2:
        return t * t * t * t;
    case 3:
        return t * t * t * t * t;
    case 4:
        return 1.0 - std::cos(t * kPi / 2);
    case 5:
        return t <= 0.0 ? 0.0 : std::pow(2.0, 10 * (t - 1)) - 0.001;
    case 6:
        return -(std::sqrt(1.0 - t * t) - 1.0);
    case 7:
        return elasticIn(t, amplitude, period);
    case 8:
        return t * t * ((overshoot + 1) * t - overshoot);
    case 9:
        return 1.0 - bounceOut(1.0 - t, amplitude);
    default:
        return t;
    }
}

// Runs the animations that are running, a frame at a time.
struct AnimationDriver : TimerBase {
    std::vector<Animation *> active;

    static AnimationDriver &instance() {
        static AnimationDriver driver;
        return driver;
    }

    void add(Animation *a) {
        if (std::find(active.begin(), active.end(), a) == active.end())
            active.push_back(a);
        if (dueTime() == UINT64_MAX)
            setDueTime(TimerBase::now() + kFrameInterval);
    }

    void remove(Animation *a) { active.erase(std::remove(active.begin(), active.end(), a), active.end()); }

    void fire(uint64_t time) override {
        const std::vector<Animation *> running = active;
        for (Animation *a : running) {
            if (std::find(active.begin(), active.end(), a) != active.end())
                a->advance(time);
        }
        if (!active.empty())
            setDueTime(time + kFrameInterval);
    }
};

} // namespace

qreal Easing::valueForProgress(qreal t) const {
    return valueForProgress(type.value(), t, amplitude.value(), overshoot.value(), period.value());
}

qreal Easing::valueForProgress(int type, qreal t, qreal amplitude, qreal overshoot, qreal period) {
    if (type <= Linear || type > OutInBounce)
        return t;
    const int family = (type - InQuad) / 4;
    const int form = (type - InQuad) % 4;
    switch (form) {
    case 0:
        return inCurve(family, t, amplitude, overshoot, period);
    case 1:
        return 1.0 - inCurve(family, 1.0 - t, amplitude, overshoot, period);
    case 2:
        if (t < 0.5)
            return inCurve(family, 2 * t, amplitude, overshoot, period) / 2;
        return 1.0 - inCurve(family, 2 * (1.0 - t), amplitude, overshoot, period) / 2;
    default:
        if (t < 0.5)
            return (1.0 - inCurve(family, 1.0 - 2 * t, amplitude, overshoot, period)) / 2;
        return 0.5 + inCurve(family, 2 * t - 1.0, amplitude, overshoot, period) / 2;
    }
}

int interpolate(int from, int to, qreal progress) {
    return int(std::lround(qreal(from) + qreal(to - from) * progress));
}

PlatformInterface::Rgba32 interpolate(PlatformInterface::Rgba32 from, PlatformInterface::Rgba32 to, qreal progress) {
    return PlatformInterface::Rgba32(
        interpolate(from.red(), to.red(), progress), interpolate(from.green(), to.green(), progress),
        interpolate(from.blue(), to.blue(), progress), interpolate(from.alpha(), to.alpha(), progress));
}

Animation::Animation() : m_observer(this) {
    m_observer.observe(running);
    m_observer.observe(paused);
}

Animation::~Animation() { AnimationDriver::instance().remove(this); }

void Animation::RunningObserver::run() {
    Animation *a = animation;
    if (a->m_group)
        return;
    const uint64_t now = TimerBase::now();
    if (a->running.peek() && !a->m_active) {
        a->startRunning(now);
    } else if (!a->running.peek() && a->m_active) {
        if (a->alwaysRunToEnd.peek()) {
            const int d = a->loopDuration();
            if (d > 0)
                a->setCurrentTime(d);
        }
        a->stopRunning();
    } else if (a->m_active) {
        if (a->paused.peek()) {
            a->m_pausedAt = now;
            AnimationDriver::instance().remove(a);
        } else if (a->m_pausedAt != 0) {
            a->m_startTime += now - a->m_pausedAt;
            a->m_pausedAt = 0;
            AnimationDriver::instance().add(a);
        }
    }
}

void Animation::restart() {
    stop();
    start();
}

void Animation::complete() {
    if (!m_active)
        return;
    const int d = loopDuration();
    if (d > 0)
        setCurrentTime(d);
    running.setValue(false);
}

void Animation::startRunning(uint64_t now) {
    m_active = true;
    m_startTime = now;
    m_pausedAt = 0;
    m_loop = 0;
    begin();
    setCurrentTime(0);
    sigStarted();
    if (!paused.peek())
        AnimationDriver::instance().add(this);
    Engine::instance().requestFrame();
}

void Animation::stopRunning() {
    m_active = false;
    AnimationDriver::instance().remove(this);
    sigStopped();
}

void Animation::advance(uint64_t now) {
    const int d = loopDuration();
    const uint64_t elapsed = now - m_startTime;
    const int maxLoops = loops.peek();
    if (d <= 0) {
        setCurrentTime(0);
        running.setValue(false);
        sigFinished();
        return;
    }
    const uint64_t loop = elapsed / uint64_t(d);
    if (maxLoops != Infinite && loop >= uint64_t(maxLoops < 1 ? 1 : maxLoops)) {
        setCurrentTime(d);
        running.setValue(false);
        sigFinished();
        return;
    }
    if (loop != uint64_t(m_loop)) {
        setCurrentTime(d);
        m_loop = int(loop);
        begin();
    }
    setCurrentTime(int(elapsed % uint64_t(d)));
}

void AnimationGroup::addAnimation(Animation *animation) {
    animation->m_group = this;
    m_animations.push_back(animation);
    m_states.push_back(0);
    m_loops.push_back(0);
}

static int totalDuration(const Animation *a) { return a->loopDuration() * (a->loops.peek() > 1 ? a->loops.peek() : 1); }

int AnimationGroup::loopDuration() const {
    int total = 0;
    for (const Animation *a : m_animations) {
        const int d = totalDuration(a);
        if (m_sequential)
            total += d;
        else
            total = d > total ? d : total;
    }
    return total;
}

void AnimationGroup::begin() {
    std::fill(m_states.begin(), m_states.end(), 0);
    std::fill(m_loops.begin(), m_loops.end(), 0);
}

void AnimationGroup::setCurrentTime(int time) {
    int start = 0;
    for (std::size_t i = 0; i < m_animations.size(); ++i) {
        Animation *a = m_animations[i];
        const int single = a->loopDuration();
        const int d = totalDuration(a);
        const int local = time - (m_sequential ? start : 0);
        if (m_sequential)
            start += d;
        if (local < 0 || m_states[i] == 2)
            continue;
        if (m_states[i] == 0) {
            a->begin();
            m_states[i] = 1;
            m_loops[i] = 0;
            a->sigStarted();
        }
        if (local >= d) {
            a->setCurrentTime(single);
            m_states[i] = 2;
            a->sigFinished();
            continue;
        }
        const int loop = single > 0 ? local / single : 0;
        if (loop != m_loops[i]) {
            // Each loop of a looping child starts again from its from value.
            a->setCurrentTime(single);
            a->begin();
            m_loops[i] = loop;
        }
        a->setCurrentTime(single > 0 ? local % single : 0);
    }
}

StateGroup::~StateGroup() = default;

void StateGroup::start() {
    observe(*m_stateProperty);
    run();
}

void StateGroup::run() {
    const std::string &name = m_stateProperty->peek();
    State *next = nullptr;
    for (State *s : m_states) {
        if (s->name == name)
            next = s;
    }
    if (next == m_current)
        return;
    BatchScope batch;
    if (m_current) {
        for (auto it = m_current->changes.rbegin(); it != m_current->changes.rend(); ++it)
            (*it)->revert();
    }
    m_current = next;
    if (next) {
        for (StateChange *c : next->changes)
            c->apply();
    }
}

} // namespace Items
} // namespace Private
} // namespace Qul
