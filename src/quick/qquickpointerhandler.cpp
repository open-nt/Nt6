// MIT License - see LICENSE
// The bases of the pointer handlers, how the window gives them events and grabs, and their registration with the
// QtQuick module. The handlers themselves are in qquickpointerhandlers.cpp.
#include "qquickpointerhandler_p.h"

#include "qjsbuiltins_p.h"
#include "qjsruntime_p.h"
#include "qquickitem_p.h"
#include "qquickwindow_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qstylehints.h>
#include <QtQml/qqml.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>

using QtJSPrivate::Object;
using QtJSPrivate::Runtime;
using QtJSPrivate::Value;

namespace {

bool acceptsHandlers(QQuickItem *item) { return QtQuickPrivate::hasPointerHandlers(item); }

void appendOnce(QList<QPointer<QQuickPointerHandler>> *list, QQuickPointerHandler *handler) {
    for (const QPointer<QQuickPointerHandler> &h : std::as_const(*list))
        if (h == handler)
            return;
    list->append(handler);
}

// A point for a grab notification: where the point last was.
QEventPoint grabPoint(const QQuickWindowPrivate::HandlerGrab &grab, QEventPoint::State state) {
    QEventPoint point(grab.pointId, state, grab.scenePosition, grab.scenePosition);
    point.setPosition(grab.scenePosition);
    point.setPressPosition(grab.scenePressPosition);
    return point;
}

} // namespace

bool QQuickHandlerPoint::operator==(const QQuickHandlerPoint &o) const {
    return m_id == o.m_id && m_position == o.m_position && m_scenePosition == o.m_scenePosition &&
           m_pressPosition == o.m_pressPosition && m_scenePressPosition == o.m_scenePressPosition &&
           m_sceneGrabPosition == o.m_sceneGrabPosition && m_pressedButtons == o.m_pressedButtons &&
           m_modifiers == o.m_modifiers && m_velocity == o.m_velocity && qFuzzyCompare(m_pressure, o.m_pressure);
}

namespace QtQuickPrivate {

const QEventPoint *PointerEvent::pointById(int id) const {
    for (const QEventPoint &p : points)
        if (p.id() == id)
            return &p;
    return nullptr;
}

bool hasPointerHandlers(const QQuickItem *item) { return !QQuickItemPrivate::get(item)->pointerHandlers.isEmpty(); }

bool handlerMarginContains(const QQuickItem *item, const QPointF &local) {
    for (const QQuickPointerHandler *handler : QQuickItemPrivate::get(item)->pointerHandlers) {
        const qreal m = handler->margin();
        if (m > 0 && handler->enabled() &&
            QRectF(-m, -m, item->width() + 2 * m, item->height() + 2 * m).contains(local))
            return true;
    }
    return false;
}

void attachPointerHandler(QQuickPointerHandler *handler, QQuickItem *item) { handler->attach(item); }

} // namespace QtQuickPrivate

/*
    \qmltype PointerHandler
    \inqmlmodule QtQuick
    \brief Abstract handler for pointer events.

    PointerHandler is the base of TapHandler, DragHandler, HoverHandler, WheelHandler, PinchHandler and
    PointHandler. A handler is declared inside an item, its \c parent, and acts on its \c target, by default the
    same item. It sees the events of points inside the parent, widened by \c margin, before the parent item does,
    and from \c dragThreshold on a movement counts as a drag. Its \c cursorShape shows while it is active, or for
    a HoverHandler while it is hovered.

    A handler either watches a point (a passive grab), so that the items and handlers that take the point still
    get it, or takes it for itself (an exclusive grab). \c grabPermissions say whether it may take a point from
    an item or another handler, and whether it lets others take its points: \c PointerHandler.CanTakeOverFromItems,
    \c CanTakeOverFromHandlersOfSameType, \c CanTakeOverFromHandlersOfDifferentType,
    \c ApprovesTakeOverByHandlersOfSameType, \c ApprovesTakeOverByHandlersOfDifferentType and the others; an item
    that keeps its grab (QQuickItem::keepMouseGrab()) keeps its point. The \c grabChanged signal tells of each
    change, and \c canceled of a point lost before its release.

    The types \c PointerDevice and \c EventPoint hold the enumerations that handlers use:
    \c PointerDevice.Mouse, \c PointerDevice.TouchScreen and the other device types for \c acceptedDevices,
    \c PointerDevice.Finger and the other pointer types for \c acceptedPointerTypes, the grab transitions, and
    \c EventPoint.Pressed, \c Updated, \c Stationary and \c Released for the \c state of an event point.

    \differences
    Items always take a point from a handler when they grab the mouse (QQuickItem::grabMouse()), whatever the
    handler's \c ApprovesTakeOverByItems. Items that filter the events of their children, such as Flickable, do
    not see the events given to handlers. The default of \c acceptedModifiers stands for every modifier, since Nt
    has no \c Qt.KeyboardModifierMask. Tablets, touchpad gestures and the \c device of points are not supported.
    \enddifferences
*/

// QQuickPointerHandler

QQuickPointerHandler::QQuickPointerHandler(QQuickItem *parent) : QObject(parent) {
    if (parent)
        attach(parent);
}

QQuickPointerHandler::~QQuickPointerHandler() {
    if (m_parentItem)
        QQuickItemPrivate::get(m_parentItem)->pointerHandlers.removeAll(this);
}

void QQuickPointerHandler::attach(QQuickItem *item) {
    if (m_parentItem == item)
        return;
    if (m_parentItem)
        QQuickItemPrivate::get(m_parentItem)->pointerHandlers.removeAll(this);
    m_parentItem = item;
    if (item) {
        QList<QQuickPointerHandler *> &handlers = QQuickItemPrivate::get(item)->pointerHandlers;
        if (!handlers.contains(this))
            handlers.append(this);
        if (parent() != item)
            setParent(item);
    }
    emit parentChanged();
    if (!m_targetSet)
        emit targetChanged();
}

void QQuickPointerHandler::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

QQuickItem *QQuickPointerHandler::target() const { return m_targetSet ? m_target.data() : m_parentItem.data(); }

void QQuickPointerHandler::setTarget(QQuickItem *target) {
    const bool changed = !m_targetSet || m_target != target;
    m_targetSet = true;
    m_target = target;
    if (changed)
        emit targetChanged();
}

void QQuickPointerHandler::setParentItem(QQuickItem *item) { attach(item); }

void QQuickPointerHandler::setGrabPermissions(GrabPermissions permissions) {
    if (m_grabPermissions == permissions)
        return;
    m_grabPermissions = permissions;
    emit grabPermissionChanged();
}

void QQuickPointerHandler::setMargin(qreal margin) {
    if (qFuzzyCompare(m_margin, margin))
        return;
    m_margin = margin;
    emit marginChanged();
}

int QQuickPointerHandler::dragThreshold() const {
    if (m_dragThreshold >= 0)
        return m_dragThreshold;
    const QStyleHints *hints = QGuiApplication::styleHints();
    return hints ? hints->startDragDistance() : 10;
}

void QQuickPointerHandler::setDragThreshold(int threshold) {
    if (m_dragThreshold == threshold)
        return;
    m_dragThreshold = threshold;
    emit dragThresholdChanged();
}

void QQuickPointerHandler::resetDragThreshold() {
    if (m_dragThreshold < 0)
        return;
    m_dragThreshold = -1;
    emit dragThresholdChanged();
}

void QQuickPointerHandler::setCursorShape(Qt::CursorShape shape) {
    if (m_cursorSet && m_cursorShape == shape)
        return;
    m_cursorShape = shape;
    m_cursorSet = true;
    emit cursorShapeChanged();
    if (QQuickWindow *w = window())
        QQuickWindowPrivate::get(w)->updateCursor();
}

void QQuickPointerHandler::resetCursorShape() {
    if (!m_cursorSet)
        return;
    m_cursorSet = false;
    m_cursorShape = Qt::ArrowCursor;
    emit cursorShapeChanged();
    if (QQuickWindow *w = window())
        QQuickWindowPrivate::get(w)->updateCursor();
}

QQuickWindow *QQuickPointerHandler::window() const { return m_parentItem ? m_parentItem->window() : nullptr; }

bool QQuickPointerHandler::parentContains(const QPointF &scenePos) const {
    QQuickItem *item = m_parentItem;
    if (!item)
        return false;
    const QPointF local = item->mapFromScene(scenePos);
    if (m_margin > 0)
        return QRectF(-m_margin, -m_margin, item->width() + 2 * m_margin, item->height() + 2 * m_margin)
            .contains(local);
    return item->contains(local);
}

QEventPoint QQuickPointerHandler::localPoint(const QEventPoint &point) const {
    QEventPoint local = point;
    if (m_parentItem) {
        local.setPosition(m_parentItem->mapFromScene(point.scenePosition()));
        local.setPressPosition(m_parentItem->mapFromScene(point.pressPosition()));
    }
    return local;
}

void QQuickPointerHandler::handlePointerEvent(QtQuickPrivate::PointerEvent *event) {
    if (wantsPointerEvent(event)) {
        handlePointerEventImpl(event);
        return;
    }
    // A handler that no longer wants the points it holds lets them go.
    if (!event->window)
        return;
    QQuickWindowPrivate *w = QQuickWindowPrivate::get(event->window);
    for (const QEventPoint &point : event->points) {
        if (w->isGrabbing(this, event->touch, point.id(), true))
            w->ungrabHandler(this, event->touch, point, true);
        if (w->isGrabbing(this, event->touch, point.id(), false))
            w->ungrabHandler(this, event->touch, point, false);
    }
}

bool QQuickPointerHandler::canHandle(const QtQuickPrivate::PointerEvent *event) const {
    QQuickItem *item = m_parentItem;
    return m_enabled && item && item->isEnabled() && item->isVisible() && event->window &&
           item->window() == event->window;
}

bool QQuickPointerHandler::wantsPointerEvent(QtQuickPrivate::PointerEvent *event) { return canHandle(event); }

void QQuickPointerHandler::onGrabChanged(QQuickPointerDevice::GrabTransition transition, const QEventPoint &point) {
    emit grabChanged(transition, localPoint(point));
}

void QQuickPointerHandler::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    onActiveChanged();
    emit activeChanged();
    if (m_cursorSet)
        if (QQuickWindow *w = window())
            QQuickWindowPrivate::get(w)->updateCursor();
}

bool QQuickPointerHandler::setExclusiveGrab(QtQuickPrivate::PointerEvent *event, const QEventPoint &point, bool grab) {
    if (!event->window)
        return false;
    QQuickWindowPrivate *w = QQuickWindowPrivate::get(event->window);
    if (grab)
        return w->grabHandlerExclusive(this, event->touch, point);
    if (w->isGrabbing(this, event->touch, point.id(), true))
        w->ungrabHandler(this, event->touch, point, true);
    return true;
}

void QQuickPointerHandler::setPassiveGrab(QtQuickPrivate::PointerEvent *event, const QEventPoint &point, bool grab) {
    if (!event->window)
        return;
    QQuickWindowPrivate *w = QQuickWindowPrivate::get(event->window);
    if (grab)
        w->grabHandlerPassive(this, event->touch, point);
    else if (w->isGrabbing(this, event->touch, point.id(), false))
        w->ungrabHandler(this, event->touch, point, false);
}

bool QQuickPointerHandler::hasExclusiveGrab(const QtQuickPrivate::PointerEvent *event, const QEventPoint &point) const {
    return event->window && QQuickWindowPrivate::get(event->window)->isGrabbing(this, event->touch, point.id(), true);
}

bool QQuickPointerHandler::hasGrab(const QtQuickPrivate::PointerEvent *event, const QEventPoint &point) const {
    if (!event->window)
        return false;
    const QQuickWindowPrivate *w = QQuickWindowPrivate::get(event->window);
    return w->isGrabbing(this, event->touch, point.id(), true) || w->isGrabbing(this, event->touch, point.id(), false);
}

// QQuickPointerDeviceHandler

void QQuickPointerDeviceHandler::setAcceptedDevices(QQuickPointerDevice::DeviceTypes devices) {
    if (m_devices == devices)
        return;
    m_devices = devices;
    emit acceptedDevicesChanged();
}

void QQuickPointerDeviceHandler::setAcceptedPointerTypes(QQuickPointerDevice::PointerTypes types) {
    if (m_pointerTypes == types)
        return;
    m_pointerTypes = types;
    emit acceptedPointerTypesChanged();
}

void QQuickPointerDeviceHandler::setAcceptedButtons(Qt::MouseButtons buttons) {
    if (m_buttons == buttons)
        return;
    m_buttons = buttons;
    emit acceptedButtonsChanged();
}

void QQuickPointerDeviceHandler::setAcceptedModifiers(Qt::KeyboardModifiers modifiers) {
    if (m_modifiers == modifiers)
        return;
    m_modifiers = modifiers;
    emit acceptedModifiersChanged();
}

bool QQuickPointerDeviceHandler::acceptsDevice(const QtQuickPrivate::PointerEvent *event) const {
    if (!(m_devices & event->device()) || !(m_pointerTypes & event->pointerType()))
        return false;
    return m_modifiers == QtQuickPrivate::anyModifier ||
           (event->modifiers & QtQuickPrivate::anyModifier) == (m_modifiers & QtQuickPrivate::anyModifier);
}

bool QQuickPointerDeviceHandler::wantsPointerEvent(QtQuickPrivate::PointerEvent *event) {
    return canHandle(event) && acceptsDevice(event) && acceptsButtons(event);
}

bool QQuickPointerDeviceHandler::acceptsButtons(const QtQuickPrivate::PointerEvent *event) const {
    if (event->touch || event->type == QEvent::Wheel)
        return true;
    switch (event->type) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
        return (m_buttons & event->button) != 0;
    case QEvent::MouseMove:
        return (m_buttons & event->buttons) != 0;
    default:
        return true;
    }
}

// QQuickSinglePointHandler

bool QQuickSinglePointHandler::wantsPointerEvent(QtQuickPrivate::PointerEvent *event) {
    // The point it follows, whatever the buttons: the buttons count when a point goes down.
    if (m_tracking && m_touch == event->touch && event->pointById(m_pointId))
        return canHandle(event) && acceptsDevice(event);
    if (!canHandle(event) || !acceptsDevice(event) || !acceptsButtons(event))
        return false;
    for (const QEventPoint &p : event->points)
        if (p.state() == QEventPoint::Pressed && parentContains(p.scenePosition()))
            return true;
    return false;
}

void QQuickSinglePointHandler::handlePointerEventImpl(QtQuickPrivate::PointerEvent *event) {
    const QEventPoint *found = nullptr;
    if (m_tracking && m_touch == event->touch)
        found = event->pointById(m_pointId);
    if (!found) {
        for (const QEventPoint &p : event->points) {
            if (p.state() == QEventPoint::Pressed && parentContains(p.scenePosition())) {
                found = &p;
                break;
            }
        }
        if (!found)
            return;
        m_tracking = true;
        m_touch = event->touch;
        m_pointId = found->id();
        m_point = QQuickHandlerPoint();
        m_point.m_id = found->id();
        m_point.m_scenePressPosition = found->pressPosition();
        m_point.m_sceneGrabPosition = found->scenePosition();
        m_clock.start();
        m_lastTime = 0;
    }
    const QEventPoint point = *found;
    updatePoint(event, point);
    handleEventPoint(event, point);
    if (point.state() == QEventPoint::Released || event->type == QEvent::TouchCancel || !hasGrab(event, point))
        m_tracking = false;
}

void QQuickSinglePointHandler::updatePoint(const QtQuickPrivate::PointerEvent *event, const QEventPoint &point) {
    QQuickItem *item = parentItem();
    const qint64 now = m_clock.isValid() ? m_clock.elapsed() : 0;
    if (point.state() != QEventPoint::Pressed && now > m_lastTime) {
        const qreal seconds = static_cast<qreal>(now - m_lastTime) / 1000.0;
        m_point.m_velocity = QVector2D((point.scenePosition() - m_point.m_scenePosition) / seconds);
    } else if (point.state() == QEventPoint::Pressed) {
        m_point.m_velocity = QVector2D();
    }
    m_lastTime = now;
    m_point.m_id = point.id();
    m_point.m_scenePosition = point.scenePosition();
    m_point.m_position = item ? item->mapFromScene(point.scenePosition()) : point.scenePosition();
    m_point.m_pressPosition = item ? item->mapFromScene(m_point.m_scenePressPosition) : m_point.m_scenePressPosition;
    m_point.m_pressedButtons = event->touch ? Qt::MouseButtons() : event->buttons;
    m_point.m_modifiers = event->modifiers;
    m_point.m_pressure = point.state() == QEventPoint::Released ? 0 : point.pressure();
    emit pointChanged();
}

void QQuickSinglePointHandler::onGrabChanged(QQuickPointerDevice::GrabTransition transition, const QEventPoint &point) {
    QQuickPointerHandler::onGrabChanged(transition, point);
    if (!m_tracking || point.id() != m_pointId)
        return;
    if (transition == QQuickPointerDevice::CancelGrabExclusive ||
        transition == QQuickPointerDevice::CancelGrabPassive) {
        m_tracking = false;
        onPointCanceled(point);
    } else if (transition == QQuickPointerDevice::UngrabExclusive || transition == QQuickPointerDevice::UngrabPassive) {
        QQuickWindow *w = window();
        const QQuickWindowPrivate *wp = w ? QQuickWindowPrivate::get(w) : nullptr;
        // Letting the point go before its release, as a handler that is disabled does, ends what it was doing.
        if (!wp ||
            (!wp->isGrabbing(this, m_touch, m_pointId, true) && !wp->isGrabbing(this, m_touch, m_pointId, false))) {
            m_tracking = false;
            onPointCanceled(point);
        }
    }
}

void QQuickSinglePointHandler::onPointCanceled(const QEventPoint &point) {
    setActive(false);
    emit canceled(localPoint(point));
}

// QQuickDragAxis

void QQuickDragAxis::setMinimum(qreal minimum) {
    if (qFuzzyCompare(m_minimum, minimum))
        return;
    m_minimum = minimum;
    emit minimumChanged();
}

void QQuickDragAxis::setMaximum(qreal maximum) {
    if (qFuzzyCompare(m_maximum, maximum))
        return;
    m_maximum = maximum;
    emit maximumChanged();
}

void QQuickDragAxis::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

void QQuickDragAxis::updateActiveValue(qreal value) {
    const qreal delta = value - m_activeValue;
    if (qFuzzyIsNull(delta))
        return;
    m_activeValue = value;
    emit activeValueChanged(delta);
}

// QQuickMultiPointHandler

QQuickMultiPointHandler::QQuickMultiPointHandler(QQuickItem *parent, int minimumPoints)
    : QQuickPointerDeviceHandler(parent), m_minimum(minimumPoints) {}

void QQuickMultiPointHandler::setMinimumPointCount(int count) {
    if (m_minimum == count)
        return;
    const int oldMaximum = maximumPointCount();
    m_minimum = count;
    emit minimumPointCountChanged();
    if (maximumPointCount() != oldMaximum)
        emit maximumPointCountChanged();
}

void QQuickMultiPointHandler::setMaximumPointCount(int count) {
    if (m_maximum == count)
        return;
    m_maximum = count;
    emit maximumPointCountChanged();
}

void QQuickMultiPointHandler::resetMaximumPointCount() { setMaximumPointCount(-1); }

void QQuickMultiPointHandler::reset() { m_ids.clear(); }

bool QQuickMultiPointHandler::wantsPointerEvent(QtQuickPrivate::PointerEvent *event) {
    const bool following = !m_ids.isEmpty() && m_touch == event->touch &&
                           std::any_of(m_ids.cbegin(), m_ids.cend(), [event](int id) { return event->pointById(id); });
    if (following)
        return canHandle(event) && acceptsDevice(event);
    if (!canHandle(event) || !acceptsDevice(event) || !acceptsButtons(event))
        return false;
    for (const QEventPoint &p : event->points)
        if (p.state() == QEventPoint::Pressed && parentContains(p.scenePosition()))
            return true;
    return false;
}

void QQuickMultiPointHandler::handlePointerEventImpl(QtQuickPrivate::PointerEvent *event) {
    if (m_touch != event->touch) {
        if (active())
            endGesture();
        m_ids.clear();
        m_touch = event->touch;
    }
    constexpr qsizetype maxPoints = 10;
    for (const QEventPoint &p : event->points) {
        if (p.state() == QEventPoint::Pressed && !m_ids.contains(p.id()) && m_ids.size() < maxPoints &&
            parentContains(p.scenePosition())) {
            m_ids.append(p.id());
            setPassiveGrab(event, p);
        }
    }
    QList<QEventPoint> points;
    for (int id : std::as_const(m_ids))
        if (const QEventPoint *p = event->pointById(id))
            points.append(*p);
    if (!points.isEmpty()) {
        QQuickItem *item = parentItem();
        const QPointF scene = sceneCentroid(points);
        m_centroid.m_id = -1;
        m_centroid.m_scenePosition = scene;
        m_centroid.m_position = item ? item->mapFromScene(scene) : scene;
        m_centroid.m_scenePressPosition = scenePressCentroid(points);
        m_centroid.m_pressPosition =
            item ? item->mapFromScene(m_centroid.m_scenePressPosition) : m_centroid.m_scenePressPosition;
        m_centroid.m_pressedButtons = event->touch ? Qt::MouseButtons() : event->buttons;
        m_centroid.m_modifiers = event->modifiers;
        emit centroidChanged();
    }
    const bool cancel = event->type == QEvent::TouchCancel;
    qsizetype held = 0;
    for (const QEventPoint &p : std::as_const(points))
        if (p.state() != QEventPoint::Released)
            ++held;
    if (!cancel && held >= m_minimum && held <= maximumPointCount())
        handlePoints(event, points);
    else if (active())
        endGesture();
    for (const QEventPoint &p : std::as_const(points))
        if (p.state() == QEventPoint::Released || cancel)
            m_ids.removeAll(p.id());
    if (event->type == QEvent::MouseButtonRelease && event->buttons == Qt::NoButton)
        m_ids.clear();
}

void QQuickMultiPointHandler::onGrabChanged(QQuickPointerDevice::GrabTransition transition, const QEventPoint &point) {
    QQuickPointerHandler::onGrabChanged(transition, point);
    if (!m_ids.contains(point.id()))
        return;
    bool lost =
        transition == QQuickPointerDevice::CancelGrabExclusive || transition == QQuickPointerDevice::CancelGrabPassive;
    if (transition == QQuickPointerDevice::UngrabExclusive || transition == QQuickPointerDevice::UngrabPassive) {
        // Let go of before its release: lost if the handler no longer holds it at all.
        QQuickWindow *w = window();
        const QQuickWindowPrivate *wp = w ? QQuickWindowPrivate::get(w) : nullptr;
        lost = !wp ||
               (!wp->isGrabbing(this, m_touch, point.id(), true) && !wp->isGrabbing(this, m_touch, point.id(), false));
    }
    if (!lost)
        return;
    m_ids.clear();
    if (active()) {
        endGesture();
        emit canceled(localPoint(point));
    }
}

bool QQuickMultiPointHandler::grabPoints(QtQuickPrivate::PointerEvent *event, const QList<QEventPoint> &points) {
    for (const QEventPoint &p : points)
        if (!setExclusiveGrab(event, p))
            return false;
    return true;
}

bool QQuickMultiPointHandler::anyPointOverThreshold(const QList<QEventPoint> &points, bool x, bool y) const {
    for (const QEventPoint &p : points) {
        const QPointF delta = p.scenePosition() - p.pressPosition();
        if ((x && dragOverThreshold(delta.x())) || (y && dragOverThreshold(delta.y())))
            return true;
    }
    return false;
}

QPointF QQuickMultiPointHandler::sceneCentroid(const QList<QEventPoint> &points) {
    QPointF sum;
    for (const QEventPoint &p : points)
        sum += p.scenePosition();
    return points.isEmpty() ? sum : sum / static_cast<qreal>(points.size());
}

QPointF QQuickMultiPointHandler::scenePressCentroid(const QList<QEventPoint> &points) {
    QPointF sum;
    for (const QEventPoint &p : points)
        sum += p.pressPosition();
    return points.isEmpty() ? sum : sum / static_cast<qreal>(points.size());
}

// The window's side: grabs and delivery.

QQuickWindowPrivate::HandlerGrab *QQuickWindowPrivate::handlerGrab(bool touch, int pointId) {
    for (HandlerGrab &grab : handlerGrabs)
        if (grab.touch == touch && grab.pointId == pointId)
            return &grab;
    HandlerGrab grab;
    grab.touch = touch;
    grab.pointId = pointId;
    handlerGrabs.append(grab);
    return &handlerGrabs.last();
}

QQuickPointerHandler *QQuickWindowPrivate::exclusiveHandler(bool touch, int pointId) {
    for (const HandlerGrab &grab : std::as_const(handlerGrabs))
        if (grab.touch == touch && grab.pointId == pointId)
            return grab.exclusive;
    return nullptr;
}

bool QQuickWindowPrivate::hasHandlerGrabs(bool touch) const {
    for (const HandlerGrab &grab : handlerGrabs) {
        if (grab.touch != touch)
            continue;
        if (grab.exclusive)
            return true;
        for (const QPointer<QQuickPointerHandler> &h : grab.passive)
            if (h)
                return true;
    }
    return false;
}

bool QQuickWindowPrivate::isGrabbing(const QQuickPointerHandler *handler, bool touch, int pointId,
                                     bool exclusiveOnly) const {
    for (const HandlerGrab &grab : handlerGrabs) {
        if (grab.touch != touch || grab.pointId != pointId)
            continue;
        if (exclusiveOnly)
            return grab.exclusive == handler;
        for (const QPointer<QQuickPointerHandler> &h : grab.passive)
            if (h == handler)
                return true;
        return false;
    }
    return false;
}

bool QQuickWindowPrivate::grabHandlerExclusive(QQuickPointerHandler *handler, bool touch, const QEventPoint &point) {
    using P = QQuickPointerHandler;
    HandlerGrab *grab = handlerGrab(touch, point.id());
    if (grab->exclusive == handler)
        return true;
    const P::GrabPermissions mine = handler->grabPermissions();
    // The handler holding the point must let it go, and this one must be allowed to take it.
    if (const P *old = grab->exclusive) {
        const bool sameType = old->metaObject() == handler->metaObject();
        const P::GrabPermissions theirs = old->grabPermissions();
        const bool allowed = sameType ? (mine & P::CanTakeOverFromHandlersOfSameType) &&
                                            (theirs & P::ApprovesTakeOverByHandlersOfSameType)
                                      : (mine & P::CanTakeOverFromHandlersOfDifferentType) &&
                                            (theirs & P::ApprovesTakeOverByHandlersOfDifferentType);
        if (!allowed)
            return false;
    }
    // An item holding the point lets it go unless it keeps its grab; that includes the item holding the mouse made of
    // the touch point.
    QQuickItem *item = touch ? touchGrabber : mouseGrabber;
    if (item && (!(mine & P::CanTakeOverFromItems) || (touch ? item->keepTouchGrab() : item->keepMouseGrab())))
        return false;
    const bool touchMouse = touch && point.id() == touchMouseId;
    if (touchMouse && mouseGrabber && (!(mine & P::CanTakeOverFromItems) || mouseGrabber->keepMouseGrab()))
        return false;
    const QPointer<P> old = grab->exclusive;
    grab->exclusive = handler;
    grab->passive.removeAll(handler);
    if (item) {
        if (touch) {
            touchGrabber = nullptr;
            item->touchUngrabEvent();
        } else {
            mouseGrabber = nullptr;
            QEvent ungrab(QEvent::UngrabMouse);
            QCoreApplication::sendEvent(item, &ungrab);
        }
    }
    if (touchMouse) {
        touchMouseId = -1;
        setMouseGrabber(nullptr);
    }
    if (old)
        old->onGrabChanged(QQuickPointerDevice::CancelGrabExclusive, point);
    handler->onGrabChanged(QQuickPointerDevice::GrabExclusive, point);
    return isGrabbing(handler, touch, point.id(), true);
}

void QQuickWindowPrivate::grabHandlerPassive(QQuickPointerHandler *handler, bool touch, const QEventPoint &point) {
    HandlerGrab *grab = handlerGrab(touch, point.id());
    for (const QPointer<QQuickPointerHandler> &h : std::as_const(grab->passive))
        if (h == handler)
            return;
    grab->passive.append(handler);
    handler->onGrabChanged(QQuickPointerDevice::GrabPassive, point);
}

void QQuickWindowPrivate::ungrabHandler(QQuickPointerHandler *handler, bool touch, const QEventPoint &point,
                                        bool exclusive) {
    HandlerGrab *grab = handlerGrab(touch, point.id());
    if (exclusive) {
        if (grab->exclusive != handler)
            return;
        grab->exclusive = nullptr;
    } else if (grab->passive.removeAll(handler) == 0) {
        return;
    }
    handler->onGrabChanged(exclusive ? QQuickPointerDevice::UngrabExclusive : QQuickPointerDevice::UngrabPassive,
                           point);
    if (exclusive && handler->isCursorShapeExplicitlySet())
        updateCursor();
}

void QQuickWindowPrivate::clearHandlerGrabs(bool touch, int pointId, bool cancel) {
    QList<HandlerGrab> ended;
    for (auto it = handlerGrabs.begin(); it != handlerGrabs.end();) {
        if (it->touch == touch && (pointId < 0 || it->pointId == pointId)) {
            ended.append(*it);
            it = handlerGrabs.erase(it);
        } else {
            ++it;
        }
    }
    bool cursor = false;
    for (const HandlerGrab &grab : std::as_const(ended)) {
        const QEventPoint point = grabPoint(grab, cancel ? QEventPoint::Unknown : QEventPoint::Released);
        for (const QPointer<QQuickPointerHandler> &h : grab.passive)
            if (h)
                h->onGrabChanged(cancel ? QQuickPointerDevice::CancelGrabPassive : QQuickPointerDevice::UngrabPassive,
                                 point);
        if (QQuickPointerHandler *h = grab.exclusive) {
            cursor = cursor || h->isCursorShapeExplicitlySet();
            h->onGrabChanged(cancel ? QQuickPointerDevice::CancelGrabExclusive : QQuickPointerDevice::UngrabExclusive,
                             point);
        }
    }
    if (cursor)
        updateCursor();
}

void QQuickWindowPrivate::cancelExclusiveHandlers(bool touch) {
    QList<std::pair<QPointer<QQuickPointerHandler>, QEventPoint>> canceled;
    for (HandlerGrab &grab : handlerGrabs) {
        if (grab.touch != touch || !grab.exclusive)
            continue;
        canceled.append({grab.exclusive, grabPoint(grab, QEventPoint::Unknown)});
        grab.exclusive = nullptr;
    }
    for (const auto &[handler, point] : std::as_const(canceled))
        if (handler)
            handler->onGrabChanged(QQuickPointerDevice::CancelGrabExclusive, point);
}

bool QQuickWindowPrivate::deliverToItemHandlers(QQuickItem *item, QtQuickPrivate::PointerEvent *event) {
    const QList<QQuickPointerHandler *> handlers = QQuickItemPrivate::get(item)->pointerHandlers;
    QList<QPointer<QQuickPointerHandler>> guarded;
    for (QQuickPointerHandler *handler : handlers)
        guarded.append(handler);
    const bool wheel = event->type == QEvent::Wheel;
    for (const QPointer<QQuickPointerHandler> &handler : std::as_const(guarded)) {
        if (!handler || handler->isHoverHandler() || handler->isWheelHandler() != wheel)
            continue;
        handler->handlePointerEvent(event);
        if (wheel && event->accepted)
            return true;
    }
    if (wheel || event->points.isEmpty())
        return false;
    for (const QEventPoint &p : std::as_const(event->points))
        if (!exclusiveHandler(event->touch, p.id()))
            return false;
    return true;
}

void QQuickWindowPrivate::deliverToHandlerGrabbers(QtQuickPrivate::PointerEvent *event,
                                                   QList<QQuickPointerHandler *> *delivered) {
    QList<QPointer<QQuickPointerHandler>> passive;
    QList<QPointer<QQuickPointerHandler>> exclusive;
    for (const QEventPoint &p : std::as_const(event->points)) {
        for (const HandlerGrab &grab : std::as_const(handlerGrabs)) {
            if (grab.touch != event->touch || grab.pointId != p.id())
                continue;
            for (const QPointer<QQuickPointerHandler> &h : grab.passive)
                if (h)
                    appendOnce(&passive, h);
            if (grab.exclusive)
                appendOnce(&exclusive, grab.exclusive);
        }
    }
    QList<QQuickPointerHandler *> done;
    for (const auto *list : {&passive, &exclusive}) {
        for (const QPointer<QQuickPointerHandler> &h : *list) {
            if (!h || done.contains(h.data()))
                continue;
            done.append(h.data());
            h->handlePointerEvent(event);
        }
    }
    if (delivered)
        delivered->append(done);
}

bool QQuickWindowPrivate::deliverTouchToHandlers(QtQuickPrivate::PointerEvent *event) {
    QList<QQuickPointerHandler *> delivered;
    deliverToHandlerGrabbers(event, &delivered);
    for (const QEventPoint &p : std::as_const(event->points)) {
        if (p.state() != QEventPoint::Pressed)
            continue;
        const QList<QQuickItem *> items = itemsAt(contentItem, p.scenePosition(), acceptsHandlers, true);
        QList<QPointer<QQuickPointerHandler>> handlers;
        for (QQuickItem *item : items)
            for (QQuickPointerHandler *h : QQuickItemPrivate::get(item)->pointerHandlers)
                if (!h->isHoverHandler() && !h->isWheelHandler())
                    handlers.append(h);
        for (const QPointer<QQuickPointerHandler> &h : std::as_const(handlers)) {
            if (!h || delivered.contains(h.data()))
                continue;
            delivered.append(h.data());
            h->handlePointerEvent(event);
        }
    }
    return hasHandlerGrabs(true);
}

QtQuickPrivate::PointerEvent QQuickWindowPrivate::mouseHandlerEvent(const QMouseEvent *event,
                                                                    QEventPoint::State state) {
    QtQuickPrivate::PointerEvent e;
    e.window = q;
    e.type = event->type();
    e.button = event->button();
    e.buttons = event->buttons();
    e.modifiers = event->modifiers();
    e.timestamp = event->timestamp();
    const bool fresh = state == QEventPoint::Pressed && !hasHandlerGrabs(false);
    HandlerGrab *grab = handlerGrab(false, 0);
    if (fresh)
        grab->scenePressPosition = event->position();
    grab->scenePosition = event->position();
    QEventPoint point(0, state, event->position(), event->globalPosition());
    point.setPosition(event->position());
    point.setPressPosition(grab->scenePressPosition);
    e.points.append(point);
    return e;
}

QtQuickPrivate::PointerEvent QQuickWindowPrivate::touchHandlerEvent(const QTouchEvent *event) {
    QtQuickPrivate::PointerEvent e;
    e.window = q;
    e.type = event->type();
    e.touch = true;
    e.modifiers = event->modifiers();
    e.timestamp = event->timestamp();
    e.button = Qt::LeftButton;
    e.buttons = Qt::LeftButton;
    for (QEventPoint point : event->points()) {
        HandlerGrab *grab = handlerGrab(true, point.id());
        if (point.state() == QEventPoint::Pressed)
            grab->scenePressPosition = point.scenePosition();
        grab->scenePosition = point.scenePosition();
        point.setPosition(point.scenePosition());
        point.setPressPosition(grab->scenePressPosition);
        e.points.append(point);
    }
    return e;
}

void QQuickWindowPrivate::deliverTouchAsMouse(const QEventPoint &point, QEvent::Type type,
                                              Qt::KeyboardModifiers modifiers) {
    if (type == QEvent::None) {
        // The touch was canceled.
        touchMouseId = -1;
        setMouseGrabber(nullptr);
        return;
    }
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, point.scenePosition(), point.globalPosition(), button, buttons, modifiers);
    lastMousePos = point.scenePosition();
    if (type == QEvent::MouseButtonPress) {
        if (!mouseGrabber)
            deliverPress(&event, false);
        return;
    }
    if (QQuickItem *grabber = mouseGrabber) {
        const QPointer<QQuickItem> guard(grabber);
        if (!sendFilteredEvent(grabber, &event) && guard && mouseGrabber == grabber)
            deliverMouse(grabber, &event, type);
    }
    if (type == QEvent::MouseButtonRelease) {
        touchMouseId = -1;
        setMouseGrabber(nullptr);
    }
}

namespace {
int liveHoverHandlers = 0;
} // namespace

void QQuickWindowPrivate::deliverHoverHandlers(const QPointF &scenePos, Qt::KeyboardModifiers modifiers, bool inside) {
    if (liveHoverHandlers == 0 && hoveredHandlers.isEmpty())
        return;
    QList<QPointer<QQuickPointerHandler>> now;
    if (inside && contentItem) {
        const QList<QQuickItem *> items = itemsAt(contentItem, scenePos, acceptsHandlers, true);
        for (QQuickItem *item : items) {
            bool blocked = false;
            for (QQuickPointerHandler *h : QQuickItemPrivate::get(item)->pointerHandlers) {
                if (!h->isHoverHandler())
                    continue;
                auto *hover = static_cast<QQuickHoverHandler *>(h);
                if (!hover->enabled() || !hover->parentContains(scenePos) || !hover->acceptsHover(modifiers))
                    continue;
                now.append(h);
                blocked = blocked || hover->isBlocking();
            }
            if (blocked)
                break;
        }
    }
    const QList<QPointer<QQuickPointerHandler>> before = std::exchange(hoveredHandlers, now);
    bool changed = false;
    for (const QPointer<QQuickPointerHandler> &h : before) {
        if (h && !now.contains(h)) {
            static_cast<QQuickHoverHandler *>(h.data())->setHovered(false, scenePos, modifiers);
            changed = true;
        }
    }
    for (const QPointer<QQuickPointerHandler> &h : std::as_const(now)) {
        if (!h)
            continue;
        changed = changed || !before.contains(h);
        static_cast<QQuickHoverHandler *>(h.data())->setHovered(true, scenePos, modifiers);
    }
    if (changed)
        updateCursor();
}

void QQuickWindowPrivate::handlersRemoved(QQuickItem *item, bool dying) {
    const auto belongs = [item](const QQuickPointerHandler *h) { return h && h->parentItem() == item; };
    QList<std::pair<QPointer<QQuickPointerHandler>, QEventPoint>> canceled;
    QList<std::pair<QPointer<QQuickPointerHandler>, QEventPoint>> canceledPassive;
    for (HandlerGrab &grab : handlerGrabs) {
        if (belongs(grab.exclusive)) {
            canceled.append({grab.exclusive, grabPoint(grab, QEventPoint::Unknown)});
            grab.exclusive = nullptr;
        }
        for (auto it = grab.passive.begin(); it != grab.passive.end();) {
            if (belongs(*it)) {
                canceledPassive.append({*it, grabPoint(grab, QEventPoint::Unknown)});
                it = grab.passive.erase(it);
            } else {
                ++it;
            }
        }
    }
    QList<QPointer<QQuickPointerHandler>> unhovered;
    for (auto it = hoveredHandlers.begin(); it != hoveredHandlers.end();) {
        if (belongs(*it)) {
            unhovered.append(*it);
            it = hoveredHandlers.erase(it);
        } else {
            ++it;
        }
    }
    if (dying)
        return;
    for (const auto &[handler, point] : std::as_const(canceled))
        if (handler)
            handler->onGrabChanged(QQuickPointerDevice::CancelGrabExclusive, point);
    for (const auto &[handler, point] : std::as_const(canceledPassive))
        if (handler)
            handler->onGrabChanged(QQuickPointerDevice::CancelGrabPassive, point);
    for (const QPointer<QQuickPointerHandler> &h : std::as_const(unhovered))
        if (h)
            static_cast<QQuickHoverHandler *>(h.data())->setHovered(false, lastMousePos, Qt::NoModifier);
}

namespace QtQuickPrivate {

// HoverHandlers count themselves, so that the window looks for them as the mouse moves only while there are any.
void hoverHandlerCreated() { ++liveHoverHandlers; }
void hoverHandlerDestroyed() { --liveHoverHandlers; }

void registerPointerHandlerTypes(const char *uri) {
    const QString reason = QStringLiteral("%1 is an abstract base of the pointer handlers");
    qmlRegisterUncreatableType<QQuickPointerDevice>(uri, 2, 12, "PointerDevice",
                                                    QStringLiteral("PointerDevice holds the device enumerations"));
    qmlRegisterUncreatableType<QQuickEventPointEnums>(uri, 2, 12, "EventPoint",
                                                      QStringLiteral("EventPoint holds the point states"));
    qmlRegisterUncreatableType<QQuickPointerHandler>(uri, 2, 12, "PointerHandler",
                                                     reason.arg(QStringLiteral("PointerHandler")));
    qmlRegisterUncreatableType<QQuickPointerDeviceHandler>(uri, 2, 12, "PointerDeviceHandler",
                                                           reason.arg(QStringLiteral("PointerDeviceHandler")));
    qmlRegisterUncreatableType<QQuickSinglePointHandler>(uri, 2, 12, "SinglePointHandler",
                                                         reason.arg(QStringLiteral("SinglePointHandler")));
    qmlRegisterUncreatableType<QQuickMultiPointHandler>(uri, 2, 12, "MultiPointHandler",
                                                        reason.arg(QStringLiteral("MultiPointHandler")));
    qmlRegisterAnonymousType<QQuickDragAxis>(uri, 2);
    qmlRegisterType<QQuickTapHandler>(uri, 2, 12, "TapHandler");
    qmlRegisterType<QQuickDragHandler>(uri, 2, 12, "DragHandler");
    qmlRegisterType<QQuickHoverHandler>(uri, 2, 12, "HoverHandler");
    qmlRegisterType<QQuickPointHandler>(uri, 2, 12, "PointHandler");
    qmlRegisterType<QQuickPinchHandler>(uri, 2, 12, "PinchHandler");
    qmlRegisterType<QQuickWheelHandler>(uri, 2, 14, "WheelHandler");
}

namespace {

Value pointValue(Runtime &rt, const QPointF &p) { return rt.fromVariant(QVariant::fromValue(p)); }

// An event point as QML reads it: where it is and where it went down, in the coordinates of the handler's parent and
// of the scene. The scene press position is worked out from the others, so it holds while the parent does not
// move during the press.
Value eventPointValue(Runtime &rt, const QEventPoint &point) {
    Object *o = rt.heap.make<Object>(rt.objectProto, Object::Class::Host);
    o->variant = QVariant::fromValue(point);
    o->setOwn(QStringLiteral("id"), Value::number(point.id()));
    o->setOwn(QStringLiteral("state"), Value::number(static_cast<int>(point.state())));
    o->setOwn(QStringLiteral("position"), pointValue(rt, point.position()));
    o->setOwn(QStringLiteral("scenePosition"), pointValue(rt, point.scenePosition()));
    o->setOwn(QStringLiteral("globalPosition"), pointValue(rt, point.globalPosition()));
    o->setOwn(QStringLiteral("pressPosition"), pointValue(rt, point.pressPosition()));
    o->setOwn(QStringLiteral("scenePressPosition"),
              pointValue(rt, point.pressPosition() + (point.scenePosition() - point.position())));
    o->setOwn(QStringLiteral("pressure"), Value::number(point.pressure()));
    o->setOwn(QStringLiteral("accepted"), Value::boolean(point.isAccepted()));
    return Value::object(o);
}

Value handlerPointValue(Runtime &rt, const QQuickHandlerPoint &point) {
    Object *o = rt.heap.make<Object>(rt.objectProto, Object::Class::Host);
    o->variant = QVariant::fromValue(point);
    o->setOwn(QStringLiteral("id"), Value::number(point.id()));
    o->setOwn(QStringLiteral("position"), pointValue(rt, point.position()));
    o->setOwn(QStringLiteral("scenePosition"), pointValue(rt, point.scenePosition()));
    o->setOwn(QStringLiteral("pressPosition"), pointValue(rt, point.pressPosition()));
    o->setOwn(QStringLiteral("scenePressPosition"), pointValue(rt, point.scenePressPosition()));
    o->setOwn(QStringLiteral("sceneGrabPosition"), pointValue(rt, point.sceneGrabPosition()));
    o->setOwn(QStringLiteral("pressedButtons"), Value::number(point.pressedButtons().toInt()));
    o->setOwn(QStringLiteral("modifiers"), Value::number(point.modifiers().toInt()));
    o->setOwn(QStringLiteral("velocity"), rt.fromVariant(QVariant::fromValue(point.velocity())));
    o->setOwn(QStringLiteral("pressure"), Value::number(point.pressure()));
    return Value::object(o);
}

} // namespace

void installPointerHandlerValueHooks(Runtime *rt) {
    auto previous = rt->fromVariantHook;
    rt->fromVariantHook = [rt, previous](const QVariant &variant, Value *out) {
        const QMetaType type = variant.metaType();
        if (type == QMetaType::fromType<QEventPoint>())
            *out = eventPointValue(*rt, variant.value<QEventPoint>());
        else if (type == QMetaType::fromType<QQuickHandlerPoint>())
            *out = handlerPointValue(*rt, variant.value<QQuickHandlerPoint>());
        else
            return previous ? previous(variant, out) : false;
        return true;
    };
}

} // namespace QtQuickPrivate

#include "moc_qquickpointerhandler_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
