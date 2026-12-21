// MIT License - see LICENSE
#pragma once

// QtQuick.Particles, simulated and drawn on the CPU. A ParticleSystem keeps the particles of its emitters,
// moves them with its affectors on a frame clock, and its painters (ImageParticle, ItemParticle) draw them.
// A particle moves on a parabola from its reference time: an affector that changes it starts a new one there.

#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrandom.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qtransform.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmllist.h>
#include <QtQml/qqmlparserstatus.h>
#include <QtQuick/qquickitem.h>

#include "qquicksprite_p.h"

#include <limits>
#include <vector>

class QPainter;
class QQuickParticleSystem;
class QQuickParticleEmitter;
class QQuickParticlePainter;
class QQuickParticleAffector;
class QQuickParticleGroup;

namespace QtQuickPrivate {

// One particle. Times are in seconds of the system's clock; positions in the system's coordinates.
struct ParticleData {
    quint64 id = 0;
    int group = 0;
    QQuickParticleEmitter *emitter = nullptr;
    double t = 0;        // birth
    double lifeSpan = 1; // seconds
    // The motion from the reference time tr: x + vx * d + ax * d * d / 2, with d = now - tr.
    double x = 0, y = 0, vx = 0, vy = 0, ax = 0, ay = 0, tr = 0;
    // The motion it was born with.
    double ix = 0, iy = 0, ivx = 0, ivy = 0, iax = 0, iay = 0;
    float startSize = 16, endSize = 16;
    float rotation = 0, rotationVelocity = 0; // degrees, degrees a second
    bool autoRotate = false;
    float red = 1, green = 1, blue = 1, alpha = 1;
    float xVectorX = 1, xVectorY = 0, yVectorX = 0, yVectorY = 1;
    bool deformed = false;
    double groupDeadline = std::numeric_limits<double>::infinity();
    int groupGoal = -1;
    int sprite = -1;
    int spriteGoal = -1;
    double spriteStart = 0;
    float frameDuration = 100; // milliseconds
    int frameOffset = 0;
    quint64 onceMask = 0;
    bool dead = false;

    double age(double now) const { return now - t; }
    double lifeFraction(double now) const { return lifeSpan > 0 ? (now - t) / lifeSpan : 1; }
    double posX(double now) const {
        const double d = now - tr;
        return x + vx * d + ax * d * d / 2;
    }
    double posY(double now) const {
        const double d = now - tr;
        return y + vy * d + ay * d * d / 2;
    }
    double velX(double now) const { return vx + ax * (now - tr); }
    double velY(double now) const { return vy + ay * (now - tr); }
    double size(double now) const;
    // Starts a new parabola at now, from where the particle is.
    void rebase(double now);
};

// The factor of the entry effects at a fraction of a particle's life: up over the first tenth, down over the last
// quarter.
double entryFactor(double lifeFraction);

// The transform from the coordinates of \a from to those of \a to.
QTransform itemTransform(const QQuickItem *from, const QQuickItem *to);

} // namespace QtQuickPrivate

// The particle a JavaScript handler sees: it reads and writes the particle while the handler runs.
class QQuickParticleHandle : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal initialX READ initialX WRITE setInitialX)
    Q_PROPERTY(qreal initialVX READ initialVX WRITE setInitialVX)
    Q_PROPERTY(qreal initialAX READ initialAX WRITE setInitialAX)
    Q_PROPERTY(qreal initialY READ initialY WRITE setInitialY)
    Q_PROPERTY(qreal initialVY READ initialVY WRITE setInitialVY)
    Q_PROPERTY(qreal initialAY READ initialAY WRITE setInitialAY)
    Q_PROPERTY(qreal x READ x WRITE setX)
    Q_PROPERTY(qreal vx READ vx WRITE setVx)
    Q_PROPERTY(qreal ax READ ax WRITE setAx)
    Q_PROPERTY(qreal y READ y WRITE setY)
    Q_PROPERTY(qreal vy READ vy WRITE setVy)
    Q_PROPERTY(qreal ay READ ay WRITE setAy)
    Q_PROPERTY(qreal t READ t WRITE setT)
    Q_PROPERTY(qreal lifeSpan READ lifeSpan WRITE setLifeSpan)
    Q_PROPERTY(qreal lifeLeft READ lifeLeft)
    Q_PROPERTY(qreal startSize READ startSize WRITE setStartSize)
    Q_PROPERTY(qreal endSize READ endSize WRITE setEndSize)
    Q_PROPERTY(qreal currentSize READ currentSize)
    Q_PROPERTY(qreal rotation READ rotation WRITE setRotation)
    Q_PROPERTY(qreal rotationVelocity READ rotationVelocity WRITE setRotationVelocity)
    Q_PROPERTY(bool autoRotate READ autoRotate WRITE setAutoRotate)
    Q_PROPERTY(bool update READ update WRITE setUpdate)
    Q_PROPERTY(qreal red READ red WRITE setRed)
    Q_PROPERTY(qreal green READ green WRITE setGreen)
    Q_PROPERTY(qreal blue READ blue WRITE setBlue)
    Q_PROPERTY(qreal alpha READ alpha WRITE setAlpha)
    Q_PROPERTY(qreal xDeformationVectorX READ xDeformationVectorX WRITE setXDeformationVectorX)
    Q_PROPERTY(qreal xDeformationVectorY READ xDeformationVectorY WRITE setXDeformationVectorY)
    Q_PROPERTY(qreal yDeformationVectorX READ yDeformationVectorX WRITE setYDeformationVectorX)
    Q_PROPERTY(qreal yDeformationVectorY READ yDeformationVectorY WRITE setYDeformationVectorY)
    Q_PROPERTY(QString group READ group)

public:
    explicit QQuickParticleHandle(QQuickParticleSystem *system);
    ~QQuickParticleHandle() override;

    void bind(QtQuickPrivate::ParticleData *data) { m_data = data; }
    bool touched() const { return m_touched; }
    void clearTouched() { m_touched = false; }

    qreal initialX() const;
    void setInitialX(qreal value);
    qreal initialVX() const;
    void setInitialVX(qreal value);
    qreal initialAX() const;
    void setInitialAX(qreal value);
    qreal initialY() const;
    void setInitialY(qreal value);
    qreal initialVY() const;
    void setInitialVY(qreal value);
    qreal initialAY() const;
    void setInitialAY(qreal value);
    qreal x() const;
    void setX(qreal value);
    qreal vx() const;
    void setVx(qreal value);
    qreal ax() const;
    void setAx(qreal value);
    qreal y() const;
    void setY(qreal value);
    qreal vy() const;
    void setVy(qreal value);
    qreal ay() const;
    void setAy(qreal value);
    qreal t() const;
    void setT(qreal value);
    qreal lifeSpan() const;
    void setLifeSpan(qreal value);
    qreal lifeLeft() const;
    qreal startSize() const;
    void setStartSize(qreal value);
    qreal endSize() const;
    void setEndSize(qreal value);
    qreal currentSize() const;
    qreal rotation() const;
    void setRotation(qreal value);
    qreal rotationVelocity() const;
    void setRotationVelocity(qreal value);
    bool autoRotate() const;
    void setAutoRotate(bool value);
    bool update() const { return m_touched; }
    void setUpdate(bool value) { m_touched = m_touched || value; }
    qreal red() const;
    void setRed(qreal value);
    qreal green() const;
    void setGreen(qreal value);
    qreal blue() const;
    void setBlue(qreal value);
    qreal alpha() const;
    void setAlpha(qreal value);
    qreal xDeformationVectorX() const;
    void setXDeformationVectorX(qreal value);
    qreal xDeformationVectorY() const;
    void setXDeformationVectorY(qreal value);
    qreal yDeformationVectorX() const;
    void setYDeformationVectorX(qreal value);
    qreal yDeformationVectorY() const;
    void setYDeformationVectorY(qreal value);
    QString group() const;

    Q_INVOKABLE void discard();

private:
    double now() const;
    void touch() { m_touched = true; }

    QQuickParticleSystem *m_system;
    QtQuickPrivate::ParticleData *m_data = nullptr;
    bool m_touched = false;
};

// --- Directions ----------------------------------------------------------------------------------------------------

// The base of the directions: a random vector for the velocity or acceleration of a new particle.
class QQuickDirection : public QObject {
    Q_OBJECT

public:
    explicit QQuickDirection(QObject *parent = nullptr);
    ~QQuickDirection() override;
    // A vector, in the coordinates of \a emitter, for a particle at \a position (in the same coordinates).
    virtual QPointF sample(const QPointF &position, QQuickItem *emitter, QQuickParticleSystem *system) = 0;
};

class QQuickPointDirection : public QQuickDirection {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x WRITE setX NOTIFY xChanged)
    Q_PROPERTY(qreal y READ y WRITE setY NOTIFY yChanged)
    Q_PROPERTY(qreal xVariation READ xVariation WRITE setXVariation NOTIFY xVariationChanged)
    Q_PROPERTY(qreal yVariation READ yVariation WRITE setYVariation NOTIFY yVariationChanged)

public:
    explicit QQuickPointDirection(QObject *parent = nullptr);
    ~QQuickPointDirection() override;
    qreal x() const { return m_x; }
    void setX(qreal x);
    qreal y() const { return m_y; }
    void setY(qreal y);
    qreal xVariation() const { return m_xVariation; }
    void setXVariation(qreal variation);
    qreal yVariation() const { return m_yVariation; }
    void setYVariation(qreal variation);
    QPointF sample(const QPointF &position, QQuickItem *emitter, QQuickParticleSystem *system) override;

signals:
    void xChanged(qreal x) { emitSignal(&QQuickPointDirection::xChanged, x); }
    void yChanged(qreal y) { emitSignal(&QQuickPointDirection::yChanged, y); }
    void xVariationChanged(qreal variation) { emitSignal(&QQuickPointDirection::xVariationChanged, variation); }
    void yVariationChanged(qreal variation) { emitSignal(&QQuickPointDirection::yVariationChanged, variation); }

private:
    qreal m_x = 0, m_y = 0, m_xVariation = 0, m_yVariation = 0;
};

class QQuickAngleDirection : public QQuickDirection {
    Q_OBJECT
    Q_PROPERTY(qreal angle READ angle WRITE setAngle NOTIFY angleChanged)
    Q_PROPERTY(qreal magnitude READ magnitude WRITE setMagnitude NOTIFY magnitudeChanged)
    Q_PROPERTY(qreal angleVariation READ angleVariation WRITE setAngleVariation NOTIFY angleVariationChanged)
    Q_PROPERTY(qreal magnitudeVariation READ magnitudeVariation WRITE setMagnitudeVariation NOTIFY
                   magnitudeVariationChanged)

public:
    explicit QQuickAngleDirection(QObject *parent = nullptr);
    ~QQuickAngleDirection() override;
    qreal angle() const { return m_angle; }
    void setAngle(qreal angle);
    qreal magnitude() const { return m_magnitude; }
    void setMagnitude(qreal magnitude);
    qreal angleVariation() const { return m_angleVariation; }
    void setAngleVariation(qreal variation);
    qreal magnitudeVariation() const { return m_magnitudeVariation; }
    void setMagnitudeVariation(qreal variation);
    QPointF sample(const QPointF &position, QQuickItem *emitter, QQuickParticleSystem *system) override;

signals:
    void angleChanged(qreal angle) { emitSignal(&QQuickAngleDirection::angleChanged, angle); }
    void magnitudeChanged(qreal magnitude) { emitSignal(&QQuickAngleDirection::magnitudeChanged, magnitude); }
    void angleVariationChanged(qreal variation) {
        emitSignal(&QQuickAngleDirection::angleVariationChanged, variation);
    }
    void magnitudeVariationChanged(qreal variation) {
        emitSignal(&QQuickAngleDirection::magnitudeVariationChanged, variation);
    }

private:
    qreal m_angle = 0, m_magnitude = 0, m_angleVariation = 0, m_magnitudeVariation = 0;
};

class QQuickTargetDirection : public QQuickDirection {
    Q_OBJECT
    Q_PROPERTY(qreal targetX READ targetX WRITE setTargetX NOTIFY targetXChanged)
    Q_PROPERTY(qreal targetY READ targetY WRITE setTargetY NOTIFY targetYChanged)
    Q_PROPERTY(QQuickItem *targetItem READ targetItem WRITE setTargetItem NOTIFY targetItemChanged)
    Q_PROPERTY(qreal targetVariation READ targetVariation WRITE setTargetVariation NOTIFY targetVariationChanged)
    Q_PROPERTY(bool proportionalMagnitude READ proportionalMagnitude WRITE setProportionalMagnitude NOTIFY
                   proprotionalMagnitudeChanged)
    Q_PROPERTY(qreal magnitude READ magnitude WRITE setMagnitude NOTIFY magnitudeChanged)
    Q_PROPERTY(qreal magnitudeVariation READ magnitudeVariation WRITE setMagnitudeVariation NOTIFY
                   magnitudeVariationChanged)

public:
    explicit QQuickTargetDirection(QObject *parent = nullptr);
    ~QQuickTargetDirection() override;
    qreal targetX() const { return m_targetX; }
    void setTargetX(qreal x);
    qreal targetY() const { return m_targetY; }
    void setTargetY(qreal y);
    QQuickItem *targetItem() const { return m_targetItem; }
    void setTargetItem(QQuickItem *item);
    qreal targetVariation() const { return m_targetVariation; }
    void setTargetVariation(qreal variation);
    bool proportionalMagnitude() const { return m_proportional; }
    void setProportionalMagnitude(bool proportional);
    qreal magnitude() const { return m_magnitude; }
    void setMagnitude(qreal magnitude);
    qreal magnitudeVariation() const { return m_magnitudeVariation; }
    void setMagnitudeVariation(qreal variation);
    QPointF sample(const QPointF &position, QQuickItem *emitter, QQuickParticleSystem *system) override;

signals:
    void targetXChanged(qreal x) { emitSignal(&QQuickTargetDirection::targetXChanged, x); }
    void targetYChanged(qreal y) { emitSignal(&QQuickTargetDirection::targetYChanged, y); }
    void targetItemChanged(QQuickItem *item) { emitSignal(&QQuickTargetDirection::targetItemChanged, item); }
    void targetVariationChanged(qreal variation) {
        emitSignal(&QQuickTargetDirection::targetVariationChanged, variation);
    }
    // Spelled as Qt spells it.
    void proprotionalMagnitudeChanged(bool proportional) {
        emitSignal(&QQuickTargetDirection::proprotionalMagnitudeChanged, proportional);
    }
    void magnitudeChanged(qreal magnitude) { emitSignal(&QQuickTargetDirection::magnitudeChanged, magnitude); }
    void magnitudeVariationChanged(qreal variation) {
        emitSignal(&QQuickTargetDirection::magnitudeVariationChanged, variation);
    }

private:
    qreal m_targetX = 0, m_targetY = 0;
    QPointer<QQuickItem> m_targetItem;
    qreal m_targetVariation = 0;
    bool m_proportional = false;
    qreal m_magnitude = 0, m_magnitudeVariation = 0;
};

class QQuickCumulativeDirection : public QQuickDirection {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QQuickDirection> directions READ directions)
    Q_CLASSINFO("DefaultProperty", "directions")

public:
    explicit QQuickCumulativeDirection(QObject *parent = nullptr);
    ~QQuickCumulativeDirection() override;
    QQmlListProperty<QQuickDirection> directions();
    QPointF sample(const QPointF &position, QQuickItem *emitter, QQuickParticleSystem *system) override;

private:
    QList<QQuickDirection *> m_directions;
};

// --- Shapes ------------------------------------------------------------------------------------------------------

// The base of the shapes: where in a rectangle particles are emitted, and what an affector covers.
class QQuickParticleExtruder : public QObject {
    Q_OBJECT

public:
    explicit QQuickParticleExtruder(QObject *parent = nullptr);
    ~QQuickParticleExtruder() override;
    virtual QPointF extrude(const QRectF &rect, QRandomGenerator *random);
    virtual bool contains(const QRectF &rect, const QPointF &point);
};

class QQuickEllipseExtruder : public QQuickParticleExtruder {
    Q_OBJECT
    Q_PROPERTY(bool fill READ fill WRITE setFill NOTIFY fillChanged)

public:
    explicit QQuickEllipseExtruder(QObject *parent = nullptr);
    ~QQuickEllipseExtruder() override;
    bool fill() const { return m_fill; }
    void setFill(bool fill);
    QPointF extrude(const QRectF &rect, QRandomGenerator *random) override;
    bool contains(const QRectF &rect, const QPointF &point) override;

signals:
    void fillChanged(bool fill) { emitSignal(&QQuickEllipseExtruder::fillChanged, fill); }

private:
    bool m_fill = true;
};

class QQuickLineExtruder : public QQuickParticleExtruder {
    Q_OBJECT
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY mirroredChanged)

public:
    explicit QQuickLineExtruder(QObject *parent = nullptr);
    ~QQuickLineExtruder() override;
    bool mirrored() const { return m_mirrored; }
    void setMirrored(bool mirrored);
    QPointF extrude(const QRectF &rect, QRandomGenerator *random) override;

signals:
    void mirroredChanged(bool mirrored) { emitSignal(&QQuickLineExtruder::mirroredChanged, mirrored); }

private:
    bool m_mirrored = false;
};

class QQuickMaskExtruder : public QQuickParticleExtruder {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)

public:
    explicit QQuickMaskExtruder(QObject *parent = nullptr);
    ~QQuickMaskExtruder() override;
    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    QPointF extrude(const QRectF &rect, QRandomGenerator *random) override;
    bool contains(const QRectF &rect, const QPointF &point) override;

signals:
    void sourceChanged(const QUrl &source) { emitSignal(&QQuickMaskExtruder::sourceChanged, source); }

private:
    void ensureMask();

    QUrl m_source;
    QImage m_mask;
    std::vector<QPoint> m_points;
    bool m_loaded = false;
};

// --- The system ----------------------------------------------------------------------------------------------------

class QQuickParticleSystem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool paused READ isPaused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool empty READ isEmpty NOTIFY emptyChanged)

public:
    explicit QQuickParticleSystem(QQuickItem *parent = nullptr);
    ~QQuickParticleSystem() override;

    bool isRunning() const { return m_running; }
    void setRunning(bool running);
    bool isPaused() const { return m_paused; }
    void setPaused(bool paused);
    bool isEmpty() const { return m_empty; }

    Q_INVOKABLE void start() { setRunning(true); }
    Q_INVOKABLE void stop() { setRunning(false); }
    Q_INVOKABLE void restart();
    Q_INVOKABLE void pause() { setPaused(true); }
    Q_INVOKABLE void resume() { setPaused(false); }
    Q_INVOKABLE void reset();

    // The parts of the system.
    void registerEmitter(QQuickParticleEmitter *emitter);
    void unregisterEmitter(QQuickParticleEmitter *emitter);
    void registerPainter(QQuickParticlePainter *painter);
    void unregisterPainter(QQuickParticlePainter *painter);
    void registerAffector(QQuickParticleAffector *affector);
    void unregisterAffector(QQuickParticleAffector *affector);
    void registerGroup(QQuickParticleGroup *group);
    void unregisterGroup(QQuickParticleGroup *group);

    const QList<QQuickParticlePainter *> &painters() const { return m_painters; }
    QQuickParticleGroup *groupObject(int index) const;

    int groupIndex(const QString &name);
    QString groupName(int index) const { return m_groupNames.value(index); }
    QList<int> groupIndexes(const QStringList &names);

    double time() const { return m_time; }
    QRandomGenerator *random() { return &m_random; }
    std::vector<QtQuickPrivate::ParticleData> &particles() { return m_particles; }
    const std::vector<QtQuickPrivate::ParticleData> &particles() const { return m_particles; }
    QtQuickPrivate::ParticleData *findParticle(quint64 id);
    qsizetype aliveCount() const;

    // Makes a particle of \a emitter in \a group, born at \a birth (seconds), and returns its place.
    QtQuickPrivate::ParticleData &newParticle(QQuickParticleEmitter *emitter, int group, double birth);
    // Gives the painters of its group a look at a new particle, or one that moved to another group.
    void initializeParticle(QtQuickPrivate::ParticleData &particle);
    void moveToGroup(QtQuickPrivate::ParticleData &particle, int group, double now);
    void kill(QtQuickPrivate::ParticleData &particle);

    // The JavaScript handles of particles, valid until the next call.
    QVariantList handles(const std::vector<QtQuickPrivate::ParticleData *> &particles);
    void releaseHandles();

    // Runs the system on to \a msecs of its clock.
    void advanceTo(qint64 msecs);

signals:
    void runningChanged(bool running) { emitSignal(&QQuickParticleSystem::runningChanged, running); }
    void pausedChanged(bool paused) { emitSignal(&QQuickParticleSystem::pausedChanged, paused); }
    void emptyChanged(bool empty) { emitSignal(&QQuickParticleSystem::emptyChanged, empty); }

protected:
    void componentComplete() override;

private:
    void step(double from, double to);
    void transitionGroups(double now);
    void reapDead();
    void updateEmpty();

    QtQuickPrivate::FrameClock m_clock;
    QRandomGenerator m_random;
    QList<QQuickParticleEmitter *> m_emitters;
    QList<QQuickParticlePainter *> m_painters;
    QList<QQuickParticleAffector *> m_affectors;
    QList<QQuickParticleGroup *> m_groups;
    QStringList m_groupNames{QString()};
    std::vector<QtQuickPrivate::ParticleData> m_particles;
    QList<QQuickParticleHandle *> m_handles;
    qsizetype m_handlesUsed = 0;
    quint64 m_nextId = 1;
    double m_time = 0;
    bool m_running = true;
    bool m_paused = false;
    bool m_empty = true;
    bool m_started = false;
    bool m_needsReset = false;
};

// ParticleGroup { name: "lit"; duration: 1000; to: { "unlit": 1 } }
class QQuickParticleGroup : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY durationChanged)
    Q_PROPERTY(int durationVariation READ durationVariation WRITE setDurationVariation NOTIFY
                   durationVariationChanged)
    Q_PROPERTY(QVariantMap to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(QQuickParticleSystem *system READ system WRITE setSystem NOTIFY systemChanged)
    Q_PROPERTY(QQmlListProperty<QObject> particleChildren READ particleChildren)
    Q_CLASSINFO("DefaultProperty", "particleChildren")

public:
    explicit QQuickParticleGroup(QObject *parent = nullptr);
    ~QQuickParticleGroup() override;

    QString name() const { return m_name; }
    void setName(const QString &name);
    int duration() const { return m_duration; }
    void setDuration(int duration);
    int durationVariation() const { return m_durationVariation; }
    void setDurationVariation(int variation);
    QVariantMap to() const { return m_to; }
    void setTo(const QVariantMap &to);
    QQuickParticleSystem *system() const { return m_system; }
    void setSystem(QQuickParticleSystem *system);
    QQmlListProperty<QObject> particleChildren();

    void classBegin() override {}
    void componentComplete() override;

    // The seconds a particle stays in the group, or infinity.
    double sampleDuration(QRandomGenerator *random) const;
    // The group a particle goes to next, by the weights of to(), or -1.
    int pickNext(QQuickParticleSystem *system, QRandomGenerator *random) const;

signals:
    void nameChanged(const QString &name) { emitSignal(&QQuickParticleGroup::nameChanged, name); }
    void durationChanged(int duration) { emitSignal(&QQuickParticleGroup::durationChanged, duration); }
    void durationVariationChanged(int variation) {
        emitSignal(&QQuickParticleGroup::durationVariationChanged, variation);
    }
    void toChanged(const QVariantMap &to) { emitSignal(&QQuickParticleGroup::toChanged, to); }
    void systemChanged(QQuickParticleSystem *system) { emitSignal(&QQuickParticleGroup::systemChanged, system); }

private:
    static void appendChild(QQmlListProperty<QObject> *list, QObject *child);
    static qsizetype childCount(QQmlListProperty<QObject> *list);
    static QObject *childAt(QQmlListProperty<QObject> *list, qsizetype index);
    void adoptChild(QObject *child);

    QString m_name;
    int m_duration = -1;
    int m_durationVariation = 0;
    QVariantMap m_to;
    QPointer<QQuickParticleSystem> m_system;
    QList<QObject *> m_children;
    bool m_complete = false;
};

// --- Emitters ------------------------------------------------------------------------------------------------------

class QQuickParticleEmitter : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickParticleSystem *system READ system WRITE setSystem NOTIFY systemChanged)
    Q_PROPERTY(QString group READ group WRITE setGroup NOTIFY groupChanged)
    Q_PROPERTY(QQuickParticleExtruder *shape READ extruder WRITE setExtruder NOTIFY extruderChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(int startTime READ startTime WRITE setStartTime NOTIFY startTimeChanged)
    Q_PROPERTY(qreal emitRate READ particlesPerSecond WRITE setParticlesPerSecond NOTIFY particlesPerSecondChanged)
    Q_PROPERTY(int lifeSpan READ particleDuration WRITE setParticleDuration NOTIFY particleDurationChanged)
    Q_PROPERTY(int lifeSpanVariation READ particleDurationVariation WRITE setParticleDurationVariation NOTIFY
                   particleDurationVariationChanged)
    Q_PROPERTY(int maximumEmitted READ maxParticleCount WRITE setMaxParticleCount NOTIFY maximumEmittedChanged)
    Q_PROPERTY(qreal size READ particleSize WRITE setParticleSize NOTIFY particleSizeChanged)
    Q_PROPERTY(qreal endSize READ particleEndSize WRITE setParticleEndSize NOTIFY particleEndSizeChanged)
    Q_PROPERTY(qreal sizeVariation READ particleSizeVariation WRITE setParticleSizeVariation NOTIFY
                   particleSizeVariationChanged)
    Q_PROPERTY(QQuickDirection *velocity READ velocity WRITE setVelocity NOTIFY velocityChanged)
    Q_PROPERTY(QQuickDirection *acceleration READ acceleration WRITE setAcceleration NOTIFY accelerationChanged)
    Q_PROPERTY(qreal velocityFromMovement READ velocityFromMovement WRITE setVelocityFromMovement NOTIFY
                   velocityFromMovementChanged)

public:
    enum Lifetime { InfiniteLife = 600000 };
    Q_ENUM(Lifetime)

    explicit QQuickParticleEmitter(QQuickItem *parent = nullptr);
    ~QQuickParticleEmitter() override;

    QQuickParticleSystem *system() const { return m_system; }
    void setSystem(QQuickParticleSystem *system);
    QString group() const { return m_group; }
    void setGroup(const QString &group);
    QQuickParticleExtruder *extruder() const { return m_extruder; }
    void setExtruder(QQuickParticleExtruder *extruder);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    int startTime() const { return m_startTime; }
    void setStartTime(int msecs);
    qreal particlesPerSecond() const { return m_rate; }
    void setParticlesPerSecond(qreal rate);
    int particleDuration() const { return m_lifeSpan; }
    void setParticleDuration(int msecs);
    int particleDurationVariation() const { return m_lifeSpanVariation; }
    void setParticleDurationVariation(int msecs);
    int maxParticleCount() const { return m_maximum; }
    void setMaxParticleCount(int count);
    qreal particleSize() const { return m_size; }
    void setParticleSize(qreal size);
    qreal particleEndSize() const { return m_endSize; }
    void setParticleEndSize(qreal size);
    qreal particleSizeVariation() const { return m_sizeVariation; }
    void setParticleSizeVariation(qreal variation);
    QQuickDirection *velocity() const { return m_velocity; }
    void setVelocity(QQuickDirection *direction);
    QQuickDirection *acceleration() const { return m_acceleration; }
    void setAcceleration(QQuickDirection *direction);
    qreal velocityFromMovement() const { return m_velocityFromMovement; }
    void setVelocityFromMovement(qreal factor);

    Q_INVOKABLE void pulse(int milliseconds);
    Q_INVOKABLE void burst(int count);
    Q_INVOKABLE void burst(int count, qreal x, qreal y);

    // Emits what falls between \a from and \a to (seconds of the system's clock).
    virtual void emitBetween(double from, double to);
    // Called by the system when it starts over.
    virtual void reset();

signals:
    void emitParticles(const QVariantList &particles) {
        emitSignal(&QQuickParticleEmitter::emitParticles, particles);
    }
    void particlesPerSecondChanged(qreal rate) {
        emitSignal(&QQuickParticleEmitter::particlesPerSecondChanged, rate);
    }
    void particleDurationChanged(int msecs) { emitSignal(&QQuickParticleEmitter::particleDurationChanged, msecs); }
    void enabledChanged(bool enabled) { emitSignal(&QQuickParticleEmitter::enabledChanged, enabled); }
    void systemChanged(QQuickParticleSystem *system) {
        emitSignal(&QQuickParticleEmitter::systemChanged, system);
    }
    void groupChanged(const QString &group) { emitSignal(&QQuickParticleEmitter::groupChanged, group); }
    void particleDurationVariationChanged(int msecs) {
        emitSignal(&QQuickParticleEmitter::particleDurationVariationChanged, msecs);
    }
    void extruderChanged(QQuickParticleExtruder *extruder) {
        emitSignal(&QQuickParticleEmitter::extruderChanged, extruder);
    }
    void particleSizeChanged(qreal size) { emitSignal(&QQuickParticleEmitter::particleSizeChanged, size); }
    void particleEndSizeChanged(qreal size) { emitSignal(&QQuickParticleEmitter::particleEndSizeChanged, size); }
    void particleSizeVariationChanged(qreal variation) {
        emitSignal(&QQuickParticleEmitter::particleSizeVariationChanged, variation);
    }
    void velocityChanged(QQuickDirection *direction) {
        emitSignal(&QQuickParticleEmitter::velocityChanged, direction);
    }
    void accelerationChanged(QQuickDirection *direction) {
        emitSignal(&QQuickParticleEmitter::accelerationChanged, direction);
    }
    void maximumEmittedChanged(int count) { emitSignal(&QQuickParticleEmitter::maximumEmittedChanged, count); }
    void velocityFromMovementChanged(qreal factor) {
        emitSignal(&QQuickParticleEmitter::velocityFromMovementChanged, factor);
    }
    void startTimeChanged(int msecs) { emitSignal(&QQuickParticleEmitter::startTimeChanged, msecs); }

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

    // Makes one particle at \a birth, at \a position in system coordinates; the emitter's own velocity is added.
    QtQuickPrivate::ParticleData &emitOne(double birth, const QPointF &position, const QPointF &movement);
    // Emits the signal for the particles made since the last call, when it is connected.
    void flushEmitted();
    qsizetype aliveFromThis() const;

    QPointer<QQuickParticleSystem> m_system;
    std::vector<quint64> m_emitted;

private:
    void findSystem();

    QString m_group;
    QPointer<QQuickParticleExtruder> m_extruder;
    bool m_enabled = true;
    int m_startTime = 0;
    qreal m_rate = 10;
    int m_lifeSpan = 1000;
    int m_lifeSpanVariation = 0;
    int m_maximum = -1;
    qreal m_size = 16;
    qreal m_endSize = -1;
    qreal m_sizeVariation = 0;
    QPointer<QQuickDirection> m_velocity;
    QPointer<QQuickDirection> m_acceleration;
    qreal m_velocityFromMovement = 0;
    double m_carry = 1;      // the particles owed: the first is emitted at once
    double m_pulseEnd = -1;  // seconds, while a pulse runs
    bool m_prerolled = false;
    QPointF m_lastOrigin;
    double m_lastOriginTime = -1;
    QPointF m_movement;
    QList<QPair<int, QPointF>> m_bursts; // count, and the point in emitter coordinates or NaN
};

class QQuickTrailEmitter : public QQuickParticleEmitter {
    Q_OBJECT
    Q_PROPERTY(QString follow READ follow WRITE setFollow NOTIFY followChanged)
    Q_PROPERTY(qreal emitRatePerParticle READ particlesPerParticlePerSecond WRITE setParticlesPerParticlePerSecond
                   NOTIFY particlesPerParticlePerSecondChanged)
    Q_PROPERTY(QQuickParticleExtruder *emitShape READ emissonShape WRITE setEmissionShape NOTIFY emissionShapeChanged)
    Q_PROPERTY(qreal emitHeight READ emitterYVariation WRITE setEmitterYVariation NOTIFY emitterYVariationChanged)
    Q_PROPERTY(qreal emitWidth READ emitterXVariation WRITE setEmitterXVariation NOTIFY emitterXVariationChanged)

public:
    enum EmitSize { ParticleSize = -2 };
    Q_ENUM(EmitSize)

    explicit QQuickTrailEmitter(QQuickItem *parent = nullptr);
    ~QQuickTrailEmitter() override;

    QString follow() const { return m_follow; }
    void setFollow(const QString &group);
    qreal particlesPerParticlePerSecond() const { return m_ratePerParticle; }
    void setParticlesPerParticlePerSecond(qreal rate);
    QQuickParticleExtruder *emissonShape() const { return m_emitShape; }
    void setEmissionShape(QQuickParticleExtruder *shape);
    qreal emitterYVariation() const { return m_emitHeight; }
    void setEmitterYVariation(qreal height);
    qreal emitterXVariation() const { return m_emitWidth; }
    void setEmitterXVariation(qreal width);

    void emitBetween(double from, double to) override;

signals:
    void emitFollowParticles(const QVariantList &particles, QObject *followed) {
        emitSignal(&QQuickTrailEmitter::emitFollowParticles, particles, followed);
    }
    void particlesPerParticlePerSecondChanged(qreal rate) {
        emitSignal(&QQuickTrailEmitter::particlesPerParticlePerSecondChanged, rate);
    }
    void emitterXVariationChanged(qreal width) { emitSignal(&QQuickTrailEmitter::emitterXVariationChanged, width); }
    void emitterYVariationChanged(qreal height) {
        emitSignal(&QQuickTrailEmitter::emitterYVariationChanged, height);
    }
    void followChanged(const QString &group) { emitSignal(&QQuickTrailEmitter::followChanged, group); }
    void emissionShapeChanged(QQuickParticleExtruder *shape) {
        emitSignal(&QQuickTrailEmitter::emissionShapeChanged, shape);
    }

private:
    QString m_follow;
    qreal m_ratePerParticle = 0;
    QPointer<QQuickParticleExtruder> m_emitShape;
    qreal m_emitHeight = 0;
    qreal m_emitWidth = 0;
};

// --- Painters ------------------------------------------------------------------------------------------------------

class QQuickParticlePainter : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickParticleSystem *system READ system WRITE setSystem NOTIFY systemChanged)
    Q_PROPERTY(QStringList groups READ groups WRITE setGroups NOTIFY groupsChanged)

public:
    explicit QQuickParticlePainter(QQuickItem *parent = nullptr);
    ~QQuickParticlePainter() override;

    QQuickParticleSystem *system() const { return m_system; }
    void setSystem(QQuickParticleSystem *system);
    QStringList groups() const { return m_groups; }
    void setGroups(const QStringList &groups);

    // Whether the painter draws particles of \a group: an empty list draws the default group.
    bool paintsGroup(int group);
    // Sets what the painter decides of a new particle.
    virtual void initialize(QtQuickPrivate::ParticleData &particle);
    // Called after each step of the system, and when a particle dies or the system starts over.
    virtual void sync();
    virtual void particleDied(const QtQuickPrivate::ParticleData &particle);
    virtual void reset();

signals:
    void systemChanged(QQuickParticleSystem *system) { emitSignal(&QQuickParticlePainter::systemChanged, system); }
    void groupsChanged(const QStringList &groups) { emitSignal(&QQuickParticlePainter::groupsChanged, groups); }

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

    QPointer<QQuickParticleSystem> m_system;

private:
    void findSystem();

    QStringList m_groups;
    QList<int> m_groupIndexes;
    bool m_groupsResolved = false;
};

class QQuickImageParticle : public QQuickParticlePainter {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ image WRITE setImage NOTIFY imageChanged)
    Q_PROPERTY(QQmlListProperty<QQuickSprite> sprites READ sprites)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QUrl colorTable READ colortable WRITE setColortable NOTIFY colortableChanged)
    Q_PROPERTY(QUrl sizeTable READ sizetable WRITE setSizetable NOTIFY sizetableChanged)
    Q_PROPERTY(QUrl opacityTable READ opacitytable WRITE setOpacitytable NOTIFY opacitytableChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged RESET resetColor)
    Q_PROPERTY(qreal colorVariation READ colorVariation WRITE setColorVariation NOTIFY colorVariationChanged RESET
                   resetColor)
    Q_PROPERTY(qreal redVariation READ redVariation WRITE setRedVariation NOTIFY redVariationChanged RESET
                   resetColor)
    Q_PROPERTY(qreal greenVariation READ greenVariation WRITE setGreenVariation NOTIFY greenVariationChanged RESET
                   resetColor)
    Q_PROPERTY(qreal blueVariation READ blueVariation WRITE setBlueVariation NOTIFY blueVariationChanged RESET
                   resetColor)
    Q_PROPERTY(qreal alpha READ alpha WRITE setAlpha NOTIFY alphaChanged RESET resetColor)
    Q_PROPERTY(qreal alphaVariation READ alphaVariation WRITE setAlphaVariation NOTIFY alphaVariationChanged RESET
                   resetColor)
    Q_PROPERTY(qreal rotation READ rotation WRITE setRotation NOTIFY rotationChanged RESET resetRotation)
    Q_PROPERTY(qreal rotationVariation READ rotationVariation WRITE setRotationVariation NOTIFY
                   rotationVariationChanged RESET resetRotation)
    Q_PROPERTY(qreal rotationVelocity READ rotationVelocity WRITE setRotationVelocity NOTIFY rotationVelocityChanged
                   RESET resetRotation)
    Q_PROPERTY(qreal rotationVelocityVariation READ rotationVelocityVariation WRITE setRotationVelocityVariation
                   NOTIFY rotationVelocityVariationChanged RESET resetRotation)
    Q_PROPERTY(bool autoRotation READ autoRotation WRITE setAutoRotation NOTIFY autoRotationChanged RESET
                   resetRotation)
    Q_PROPERTY(QQuickDirection *xVector READ xVector WRITE setXVector NOTIFY xVectorChanged RESET resetDeformation)
    Q_PROPERTY(QQuickDirection *yVector READ yVector WRITE setYVector NOTIFY yVectorChanged RESET resetDeformation)
    Q_PROPERTY(bool spritesInterpolate READ spritesInterpolate WRITE setSpritesInterpolate NOTIFY
                   spritesInterpolateChanged)
    Q_PROPERTY(EntryEffect entryEffect READ entryEffect WRITE setEntryEffect NOTIFY entryEffectChanged)

public:
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)
    enum EntryEffect { None = 0, Fade = 1, Scale = 2 };
    Q_ENUM(EntryEffect)

    explicit QQuickImageParticle(QQuickItem *parent = nullptr);
    ~QQuickImageParticle() override;

    QUrl image() const { return m_source; }
    void setImage(const QUrl &source);
    QQmlListProperty<QQuickSprite> sprites();
    Status status() const { return m_status; }
    QUrl colortable() const { return m_colorTableUrl; }
    void setColortable(const QUrl &table);
    QUrl sizetable() const { return m_sizeTableUrl; }
    void setSizetable(const QUrl &table);
    QUrl opacitytable() const { return m_opacityTableUrl; }
    void setOpacitytable(const QUrl &table);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    qreal colorVariation() const { return m_colorVariation; }
    void setColorVariation(qreal variation);
    qreal redVariation() const { return m_redVariation; }
    void setRedVariation(qreal variation);
    qreal greenVariation() const { return m_greenVariation; }
    void setGreenVariation(qreal variation);
    qreal blueVariation() const { return m_blueVariation; }
    void setBlueVariation(qreal variation);
    qreal alpha() const { return m_alpha; }
    void setAlpha(qreal alpha);
    qreal alphaVariation() const { return m_alphaVariation; }
    void setAlphaVariation(qreal variation);
    qreal rotation() const { return m_rotation; }
    void setRotation(qreal rotation);
    qreal rotationVariation() const { return m_rotationVariation; }
    void setRotationVariation(qreal variation);
    qreal rotationVelocity() const { return m_rotationVelocity; }
    void setRotationVelocity(qreal velocity);
    qreal rotationVelocityVariation() const { return m_rotationVelocityVariation; }
    void setRotationVelocityVariation(qreal variation);
    bool autoRotation() const { return m_autoRotation; }
    void setAutoRotation(bool autoRotation);
    QQuickDirection *xVector() const { return m_xVector; }
    void setXVector(QQuickDirection *direction);
    QQuickDirection *yVector() const { return m_yVector; }
    void setYVector(QQuickDirection *direction);
    bool spritesInterpolate() const { return m_spritesInterpolate; }
    void setSpritesInterpolate(bool interpolate);
    EntryEffect entryEffect() const { return m_entryEffect; }
    void setEntryEffect(EntryEffect effect);

    Q_INVOKABLE void resetColor();
    Q_INVOKABLE void resetRotation();
    Q_INVOKABLE void resetDeformation();

    void initialize(QtQuickPrivate::ParticleData &particle) override;
    void sync() override;

    // The index in sprites() of the sprite named \a name, or -1.
    int spriteIndex(const QString &name) const { return QQuickSprite::indexOf(m_sprites, name); }

signals:
    void imageChanged() { emitSignal(&QQuickImageParticle::imageChanged); }
    void colortableChanged() { emitSignal(&QQuickImageParticle::colortableChanged); }
    void sizetableChanged() { emitSignal(&QQuickImageParticle::sizetableChanged); }
    void opacitytableChanged() { emitSignal(&QQuickImageParticle::opacitytableChanged); }
    void colorChanged() { emitSignal(&QQuickImageParticle::colorChanged); }
    void colorVariationChanged() { emitSignal(&QQuickImageParticle::colorVariationChanged); }
    void alphaVariationChanged(qreal variation) {
        emitSignal(&QQuickImageParticle::alphaVariationChanged, variation);
    }
    void alphaChanged(qreal alpha) { emitSignal(&QQuickImageParticle::alphaChanged, alpha); }
    void redVariationChanged(qreal variation) { emitSignal(&QQuickImageParticle::redVariationChanged, variation); }
    void greenVariationChanged(qreal variation) {
        emitSignal(&QQuickImageParticle::greenVariationChanged, variation);
    }
    void blueVariationChanged(qreal variation) {
        emitSignal(&QQuickImageParticle::blueVariationChanged, variation);
    }
    void rotationChanged(qreal rotation) { emitSignal(&QQuickImageParticle::rotationChanged, rotation); }
    void rotationVariationChanged(qreal variation) {
        emitSignal(&QQuickImageParticle::rotationVariationChanged, variation);
    }
    void rotationVelocityChanged(qreal velocity) {
        emitSignal(&QQuickImageParticle::rotationVelocityChanged, velocity);
    }
    void rotationVelocityVariationChanged(qreal variation) {
        emitSignal(&QQuickImageParticle::rotationVelocityVariationChanged, variation);
    }
    void autoRotationChanged(bool autoRotation) {
        emitSignal(&QQuickImageParticle::autoRotationChanged, autoRotation);
    }
    void xVectorChanged(QQuickDirection *direction) { emitSignal(&QQuickImageParticle::xVectorChanged, direction); }
    void yVectorChanged(QQuickDirection *direction) { emitSignal(&QQuickImageParticle::yVectorChanged, direction); }
    void spritesInterpolateChanged(bool interpolate) {
        emitSignal(&QQuickImageParticle::spritesInterpolateChanged, interpolate);
    }
    void entryEffectChanged(EntryEffect effect) { emitSignal(&QQuickImageParticle::entryEffectChanged, effect); }
    void statusChanged(Status status) { emitSignal(&QQuickImageParticle::statusChanged, status); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    static void appendSprite(QQmlListProperty<QQuickSprite> *list, QQuickSprite *sprite);
    static qsizetype spriteCount(QQmlListProperty<QQuickSprite> *list);
    static QQuickSprite *spriteAt(QQmlListProperty<QQuickSprite> *list, qsizetype index);
    static void clearSprites(QQmlListProperty<QQuickSprite> *list);

    void paintParticles(QPainter *painter);
    void advanceSprite(QtQuickPrivate::ParticleData &particle, double now);
    void enterSprite(QtQuickPrivate::ParticleData &particle, int sprite, double now);
    QImage tinted(const QImage &sheet, const QRect &frame, const QColor &color);
    void updateStatus();

    QUrl m_source;
    QList<QQuickSprite *> m_sprites;
    Status m_status = Null;
    QUrl m_colorTableUrl, m_sizeTableUrl, m_opacityTableUrl;
    QImage m_colorTable, m_sizeTable, m_opacityTable;
    QColor m_color = Qt::white;
    bool m_colorSet = false;
    qreal m_colorVariation = 0;
    qreal m_redVariation = 0, m_greenVariation = 0, m_blueVariation = 0;
    qreal m_alpha = 1, m_alphaVariation = 0;
    bool m_alphaSet = false;
    qreal m_rotation = 0, m_rotationVariation = 0, m_rotationVelocity = 0, m_rotationVelocityVariation = 0;
    bool m_autoRotation = false;
    bool m_rotationSet = false;
    QPointer<QQuickDirection> m_xVector, m_yVector;
    bool m_spritesInterpolate = true;
    EntryEffect m_entryEffect = Fade;
    QHash<QString, QImage> m_tintCache;
};

class QQuickItemParticle : public QQuickParticlePainter {
    Q_OBJECT
    Q_PROPERTY(bool fade READ fade WRITE setFade NOTIFY fadeChanged)
    Q_PROPERTY(QQmlComponent *delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)

public:
    explicit QQuickItemParticle(QQuickItem *parent = nullptr);
    ~QQuickItemParticle() override;

    bool fade() const { return m_fade; }
    void setFade(bool fade);
    QQmlComponent *delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent *delegate);

    Q_INVOKABLE void freeze(QQuickItem *item);
    Q_INVOKABLE void unfreeze(QQuickItem *item);
    Q_INVOKABLE void take(QQuickItem *item, bool prioritize = false);
    Q_INVOKABLE void give(QQuickItem *item);

    void sync() override;
    void particleDied(const QtQuickPrivate::ParticleData &particle) override;
    void reset() override;

signals:
    void fadeChanged() { emitSignal(&QQuickItemParticle::fadeChanged); }
    void delegateChanged(QQmlComponent *delegate) { emitSignal(&QQuickItemParticle::delegateChanged, delegate); }

private:
    QQuickItem *createItem();
    void release(QQuickItem *item);

    bool m_fade = true;
    QPointer<QQmlComponent> m_delegate;
    QHash<quint64, QPointer<QQuickItem>> m_items;
    QList<QPointer<QQuickItem>> m_pending;
    QList<QPointer<QQuickItem>> m_frozen;
    QList<QPointer<QQuickItem>> m_given;
};

// --- Affectors -----------------------------------------------------------------------------------------------------

class QQuickParticleAffector : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickParticleSystem *system READ system WRITE setSystem NOTIFY systemChanged)
    Q_PROPERTY(QStringList groups READ groups WRITE setGroups NOTIFY groupsChanged)
    Q_PROPERTY(QStringList whenCollidingWith READ whenCollidingWith WRITE setWhenCollidingWith NOTIFY
                   whenCollidingWithChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool once READ onceOff WRITE setOnceOff NOTIFY onceChanged)
    Q_PROPERTY(QQuickParticleExtruder *shape READ shape WRITE setShape NOTIFY shapeChanged)

public:
    explicit QQuickParticleAffector(QQuickItem *parent = nullptr);
    ~QQuickParticleAffector() override;

    QQuickParticleSystem *system() const { return m_system; }
    void setSystem(QQuickParticleSystem *system);
    QStringList groups() const { return m_groups; }
    void setGroups(const QStringList &groups);
    QStringList whenCollidingWith() const { return m_whenCollidingWith; }
    void setWhenCollidingWith(const QStringList &groups);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool onceOff() const { return m_once; }
    void setOnceOff(bool once);
    QQuickParticleExtruder *shape() const { return m_shape; }
    void setShape(QQuickParticleExtruder *shape);

    void setOnceIndex(int index) { m_onceIndex = index; }
    // Affects the particles that it covers, over \a dt seconds ending at \a now.
    void affectSystem(double now, double dt);
    // Called by the system when it starts over.
    virtual void reset();

signals:
    void affectParticles(const QVariantList &particles, qreal dt) {
        emitSignal(&QQuickParticleAffector::affectParticles, particles, dt);
    }
    void systemChanged(QQuickParticleSystem *system) {
        emitSignal(&QQuickParticleAffector::systemChanged, system);
    }
    void groupsChanged(const QStringList &groups) { emitSignal(&QQuickParticleAffector::groupsChanged, groups); }
    void enabledChanged(bool enabled) { emitSignal(&QQuickParticleAffector::enabledChanged, enabled); }
    void onceChanged(bool once) { emitSignal(&QQuickParticleAffector::onceChanged, once); }
    void shapeChanged(QQuickParticleExtruder *shape) { emitSignal(&QQuickParticleAffector::shapeChanged, shape); }
    void affected(qreal x, qreal y) { emitSignal(&QQuickParticleAffector::affected, x, y); }
    void whenCollidingWithChanged(const QStringList &groups) {
        emitSignal(&QQuickParticleAffector::whenCollidingWithChanged, groups);
    }

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    // Changes one particle at \a now over \a dt seconds; returns whether it changed it. \a toSystem maps the
    // affector's coordinates to the system's.
    virtual bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                                const QTransform &toSystem);

    QPointer<QQuickParticleSystem> m_system;

private:
    void findSystem();
    bool collides(const QtQuickPrivate::ParticleData &particle, double now,
                  const std::vector<const QtQuickPrivate::ParticleData *> &others) const;

    QStringList m_groups;
    QStringList m_whenCollidingWith;
    bool m_enabled = true;
    bool m_once = false;
    int m_onceIndex = -1;
    QPointer<QQuickParticleExtruder> m_shape;
};

class QQuickAgeAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(int lifeLeft READ lifeLeft WRITE setLifeLeft NOTIFY lifeLeftChanged)
    Q_PROPERTY(bool advancePosition READ advancePosition WRITE setAdvancePosition NOTIFY advancePositionChanged)

public:
    explicit QQuickAgeAffector(QQuickItem *parent = nullptr);
    ~QQuickAgeAffector() override;
    int lifeLeft() const { return m_lifeLeft; }
    void setLifeLeft(int msecs);
    bool advancePosition() const { return m_advancePosition; }
    void setAdvancePosition(bool advance);

signals:
    void lifeLeftChanged(int msecs) { emitSignal(&QQuickAgeAffector::lifeLeftChanged, msecs); }
    void advancePositionChanged(bool advance) { emitSignal(&QQuickAgeAffector::advancePositionChanged, advance); }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    int m_lifeLeft = 0;
    bool m_advancePosition = true;
};

class QQuickAttractorAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(qreal strength READ strength WRITE setStrength NOTIFY strengthChanged)
    Q_PROPERTY(qreal pointX READ pointX WRITE setPointX NOTIFY pointXChanged)
    Q_PROPERTY(qreal pointY READ pointY WRITE setPointY NOTIFY pointYChanged)
    Q_PROPERTY(AffectableParameters affectedParameter READ affectedParameter WRITE setAffectedParameter NOTIFY
                   affectedParameterChanged)
    Q_PROPERTY(Proportion proportionalToDistance READ proportionalToDistance WRITE setProportionalToDistance NOTIFY
                   proportionalToDistanceChanged)

public:
    enum Proportion { Constant, Linear, Quadratic, InverseLinear, InverseQuadratic };
    Q_ENUM(Proportion)
    enum AffectableParameters { Position, Velocity, Acceleration };
    Q_ENUM(AffectableParameters)

    explicit QQuickAttractorAffector(QQuickItem *parent = nullptr);
    ~QQuickAttractorAffector() override;
    qreal strength() const { return m_strength; }
    void setStrength(qreal strength);
    qreal pointX() const { return m_pointX; }
    void setPointX(qreal x);
    qreal pointY() const { return m_pointY; }
    void setPointY(qreal y);
    AffectableParameters affectedParameter() const { return m_parameter; }
    void setAffectedParameter(AffectableParameters parameter);
    Proportion proportionalToDistance() const { return m_proportion; }
    void setProportionalToDistance(Proportion proportion);

signals:
    void strengthChanged(qreal strength) { emitSignal(&QQuickAttractorAffector::strengthChanged, strength); }
    void pointXChanged(qreal x) { emitSignal(&QQuickAttractorAffector::pointXChanged, x); }
    void pointYChanged(qreal y) { emitSignal(&QQuickAttractorAffector::pointYChanged, y); }
    void affectedParameterChanged(AffectableParameters parameter) {
        emitSignal(&QQuickAttractorAffector::affectedParameterChanged, parameter);
    }
    void proportionalToDistanceChanged(Proportion proportion) {
        emitSignal(&QQuickAttractorAffector::proportionalToDistanceChanged, proportion);
    }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    qreal m_strength = 0;
    qreal m_pointX = 0, m_pointY = 0;
    AffectableParameters m_parameter = Velocity;
    Proportion m_proportion = Linear;
};

class QQuickFrictionAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(qreal factor READ factor WRITE setFactor NOTIFY factorChanged)
    Q_PROPERTY(qreal threshold READ threshold WRITE setThreshold NOTIFY thresholdChanged)

public:
    explicit QQuickFrictionAffector(QQuickItem *parent = nullptr);
    ~QQuickFrictionAffector() override;
    qreal factor() const { return m_factor; }
    void setFactor(qreal factor);
    qreal threshold() const { return m_threshold; }
    void setThreshold(qreal threshold);

signals:
    void factorChanged(qreal factor) { emitSignal(&QQuickFrictionAffector::factorChanged, factor); }
    void thresholdChanged(qreal threshold) { emitSignal(&QQuickFrictionAffector::thresholdChanged, threshold); }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    qreal m_factor = 0;
    qreal m_threshold = 0;
};

class QQuickGravityAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(qreal magnitude READ magnitude WRITE setMagnitude NOTIFY magnitudeChanged)
    Q_PROPERTY(qreal acceleration READ magnitude WRITE setAcceleration NOTIFY magnitudeChanged)
    Q_PROPERTY(qreal angle READ angle WRITE setAngle NOTIFY angleChanged)

public:
    explicit QQuickGravityAffector(QQuickItem *parent = nullptr);
    ~QQuickGravityAffector() override;
    qreal magnitude() const { return m_magnitude; }
    void setMagnitude(qreal magnitude);
    void setAcceleration(qreal magnitude) { setMagnitude(magnitude); }
    qreal angle() const { return m_angle; }
    void setAngle(qreal angle);

signals:
    void magnitudeChanged(qreal magnitude) { emitSignal(&QQuickGravityAffector::magnitudeChanged, magnitude); }
    void angleChanged(qreal angle) { emitSignal(&QQuickGravityAffector::angleChanged, angle); }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    qreal m_magnitude = 0;
    qreal m_angle = 90;
};

class QQuickTurbulenceAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(qreal strength READ strength WRITE setStrength NOTIFY strengthChanged)
    Q_PROPERTY(QUrl noiseSource READ noiseSource WRITE setNoiseSource NOTIFY noiseSourceChanged)

public:
    explicit QQuickTurbulenceAffector(QQuickItem *parent = nullptr);
    ~QQuickTurbulenceAffector() override;
    qreal strength() const { return m_strength; }
    void setStrength(qreal strength);
    QUrl noiseSource() const { return m_noiseSource; }
    void setNoiseSource(const QUrl &source);

signals:
    void strengthChanged(qreal strength) { emitSignal(&QQuickTurbulenceAffector::strengthChanged, strength); }
    void noiseSourceChanged(const QUrl &source) {
        emitSignal(&QQuickTurbulenceAffector::noiseSourceChanged, source);
    }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    qreal noiseAt(qreal u, qreal v);

    qreal m_strength = 10;
    QUrl m_noiseSource;
    QImage m_noise;
};

class QQuickWanderAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(qreal pace READ pace WRITE setPace NOTIFY paceChanged)
    Q_PROPERTY(qreal xVariance READ xVariance WRITE setXVariance NOTIFY xVarianceChanged)
    Q_PROPERTY(qreal yVariance READ yVariance WRITE setYVariance NOTIFY yVarianceChanged)
    Q_PROPERTY(AffectableParameters affectedParameter READ affectedParameter WRITE setAffectedParameter NOTIFY
                   affectedParameterChanged)

public:
    enum AffectableParameters { Position, Velocity, Acceleration };
    Q_ENUM(AffectableParameters)

    explicit QQuickWanderAffector(QQuickItem *parent = nullptr);
    ~QQuickWanderAffector() override;
    qreal pace() const { return m_pace; }
    void setPace(qreal pace);
    qreal xVariance() const { return m_xVariance; }
    void setXVariance(qreal variance);
    qreal yVariance() const { return m_yVariance; }
    void setYVariance(qreal variance);
    AffectableParameters affectedParameter() const { return m_parameter; }
    void setAffectedParameter(AffectableParameters parameter);

    void reset() override;

signals:
    void paceChanged(qreal pace) { emitSignal(&QQuickWanderAffector::paceChanged, pace); }
    void xVarianceChanged(qreal variance) { emitSignal(&QQuickWanderAffector::xVarianceChanged, variance); }
    void yVarianceChanged(qreal variance) { emitSignal(&QQuickWanderAffector::yVarianceChanged, variance); }
    void affectedParameterChanged(AffectableParameters parameter) {
        emitSignal(&QQuickWanderAffector::affectedParameterChanged, parameter);
    }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    struct State {
        qreal x = 0, y = 0, targetX = 0, targetY = 0;
    };
    QHash<quint64, State> m_states;
    qreal m_pace = 0;
    qreal m_xVariance = 0, m_yVariance = 0;
    AffectableParameters m_parameter = Velocity;
};

class QQuickGroupGoalAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(QString goalState READ goalState WRITE setGoalState NOTIFY goalStateChanged)
    Q_PROPERTY(bool jump READ jump WRITE setJump NOTIFY jumpChanged)

public:
    explicit QQuickGroupGoalAffector(QQuickItem *parent = nullptr);
    ~QQuickGroupGoalAffector() override;
    QString goalState() const { return m_goal; }
    void setGoalState(const QString &goal);
    bool jump() const { return m_jump; }
    void setJump(bool jump);

signals:
    void goalStateChanged(const QString &goal) { emitSignal(&QQuickGroupGoalAffector::goalStateChanged, goal); }
    void jumpChanged(bool jump) { emitSignal(&QQuickGroupGoalAffector::jumpChanged, jump); }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    QString m_goal;
    bool m_jump = false;
};

class QQuickSpriteGoalAffector : public QQuickParticleAffector {
    Q_OBJECT
    Q_PROPERTY(QString goalState READ goalState WRITE setGoalState NOTIFY goalStateChanged)
    Q_PROPERTY(bool jump READ jump WRITE setJump NOTIFY jumpChanged)
    Q_PROPERTY(bool systemStates READ systemStates WRITE setSystemStates NOTIFY systemStatesChanged)

public:
    explicit QQuickSpriteGoalAffector(QQuickItem *parent = nullptr);
    ~QQuickSpriteGoalAffector() override;
    QString goalState() const { return m_goal; }
    void setGoalState(const QString &goal);
    bool jump() const { return m_jump; }
    void setJump(bool jump);
    bool systemStates() const { return m_systemStates; }
    void setSystemStates(bool systemStates);

signals:
    void goalStateChanged(const QString &goal) { emitSignal(&QQuickSpriteGoalAffector::goalStateChanged, goal); }
    void jumpChanged(bool jump) { emitSignal(&QQuickSpriteGoalAffector::jumpChanged, jump); }
    void systemStatesChanged(bool systemStates) {
        emitSignal(&QQuickSpriteGoalAffector::systemStatesChanged, systemStates);
    }

protected:
    bool affectParticle(QtQuickPrivate::ParticleData &particle, double now, double dt,
                        const QTransform &toSystem) override;

private:
    QString m_goal;
    bool m_jump = false;
    bool m_systemStates = false;
};
