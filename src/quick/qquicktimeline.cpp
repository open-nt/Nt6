// MIT License - see LICENSE
// QtQuick.Timeline: keyframe animation driven by a frame number. A Timeline holds KeyframeGroups, each the
// keyframes of one property; setting currentFrame writes the value at that frame to every property.
#include "qquicktimeline_p.h"

#include <QtCore/qabstractanimation.h>
#include <QtCore/qvariantanimation.h>
#include <QtGui/qcolor.h>
#include <QtQml/qqml.h>

#include <algorithm>

namespace {

// Gives the interpolation of QVariantAnimation (numbers, points, sizes, rectangles and lines) to the timeline.
class Interpolator : public QVariantAnimation {
public:
    using QVariantAnimation::interpolated;
};

QVariant interpolate(const QVariant &from, const QVariant &to, qreal progress) {
    if (from.typeId() == QMetaType::QColor && to.typeId() == QMetaType::QColor) {
        const QColor a = from.value<QColor>(), b = to.value<QColor>();
        const auto mix = [progress](qreal x, qreal y) { return x + (y - x) * progress; };
        return QVariant::fromValue(QColor::fromRgbF(mix(a.redF(), b.redF()), mix(a.greenF(), b.greenF()),
                                                    mix(a.blueF(), b.blueF()), mix(a.alphaF(), b.alphaF())));
    }
    const Interpolator interpolator;
    return interpolator.interpolated(from, to, progress);
}

// Runs the current frame of a timeline from one frame to another, and back again for a ping-pong.
class FrameAnimation : public QAbstractAnimation {
public:
    FrameAnimation(QQuickTimeline *timeline, qreal from, qreal to, int duration, const QEasingCurve &easing,
                   bool pingPong)
        : m_timeline(timeline), m_from(from), m_to(to), m_duration(std::max(duration, 0)), m_easing(easing),
          m_pingPong(pingPong) {}
    int duration() const override { return m_pingPong ? 2 * m_duration : m_duration; }

protected:
    void updateCurrentTime(int time) override {
        if (!m_timeline)
            return;
        qreal progress = m_duration > 0 ? static_cast<qreal>(time) / m_duration : 1.0;
        if (progress > 1.0)
            progress = m_pingPong ? 2.0 - progress : 1.0;
        progress = std::clamp(progress, 0.0, 1.0);
        m_timeline->setCurrentFrame(m_from + (m_to - m_from) * m_easing.valueForProgress(progress));
    }

private:
    QPointer<QQuickTimeline> m_timeline;
    qreal m_from;
    qreal m_to;
    int m_duration;
    QEasingCurve m_easing;
    bool m_pingPong;
};

} // namespace

// QQuickKeyframe

QQuickKeyframe::QQuickKeyframe(QObject *parent) : QObject(parent) {}
QQuickKeyframe::~QQuickKeyframe() = default;

void QQuickKeyframe::setFrame(qreal frame) {
    if (frame == m_frame)
        return;
    m_frame = frame;
    emit frameChanged();
}

void QQuickKeyframe::setValue(const QVariant &value) {
    // An empty value equals 0 or "": compare the types too.
    if (value.metaType() == m_value.metaType() && value == m_value)
        return;
    m_value = value;
    emit valueChanged();
}

void QQuickKeyframe::setEasing(const QEasingCurve &easing) {
    if (easing == m_easing)
        return;
    m_easing = easing;
    emit easingChanged();
}

// QQuickKeyframeGroup

QQuickKeyframeGroup::QQuickKeyframeGroup(QObject *parent) : QObject(parent) {}
QQuickKeyframeGroup::~QQuickKeyframeGroup() = default;

void QQuickKeyframeGroup::setTargetObject(QObject *target) {
    if (target == m_target)
        return;
    forget();
    m_target = target;
    emit targetChanged();
    changed();
}

void QQuickKeyframeGroup::setProperty(const QString &property) {
    if (property == m_property)
        return;
    forget();
    m_property = property;
    emit propertyChanged();
    changed();
}

QQmlListProperty<QQuickKeyframe> QQuickKeyframeGroup::keyframes() {
    return QQmlListProperty<QQuickKeyframe>(this, nullptr, append, count, at, clear);
}

void QQuickKeyframeGroup::append(QQmlListProperty<QQuickKeyframe> *list, QQuickKeyframe *keyframe) {
    auto *group = static_cast<QQuickKeyframeGroup *>(list->object);
    if (!keyframe)
        return;
    group->m_keyframes.append(keyframe);
    const auto changed = [group] { group->changed(); };
    QObject::connect(keyframe, &QQuickKeyframe::frameChanged, group, changed);
    QObject::connect(keyframe, &QQuickKeyframe::valueChanged, group, changed);
    QObject::connect(keyframe, &QQuickKeyframe::easingChanged, group, changed);
    group->changed();
}

qsizetype QQuickKeyframeGroup::count(QQmlListProperty<QQuickKeyframe> *list) {
    return static_cast<QQuickKeyframeGroup *>(list->object)->m_keyframes.size();
}

QQuickKeyframe *QQuickKeyframeGroup::at(QQmlListProperty<QQuickKeyframe> *list, qsizetype index) {
    return static_cast<QQuickKeyframeGroup *>(list->object)->m_keyframes.value(index);
}

void QQuickKeyframeGroup::clear(QQmlListProperty<QQuickKeyframe> *list) {
    auto *group = static_cast<QQuickKeyframeGroup *>(list->object);
    for (QQuickKeyframe *keyframe : group->m_keyframes)
        QObject::disconnect(keyframe, nullptr, group, nullptr);
    group->m_keyframes.clear();
    group->changed();
}

void QQuickKeyframeGroup::changed() {
    if (m_timeline)
        m_timeline->update();
}

void QQuickKeyframeGroup::forget() {
    restore();
    m_saved = false;
    m_original = QVariant();
    m_written = QQmlProperty();
}

void QQuickKeyframeGroup::apply(qreal frame, qreal startFrame) {
    if (!m_target || m_property.isEmpty() || m_keyframes.isEmpty())
        return;
    const QQmlProperty property(m_target, m_property);
    if (!property.isValid())
        return;
    if (!m_saved) {
        m_original = property.read();
        m_written = property;
        m_saved = true;
    }
    QList<QQuickKeyframe *> keys = m_keyframes;
    std::stable_sort(keys.begin(), keys.end(),
                     [](const QQuickKeyframe *a, const QQuickKeyframe *b) { return a->frame() < b->frame(); });
    QVariant value;
    if (frame >= keys.last()->frame()) {
        value = QtQuickPrivate::toPropertyType(property, keys.last()->value());
    } else {
        // The keyframe after the frame, and the one before it: the property's own value at the start frame.
        const auto next = std::find_if(keys.cbegin(), keys.cend(),
                                       [frame](const QQuickKeyframe *k) { return k->frame() > frame; });
        const QQuickKeyframe *to = *next;
        const bool first = next == keys.cbegin();
        const qreal fromFrame = first ? startFrame : (*(next - 1))->frame();
        const QVariant fromValue = first ? m_original : (*(next - 1))->value();
        const qreal span = to->frame() - fromFrame;
        const qreal progress = span > 0 ? std::clamp((frame - fromFrame) / span, 0.0, 1.0) : 1.0;
        value = interpolate(QtQuickPrivate::toPropertyType(property, fromValue),
                            QtQuickPrivate::toPropertyType(property, to->value()),
                            to->easing().valueForProgress(progress));
    }
    property.write(value);
}

void QQuickKeyframeGroup::restore() {
    if (m_saved && m_written.isValid())
        m_written.write(m_original);
    m_saved = false;
}

// QQuickTimelineAnimation

QQuickTimelineAnimation::QQuickTimelineAnimation(QObject *parent) : QQuickNumberAnimation(parent) {}
QQuickTimelineAnimation::~QQuickTimelineAnimation() = default;

void QQuickTimelineAnimation::setPingPong(bool pingPong) {
    if (pingPong == m_pingPong)
        return;
    m_pingPong = pingPong;
    emit pingPongChanged();
}

void QQuickTimelineAnimation::setTimeline(QQuickTimeline *timeline) {
    m_timeline = timeline;
    setTargetObject(timeline);
    setProperty(QStringLiteral("currentFrame"));
}

QAbstractAnimation *QQuickTimelineAnimation::makeAnimation(const QList<QQuickStateAction> *actions,
                                                           QSet<qsizetype> *animated) {
    if (!m_timeline || actions)
        return QQuickNumberAnimation::makeAnimation(actions, animated);
    const qreal from = this->from().isValid() ? this->from().toDouble() : m_timeline->startFrame();
    const qreal to = this->to().isValid() ? this->to().toDouble() : m_timeline->endFrame();
    return new FrameAnimation(m_timeline, from, to, duration(), easing(), m_pingPong);
}

// QQuickTimeline

QQuickTimeline::QQuickTimeline(QObject *parent) : QObject(parent) {}
QQuickTimeline::~QQuickTimeline() = default;

void QQuickTimeline::setStartFrame(qreal frame) {
    if (frame == m_startFrame)
        return;
    m_startFrame = frame;
    emit startFrameChanged();
    update();
}

void QQuickTimeline::setEndFrame(qreal frame) {
    if (frame == m_endFrame)
        return;
    m_endFrame = frame;
    emit endFrameChanged();
}

void QQuickTimeline::setCurrentFrame(qreal frame) {
    if (frame == m_currentFrame)
        return;
    m_currentFrame = frame;
    emit currentFrameChanged();
    update();
}

void QQuickTimeline::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    if (!enabled && m_complete) {
        for (QQuickKeyframeGroup *group : m_groups)
            group->restore();
    }
    emit enabledChanged();
    update();
}

QQmlListProperty<QQuickKeyframeGroup> QQuickTimeline::keyframeGroups() {
    return QQmlListProperty<QQuickKeyframeGroup>(this, nullptr, appendGroup, countGroups, groupAt, clearGroups);
}

QQmlListProperty<QQuickTimelineAnimation> QQuickTimeline::animations() {
    return QQmlListProperty<QQuickTimelineAnimation>(this, nullptr, appendAnimation, countAnimations, animationAt,
                                                     clearAnimations);
}

void QQuickTimeline::appendGroup(QQmlListProperty<QQuickKeyframeGroup> *list, QQuickKeyframeGroup *group) {
    auto *timeline = static_cast<QQuickTimeline *>(list->object);
    if (!group)
        return;
    timeline->m_groups.append(group);
    group->setTimeline(timeline);
    timeline->update();
}

qsizetype QQuickTimeline::countGroups(QQmlListProperty<QQuickKeyframeGroup> *list) {
    return static_cast<QQuickTimeline *>(list->object)->m_groups.size();
}

QQuickKeyframeGroup *QQuickTimeline::groupAt(QQmlListProperty<QQuickKeyframeGroup> *list, qsizetype index) {
    return static_cast<QQuickTimeline *>(list->object)->m_groups.value(index);
}

void QQuickTimeline::clearGroups(QQmlListProperty<QQuickKeyframeGroup> *list) {
    auto *timeline = static_cast<QQuickTimeline *>(list->object);
    for (QQuickKeyframeGroup *group : timeline->m_groups) {
        group->restore();
        group->setTimeline(nullptr);
    }
    timeline->m_groups.clear();
}

void QQuickTimeline::appendAnimation(QQmlListProperty<QQuickTimelineAnimation> *list, QQuickTimelineAnimation *a) {
    auto *timeline = static_cast<QQuickTimeline *>(list->object);
    if (!a)
        return;
    timeline->m_animations.append(a);
    a->setTimeline(timeline);
}

qsizetype QQuickTimeline::countAnimations(QQmlListProperty<QQuickTimelineAnimation> *list) {
    return static_cast<QQuickTimeline *>(list->object)->m_animations.size();
}

QQuickTimelineAnimation *QQuickTimeline::animationAt(QQmlListProperty<QQuickTimelineAnimation> *list,
                                                     qsizetype index) {
    return static_cast<QQuickTimeline *>(list->object)->m_animations.value(index);
}

void QQuickTimeline::clearAnimations(QQmlListProperty<QQuickTimelineAnimation> *list) {
    auto *timeline = static_cast<QQuickTimeline *>(list->object);
    for (QQuickTimelineAnimation *a : timeline->m_animations)
        a->setTimeline(nullptr);
    timeline->m_animations.clear();
}

void QQuickTimeline::classBegin() { m_complete = false; }

void QQuickTimeline::componentComplete() {
    m_complete = true;
    update();
}

void QQuickTimeline::update() {
    if (!m_complete || !m_enabled)
        return;
    for (QQuickKeyframeGroup *group : m_groups)
        group->apply(m_currentFrame, m_startFrame);
}

// Registers the QtQuick.Timeline module with every QML engine.
namespace {

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                const char *uri = "QtQuick.Timeline";
                qmlRegisterModule(uri, 6, 9);
                for (int major : {1, 6}) {
                    qmlRegisterType<QQuickTimeline>(uri, major, 0, "Timeline");
                    qmlRegisterType<QQuickKeyframeGroup>(uri, major, 0, "KeyframeGroup");
                    qmlRegisterType<QQuickKeyframe>(uri, major, 0, "Keyframe");
                    qmlRegisterType<QQuickTimelineAnimation>(uri, major, 0, "TimelineAnimation");
                }
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_timeline_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_timeline_qml_types = 1;        // NOLINT(readability-identifier-naming)

#include "moc_qquicktimeline_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
