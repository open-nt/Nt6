// MIT License - see LICENSE
#include <QtFeedback/qfeedbackeffect.h>

#include "qfeedback_p.h"

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtFeedback/qfeedbackactuator.h>

#include <algorithm>

using namespace QtFeedbackPrivate;

/*!
    \module NtFeedback
    \title Nt Feedback C++ Classes
    \brief Classes for tactile feedback: the vibrator of a phone.
    \cmaketarget Nt::Feedback

    Nt Feedback has the haptics of Qt Feedback, a module of Qt 5. QFeedbackEffect plays the effects of the
    system's theme, such as the tick of a press, QFeedbackHapticsEffect vibrates for a time at an intensity, and
    QFeedbackActuator describes what the device vibrates with. On Android that is the vibrator of the device; the
    other platforms have no actuators yet.

    See \l{Using Nt Feedback} for a walk through.
*/

/*!
    \class QFeedbackEffect
    \brief The QFeedbackEffect class is the base class of feedback effects, and plays the effects of the system's
    theme.
    \since 6.6

    The feedback that most applications want is the short tick of the system when the user presses something.
    playThemeEffect() gives it without an object:

    \code
    connect(button, &QPushButton::pressed, [] { QFeedbackEffect::playThemeEffect(QFeedbackEffect::Press); });
    \endcode

    An effect of the application's own is a QFeedbackHapticsEffect, which start(), pause() and stop() control and
    whose state() says whether it is playing.

    On Android theme effects are the predefined effects of the system (\c android.os.VibrationEffect) from Android
    10, and short vibrations before; they are played as touch feedback, so the system leaves them out when the user
    turned touch feedback off. The application needs the permission \c android.permission.VIBRATE
    (\c{PERMISSIONS VIBRATE} of \c nt_android_add_apk()); without it nothing plays and the functions return
    \c false. On the other platforms no theme effect is supported.

    \differences
    Qt Feedback is a module of Qt 5 that was not released with Qt 6. Nt has no file effects (QFeedbackFileEffect)
    and no plugin interface.
    \enddifferences

    \sa QFeedbackHapticsEffect, QFeedbackActuator
*/

/*!
    \enum QFeedbackEffect::Effect

    The effects of the system's theme.

    \value Undefined No effect.
    \value Press The user pressed a control.
    \value Release The user let go of a control.
    \value PressWeak A light press, as on a key of a keyboard.
    \value ReleaseWeak The end of a light press.
    \value PressStrong A press that matters, such as a long press.
    \value ReleaseStrong The end of a strong press.
    \value DragStart The user began to drag something.
    \value DragDropInZone What was dragged was dropped where it can go.
    \value DragDropOutOfZone What was dragged was dropped where it cannot go.
    \value DragCrossBoundary What is dragged crossed a boundary, such as a step of a slider.
    \value Appear Something appeared, such as a popup.
    \value Disappear Something went away.
    \value Move Something moved.
    \value NumberOfEffects The number of effects above.
    \value UserEffect The first value for effects of the application's own.
*/

/*!
    \enum QFeedbackEffect::Duration

    Special durations.

    \value Infinite The effect plays until it is stopped.
*/

/*!
    \enum QFeedbackEffect::State

    The states of an effect.

    \value Stopped The effect is not playing.
    \value Paused The effect was paused and start() plays the rest of it.
    \value Running The effect is playing.
    \value Loading The effect is being loaded. Nt has no effect that loads.
*/

/*!
    \enum QFeedbackEffect::ErrorType

    The errors of an effect.

    \value UnknownError The effect could not be played: there is no actuator, it is disabled, or the system refused.
    \value DeviceBusy The actuator is in use.
*/

namespace {

// The effect that is playing on each actuator. An actuator plays one effect at a time.
QHash<int, QFeedbackHapticsEffect *> &playing() {
    static QHash<int, QFeedbackHapticsEffect *> effects;
    return effects;
}

} // namespace

class QFeedbackHapticsEffectPrivate {
public:
    explicit QFeedbackHapticsEffectPrivate(QFeedbackHapticsEffect *effect) : q(effect) {
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, q, [this] {
            if (pulsing) // pulses go on until they are cancelled
                backend()->cancel(actuatorId);
            release();
            q->setState(QFeedbackEffect::Stopped);
        });
    }

    static QFeedbackHapticsEffectPrivate *get(QFeedbackEffect *effect) {
        auto *haptics = qobject_cast<QFeedbackHapticsEffect *>(effect);
        return haptics ? haptics->d.get() : nullptr;
    }

    void start() {
        if (state == QFeedbackEffect::Running)
            return;
        const int msecs = state == QFeedbackEffect::Paused ? remaining : duration;
        const QFeedbackActuator *target = q->actuator();
        if (!target->isValid() || !target->isEnabled()) {
            q->error(QFeedbackEffect::UnknownError);
            return;
        }
        if (msecs == 0 || msecs < QFeedbackEffect::Infinite) {
            q->setState(QFeedbackEffect::Stopped);
            return;
        }
        const int id = target->id();
        if (QFeedbackHapticsEffect *other = playing().value(id))
            other->stop();
        const ActuatorInfo *info = actuatorInfo(id);
        pulsing = period > 0 && info && info->period;
        if (!backend()->vibrate(id, msecs, intensity, pulsing ? period : 0)) {
            q->error(QFeedbackEffect::UnknownError);
            return;
        }
        actuatorId = id;
        playing().insert(id, q);
        remaining = msecs;
        elapsed.start();
        if (msecs > 0)
            timer.start(msecs);
        q->setState(QFeedbackEffect::Running);
    }

    void stop() {
        if (state == QFeedbackEffect::Running)
            interrupt();
        q->setState(QFeedbackEffect::Stopped);
    }

    void pause() {
        if (state != QFeedbackEffect::Running)
            return;
        interrupt();
        if (remaining > 0) {
            remaining = static_cast<int>(std::max<qint64>(0, remaining - elapsed.elapsed()));
            if (remaining == 0) {
                q->setState(QFeedbackEffect::Stopped);
                return;
            }
        }
        q->setState(QFeedbackEffect::Paused);
    }

    // Stops the vibration of a running effect; the state is the caller's to set.
    void interrupt() {
        timer.stop();
        backend()->cancel(actuatorId);
        release();
    }

    void release() {
        if (playing().value(actuatorId) == q)
            playing().remove(actuatorId);
    }

    QFeedbackHapticsEffect *q;
    int duration = 250;
    double intensity = 1.0;
    int period = -1;
    bool pulsing = false; // the running vibration has a period
    QPointer<QFeedbackActuator> actuator;
    QFeedbackActuator *defaultActuator = nullptr; // a child of q
    QFeedbackEffect::State state = QFeedbackEffect::Stopped;
    QTimer timer;
    QElapsedTimer elapsed;
    int remaining = 0;
    int actuatorId = -1;
};

/*!
    Constructs an effect with the given \a parent.
*/
QFeedbackEffect::QFeedbackEffect(QObject *parent) : QObject(parent) {}

/*!
    Destroys the effect.
*/
QFeedbackEffect::~QFeedbackEffect() = default;

/*!
    \fn int QFeedbackEffect::duration() const

    Returns the duration of the effect in milliseconds, or \c Infinite.
*/

/*!
    \fn QFeedbackEffect::State QFeedbackEffect::state() const

    Returns the state of the effect.
*/

/*!
    \fn void QFeedbackEffect::setState(State state)

    Sets the state of the effect to \a state; implementations emit stateChanged() when it changed.
*/

/*!
    Returns whether the system can play the theme effect \a effect.

    \sa playThemeEffect()
*/
bool QFeedbackEffect::supportsThemeEffect(Effect effect) {
    return effect > Undefined && effect < NumberOfEffects && backend()->supportsThemeEffect(effect);
}

/*!
    Plays the theme effect \a effect and returns at once. Returns \c false if the system cannot play it.

    \sa supportsThemeEffect()
*/
bool QFeedbackEffect::playThemeEffect(Effect effect) {
    return effect > Undefined && effect < NumberOfEffects && backend()->playThemeEffect(effect);
}

/*!
    Plays the effect, or the rest of it after pause(), and returns at once. An effect that is already playing on
    the same actuator is stopped. If the effect cannot be played, error() is emitted and the state stays as it was.
*/
void QFeedbackEffect::start() {
    if (QFeedbackHapticsEffectPrivate *p = QFeedbackHapticsEffectPrivate::get(this))
        p->start();
}

/*!
    Stops the effect; start() then plays it from its beginning.
*/
void QFeedbackEffect::stop() {
    if (QFeedbackHapticsEffectPrivate *p = QFeedbackHapticsEffectPrivate::get(this))
        p->stop();
}

/*!
    Pauses a running effect; start() then plays what was left of it.
*/
void QFeedbackEffect::pause() {
    if (QFeedbackHapticsEffectPrivate *p = QFeedbackHapticsEffectPrivate::get(this))
        p->pause();
}

/*!
    \fn void QFeedbackEffect::error(QFeedbackEffect::ErrorType error)

    This signal is emitted when the effect could not be played, with the \a error.
*/

/*!
    \fn void QFeedbackEffect::stateChanged()

    This signal is emitted when state() changed, also when a running effect reached its end.
*/

/*!
    \class QFeedbackHapticsEffect
    \brief The QFeedbackHapticsEffect class makes an actuator of the device vibrate for a time at an intensity.
    \since 6.6

    \code
    auto *buzz = new QFeedbackHapticsEffect(this);
    buzz->setDuration(400);       // milliseconds
    buzz->setIntensity(0.6);      // 0 to 1
    buzz->start();
    \endcode

    The effect plays on the first actuator of the device unless setActuator() names another, and state() goes back
    to \c Stopped when the duration is over. An actuator plays one effect at a time: starting a second one stops the
    first. Use the effects of one actuator from one thread.

    On Android the effect is a one-shot vibration (\c android.os.VibrationEffect), which needs the permission
    \c android.permission.VIBRATE; with a period it is a waveform that repeats. A vibrator without amplitude control ignores the intensity, except that an
    intensity of 0 does not vibrate. The other platforms have no actuators yet: start() emits error().

    \differences
    The envelope (attack and fade) of Qt Feedback is not there. A duration, an intensity or a period set while the
    effect is running is used from the next start(). An effect with a period that is resumed after pause() starts
    with a pulse.
    \enddifferences

    \sa QFeedbackActuator, QFeedbackEffect::playThemeEffect()
*/

/*!
    Constructs an effect of 250 milliseconds at full intensity with the given \a parent.
*/
QFeedbackHapticsEffect::QFeedbackHapticsEffect(QObject *parent)
    : QFeedbackEffect(parent), d(std::make_unique<QFeedbackHapticsEffectPrivate>(this)) {}

/*!
    Stops the effect if it is running, and destroys it.
*/
QFeedbackHapticsEffect::~QFeedbackHapticsEffect() {
    if (d->state == Running)
        d->interrupt();
}

/*!
    Sets the duration of the effect to \a msecs milliseconds, or to \c Infinite.
*/
void QFeedbackHapticsEffect::setDuration(int msecs) { d->duration = msecs; }

/*!
    Returns the duration of the effect in milliseconds. The default is 250.
*/
int QFeedbackHapticsEffect::duration() const { return d->duration; }

/*!
    Sets the intensity of the effect to \a intensity, from 0 (nothing) to 1 (the most the actuator can do). Values
    outside that range are brought into it.
*/
void QFeedbackHapticsEffect::setIntensity(double intensity) { d->intensity = std::clamp(intensity, 0.0, 1.0); }

/*!
    Returns the intensity of the effect. The default is 1.
*/
double QFeedbackHapticsEffect::intensity() const { return d->intensity; }

/*!
    Sets the period of the effect to \a msecs milliseconds: the actuator then pulses, on for the first half of each
    period and off for the second, for the duration of the effect. A value of 0 or less, which is the default,
    vibrates without a break. An actuator without the capability QFeedbackActuator::Period ignores the period.

    \code
    QFeedbackHapticsEffect alarm;
    alarm.setDuration(QFeedbackEffect::Infinite);
    alarm.setPeriod(600);     // 300 ms on, 300 ms off, until stop()
    alarm.start();
    \endcode
*/
void QFeedbackHapticsEffect::setPeriod(int msecs) { d->period = msecs; }

/*!
    Returns the period of the effect in milliseconds, or -1 if it has none.
*/
int QFeedbackHapticsEffect::period() const { return d->period; }

/*!
    Sets the actuator the effect plays on to \a actuator; null means the first actuator of the device. The effect
    does not take ownership. An effect that is running goes on where it is.
*/
void QFeedbackHapticsEffect::setActuator(QFeedbackActuator *actuator) { d->actuator = actuator; }

/*!
    Returns the actuator the effect plays on: the one that was set or, if none was, an object that stands for the
    first actuator of the device, which is not valid on a device without one.
*/
QFeedbackActuator *QFeedbackHapticsEffect::actuator() const {
    if (d->actuator)
        return d->actuator;
    if (!d->defaultActuator || !d->defaultActuator->isValid()) {
        delete d->defaultActuator;
        d->defaultActuator = new QFeedbackActuator(d->q);
    }
    return d->defaultActuator;
}

/*!
    Returns the state of the effect.
*/
QFeedbackEffect::State QFeedbackHapticsEffect::state() const { return d->state; }

/*!
    Sets the state to \a state and emits stateChanged() if it changed.
*/
void QFeedbackHapticsEffect::setState(State state) {
    if (d->state == state)
        return;
    d->state = state;
    stateChanged();
}

#include "moc_qfeedbackeffect.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
