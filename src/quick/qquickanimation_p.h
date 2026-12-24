// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractanimation.h>
#include <QtCore/qeasingcurve.h>
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQml/qqmlproperty.h>
#include <QtQml/qqmlpropertyvaluesource.h>

#include "qqmlengine_p.h"
#include "qquickstate_p.h"

#include <memory>

class QQuickTransition;

// The enumeration of easing curves, for "easing.type: Easing.OutQuad".
class QQuickEasingEnums : public QObject {
    Q_OBJECT

public:
    enum Type {
        Linear = QEasingCurve::Linear,
        InQuad = QEasingCurve::InQuad,
        OutQuad = QEasingCurve::OutQuad,
        InOutQuad = QEasingCurve::InOutQuad,
        OutInQuad = QEasingCurve::OutInQuad,
        InCubic = QEasingCurve::InCubic,
        OutCubic = QEasingCurve::OutCubic,
        InOutCubic = QEasingCurve::InOutCubic,
        OutInCubic = QEasingCurve::OutInCubic,
        InQuart = QEasingCurve::InQuart,
        OutQuart = QEasingCurve::OutQuart,
        InOutQuart = QEasingCurve::InOutQuart,
        OutInQuart = QEasingCurve::OutInQuart,
        InQuint = QEasingCurve::InQuint,
        OutQuint = QEasingCurve::OutQuint,
        InOutQuint = QEasingCurve::InOutQuint,
        OutInQuint = QEasingCurve::OutInQuint,
        InSine = QEasingCurve::InSine,
        OutSine = QEasingCurve::OutSine,
        InOutSine = QEasingCurve::InOutSine,
        OutInSine = QEasingCurve::OutInSine,
        InExpo = QEasingCurve::InExpo,
        OutExpo = QEasingCurve::OutExpo,
        InOutExpo = QEasingCurve::InOutExpo,
        OutInExpo = QEasingCurve::OutInExpo,
        InCirc = QEasingCurve::InCirc,
        OutCirc = QEasingCurve::OutCirc,
        InOutCirc = QEasingCurve::InOutCirc,
        OutInCirc = QEasingCurve::OutInCirc,
        InElastic = QEasingCurve::InElastic,
        OutElastic = QEasingCurve::OutElastic,
        InOutElastic = QEasingCurve::InOutElastic,
        OutInElastic = QEasingCurve::OutInElastic,
        InBack = QEasingCurve::InBack,
        OutBack = QEasingCurve::OutBack,
        InOutBack = QEasingCurve::InOutBack,
        OutInBack = QEasingCurve::OutInBack,
        InBounce = QEasingCurve::InBounce,
        OutBounce = QEasingCurve::OutBounce,
        InOutBounce = QEasingCurve::InOutBounce,
        OutInBounce = QEasingCurve::OutInBounce,
        InCurve = QEasingCurve::InCurve,
        OutCurve = QEasingCurve::OutCurve,
        SineCurve = QEasingCurve::SineCurve,
        CosineCurve = QEasingCurve::CosineCurve,
        BezierSpline = QEasingCurve::BezierSpline
    };
    Q_ENUM(Type)
    explicit QQuickEasingEnums(QObject *parent = nullptr);
    ~QQuickEasingEnums() override;
};

// The base of the QML animations. Each makes a QAbstractAnimation when it runs: on its own, as a value
// source ("NumberAnimation on x"), in a Behavior or in a Transition.
class QQuickAbstractAnimation : public QObject, public QQmlPropertyValueSource, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool paused READ isPaused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool alwaysRunToEnd READ alwaysRunToEnd WRITE setAlwaysRunToEnd NOTIFY alwaysRunToEndChanged)
    Q_PROPERTY(int loops READ loops WRITE setLoops NOTIFY loopCountChanged)

public:
    enum Loops { Infinite = -2 };
    Q_ENUM(Loops)

    explicit QQuickAbstractAnimation(QObject *parent = nullptr);
    ~QQuickAbstractAnimation() override;

    bool isRunning() const { return m_running; }
    void setRunning(bool running);
    bool isPaused() const { return m_paused; }
    void setPaused(bool paused);
    bool alwaysRunToEnd() const { return m_alwaysRunToEnd; }
    void setAlwaysRunToEnd(bool a);
    int loops() const { return m_loops; }
    void setLoops(int loops);

    void setTarget(const QQmlProperty &property) override;
    void classBegin() override;
    void componentComplete() override;

    // Makes the animation that runs this one. With `actions` it animates those that it matches (in a
    // transition or a Behavior); otherwise its own targets and properties. Changes that it animates are added
    // to `animated`.
    virtual QAbstractAnimation *makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *animated) = 0;

    // The property set with "on", for an animation that names none.
    QQmlProperty defaultProperty() const { return m_defaultProperty; }
    void setDefaultProperty(const QQmlProperty &property) { m_defaultProperty = property; }
    bool isInGroup() const { return m_group; }
    void setInGroup(bool inGroup) { m_group = inGroup; }

public slots:
    void start();
    void stop();
    void pause();
    void resume();
    void restart();
    void complete();

signals:
    void runningChanged(bool running) { emitSignal(&QQuickAbstractAnimation::runningChanged, running); }
    void pausedChanged(bool paused) { emitSignal(&QQuickAbstractAnimation::pausedChanged, paused); }
    void alwaysRunToEndChanged(bool alwaysRunToEnd) {
        emitSignal(&QQuickAbstractAnimation::alwaysRunToEndChanged, alwaysRunToEnd);
    }
    void loopCountChanged(int loops) { emitSignal(&QQuickAbstractAnimation::loopCountChanged, loops); }
    void started() { emitSignal(&QQuickAbstractAnimation::started); }
    void stopped() { emitSignal(&QQuickAbstractAnimation::stopped); }
    void finished() { emitSignal(&QQuickAbstractAnimation::finished); }

private:
    void animationStopped();

    QQmlProperty m_defaultProperty;
    QPointer<QAbstractAnimation> m_animation;
    int m_loops = 1;
    bool m_running = false;
    bool m_paused = false;
    bool m_alwaysRunToEnd = false;
    bool m_complete = true;
    bool m_startOnComplete = false;
    bool m_group = false;
};

class QQuickPauseAnimation : public QQuickAbstractAnimation {
    Q_OBJECT
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY durationChanged)

public:
    explicit QQuickPauseAnimation(QObject *parent = nullptr);
    ~QQuickPauseAnimation() override;
    int duration() const { return m_duration; }
    void setDuration(int duration);
    QAbstractAnimation *makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *animated) override;

signals:
    void durationChanged(int duration) { emitSignal(&QQuickPauseAnimation::durationChanged, duration); }

private:
    int m_duration = 250;
};

// PropertyAnimation, and NumberAnimation and ColorAnimation that share it.
class QQuickPropertyAnimation : public QQuickAbstractAnimation {
    Q_OBJECT
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY durationChanged)
    Q_PROPERTY(QVariant from READ from WRITE setFrom NOTIFY fromChanged)
    Q_PROPERTY(QVariant to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(QEasingCurve easing READ easing WRITE setEasing NOTIFY easingChanged)
    Q_PROPERTY(QObject *target READ target WRITE setTargetObject NOTIFY targetChanged)
    Q_PROPERTY(QString property READ property WRITE setProperty NOTIFY propertyChanged)
    Q_PROPERTY(QString properties READ properties WRITE setProperties NOTIFY propertiesChanged)
    Q_PROPERTY(QQmlListProperty<QObject> targets READ targets)
    Q_PROPERTY(QQmlListProperty<QObject> exclude READ exclude)

public:
    explicit QQuickPropertyAnimation(QObject *parent = nullptr);
    ~QQuickPropertyAnimation() override;

    int duration() const { return m_duration; }
    void setDuration(int duration);
    QVariant from() const { return m_from; }
    void setFrom(const QVariant &from);
    QVariant to() const { return m_to; }
    void setTo(const QVariant &to);
    QEasingCurve easing() const { return m_easing; }
    void setEasing(const QEasingCurve &easing);
    QObject *target() const { return m_target; }
    void setTargetObject(QObject *target);
    QString property() const { return m_property; }
    void setProperty(const QString &property);
    QString properties() const { return m_properties; }
    void setProperties(const QString &properties);
    QQmlListProperty<QObject> targets();
    QQmlListProperty<QObject> exclude();

    QAbstractAnimation *makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *animated) override;

signals:
    void durationChanged(int duration) { emitSignal(&QQuickPropertyAnimation::durationChanged, duration); }
    void fromChanged() { emitSignal(&QQuickPropertyAnimation::fromChanged); }
    void toChanged() { emitSignal(&QQuickPropertyAnimation::toChanged); }
    void easingChanged(const QEasingCurve &easing) { emitSignal(&QQuickPropertyAnimation::easingChanged, easing); }
    void targetChanged() { emitSignal(&QQuickPropertyAnimation::targetChanged); }
    void propertyChanged() { emitSignal(&QQuickPropertyAnimation::propertyChanged); }
    void propertiesChanged(const QString &properties) {
        emitSignal(&QQuickPropertyAnimation::propertiesChanged, properties);
    }

protected:
    // Makes the animation of `property` from `from` to `to`, in the type of the property, as a child of `parent`.
    // The default one interpolates over duration() with easing().
    virtual QAbstractAnimation *makeWriter(const QQmlProperty &property, const QVariant &from, const QVariant &to,
                                           QObject *parent);
    // Whether a change of the property `name` is animated in a transition or a Behavior when no property is named.
    virtual bool animatesByDefault(const QString &name) const;

private:
    QStringList propertyNames() const;
    QList<QObject *> targetObjects() const;

    int m_duration = 250;
    QVariant m_from;
    QVariant m_to;
    QEasingCurve m_easing;
    QPointer<QObject> m_target;
    QString m_property;
    QString m_properties;
    QList<QObject *> m_targets;
    QList<QObject *> m_exclude;
};

class QQuickNumberAnimation : public QQuickPropertyAnimation {
    Q_OBJECT

public:
    explicit QQuickNumberAnimation(QObject *parent = nullptr);
    ~QQuickNumberAnimation() override;
};

class QQuickColorAnimation : public QQuickPropertyAnimation {
    Q_OBJECT

public:
    explicit QQuickColorAnimation(QObject *parent = nullptr);
    ~QQuickColorAnimation() override;
};

// RotationAnimation: a NumberAnimation of angles that can go around either way, or the shortest way.
class QQuickRotationAnimation : public QQuickPropertyAnimation {
    Q_OBJECT
    Q_PROPERTY(RotationDirection direction READ direction WRITE setDirection NOTIFY directionChanged)

public:
    enum RotationDirection { Numerical, Clockwise, Counterclockwise, Shortest };
    Q_ENUM(RotationDirection)

    explicit QQuickRotationAnimation(QObject *parent = nullptr);
    ~QQuickRotationAnimation() override;
    RotationDirection direction() const { return m_direction; }
    void setDirection(RotationDirection direction);

signals:
    void directionChanged() { emitSignal(&QQuickRotationAnimation::directionChanged); }

protected:
    QAbstractAnimation *makeWriter(const QQmlProperty &property, const QVariant &from, const QVariant &to,
                                   QObject *parent) override;
    bool animatesByDefault(const QString &name) const override;

private:
    RotationDirection m_direction = Numerical;
};

namespace QtQuickPrivate {
// The velocities that the animations of SmoothedAnimation and SpringAnimation leave behind when a Behavior replaces
// them, by object and property, so that the next one goes on from the same speed.
using VelocityMemory = std::shared_ptr<QHash<QString, double>>;
} // namespace QtQuickPrivate

// SmoothedAnimation: moves towards the target at up to `velocity` units a second, easing in and out, and carries its
// speed over when the target changes.
class QQuickSmoothedAnimation : public QQuickNumberAnimation {
    Q_OBJECT
    Q_PROPERTY(qreal velocity READ velocity WRITE setVelocity NOTIFY velocityChanged)
    Q_PROPERTY(ReversingMode reversingMode READ reversingMode WRITE setReversingMode NOTIFY reversingModeChanged)
    Q_PROPERTY(
        qreal maximumEasingTime READ maximumEasingTime WRITE setMaximumEasingTime NOTIFY maximumEasingTimeChanged)

public:
    enum ReversingMode { Eased, Immediate, Sync };
    Q_ENUM(ReversingMode)

    explicit QQuickSmoothedAnimation(QObject *parent = nullptr);
    ~QQuickSmoothedAnimation() override;
    qreal velocity() const { return m_velocity; }
    void setVelocity(qreal velocity);
    ReversingMode reversingMode() const { return m_reversingMode; }
    void setReversingMode(ReversingMode mode);
    qreal maximumEasingTime() const { return m_maximumEasingTime; }
    void setMaximumEasingTime(qreal time);

signals:
    void velocityChanged() { emitSignal(&QQuickSmoothedAnimation::velocityChanged); }
    void reversingModeChanged() { emitSignal(&QQuickSmoothedAnimation::reversingModeChanged); }
    void maximumEasingTimeChanged() { emitSignal(&QQuickSmoothedAnimation::maximumEasingTimeChanged); }

protected:
    QAbstractAnimation *makeWriter(const QQmlProperty &property, const QVariant &from, const QVariant &to,
                                   QObject *parent) override;

private:
    qreal m_velocity = 200;
    ReversingMode m_reversingMode = Eased;
    qreal m_maximumEasingTime = -1;
    QtQuickPrivate::VelocityMemory m_memory;
};

// SpringAnimation: follows the target as a damped spring would, or at a fixed speed when spring is 0.
class QQuickSpringAnimation : public QQuickNumberAnimation {
    Q_OBJECT
    Q_PROPERTY(qreal velocity READ velocity WRITE setVelocity NOTIFY velocityChanged)
    Q_PROPERTY(qreal spring READ spring WRITE setSpring NOTIFY springChanged)
    Q_PROPERTY(qreal damping READ damping WRITE setDamping NOTIFY dampingChanged)
    Q_PROPERTY(qreal epsilon READ epsilon WRITE setEpsilon NOTIFY epsilonChanged)
    Q_PROPERTY(qreal modulus READ modulus WRITE setModulus NOTIFY modulusChanged)
    Q_PROPERTY(qreal mass READ mass WRITE setMass NOTIFY massChanged)

public:
    explicit QQuickSpringAnimation(QObject *parent = nullptr);
    ~QQuickSpringAnimation() override;
    qreal velocity() const { return m_velocity; }
    void setVelocity(qreal velocity);
    qreal spring() const { return m_spring; }
    void setSpring(qreal spring);
    qreal damping() const { return m_damping; }
    void setDamping(qreal damping);
    qreal epsilon() const { return m_epsilon; }
    void setEpsilon(qreal epsilon);
    qreal modulus() const { return m_modulus; }
    void setModulus(qreal modulus);
    qreal mass() const { return m_mass; }
    void setMass(qreal mass);

signals:
    void velocityChanged() { emitSignal(&QQuickSpringAnimation::velocityChanged); }
    void springChanged() { emitSignal(&QQuickSpringAnimation::springChanged); }
    void dampingChanged() { emitSignal(&QQuickSpringAnimation::dampingChanged); }
    void epsilonChanged() { emitSignal(&QQuickSpringAnimation::epsilonChanged); }
    void modulusChanged() { emitSignal(&QQuickSpringAnimation::modulusChanged); }
    void massChanged() { emitSignal(&QQuickSpringAnimation::massChanged); }

protected:
    QAbstractAnimation *makeWriter(const QQmlProperty &property, const QVariant &from, const QVariant &to,
                                   QObject *parent) override;

private:
    qreal m_velocity = 0;
    qreal m_spring = 0;
    qreal m_damping = 0;
    qreal m_epsilon = 0.01;
    qreal m_modulus = 0;
    qreal m_mass = 1;
    QtQuickPrivate::VelocityMemory m_memory;
};

// FrameAnimation: calls triggered() once for each frame that the animations are moved, with the time between frames.
class QQuickFrameAnimation : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool paused READ isPaused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(int currentFrame READ currentFrame NOTIFY currentFrameChanged)
    Q_PROPERTY(qreal frameTime READ frameTime NOTIFY frameTimeChanged)
    Q_PROPERTY(qreal smoothFrameTime READ smoothFrameTime NOTIFY smoothFrameTimeChanged)
    Q_PROPERTY(qreal elapsedTime READ elapsedTime NOTIFY elapsedTimeChanged)

public:
    explicit QQuickFrameAnimation(QObject *parent = nullptr);
    ~QQuickFrameAnimation() override;
    bool isRunning() const { return m_running; }
    void setRunning(bool running);
    bool isPaused() const { return m_paused; }
    void setPaused(bool paused);
    int currentFrame() const { return m_frame; }
    qreal frameTime() const { return m_frameTime; }
    qreal smoothFrameTime() const { return m_smoothFrameTime; }
    qreal elapsedTime() const { return m_elapsed; }

    void classBegin() override;
    void componentComplete() override;

    // Called by the ticker with the time of the current frame, in milliseconds since it started.
    void tick(int msecs);

public slots:
    void start();
    void stop();
    void restart();
    void pause();
    void resume();
    void reset();

signals:
    void triggered() { emitSignal(&QQuickFrameAnimation::triggered); }
    void runningChanged() { emitSignal(&QQuickFrameAnimation::runningChanged); }
    void pausedChanged() { emitSignal(&QQuickFrameAnimation::pausedChanged); }
    void currentFrameChanged() { emitSignal(&QQuickFrameAnimation::currentFrameChanged); }
    void frameTimeChanged() { emitSignal(&QQuickFrameAnimation::frameTimeChanged); }
    void smoothFrameTimeChanged() { emitSignal(&QQuickFrameAnimation::smoothFrameTimeChanged); }
    void elapsedTimeChanged() { emitSignal(&QQuickFrameAnimation::elapsedTimeChanged); }

private:
    void startTicker();
    void stopTicker();

    QPointer<QAbstractAnimation> m_ticker;
    int m_lastTick = 0;
    int m_frame = 0;
    qreal m_frameTime = 0;
    qreal m_smoothFrameTime = 0;
    qreal m_elapsed = 0;
    bool m_running = false;
    bool m_paused = false;
    bool m_complete = true;
};

// SequentialAnimation and ParallelAnimation.
class QQuickAnimationGroup : public QQuickAbstractAnimation {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QQuickAbstractAnimation> animations READ animations)
    Q_CLASSINFO("DefaultProperty", "animations")

public:
    explicit QQuickAnimationGroup(bool parallel, QObject *parent = nullptr);
    ~QQuickAnimationGroup() override;
    QQmlListProperty<QQuickAbstractAnimation> animations();
    QAbstractAnimation *makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *animated) override;

private:
    static void append(QQmlListProperty<QQuickAbstractAnimation> *list, QQuickAbstractAnimation *animation);
    static qsizetype count(QQmlListProperty<QQuickAbstractAnimation> *list);
    static QQuickAbstractAnimation *at(QQmlListProperty<QQuickAbstractAnimation> *list, qsizetype index);
    static void clear(QQmlListProperty<QQuickAbstractAnimation> *list);

    bool m_parallel;
    QList<QQuickAbstractAnimation *> m_animations;
};

class QQuickSequentialAnimation : public QQuickAnimationGroup {
    Q_OBJECT

public:
    explicit QQuickSequentialAnimation(QObject *parent = nullptr);
    ~QQuickSequentialAnimation() override;
};

class QQuickParallelAnimation : public QQuickAnimationGroup {
    Q_OBJECT

public:
    explicit QQuickParallelAnimation(QObject *parent = nullptr);
    ~QQuickParallelAnimation() override;
};

// ScriptAction { script: ... }: runs its script when the animation reaches it.
class QQuickScriptAction : public QQuickAbstractAnimation {
    Q_OBJECT
    Q_PROPERTY(QString scriptName READ scriptName WRITE setScriptName NOTIFY scriptNameChanged)

public:
    explicit QQuickScriptAction(QObject *parent = nullptr);
    ~QQuickScriptAction() override;
    QString scriptName() const { return m_scriptName; }
    void setScriptName(const QString &name);
    QAbstractAnimation *makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *animated) override;

signals:
    void scriptNameChanged() { emitSignal(&QQuickScriptAction::scriptNameChanged); }
    void script() { emitSignal(&QQuickScriptAction::script); }

private:
    QString m_scriptName;
};

// PropertyAction: sets a property at once, at its place in the animation.
class QQuickPropertyAction : public QQuickAbstractAnimation {
    Q_OBJECT
    Q_PROPERTY(QObject *target READ target WRITE setTargetObject NOTIFY targetChanged)
    Q_PROPERTY(QString property READ property WRITE setProperty NOTIFY propertyChanged)
    Q_PROPERTY(QString properties READ properties WRITE setProperties NOTIFY propertiesChanged)
    Q_PROPERTY(QVariant value READ value WRITE setValue NOTIFY valueChanged)

public:
    explicit QQuickPropertyAction(QObject *parent = nullptr);
    ~QQuickPropertyAction() override;
    QObject *target() const { return m_target; }
    void setTargetObject(QObject *target);
    QString property() const { return m_property; }
    void setProperty(const QString &property);
    QString properties() const { return m_properties; }
    void setProperties(const QString &properties);
    QVariant value() const { return m_value; }
    void setValue(const QVariant &value);
    QAbstractAnimation *makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *animated) override;

signals:
    void targetChanged() { emitSignal(&QQuickPropertyAction::targetChanged); }
    void propertyChanged() { emitSignal(&QQuickPropertyAction::propertyChanged); }
    void propertiesChanged(const QString &properties) {
        emitSignal(&QQuickPropertyAction::propertiesChanged, properties);
    }
    void valueChanged(const QVariant &value) { emitSignal(&QQuickPropertyAction::valueChanged, value); }

private:
    QPointer<QObject> m_target;
    QString m_property;
    QString m_properties;
    QVariant m_value;
};

// Behavior on x { NumberAnimation {} }: animates the writes that QML makes to a property.
class QQuickBehavior : public QObject, public QtQmlPrivate::PropertyInterceptor, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QQuickAbstractAnimation *animation READ animation WRITE setAnimation NOTIFY animationChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QVariant targetValue READ targetValue NOTIFY targetValueChanged)
    Q_CLASSINFO("DefaultProperty", "animation")

public:
    explicit QQuickBehavior(QObject *parent = nullptr);
    ~QQuickBehavior() override;
    QQuickAbstractAnimation *animation() const { return m_animation; }
    void setAnimation(QQuickAbstractAnimation *animation);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QVariant targetValue() const { return m_targetValue; }

    void setTarget(const QQmlProperty &property) override;
    void intercept(const QVariant &value) override;
    void classBegin() override;
    void componentComplete() override;

signals:
    void animationChanged() { emitSignal(&QQuickBehavior::animationChanged); }
    void enabledChanged() { emitSignal(&QQuickBehavior::enabledChanged); }
    void targetValueChanged() { emitSignal(&QQuickBehavior::targetValueChanged); }

private:
    QQmlProperty m_property;
    QPointer<QQuickAbstractAnimation> m_animation;
    QPointer<QAbstractAnimation> m_running;
    QVariant m_targetValue;
    bool m_enabled = true;
    bool m_complete = true;
};

namespace QtQuickPrivate {
// Converts `value` to the type of `property`, for an animation: "red" for a color, 10 for a real.
QVariant toPropertyType(const QQmlProperty &property, const QVariant &value);
} // namespace QtQuickPrivate
