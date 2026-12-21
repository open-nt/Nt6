// MIT License - see LICENSE
#include "qquickanimation_p.h"

#include <QtCore/qparallelanimationgroup.h>
#include <QtCore/qpauseanimation.h>
#include <QtCore/qsequentialanimationgroup.h>
#include <QtCore/qvariantanimation.h>
#include <QtGui/qcolor.h>

#include <algorithm>

namespace {

// Animates one property, written through QQmlProperty so that a Behavior does not take the writes.
class PropertyWriter : public QVariantAnimation {
public:
    PropertyWriter(const QQmlProperty &property, QObject *parent) : QVariantAnimation(parent), m_property(property) {}

protected:
    void updateCurrentValue(const QVariant &value) override {
        if (state() != QAbstractAnimation::Stopped || currentTime() > 0)
            m_property.write(value);
    }

private:
    QQmlProperty m_property;
};

// Calls a function once, at its place in a sequence.
class ActionAnimation : public QAbstractAnimation {
public:
    ActionAnimation(std::function<void()> action, QObject *parent)
        : QAbstractAnimation(parent), m_action(std::move(action)) {}
    int duration() const override { return 0; }

protected:
    void updateCurrentTime(int) override {}
    void updateState(QAbstractAnimation::State newState, QAbstractAnimation::State oldState) override {
        if (newState == QAbstractAnimation::Running && oldState == QAbstractAnimation::Stopped && m_action)
            m_action();
    }

private:
    std::function<void()> m_action;
};

QStringList splitNames(const QString &names) {
    QStringList out;
    for (const QString &n : names.split(u','))
        if (!n.trimmed().isEmpty())
            out.append(n.trimmed());
    return out;
}

void appendObject(QQmlListProperty<QObject> *list, QObject *o) {
    static_cast<QList<QObject *> *>(list->data)->append(o);
}
qsizetype countObjects(QQmlListProperty<QObject> *list) { return static_cast<QList<QObject *> *>(list->data)->size(); }
QObject *objectAt(QQmlListProperty<QObject> *list, qsizetype i) {
    return static_cast<QList<QObject *> *>(list->data)->value(i);
}
void clearObjects(QQmlListProperty<QObject> *list) { static_cast<QList<QObject *> *>(list->data)->clear(); }

} // namespace

QVariant QtQuickPrivate::toPropertyType(const QQmlProperty &property, const QVariant &value) {
    const QMetaType type = property.propertyMetaType();
    if (!value.isValid() || !type.isValid() || type.id() == QMetaType::QVariant || value.metaType() == type)
        return value;
    if (type.id() == QMetaType::QColor && value.metaType().id() == QMetaType::QString)
        return QVariant::fromValue(QColor(value.toString()));
    if (value.metaType().id() == QMetaType::QVariantMap) {
        // Qt.point(), Qt.size() and Qt.rect() reach C++ as maps of their fields.
        const QVariantMap m = value.toMap();
        const auto f = [&m](const char *name) { return m.value(QLatin1String(name)).toDouble(); };
        switch (type.id()) {
        case QMetaType::QPointF:
            return QPointF(f("x"), f("y"));
        case QMetaType::QPoint:
            return QPointF(f("x"), f("y")).toPoint();
        case QMetaType::QSizeF:
            return QSizeF(f("width"), f("height"));
        case QMetaType::QSize:
            return QSizeF(f("width"), f("height")).toSize();
        case QMetaType::QRectF:
            return QRectF(f("x"), f("y"), f("width"), f("height"));
        case QMetaType::QRect:
            return QRectF(f("x"), f("y"), f("width"), f("height")).toRect();
        default:
            break;
        }
    }
    QVariant v = value;
    if (v.convert(type))
        return v;
    return value;
}

QQuickEasingEnums::QQuickEasingEnums(QObject *parent) : QObject(parent) {}
QQuickEasingEnums::~QQuickEasingEnums() = default;

// QQuickAbstractAnimation

QQuickAbstractAnimation::QQuickAbstractAnimation(QObject *parent) : QObject(parent) {}

QQuickAbstractAnimation::~QQuickAbstractAnimation() { delete m_animation.data(); }

void QQuickAbstractAnimation::setRunning(bool running) {
    if (running == m_running && (running || !m_animation))
        return;
    if (!m_complete) {
        m_startOnComplete = running;
        if (m_running != running) {
            m_running = running;
            emit runningChanged(running);
        }
        return;
    }
    if (running)
        start();
    else
        stop();
}

void QQuickAbstractAnimation::setPaused(bool paused) {
    if (paused == m_paused)
        return;
    m_paused = paused;
    if (m_animation) {
        if (paused)
            m_animation->pause();
        else
            m_animation->resume();
    }
    emit pausedChanged(paused);
}

void QQuickAbstractAnimation::setAlwaysRunToEnd(bool a) {
    if (a == m_alwaysRunToEnd)
        return;
    m_alwaysRunToEnd = a;
    emit alwaysRunToEndChanged(a);
}

void QQuickAbstractAnimation::setLoops(int loops) {
    if (loops < 0)
        loops = Infinite;
    if (loops == m_loops)
        return;
    m_loops = loops;
    emit loopCountChanged(loops);
}

void QQuickAbstractAnimation::setTarget(const QQmlProperty &property) {
    // "NumberAnimation on x" runs when it is made, unless "running" says otherwise.
    m_defaultProperty = property;
    if (!m_complete && !m_running) {
        m_running = true;
        m_startOnComplete = true;
    }
}

void QQuickAbstractAnimation::classBegin() { m_complete = false; }

void QQuickAbstractAnimation::componentComplete() {
    m_complete = true;
    if (m_startOnComplete && !m_group) {
        m_running = false;
        start();
    }
}

void QQuickAbstractAnimation::start() {
    if (m_group)
        return;
    delete m_animation.data();
    m_animation = makeAnimation(nullptr, nullptr);
    if (!m_animation)
        return;
    m_animation->setParent(this);
    m_animation->setLoopCount(m_loops == Infinite ? -1 : m_loops);
    connect(m_animation.data(), &QAbstractAnimation::finished, this, &QQuickAbstractAnimation::animationStopped);
    if (!m_running) {
        m_running = true;
        emit runningChanged(true);
    }
    emit started();
    m_animation->start();
    if (m_paused)
        m_animation->pause();
}

void QQuickAbstractAnimation::stop() {
    if (!m_running)
        return;
    if (m_animation) {
        QAbstractAnimation *animation = m_animation.data();
        disconnect(animation, &QAbstractAnimation::finished, this, &QQuickAbstractAnimation::animationStopped);
        if (m_alwaysRunToEnd)
            animation->setCurrentTime(animation->totalDuration() < 0 ? animation->duration()
                                                                     : animation->totalDuration());
        animation->stop();
    }
    m_running = false;
    emit runningChanged(false);
    emit stopped();
}

void QQuickAbstractAnimation::animationStopped() {
    if (!m_running)
        return;
    m_running = false;
    emit runningChanged(false);
    emit stopped();
    emit finished();
}

void QQuickAbstractAnimation::pause() { setPaused(true); }
void QQuickAbstractAnimation::resume() { setPaused(false); }

void QQuickAbstractAnimation::restart() {
    stop();
    start();
}

void QQuickAbstractAnimation::complete() {
    if (!m_running || !m_animation)
        return;
    const int total = m_animation->totalDuration();
    m_animation->setCurrentTime(total < 0 ? m_animation->duration() : total);
    if (m_running)
        animationStopped();
}

// QQuickPauseAnimation

QQuickPauseAnimation::QQuickPauseAnimation(QObject *parent) : QQuickAbstractAnimation(parent) {}
QQuickPauseAnimation::~QQuickPauseAnimation() = default;

void QQuickPauseAnimation::setDuration(int duration) {
    if (duration == m_duration)
        return;
    m_duration = duration;
    emit durationChanged(duration);
}

QAbstractAnimation *QQuickPauseAnimation::makeAnimation(const QList<QQuickStateAction> *, QSet<qsizetype> *) {
    return new QPauseAnimation(m_duration);
}

// QQuickPropertyAnimation

QQuickPropertyAnimation::QQuickPropertyAnimation(QObject *parent) : QQuickAbstractAnimation(parent) {}
QQuickPropertyAnimation::~QQuickPropertyAnimation() = default;

void QQuickPropertyAnimation::setDuration(int duration) {
    if (duration == m_duration)
        return;
    m_duration = duration;
    emit durationChanged(duration);
}

void QQuickPropertyAnimation::setFrom(const QVariant &from) {
    m_from = from;
    emit fromChanged();
}

void QQuickPropertyAnimation::setTo(const QVariant &to) {
    m_to = to;
    emit toChanged();
}

void QQuickPropertyAnimation::setEasing(const QEasingCurve &easing) {
    m_easing = easing;
    emit easingChanged(easing);
}

void QQuickPropertyAnimation::setTargetObject(QObject *target) {
    if (target == m_target)
        return;
    m_target = target;
    emit targetChanged();
}

void QQuickPropertyAnimation::setProperty(const QString &property) {
    if (property == m_property)
        return;
    m_property = property;
    emit propertyChanged();
}

void QQuickPropertyAnimation::setProperties(const QString &properties) {
    if (properties == m_properties)
        return;
    m_properties = properties;
    emit propertiesChanged(properties);
}

QQmlListProperty<QObject> QQuickPropertyAnimation::targets() {
    return QQmlListProperty<QObject>(this, &m_targets, appendObject, countObjects, objectAt, clearObjects);
}

QQmlListProperty<QObject> QQuickPropertyAnimation::exclude() {
    return QQmlListProperty<QObject>(this, &m_exclude, appendObject, countObjects, objectAt, clearObjects);
}

QStringList QQuickPropertyAnimation::propertyNames() const {
    QStringList names = splitNames(m_properties);
    if (!m_property.isEmpty() && !names.contains(m_property))
        names.append(m_property);
    return names;
}

QList<QObject *> QQuickPropertyAnimation::targetObjects() const {
    QList<QObject *> objects = m_targets;
    if (m_target && !objects.contains(m_target.data()))
        objects.append(m_target.data());
    return objects;
}

QAbstractAnimation *QQuickPropertyAnimation::makeAnimation(const QList<QQuickStateAction> *actions,
                                                           QSet<qsizetype> *animated) {
    auto *group = new QParallelAnimationGroup;
    auto add = [this, group](const QQmlProperty &property, const QVariant &from, const QVariant &to) {
        auto *writer = new PropertyWriter(property, group);
        writer->setDuration(m_duration);
        writer->setEasingCurve(m_easing);
        writer->setStartValue(QtQuickPrivate::toPropertyType(property, from));
        writer->setEndValue(QtQuickPrivate::toPropertyType(property, to));
        group->addAnimation(writer);
    };
    const QStringList names = propertyNames();
    const QList<QObject *> objects = targetObjects();
    if (actions) {
        // In a transition or a Behavior: the changes that this animation names, or all when it names none.
        for (qsizetype i = 0; i < actions->size(); ++i) {
            const QQuickStateAction &a = actions->at(i);
            if (!a.property.isProperty() || (animated && animated->contains(i)))
                continue;
            if (!names.isEmpty() && !names.contains(a.property.name()))
                continue;
            if (!objects.isEmpty() && !objects.contains(a.property.object()))
                continue;
            if (m_exclude.contains(a.property.object()))
                continue;
            if (animated)
                animated->insert(i);
            add(a.property, m_from.isValid() ? m_from : a.fromValue, m_to.isValid() ? m_to : a.toValue);
        }
        return group;
    }
    QList<QQmlProperty> properties;
    if (objects.isEmpty() && names.isEmpty() && defaultProperty().isValid()) {
        properties.append(defaultProperty());
    } else {
        const QList<QObject *> targets =
            objects.isEmpty() && defaultProperty().isValid() ? QList<QObject *>{defaultProperty().object()} : objects;
        const QStringList props =
            names.isEmpty() && defaultProperty().isValid() ? QStringList{defaultProperty().name()} : names;
        for (QObject *o : targets)
            for (const QString &n : props) {
                const QQmlProperty p(o, n);
                if (p.isProperty())
                    properties.append(p);
            }
    }
    for (const QQmlProperty &p : properties)
        add(p, m_from.isValid() ? m_from : p.read(), m_to);
    return group;
}

QQuickNumberAnimation::QQuickNumberAnimation(QObject *parent) : QQuickPropertyAnimation(parent) {}
QQuickNumberAnimation::~QQuickNumberAnimation() = default;
QQuickColorAnimation::QQuickColorAnimation(QObject *parent) : QQuickPropertyAnimation(parent) {}
QQuickColorAnimation::~QQuickColorAnimation() = default;

// QQuickAnimationGroup

QQuickAnimationGroup::QQuickAnimationGroup(bool parallel, QObject *parent)
    : QQuickAbstractAnimation(parent), m_parallel(parallel) {}
QQuickAnimationGroup::~QQuickAnimationGroup() = default;

void QQuickAnimationGroup::append(QQmlListProperty<QQuickAbstractAnimation> *list, QQuickAbstractAnimation *animation) {
    auto *group = static_cast<QQuickAnimationGroup *>(list->object);
    if (!animation)
        return;
    animation->setInGroup(true);
    group->m_animations.append(animation);
}

qsizetype QQuickAnimationGroup::count(QQmlListProperty<QQuickAbstractAnimation> *list) {
    return static_cast<QQuickAnimationGroup *>(list->object)->m_animations.size();
}

QQuickAbstractAnimation *QQuickAnimationGroup::at(QQmlListProperty<QQuickAbstractAnimation> *list, qsizetype index) {
    return static_cast<QQuickAnimationGroup *>(list->object)->m_animations.value(index);
}

void QQuickAnimationGroup::clear(QQmlListProperty<QQuickAbstractAnimation> *list) {
    static_cast<QQuickAnimationGroup *>(list->object)->m_animations.clear();
}

QQmlListProperty<QQuickAbstractAnimation> QQuickAnimationGroup::animations() {
    return QQmlListProperty<QQuickAbstractAnimation>(this, nullptr, append, count, at, clear);
}

QAbstractAnimation *QQuickAnimationGroup::makeAnimation(const QList<QQuickStateAction> *actions,
                                                        QSet<qsizetype> *animated) {
    QAnimationGroup *group = m_parallel ? static_cast<QAnimationGroup *>(new QParallelAnimationGroup)
                                        : static_cast<QAnimationGroup *>(new QSequentialAnimationGroup);
    // The animations of a group that runs on its own animate the property it is set on.
    if (!actions && defaultProperty().isValid())
        for (QQuickAbstractAnimation *a : m_animations)
            if (a && !a->defaultProperty().isValid())
                a->setDefaultProperty(defaultProperty());
    for (QQuickAbstractAnimation *a : m_animations) {
        if (!a)
            continue;
        if (QAbstractAnimation *child = a->makeAnimation(actions, animated))
            group->addAnimation(child);
    }
    return group;
}

QQuickSequentialAnimation::QQuickSequentialAnimation(QObject *parent) : QQuickAnimationGroup(false, parent) {}
QQuickSequentialAnimation::~QQuickSequentialAnimation() = default;
QQuickParallelAnimation::QQuickParallelAnimation(QObject *parent) : QQuickAnimationGroup(true, parent) {}
QQuickParallelAnimation::~QQuickParallelAnimation() = default;

// QQuickScriptAction

QQuickScriptAction::QQuickScriptAction(QObject *parent) : QQuickAbstractAnimation(parent) {}
QQuickScriptAction::~QQuickScriptAction() = default;

void QQuickScriptAction::setScriptName(const QString &name) {
    if (name == m_scriptName)
        return;
    m_scriptName = name;
    emit scriptNameChanged();
}

QAbstractAnimation *QQuickScriptAction::makeAnimation(const QList<QQuickStateAction> *actions, QSet<qsizetype> *) {
    QPointer<QQuickScriptAction> self(this);
    std::function<void()> run = [self] {
        if (self)
            emit self->script();
    };
    if (actions && !m_scriptName.isEmpty()) {
        // A StateChangeScript of the state, run here in place of when the state changes.
        for (const QQuickStateAction &a : *actions)
            if (a.apply && a.toValue.toString() == m_scriptName)
                run = a.apply;
    }
    return new ActionAnimation(run, nullptr);
}

// QQuickPropertyAction

QQuickPropertyAction::QQuickPropertyAction(QObject *parent) : QQuickAbstractAnimation(parent) {}
QQuickPropertyAction::~QQuickPropertyAction() = default;

void QQuickPropertyAction::setTargetObject(QObject *target) {
    if (target == m_target)
        return;
    m_target = target;
    emit targetChanged();
}

void QQuickPropertyAction::setProperty(const QString &property) {
    if (property == m_property)
        return;
    m_property = property;
    emit propertyChanged();
}

void QQuickPropertyAction::setProperties(const QString &properties) {
    if (properties == m_properties)
        return;
    m_properties = properties;
    emit propertiesChanged(properties);
}

void QQuickPropertyAction::setValue(const QVariant &value) {
    m_value = value;
    emit valueChanged(value);
}

QAbstractAnimation *QQuickPropertyAction::makeAnimation(const QList<QQuickStateAction> *actions,
                                                        QSet<qsizetype> *animated) {
    QStringList names = splitNames(m_properties);
    if (!m_property.isEmpty())
        names.append(m_property);
    QList<QPair<QQmlProperty, QVariant>> writes;
    if (actions) {
        for (qsizetype i = 0; i < actions->size(); ++i) {
            const QQuickStateAction &a = actions->at(i);
            if (!a.property.isProperty() || (animated && animated->contains(i)) || !names.contains(a.property.name()))
                continue;
            if (m_target && a.property.object() != m_target)
                continue;
            if (animated)
                animated->insert(i);
            writes.append({a.property, m_value.isValid() ? m_value : a.toValue});
        }
    } else {
        QObject *target = m_target ? m_target.data() : defaultProperty().object();
        if (names.isEmpty() && defaultProperty().isValid())
            names.append(defaultProperty().name());
        for (const QString &n : names) {
            const QQmlProperty p(target, n);
            if (p.isProperty())
                writes.append({p, m_value});
        }
    }
    return new ActionAnimation(
        [writes] {
            for (const auto &w : writes)
                w.first.write(QtQuickPrivate::toPropertyType(w.first, w.second));
        },
        nullptr);
}

// QQuickBehavior

QQuickBehavior::QQuickBehavior(QObject *parent) : QObject(parent) {}

QQuickBehavior::~QQuickBehavior() { delete m_running.data(); }

void QQuickBehavior::setAnimation(QQuickAbstractAnimation *animation) {
    if (animation == m_animation)
        return;
    m_animation = animation;
    if (animation)
        animation->setInGroup(true);
    emit animationChanged();
}

void QQuickBehavior::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

void QQuickBehavior::setTarget(const QQmlProperty &property) { m_property = property; }

void QQuickBehavior::classBegin() { m_complete = false; }

void QQuickBehavior::componentComplete() { m_complete = true; }

void QQuickBehavior::intercept(const QVariant &value) {
    const QVariant to = QtQuickPrivate::toPropertyType(m_property, value);
    if (m_targetValue != to) {
        m_targetValue = to;
        emit targetValueChanged();
    }
    delete m_running.data();
    const QVariant from = m_property.read();
    // The first values, and writes while disabled, are not animated.
    if (!m_complete || !m_enabled || !m_animation || from == to) {
        m_property.write(to);
        return;
    }
    QQuickStateAction action;
    action.property = m_property;
    action.fromValue = from;
    action.toValue = to;
    const QList<QQuickStateAction> actions{action};
    QSet<qsizetype> animated;
    QAbstractAnimation *animation = m_animation->makeAnimation(&actions, &animated);
    if (!animation || animated.isEmpty()) {
        delete animation;
        m_property.write(to);
        return;
    }
    animation->setParent(this);
    m_running = animation;
    const QQmlProperty property = m_property;
    connect(animation, &QAbstractAnimation::finished, this, [property, to] { property.write(to); });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

#include "moc_qquickanimation_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
