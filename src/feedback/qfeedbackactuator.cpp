// MIT License - see LICENSE
#include <QtFeedback/qfeedbackactuator.h>

#include "qfeedback_p.h"

#include <QtCore/qset.h>

using namespace QtFeedbackPrivate;

/*!
    \class QFeedbackActuator
    \brief The QFeedbackActuator class describes a part of the device that gives tactile feedback, such as the
    vibrator of a phone.
    \since 6.6

    actuators() lists the actuators of the device; a QFeedbackActuator made with the constructor stands for the
    first of them and is not valid on a device that has none. A QFeedbackHapticsEffect plays on the actuator it was
    given, or on the first one.

    \code
    const QFeedbackActuator vibrator;
    if (!vibrator.isValid())
        qInfo() << "this device cannot vibrate";
    \endcode

    On Android the one actuator is the vibrator of the device (\c android.os.Vibrator). The other platforms have no
    actuators yet.

    \differences
    Qt Feedback is a module of Qt 5 that was not released with Qt 6. state() is always \c Ready or \c Unknown: Nt
    does not ask whether another application is using the actuator.
    \enddifferences

    \sa QFeedbackHapticsEffect, QFeedbackEffect
*/

/*!
    \enum QFeedbackActuator::Capability

    What an actuator can do beyond vibrating for a time at an intensity.

    \value Envelope The intensity can rise at the start of an effect and fall at its end.
    \value Period The effect can repeat with a period.
*/

/*!
    \enum QFeedbackActuator::State

    The states of an actuator.

    \value Busy Another effect holds the actuator.
    \value Ready The actuator can play an effect.
    \value Unknown The state is not known, as for an actuator that is not valid.
*/

namespace {

struct Registry {
    std::unique_ptr<Backend> backend;
    bool listed = false;
    QList<ActuatorInfo> infos;
    QList<QFeedbackActuator *> objects; // what actuators() returns; owned
    QList<QFeedbackActuator *> live;    // every actuator object, for enabledChanged()
    QSet<int> disabled;
};

Registry &registry() {
    static Registry r;
    return r;
}

const QList<ActuatorInfo> &infos() {
    Registry &r = registry();
    if (!r.listed) {
        r.infos = backend()->actuators();
        r.listed = true;
    }
    return r.infos;
}

} // namespace

namespace QtFeedbackPrivate {

Backend *backend() {
    Registry &r = registry();
    if (!r.backend)
        r.backend = createPlatformBackend();
    return r.backend.get();
}

void setBackend(std::unique_ptr<Backend> backend) {
    Registry &r = registry();
    qDeleteAll(r.objects);
    r.objects.clear();
    r.infos.clear();
    r.disabled.clear();
    r.listed = false;
    r.backend = std::move(backend);
}

const ActuatorInfo *actuatorInfo(int id) {
    for (const ActuatorInfo &info : infos()) {
        if (info.id == id)
            return &info;
    }
    return nullptr;
}

bool actuatorEnabled(int id) { return actuatorInfo(id) != nullptr && !registry().disabled.contains(id); }

} // namespace QtFeedbackPrivate

/*!
    Constructs the first actuator of the device with the given \a parent. It is not valid if the device has no
    actuator.

    \sa isValid(), actuators()
*/
QFeedbackActuator::QFeedbackActuator(QObject *parent)
    : QFeedbackActuator(parent, infos().isEmpty() ? -1 : infos().first().id) {}

QFeedbackActuator::QFeedbackActuator(QObject *parent, int id) : QObject(parent), m_id(id) {
    registry().live.append(this);
}

/*!
    Destroys the actuator object. Effects that play on the actuator go on.
*/
QFeedbackActuator::~QFeedbackActuator() { registry().live.removeAll(this); }

/*!
    Returns the number that identifies the actuator on this device, or -1 if it is not valid.
*/
int QFeedbackActuator::id() const { return m_id; }

/*!
    Returns whether this object stands for an actuator of the device.
*/
bool QFeedbackActuator::isValid() const { return actuatorInfo(m_id) != nullptr; }

/*!
    Returns the name of the actuator, such as "Vibrator".
*/
QString QFeedbackActuator::name() const {
    const ActuatorInfo *info = actuatorInfo(m_id);
    return info ? info->name : QString();
}

/*!
    Returns \c Ready for a valid actuator and \c Unknown for one that is not.
*/
QFeedbackActuator::State QFeedbackActuator::state() const { return isValid() ? Ready : Unknown; }

/*!
    Returns whether the actuator has \a capability. The vibrator of an Android device has \c Period; no actuator of
    Nt has \c Envelope yet.
*/
bool QFeedbackActuator::isCapabilitySupported(Capability capability) const {
    const ActuatorInfo *info = actuatorInfo(m_id);
    return info && capability == Period && info->period;
}

/*!
    Returns whether effects may play on the actuator. Actuators are enabled until setEnabled() says otherwise.
*/
bool QFeedbackActuator::isEnabled() const { return actuatorEnabled(m_id); }

/*!
    Lets effects play on the actuator if \a enabled is \c true, and makes QFeedbackEffect::start() fail on it
    otherwise. This holds for every QFeedbackActuator object of the same actuator, in this application only. An
    effect that is playing goes on.
*/
void QFeedbackActuator::setEnabled(bool enabled) {
    if (!isValid() || enabled == isEnabled())
        return;
    Registry &r = registry();
    if (enabled)
        r.disabled.remove(m_id);
    else
        r.disabled.insert(m_id);
    const QList<QFeedbackActuator *> live = r.live;
    for (QFeedbackActuator *actuator : live) {
        if (actuator->m_id == m_id)
            actuator->enabledChanged();
    }
}

/*!
    Returns the actuators of the device, the default one first. The list is empty on a device that cannot give
    tactile feedback. The objects belong to Nt Feedback: do not delete them.
*/
QList<QFeedbackActuator *> QFeedbackActuator::actuators() {
    Registry &r = registry();
    if (r.objects.isEmpty()) {
        for (const ActuatorInfo &info : infos())
            r.objects.append(new QFeedbackActuator(nullptr, info.id));
    }
    return r.objects;
}

/*!
    Returns whether this object and \a other stand for the same actuator.
*/
bool QFeedbackActuator::operator==(const QFeedbackActuator &other) const { return m_id == other.m_id; }

/*!
    \fn void QFeedbackActuator::enabledChanged()

    This signal is emitted when setEnabled() changed whether effects may play on the actuator.
*/

#include "moc_qfeedbackactuator.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
