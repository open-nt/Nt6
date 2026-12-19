// MIT License - see LICENSE
#include "qquickmousearea_p.h"

#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>

void QQuickMouseEvent::reset(qreal x, qreal y, Qt::MouseButton button, Qt::MouseButtons buttons,
                             Qt::KeyboardModifiers modifiers, bool isClick, bool wasHeld) {
    m_x = x;
    m_y = y;
    m_button = static_cast<int>(button);
    m_buttons = static_cast<int>(buttons.toInt());
    m_modifiers = static_cast<int>(modifiers.toInt());
    m_isClick = isClick;
    m_wasHeld = wasHeld;
    m_accepted = true;
}

void QQuickWheelEvent::reset(const QWheelEvent *event) {
    m_x = event->position().x();
    m_y = event->position().y();
    m_angleDelta = event->angleDelta();
    m_pixelDelta = event->pixelDelta();
    m_buttons = static_cast<int>(event->buttons().toInt());
    m_modifiers = static_cast<int>(event->modifiers().toInt());
    m_inverted = event->inverted();
    m_accepted = true;
}

void QQuickDrag::setTarget(QQuickItem *target) {
    if (m_target == target)
        return;
    m_target = target;
    emit targetChanged();
}

void QQuickDrag::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
}

void QQuickDrag::setAxis(Axis axis) {
    if (m_axis == axis)
        return;
    m_axis = axis;
    emit axisChanged();
}

void QQuickDrag::setXmin(qreal x) {
    if (qFuzzyCompare(m_xmin, x))
        return;
    m_xmin = x;
    emit minimumXChanged();
}

void QQuickDrag::setXmax(qreal x) {
    if (qFuzzyCompare(m_xmax, x))
        return;
    m_xmax = x;
    emit maximumXChanged();
}

void QQuickDrag::setYmin(qreal y) {
    if (qFuzzyCompare(m_ymin, y))
        return;
    m_ymin = y;
    emit minimumYChanged();
}

void QQuickDrag::setYmax(qreal y) {
    if (qFuzzyCompare(m_ymax, y))
        return;
    m_ymax = y;
    emit maximumYChanged();
}

void QQuickDrag::setFilterChildren(bool filter) {
    if (m_filterChildren == filter)
        return;
    m_filterChildren = filter;
    emit filterChildrenChanged();
}

void QQuickDrag::setThreshold(qreal threshold) {
    if (qFuzzyCompare(m_threshold, threshold))
        return;
    m_threshold = threshold;
    emit thresholdChanged();
}

QQuickMouseArea::QQuickMouseArea(QQuickItem *parent) : QQuickItem(parent), m_drag(new QQuickDrag(this)) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setFiltersChildMouseEvents(false);
    m_holdTimer.setSingleShot(true);
    connect(&m_holdTimer, &QTimer::timeout, this, [this] {
        if (!isPressed() || m_dragging)
            return;
        m_held = true;
        m_mouse.reset(m_mouse.x(), m_mouse.y(), m_pressed, m_pressedButtons, m_modifiers, false, true);
        emit pressAndHold(&m_mouse);
    });
    connect(m_drag, &QQuickDrag::filterChildrenChanged, this,
            [this] { setFiltersChildMouseEvents(m_drag->filterChildren()); });
}

QQuickMouseArea::~QQuickMouseArea() = default;

void QQuickMouseArea::setAcceptedButtons(Qt::MouseButtons buttons) {
    if (acceptedMouseButtons() == buttons)
        return;
    setAcceptedMouseButtons(buttons);
    emit acceptedButtonsChanged();
}

void QQuickMouseArea::setHoverEnabled(bool enabled) {
    if (acceptHoverEvents() == enabled)
        return;
    setAcceptHoverEvents(enabled);
    if (!enabled && !isPressed())
        setHovered(false);
    emit hoverEnabledChanged();
}

void QQuickMouseArea::setPreventStealing(bool prevent) {
    if (m_preventStealing == prevent)
        return;
    m_preventStealing = prevent;
    setKeepMouseGrab(prevent && isPressed());
    emit preventStealingChanged();
}

void QQuickMouseArea::setPropagateComposedEvents(bool propagate) {
    if (m_propagate == propagate)
        return;
    m_propagate = propagate;
    emit propagateComposedEventsChanged();
}

void QQuickMouseArea::setPressAndHoldInterval(int interval) {
    if (m_holdInterval == interval)
        return;
    m_holdInterval = interval;
    emit pressAndHoldIntervalChanged();
}

Qt::CursorShape QQuickMouseArea::cursorShape() const { return cursor().shape(); }

void QQuickMouseArea::setCursorShape(Qt::CursorShape shape) {
    if (cursor().shape() == shape)
        return;
    setCursor(QCursor(shape));
    emit cursorShapeChanged();
}

void QQuickMouseArea::setScrollGestureEnabled(bool enabled) {
    if (m_scrollGesture == enabled)
        return;
    m_scrollGesture = enabled;
    emit scrollGestureEnabledChanged();
}

void QQuickMouseArea::setHovered(bool hovered) {
    if (m_hovered == hovered)
        return;
    const bool oldContainsPress = containsPress();
    m_hovered = hovered;
    emit hoveredChanged();
    if (hovered)
        emit entered();
    else
        emit exited();
    if (containsPress() != oldContainsPress)
        emit containsPressChanged();
}

void QQuickMouseArea::setPressedState(Qt::MouseButton button, Qt::MouseButtons buttons) {
    const bool wasPressed = isPressed();
    const bool oldContainsPress = containsPress();
    const Qt::MouseButtons oldButtons = m_pressedButtons;
    m_pressed = button;
    m_pressedButtons = buttons & acceptedMouseButtons();
    if (m_pressedButtons != oldButtons)
        emit pressedButtonsChanged();
    if (isPressed() != wasPressed)
        emit pressedChanged();
    if (containsPress() != oldContainsPress)
        emit containsPressChanged();
}

void QQuickMouseArea::moveMouse(const QPointF &position, Qt::MouseButton button, Qt::MouseButtons buttons,
                                Qt::KeyboardModifiers modifiers) {
    const bool xMoved = !qFuzzyCompare(m_mouse.x() + 1, position.x() + 1);
    const bool yMoved = !qFuzzyCompare(m_mouse.y() + 1, position.y() + 1);
    m_mouse.reset(position.x(), position.y(), button, buttons, modifiers);
    if (xMoved)
        emit mouseXChanged(&m_mouse);
    if (yMoved)
        emit mouseYChanged(&m_mouse);
}

void QQuickMouseArea::mousePressEvent(QMouseEvent *event) {
    if (!isEnabled() || !(acceptedMouseButtons() & event->button())) {
        event->ignore();
        return;
    }
    m_held = false;
    m_dragging = false;
    m_modifiers = event->modifiers();
    m_sceneStart = mapToScene(event->position());
    if (QQuickItem *target = m_drag->target())
        m_targetStart = target->position();
    moveMouse(event->position(), event->button(), event->buttons(), event->modifiers());
    setHovered(true);
    setPressedState(event->button(), event->buttons());
    emit pressed(&m_mouse);
    if (!m_mouse.isAccepted()) {
        setPressedState(Qt::NoButton, Qt::NoButton);
        if (!acceptHoverEvents())
            setHovered(false);
        event->ignore();
        return;
    }
    if (m_preventStealing)
        setKeepMouseGrab(true);
    if (m_holdInterval >= 0)
        m_holdTimer.start(m_holdInterval);
    event->accept();
}

void QQuickMouseArea::mouseMoveEvent(QMouseEvent *event) {
    if (!isPressed()) {
        event->ignore();
        return;
    }
    const QPointF pos = event->position();
    if (QQuickItem *target = m_drag->target(); target && isEnabled()) {
        const QPointF scenePos = mapToScene(pos);
        const QPointF delta = scenePos - m_sceneStart;
        if (!m_dragging && (std::abs(delta.x()) > m_drag->threshold() || std::abs(delta.y()) > m_drag->threshold())) {
            m_dragging = true;
            m_holdTimer.stop();
            // The drag starts here, so that the target does not jump by the threshold.
            m_sceneStart = scenePos;
            m_targetStart = target->position();
            setKeepMouseGrab(true);
            m_drag->setActive(true);
        } else if (m_dragging) {
            const QQuickItem *parent = target->parentItem();
            const QPointF moved = parent ? parent->mapFromScene(scenePos) - parent->mapFromScene(m_sceneStart) : delta;
            QPointF next = m_targetStart + moved;
            if (!(m_drag->axis() & QQuickDrag::XAxis))
                next.setX(target->x());
            else
                next.setX(std::clamp(next.x(), m_drag->xmin(), std::max(m_drag->xmin(), m_drag->xmax())));
            if (!(m_drag->axis() & QQuickDrag::YAxis))
                next.setY(target->y());
            else
                next.setY(std::clamp(next.y(), m_drag->ymin(), std::max(m_drag->ymin(), m_drag->ymax())));
            target->setPosition(next);
        }
    }
    setHovered(contains(pos) || m_dragging);
    moveMouse(pos, Qt::NoButton, event->buttons(), event->modifiers());
    emit positionChanged(&m_mouse);
    event->accept();
}

void QQuickMouseArea::mouseReleaseEvent(QMouseEvent *event) {
    if (!isPressed() || event->button() != m_pressed) {
        if (isPressed()) {
            // Another button let go while the first is held.
            setPressedState(m_pressed, event->buttons());
            event->accept();
        } else {
            event->ignore();
        }
        return;
    }
    m_holdTimer.stop();
    const bool wasDragging = m_dragging;
    m_dragging = false;
    m_drag->setActive(false);
    setKeepMouseGrab(false);
    const bool inside = contains(event->position());
    const bool isClick = inside && !wasDragging && !m_held;
    m_mouse.reset(event->position().x(), event->position().y(), event->button(), event->buttons(), event->modifiers(),
                  isClick, m_held);
    setPressedState(Qt::NoButton, Qt::NoButton);
    emit released(&m_mouse);
    if (isClick && !m_doubleClick) {
        m_mouse.reset(event->position().x(), event->position().y(), event->button(), event->buttons(),
                      event->modifiers(), true, false);
        emit clicked(&m_mouse);
    }
    m_doubleClick = false;
    if (!acceptHoverEvents() || !inside)
        setHovered(false);
    event->accept();
}

void QQuickMouseArea::mouseDoubleClickEvent(QMouseEvent *event) {
    if (!isEnabled() || !(acceptedMouseButtons() & event->button())) {
        event->ignore();
        return;
    }
    m_mouse.reset(event->position().x(), event->position().y(), event->button(), event->buttons(), event->modifiers(),
                  true, false);
    m_mouse.setAccepted(false);
    if (isSignalConnected(QMetaMethod::fromSignal(&QQuickMouseArea::doubleClicked))) {
        m_mouse.setAccepted(true);
        emit doubleClicked(&m_mouse);
    }
    m_doubleClick = m_mouse.isAccepted();
    // The press of a double click is delivered as a press as well.
    if (!isPressed()) {
        QMouseEvent press(QEvent::MouseButtonPress, event->position(), event->globalPosition(), event->button(),
                          event->buttons(), event->modifiers());
        press.setTimestamp(event->timestamp());
        mousePressEvent(&press);
        event->setAccepted(press.isAccepted());
        return;
    }
    event->accept();
}

void QQuickMouseArea::ungrab() {
    m_holdTimer.stop();
    m_dragging = false;
    m_drag->setActive(false);
    m_doubleClick = false;
    if (isPressed()) {
        setPressedState(Qt::NoButton, Qt::NoButton);
        emit canceled();
    }
    if (!acceptHoverEvents())
        setHovered(false);
}

void QQuickMouseArea::mouseUngrabEvent() { ungrab(); }

void QQuickMouseArea::hoverEnterEvent(QHoverEvent *event) {
    if (!isEnabled()) {
        event->ignore();
        return;
    }
    setHovered(true);
    moveMouse(event->position(), Qt::NoButton, Qt::NoButton, event->modifiers());
    emit positionChanged(&m_mouse);
}

void QQuickMouseArea::hoverMoveEvent(QHoverEvent *event) {
    if (!isEnabled() || isPressed()) {
        event->ignore();
        return;
    }
    moveMouse(event->position(), Qt::NoButton, Qt::NoButton, event->modifiers());
    emit positionChanged(&m_mouse);
}

void QQuickMouseArea::hoverLeaveEvent(QHoverEvent *event) {
    Q_UNUSED(event)
    if (!isPressed())
        setHovered(false);
}

void QQuickMouseArea::wheelEvent(QWheelEvent *event) {
    if (!isEnabled() || !isSignalConnected(QMetaMethod::fromSignal(&QQuickMouseArea::wheel))) {
        event->ignore();
        return;
    }
    m_wheel.reset(event);
    emit wheel(&m_wheel);
    event->setAccepted(m_wheel.isAccepted());
}

bool QQuickMouseArea::childMouseEventFilter(QQuickItem *item, QEvent *event) {
    Q_UNUSED(item)
    if (!m_drag->filterChildren() || !m_drag->target())
        return false;
    // With filterChildren, a drag that starts on a child is taken over by the area.
    if (event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        mousePressEvent(mouse);
        mouse->setAccepted(false);
        return false;
    }
    if (event->type() == QEvent::MouseMove && isPressed()) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        const bool wasDragging = m_dragging;
        mouseMoveEvent(mouse);
        if (m_dragging && !wasDragging) {
            grabMouse();
            return true;
        }
        return m_dragging;
    }
    if (event->type() == QEvent::MouseButtonRelease && isPressed() && !m_dragging) {
        ungrab();
        return false;
    }
    return false;
}

void QQuickMouseArea::itemChange(ItemChange change, const ItemChangeData &value) {
    if ((change == ItemVisibleHasChanged || change == ItemEnabledHasChanged) && !value.boolValue) {
        ungrab();
        setHovered(false);
    }
    QQuickItem::itemChange(change, value);
}

#include "moc_qquickmousearea_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
