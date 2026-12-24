// MIT License - see LICENSE
// The pointer handlers of QtQuick: TapHandler, DragHandler, HoverHandler, PointHandler, WheelHandler and
// PinchHandler. Their bases, and the window's side, are in qquickpointerhandler.cpp.
#include "qquickpointerhandler_p.h"

#include "qquickitem_p.h"

#include <QtCore/qline.h>
#include <QtCore/qmath.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>
#include <QtGui/qtransform.h>

#include <algorithm>
#include <cmath>

namespace {

// What Qt's style hints give for the press and hold interval, which Nt's QStyleHints lacks, in seconds.
constexpr qreal defaultLongPress = 0.8;

int doubleClickInterval() {
    const QStyleHints *hints = QGuiApplication::styleHints();
    return hints ? hints->mouseDoubleClickInterval() : 400;
}

int doubleClickDistance() {
    const QStyleHints *hints = QGuiApplication::styleHints();
    return hints ? hints->startDragDistance() : 10;
}

int milliseconds(qreal seconds) { return static_cast<int>(std::lround(std::max<qreal>(0, seconds) * 1000)); }

qreal normalizedAngle(qreal degrees) {
    while (degrees > 180)
        degrees -= 360;
    while (degrees <= -180)
        degrees += 360;
    return degrees;
}

qreal angleOf(const QList<QEventPoint> &points) {
    if (points.size() < 2)
        return 0;
    const QPointF d = points.at(1).scenePosition() - points.at(0).scenePosition();
    return qRadiansToDegrees(std::atan2(d.y(), d.x()));
}

qreal spreadOf(const QList<QEventPoint> &points, const QPointF &centroid) {
    if (points.isEmpty())
        return 0;
    qreal sum = 0;
    for (const QEventPoint &p : points)
        sum += QLineF(centroid, p.scenePosition()).length();
    return sum / static_cast<qreal>(points.size());
}

QPointF inParentOf(const QQuickItem *item, const QPointF &scenePos) {
    const QQuickItem *parent = item->parentItem();
    return parent ? parent->mapFromScene(scenePos) : scenePos;
}

} // namespace

void QtQuickPrivate::transformItemAround(QQuickItem *item, const QPointF &itemPoint, const QPointF &parentPoint,
                                         qreal scale, qreal rotation, bool moveX, bool moveY) {
    item->setScale(scale);
    item->setRotation(rotation);
    const QPointF o = QQuickItemPrivate::get(item)->computeTransformOrigin();
    QTransform t;
    t.translate(o.x(), o.y());
    t.rotate(rotation);
    t.scale(scale, scale);
    t.translate(-o.x(), -o.y());
    const QPointF pos = parentPoint - t.map(itemPoint);
    item->setPosition(QPointF(moveX ? pos.x() : item->x(), moveY ? pos.y() : item->y()));
}

/*
    \qmltype TapHandler
    \inqmlmodule QtQuick
    \brief Handler for taps and clicks.

    A TapHandler reacts to taps of a touch screen and clicks of a mouse on its parent item, without the item
    having to take mouse input itself. It counts taps that follow each other closely, and tells of a long press:

    \code
    Rectangle {
        width: 80; height: 40
        color: tap.pressed ? "gray" : "white"
        TapHandler {
            id: tap
            onTapped: (eventPoint, button) => console.log("tap at", eventPoint.position.x)
            onDoubleTapped: console.log("double")
            onLongPressed: console.log("long")
        }
    }
    \endcode

    With the default gesturePolicy, \c TapHandler.DragThreshold, the handler only watches the point: an item or
    handler that takes the press still gets it, and a drag past dragThreshold cancels the tap.
    \c TapHandler.WithinBounds, \c ReleaseWithinBounds and \c DragWithinBounds take the point for the handler alone.

    \differences
    A second tap counts when it comes within QStyleHints::mouseDoubleClickInterval() and
    QStyleHints::startDragDistance() of the first, since Nt has no mouseDoubleClickDistance(); the default
    longPressThreshold is 0.8 seconds. The event point passed to the signals has \c position,
    \c scenePosition, \c globalPosition, \c pressPosition, \c scenePressPosition, \c id, \c state,
    \c pressure and \c accepted, and no \c velocity, \c timeHeld or \c device. Items that filter the
    events of their children, such as Flickable, do not see the events given to handlers.
    \enddifferences
*/

QQuickTapHandler::QQuickTapHandler(QQuickItem *parent) : QQuickSinglePointHandler(parent) {
    m_longPressTimer.setSingleShot(true);
    connect(&m_longPressTimer, &QTimer::timeout, this, [this] {
        if (!m_pressed)
            return;
        m_longPressed = true;
        setTimeHeld(static_cast<qreal>(m_held.elapsed()) / 1000.0);
        emit longPressed();
    });
    m_heldTimer.setInterval(16);
    connect(&m_heldTimer, &QTimer::timeout, this, [this] {
        if (m_pressed)
            setTimeHeld(static_cast<qreal>(m_held.elapsed()) / 1000.0);
    });
    m_exclusiveTimer.setSingleShot(true);
    connect(&m_exclusiveTimer, &QTimer::timeout, this, &QQuickTapHandler::emitExclusive);
}

qreal QQuickTapHandler::longPressThreshold() const {
    return m_longPressThreshold < 0 ? defaultLongPress : m_longPressThreshold;
}

void QQuickTapHandler::setLongPressThreshold(qreal seconds) {
    if (m_longPressThreshold >= 0 && qFuzzyCompare(m_longPressThreshold, seconds))
        return;
    m_longPressThreshold = std::max<qreal>(0, seconds);
    emit longPressThresholdChanged();
}

void QQuickTapHandler::resetLongPressThreshold() {
    if (m_longPressThreshold < 0)
        return;
    m_longPressThreshold = -1;
    emit longPressThresholdChanged();
}

void QQuickTapHandler::setGesturePolicy(GesturePolicy policy) {
    if (m_policy == policy)
        return;
    m_policy = policy;
    emit gesturePolicyChanged();
}

void QQuickTapHandler::setExclusiveSignals(ExclusiveSignals signalSet) {
    if (m_exclusive == signalSet)
        return;
    m_exclusive = signalSet;
    emit exclusiveSignalsChanged();
}

void QQuickTapHandler::setTimeHeld(qreal seconds) {
    if (qFuzzyCompare(m_timeHeld, seconds))
        return;
    m_timeHeld = seconds;
    emit timeHeldChanged();
}

void QQuickTapHandler::setPressed(bool pressed, bool cancel, const QEventPoint &point) {
    if (m_pressed == pressed)
        return;
    m_pressed = pressed;
    if (pressed) {
        m_held.start();
        setTimeHeld(0);
        if (longPressThreshold() > 0)
            m_longPressTimer.start(milliseconds(longPressThreshold()));
        m_heldTimer.start();
    } else {
        m_longPressTimer.stop();
        m_heldTimer.stop();
        setTimeHeld(-1);
    }
    setActive(pressed);
    emit pressedChanged();
    if (cancel)
        emit canceled(localPoint(point));
}

void QQuickTapHandler::handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) {
    const bool inside = parentContains(point.scenePosition());
    switch (point.state()) {
    case QEventPoint::Pressed:
        if (m_pressed)
            return;
        // Only watch the point, or take it for this handler alone.
        if (m_policy == DragThreshold || !setExclusiveGrab(event, point))
            setPassiveGrab(event, point);
        m_pressButton = event->touch ? Qt::NoButton : event->button;
        m_longPressed = false;
        m_movedPastThreshold = false;
        setPressed(true, false, point);
        break;
    case QEventPoint::Updated:
    case QEventPoint::Stationary: {
        if (!m_pressed)
            return;
        const QPointF delta = point.scenePosition() - point.pressPosition();
        const bool past = std::hypot(delta.x(), delta.y()) > dragThreshold();
        m_movedPastThreshold = m_movedPastThreshold || past;
        if (m_policy == DragThreshold && past) {
            setPassiveGrab(event, point, false);
            setPressed(false, true, point);
            return;
        }
        if ((m_policy == WithinBounds || m_policy == DragWithinBounds) && !inside) {
            setPressed(false, true, point);
            setExclusiveGrab(event, point, false);
            return;
        }
        if (m_movedPastThreshold && m_policy != DragWithinBounds)
            m_longPressTimer.stop();
        setTimeHeld(static_cast<qreal>(m_held.elapsed()) / 1000.0);
        break;
    }
    case QEventPoint::Released: {
        if (!m_pressed)
            return;
        const bool isTap = !m_longPressed && (m_policy == DragThreshold || inside);
        setPressed(false, false, point);
        if (isTap)
            tap(localPoint(point), m_pressButton);
        break;
    }
    default:
        break;
    }
}

void QQuickTapHandler::onPointCanceled(const QEventPoint &point) {
    if (m_pressed)
        setPressed(false, true, point);
    else
        setActive(false);
}

void QQuickTapHandler::tap(const QEventPoint &point, Qt::MouseButton button) {
    const int interval = doubleClickInterval();
    const bool follows = m_lastTap.isValid() && m_lastTap.elapsed() < interval &&
                         QLineF(m_lastTapPos, point.scenePosition()).length() < doubleClickDistance();
    const int count = follows ? m_tapCount + 1 : 1;
    m_lastTap.start();
    m_lastTapPos = point.scenePosition();
    if (count != m_tapCount) {
        m_tapCount = count;
        emit tapCountChanged();
    }
    emit tapped(point, button);
    const bool single = m_exclusive.testFlag(SingleTap);
    const bool twice = m_exclusive.testFlag(DoubleTap);
    if (single && twice) {
        // Either signal, but not both: wait to see whether another tap follows.
        m_pendingPoint = point;
        m_pendingButton = button;
        m_exclusiveTimer.start(interval);
    } else if (m_tapCount == 1 && !twice) {
        emit singleTapped(point, button);
    } else if (m_tapCount == 2 && !single) {
        emit doubleTapped(point, button);
    }
}

void QQuickTapHandler::emitExclusive() {
    if (m_tapCount == 1)
        emit singleTapped(m_pendingPoint, m_pendingButton);
    else if (m_tapCount == 2)
        emit doubleTapped(m_pendingPoint, m_pendingButton);
}

/*
    \qmltype DragHandler
    \inqmlmodule QtQuick
    \brief Handler for dragging.

    A DragHandler moves its target, by default its parent item, as a point is dragged past dragThreshold. It
    watches the press only, so the items and handlers under it still get it, and takes the point once the drag
    starts; an item that held it, such as a MouseArea, is canceled unless it keeps its grab
    (QQuickItem::keepMouseGrab()):

    \code
    Rectangle {
        width: 40; height: 40; color: "red"
        DragHandler { xAxis.minimum: 0; xAxis.maximum: 200; yAxis.enabled: false }
    }
    \endcode

    activeTranslation is the translation of the current drag, persistentTranslation the sum of all of them. The
    xAxis and yAxis groups turn an axis off and bound the target's \c x and \c y.

    \differences
    The translations are in the coordinates of the target's parent. With more than one point the target follows
    their centroid. There is no \c cursorShape while dragging other than the one set on the handler.
    \enddifferences
*/

QQuickDragHandler::QQuickDragHandler(QQuickItem *parent)
    : QQuickMultiPointHandler(parent, 1), m_xAxis(new QQuickDragAxis(this)), m_yAxis(new QQuickDragAxis(this)) {}

void QQuickDragHandler::setPersistentTranslation(const QVector2D &translation) {
    if (m_persistentTranslation == translation)
        return;
    const QVector2D delta = translation - m_persistentTranslation;
    m_persistentTranslation = translation;
    emit translationChanged(delta);
}

void QQuickDragHandler::setSnapMode(SnapMode mode) {
    if (m_snapMode == mode)
        return;
    m_snapMode = mode;
    emit snapModeChanged();
}

void QQuickDragHandler::handlePoints(QtQuickPrivate::PointerEvent *event, const QList<QEventPoint> &points) {
    QQuickItem *t = target();
    const bool xOn = m_xAxis->enabled();
    const bool yOn = m_yAxis->enabled();
    if (!active()) {
        if (!anyPointOverThreshold(points, xOn, yOn) || !grabPoints(event, points))
            return;
        m_pressCentroid = scenePressCentroid(points);
        setActive(true);
    }
    const QPointF centroid = sceneCentroid(points);
    QPointF delta = t ? inParentOf(t, centroid) - inParentOf(t, m_pressCentroid) : centroid - m_pressCentroid;
    if (!xOn)
        delta.setX(0);
    if (!yOn)
        delta.setY(0);
    if (t) {
        const QPointF pos = m_pressTargetPos + m_snapOffset + delta;
        t->setPosition(QPointF(xOn ? m_xAxis->bound(pos.x()) : t->x(), yOn ? m_yAxis->bound(pos.y()) : t->y()));
    }
    const QVector2D translation(delta);
    const QVector2D change = translation - m_activeTranslation;
    m_activeTranslation = translation;
    m_persistentTranslation = m_startPersistent + translation;
    m_xAxis->updateActiveValue(delta.x());
    m_yAxis->updateActiveValue(delta.y());
    if (!change.isNull())
        emit translationChanged(change);
}

void QQuickDragHandler::onActiveChanged() {
    if (!active())
        return;
    // A drag begins: its translation starts again from nothing, and the target may snap under the point.
    m_activeTranslation = QVector2D();
    m_startPersistent = m_persistentTranslation;
    m_xAxis->updateActiveValue(0);
    m_yAxis->updateActiveValue(0);
    m_snapOffset = QPointF();
    QQuickItem *t = target();
    if (!t)
        return;
    m_pressTargetPos = t->position();
    const bool pressedOutside = !t->contains(t->mapFromScene(m_pressCentroid));
    const bool descendant = parentItem() && parentItem() != t && parentItem()->isAncestorOf(t);
    const bool snap = m_snapMode == SnapAlways || (m_snapMode == SnapIfPressedOutsideTarget && pressedOutside) ||
                      (m_snapMode == SnapAuto && pressedOutside && descendant);
    if (snap)
        m_snapOffset = inParentOf(t, m_pressCentroid) - QPointF(t->width() / 2, t->height() / 2) - m_pressTargetPos;
}

/*
    \qmltype HoverHandler
    \inqmlmodule QtQuick
    \brief Handler for mouse hover.

    A HoverHandler tells whether the mouse is over its parent item, widened by its margin, through \c hovered,
    and where it is through \c point. While it is, the window shows the handler's cursorShape, if one is set:

    \code
    Rectangle {
        width: 80; height: 40
        color: hover.hovered ? "lightblue" : "white"
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    }
    \endcode

    Hover handlers of items lower down are hovered too, unless a handler above is \c blocking.

    \differences
    Only the mouse hovers: there are no tablets. A blocking handler blocks other hover handlers, not the hover
    events of items.
    \enddifferences
*/

QQuickHoverHandler::QQuickHoverHandler(QQuickItem *parent) : QQuickSinglePointHandler(parent) {
    QtQuickPrivate::hoverHandlerCreated();
    setAcceptedButtons(Qt::NoButton);
}

QQuickHoverHandler::~QQuickHoverHandler() { QtQuickPrivate::hoverHandlerDestroyed(); }

void QQuickHoverHandler::setBlocking(bool blocking) {
    if (m_blocking == blocking)
        return;
    m_blocking = blocking;
    emit blockingChanged();
}

bool QQuickHoverHandler::acceptsHover(Qt::KeyboardModifiers modifiers) const {
    QtQuickPrivate::PointerEvent event;
    event.modifiers = modifiers;
    return acceptsDevice(&event);
}

void QQuickHoverHandler::setHovered(bool hovered, const QPointF &scenePos, Qt::KeyboardModifiers modifiers) {
    if (hovered) {
        QQuickItem *item = parentItem();
        QQuickHandlerPoint point = m_point;
        point.m_id = 0;
        point.m_scenePosition = scenePos;
        point.m_position = item ? item->mapFromScene(scenePos) : scenePos;
        point.m_modifiers = modifiers;
        if (point != m_point) {
            m_point = point;
            emit pointChanged();
        }
    }
    if (m_hovered == hovered)
        return;
    m_hovered = hovered;
    emit hoveredChanged();
}

bool QQuickHoverHandler::wantsPointerEvent(QtQuickPrivate::PointerEvent *event) {
    (void)event;
    return false;
}

void QQuickHoverHandler::handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) {
    (void)event;
    (void)point;
}

/*
    \qmltype PointHandler
    \inqmlmodule QtQuick
    \brief Handler for reacting to a single touch point or mouse press.

    A PointHandler follows one point pressed inside its parent item, without taking it from anyone: it is
    \c active while the point is held, and \c point and \c translation tell where it is.

    \code
    Item {
        PointHandler { id: handler }
        Rectangle {
            visible: handler.active
            x: handler.point.position.x - 5; y: handler.point.position.y - 5
            width: 10; height: 10; radius: 5
        }
    }
    \endcode

    \differences
    There are no tablets or hover: the handler follows pressed points only.
    \enddifferences
*/

void QQuickPointHandler::handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) {
    switch (point.state()) {
    case QEventPoint::Pressed:
        setPassiveGrab(event, point);
        m_translation = QVector2D();
        emit translationChanged();
        setActive(true);
        break;
    case QEventPoint::Updated:
    case QEventPoint::Stationary: {
        const QVector2D translation(point.scenePosition() - point.pressPosition());
        if (translation != m_translation) {
            m_translation = translation;
            emit translationChanged();
        }
        break;
    }
    case QEventPoint::Released:
        setActive(false);
        break;
    default:
        break;
    }
}

void QQuickPointHandler::onPointCanceled(const QEventPoint &point) {
    setActive(false);
    emit canceled(localPoint(point));
}

/*
    \qmltype WheelHandler
    \inqmlmodule QtQuick
    \brief Handler for the mouse wheel.

    A WheelHandler turns the wheel over its parent item into \c rotation, in degrees of the wheel (a step of a
    usual wheel is 15), scaled by rotationScale. With \c property set, it changes that property of its target
    too: \c scale is multiplied by targetScaleMultiplier for each 15 degrees, about the cursor if
    targetTransformAroundCursor, \c rotation turns by the degrees, and any other property of type real grows by
    them:

    \code
    Image {
        source: "map.png"
        WheelHandler { property: "scale" }
    }
    \endcode

    The handler is \c active while wheel events keep coming, and for activeTimeout seconds after the last. The
    \c wheel signal carries the event, as MouseArea's does.

    \differences
    A wheel that reports only pixels turns by an eighth of a degree per pixel. With \c blocking false the wheel
    goes on to the items and handlers below as well.
    \enddifferences
*/

QQuickWheelHandler::QQuickWheelHandler(QQuickItem *parent) : QQuickSinglePointHandler(parent) {
    m_activeTimer.setSingleShot(true);
    connect(&m_activeTimer, &QTimer::timeout, this, [this] { setActive(false); });
}

void QQuickWheelHandler::setOrientation(Qt::Orientation orientation) {
    if (m_orientation == orientation)
        return;
    m_orientation = orientation;
    emit orientationChanged();
}

void QQuickWheelHandler::setInvertible(bool invertible) {
    if (m_invertible == invertible)
        return;
    m_invertible = invertible;
    emit invertibleChanged();
}

void QQuickWheelHandler::setActiveTimeout(qreal seconds) {
    if (qFuzzyCompare(m_activeTimeout, seconds))
        return;
    m_activeTimeout = seconds;
    emit activeTimeoutChanged();
}

void QQuickWheelHandler::setRotation(qreal rotation) {
    if (qFuzzyCompare(m_rotation, rotation))
        return;
    m_rotation = rotation;
    emit rotationChanged();
}

void QQuickWheelHandler::setRotationScale(qreal scale) {
    if (qFuzzyCompare(m_rotationScale, scale))
        return;
    m_rotationScale = scale;
    emit rotationScaleChanged();
}

void QQuickWheelHandler::setTargetProperty(const QString &name) {
    if (m_property == name)
        return;
    m_property = name;
    emit propertyChanged();
}

void QQuickWheelHandler::setTargetScaleMultiplier(qreal multiplier) {
    if (qFuzzyCompare(m_scaleMultiplier, multiplier))
        return;
    m_scaleMultiplier = multiplier;
    emit targetScaleMultiplierChanged();
}

void QQuickWheelHandler::setTargetTransformAroundCursor(bool around) {
    if (m_aroundCursor == around)
        return;
    m_aroundCursor = around;
    emit targetTransformAroundCursorChanged();
}

void QQuickWheelHandler::setBlocking(bool blocking) {
    if (m_blocking == blocking)
        return;
    m_blocking = blocking;
    emit blockingChanged();
}

bool QQuickWheelHandler::wantsPointerEvent(QtQuickPrivate::PointerEvent *event) {
    return event->type == QEvent::Wheel && event->wheel && !event->points.isEmpty() && canHandle(event) &&
           acceptsDevice(event) && parentContains(event->points.first().scenePosition());
}

void QQuickWheelHandler::handlePointerEventImpl(QtQuickPrivate::PointerEvent *event) {
    const QWheelEvent *wheelEvent = event->wheel;
    const QPointF scenePos = event->points.first().scenePosition();
    QQuickItem *item = parentItem();
    const QPointF local = item ? item->mapFromScene(scenePos) : scenePos;
    m_point.m_id = 0;
    m_point.m_scenePosition = scenePos;
    m_point.m_position = local;
    m_point.m_pressedButtons = event->buttons;
    m_point.m_modifiers = event->modifiers;
    emit pointChanged();

    const bool vertical = m_orientation == Qt::Vertical;
    qreal degrees = (vertical ? wheelEvent->angleDelta().y() : wheelEvent->angleDelta().x()) / 8.0;
    if (qFuzzyIsNull(degrees))
        degrees = (vertical ? wheelEvent->pixelDelta().y() : wheelEvent->pixelDelta().x()) / 8.0;
    if (m_invertible && wheelEvent->inverted())
        degrees = -degrees;
    degrees *= m_rotationScale;

    setActive(true);
    if (!qFuzzyIsNull(degrees)) {
        m_rotation += degrees;
        emit rotationChanged();
        applyToTarget(scenePos, degrees);
    }
    QWheelEvent localEvent(local, wheelEvent->globalPosition(), wheelEvent->pixelDelta(), wheelEvent->angleDelta(),
                           wheelEvent->buttons(), wheelEvent->modifiers(), wheelEvent->phase(), wheelEvent->inverted());
    m_event.reset(&localEvent);
    emit wheel(&m_event);
    if (m_activeTimeout > 0)
        m_activeTimer.start(milliseconds(m_activeTimeout));
    else
        setActive(false);
    event->accepted = m_blocking;
}

void QQuickWheelHandler::handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) {
    (void)event;
    (void)point;
}

void QQuickWheelHandler::applyToTarget(const QPointF &scenePos, qreal degrees) {
    QQuickItem *t = target();
    if (!t || m_property.isEmpty())
        return;
    if (m_property == QLatin1String("scale") || m_property == QLatin1String("rotation")) {
        const bool scale = m_property == QLatin1String("scale");
        const qreal newScale = scale ? t->scale() * std::pow(m_scaleMultiplier, degrees / 15.0) : t->scale();
        const qreal newRotation = scale ? t->rotation() : t->rotation() + degrees;
        if (m_aroundCursor) {
            QtQuickPrivate::transformItemAround(t, t->mapFromScene(scenePos), inParentOf(t, scenePos), newScale,
                                                newRotation);
        } else {
            t->setScale(newScale);
            t->setRotation(newRotation);
        }
        return;
    }
    const QByteArray name = m_property.toUtf8();
    const QVariant value = t->QObject::property(name.constData());
    if (value.isValid())
        t->QObject::setProperty(name.constData(), QVariant(value.toDouble() + degrees));
}

/*
    \qmltype PinchHandler
    \inqmlmodule QtQuick
    \brief Handler for pinch gestures.

    A PinchHandler scales, rotates and moves its target, by default its parent item, as two touch points move
    inside its parent: apart and together, round each other, and both the same way. It takes the points once
    any of them has moved past dragThreshold:

    \code
    Rectangle {
        width: 100; height: 100; color: "green"
        PinchHandler { minimumScale: 0.5; maximumScale: 4; rotationAxis.enabled: false }
    }
    \endcode

    activeScale, activeRotation and activeTranslation describe the current gesture; persistentScale,
    persistentRotation and persistentTranslation all of them. The scaleAxis and rotationAxis groups, and
    minimumScale, maximumScale, minimumRotation and maximumRotation, bound the target's \c scale and
    \c rotation; the xAxis and yAxis groups its position.

    \differences
    Only touch points pinch: there are no native gestures of touchpads. With more than two points the rotation
    follows the first two. \c scale and \c rotation read persistentScale and persistentRotation, and
    \c translation reads activeTranslation.
    \enddifferences
*/

QQuickPinchHandler::QQuickPinchHandler(QQuickItem *parent)
    : QQuickMultiPointHandler(parent, 2), m_xAxis(new QQuickDragAxis(this)), m_yAxis(new QQuickDragAxis(this)),
      m_scaleAxis(new QQuickDragAxis(this)), m_rotationAxis(new QQuickDragAxis(this)) {
    connect(m_scaleAxis, &QQuickDragAxis::minimumChanged, this, &QQuickPinchHandler::minimumScaleChanged);
    connect(m_scaleAxis, &QQuickDragAxis::maximumChanged, this, &QQuickPinchHandler::maximumScaleChanged);
    connect(m_rotationAxis, &QQuickDragAxis::minimumChanged, this, &QQuickPinchHandler::minimumRotationChanged);
    connect(m_rotationAxis, &QQuickDragAxis::maximumChanged, this, &QQuickPinchHandler::maximumRotationChanged);
}

void QQuickPinchHandler::setMinimumScale(qreal scale) { m_scaleAxis->setMinimum(scale); }

void QQuickPinchHandler::setMaximumScale(qreal scale) { m_scaleAxis->setMaximum(scale); }

void QQuickPinchHandler::setMinimumRotation(qreal rotation) { m_rotationAxis->setMinimum(rotation); }

void QQuickPinchHandler::setMaximumRotation(qreal rotation) { m_rotationAxis->setMaximum(rotation); }

void QQuickPinchHandler::setPersistentScale(qreal scale) {
    if (qFuzzyCompare(m_persistentScale, scale))
        return;
    m_persistentScale = scale;
    if (QQuickItem *t = target())
        t->setScale(scale);
    emit updated();
}

void QQuickPinchHandler::setPersistentRotation(qreal rotation) {
    if (qFuzzyCompare(m_persistentRotation, rotation))
        return;
    m_persistentRotation = rotation;
    if (QQuickItem *t = target())
        t->setRotation(rotation);
    emit updated();
}

void QQuickPinchHandler::setPersistentTranslation(const QPointF &translation) {
    if (m_persistentTranslation == translation)
        return;
    m_persistentTranslation = translation;
    emit updated();
}

void QQuickPinchHandler::handlePoints(QtQuickPrivate::PointerEvent *event, const QList<QEventPoint> &points) {
    if (points.size() < 2)
        return;
    const QPointF centroid = sceneCentroid(points);
    if (!active()) {
        if (!anyPointOverThreshold(points) || !grabPoints(event, points))
            return;
        m_startCentroid = centroid;
        m_startDistance = spreadOf(points, centroid);
        m_startAngle = angleOf(points);
        setActive(true);
    }
    const qreal spread = spreadOf(points, centroid);
    const qreal angle = angleOf(points);
    m_accumulatedAngle += normalizedAngle(angle - m_lastAngle);
    m_lastAngle = angle;

    const qreal oldPersistentScale = m_persistentScale;
    const qreal oldPersistentRotation = m_persistentRotation;
    const QPointF oldTranslation = m_activeTranslation;
    m_activeScale = m_startDistance > 0 ? spread / m_startDistance : 1;
    m_activeRotation = m_accumulatedAngle;
    m_activeTranslation = centroid - m_startCentroid;
    if (m_scaleAxis->enabled())
        m_persistentScale = m_scaleAxis->bound(m_startPersistentScale * m_activeScale);
    if (m_rotationAxis->enabled())
        m_persistentRotation = m_rotationAxis->bound(m_startPersistentRotation + m_activeRotation);
    m_persistentTranslation = m_startPersistentTranslation + m_activeTranslation;
    m_scaleAxis->updateActiveValue(m_activeScale);
    m_rotationAxis->updateActiveValue(m_activeRotation);
    m_xAxis->updateActiveValue(m_activeTranslation.x());
    m_yAxis->updateActiveValue(m_activeTranslation.y());

    if (QQuickItem *t = target()) {
        const qreal scale =
            m_scaleAxis->enabled() ? m_scaleAxis->bound(m_startTargetScale * m_activeScale) : t->scale();
        const qreal rotation =
            m_rotationAxis->enabled() ? m_rotationAxis->bound(m_startTargetRotation + m_activeRotation) : t->rotation();
        const bool xOn = m_xAxis->enabled();
        const bool yOn = m_yAxis->enabled();
        QtQuickPrivate::transformItemAround(t, m_startItemPoint, inParentOf(t, centroid), scale, rotation, xOn, yOn);
        t->setPosition(QPointF(xOn ? m_xAxis->bound(t->x()) : t->x(), yOn ? m_yAxis->bound(t->y()) : t->y()));
    }
    if (!qFuzzyCompare(oldPersistentScale, m_persistentScale))
        emit scaleChanged(m_persistentScale / oldPersistentScale);
    if (!qFuzzyCompare(oldPersistentRotation, m_persistentRotation))
        emit rotationChanged(m_persistentRotation - oldPersistentRotation);
    if (oldTranslation != m_activeTranslation)
        emit translationChanged(QVector2D(m_activeTranslation - oldTranslation));
    emit updated();
}

void QQuickPinchHandler::onActiveChanged() {
    if (!active())
        return;
    // A gesture begins: the active values start again, from where the target and the persistent values are.
    m_lastAngle = m_startAngle;
    m_accumulatedAngle = 0;
    m_activeScale = 1;
    m_activeRotation = 0;
    m_activeTranslation = QPointF();
    m_startPersistentScale = m_persistentScale;
    m_startPersistentRotation = m_persistentRotation;
    m_startPersistentTranslation = m_persistentTranslation;
    if (QQuickItem *t = target()) {
        m_startTargetScale = t->scale();
        m_startTargetRotation = t->rotation();
        m_startTargetPos = t->position();
        m_startItemPoint = t->mapFromScene(m_startCentroid);
    }
}
