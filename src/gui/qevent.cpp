// MIT License - see LICENSE
#include <QtGui/qevent.h>

#include <QtCore/qfile.h>

#include <algorithm>

/*!
    \class QInputEvent
    \brief The QInputEvent class is the base class for events that describe user input.

    It carries the device that produced the input, the keyboard modifiers that were down when the input happened
    and, when its sender gives one, the time at which it happened.

    \differences
    An event constructed without a device reports QInputDevice::primaryKeyboard() for keyboard events and
    QPointingDevice::primaryPointingDevice() for the others.
    \enddifferences

    \sa QMouseEvent, QKeyEvent, QWheelEvent, QInputDevice
*/

/*!
    \fn QInputEvent::QInputEvent(Type type, Qt::KeyboardModifiers modifiers)

    Constructs an input event of the given \a type with the keyboard \a modifiers.
*/

/*!
    \fn QInputEvent::QInputEvent(Type type, const QInputDevice *device, Qt::KeyboardModifiers modifiers)
    \since 6.0

    Constructs an input event of the given \a type from \a device with the keyboard \a modifiers.
*/

/*!
    \since 6.0

    Returns the device that produced the event. An event constructed without one reports
    QInputDevice::primaryKeyboard() for keys, shortcuts and input methods, and
    QPointingDevice::primaryPointingDevice() otherwise.

    \sa deviceType()
*/
const QInputDevice *QInputEvent::device() const {
    if (m_device)
        return m_device;
    switch (type()) {
    case KeyPress:
    case KeyRelease:
    case ShortcutOverride:
    case Shortcut:
    case InputMethod:
        return QInputDevice::primaryKeyboard();
    default:
        return QPointingDevice::primaryPointingDevice();
    }
}

/*!
    \fn Qt::KeyboardModifiers QInputEvent::modifiers() const

    Returns the modifier keys that were down when the event happened.

    \sa setModifiers()
*/

/*!
    \fn void QInputEvent::setModifiers(Qt::KeyboardModifiers modifiers)

    Sets the modifiers to \a modifiers.

    \sa modifiers()
*/

/*!
    \fn quint64 QInputEvent::timestamp() const

    Returns the time at which the event happened, in milliseconds, or 0 when its sender gave none.

    Only the difference between the timestamps of two events means anything: Qt Quick's Flickable uses it to
    measure how fast a drag moved, and falls back to its own clock for events whose timestamp is 0. Nt's platform
    plugins do not set it yet, so their events have 0. Tests can set it to make simulated input independent of how
    fast the machine runs.

    \sa setTimestamp()
*/

/*!
    \fn void QInputEvent::setTimestamp(quint64 timestamp)

    Sets the time at which the event happened to \a timestamp, in milliseconds.

    \sa timestamp()
*/

QInputEvent::~QInputEvent() = default;

/*!
    \class QEventPoint
    \since 6.0
    \brief The QEventPoint class is one point of a pointer event: a finger, the tip of a pen, or the mouse.

    A QTouchEvent has a point for each finger on the screen; a QMouseEvent, QHoverEvent, QWheelEvent or QTabletEvent
    has one point. The point gives its position in the receiver, in the scene or window, and on the screen, where it
    went down and where it was in the previous event.

    \differences
    The grab positions are the press positions. Nt's platforms report positions, states and pressure; the velocity,
    area, rotation and normalized position are those that the sender of the event set. The setters marked internal
    are Nt's, for senders of events.
    \enddifferences

    \sa QPointerEvent
*/

/*!
    \enum QEventPoint::State

    What a point did. The States type is a typedef for \c{QFlags<State>}.

    \value Unknown Nothing is known.
    \value Stationary It stayed where it was.
    \value Pressed It went down.
    \value Updated It moved.
    \value Released It came up.
*/

/*!
    Constructs a point with the identifier \a pointId reported by \a device, in the Unknown state at the origin.
*/
QEventPoint::QEventPoint(int pointId, const QPointingDevice *device) : m_id(pointId), m_device(device) {}

/*!
    Constructs a point with the identifier \a pointId in \a state at \a scenePosition (also its position and press
    position) and \a globalPosition.
*/
QEventPoint::QEventPoint(int pointId, State state, const QPointF &scenePosition, const QPointF &globalPosition)
    : m_id(pointId), m_state(state), m_position(scenePosition), m_pressPosition(scenePosition),
      m_lastPosition(scenePosition), m_scenePosition(scenePosition), m_scenePressPosition(scenePosition),
      m_sceneLastPosition(scenePosition), m_globalPosition(globalPosition), m_globalPressPosition(globalPosition),
      m_globalLastPosition(globalPosition) {}

void QEventPoint::setTimestamp(ulong timestamp) {
    m_lastTimestamp = m_timestamp;
    m_timestamp = timestamp;
    if (m_state == Pressed || m_pressTimestamp == 0)
        m_pressTimestamp = timestamp;
}

/*!
    Returns \c true if this point and \a other have the same identifier, state, positions, pressure and device.
*/
bool QEventPoint::operator==(const QEventPoint &other) const noexcept {
    return m_id == other.m_id && m_state == other.m_state && m_device == other.m_device &&
           m_position == other.m_position && m_scenePosition == other.m_scenePosition &&
           m_globalPosition == other.m_globalPosition && m_pressure == other.m_pressure &&
           m_uniqueId == other.m_uniqueId;
}

/*!
    \class QPointerEvent
    \since 6.0
    \brief The QPointerEvent class is the base class of the events that have points: mouse, touch, tablet, hover and
    wheel events.

    A pointer event has a list of points() from one pointingDevice(). isBeginEvent(), isUpdateEvent() and
    isEndEvent() tell where the event is in a sequence, for any kind of pointer, so one handler can serve the mouse
    and a finger:

    \code
    bool Knob::event(QEvent *e) {
        if (auto *pointer = dynamic_cast<QPointerEvent *>(e)) {
            if (pointer->isBeginEvent())
                startTurning(pointer->points().first().position());
        }
        return QWidget::event(e);
    }
    \endcode

    \differences
    QEvent::setAccepted() is not virtual in Nt, so accepting through a QEvent pointer does not accept the points;
    setAccepted() through the QPointerEvent does. Grabbers belong to the event, not to the device, so they do not
    carry over to the next event of the sequence.
    \enddifferences

    \sa QSinglePointEvent, QTouchEvent, QEventPoint
*/

/*!
    Constructs a pointer event of \a type from \a device with the keyboard \a modifiers and \a points. A null
    \a device stands for QPointingDevice::primaryPointingDevice().
*/
QPointerEvent::QPointerEvent(Type type, const QPointingDevice *device, Qt::KeyboardModifiers modifiers,
                             const QList<QEventPoint> &points)
    : QInputEvent(type, device, modifiers), m_points(points) {
    for (QEventPoint &point : m_points)
        if (!point.device())
            point.setDevice(device);
}

/*!
    Destroys the event.
*/
QPointerEvent::~QPointerEvent() = default;

/*!
    Returns the device that produced the event.
*/
const QPointingDevice *QPointerEvent::pointingDevice() const { return static_cast<const QPointingDevice *>(device()); }

/*!
    \reimp

    Also sets the time of each point to \a timestamp.
*/
void QPointerEvent::setTimestamp(quint64 timestamp) {
    QInputEvent::setTimestamp(timestamp);
    for (QEventPoint &point : m_points)
        point.setTimestamp(static_cast<ulong>(timestamp));
}

/*!
    Returns the point with the identifier \a id, or \c nullptr if the event has none.
*/
QEventPoint *QPointerEvent::pointById(int id) {
    const auto it = std::find_if(m_points.begin(), m_points.end(), [id](const QEventPoint &p) { return p.id() == id; });
    return it == m_points.end() ? nullptr : &*it;
}

/*!
    Returns \c true if every point has an exclusive grabber.

    \sa setExclusiveGrabber()
*/
bool QPointerEvent::allPointsGrabbed() const {
    return std::all_of(m_points.cbegin(), m_points.cend(),
                       [this](const QEventPoint &p) { return exclusiveGrabber(p) != nullptr; });
}

/*!
    Returns \c true if every point is accepted.

    \sa setAccepted(), QEventPoint::setAccepted()
*/
bool QPointerEvent::allPointsAccepted() const {
    return std::all_of(m_points.cbegin(), m_points.cend(), [](const QEventPoint &p) { return p.isAccepted(); });
}

/*!
    Accepts the event and all its points if \a accept is \c true; otherwise ignores them.
*/
void QPointerEvent::setAccepted(bool accept) {
    QInputEvent::setAccepted(accept);
    for (QEventPoint &point : m_points)
        point.setAccepted(accept);
}

QPointerEvent::Grab *QPointerEvent::grabFor(int id, bool create) {
    for (Grab &grab : m_grabs)
        if (grab.id == id)
            return &grab;
    if (!create)
        return nullptr;
    m_grabs.append(Grab{id, nullptr, {}});
    return &m_grabs.last();
}

const QPointerEvent::Grab *QPointerEvent::grabFor(int id) const {
    for (const Grab &grab : m_grabs)
        if (grab.id == id)
            return &grab;
    return nullptr;
}

/*!
    Returns the object that took \a point for itself, or \c nullptr.

    \sa setExclusiveGrabber()
*/
QObject *QPointerEvent::exclusiveGrabber(const QEventPoint &point) const {
    const Grab *grab = grabFor(point.id());
    return grab ? grab->exclusive.data() : nullptr;
}

/*!
    Makes \a exclusiveGrabber take \a point for itself, or lets go of it if \a exclusiveGrabber is \c nullptr.
    The device emits QPointingDevice::grabChanged().
*/
void QPointerEvent::setExclusiveGrabber(const QEventPoint &point, QObject *exclusiveGrabber) {
    Grab *grab = grabFor(point.id(), true);
    QObject *old = grab->exclusive.data();
    if (old == exclusiveGrabber)
        return;
    grab->exclusive = exclusiveGrabber;
    auto *device = const_cast<QPointingDevice *>(pointingDevice());
    if (old)
        emit device->grabChanged(old, QPointingDevice::UngrabExclusive, this, point);
    if (exclusiveGrabber)
        emit device->grabChanged(exclusiveGrabber, QPointingDevice::GrabExclusive, this, point);
}

/*!
    Returns the objects that watch \a point.

    \sa addPassiveGrabber()
*/
QList<QPointer<QObject>> QPointerEvent::passiveGrabbers(const QEventPoint &point) const {
    const Grab *grab = grabFor(point.id());
    return grab ? grab->passive : QList<QPointer<QObject>>();
}

/*!
    Removes all the objects that watch \a point.
*/
void QPointerEvent::clearPassiveGrabbers(const QEventPoint &point) {
    if (Grab *grab = grabFor(point.id(), false))
        grab->passive.clear();
}

/*!
    Makes \a grabber watch \a point. Returns \c false if it already did.
*/
bool QPointerEvent::addPassiveGrabber(const QEventPoint &point, QObject *grabber) {
    Grab *grab = grabFor(point.id(), true);
    for (const QPointer<QObject> &existing : std::as_const(grab->passive))
        if (existing.data() == grabber)
            return false;
    grab->passive.append(QPointer<QObject>(grabber));
    emit const_cast<QPointingDevice *>(pointingDevice())
        ->grabChanged(grabber, QPointingDevice::GrabPassive, this, point);
    return true;
}

/*!
    Stops \a grabber from watching \a point. Returns \c false if it did not.
*/
bool QPointerEvent::removePassiveGrabber(const QEventPoint &point, QObject *grabber) {
    Grab *grab = grabFor(point.id(), false);
    if (!grab)
        return false;
    const qsizetype before = grab->passive.size();
    grab->passive.removeIf([grabber](const QPointer<QObject> &p) { return p.data() == grabber; });
    if (grab->passive.size() == before)
        return false;
    emit const_cast<QPointingDevice *>(pointingDevice())
        ->grabChanged(grabber, QPointingDevice::UngrabPassive, this, point);
    return true;
}

/*!
    \class QSinglePointEvent
    \since 6.0
    \brief The QSinglePointEvent class is the base class of the pointer events that have one point: mouse, hover,
    wheel, tablet, enter and native gesture events.

    \differences
    None beyond those of QPointerEvent.
    \enddifferences

    \sa QMouseEvent, QPointerEvent
*/

/*!
    Constructs an event of \a type from \a device with the one \a point, the \a button that caused it, the
    \a buttons that are down, the keyboard \a modifiers and the \a source of the event.
*/
QSinglePointEvent::QSinglePointEvent(Type type, const QPointingDevice *device, const QEventPoint &point,
                                     Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                                     Qt::MouseEventSource source)
    : QPointerEvent(type, device, modifiers, {point}), m_button(button), m_buttons(buttons), m_source(source) {}

/*!
    Constructs an event of \a type from \a device with one point at \a localPos in the receiver, \a scenePos in the
    window and \a globalPos on the screen, the \a button that caused it, the \a buttons that are down, the keyboard
    \a modifiers and the \a source of the event. The state of the point follows from the buttons: pressed when
    \a button went down, released when it came up, moved otherwise.
*/
QSinglePointEvent::QSinglePointEvent(Type type, const QPointingDevice *device, const QPointF &localPos,
                                     const QPointF &scenePos, const QPointF &globalPos, Qt::MouseButton button,
                                     Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                                     Qt::MouseEventSource source)
    : QPointerEvent(type, device, modifiers), m_button(button), m_buttons(buttons), m_source(source) {
    QEventPoint::State state = QEventPoint::Updated;
    if (button != Qt::NoButton)
        state = buttons.testFlag(button) ? QEventPoint::Pressed : QEventPoint::Released;
    else if (type == MouseButtonPress || type == TabletPress)
        state = QEventPoint::Pressed;
    else if (type == MouseButtonRelease || type == TabletRelease)
        state = QEventPoint::Released;
    QEventPoint point(0, state, scenePos, globalPos);
    point.setPosition(localPos);
    point.setPressPosition(localPos);
    point.setDevice(device ? device : QPointingDevice::primaryPointingDevice());
    mutablePoints().append(point);
}

/*!
    Destroys the event.
*/
QSinglePointEvent::~QSinglePointEvent() = default;

/*!
    Returns \c true if the event presses a button: button() is down in buttons().
*/
bool QSinglePointEvent::isBeginEvent() const { return m_button != Qt::NoButton && m_buttons.testFlag(m_button); }

/*!
    Returns \c true if the event moves the point while a button is down.
*/
bool QSinglePointEvent::isUpdateEvent() const { return m_button == Qt::NoButton && m_buttons != Qt::NoButton; }

/*!
    Returns \c true if the event releases a button: button() is no longer down in buttons().
*/
bool QSinglePointEvent::isEndEvent() const { return m_button != Qt::NoButton && !m_buttons.testFlag(m_button); }

/*!
    Returns the object that took the point for itself, or \c nullptr.
*/
QObject *QSinglePointEvent::exclusivePointGrabber() const { return exclusiveGrabber(points().first()); }

/*!
    Makes \a exclusiveGrabber take the point for itself.
*/
void QSinglePointEvent::setExclusivePointGrabber(QObject *exclusiveGrabber) {
    setExclusiveGrabber(points().first(), exclusiveGrabber);
}

/*!
    \class QMouseEvent
    \brief The QMouseEvent class contains parameters that describe a mouse event.

    Mouse events arrive when a mouse button is pressed or released
    (\c MouseButtonPress, \c MouseButtonRelease, \c MouseButtonDblClick) and when
    the mouse moves (\c MouseMove). Windows receive them in
    QWindow::mousePressEvent() and the related functions.

    \differences
    Nt's platforms report every mouse event from QPointingDevice::primaryPointingDevice(), with the scene position
    equal to the position in the window that received it.
    \enddifferences

    \sa QWindow, QWheelEvent, QSinglePointEvent
*/

/*!
    \since 6.0
    Constructs a mouse event of the given \a type at \a localPos, which is also its scene and global position.
    \a button is the button that caused the event, \a buttons the buttons that are down, \a modifiers the modifier
    keys and \a device the mouse.
*/
QMouseEvent::QMouseEvent(Type type, const QPointF &localPos, Qt::MouseButton button, Qt::MouseButtons buttons,
                         Qt::KeyboardModifiers modifiers, const QPointingDevice *device)
    : QSinglePointEvent(type, device, localPos, localPos, localPos, button, buttons, modifiers) {}

/*!
    Constructs a mouse event of the given \a type. \a localPos is the position in the
    receiving window, also its scene position, and \a globalPos the position on the screen. \a button is the
    button that caused the event, \a buttons the buttons that are down, \a modifiers the modifier keys and
    \a device the mouse.
*/
QMouseEvent::QMouseEvent(Type type, const QPointF &localPos, const QPointF &globalPos, Qt::MouseButton button,
                         Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers, const QPointingDevice *device)
    : QSinglePointEvent(type, device, localPos, localPos, globalPos, button, buttons, modifiers) {}

/*!
    \since 6.0
    Constructs a mouse event of the given \a type at \a localPos in the receiver, \a scenePos in the window and
    \a globalPos on the screen. \a button is the button that caused the event, \a buttons the buttons that are
    down, \a modifiers the modifier keys and \a device the mouse.
*/
QMouseEvent::QMouseEvent(Type type, const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos,
                         Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                         const QPointingDevice *device)
    : QSinglePointEvent(type, device, localPos, scenePos, globalPos, button, buttons, modifiers) {}

/*!
    \since 6.0
    Constructs a mouse event like the constructor above, synthesized from \a source.
    \a type, \a localPos, \a scenePos, \a globalPos, \a button, \a buttons, \a modifiers and \a device are as there.
*/
QMouseEvent::QMouseEvent(Type type, const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos,
                         Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                         Qt::MouseEventSource source, const QPointingDevice *device)
    : QSinglePointEvent(type, device, localPos, scenePos, globalPos, button, buttons, modifiers, source) {}

QMouseEvent::~QMouseEvent() = default;

/*!
    \class QHoverEvent
    \inmodule NtGui
    \since Nt 6.4
    \brief The QHoverEvent class carries the position of the mouse when it enters,
    leaves or moves over an item.

    Qt Quick sends hover events to items that accept hover events. The event type is
    QEvent::HoverEnter, QEvent::HoverLeave or QEvent::HoverMove.

    \differences
    The position given to the constructors is both the position in the receiver and the scene position.
    \enddifferences
*/

/*!
    Constructs a hover event of the given \a type. \a pos and \a globalPos are the
    current positions in the receiver and on the screen, \a oldPos the previous
    position in the receiver, \a modifiers the modifier keys and \a device the mouse.
*/
QHoverEvent::QHoverEvent(Type type, const QPointF &pos, const QPointF &globalPos, const QPointF &oldPos,
                         Qt::KeyboardModifiers modifiers, const QPointingDevice *device)
    : QSinglePointEvent(type, device, pos, pos, globalPos, Qt::NoButton, Qt::NoButton, modifiers), m_oldPos(oldPos) {}

/*!
    Constructs a hover event of the given \a type at \a pos with the previous position
    \a oldPos, the modifier keys \a modifiers and the mouse \a device. The global position is \a pos.
*/
QHoverEvent::QHoverEvent(Type type, const QPointF &pos, const QPointF &oldPos, Qt::KeyboardModifiers modifiers,
                         const QPointingDevice *device)
    : QHoverEvent(type, pos, pos, oldPos, modifiers, device) {}

/*!
    Destroys the event.
*/
QHoverEvent::~QHoverEvent() = default;

/*!
    \class QWheelEvent
    \brief The QWheelEvent class contains parameters that describe a wheel event.

    The angle delta is in eighths of a degree; a notch of a typical wheel is 120.

    \differences
    The platforms deliver wheel events with no phase, not inverted, from a wheel of
    QPointingDevice::primaryPointingDevice(); the phase, inverted flag and source are those given to the constructor.
    \enddifferences

    \sa QMouseEvent
*/

/*!
    Constructs a wheel event for a mouse at \a pos in the window and \a globalPos on the
    screen, with the scroll amounts \a pixelDelta and \a angleDelta, the pressed
    \a buttons and the \a modifiers.
*/
QWheelEvent::QWheelEvent(const QPointF &pos, const QPointF &globalPos, const QPoint &pixelDelta,
                         const QPoint &angleDelta, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers)
    : QWheelEvent(pos, globalPos, pixelDelta, angleDelta, buttons, modifiers, Qt::NoScrollPhase, false) {}

/*!
    \since 6.0
    Constructs a wheel event for a mouse at \a pos in the window and \a globalPos on the screen, with the scroll
    amounts \a pixelDelta and \a angleDelta, the pressed \a buttons and the \a modifiers, in the scrolling
    \a phase, \a inverted if the deltas are reversed from the device's direction, coming from \a source on
    \a device.
*/
QWheelEvent::QWheelEvent(const QPointF &pos, const QPointF &globalPos, const QPoint &pixelDelta,
                         const QPoint &angleDelta, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                         Qt::ScrollPhase phase, bool inverted, Qt::MouseEventSource source,
                         const QPointingDevice *device)
    : QSinglePointEvent(Wheel, device, pos, pos, globalPos, Qt::NoButton, buttons, modifiers, source),
      m_pixelDelta(pixelDelta), m_angleDelta(angleDelta), m_phase(phase), m_inverted(inverted) {
    point(0).setState(QEventPoint::Updated);
}

QWheelEvent::~QWheelEvent() = default;

/*!
    \fn QPoint QWheelEvent::pixelDelta() const

    Returns the scroll amount in pixels, or a null point if the device does not report pixels.
*/

/*!
    \fn QPoint QWheelEvent::angleDelta() const

    Returns the scroll amount in eighths of a degree.
*/

/*!
    \class QTabletEvent
    \since 6.0
    \brief The QTabletEvent class contains parameters that describe a tablet event: a stylus on a tablet or screen.

    Tablet events carry what a mouse event does and the pressure, tilt and rotation of the stylus. A widget that does
    not accept them gets the same input as mouse events.

    \differences
    Nt's platforms do not report tablets yet, so tablet events come only from the application itself.
    \enddifferences

    \sa QPointingDevice, QMouseEvent
*/

/*!
    Constructs a tablet event of \a type from \a device at \a pos in the receiver and \a globalPos on the screen,
    with the \a pressure, the tilts \a xTilt and \a yTilt, the \a tangentialPressure of an airbrush, the
    \a rotation of the stylus, its height \a z, the modifiers \a keyState, the \a button that caused the event and
    the \a buttons that are down.
*/
QTabletEvent::QTabletEvent(Type type, const QPointingDevice *device, const QPointF &pos, const QPointF &globalPos,
                           qreal pressure, float xTilt, float yTilt, float tangentialPressure, qreal rotation, float z,
                           Qt::KeyboardModifiers keyState, Qt::MouseButton button, Qt::MouseButtons buttons)
    : QSinglePointEvent(type, device, pos, pos, globalPos, button, buttons, keyState),
      m_tangentialPressure(tangentialPressure), m_xTilt(xTilt), m_yTilt(yTilt), m_z(z) {
    point(0).setPressure(pressure);
    point(0).setRotation(rotation);
}

/*!
    Destroys the event.
*/
QTabletEvent::~QTabletEvent() = default;

/*!
    \class QNativeGestureEvent
    \since 5.2
    \brief The QNativeGestureEvent class contains parameters that describe a gesture that the platform recognized,
    such as a pinch or a rotation on a touch pad.

    \differences
    Nt's platforms do not recognize gestures yet, so these events come only from the application itself.
    \enddifferences

    \sa QPointingDevice
*/

/*!
    Constructs a native gesture event of the kind \a type from \a device, made with \a fingerCount fingers, at
    \a localPos in the receiver, \a scenePos in the window and \a globalPos on the screen, with the amount \a value
    and the movement \a delta, as part of the sequence \a sequenceId.
*/
QNativeGestureEvent::QNativeGestureEvent(Qt::NativeGestureType type, const QPointingDevice *device, int fingerCount,
                                         const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos,
                                         qreal value, const QPointF &delta, quint64 sequenceId)
    : QSinglePointEvent(NativeGesture, device, localPos, scenePos, globalPos, Qt::NoButton, Qt::NoButton,
                        Qt::NoModifier),
      m_delta(delta), m_value(value), m_fingerCount(fingerCount), m_gestureType(type) {
    Q_UNUSED(sequenceId);
}

/*!
    Destroys the event.
*/
QNativeGestureEvent::~QNativeGestureEvent() = default;

/*!
    \class QKeyEvent
    \brief The QKeyEvent class describes a key event.

    Key events arrive as \c KeyPress and \c KeyRelease. key() is a Qt::Key value or
    a Latin-1 character, and text() holds the text that the key produces, if any.

    \differences
    There is no \c matches() and no \c keyCombination(). key() reports only
    the keys of Qt::Key. The native codes are those of X11 on the \c xcb
    platform and 0 elsewhere.
    \enddifferences

    \sa QWindow::keyPressEvent()
*/

/*!
    Constructs a key event of the given \a type for \a key with the \a modifiers
    down. \a text is the text the key produced, \a autorep tells that the event is
    an auto repeat, and \a count is the number of keys the event stands for.
*/

QKeyEvent::QKeyEvent(Type type, int key, Qt::KeyboardModifiers modifiers, const QString &text, bool autorep,
                     ushort count)
    : QInputEvent(type, modifiers), m_key(key), m_text(text), m_autorep(autorep), m_count(count) {}

/*!
    Constructs a key event as the other constructor does, with \a type, \a key, \a modifiers, \a text, \a autorep
    and \a count, and the codes of the platform: \a nativeScanCode, \a nativeVirtualKey and \a nativeModifiers.
*/
QKeyEvent::QKeyEvent(Type type, int key, Qt::KeyboardModifiers modifiers, quint32 nativeScanCode,
                     quint32 nativeVirtualKey, quint32 nativeModifiers, const QString &text, bool autorep, ushort count)
    : QInputEvent(type, modifiers), m_key(key), m_text(text), m_autorep(autorep), m_count(count),
      m_nativeScanCode(nativeScanCode), m_nativeVirtualKey(nativeVirtualKey), m_nativeModifiers(nativeModifiers) {}

QKeyEvent::~QKeyEvent() = default;

/*!
    \class QContextMenuEvent
    \inmodule NtGui
    \since 6.0
    \brief The QContextMenuEvent class contains parameters that describe a context menu event.

    A widget gets it, as a QEvent::ContextMenu event, when the user presses the right mouse button on it, or the
    Menu key while it has the focus. QWidget::contextMenuEvent() handles it, as the widget's
    Qt::ContextMenuPolicy says.

    \differences
    The event is sent when the right button is pressed, as on Linux and macOS in Qt; there is no setting to send it
    on the release.
    \enddifferences

    \sa QWidget::contextMenuEvent(), QWidget::setContextMenuPolicy()
*/

/*!
    Constructs an event for a menu asked for by \a reason at \a pos in the widget and \a globalPos on the screen,
    with the keyboard \a modifiers held.
*/
QContextMenuEvent::QContextMenuEvent(Reason reason, const QPoint &pos, const QPoint &globalPos,
                                     Qt::KeyboardModifiers modifiers)
    : QInputEvent(ContextMenu, modifiers), m_pos(pos), m_globalPos(globalPos), m_reason(reason) {}

/*!
    \overload

    Constructs an event for a menu asked for by \a reason at \a pos, which is also used as the global position.
*/
QContextMenuEvent::QContextMenuEvent(Reason reason, const QPoint &pos) : QContextMenuEvent(reason, pos, pos) {}

/*!
    Destroys the event.
*/
QContextMenuEvent::~QContextMenuEvent() = default;

/*!
    \class QDropEvent
    \inmodule NtGui
    \since 6.0
    \brief The QDropEvent class provides an event which is sent when a drag and drop action is completed.

    A widget that accepted the drag in its QWidget::dragEnterEvent() gets this event in QWidget::dropEvent() when the
    drag is dropped on it. Read the data from mimeData(), take dropAction() or set another of possibleActions() with
    setDropAction(), and accept the event; QDrag::exec() then returns the action.

    \differences
    Drags work within one program: a drag cannot leave it for another program, nor come from one. position() is a
    QPointF, as in Qt 6; there is no \c posF().
    \enddifferences

    \sa QDrag, QDragEnterEvent, QDragMoveEvent
*/

/*!
    Constructs a drop event at \a pos, of the given \a type, for \a data with the allowed \a actions, while
    \a buttons and \a modifiers are held. The proposed action is the first of \a actions among move, copy and link.
*/
QDropEvent::QDropEvent(const QPointF &pos, Qt::DropActions actions, const QMimeData *data, Qt::MouseButtons buttons,
                       Qt::KeyboardModifiers modifiers, Type type)
    : QEvent(type), m_pos(pos), m_actions(actions), m_data(data), m_buttons(buttons), m_modifiers(modifiers) {
    for (Qt::DropAction a : {Qt::MoveAction, Qt::CopyAction, Qt::LinkAction})
        if (actions & a) {
            m_proposed = a;
            break;
        }
    m_action = m_proposed;
    ignore();
}

/*!
    Destroys the event.
*/
QDropEvent::~QDropEvent() = default;

/*!
    \class QDragMoveEvent
    \inmodule NtGui
    \since 6.0
    \brief The QDragMoveEvent class provides an event which is sent while a drag and drop action is in progress.

    A widget that accepted the drag gets this event in QWidget::dragMoveEvent() each time the drag moves over it;
    accepting it, or ignoring it, says whether a drop there would be taken.

    \differences
    answerRect() is the point of the drag: the events come for every move.
    \enddifferences
*/

/*!
    Constructs a drag move event at \a pos, of the given \a type, for \a data with the allowed \a actions, while
    \a buttons and \a modifiers are held.
*/
QDragMoveEvent::QDragMoveEvent(const QPoint &pos, Qt::DropActions actions, const QMimeData *data,
                               Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers, Type type)
    : QDropEvent(QPointF(pos), actions, data, buttons, modifiers, type), m_rect(pos, QSize(1, 1)) {}

/*!
    Destroys the event.
*/
QDragMoveEvent::~QDragMoveEvent() = default;

/*!
    \class QDragEnterEvent
    \inmodule NtGui
    \since 6.0
    \brief The QDragEnterEvent class provides an event which is sent to a widget when a drag and drop action enters it.

    A widget that accepts drops gets this event in QWidget::dragEnterEvent() when a drag comes over it. It accepts
    the event, usually after looking at the formats of mimeData(), to get the move and drop events that follow.

    \differences
    None, apart from those of QDropEvent.
    \enddifferences
*/

/*!
    Constructs a drag enter event at \a pos for \a data with the allowed \a actions, while \a buttons and
    \a modifiers are held.
*/
QDragEnterEvent::QDragEnterEvent(const QPoint &pos, Qt::DropActions actions, const QMimeData *data,
                                 Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers)
    : QDragMoveEvent(pos, actions, data, buttons, modifiers, DragEnter) {}

/*!
    Destroys the event.
*/
QDragEnterEvent::~QDragEnterEvent() = default;

/*!
    \class QDragLeaveEvent
    \inmodule NtGui
    \since 6.0
    \brief The QDragLeaveEvent class provides an event that is sent to a widget when a drag and drop action leaves it.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs a drag leave event.
*/
QDragLeaveEvent::QDragLeaveEvent() : QEvent(DragLeave) {}

/*!
    Destroys the event.
*/
QDragLeaveEvent::~QDragLeaveEvent() = default;

/*!
    \since 6.0

    Returns \c true if the key and modifiers of the event are one of the bindings of the standard key \a key,
    such as QKeySequence::Copy for Ctrl+C.

    \sa QKeySequence::keyBindings()
*/
bool QKeyEvent::matches(QKeySequence::StandardKey key) const {
    const int combination = (m_key | modifiers().toInt()) & ~static_cast<int>(Qt::KeypadModifier);
    const QList<QKeySequence> bindings = QKeySequence::keyBindings(key);
    for (const QKeySequence &binding : bindings)
        if (binding.count() == 1 && binding[0] == combination)
            return true;
    return false;
}

/*!
    \fn int QKeyEvent::key() const

    Returns the code of the key that was pressed or released, a value of Qt::Key.
*/

/*!
    \fn QString QKeyEvent::text() const

    Returns the text the key produced, which is empty for keys such as Shift.
*/

/*!
    \fn bool QKeyEvent::isAutoRepeat() const

    Returns \c true if the event comes from the key being held down.
*/

/*!
    \fn int QKeyEvent::count() const

    Returns the number of keys the event stands for.
*/

/*!
    \class QFocusEvent
    \brief The QFocusEvent class contains event parameters for widget and window focus events.

    Focus events arrive as \c FocusIn when a window gets the keyboard focus and as
    \c FocusOut when it loses it.

    \differences
    There is no focus reason.
    \enddifferences

    \sa QWindow::focusInEvent()
*/

/*!
    \fn QFocusEvent::QFocusEvent(Type type, Qt::FocusReason reason)

    Constructs a focus event of the given \a type, \c FocusIn or \c FocusOut, for the given \a reason.
*/

QFocusEvent::~QFocusEvent() = default;

/*!
    \fn bool QFocusEvent::gotFocus() const

    Returns \c true for a \c FocusIn event.
*/

/*!
    \fn bool QFocusEvent::lostFocus() const

    Returns \c true for a \c FocusOut event.
*/

/*!
    \fn Qt::FocusReason QFocusEvent::reason() const

    Returns why the focus changed.
*/

/*!
    \class QHelpEvent
    \brief The QHelpEvent class asks a widget for the help it has at a position, such as a tool tip.

    A window sends a QHelpEvent of the type QEvent::ToolTip to the widget under the mouse when the mouse has rested
    there for a moment. A widget that has something to show for the position shows it and accepts the event; one that does
    not ignores it, and the event goes on to its parent. Reimplement QWidget::event() to show a tool tip that depends on
    the position, as a table does for its cells:

    \code
    bool MyWidget::event(QEvent *event)
    {
        if (event->type() == QEvent::ToolTip) {
            auto *help = static_cast<QHelpEvent *>(event);
            QToolTip::showText(help->globalPos(), describe(help->pos()), this);
            return true;
        }
        return QWidget::event(event);
    }
    \endcode

    \differences
    There is no \c WhatsThis event type, and the position is a QPoint.
    \enddifferences

    \sa QEvent, QMouseEvent
*/

/*!
    \fn QHelpEvent::QHelpEvent(Type type, const QPoint &pos, const QPoint &globalPos)

    Constructs a help event of the given \a type for a mouse at \a pos in the widget and \a globalPos on the screen.
*/

QHelpEvent::~QHelpEvent() = default;

/*!
    \fn int QHelpEvent::x() const

    Returns the x coordinate of the position in the widget.
*/

/*!
    \fn int QHelpEvent::y() const

    Returns the y coordinate of the position in the widget.
*/

/*!
    \fn int QHelpEvent::globalX() const

    Returns the x coordinate of the position on the screen.
*/

/*!
    \fn int QHelpEvent::globalY() const

    Returns the y coordinate of the position on the screen.
*/

/*!
    \fn QPoint QHelpEvent::pos() const

    Returns the position in the widget.
*/

/*!
    \fn QPoint QHelpEvent::globalPos() const

    Returns the position on the screen.
*/

/*!
    \class QEnterEvent
    \brief The QEnterEvent class contains parameters that describe an enter event.

    A window receives it when the mouse enters it.

    \differences
    The constructor without a scene position uses the position in the receiver as the scene position.
    \enddifferences

    \sa QMouseEvent
*/

/*!
    \fn QEnterEvent::QEnterEvent(const QPointF &localPos, const QPointF &globalPos)

    Constructs an enter event for a mouse at \a localPos in the window and \a globalPos on the screen.
*/

/*!
    \since 6.0
    Constructs an enter event for \a device at \a localPos in the receiver, \a scenePos in the window and
    \a globalPos on the screen.
*/
QEnterEvent::QEnterEvent(const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos,
                         const QPointingDevice *device)
    : QSinglePointEvent(Enter, device, localPos, scenePos, globalPos, Qt::NoButton, Qt::NoButton, Qt::NoModifier) {}

QEnterEvent::~QEnterEvent() = default;

/*!
    \class QPaintEvent
    \brief The QPaintEvent class contains event parameters for paint events.

    A paint event asks a window to paint the part of itself that the region names.
    QPaintDeviceWindow sends it.

    \sa QRasterWindow, QPainter
*/

/*!
    \fn QPaintEvent::QPaintEvent(const QRegion &paintRegion)

    Constructs a paint event for \a paintRegion.
*/

/*!
    \fn QPaintEvent::QPaintEvent(const QRect &paintRect)
    \overload

    Constructs a paint event for \a paintRect.
*/

QPaintEvent::~QPaintEvent() = default;

/*!
    \fn const QRegion &QPaintEvent::region() const

    Returns the region that needs painting.
*/

/*!
    \fn QRect QPaintEvent::rect() const

    Returns the smallest rectangle that contains the region.
*/

/*!
    \class QExposeEvent
    \brief The QExposeEvent class contains event parameters for expose events.

    The window system sends an expose event when part of a window becomes visible
    and its contents have to be drawn again.

    \sa QWindow::exposeEvent()
*/

/*!
    \fn QExposeEvent::QExposeEvent(const QRegion &exposeRegion)

    Constructs an expose event for \a exposeRegion.
*/

QExposeEvent::~QExposeEvent() = default;

/*!
    \fn const QRegion &QExposeEvent::region() const

    Returns the region that became visible.
*/

/*!
    \class QResizeEvent
    \brief The QResizeEvent class contains event parameters for resize events.

    \sa QWindow::resizeEvent()
*/

/*!
    \fn QResizeEvent::QResizeEvent(const QSize &size, const QSize &oldSize)

    Constructs a resize event for a window that changed from \a oldSize to \a size.
*/

QResizeEvent::~QResizeEvent() = default;

/*!
    \fn const QSize &QResizeEvent::size() const

    Returns the new size.
*/

/*!
    \fn const QSize &QResizeEvent::oldSize() const

    Returns the old size.
*/

/*!
    \class QMoveEvent
    \brief The QMoveEvent class contains event parameters for move events.

    \sa QWindow::moveEvent()
*/

/*!
    \fn QMoveEvent::QMoveEvent(const QPoint &pos, const QPoint &oldPos)

    Constructs a move event for a window that moved from \a oldPos to \a pos.
*/

QMoveEvent::~QMoveEvent() = default;

/*!
    \fn const QPoint &QMoveEvent::pos() const

    Returns the new position.
*/

/*!
    \fn const QPoint &QMoveEvent::oldPos() const

    Returns the old position.
*/

/*!
    \class QShowEvent
    \brief The QShowEvent class provides an event that is sent when a window is shown.

    \sa QWindow::showEvent()
*/

/*!
    \fn QShowEvent::QShowEvent()

    Constructs the event.
*/

QShowEvent::~QShowEvent() = default;

/*!
    \class QActionEvent
    \brief The QActionEvent class provides an event that is sent when an action of a widget is added, removed or changed.

    A widget that shows its actions, such as a menu, handles it in QWidget::actionEvent().

    \sa QAction, QWidget::actionEvent()
*/

/*!
    Constructs the event of the given \a type, which is \c ActionAdded, \c ActionRemoved or \c ActionChanged, for the
    \a action. For \c ActionAdded, \a before is the action that the new one is in front of; \c nullptr if it is last.
*/
QActionEvent::QActionEvent(int type, QAction *action, QAction *before)
    : QEvent(static_cast<Type>(type)), m_action(action), m_before(before) {}

QActionEvent::~QActionEvent() = default;

/*!
    \fn QAction *QActionEvent::action() const

    Returns the action that was added, removed or changed.
*/

/*!
    \fn QAction *QActionEvent::before() const

    Returns the action that the added action is in front of, or \c nullptr.
*/

/*!
    \class QHideEvent
    \brief The QHideEvent class provides an event that is sent when a window is hidden.

    \sa QWindow::hideEvent()
*/

/*!
    \fn QHideEvent::QHideEvent()

    Constructs the event.
*/

QHideEvent::~QHideEvent() = default;

/*!
    \class QCloseEvent
    \brief The QCloseEvent class contains parameters that describe a close event.

    The event is sent when the user asks to close a window, for example with the
    close button of its frame. A window that ignores the event, with
    \c{event->ignore()}, stays open.

    \sa QWindow::closeEvent()
*/

/*!
    \fn QCloseEvent::QCloseEvent()

    Constructs a close event, which starts out accepted.
*/

QCloseEvent::~QCloseEvent() = default;

/*!
    \class QTouchEvent
    \brief The QTouchEvent class describes the fingers on a touch screen.

    \differences
    The android platform delivers touch input: every finger, to the window on top. A widget gets the events if it
    sets Qt::WA_AcceptTouchEvents and accepts the TouchBegin event in event(); other widgets get the first finger as
    the mouse. The other platforms have no touch screens, so there the events come only from the application itself.
    target() is always \c nullptr, and there is no gesture recognition (QGesture, QPinchGesture). The constructor
    that takes modifiers without a device is Nt's.
    \enddifferences
*/

/*!
    \typedef QTouchEvent::TouchPoint

    Another name of QEventPoint, which Qt 6 keeps for code written for Qt 5.
*/

/*!
    \since 6.0
    Constructs a touch event of \a eventType from \a device with \a modifiers and \a touchPoints. A null \a device
    stands for QPointingDevice::primaryPointingDevice().
*/
QTouchEvent::QTouchEvent(Type eventType, const QPointingDevice *device, Qt::KeyboardModifiers modifiers,
                         const QList<QEventPoint> &touchPoints)
    : QPointerEvent(eventType, device, modifiers, touchPoints) {}

/*!
    Constructs a touch event of \a eventType from \a device with \a modifiers and \a touchPoints. Qt 6 keeps it for
    code written for Qt 5: \a touchPointStates is ignored, since the points carry their states.
*/
QTouchEvent::QTouchEvent(Type eventType, const QPointingDevice *device, Qt::KeyboardModifiers modifiers,
                         QEventPoint::States touchPointStates, const QList<QEventPoint> &touchPoints)
    : QPointerEvent(eventType, device, modifiers, touchPoints) {
    Q_UNUSED(touchPointStates);
}

/*!
    Constructs a touch event of \a eventType with \a modifiers and \a touchPoints, from
    QPointingDevice::primaryPointingDevice().
*/
QTouchEvent::QTouchEvent(Type eventType, Qt::KeyboardModifiers modifiers, const QList<QEventPoint> &touchPoints)
    : QPointerEvent(eventType, nullptr, modifiers, touchPoints) {}

/*!
    Destroys the event.
*/
QTouchEvent::~QTouchEvent() = default;

/*!
    Returns the states of all the points, combined.
*/
Qt::TouchPointStates QTouchEvent::touchPointStates() const {
    Qt::TouchPointStates states;
    for (const QEventPoint &p : points())
        states |= static_cast<Qt::TouchPointState>(p.state());
    return states;
}

/*!
    \class QShortcutEvent
    \inmodule NtGui
    \since 6.0
    \brief The QShortcutEvent class tells a widget that a shortcut it grabbed was pressed.

    QWidget::grabShortcut() grabs a key sequence; when it is pressed in the window, the widget gets this event with
    the id that grabShortcut() returned.

    \differences
    A shortcut is never ambiguous: the first widget that has it gets it.
    \enddifferences
*/

/*!
    Constructs a shortcut event for \a key and the shortcut \a id; \a ambiguous says whether other widgets have it.
*/
QShortcutEvent::QShortcutEvent(const QKeySequence &key, int id, bool ambiguous)
    : QEvent(QEvent::Shortcut), m_key(key), m_id(id), m_ambiguous(ambiguous) {}

/*!
    Destroys the event.
*/
QShortcutEvent::~QShortcutEvent() = default;

/*!
    \class QInputMethodEvent
    \since 6.0
    \brief The QInputMethodEvent class carries text from an input method to a widget.

    An input method, such as one for Chinese or a virtual keyboard, sends the text it is composing as the preedit
    string, and the text the user settled on as the commit string, which may replace text before the cursor.
    QWidget::inputMethodEvent() receives it.

    \code
    void Editor::inputMethodEvent(QInputMethodEvent *event)
    {
        insert(event->commitString());
        event->accept();
    }
    \endcode

    \differences
    The input method of the platform that sends these events is the one that QT_IM_MODULE names, such as the virtual
    keyboard of Nt Virtual Keyboard; without one, an application or a test sends them.
    \enddifferences
*/

/*!
    \enum QInputMethodEvent::AttributeType

    What an attribute of the preedit string says.

    \value TextFormat The format of a part of it.
    \value Cursor Where the cursor is, and whether it is shown.
    \value Language The language of a part of it.
    \value Ruby A ruby annotation.
    \value Selection A selection to make in the text of the widget.
    \value MimeData Data for a part of it.
*/

/*!
    \class QInputMethodEvent::Attribute
    \brief The Attribute class is something an input method says about its preedit string.

    \differences
    The editors of Nt draw the preedit string underlined at the cursor and read only its Cursor attribute.
    \enddifferences
*/

/*!
    \fn QInputMethodEvent::Attribute::Attribute(AttributeType typ, int s, int l, QVariant val)

    Constructs an attribute of type \a typ for the \a l characters from \a s, with the value \a val.
*/

/*!
    \fn QInputMethodEvent::Attribute::Attribute(AttributeType typ, int s, int l)
    \overload

    Constructs an attribute of type \a typ for the \a l characters from \a s, without a value.
*/

/*!
    \variable QInputMethodEvent::Attribute::type
    \brief What the attribute says.
*/

/*!
    \variable QInputMethodEvent::Attribute::start
    \brief Where in the preedit string the attribute starts.
*/

/*!
    \variable QInputMethodEvent::Attribute::length
    \brief How many characters the attribute covers.
*/

/*!
    \variable QInputMethodEvent::Attribute::value
    \brief The value of the attribute, such as a QTextCharFormat.
*/

/*!
    Constructs an event with no preedit string and no commit string.
*/
QInputMethodEvent::QInputMethodEvent() : QEvent(QEvent::InputMethod) {}

/*!
    Constructs an event with the preedit string \a preeditText and its \a attributes.
*/
QInputMethodEvent::QInputMethodEvent(const QString &preeditText, const QList<Attribute> &attributes)
    : QEvent(QEvent::InputMethod), m_preedit(preeditText), m_attributes(attributes) {}

/*!
    Destroys the event.
*/
QInputMethodEvent::~QInputMethodEvent() = default;

/*!
    Sets the text to insert to \a commitString, in the place of the \a replaceLength characters that start
    \a replaceFrom characters from the cursor; \a replaceFrom may be negative.
*/
void QInputMethodEvent::setCommitString(const QString &commitString, int replaceFrom, int replaceLength) {
    m_commit = commitString;
    m_replaceFrom = replaceFrom;
    m_replaceLength = replaceLength;
}

/*!
    \fn const QList<QInputMethodEvent::Attribute> &QInputMethodEvent::attributes() const

    Returns the attributes of the preedit string.
*/

/*!
    \fn const QString &QInputMethodEvent::preeditString() const

    Returns the text the input method is composing.
*/

/*!
    \fn const QString &QInputMethodEvent::commitString() const

    Returns the text to insert.
*/

/*!
    \fn int QInputMethodEvent::replacementStart() const

    Returns where the text to replace starts, relative to the cursor.
*/

/*!
    \fn int QInputMethodEvent::replacementLength() const

    Returns how many characters of the text the commit string replaces.
*/

/*!
    \class QInputMethodQueryEvent
    \since 5.0
    \brief The QInputMethodQueryEvent class asks the object that takes text about it, for an input method.

    An input method sends it to QGuiApplication::focusObject() to learn what the object holds: the text around the
    cursor, where the cursor is drawn, what kind of text it takes. The object answers with setValue() for each query;
    QWidget does that with QWidget::inputMethodQuery().

    \code
    QInputMethodQueryEvent query(Qt::ImSurroundingText | Qt::ImCursorPosition);
    QCoreApplication::sendEvent(QGuiApplication::focusObject(), &query);
    const QString text = query.value(Qt::ImSurroundingText).toString();
    \endcode
*/

/*!
    Constructs an event that asks for the properties \a queries.
*/
QInputMethodQueryEvent::QInputMethodQueryEvent(Qt::InputMethodQueries queries)
    : QEvent(QEvent::InputMethodQuery), m_queries(queries) {}

/*!
    Destroys the event.
*/
QInputMethodQueryEvent::~QInputMethodQueryEvent() = default;

/*!
    Answers the query \a query with \a value.
*/
void QInputMethodQueryEvent::setValue(Qt::InputMethodQuery query, const QVariant &value) {
    for (Answer &answer : m_values) {
        if (answer.query == query) {
            answer.value = value;
            return;
        }
    }
    m_values.append(Answer{query, value});
}

/*!
    Returns the answer to the query \a query, or an invalid QVariant if there is none.
*/
QVariant QInputMethodQueryEvent::value(Qt::InputMethodQuery query) const {
    for (const Answer &answer : m_values) {
        if (answer.query == query)
            return answer.value;
    }
    return QVariant();
}

/*!
    \class QWindowStateChangeEvent
    \brief The QWindowStateChangeEvent class carries the state that a window had before it was minimized, maximized,
    made full screen or restored.

    A widget gets it in QWidget::changeEvent() with the type QEvent::WindowStateChange; QWidget::windowState() is the
    new state.

    \differences
    None.
    \enddifferences
*/

/*!
    \fn QWindowStateChangeEvent::QWindowStateChangeEvent(Qt::WindowStates oldState, bool isOverride)

    Constructs an event for a change from \a oldState. \a isOverride tells that the change replaced a state that
    the application had asked for.
*/

/*!
    Destroys the event.
*/
QWindowStateChangeEvent::~QWindowStateChangeEvent() = default;

/*!
    \class QStatusTipEvent
    \brief The QStatusTipEvent class carries the text to show in a status bar.

    A widget whose status tip is set sends it up its parents when the mouse enters and leaves it; QMainWindow shows
    the text in its status bar.

    \differences
    None.
    \enddifferences

    \sa QStatusBar
*/

/*!
    \fn QStatusTipEvent::QStatusTipEvent(const QString &tip)

    Constructs an event with the text \a tip.
*/

/*!
    Destroys the event.
*/
QStatusTipEvent::~QStatusTipEvent() = default;

/*!
    \class QWhatsThisClickedEvent
    \brief The QWhatsThisClickedEvent class carries the target of a link clicked in a "What's This?" text.

    \differences
    Nt shows no "What's This?" texts yet, so only the application sends the event.
    \enddifferences
*/

/*!
    \fn QWhatsThisClickedEvent::QWhatsThisClickedEvent(const QString &href)

    Constructs an event for a link to \a href.
*/

/*!
    Destroys the event.
*/
QWhatsThisClickedEvent::~QWhatsThisClickedEvent() = default;

/*!
    \class QFileOpenEvent
    \brief The QFileOpenEvent class carries a file or URL that the system asks the application to open.

    \differences
    Nt's platforms do not send it yet: on macOS the files of the Finder reach the application through its arguments.
    \enddifferences
*/

/*!
    Constructs an event asking to open the local \a file.
*/
QFileOpenEvent::QFileOpenEvent(const QString &file)
    : QEvent(FileOpen), m_file(file), m_url(QUrl::fromLocalFile(file)) {}

/*!
    Constructs an event asking to open \a url.
*/
QFileOpenEvent::QFileOpenEvent(const QUrl &url) : QEvent(FileOpen), m_file(url.toLocalFile()), m_url(url) {}

/*!
    Destroys the event.
*/
QFileOpenEvent::~QFileOpenEvent() = default;

/*!
    Opens file() in \a file with the mode \a flags. Returns \c true if it opened.
*/
bool QFileOpenEvent::openFile(QFile &file, QIODevice::OpenMode flags) const {
    file.setFileName(m_file);
    return file.open(flags);
}

/*!
    \class QIconDragEvent
    \brief The QIconDragEvent class tells that the icon of a window started to be dragged.

    The event starts ignored; a widget accepts it when it starts a drag of its own.

    \differences
    Nt's platforms do not send it.
    \enddifferences
*/

/*!
    \fn QIconDragEvent::QIconDragEvent()

    Constructs the event, ignored.
*/

/*!
    Destroys the event.
*/
QIconDragEvent::~QIconDragEvent() = default;

/*!
    \class QToolBarChangeEvent
    \brief The QToolBarChangeEvent class tells that the tool bar button of a window was toggled.

    \differences
    Nt's platforms do not send it: windows have no tool bar button.
    \enddifferences
*/

/*!
    \fn QToolBarChangeEvent::QToolBarChangeEvent(bool shown)

    Constructs the event; \a shown tells whether the tool bar should be shown.
*/

/*!
    Destroys the event.
*/
QToolBarChangeEvent::~QToolBarChangeEvent() = default;

/*!
    \class QPlatformSurfaceEvent
    \since 5.5
    \brief The QPlatformSurfaceEvent class tells that the native surface of a window was created or is about to be
    destroyed.

    \differences
    Nt's windows do not send it yet.
    \enddifferences
*/

/*!
    \fn QPlatformSurfaceEvent::QPlatformSurfaceEvent(SurfaceEventType surfaceEventType)

    Constructs an event for \a surfaceEventType.
*/

/*!
    Destroys the event.
*/
QPlatformSurfaceEvent::~QPlatformSurfaceEvent() = default;

/*!
    \class QScrollPrepareEvent
    \since 4.8
    \brief The QScrollPrepareEvent class asks the target of a scroller for the area to scroll.

    The event starts ignored; the target fills in its viewport size, content range and position, and accepts it.

    \differences
    Nt has no QScroller yet, so only the application sends the event.
    \enddifferences

    \sa QScrollEvent
*/

/*!
    \fn QScrollPrepareEvent::QScrollPrepareEvent(const QPointF &startPos)

    Constructs the event for a scroll that starts at \a startPos, ignored.
*/

/*!
    Destroys the event.
*/
QScrollPrepareEvent::~QScrollPrepareEvent() = default;

/*!
    \class QScrollEvent
    \since 4.8
    \brief The QScrollEvent class asks the target of a scroller to move its content.

    \differences
    Nt has no QScroller yet, so only the application sends the event.
    \enddifferences

    \sa QScrollPrepareEvent
*/

/*!
    \fn QScrollEvent::QScrollEvent(const QPointF &contentPos, const QPointF &overshoot, ScrollState scrollState)

    Constructs the event moving the content to \a contentPos, past its end by \a overshoot, at \a scrollState.
*/

/*!
    Destroys the event.
*/
QScrollEvent::~QScrollEvent() = default;

/*!
    \class QApplicationStateChangeEvent
    \since 5.2
    \brief The QApplicationStateChangeEvent class carries the new state of the application.

    QGuiApplication sends it to itself when QGuiApplication::applicationState() changes.

    \differences
    None.
    \enddifferences
*/

/*!
    \fn QApplicationStateChangeEvent::QApplicationStateChangeEvent(Qt::ApplicationState state)

    Constructs the event for the new \a state.
*/

/*!
    Destroys the event.
*/
QApplicationStateChangeEvent::~QApplicationStateChangeEvent() = default;

/*!
    \class QChildWindowEvent
    \since 6.7
    \brief The QChildWindowEvent class carries a child window that was added to or removed from a window.

    \differences
    Nt's windows do not send it yet.
    \enddifferences
*/

/*!
    \fn QChildWindowEvent::QChildWindowEvent(Type type, QWindow *childWindow)

    Constructs an event of \a type, QEvent::ChildWindowAdded or QEvent::ChildWindowRemoved, for \a childWindow.
*/

/*!
    Destroys the event.
*/
QChildWindowEvent::~QChildWindowEvent() = default;
