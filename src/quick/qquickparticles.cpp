// MIT License - see LICENSE
#include "qquickparticles_p.h"

#include <QtCore/qmetaobject.h>

#include <algorithm>
#include <cmath>

using QtQuickPrivate::ParticleData;

namespace {

constexpr double kStep = 0.02;    // the longest step of the simulation, in seconds
constexpr double kMaxSteps = 250; // a longer gap is taken in longer steps

double degreesToRadians(double degrees) { return degrees * M_PI / 180.0; }

double spread(QRandomGenerator *random, double variation) {
    return variation != 0 ? random->bounded(-variation, variation) : 0.0;
}

// The linear part of a transform: how it maps vectors.
QTransform linearPart(const QTransform &t) { return QTransform(t.m11(), t.m12(), t.m21(), t.m22(), 0, 0); }

QQuickParticleSystem *systemOfParent(QObject *object) {
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        if (auto *system = qobject_cast<QQuickParticleSystem *>(item->parentItem()))
            return system;
    }
    for (QObject *parent = object ? object->parent() : nullptr; parent; parent = parent->parent()) {
        if (auto *system = qobject_cast<QQuickParticleSystem *>(parent))
            return system;
        if (auto *group = qobject_cast<QQuickParticleGroup *>(parent)) {
            if (group->system())
                return group->system();
            continue;
        }
        break;
    }
    return nullptr;
}

} // namespace

// --- Particle data -------------------------------------------------------------------------------------------------

namespace QtQuickPrivate {

double ParticleData::size(double now) const {
    const double f = std::isfinite(lifeSpan) ? qBound(0.0, lifeFraction(now), 1.0) : 0.0;
    return double(startSize) + double(endSize - startSize) * f;
}

void ParticleData::rebase(double now) {
    const double nx = posX(now);
    const double ny = posY(now);
    vx = velX(now);
    vy = velY(now);
    x = nx;
    y = ny;
    tr = now;
}

double entryFactor(double lifeFraction) {
    const double in = std::min(lifeFraction * 10.0, 1.0);
    const double out = 1.0 - qBound(0.0, (lifeFraction - 0.75) * 4.0, 1.0);
    return std::max(0.0, in * out);
}

QTransform itemTransform(const QQuickItem *from, const QQuickItem *to) {
    if (!from || !to || from == to)
        return QTransform();
    const QPointF o = from->mapToItem(to, QPointF(0, 0));
    const QPointF ex = from->mapToItem(to, QPointF(1, 0)) - o;
    const QPointF ey = from->mapToItem(to, QPointF(0, 1)) - o;
    return QTransform(ex.x(), ex.y(), ey.x(), ey.y(), o.x(), o.y());
}

} // namespace QtQuickPrivate

// --- The JavaScript particle ---------------------------------------------------------------------------------------

QQuickParticleHandle::QQuickParticleHandle(QQuickParticleSystem *system) : QObject(system), m_system(system) {}

QQuickParticleHandle::~QQuickParticleHandle() = default;

double QQuickParticleHandle::now() const { return m_system ? m_system->time() : 0; }

#define NT_HANDLE_GET(name, expr)                                                                                   \
    qreal QQuickParticleHandle::name() const { return m_data ? qreal(expr) : 0; }

NT_HANDLE_GET(initialX, m_data->ix)
NT_HANDLE_GET(initialVX, m_data->ivx)
NT_HANDLE_GET(initialAX, m_data->iax)
NT_HANDLE_GET(initialY, m_data->iy)
NT_HANDLE_GET(initialVY, m_data->ivy)
NT_HANDLE_GET(initialAY, m_data->iay)
NT_HANDLE_GET(x, m_data->posX(now()))
NT_HANDLE_GET(vx, m_data->velX(now()))
NT_HANDLE_GET(ax, m_data->ax)
NT_HANDLE_GET(y, m_data->posY(now()))
NT_HANDLE_GET(vy, m_data->velY(now()))
NT_HANDLE_GET(ay, m_data->ay)
NT_HANDLE_GET(t, m_data->t)
NT_HANDLE_GET(lifeSpan, m_data->lifeSpan)
NT_HANDLE_GET(lifeLeft, m_data->t + m_data->lifeSpan - now())
NT_HANDLE_GET(startSize, m_data->startSize)
NT_HANDLE_GET(endSize, m_data->endSize)
NT_HANDLE_GET(currentSize, m_data->size(now()))
NT_HANDLE_GET(rotation, m_data->rotation)
NT_HANDLE_GET(rotationVelocity, m_data->rotationVelocity)
NT_HANDLE_GET(red, m_data->red)
NT_HANDLE_GET(green, m_data->green)
NT_HANDLE_GET(blue, m_data->blue)
NT_HANDLE_GET(alpha, m_data->alpha)
NT_HANDLE_GET(xDeformationVectorX, m_data->xVectorX)
NT_HANDLE_GET(xDeformationVectorY, m_data->xVectorY)
NT_HANDLE_GET(yDeformationVectorX, m_data->yVectorX)
NT_HANDLE_GET(yDeformationVectorY, m_data->yVectorY)

#undef NT_HANDLE_GET

bool QQuickParticleHandle::autoRotate() const { return m_data && m_data->autoRotate; }

QString QQuickParticleHandle::group() const { return m_data && m_system ? m_system->groupName(m_data->group) : QString(); }

// The initial values move the whole path by the change.
void QQuickParticleHandle::setInitialX(qreal value) {
    if (!m_data)
        return;
    m_data->x += value - m_data->ix;
    m_data->ix = value;
    touch();
}

void QQuickParticleHandle::setInitialY(qreal value) {
    if (!m_data)
        return;
    m_data->y += value - m_data->iy;
    m_data->iy = value;
    touch();
}

void QQuickParticleHandle::setInitialVX(qreal value) {
    if (!m_data)
        return;
    m_data->vx += value - m_data->ivx;
    m_data->ivx = value;
    touch();
}

void QQuickParticleHandle::setInitialVY(qreal value) {
    if (!m_data)
        return;
    m_data->vy += value - m_data->ivy;
    m_data->ivy = value;
    touch();
}

void QQuickParticleHandle::setInitialAX(qreal value) {
    if (!m_data)
        return;
    m_data->rebase(now());
    m_data->ax += value - m_data->iax;
    m_data->iax = value;
    touch();
}

void QQuickParticleHandle::setInitialAY(qreal value) {
    if (!m_data)
        return;
    m_data->rebase(now());
    m_data->ay += value - m_data->iay;
    m_data->iay = value;
    touch();
}

#define NT_HANDLE_MOTION(Setter, field)                                                                             \
    void QQuickParticleHandle::Setter(qreal value) {                                                                \
        if (!m_data)                                                                                                \
            return;                                                                                                 \
        m_data->rebase(now());                                                                                      \
        m_data->field = value;                                                                                      \
        touch();                                                                                                    \
    }

NT_HANDLE_MOTION(setX, x)
NT_HANDLE_MOTION(setY, y)
NT_HANDLE_MOTION(setVx, vx)
NT_HANDLE_MOTION(setVy, vy)
NT_HANDLE_MOTION(setAx, ax)
NT_HANDLE_MOTION(setAy, ay)

#undef NT_HANDLE_MOTION

#define NT_HANDLE_SET(Setter, field, Type)                                                                          \
    void QQuickParticleHandle::Setter(Type value) {                                                                 \
        if (!m_data)                                                                                                \
            return;                                                                                                 \
        m_data->field = static_cast<decltype(m_data->field)>(value);                                                \
        touch();                                                                                                    \
    }

NT_HANDLE_SET(setT, t, qreal)
NT_HANDLE_SET(setLifeSpan, lifeSpan, qreal)
NT_HANDLE_SET(setStartSize, startSize, qreal)
NT_HANDLE_SET(setEndSize, endSize, qreal)
NT_HANDLE_SET(setRotation, rotation, qreal)
NT_HANDLE_SET(setRotationVelocity, rotationVelocity, qreal)
NT_HANDLE_SET(setAutoRotate, autoRotate, bool)
NT_HANDLE_SET(setRed, red, qreal)
NT_HANDLE_SET(setGreen, green, qreal)
NT_HANDLE_SET(setBlue, blue, qreal)
NT_HANDLE_SET(setAlpha, alpha, qreal)

#undef NT_HANDLE_SET

#define NT_HANDLE_VECTOR(Setter, field)                                                                             \
    void QQuickParticleHandle::Setter(qreal value) {                                                                \
        if (!m_data)                                                                                                \
            return;                                                                                                 \
        m_data->field = float(value);                                                                               \
        m_data->deformed = true;                                                                                    \
        touch();                                                                                                    \
    }

NT_HANDLE_VECTOR(setXDeformationVectorX, xVectorX)
NT_HANDLE_VECTOR(setXDeformationVectorY, xVectorY)
NT_HANDLE_VECTOR(setYDeformationVectorX, yVectorX)
NT_HANDLE_VECTOR(setYDeformationVectorY, yVectorY)

#undef NT_HANDLE_VECTOR

void QQuickParticleHandle::discard() {
    if (!m_data || !m_system)
        return;
    m_system->kill(*m_data);
    touch();
}

// --- Directions ----------------------------------------------------------------------------------------------------

QQuickDirection::QQuickDirection(QObject *parent) : QObject(parent) {}

QQuickDirection::~QQuickDirection() = default;

#define NT_SIMPLE_SETTER(Class, Setter, Type, member, signal)                                                       \
    void Class::Setter(Type value) {                                                                                \
        if (member == value)                                                                                        \
            return;                                                                                                 \
        member = value;                                                                                             \
        emit signal(value);                                                                                         \
    }

QQuickPointDirection::QQuickPointDirection(QObject *parent) : QQuickDirection(parent) {}

QQuickPointDirection::~QQuickPointDirection() = default;

NT_SIMPLE_SETTER(QQuickPointDirection, setX, qreal, m_x, xChanged)
NT_SIMPLE_SETTER(QQuickPointDirection, setY, qreal, m_y, yChanged)
NT_SIMPLE_SETTER(QQuickPointDirection, setXVariation, qreal, m_xVariation, xVariationChanged)
NT_SIMPLE_SETTER(QQuickPointDirection, setYVariation, qreal, m_yVariation, yVariationChanged)

QPointF QQuickPointDirection::sample(const QPointF &, QQuickItem *, QQuickParticleSystem *system) {
    QRandomGenerator *random = system->random();
    return QPointF(m_x + spread(random, m_xVariation), m_y + spread(random, m_yVariation));
}

QQuickAngleDirection::QQuickAngleDirection(QObject *parent) : QQuickDirection(parent) {}

QQuickAngleDirection::~QQuickAngleDirection() = default;

NT_SIMPLE_SETTER(QQuickAngleDirection, setAngle, qreal, m_angle, angleChanged)
NT_SIMPLE_SETTER(QQuickAngleDirection, setMagnitude, qreal, m_magnitude, magnitudeChanged)
NT_SIMPLE_SETTER(QQuickAngleDirection, setAngleVariation, qreal, m_angleVariation, angleVariationChanged)
NT_SIMPLE_SETTER(QQuickAngleDirection, setMagnitudeVariation, qreal, m_magnitudeVariation, magnitudeVariationChanged)

QPointF QQuickAngleDirection::sample(const QPointF &, QQuickItem *, QQuickParticleSystem *system) {
    QRandomGenerator *random = system->random();
    const double angle = degreesToRadians(m_angle + spread(random, m_angleVariation));
    const double magnitude = m_magnitude + spread(random, m_magnitudeVariation);
    return QPointF(std::cos(angle) * magnitude, std::sin(angle) * magnitude);
}

QQuickTargetDirection::QQuickTargetDirection(QObject *parent) : QQuickDirection(parent) {}

QQuickTargetDirection::~QQuickTargetDirection() = default;

NT_SIMPLE_SETTER(QQuickTargetDirection, setTargetX, qreal, m_targetX, targetXChanged)
NT_SIMPLE_SETTER(QQuickTargetDirection, setTargetY, qreal, m_targetY, targetYChanged)
NT_SIMPLE_SETTER(QQuickTargetDirection, setTargetVariation, qreal, m_targetVariation, targetVariationChanged)
NT_SIMPLE_SETTER(QQuickTargetDirection, setProportionalMagnitude, bool, m_proportional, proprotionalMagnitudeChanged)
NT_SIMPLE_SETTER(QQuickTargetDirection, setMagnitude, qreal, m_magnitude, magnitudeChanged)
NT_SIMPLE_SETTER(QQuickTargetDirection, setMagnitudeVariation, qreal, m_magnitudeVariation,
                 magnitudeVariationChanged)

void QQuickTargetDirection::setTargetItem(QQuickItem *item) {
    if (m_targetItem == item)
        return;
    m_targetItem = item;
    emit targetItemChanged(item);
}

QPointF QQuickTargetDirection::sample(const QPointF &position, QQuickItem *emitter, QQuickParticleSystem *system) {
    QRandomGenerator *random = system->random();
    QPointF target(m_targetX, m_targetY);
    if (m_targetItem && emitter)
        target = m_targetItem->mapToItem(emitter, QPointF(m_targetItem->width() / 2, m_targetItem->height() / 2));
    target += QPointF(spread(random, m_targetVariation), spread(random, m_targetVariation));
    const QPointF d = target - position;
    const double magnitude = m_magnitude + spread(random, m_magnitudeVariation);
    if (m_proportional)
        return d * magnitude;
    const double length = std::hypot(d.x(), d.y());
    return length > 0 ? d * (magnitude / length) : QPointF();
}

QQuickCumulativeDirection::QQuickCumulativeDirection(QObject *parent) : QQuickDirection(parent) {}

QQuickCumulativeDirection::~QQuickCumulativeDirection() = default;

QQmlListProperty<QQuickDirection> QQuickCumulativeDirection::directions() {
    return QQmlListProperty<QQuickDirection>(this, &m_directions);
}

QPointF QQuickCumulativeDirection::sample(const QPointF &position, QQuickItem *emitter,
                                          QQuickParticleSystem *system) {
    QPointF sum;
    for (QQuickDirection *direction : std::as_const(m_directions)) {
        if (direction)
            sum += direction->sample(position, emitter, system);
    }
    return sum;
}

// --- Shapes --------------------------------------------------------------------------------------------------------

QQuickParticleExtruder::QQuickParticleExtruder(QObject *parent) : QObject(parent) {}

QQuickParticleExtruder::~QQuickParticleExtruder() = default;

QPointF QQuickParticleExtruder::extrude(const QRectF &rect, QRandomGenerator *random) {
    return QPointF(rect.x() + random->generateDouble() * rect.width(),
                   rect.y() + random->generateDouble() * rect.height());
}

bool QQuickParticleExtruder::contains(const QRectF &rect, const QPointF &point) {
    return point.x() >= rect.left() && point.x() <= rect.right() && point.y() >= rect.top() &&
           point.y() <= rect.bottom();
}

QQuickEllipseExtruder::QQuickEllipseExtruder(QObject *parent) : QQuickParticleExtruder(parent) {}

QQuickEllipseExtruder::~QQuickEllipseExtruder() = default;

NT_SIMPLE_SETTER(QQuickEllipseExtruder, setFill, bool, m_fill, fillChanged)

QPointF QQuickEllipseExtruder::extrude(const QRectF &rect, QRandomGenerator *random) {
    const double angle = random->generateDouble() * 2 * M_PI;
    const double r = m_fill ? std::sqrt(random->generateDouble()) : 1.0;
    return QPointF(rect.center().x() + std::cos(angle) * r * rect.width() / 2,
                   rect.center().y() + std::sin(angle) * r * rect.height() / 2);
}

bool QQuickEllipseExtruder::contains(const QRectF &rect, const QPointF &point) {
    if (rect.width() <= 0 || rect.height() <= 0)
        return false;
    const double dx = (point.x() - rect.center().x()) / (rect.width() / 2);
    const double dy = (point.y() - rect.center().y()) / (rect.height() / 2);
    return dx * dx + dy * dy <= 1.0;
}

QQuickLineExtruder::QQuickLineExtruder(QObject *parent) : QQuickParticleExtruder(parent) {}

QQuickLineExtruder::~QQuickLineExtruder() = default;

NT_SIMPLE_SETTER(QQuickLineExtruder, setMirrored, bool, m_mirrored, mirroredChanged)

QPointF QQuickLineExtruder::extrude(const QRectF &rect, QRandomGenerator *random) {
    const double t = random->generateDouble();
    if (m_mirrored)
        return QPointF(rect.left() + t * rect.width(), rect.bottom() - t * rect.height());
    return QPointF(rect.left() + t * rect.width(), rect.top() + t * rect.height());
}

QQuickMaskExtruder::QQuickMaskExtruder(QObject *parent) : QQuickParticleExtruder(parent) {}

QQuickMaskExtruder::~QQuickMaskExtruder() = default;

void QQuickMaskExtruder::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    m_loaded = false;
    emit sourceChanged(source);
}

void QQuickMaskExtruder::ensureMask() {
    if (m_loaded)
        return;
    m_loaded = true;
    m_mask = QtQuickPrivate::loadSharedImage(m_source);
    m_points.clear();
    for (int y = 0; y < m_mask.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(m_mask.constScanLine(y));
        for (int x = 0; x < m_mask.width(); ++x) {
            if (qAlpha(line[x]) > 0)
                m_points.emplace_back(x, y);
        }
    }
}

QPointF QQuickMaskExtruder::extrude(const QRectF &rect, QRandomGenerator *random) {
    ensureMask();
    if (m_points.empty())
        return rect.center();
    const QPoint p = m_points[random->bounded(quint32(m_points.size()))];
    return QPointF(rect.x() + (p.x() + random->generateDouble()) * rect.width() / m_mask.width(),
                   rect.y() + (p.y() + random->generateDouble()) * rect.height() / m_mask.height());
}

bool QQuickMaskExtruder::contains(const QRectF &rect, const QPointF &point) {
    ensureMask();
    if (m_mask.isNull() || rect.width() <= 0 || rect.height() <= 0)
        return false;
    const int x = int(std::floor((point.x() - rect.x()) * m_mask.width() / rect.width()));
    const int y = int(std::floor((point.y() - rect.y()) * m_mask.height() / rect.height()));
    if (x < 0 || y < 0 || x >= m_mask.width() || y >= m_mask.height())
        return false;
    return qAlpha(m_mask.pixel(x, y)) > 0;
}

// --- ParticleSystem ------------------------------------------------------------------------------------------------

QQuickParticleSystem::QQuickParticleSystem(QQuickItem *parent)
    : QQuickItem(parent), m_clock([this](qint64 msecs) { advanceTo(msecs); }),
      m_random(QRandomGenerator::global()->generate()) {}

QQuickParticleSystem::~QQuickParticleSystem() {
    m_clock.stop();
    // setSystem(nullptr) unregisters from these lists, so walk copies of them.
    const QList<QQuickParticleEmitter *> ownEmitters = m_emitters;
    for (QQuickParticleEmitter *emitter : ownEmitters)
        emitter->setSystem(nullptr);
    const QList<QQuickParticlePainter *> ownPainters = m_painters;
    for (QQuickParticlePainter *painter : ownPainters)
        painter->setSystem(nullptr);
    const QList<QQuickParticleAffector *> ownAffectors = m_affectors;
    for (QQuickParticleAffector *affector : ownAffectors)
        affector->setSystem(nullptr);
    const QList<QQuickParticleGroup *> ownGroups = m_groups;
    for (QQuickParticleGroup *group : ownGroups)
        group->setSystem(nullptr);
}

void QQuickParticleSystem::componentComplete() {
    QQuickItem::componentComplete();
    if (m_running) {
        m_clock.start();
        m_clock.setPaused(m_paused);
    }
}

void QQuickParticleSystem::setRunning(bool running) {
    if (m_running == running)
        return;
    m_running = running;
    if (isComponentComplete()) {
        if (running) {
            if (m_needsReset)
                reset();
            m_needsReset = false;
            m_time = 0;
            m_started = false;
            m_clock.start();
            m_clock.setPaused(m_paused);
        } else {
            m_clock.stop();
            m_needsReset = true;
        }
    }
    emit runningChanged(running);
}

void QQuickParticleSystem::setPaused(bool paused) {
    if (m_paused == paused)
        return;
    m_paused = paused;
    m_clock.setPaused(paused);
    emit pausedChanged(paused);
}

void QQuickParticleSystem::restart() {
    setRunning(false);
    setRunning(true);
}

void QQuickParticleSystem::reset() {
    for (ParticleData &p : m_particles) {
        if (!p.dead)
            kill(p);
    }
    m_particles.clear();
    for (QQuickParticleEmitter *emitter : std::as_const(m_emitters))
        emitter->reset();
    for (QQuickParticleAffector *affector : std::as_const(m_affectors))
        affector->reset();
    for (QQuickParticlePainter *painter : std::as_const(m_painters)) {
        painter->reset();
        painter->sync();
    }
    updateEmpty();
}

void QQuickParticleSystem::registerEmitter(QQuickParticleEmitter *emitter) {
    if (!m_emitters.contains(emitter))
        m_emitters.append(emitter);
}

void QQuickParticleSystem::unregisterEmitter(QQuickParticleEmitter *emitter) {
    m_emitters.removeAll(emitter);
    for (ParticleData &p : m_particles) {
        if (p.emitter == emitter)
            p.emitter = nullptr;
    }
}

void QQuickParticleSystem::registerPainter(QQuickParticlePainter *painter) {
    if (!m_painters.contains(painter))
        m_painters.append(painter);
}

void QQuickParticleSystem::unregisterPainter(QQuickParticlePainter *painter) { m_painters.removeAll(painter); }

void QQuickParticleSystem::registerAffector(QQuickParticleAffector *affector) {
    if (m_affectors.contains(affector))
        return;
    m_affectors.append(affector);
    // Each affector gets a bit of a particle's mask for once: true; past 64 the bits are shared.
    affector->setOnceIndex(int((m_affectors.size() - 1) % 64));
}

void QQuickParticleSystem::unregisterAffector(QQuickParticleAffector *affector) { m_affectors.removeAll(affector); }

void QQuickParticleSystem::registerGroup(QQuickParticleGroup *group) {
    if (!m_groups.contains(group))
        m_groups.append(group);
    groupIndex(group->name());
}

void QQuickParticleSystem::unregisterGroup(QQuickParticleGroup *group) { m_groups.removeAll(group); }

QQuickParticleGroup *QQuickParticleSystem::groupObject(int index) const {
    const QString name = m_groupNames.value(index);
    for (QQuickParticleGroup *group : m_groups) {
        if (group->name() == name)
            return group;
    }
    return nullptr;
}

int QQuickParticleSystem::groupIndex(const QString &name) {
    const qsizetype index = m_groupNames.indexOf(name);
    if (index >= 0)
        return int(index);
    m_groupNames.append(name);
    return int(m_groupNames.size() - 1);
}

QList<int> QQuickParticleSystem::groupIndexes(const QStringList &names) {
    QList<int> indexes;
    for (const QString &name : names)
        indexes.append(groupIndex(name));
    return indexes;
}

ParticleData *QQuickParticleSystem::findParticle(quint64 id) {
    for (ParticleData &p : m_particles) {
        if (p.id == id)
            return &p;
    }
    return nullptr;
}

qsizetype QQuickParticleSystem::aliveCount() const {
    return std::count_if(m_particles.begin(), m_particles.end(), [](const ParticleData &p) { return !p.dead; });
}

ParticleData &QQuickParticleSystem::newParticle(QQuickParticleEmitter *emitter, int group, double birth) {
    ParticleData &p = m_particles.emplace_back();
    p.id = m_nextId++;
    p.group = group;
    p.emitter = emitter;
    p.t = birth;
    p.tr = birth;
    p.spriteStart = birth;
    return p;
}

void QQuickParticleSystem::initializeParticle(ParticleData &particle) {
    if (QQuickParticleGroup *group = groupObject(particle.group))
        particle.groupDeadline = m_time + group->sampleDuration(&m_random);
    for (QQuickParticlePainter *painter : std::as_const(m_painters)) {
        if (painter->paintsGroup(particle.group))
            painter->initialize(particle);
    }
}

void QQuickParticleSystem::moveToGroup(ParticleData &particle, int group, double now) {
    const int old = particle.group;
    if (old == group)
        return;
    particle.group = group;
    if (particle.groupGoal == group)
        particle.groupGoal = -1;
    QQuickParticleGroup *object = groupObject(group);
    particle.groupDeadline =
        object ? now + object->sampleDuration(&m_random) : std::numeric_limits<double>::infinity();
    for (QQuickParticlePainter *painter : std::as_const(m_painters)) {
        const bool before = painter->paintsGroup(old);
        if (before && !painter->paintsGroup(group))
            painter->particleDied(particle);
        else if (!before && painter->paintsGroup(group))
            painter->initialize(particle);
    }
}

void QQuickParticleSystem::kill(ParticleData &particle) {
    if (particle.dead)
        return;
    particle.dead = true;
    for (QQuickParticlePainter *painter : std::as_const(m_painters)) {
        if (painter->paintsGroup(particle.group))
            painter->particleDied(particle);
    }
}

QVariantList QQuickParticleSystem::handles(const std::vector<ParticleData *> &particles) {
    QVariantList list;
    list.reserve(qsizetype(particles.size()));
    for (ParticleData *p : particles) {
        if (m_handlesUsed == m_handles.size())
            m_handles.append(new QQuickParticleHandle(this));
        QQuickParticleHandle *handle = m_handles.at(m_handlesUsed++);
        handle->bind(p);
        handle->clearTouched();
        list.append(QVariant::fromValue(static_cast<QObject *>(handle)));
    }
    return list;
}

void QQuickParticleSystem::releaseHandles() {
    for (qsizetype i = 0; i < m_handlesUsed; ++i)
        m_handles.at(i)->bind(nullptr);
    m_handlesUsed = 0;
}

void QQuickParticleSystem::advanceTo(qint64 msecs) {
    const double target = double(msecs) / 1000.0;
    if (!m_started) {
        m_started = true;
        step(m_time, m_time);
    }
    if (target > m_time) {
        const double stepLength = std::max(kStep, (target - m_time) / kMaxSteps);
        while (m_time < target) {
            const double from = m_time;
            const double to = std::min(target, from + stepLength);
            step(from, to);
        }
    }
    reapDead();
    updateEmpty();
    for (QQuickParticlePainter *painter : std::as_const(m_painters))
        painter->sync();
    releaseHandles();
}

void QQuickParticleSystem::step(double from, double to) {
    m_time = to;
    // An emitter that is removed while it emits is not visited again.
    const QList<QQuickParticleEmitter *> ownEmitters = m_emitters;
    for (QQuickParticleEmitter *emitter : ownEmitters) {
        if (m_emitters.contains(emitter))
            emitter->emitBetween(from, to);
    }
    transitionGroups(to);
    for (ParticleData &p : m_particles) {
        if (!p.dead && to >= p.t + p.lifeSpan)
            kill(p);
    }
    const QList<QQuickParticleAffector *> ownAffectors = m_affectors;
    for (QQuickParticleAffector *affector : ownAffectors) {
        if (m_affectors.contains(affector))
            affector->affectSystem(to, to - from);
    }
}

void QQuickParticleSystem::transitionGroups(double now) {
    for (ParticleData &p : m_particles) {
        if (p.dead || p.groupDeadline > now)
            continue;
        const double when = p.groupDeadline;
        QQuickParticleGroup *group = groupObject(p.group);
        int next = -1;
        if (p.groupGoal >= 0) {
            // The way to the goal: straight there unless the group lists where it can go.
            next = p.groupGoal;
            if (group && !group->to().isEmpty() && !group->to().contains(groupName(p.groupGoal)))
                next = group ? group->pickNext(this, &m_random) : -1;
        } else if (group) {
            next = group->pickNext(this, &m_random);
        }
        if (next >= 0 && next != p.group)
            moveToGroup(p, next, when);
        else
            p.groupDeadline = std::numeric_limits<double>::infinity();
    }
}

void QQuickParticleSystem::reapDead() {
    m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(),
                                     [](const ParticleData &p) { return p.dead; }),
                      m_particles.end());
}

void QQuickParticleSystem::updateEmpty() {
    const bool empty = m_particles.empty();
    if (empty == m_empty)
        return;
    m_empty = empty;
    emit emptyChanged(empty);
}

// --- ParticleGroup -------------------------------------------------------------------------------------------------

QQuickParticleGroup::QQuickParticleGroup(QObject *parent) : QObject(parent) {}

QQuickParticleGroup::~QQuickParticleGroup() {
    if (m_system)
        m_system->unregisterGroup(this);
}

void QQuickParticleGroup::setName(const QString &name) {
    if (m_name == name)
        return;
    m_name = name;
    if (m_system)
        m_system->groupIndex(name);
    emit nameChanged(name);
}

NT_SIMPLE_SETTER(QQuickParticleGroup, setDuration, int, m_duration, durationChanged)
NT_SIMPLE_SETTER(QQuickParticleGroup, setDurationVariation, int, m_durationVariation, durationVariationChanged)

void QQuickParticleGroup::setTo(const QVariantMap &to) {
    if (m_to == to)
        return;
    m_to = to;
    emit toChanged(to);
}

void QQuickParticleGroup::setSystem(QQuickParticleSystem *system) {
    if (m_system == system)
        return;
    if (m_system)
        m_system->unregisterGroup(this);
    m_system = system;
    if (system) {
        system->registerGroup(this);
        if (m_complete) {
            for (QObject *child : std::as_const(m_children))
                adoptChild(child);
        }
    }
    emit systemChanged(system);
}

QQmlListProperty<QObject> QQuickParticleGroup::particleChildren() {
    return QQmlListProperty<QObject>(this, nullptr, appendChild, childCount, childAt, nullptr);
}

void QQuickParticleGroup::appendChild(QQmlListProperty<QObject> *list, QObject *child) {
    auto *self = static_cast<QQuickParticleGroup *>(list->object);
    if (!self || !child)
        return;
    self->m_children.append(child);
    if (!child->inherits("QQuickItem"))
        child->setParent(self);
    if (self->m_complete)
        self->adoptChild(child);
}

qsizetype QQuickParticleGroup::childCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuickParticleGroup *>(list->object)->m_children.size();
}

QObject *QQuickParticleGroup::childAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuickParticleGroup *>(list->object)->m_children.value(index);
}

void QQuickParticleGroup::componentComplete() {
    m_complete = true;
    if (!m_system) {
        if (QQuickParticleSystem *system = systemOfParent(this))
            setSystem(system);
    }
    for (QObject *child : std::as_const(m_children))
        adoptChild(child);
}

void QQuickParticleGroup::adoptChild(QObject *child) {
    if (!m_system)
        return;
    if (auto *item = qobject_cast<QQuickItem *>(child)) {
        if (!item->parentItem())
            item->setParentItem(m_system);
    }
    if (auto *affector = qobject_cast<QQuickParticleAffector *>(child)) {
        if (affector->groups().isEmpty())
            affector->setGroups({m_name});
        affector->setSystem(m_system);
    } else if (auto *trail = qobject_cast<QQuickTrailEmitter *>(child)) {
        if (trail->follow().isEmpty())
            trail->setFollow(m_name);
        trail->setSystem(m_system);
    } else if (auto *emitter = qobject_cast<QQuickParticleEmitter *>(child)) {
        if (emitter->group().isEmpty())
            emitter->setGroup(m_name);
        emitter->setSystem(m_system);
    } else if (auto *painter = qobject_cast<QQuickParticlePainter *>(child)) {
        if (painter->groups().isEmpty())
            painter->setGroups({m_name});
        painter->setSystem(m_system);
    } else if (auto *group = qobject_cast<QQuickParticleGroup *>(child)) {
        group->setSystem(m_system);
    }
}

double QQuickParticleGroup::sampleDuration(QRandomGenerator *random) const {
    if (m_duration < 0)
        return std::numeric_limits<double>::infinity();
    return std::max(0.0, (m_duration + spread(random, m_durationVariation)) / 1000.0);
}

int QQuickParticleGroup::pickNext(QQuickParticleSystem *system, QRandomGenerator *random) const {
    qreal total = 0;
    for (auto it = m_to.cbegin(); it != m_to.cend(); ++it)
        total += std::max<qreal>(0, it.value().toDouble());
    if (total <= 0)
        return -1;
    qreal pick = random->bounded(total);
    for (auto it = m_to.cbegin(); it != m_to.cend(); ++it) {
        pick -= std::max<qreal>(0, it.value().toDouble());
        if (pick < 0)
            return system->groupIndex(it.key());
    }
    return system->groupIndex(m_to.lastKey());
}

// --- Emitter -------------------------------------------------------------------------------------------------------

QQuickParticleEmitter::QQuickParticleEmitter(QQuickItem *parent) : QQuickItem(parent) {}

QQuickParticleEmitter::~QQuickParticleEmitter() {
    if (m_system)
        m_system->unregisterEmitter(this);
}

void QQuickParticleEmitter::componentComplete() {
    QQuickItem::componentComplete();
    findSystem();
}

void QQuickParticleEmitter::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemParentHasChanged && isComponentComplete())
        findSystem();
}

void QQuickParticleEmitter::findSystem() {
    if (!m_system) {
        if (QQuickParticleSystem *system = systemOfParent(this))
            setSystem(system);
    }
}

void QQuickParticleEmitter::setSystem(QQuickParticleSystem *system) {
    if (m_system == system)
        return;
    if (m_system)
        m_system->unregisterEmitter(this);
    m_system = system;
    if (system)
        system->registerEmitter(this);
    emit systemChanged(system);
}

void QQuickParticleEmitter::setGroup(const QString &group) {
    if (m_group == group)
        return;
    m_group = group;
    emit groupChanged(group);
}

void QQuickParticleEmitter::setExtruder(QQuickParticleExtruder *extruder) {
    if (m_extruder == extruder)
        return;
    m_extruder = extruder;
    emit extruderChanged(extruder);
}

void QQuickParticleEmitter::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    if (enabled)
        m_carry = 1;
    emit enabledChanged(enabled);
}

NT_SIMPLE_SETTER(QQuickParticleEmitter, setStartTime, int, m_startTime, startTimeChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setParticlesPerSecond, qreal, m_rate, particlesPerSecondChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setParticleDuration, int, m_lifeSpan, particleDurationChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setParticleDurationVariation, int, m_lifeSpanVariation,
                 particleDurationVariationChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setMaxParticleCount, int, m_maximum, maximumEmittedChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setParticleSize, qreal, m_size, particleSizeChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setParticleEndSize, qreal, m_endSize, particleEndSizeChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setParticleSizeVariation, qreal, m_sizeVariation,
                 particleSizeVariationChanged)
NT_SIMPLE_SETTER(QQuickParticleEmitter, setVelocityFromMovement, qreal, m_velocityFromMovement,
                 velocityFromMovementChanged)

void QQuickParticleEmitter::setVelocity(QQuickDirection *direction) {
    if (m_velocity == direction)
        return;
    m_velocity = direction;
    emit velocityChanged(direction);
}

void QQuickParticleEmitter::setAcceleration(QQuickDirection *direction) {
    if (m_acceleration == direction)
        return;
    m_acceleration = direction;
    emit accelerationChanged(direction);
}

void QQuickParticleEmitter::pulse(int milliseconds) {
    if (!m_system)
        return;
    if (!m_enabled && m_pulseEnd < m_system->time())
        m_carry = 1;
    m_pulseEnd = m_system->time() + milliseconds / 1000.0;
}

void QQuickParticleEmitter::burst(int count) {
    m_bursts.append({count, QPointF(qQNaN(), qQNaN())});
}

void QQuickParticleEmitter::burst(int count, qreal x, qreal y) { m_bursts.append({count, QPointF(x, y)}); }

void QQuickParticleEmitter::reset() {
    m_carry = 1;
    m_pulseEnd = -1;
    m_prerolled = false;
    m_lastOriginTime = -1;
    m_movement = QPointF();
    m_bursts.clear();
    m_emitted.clear();
}

qsizetype QQuickParticleEmitter::aliveFromThis() const {
    if (!m_system)
        return 0;
    const auto &particles = m_system->particles();
    return std::count_if(particles.begin(), particles.end(),
                         [this](const ParticleData &p) { return !p.dead && p.emitter == this; });
}

ParticleData &QQuickParticleEmitter::emitOne(double birth, const QPointF &position, const QPointF &movement) {
    QQuickParticleSystem *system = m_system;
    QRandomGenerator *random = system->random();
    ParticleData &p = system->newParticle(this, system->groupIndex(m_group), birth);
    p.lifeSpan = m_lifeSpan >= InfiniteLife ? std::numeric_limits<double>::infinity()
                                            : std::max(0.0, (m_lifeSpan + spread(random, m_lifeSpanVariation)) / 1000.0);
    const double sizeOffset = spread(random, m_sizeVariation);
    p.startSize = float(std::max(0.0, m_size + sizeOffset));
    p.endSize = m_endSize < 0 ? p.startSize : float(std::max(0.0, m_endSize + sizeOffset));
    // The directions work in the emitter's coordinates, which are mapped to the system's here.
    const QTransform toSystem = QtQuickPrivate::itemTransform(this, system);
    const QTransform vectors = linearPart(toSystem);
    const QPointF local = toSystem.inverted().map(position);
    QPointF velocity = m_velocity ? vectors.map(m_velocity->sample(local, this, system)) : QPointF();
    velocity += movement * m_velocityFromMovement;
    const QPointF acceleration = m_acceleration ? vectors.map(m_acceleration->sample(local, this, system)) : QPointF();
    p.x = p.ix = position.x();
    p.y = p.iy = position.y();
    p.vx = p.ivx = velocity.x();
    p.vy = p.ivy = velocity.y();
    p.ax = p.iax = acceleration.x();
    p.ay = p.iay = acceleration.y();
    m_emitted.push_back(quint64(&p - system->particles().data()));
    system->initializeParticle(p);
    return p;
}

void QQuickParticleEmitter::flushEmitted() {
    if (!m_system || m_emitted.empty())
        return;
    static const QMetaMethod signal = QMetaMethod::fromSignal(&QQuickParticleEmitter::emitParticles);
    if (isSignalConnected(signal)) {
        std::vector<ParticleData *> made;
        made.reserve(m_emitted.size());
        for (quint64 index : m_emitted)
            made.push_back(&m_system->particles()[std::size_t(index)]);
        emit emitParticles(m_system->handles(made));
        m_system->releaseHandles();
    }
    m_emitted.clear();
}

void QQuickParticleEmitter::emitBetween(double from, double to) {
    if (!m_system)
        return;
    QRandomGenerator *random = m_system->random();
    const QTransform toSystem = QtQuickPrivate::itemTransform(this, m_system);
    const QRectF rect(0, 0, width(), height());
    const QPointF origin = toSystem.map(QPointF(0, 0));
    if (m_lastOriginTime >= 0 && to > m_lastOriginTime)
        m_movement = (origin - m_lastOrigin) / (to - m_lastOriginTime);
    m_lastOrigin = origin;
    m_lastOriginTime = to;

    QQuickParticleExtruder fallback;
    QQuickParticleExtruder *shape = m_extruder ? m_extruder.data() : &fallback;
    qsizetype alive = m_maximum >= 0 ? aliveFromThis() : 0;
    auto emitAt = [&](double birth, const QPointF *point) {
        if (m_maximum >= 0 && alive >= m_maximum)
            return;
        ++alive;
        const QPointF local = point ? *point : shape->extrude(rect, random);
        emitOne(birth, toSystem.map(local), m_movement);
    };

    // Particles from before the start: they move from where they were born, untouched by affectors.
    if (!m_prerolled) {
        m_prerolled = true;
        if (m_enabled && m_startTime > 0 && m_rate > 0) {
            const int count = int(std::floor(m_rate * m_startTime / 1000.0));
            for (int i = count; i >= 1; --i)
                emitAt(from - i / m_rate, nullptr);
        }
    }

    const auto bursts = std::exchange(m_bursts, {});
    for (const auto &burst : bursts) {
        const bool at = !std::isnan(burst.second.x());
        for (int i = 0; i < burst.first; ++i)
            emitAt(to, at ? &burst.second : nullptr);
    }

    const bool pulsing = m_pulseEnd > from;
    if ((m_enabled || pulsing) && m_rate > 0) {
        const double end = m_enabled ? to : std::min(to, m_pulseEnd);
        const double owed = m_carry + m_rate * (end - from);
        const int count = int(std::floor(owed));
        for (int i = 0; i < count; ++i)
            emitAt(from + ((i + 1) - m_carry) / m_rate, nullptr);
        m_carry = owed - count;
    }
    if (m_pulseEnd >= 0 && to >= m_pulseEnd)
        m_pulseEnd = -1;
    flushEmitted();
}

// --- TrailEmitter --------------------------------------------------------------------------------------------------

QQuickTrailEmitter::QQuickTrailEmitter(QQuickItem *parent) : QQuickParticleEmitter(parent) {}

QQuickTrailEmitter::~QQuickTrailEmitter() = default;

NT_SIMPLE_SETTER(QQuickTrailEmitter, setFollow, const QString &, m_follow, followChanged)
NT_SIMPLE_SETTER(QQuickTrailEmitter, setParticlesPerParticlePerSecond, qreal, m_ratePerParticle,
                 particlesPerParticlePerSecondChanged)
NT_SIMPLE_SETTER(QQuickTrailEmitter, setEmitterYVariation, qreal, m_emitHeight, emitterYVariationChanged)
NT_SIMPLE_SETTER(QQuickTrailEmitter, setEmitterXVariation, qreal, m_emitWidth, emitterXVariationChanged)

void QQuickTrailEmitter::setEmissionShape(QQuickParticleExtruder *shape) {
    if (m_emitShape == shape)
        return;
    m_emitShape = shape;
    emit emissionShapeChanged(shape);
}

void QQuickTrailEmitter::emitBetween(double from, double to) {
    if (!m_system || !enabled())
        return;
    QQuickParticleSystem *system = m_system;
    QRandomGenerator *random = system->random();
    const int follow = system->groupIndex(m_follow);
    std::vector<std::size_t> followed;
    for (std::size_t i = 0; i < system->particles().size(); ++i) {
        const ParticleData &p = system->particles()[i];
        if (!p.dead && p.group == follow && p.emitter != this)
            followed.push_back(i);
    }
    if (followed.empty())
        return;
    const double rate = m_ratePerParticle > 0 ? m_ratePerParticle : particlesPerSecond() / double(followed.size());
    if (rate <= 0)
        return;
    static const QMetaMethod signal = QMetaMethod::fromSignal(&QQuickTrailEmitter::emitFollowParticles);
    const bool notify = isSignalConnected(signal);
    QQuickParticleExtruder fallback;
    QQuickParticleExtruder *shape = m_emitShape ? m_emitShape.data() : &fallback;
    qsizetype alive = maxParticleCount() >= 0 ? aliveFromThis() : 0;
    for (std::size_t index : followed) {
        // Copy what is needed: making particles can move the vector.
        const ParticleData leader = system->particles()[index];
        const double start = std::max(from, leader.t);
        const double end = std::min(to, leader.t + leader.lifeSpan);
        if (end <= start)
            continue;
        const double before = std::floor(rate * (start - leader.t));
        const int count = int(std::floor(rate * (end - leader.t)) - before);
        for (int k = 0; k < count; ++k) {
            if (maxParticleCount() >= 0 && alive >= maxParticleCount())
                break;
            ++alive;
            const double birth = leader.t + (before + k + 1) / rate;
            const double size = leader.size(birth);
            const double w = m_emitWidth == double(ParticleSize) ? size : m_emitWidth;
            const double h = m_emitHeight == double(ParticleSize) ? size : m_emitHeight;
            const QPointF centre(leader.posX(birth), leader.posY(birth));
            const QPointF at = shape->extrude(QRectF(centre.x() - w / 2, centre.y() - h / 2, w, h), random);
            emitOne(birth, at, QPointF(leader.velX(birth), leader.velY(birth)));
        }
        if (notify && !m_emitted.empty()) {
            std::vector<ParticleData *> made;
            made.reserve(m_emitted.size() + 1);
            for (quint64 i : m_emitted)
                made.push_back(&system->particles()[std::size_t(i)]);
            made.push_back(&system->particles()[index]);
            QVariantList list = system->handles(made);
            const QVariant leaderHandle = list.takeLast();
            emit emitFollowParticles(list, leaderHandle.value<QObject *>());
            system->releaseHandles();
        }
        m_emitted.clear();
    }
}

// --- Affector ------------------------------------------------------------------------------------------------------

QQuickParticleAffector::QQuickParticleAffector(QQuickItem *parent) : QQuickItem(parent) {}

QQuickParticleAffector::~QQuickParticleAffector() {
    if (m_system)
        m_system->unregisterAffector(this);
}

void QQuickParticleAffector::componentComplete() {
    QQuickItem::componentComplete();
    findSystem();
}

void QQuickParticleAffector::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemParentHasChanged && isComponentComplete())
        findSystem();
}

void QQuickParticleAffector::findSystem() {
    if (!m_system) {
        if (QQuickParticleSystem *system = systemOfParent(this))
            setSystem(system);
    }
}

void QQuickParticleAffector::setSystem(QQuickParticleSystem *system) {
    if (m_system == system)
        return;
    if (m_system)
        m_system->unregisterAffector(this);
    m_system = system;
    if (system)
        system->registerAffector(this);
    emit systemChanged(system);
}

NT_SIMPLE_SETTER(QQuickParticleAffector, setGroups, const QStringList &, m_groups, groupsChanged)
NT_SIMPLE_SETTER(QQuickParticleAffector, setWhenCollidingWith, const QStringList &, m_whenCollidingWith,
                 whenCollidingWithChanged)
NT_SIMPLE_SETTER(QQuickParticleAffector, setEnabled, bool, m_enabled, enabledChanged)
NT_SIMPLE_SETTER(QQuickParticleAffector, setOnceOff, bool, m_once, onceChanged)

void QQuickParticleAffector::setShape(QQuickParticleExtruder *shape) {
    if (m_shape == shape)
        return;
    m_shape = shape;
    emit shapeChanged(shape);
}

void QQuickParticleAffector::reset() {}

bool QQuickParticleAffector::affectParticle(ParticleData &, double, double, const QTransform &) { return true; }

bool QQuickParticleAffector::collides(const ParticleData &particle, double now,
                                      const std::vector<const ParticleData *> &others) const {
    const double x = particle.posX(now);
    const double y = particle.posY(now);
    const double r = particle.size(now) / 2;
    for (const ParticleData *other : others) {
        if (other == &particle)
            continue;
        const double reach = r + other->size(now) / 2;
        if (std::hypot(other->posX(now) - x, other->posY(now) - y) < reach)
            return true;
    }
    return false;
}

void QQuickParticleAffector::affectSystem(double now, double dt) {
    if (!m_enabled || !m_system)
        return;
    QQuickParticleSystem *system = m_system;
    const QTransform toSystem = QtQuickPrivate::itemTransform(this, system);
    const QTransform fromSystem = toSystem.inverted();
    const QRectF rect(0, 0, width(), height());
    // An affector without a size covers the whole system.
    const bool everywhere = rect.width() <= 0 && rect.height() <= 0 && !m_shape;
    const QList<int> groups = system->groupIndexes(m_groups);
    const quint64 onceBit = m_once && m_onceIndex >= 0 ? (quint64(1) << m_onceIndex) : 0;

    std::vector<const ParticleData *> colliders;
    if (!m_whenCollidingWith.isEmpty()) {
        const QList<int> with = system->groupIndexes(m_whenCollidingWith);
        for (const ParticleData &p : system->particles()) {
            if (!p.dead && with.contains(p.group))
                colliders.push_back(&p);
        }
        if (colliders.empty())
            return;
    }

    std::vector<ParticleData *> hits;
    for (ParticleData &p : system->particles()) {
        if (p.dead || p.t > now || (!groups.isEmpty() && !groups.contains(p.group)) || (p.onceMask & onceBit))
            continue;
        if (!everywhere) {
            const QPointF local = fromSystem.map(QPointF(p.posX(now), p.posY(now)));
            const bool inside = m_shape ? m_shape->contains(rect, local) : QQuickParticleExtruder().contains(rect, local);
            if (!inside)
                continue;
        }
        if (!colliders.empty() && !collides(p, now, colliders))
            continue;
        hits.push_back(&p);
    }
    if (hits.empty())
        return;

    static const QMetaMethod scriptSignal = QMetaMethod::fromSignal(&QQuickParticleAffector::affectParticles);
    static const QMetaMethod affectedSignal = QMetaMethod::fromSignal(&QQuickParticleAffector::affected);
    const bool notify = isSignalConnected(affectedSignal);
    std::vector<std::pair<double, double>> affectedAt;
    for (ParticleData *p : hits) {
        if (affectParticle(*p, now, dt, toSystem)) {
            p->onceMask |= onceBit;
            if (notify)
                affectedAt.emplace_back(p->posX(now), p->posY(now));
        }
    }
    if (isSignalConnected(scriptSignal)) {
        emit affectParticles(system->handles(hits), dt);
        system->releaseHandles();
    }
    for (const auto &[x, y] : affectedAt)
        emit affected(x, y);
}

// --- Age -----------------------------------------------------------------------------------------------------------

QQuickAgeAffector::QQuickAgeAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickAgeAffector::~QQuickAgeAffector() = default;

NT_SIMPLE_SETTER(QQuickAgeAffector, setLifeLeft, int, m_lifeLeft, lifeLeftChanged)
NT_SIMPLE_SETTER(QQuickAgeAffector, setAdvancePosition, bool, m_advancePosition, advancePositionChanged)

bool QQuickAgeAffector::affectParticle(ParticleData &particle, double now, double, const QTransform &) {
    const double left = m_lifeLeft / 1000.0;
    const double remaining = particle.t + particle.lifeSpan - now;
    if (remaining <= left)
        return false;
    if (!std::isfinite(remaining)) {
        particle.lifeSpan = now - particle.t + left;
        return true;
    }
    const double shift = remaining - left;
    particle.t -= shift;
    if (m_advancePosition)
        particle.tr -= shift;
    if (left <= 0)
        m_system->kill(particle);
    return true;
}

// --- Attractor -----------------------------------------------------------------------------------------------------

QQuickAttractorAffector::QQuickAttractorAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickAttractorAffector::~QQuickAttractorAffector() = default;

NT_SIMPLE_SETTER(QQuickAttractorAffector, setStrength, qreal, m_strength, strengthChanged)
NT_SIMPLE_SETTER(QQuickAttractorAffector, setPointX, qreal, m_pointX, pointXChanged)
NT_SIMPLE_SETTER(QQuickAttractorAffector, setPointY, qreal, m_pointY, pointYChanged)
NT_SIMPLE_SETTER(QQuickAttractorAffector, setAffectedParameter, AffectableParameters, m_parameter,
                 affectedParameterChanged)
NT_SIMPLE_SETTER(QQuickAttractorAffector, setProportionalToDistance, Proportion, m_proportion,
                 proportionalToDistanceChanged)

bool QQuickAttractorAffector::affectParticle(ParticleData &particle, double now, double dt,
                                             const QTransform &toSystem) {
    if (m_strength == 0)
        return false;
    const QPointF point = toSystem.map(QPointF(m_pointX, m_pointY));
    const double dx = point.x() - particle.posX(now);
    const double dy = point.y() - particle.posY(now);
    const double distance = std::hypot(dx, dy);
    if (distance < 1e-6)
        return false;
    double factor = 1;
    switch (m_proportion) {
    case Constant:
        break;
    case Linear:
        factor = distance;
        break;
    case Quadratic:
        factor = distance * distance;
        break;
    case InverseLinear:
        factor = 1 / distance;
        break;
    case InverseQuadratic:
        factor = 1 / (distance * distance);
        break;
    }
    const double amount = m_strength * factor * dt / distance;
    particle.rebase(now);
    switch (m_parameter) {
    case Position:
        particle.x += dx * amount;
        particle.y += dy * amount;
        break;
    case Velocity:
        particle.vx += dx * amount;
        particle.vy += dy * amount;
        break;
    case Acceleration:
        particle.ax += dx * amount;
        particle.ay += dy * amount;
        break;
    }
    return true;
}

// --- Friction ------------------------------------------------------------------------------------------------------

QQuickFrictionAffector::QQuickFrictionAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickFrictionAffector::~QQuickFrictionAffector() = default;

NT_SIMPLE_SETTER(QQuickFrictionAffector, setFactor, qreal, m_factor, factorChanged)
NT_SIMPLE_SETTER(QQuickFrictionAffector, setThreshold, qreal, m_threshold, thresholdChanged)

bool QQuickFrictionAffector::affectParticle(ParticleData &particle, double now, double dt, const QTransform &) {
    if (m_factor == 0)
        return false;
    const double speed = std::hypot(particle.velX(now), particle.velY(now));
    if (speed <= m_threshold || speed <= 0)
        return false;
    const double slowed = std::max(m_threshold, speed - speed * m_factor * dt);
    particle.rebase(now);
    particle.vx *= slowed / speed;
    particle.vy *= slowed / speed;
    return true;
}

// --- Gravity -------------------------------------------------------------------------------------------------------

QQuickGravityAffector::QQuickGravityAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickGravityAffector::~QQuickGravityAffector() = default;

NT_SIMPLE_SETTER(QQuickGravityAffector, setMagnitude, qreal, m_magnitude, magnitudeChanged)
NT_SIMPLE_SETTER(QQuickGravityAffector, setAngle, qreal, m_angle, angleChanged)

bool QQuickGravityAffector::affectParticle(ParticleData &particle, double now, double dt, const QTransform &) {
    if (m_magnitude == 0)
        return false;
    const double angle = degreesToRadians(m_angle);
    particle.rebase(now);
    particle.vx += std::cos(angle) * m_magnitude * dt;
    particle.vy += std::sin(angle) * m_magnitude * dt;
    return true;
}

// --- Turbulence ----------------------------------------------------------------------------------------------------

QQuickTurbulenceAffector::QQuickTurbulenceAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickTurbulenceAffector::~QQuickTurbulenceAffector() = default;

NT_SIMPLE_SETTER(QQuickTurbulenceAffector, setStrength, qreal, m_strength, strengthChanged)

void QQuickTurbulenceAffector::setNoiseSource(const QUrl &source) {
    if (m_noiseSource == source)
        return;
    m_noiseSource = source;
    m_noise = QImage();
    emit noiseSourceChanged(source);
}

qreal QQuickTurbulenceAffector::noiseAt(qreal u, qreal v) {
    if (m_noise.isNull()) {
        m_noise = QtQuickPrivate::loadSharedImage(
            m_noiseSource.isEmpty() ? QUrl(QStringLiteral("qrc:///particleresources/noise.png")) : m_noiseSource);
        if (m_noise.isNull())
            return 0;
    }
    // Bilinear, wrapping at the edges.
    const qreal fx = u * m_noise.width();
    const qreal fy = v * m_noise.height();
    const int x0 = int(std::floor(fx));
    const int y0 = int(std::floor(fy));
    const qreal tx = fx - x0;
    const qreal ty = fy - y0;
    auto at = [this](int x, int y) {
        const int w = m_noise.width();
        const int h = m_noise.height();
        return qGray(m_noise.pixel(((x % w) + w) % w, ((y % h) + h) % h)) / 255.0;
    };
    const qreal top = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * tx;
    const qreal bottom = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * tx;
    return top + (bottom - top) * ty;
}

bool QQuickTurbulenceAffector::affectParticle(ParticleData &particle, double now, double dt,
                                              const QTransform &toSystem) {
    if (m_strength == 0)
        return false;
    const qreal w = std::max<qreal>(1, width() > 0 ? width() : (m_system ? m_system->width() : 1));
    const qreal h = std::max<qreal>(1, height() > 0 ? height() : (m_system ? m_system->height() : 1));
    const QPointF local = toSystem.inverted().map(QPointF(particle.posX(now), particle.posY(now)));
    const qreal u = local.x() / w;
    const qreal v = local.y() / h;
    const qreal e = 1.0 / 256;
    // The curl of the noise: a flow that turns, with no sources or sinks. The scale makes the pull about what Qt's
    // Turbulence gives for the same strength.
    const qreal dndu = (noiseAt(u + e, v) - noiseAt(u - e, v)) / (2 * e);
    const qreal dndv = (noiseAt(u, v + e) - noiseAt(u, v - e)) / (2 * e);
    particle.rebase(now);
    particle.vx += 0.4 * dndv * m_strength * dt;
    particle.vy -= 0.4 * dndu * m_strength * dt;
    return true;
}

// --- Wander --------------------------------------------------------------------------------------------------------

QQuickWanderAffector::QQuickWanderAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickWanderAffector::~QQuickWanderAffector() = default;

NT_SIMPLE_SETTER(QQuickWanderAffector, setPace, qreal, m_pace, paceChanged)
NT_SIMPLE_SETTER(QQuickWanderAffector, setXVariance, qreal, m_xVariance, xVarianceChanged)
NT_SIMPLE_SETTER(QQuickWanderAffector, setYVariance, qreal, m_yVariance, yVarianceChanged)
NT_SIMPLE_SETTER(QQuickWanderAffector, setAffectedParameter, AffectableParameters, m_parameter,
                 affectedParameterChanged)

void QQuickWanderAffector::reset() { m_states.clear(); }

bool QQuickWanderAffector::affectParticle(ParticleData &particle, double now, double dt, const QTransform &) {
    if (m_pace <= 0 || (m_xVariance <= 0 && m_yVariance <= 0))
        return false;
    QRandomGenerator *random = m_system->random();
    if (std::size_t(m_states.size()) > 2 * m_system->particles().size() + 64) {
        QSet<quint64> alive;
        for (const ParticleData &p : m_system->particles())
            alive.insert(p.id);
        for (auto it = m_states.begin(); it != m_states.end();)
            it = alive.contains(it.key()) ? std::next(it) : m_states.erase(it);
    }
    State &state = m_states[particle.id];
    // Each axis heads for a random value within its variance at no more than pace a second.
    auto move = [&](qreal &value, qreal &target, qreal variance) {
        if (variance <= 0)
            return 0.0;
        if (std::abs(target - value) < 1e-6)
            target = random->bounded(-variance, variance);
        const qreal step = std::clamp(target - value, -m_pace * dt, m_pace * dt);
        value += step;
        return step;
    };
    const qreal sx = move(state.x, state.targetX, m_xVariance);
    const qreal sy = move(state.y, state.targetY, m_yVariance);
    particle.rebase(now);
    switch (m_parameter) {
    case Position:
        particle.x += sx;
        particle.y += sy;
        break;
    case Velocity:
        particle.vx += sx;
        particle.vy += sy;
        break;
    case Acceleration:
        particle.ax += sx;
        particle.ay += sy;
        break;
    }
    return true;
}

// --- GroupGoal and SpriteGoal --------------------------------------------------------------------------------------

QQuickGroupGoalAffector::QQuickGroupGoalAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickGroupGoalAffector::~QQuickGroupGoalAffector() = default;

NT_SIMPLE_SETTER(QQuickGroupGoalAffector, setGoalState, const QString &, m_goal, goalStateChanged)
NT_SIMPLE_SETTER(QQuickGroupGoalAffector, setJump, bool, m_jump, jumpChanged)

namespace {

bool steerToGroup(QQuickParticleSystem *system, ParticleData &particle, const QString &goal, bool jump, double now) {
    const int target = system->groupIndex(goal);
    if (particle.group == target)
        return false;
    if (jump || !std::isfinite(particle.groupDeadline)) {
        system->moveToGroup(particle, target, now);
    } else {
        particle.groupGoal = target;
    }
    return true;
}

} // namespace

bool QQuickGroupGoalAffector::affectParticle(ParticleData &particle, double now, double, const QTransform &) {
    return steerToGroup(m_system, particle, m_goal, m_jump, now);
}

QQuickSpriteGoalAffector::QQuickSpriteGoalAffector(QQuickItem *parent) : QQuickParticleAffector(parent) {}

QQuickSpriteGoalAffector::~QQuickSpriteGoalAffector() = default;

NT_SIMPLE_SETTER(QQuickSpriteGoalAffector, setGoalState, const QString &, m_goal, goalStateChanged)
NT_SIMPLE_SETTER(QQuickSpriteGoalAffector, setJump, bool, m_jump, jumpChanged)
NT_SIMPLE_SETTER(QQuickSpriteGoalAffector, setSystemStates, bool, m_systemStates, systemStatesChanged)

bool QQuickSpriteGoalAffector::affectParticle(ParticleData &particle, double now, double, const QTransform &) {
    if (m_systemStates)
        return steerToGroup(m_system, particle, m_goal, m_jump, now);
    for (QQuickParticlePainter *painter : m_system->painters()) {
        auto *image = qobject_cast<QQuickImageParticle *>(painter);
        if (!image || !image->paintsGroup(particle.group))
            continue;
        const int sprite = image->spriteIndex(m_goal);
        if (sprite < 0 || sprite == particle.sprite)
            continue;
        if (m_jump) {
            particle.sprite = sprite;
            particle.spriteStart = now;
            particle.spriteGoal = -1;
        } else {
            particle.spriteGoal = sprite;
        }
        return true;
    }
    return false;
}

#undef NT_SIMPLE_SETTER
