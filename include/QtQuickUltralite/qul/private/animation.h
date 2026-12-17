// MIT License - see LICENSE
#pragma once

// The animations of Nt Quick Ultralite: NumberAnimation, ColorAnimation, PauseAnimation, SequentialAnimation,
// ParallelAnimation, and Behavior. The engine's clock drives them, a frame at a time.

#include <platforminterface/rgba32.h>
#include <qul/object.h>
#include <qul/property.h>
#include <qul/signal.h>

#include <vector>

namespace Qul {
namespace Private {
namespace Items {

// Easing curves, as Easing.Type in QML.
struct Easing {
    enum Type {
        Linear,
        InQuad,
        OutQuad,
        InOutQuad,
        OutInQuad,
        InCubic,
        OutCubic,
        InOutCubic,
        OutInCubic,
        InQuart,
        OutQuart,
        InOutQuart,
        OutInQuart,
        InQuint,
        OutQuint,
        InOutQuint,
        OutInQuint,
        InSine,
        OutSine,
        InOutSine,
        OutInSine,
        InExpo,
        OutExpo,
        InOutExpo,
        OutInExpo,
        InCirc,
        OutCirc,
        InOutCirc,
        OutInCirc,
        InElastic,
        OutElastic,
        InOutElastic,
        OutInElastic,
        InBack,
        OutBack,
        InOutBack,
        OutInBack,
        InBounce,
        OutBounce,
        InOutBounce,
        OutInBounce
    };

    Property<int> type{Linear};
    Property<qreal> amplitude{1.0};
    Property<qreal> overshoot{1.70158};
    Property<qreal> period{0.3};

    // The eased progress for t from 0 to 1.
    qreal valueForProgress(qreal t) const;
    static qreal valueForProgress(int type, qreal t, qreal amplitude, qreal overshoot, qreal period);
};

// The base of the animations. A top-level animation runs while running is true; an animation in a group runs as
// part of the group.
struct Animation : Object {
    enum { Infinite = -1 };

    Animation();
    virtual ~Animation();

    Property<bool> running;
    Property<bool> paused;
    Property<int> loops{1};
    Property<bool> alwaysRunToEnd;

    Signal<void()> sigStarted;
    Signal<void()> sigStopped;
    Signal<void()> sigFinished;

    void start() { running.setValue(true); }
    void stop() { running.setValue(false); }
    void restart();
    void pause() { paused.setValue(true); }
    void resume() { paused.setValue(false); }
    // Jumps to the end and stops.
    void complete();

    // The length of one loop, in milliseconds; -1 for an infinite group.
    virtual int loopDuration() const = 0;
    // Takes the start and end values, as the animation starts a loop.
    virtual void begin() {}
    // Sets the animation to time milliseconds into the loop.
    virtual void setCurrentTime(int time) = 0;

    // Driver.
    void advance(uint64_t now);
    void startRunning(uint64_t now);
    void stopRunning();
    bool isActive() const { return m_active; }
    Animation *m_group = nullptr;

private:
    struct RunningObserver : Observer {
        explicit RunningObserver(Animation *a) : animation(a) {}
        void run() override;
        Animation *animation;
    };
    RunningObserver m_observer;
    uint64_t m_startTime = 0;
    uint64_t m_pausedAt = 0;
    int m_loop = 0;
    bool m_active = false;
};

// Interpolates between two values of a property type.
inline qreal interpolate(qreal from, qreal to, qreal progress) { return from + (to - from) * progress; }
int interpolate(int from, int to, qreal progress);
PlatformInterface::Rgba32 interpolate(PlatformInterface::Rgba32 from, PlatformInterface::Rgba32 to, qreal progress);

// Writes a value to a property past its Behavior.
template <typename T> void writeAnimatedValue(Property<T> *target, const T &value) {
    Behavior *behavior = target->m_behavior;
    if (behavior)
        behavior->writing = true;
    target->setValueKeepBinding(value);
    if (behavior)
        behavior->writing = false;
}

// Animates one property from one value to another.
template <typename T> struct PropertyAnimationT : Animation {
    Property<T> *target = nullptr;
    Property<T> from;
    Property<T> to;
    bool hasFrom = false;
    bool hasTo = false;
    Property<int> duration{250};
    Easing easing;

    void setFrom(const T &value) {
        from.setValue(value);
        hasFrom = true;
    }
    void setTo(const T &value) {
        to.setValue(value);
        hasTo = true;
    }

    int loopDuration() const override { return duration.peek() < 0 ? 0 : duration.peek(); }
    void begin() override {
        if (!target)
            return;
        m_from = hasFrom ? from.peek() : target->peek();
        m_to = hasTo ? to.peek() : target->peek();
    }
    void setCurrentTime(int time) override {
        if (!target)
            return;
        const int d = loopDuration();
        const qreal t = d <= 0 ? 1.0 : qreal(time) / qreal(d);
        writeAnimatedValue(target, interpolate(m_from, m_to, easing.valueForProgress(t > 1.0 ? 1.0 : t)));
    }

private:
    T m_from{};
    T m_to{};
};

using NumberAnimation = PropertyAnimationT<qreal>;
using IntAnimation = PropertyAnimationT<int>;
using ColorAnimation = PropertyAnimationT<PlatformInterface::Rgba32>;

// Waits for duration milliseconds, in a SequentialAnimation.
struct PauseAnimation : Animation {
    Property<int> duration{250};
    int loopDuration() const override { return duration.peek() < 0 ? 0 : duration.peek(); }
    void setCurrentTime(int time) override { QUL_UNUSED(time); }
};

// Runs a script in a SequentialAnimation.
struct ScriptAction : Animation {
    Signal<void()> script;
    int loopDuration() const override { return 0; }
    void setCurrentTime(int time) override {
        QUL_UNUSED(time);
        script();
    }
};

// Runs its animations one after another, or all at once.
struct AnimationGroup : Animation {
    explicit AnimationGroup(bool sequential) : m_sequential(sequential) {}
    void addAnimation(Animation *animation);
    int loopDuration() const override;
    void begin() override;
    void setCurrentTime(int time) override;

private:
    std::vector<Animation *> m_animations;
    std::vector<int> m_states; // 0 not started, 1 running, 2 finished
    std::vector<int> m_loops;
    bool m_sequential;
};

struct SequentialAnimation : AnimationGroup {
    SequentialAnimation() : AnimationGroup(true) {}
};

struct ParallelAnimation : AnimationGroup {
    ParallelAnimation() : AnimationGroup(false) {}
};

// Behavior on property: each new value of the property is reached by running the animation.
template <typename T> struct AnimationBehavior : TypedBehavior<T>, Object {
    Property<T> *target = nullptr;
    PropertyAnimationT<T> *animation = nullptr;
    Property<bool> enabledProperty{true};

    void attach(Property<T> *property, PropertyAnimationT<T> *anim) {
        target = property;
        animation = anim;
        anim->target = property;
        property->m_behavior = this;
    }

    void newValue(const T &value) override {
        if (!target)
            return;
        if (!animation || !enabledProperty.peek()) {
            writeAnimatedValue(target, value);
            return;
        }
        if (value == (animation->running.peek() ? m_goal : target->peek()))
            return;
        m_goal = value;
        animation->stop();
        animation->hasFrom = false;
        animation->to.setValue(value);
        animation->hasTo = true;
        animation->start();
    }

private:
    T m_goal{};
};

} // namespace Items
} // namespace Private
} // namespace Qul
