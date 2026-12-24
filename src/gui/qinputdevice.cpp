// MIT License - see LICENSE
#include <QtGui/qinputdevice.h>

#include <QtCore/qdebug.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qscreen.h>

#include "qinputdevice_p.h"

#include <algorithm>
#include <mutex>

namespace {

// Both are left alive at exit, so that a device destroyed late (a child of the application object, say) can still
// leave the list.
std::mutex &registryMutex() {
    static auto *mutex = new std::mutex;
    return *mutex;
}

QList<const QInputDevice *> &registry() {
    static auto *devices = new QList<const QInputDevice *>;
    return *devices;
}

} // namespace

/*!
    \class QInputDevice
    \inmodule NtGui
    \since 6.0
    \brief The QInputDevice class describes a device from which a QInputEvent comes.

    Each input event carries the device that produced it: QInputEvent::device(). A keyboard is a QInputDevice; a
    mouse, a touch screen, a touch pad or a stylus is a QPointingDevice. Code that treats input differently by its
    source reads the type() and the capabilities() of the device:

    \code
    void Canvas::mousePressEvent(QMouseEvent *event) {
        if (event->device()->type() == QInputDevice::DeviceType::TouchScreen)
            startPan(event->position());
    }
    \endcode

    devices() lists the devices that the platform registered. When it registered none of a kind, primaryKeyboard()
    and QPointingDevice::primaryPointingDevice() register a default device, the "core keyboard" and the
    "core pointer", so that every event has a device.

    \differences
    Nt's platform plugins do not register the devices of the system yet: devices() holds the default keyboard and
    pointer once something has asked for them, and the devices that code registered through the platform layer.
    \enddifferences

    \sa QPointingDevice, QInputEvent::device()
*/

/*!
    \enum QInputDevice::DeviceType

    This enum tells what kind of device produced an event.

    \value Unknown The kind is not known.
    \value Mouse A mouse.
    \value TouchScreen A touch screen, where the points are on the screen.
    \value TouchPad A touch pad, where the points move a pointer.
    \value Puck A puck: a mouse-like device used on a tablet.
    \value Stylus A pen on a tablet or screen.
    \value Airbrush A stylus with a finger wheel.
    \value Keyboard A keyboard.
    \value AllDevices Any kind of device, for filters.
*/

/*!
    \enum QInputDevice::Capability

    This enum tells what a device can report.

    \value None Nothing.
    \value Position The position of its points.
    \value Area The area that each point covers.
    \value Pressure The pressure of each point.
    \value Velocity The velocity of each point.
    \value NormalizedPosition Positions from 0 to 1 on the surface of the device.
    \value MouseEmulation Its events are also turned into mouse events.
    \value PixelScroll Scrolling in pixels, as from a touch pad.
    \value Scroll Scrolling, as with a wheel.
    \value Hover The position of the pointer while nothing is pressed.
    \value Rotation The rotation of a stylus or token.
    \value XTilt The tilt of a stylus along the x axis.
    \value YTilt The tilt of a stylus along the y axis.
    \value TangentialPressure The pressure of the finger wheel of an airbrush.
    \value ZPosition The height of a stylus above the tablet.
    \value All Everything.
*/

/*!
    Constructs a device of unknown type, with no name, as a child of \a parent.
*/
QInputDevice::QInputDevice(QObject *parent) : QObject(parent) {}

/*!
    Constructs a device called \a name of the given \a type, with the identifier \a systemId that the window system
    gives it, on the seat \a seatName, as a child of \a parent.

    Constructing a device does not make devices() list it: the platform layer registers the devices that it reports.
*/
QInputDevice::QInputDevice(const QString &name, qint64 systemId, DeviceType type, const QString &seatName,
                           QObject *parent)
    : QObject(parent), m_name(name), m_seatName(seatName), m_systemId(systemId), m_type(type) {}

/*!
    Destroys the device, which leaves devices().
*/
QInputDevice::~QInputDevice() { QInputDevicePrivate::unregisterDevice(this); }

/*!
    \fn QString QInputDevice::name() const

    Returns the name of the device, as the window system gives it.
*/

/*!
    \fn QInputDevice::DeviceType QInputDevice::type() const

    Returns the kind of the device.
*/

/*!
    \fn QInputDevice::Capabilities QInputDevice::capabilities() const

    Returns what the device can report.

    \sa hasCapability()
*/

/*!
    \fn bool QInputDevice::hasCapability(QInputDevice::Capability cap) const

    Returns \c true if the device can report \a cap.

    \sa capabilities()
*/

/*!
    \fn qint64 QInputDevice::systemId() const

    Returns the identifier that the window system gives the device, unique among the devices of the system.
*/

/*!
    \fn QString QInputDevice::seatName() const

    Returns the name of the seat to which the device belongs: a set of a keyboard and pointing devices used by one
    person. Most systems have one seat, with an empty name.
*/

/*!
    Returns the area of the virtual desktop that the device can reach: the available geometry of all the screens,
    or an empty rectangle when there is no application.

    \sa availableVirtualGeometryChanged()
*/
QRect QInputDevice::availableVirtualGeometry() const {
    QRect area;
    if (!QGuiApplication::instance())
        return area;
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (const QScreen *screen : screens)
        area = area.united(screen->availableGeometry());
    return area;
}

/*!
    Returns the devices that the platform registered.

    \sa primaryKeyboard(), QPointingDevice::primaryPointingDevice()
*/
QList<const QInputDevice *> QInputDevice::devices() {
    const std::lock_guard<std::mutex> lock(registryMutex());
    return registry();
}

/*!
    Returns the names of the seats of the registered devices, each once.
*/
QStringList QInputDevice::seatNames() {
    const std::lock_guard<std::mutex> lock(registryMutex());
    QStringList names;
    for (const QInputDevice *device : std::as_const(registry()))
        if (!names.contains(device->seatName()))
            names.append(device->seatName());
    return names;
}

/*!
    Returns the first keyboard registered on the seat \a seatName, or on any seat if \a seatName is empty. When none
    is registered, registers and returns a default keyboard called "core keyboard".
*/
const QInputDevice *QInputDevice::primaryKeyboard(const QString &seatName) {
    if (const QInputDevice *found = QInputDevicePrivate::firstOf(DeviceType::Keyboard, seatName))
        return found;
    static QInputDevice *coreKeyboard = [] {
        auto *device = new QInputDevice(QStringLiteral("core keyboard"), 2, DeviceType::Keyboard);
        QInputDevicePrivate::registerDevice(device);
        return device;
    }();
    return coreKeyboard;
}

/*!
    Returns \c true if this device and \a other have the same systemId().
*/
bool QInputDevice::operator==(const QInputDevice &other) const { return m_systemId == other.m_systemId; }

// Writes the name, kind and identifier of the device to the debug stream.
QDebug operator<<(QDebug debug, const QInputDevice *device) {
    const QDebugStateSaver saver(debug);
    debug.nospace();
    if (!device)
        return debug << "QInputDevice(nullptr)";
    return debug << "QInputDevice(" << device->name() << ", type=" << static_cast<int>(device->type())
                 << ", id=" << device->systemId() << ")";
}

void QInputDevicePrivate::registerDevice(const QInputDevice *device) {
    const std::lock_guard<std::mutex> lock(registryMutex());
    if (!registry().contains(device))
        registry().append(device);
}

void QInputDevicePrivate::unregisterDevice(const QInputDevice *device) {
    const std::lock_guard<std::mutex> lock(registryMutex());
    registry().removeAll(device);
}

bool QInputDevicePrivate::isRegistered(const QInputDevice *device) {
    const std::lock_guard<std::mutex> lock(registryMutex());
    return registry().contains(device);
}

const QInputDevice *QInputDevicePrivate::firstOf(QInputDevice::DeviceTypes types, const QString &seatName) {
    const std::lock_guard<std::mutex> lock(registryMutex());
    const auto &devices = registry();
    const auto it = std::find_if(devices.cbegin(), devices.cend(), [&](const QInputDevice *device) {
        return types.testFlag(device->type()) && (seatName.isEmpty() || device->seatName() == seatName);
    });
    return it == devices.cend() ? nullptr : *it;
}

#include "moc_qinputdevice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
