// MIT License - see LICENSE
#pragma once

#include <QtCore/qabstractanimation.h>
#include <QtCore/qeasingcurve.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQml/qqmlproperty.h>
#include <QtQml/qqmlpropertyvaluesource.h>

#include "qqmlengine_p.h"
#include "qquickstate_p.h"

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
