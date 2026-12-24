// MIT License - see LICENSE
#include "qquickanimation_p.h"

#include <QtCore/qparallelanimationgroup.h>
#include <QtCore/qpauseanimation.h>
#include <QtCore/qsequentialanimationgroup.h>
#include <QtCore/qvariantanimation.h>
#include <QtGui/qcolor.h>

#include <algorithm>
#include <cmath>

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
        if (QAbstractAnimation *writer = makeWriter(property, QtQuickPrivate::toPropertyType(property, from),
                                                    QtQuickPrivate::toPropertyType(property, to), group))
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
            if (names.isEmpty() && !animatesByDefault(a.property.name()))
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

QAbstractAnimation *QQuickPropertyAnimation::makeWriter(const QQmlProperty &property, const QVariant &from,
                                                        const QVariant &to, QObject *parent) {
    auto *writer = new PropertyWriter(property, parent);
    writer->setDuration(m_duration);
    writer->setEasingCurve(m_easing);
    writer->setStartValue(from);
    writer->setEndValue(to);
    return writer;
}

bool QQuickPropertyAnimation::animatesByDefault(const QString &name) const {
    Q_UNUSED(name)
    return true;
}

QQuickNumberAnimation::QQuickNumberAnimation(QObject *parent) : QQuickPropertyAnimation(parent) {}
QQuickNumberAnimation::~QQuickNumberAnimation() = default;
QQuickColorAnimation::QQuickColorAnimation(QObject *parent) : QQuickPropertyAnimation(parent) {}
QQuickColorAnimation::~QQuickColorAnimation() = default;

// QQuickRotationAnimation

namespace {

// Interpolates an angle from `from` to the angle `end`, which may differ from `to` by whole turns, and writes `to`
// itself at the end.
class RotationWriter : public QVariantAnimation {
public:
    RotationWriter(const QQmlProperty &property, const QVariant &to, QObject *parent)
        : QVariantAnimation(parent), m_property(property), m_to(to) {}

protected:
    void updateCurrentValue(const QVariant &value) override {
        if (state() == QAbstractAnimation::Stopped && currentTime() == 0)
            return;
        if (currentTime() >= duration())
            m_property.write(m_to);
        else
            m_property.write(QtQuickPrivate::toPropertyType(m_property, value));
    }

private:
    QQmlProperty m_property;
    QVariant m_to;
};

} // namespace

QQuickRotationAnimation::QQuickRotationAnimation(QObject *parent) : QQuickPropertyAnimation(parent) {}
QQuickRotationAnimation::~QQuickRotationAnimation() = default;

void QQuickRotationAnimation::setDirection(RotationDirection direction) {
    if (direction == m_direction)
        return;
    m_direction = direction;
    emit directionChanged();
}

bool QQuickRotationAnimation::animatesByDefault(const QString &name) const {
    return name == QLatin1String("rotation") || name == QLatin1String("angle");
}

QAbstractAnimation *QQuickRotationAnimation::makeWriter(const QQmlProperty &property, const QVariant &from,
                                                        const QVariant &to, QObject *parent) {
    const double start = from.toDouble();
    const double target = to.toDouble();
    double diff = std::fmod(target - start, 360.0);
    switch (m_direction) {
    case Numerical:
        diff = target - start;
        break;
    case Clockwise:
        if (diff < 0)
            diff += 360.0;
        break;
    case Counterclockwise:
        if (diff > 0)
            diff -= 360.0;
        break;
    case Shortest:
        if (diff > 180.0)
            diff -= 360.0;
        else if (diff <= -180.0)
            diff += 360.0;
        break;
    }
    auto *writer = new RotationWriter(property, to, parent);
    writer->setDuration(duration());
    writer->setEasingCurve(easing());
    writer->setStartValue(start);
    writer->setEndValue(start + diff);
    return writer;
}

// SmoothedAnimation and SpringAnimation

namespace {

// Moves a number towards a target in steps of simulated time, from the speed that an earlier animation of the same
// property left, and writes the target exactly when it arrives. It has no duration: it stops itself.
class VelocityWriter : public QAbstractAnimation {
public:
    VelocityWriter(const QQmlProperty &property, double from, double to, QtQuickPrivate::VelocityMemory memory,
                   QObject *parent)
        : QAbstractAnimation(parent), m_property(property), m_pos(from), m_to(to), m_memory(std::move(memory)),
          m_key(keyOf(property)) {
        if (m_memory)
            m_vel = m_memory->take(m_key);
    }
    ~VelocityWriter() override {
        if (m_memory && !m_done)
            m_memory->insert(m_key, m_vel);
    }
    int duration() const override { return -1; }

protected:
    // Moves m_pos and m_vel on by dt seconds; returns true once the target is reached.
    virtual bool step(double dt) = 0;
    // Called before the first step, when the motion starts.
    virtual void begin() {}

    void updateCurrentTime(int msecs) override {
        if (m_done)
            return;
        if (!m_begun) {
            m_begun = true;
            m_last = msecs;
            begin();
            if (m_done) {
                finish();
                return;
            }
        }
        // One millisecond at a time keeps a stiff spring stable; a long stall is not caught up beyond a second.
        int steps = std::min(msecs - m_last, 1000);
        m_last = msecs;
        bool arrived = false;
        while (steps-- > 0 && !arrived)
            arrived = step(0.001);
        if (arrived || m_done) {
            finish();
            return;
        }
        write(m_pos);
    }

    void write(double value) { m_property.write(QtQuickPrivate::toPropertyType(m_property, value)); }

    void finish() {
        m_done = true;
        m_vel = 0;
        m_property.write(QtQuickPrivate::toPropertyType(m_property, m_to));
        QMetaObject::invokeMethod(this, &QAbstractAnimation::stop, Qt::QueuedConnection);
    }

    QQmlProperty m_property;
    double m_pos;
    double m_to;
    double m_vel = 0;
    bool m_done = false;

private:
    static QString keyOf(const QQmlProperty &property) {
        return QString::number(reinterpret_cast<quintptr>(property.object()), 16) + QLatin1Char(':') + property.name();
    }

    QtQuickPrivate::VelocityMemory m_memory;
    QString m_key;
    int m_last = 0;
    bool m_begun = false;
};

class SmoothedWriter : public VelocityWriter {
public:
    SmoothedWriter(const QQmlProperty &property, double from, double to, QtQuickPrivate::VelocityMemory memory,
                   double velocity, int durationMs, double easingMs, QQuickSmoothedAnimation::ReversingMode mode,
                   QObject *parent)
        : VelocityWriter(property, from, to, std::move(memory), parent), m_velocity(velocity), m_durationMs(durationMs),
          m_easingMs(easingMs), m_mode(mode) {}

protected:
    void begin() override {
        const double distance = std::fabs(m_to - m_pos);
        const bool reversing = m_vel * (m_to - m_pos) < 0;
        if (reversing && m_mode == QQuickSmoothedAnimation::Sync) {
            m_done = true;
            return;
        }
        if (reversing && m_mode == QQuickSmoothedAnimation::Immediate)
            m_vel = 0;
        // The quickest of the speeds that velocity and duration ask for.
        m_max = m_velocity > 0 ? m_velocity : 0;
        if (m_durationMs > 0)
            m_max = std::max(m_max, distance / (m_durationMs / 1000.0));
        if (m_max <= 0 || distance == 0) {
            m_done = true;
            return;
        }
        // Without a limit, a quarter of the way is spent speeding up and a quarter slowing down.
        const double easing = m_easingMs >= 0 ? m_easingMs / 1000.0 : distance / m_max / 2;
        m_accel = easing > 0 ? m_max / easing : 0;
    }

    bool step(double dt) override {
        const double offset = m_to - m_pos;
        const double distance = std::fabs(offset);
        const double dir = offset > 0 ? 1.0 : -1.0;
        double speed = m_vel * dir; // towards the target
        if (m_accel <= 0) {
            speed = m_max;
        } else if (speed < 0) {
            speed += m_accel * dt; // still moving away: turn round
        } else {
            speed = std::min({m_max, speed + m_accel * dt, std::sqrt(2 * m_accel * distance)});
        }
        const double move = speed * dt;
        if (move >= distance && speed >= 0)
            return true;
        m_pos += dir * move;
        m_vel = dir * speed;
        return false;
    }

private:
    double m_velocity;
    int m_durationMs;
    double m_easingMs;
    QQuickSmoothedAnimation::ReversingMode m_mode;
    double m_max = 0;
    double m_accel = 0;
};

class SpringWriter : public VelocityWriter {
public:
    SpringWriter(const QQmlProperty &property, double from, double to, QtQuickPrivate::VelocityMemory memory,
                 double velocity, double spring, double damping, double epsilon, double modulus, double mass,
                 QObject *parent)
        : VelocityWriter(property, from, to, std::move(memory), parent), m_maxVelocity(velocity), m_spring(spring),
          m_damping(damping), m_epsilon(std::max(epsilon, 1e-6)), m_modulus(modulus), m_mass(mass > 0 ? mass : 1) {}

protected:
    void begin() override {
        if (m_modulus > 0) {
            // The shortest way round: the target is moved by whole moduli to within half a modulus.
            double diff = std::fmod(m_to - m_pos, m_modulus);
            if (diff > m_modulus / 2)
                diff -= m_modulus;
            else if (diff < -m_modulus / 2)
                diff += m_modulus;
            m_finalTo = m_to;
            m_to = m_pos + diff;
        }
        if (m_spring <= 0 && m_maxVelocity <= 0)
            m_done = true;
    }

    bool step(double dt) override {
        const double offset = m_to - m_pos;
        if (m_spring > 0) {
            // A spring of stiffness spring * 100 and damping damping * 25 per unit of mass.
            const double accel = (m_spring * 100.0 * offset - m_damping * 25.0 * m_vel) / m_mass;
            m_vel += accel * dt;
            if (m_maxVelocity > 0)
                m_vel = std::clamp(m_vel, -m_maxVelocity, m_maxVelocity);
            m_pos += m_vel * dt;
            return std::fabs(m_to - m_pos) < m_epsilon && std::fabs(m_vel) < m_epsilon * 10;
        }
        const double move = m_maxVelocity * dt;
        if (move >= std::fabs(offset))
            return true;
        m_vel = offset > 0 ? m_maxVelocity : -m_maxVelocity;
        m_pos += offset > 0 ? move : -move;
        return false;
    }

    void updateCurrentTime(int msecs) override {
        VelocityWriter::updateCurrentTime(msecs);
        if (m_modulus > 0 && !m_done)
            write(wrapped(m_pos));
        if (m_modulus > 0 && m_done)
            m_property.write(QtQuickPrivate::toPropertyType(m_property, wrapped(m_finalTo)));
    }

private:
    double wrapped(double value) const {
        const double r = std::fmod(value, m_modulus);
        return r < 0 ? r + m_modulus : r;
    }

    double m_maxVelocity;
    double m_spring;
    double m_damping;
    double m_epsilon;
    double m_modulus;
    double m_mass;
    double m_finalTo = 0;
};

} // namespace

QQuickSmoothedAnimation::QQuickSmoothedAnimation(QObject *parent)
    : QQuickNumberAnimation(parent), m_memory(std::make_shared<QHash<QString, double>>()) {
    setDuration(-1);
}
QQuickSmoothedAnimation::~QQuickSmoothedAnimation() = default;

void QQuickSmoothedAnimation::setVelocity(qreal velocity) {
    if (velocity == m_velocity)
        return;
    m_velocity = velocity;
    emit velocityChanged();
}

void QQuickSmoothedAnimation::setReversingMode(ReversingMode mode) {
    if (mode == m_reversingMode)
        return;
    m_reversingMode = mode;
    emit reversingModeChanged();
}

void QQuickSmoothedAnimation::setMaximumEasingTime(qreal time) {
    if (time == m_maximumEasingTime)
        return;
    m_maximumEasingTime = time;
    emit maximumEasingTimeChanged();
}

QAbstractAnimation *QQuickSmoothedAnimation::makeWriter(const QQmlProperty &property, const QVariant &from,
                                                        const QVariant &to, QObject *parent) {
    return new SmoothedWriter(property, from.toDouble(), to.toDouble(), m_memory, m_velocity, duration(),
                              m_maximumEasingTime, m_reversingMode, parent);
}

QQuickSpringAnimation::QQuickSpringAnimation(QObject *parent)
    : QQuickNumberAnimation(parent), m_memory(std::make_shared<QHash<QString, double>>()) {}
QQuickSpringAnimation::~QQuickSpringAnimation() = default;

#define NT_SPRING_SETTER(Setter, member, signal)                                                                       \
    void QQuickSpringAnimation::Setter(qreal value) {                                                                  \
        if (value == member)                                                                                           \
            return;                                                                                                    \
        member = value;                                                                                                \
        emit signal();                                                                                                 \
    }
NT_SPRING_SETTER(setVelocity, m_velocity, velocityChanged)
NT_SPRING_SETTER(setSpring, m_spring, springChanged)
NT_SPRING_SETTER(setDamping, m_damping, dampingChanged)
NT_SPRING_SETTER(setEpsilon, m_epsilon, epsilonChanged)
NT_SPRING_SETTER(setModulus, m_modulus, modulusChanged)
NT_SPRING_SETTER(setMass, m_mass, massChanged)
#undef NT_SPRING_SETTER

QAbstractAnimation *QQuickSpringAnimation::makeWriter(const QQmlProperty &property, const QVariant &from,
                                                      const QVariant &to, QObject *parent) {
    return new SpringWriter(property, from.toDouble(), to.toDouble(), m_memory, m_velocity, m_spring, m_damping,
                            m_epsilon, m_modulus, m_mass, parent);
}

// QQuickFrameAnimation

namespace {

// An animation without end that tells its frame animation the time of each frame.
class FrameTicker : public QAbstractAnimation {
public:
    explicit FrameTicker(QQuickFrameAnimation *owner) : QAbstractAnimation(owner), m_owner(owner) {}
    int duration() const override { return -1; }

protected:
    void updateCurrentTime(int msecs) override { m_owner->tick(msecs); }

private:
    QQuickFrameAnimation *m_owner;
};

} // namespace

QQuickFrameAnimation::QQuickFrameAnimation(QObject *parent) : QObject(parent) {}
QQuickFrameAnimation::~QQuickFrameAnimation() = default;

void QQuickFrameAnimation::classBegin() { m_complete = false; }

void QQuickFrameAnimation::componentComplete() {
    m_complete = true;
    if (m_running)
        startTicker();
}

void QQuickFrameAnimation::setRunning(bool running) {
    if (running == m_running)
        return;
    m_running = running;
    if (m_complete) {
        if (running)
            startTicker();
        else
            stopTicker();
    }
    emit runningChanged();
}

void QQuickFrameAnimation::setPaused(bool paused) {
    if (paused == m_paused)
        return;
    m_paused = paused;
    if (m_ticker) {
        if (paused)
            m_ticker->pause();
        else
            m_ticker->resume();
    }
    emit pausedChanged();
}

void QQuickFrameAnimation::startTicker() {
    delete m_ticker.data();
    auto *ticker = new FrameTicker(this);
    m_ticker = ticker;
    m_lastTick = 0;
    ticker->start();
    if (m_paused)
        ticker->pause();
}

void QQuickFrameAnimation::stopTicker() { delete m_ticker.data(); }

void QQuickFrameAnimation::tick(int msecs) {
    if (msecs == 0 || msecs == m_lastTick)
        return; // the first moment is not a frame
    m_frameTime = (msecs - m_lastTick) / 1000.0;
    m_lastTick = msecs;
    // Each frame counts for a tenth, so that one slow frame does not move the smoothed time much.
    m_smoothFrameTime = m_frame == 0 ? m_frameTime : 0.9 * m_smoothFrameTime + 0.1 * m_frameTime;
    m_elapsed += m_frameTime;
    ++m_frame;
    emit frameTimeChanged();
    emit smoothFrameTimeChanged();
    emit elapsedTimeChanged();
    emit currentFrameChanged();
    emit triggered();
}

void QQuickFrameAnimation::start() { setRunning(true); }
void QQuickFrameAnimation::stop() {
    setRunning(false);
    setPaused(false);
}
void QQuickFrameAnimation::restart() {
    stop();
    reset();
    start();
}
void QQuickFrameAnimation::pause() { setPaused(true); }
void QQuickFrameAnimation::resume() { setPaused(false); }

void QQuickFrameAnimation::reset() {
    const bool changed = m_frame != 0 || m_elapsed != 0;
    m_frame = 0;
    m_elapsed = 0;
    m_frameTime = 0;
    m_smoothFrameTime = 0;
    if (m_ticker && m_ticker->state() != QAbstractAnimation::Stopped)
        startTicker();
    if (changed) {
        emit currentFrameChanged();
        emit elapsedTimeChanged();
        emit frameTimeChanged();
        emit smoothFrameTimeChanged();
    }
}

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
