// MIT License - see LICENSE
#include <QtGui/qpointingdevice.h>

#include <QtCore/qdebug.h>
#include <QtGui/qevent.h>

#include "qinputdevice_p.h"

/*!
    \class QPointingDeviceUniqueId
    \inmodule NtGui
    \since 5.8
    \brief The QPointingDeviceUniqueId class identifies a unique object, such as a tagged token or a stylus, used
    with a pointing device.

    \differences
    None.
    \enddifferences

    \sa QPointingDevice::uniqueId(), QEventPoint::uniqueId()
*/

/*!
    Returns an identifier holding \a id.
*/
QPointingDeviceUniqueId QPointingDeviceUniqueId::fromNumericId(qint64 id) {
    QPointingDeviceUniqueId result;
    result.m_numericId = id;
    return result;
}

/*!
    \class QPointingDevice
    \inmodule NtGui
    \since 6.0
    \brief The QPointingDevice class describes a device from which mouse, touch or tablet events come.

    Every QPointerEvent carries the device that produced it: QPointerEvent::pointingDevice(). The device tells what
    kind of pointer it has (pointerType()), how many points it reports at once (maximumPoints()) and how many buttons
    it has (buttonCount()).

    primaryPointingDevice() returns the device that events use when their sender names none: the first mouse that
    the platform registered, or else a default mouse called "core pointer". The constructors of the events take it as
    their default device.

    \code
    const QPointingDevice *pen = event->pointingDevice();
    if (pen->pointerType() == QPointingDevice::PointerType::Eraser)
        erase(event->position());
    \endcode

    \differences
    Nt's platform plugins report every event from primaryPointingDevice() for now, touch included. Grabs are not
    tracked, so grabChanged() is emitted only by code that emits it.
    \enddifferences

    \sa QInputDevice, QPointerEvent
*/

/*!
    \enum QPointingDevice::PointerType

    This enum tells what kind of pointer a device has.

    \value Unknown The kind is not known.
    \value Generic A mouse, or something that acts like one.
    \value Finger A finger on a touch screen or touch pad.
    \value Pen The tip of a stylus.
    \value Eraser The other end of a stylus.
    \value Cursor The cursor of a puck, with its lens and cross hairs.
    \value AllPointerTypes Any kind, for filters.
*/

/*!
    \enum QPointingDevice::GrabTransition

    This enum tells how the grab of a point changed in grabChanged().

    \value GrabPassive The grabber started watching the point.
    \value UngrabPassive The grabber stopped watching the point.
    \value CancelGrabPassive Something else took the point from a watcher.
    \value OverrideGrabPassive An exclusive grab overrode a watcher.
    \value GrabExclusive The grabber took the point for itself.
    \value UngrabExclusive The grabber let go of the point.
    \value CancelGrabExclusive Something else took the point from its grabber.
*/

/*!
    Constructs a generic pointing device of unknown type as a child of \a parent.
*/
QPointingDevice::QPointingDevice(QObject *parent) : QInputDevice(parent) {}

/*!
    Constructs a pointing device called \a name, with the identifier \a systemId, of the kind \a devType with a
    pointer of the kind \a pType. \a caps is what it can report, \a maxPoints how many points it reports at once,
    \a buttonCount how many buttons it has, \a seatName its seat, \a uniqueId the identifier of the device itself,
    and \a parent its parent.
*/
QPointingDevice::QPointingDevice(const QString &name, qint64 systemId, QInputDevice::DeviceType devType,
                                 PointerType pType, Capabilities caps, int maxPoints, int buttonCount,
                                 const QString &seatName, QPointingDeviceUniqueId uniqueId, QObject *parent)
    : QInputDevice(name, systemId, devType, seatName, parent), m_pointerType(pType), m_maximumPoints(maxPoints),
      m_buttonCount(buttonCount), m_uniqueId(uniqueId) {
    setCapabilities(caps);
}

/*!
    Destroys the device.
*/
QPointingDevice::~QPointingDevice() = default;

/*!
    Returns the first mouse, or else the first pointing device, that the platform registered on the seat
    \a seatName, or on any seat if \a seatName is empty. When none is registered, registers and returns a default
    mouse with three buttons called "core pointer".
*/
const QPointingDevice *QPointingDevice::primaryPointingDevice(const QString &seatName) {
    const QInputDevice *found = QInputDevicePrivate::firstOf(DeviceType::Mouse, seatName);
    if (!found)
        found = QInputDevicePrivate::firstOf(DeviceTypes(DeviceType::TouchScreen) | DeviceType::TouchPad |
                                                 DeviceType::Puck | DeviceType::Stylus | DeviceType::Airbrush,
                                             seatName);
    if (const auto *pointing = qobject_cast<const QPointingDevice *>(found))
        return pointing;
    static QPointingDevice *corePointer = [] {
        auto *device =
            new QPointingDevice(QStringLiteral("core pointer"), 1, DeviceType::Mouse, PointerType::Generic,
                                Capabilities(Capability::Position) | Capability::Scroll | Capability::Hover, 1, 3);
        QInputDevicePrivate::registerDevice(device);
        return device;
    }();
    return corePointer;
}

/*!
    Returns \c true if this device and \a other have the same systemId() and uniqueId().
*/
bool QPointingDevice::operator==(const QPointingDevice &other) const {
    return systemId() == other.systemId() && m_uniqueId == other.m_uniqueId;
}

/*!
    \fn void QPointingDevice::grabChanged(QObject *grabber, QPointingDevice::GrabTransition transition, const QPointerEvent *event, const QEventPoint &point)

    This signal is emitted when \a grabber takes or lets go of \a point of \a event, as \a transition says.
*/

// Writes the name, kind and identifier of the device to the debug stream.
QDebug operator<<(QDebug debug, const QPointingDevice *device) {
    const QDebugStateSaver saver(debug);
    debug.nospace();
    if (!device)
        return debug << "QPointingDevice(nullptr)";
    return debug << "QPointingDevice(" << device->name() << ", type=" << static_cast<int>(device->type())
                 << ", pointerType=" << static_cast<int>(device->pointerType()) << ", id=" << device->systemId() << ")";
}

#include "moc_qpointingdevice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
