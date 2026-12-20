// MIT License - see LICENSE
#pragma once

#include <QtCore/qeasingcurve.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQml/qqmlproperty.h>

#include "qquickanimation_p.h"

class QQuickTimeline;

// Keyframe { frame: 50; value: 100 }: the value of a property at a frame.
class QQuickKeyframe : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal frame READ frame WRITE setFrame NOTIFY frameChanged)
    Q_PROPERTY(QVariant value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(QEasingCurve easing READ easing WRITE setEasing NOTIFY easingChanged)

public:
    explicit QQuickKeyframe(QObject *parent = nullptr);
    ~QQuickKeyframe() override;

    qreal frame() const { return m_frame; }
    void setFrame(qreal frame);
    QVariant value() const { return m_value; }
    void setValue(const QVariant &value);
    QEasingCurve easing() const { return m_easing; }
    void setEasing(const QEasingCurve &easing);

signals:
    void frameChanged() { emitSignal(&QQuickKeyframe::frameChanged); }
    void valueChanged() { emitSignal(&QQuickKeyframe::valueChanged); }
    void easingChanged() { emitSignal(&QQuickKeyframe::easingChanged); }

private:
    qreal m_frame = 0;
    QVariant m_value;
    QEasingCurve m_easing;
};

// KeyframeGroup { target: item; property: "x"; Keyframe {...} }: the keyframes of one property.
class QQuickKeyframeGroup : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject *target READ target WRITE setTargetObject NOTIFY targetChanged)
    Q_PROPERTY(QString property READ property WRITE setProperty NOTIFY propertyChanged)
    Q_PROPERTY(QQmlListProperty<QQuickKeyframe> keyframes READ keyframes)
    Q_CLASSINFO("DefaultProperty", "keyframes")

public:
    explicit QQuickKeyframeGroup(QObject *parent = nullptr);
    ~QQuickKeyframeGroup() override;

    QObject *target() const { return m_target; }
    void setTargetObject(QObject *target);
    QString property() const { return m_property; }
    void setProperty(const QString &property);
    QQmlListProperty<QQuickKeyframe> keyframes();

    // The timeline that the group belongs to, told when it is added to one.
    void setTimeline(QQuickTimeline *timeline) { m_timeline = timeline; }
    // Writes the value at `frame` (from `startFrame` on) to the property, after saving its value the first time.
    void apply(qreal frame, qreal startFrame);
    // Writes back the value the property had before the timeline changed it.
    void restore();

signals:
    void targetChanged() { emitSignal(&QQuickKeyframeGroup::targetChanged); }
    void propertyChanged() { emitSignal(&QQuickKeyframeGroup::propertyChanged); }

private:
    static void append(QQmlListProperty<QQuickKeyframe> *list, QQuickKeyframe *keyframe);
    static qsizetype count(QQmlListProperty<QQuickKeyframe> *list);
    static QQuickKeyframe *at(QQmlListProperty<QQuickKeyframe> *list, qsizetype index);
    static void clear(QQmlListProperty<QQuickKeyframe> *list);
    void changed();
    void forget();

    QPointer<QObject> m_target;
    QString m_property;
    QList<QQuickKeyframe *> m_keyframes;
    QPointer<QQuickTimeline> m_timeline;
    QQmlProperty m_written;
    QVariant m_original;
    bool m_saved = false;
};

// TimelineAnimation: a NumberAnimation of the current frame of the timeline that lists it.
class QQuickTimelineAnimation : public QQuickNumberAnimation {
    Q_OBJECT
    Q_PROPERTY(bool pingPong READ pingPong WRITE setPingPong NOTIFY pingPongChanged)

public:
    explicit QQuickTimelineAnimation(QObject *parent = nullptr);
    ~QQuickTimelineAnimation() override;

    bool pingPong() const { return m_pingPong; }
    void setPingPong(bool pingPong);
    void setTimeline(QQuickTimeline *timeline);
    QAbstractAnimation *makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *animated) override;

signals:
    void pingPongChanged() { emitSignal(&QQuickTimelineAnimation::pingPongChanged); }

private:
    QPointer<QQuickTimeline> m_timeline;
    bool m_pingPong = false;
};

// Timeline { startFrame: 0; endFrame: 100; currentFrame: 50; enabled: true; KeyframeGroup {...} }.
class QQuickTimeline : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(qreal startFrame READ startFrame WRITE setStartFrame NOTIFY startFrameChanged)
    Q_PROPERTY(qreal endFrame READ endFrame WRITE setEndFrame NOTIFY endFrameChanged)
    Q_PROPERTY(qreal currentFrame READ currentFrame WRITE setCurrentFrame NOTIFY currentFrameChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QQmlListProperty<QQuickKeyframeGroup> keyframeGroups READ keyframeGroups)
    Q_PROPERTY(QQmlListProperty<QQuickTimelineAnimation> animations READ animations)
    Q_CLASSINFO("DefaultProperty", "keyframeGroups")

public:
    explicit QQuickTimeline(QObject *parent = nullptr);
    ~QQuickTimeline() override;

    qreal startFrame() const { return m_startFrame; }
    void setStartFrame(qreal frame);
    qreal endFrame() const { return m_endFrame; }
    void setEndFrame(qreal frame);
    qreal currentFrame() const { return m_currentFrame; }
    void setCurrentFrame(qreal frame);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QQmlListProperty<QQuickKeyframeGroup> keyframeGroups();
    QQmlListProperty<QQuickTimelineAnimation> animations();

    void classBegin() override;
    void componentComplete() override;
    // Writes the values at the current frame to every property, when the timeline is enabled.
    void update();

signals:
    void startFrameChanged() { emitSignal(&QQuickTimeline::startFrameChanged); }
    void endFrameChanged() { emitSignal(&QQuickTimeline::endFrameChanged); }
    void currentFrameChanged() { emitSignal(&QQuickTimeline::currentFrameChanged); }
    void enabledChanged() { emitSignal(&QQuickTimeline::enabledChanged); }

private:
    static void appendGroup(QQmlListProperty<QQuickKeyframeGroup> *list, QQuickKeyframeGroup *group);
    static qsizetype countGroups(QQmlListProperty<QQuickKeyframeGroup> *list);
    static QQuickKeyframeGroup *groupAt(QQmlListProperty<QQuickKeyframeGroup> *list, qsizetype index);
    static void clearGroups(QQmlListProperty<QQuickKeyframeGroup> *list);
    static void appendAnimation(QQmlListProperty<QQuickTimelineAnimation> *list, QQuickTimelineAnimation *a);
    static qsizetype countAnimations(QQmlListProperty<QQuickTimelineAnimation> *list);
    static QQuickTimelineAnimation *animationAt(QQmlListProperty<QQuickTimelineAnimation> *list, qsizetype index);
    static void clearAnimations(QQmlListProperty<QQuickTimelineAnimation> *list);

    QList<QQuickKeyframeGroup *> m_groups;
    QList<QQuickTimelineAnimation *> m_animations;
    qreal m_startFrame = 0;
    qreal m_endFrame = 0;
    qreal m_currentFrame = 0;
    bool m_enabled = false;
    bool m_complete = true;
};
