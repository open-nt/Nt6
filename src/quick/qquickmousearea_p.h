// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtQuick/qquickitem.h>

#include <limits>

// The "mouse" of the signals of MouseArea.
class QQuickMouseEvent : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x CONSTANT)
    Q_PROPERTY(qreal y READ y CONSTANT)
    Q_PROPERTY(int button READ button CONSTANT)
    Q_PROPERTY(int buttons READ buttons CONSTANT)
    Q_PROPERTY(int modifiers READ modifiers CONSTANT)
    Q_PROPERTY(bool wasHeld READ wasHeld CONSTANT)
    Q_PROPERTY(bool isClick READ isClick CONSTANT)
    Q_PROPERTY(bool accepted READ isAccepted WRITE setAccepted)

public:
    QQuickMouseEvent() = default;
    void reset(qreal x, qreal y, Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
               bool isClick = false, bool wasHeld = false);

    qreal x() const { return m_x; }
    qreal y() const { return m_y; }
    int button() const { return m_button; }
    int buttons() const { return m_buttons; }
    int modifiers() const { return m_modifiers; }
    bool wasHeld() const { return m_wasHeld; }
    bool isClick() const { return m_isClick; }
    bool isAccepted() const { return m_accepted; }
    void setAccepted(bool accepted) { m_accepted = accepted; }

private:
    qreal m_x = 0;
    qreal m_y = 0;
    int m_button = 0;
    int m_buttons = 0;
    int m_modifiers = 0;
    bool m_wasHeld = false;
    bool m_isClick = false;
    bool m_accepted = true;
};

// The "wheel" of MouseArea's wheel signal.
class QQuickWheelEvent : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal x READ x CONSTANT)
    Q_PROPERTY(qreal y READ y CONSTANT)
    Q_PROPERTY(QPoint angleDelta READ angleDelta CONSTANT)
    Q_PROPERTY(QPoint pixelDelta READ pixelDelta CONSTANT)
    Q_PROPERTY(int buttons READ buttons CONSTANT)
    Q_PROPERTY(int modifiers READ modifiers CONSTANT)
    Q_PROPERTY(bool inverted READ inverted CONSTANT)
    Q_PROPERTY(bool accepted READ isAccepted WRITE setAccepted)

public:
    QQuickWheelEvent() = default;
    void reset(const QWheelEvent *event);

    qreal x() const { return m_x; }
    qreal y() const { return m_y; }
    QPoint angleDelta() const { return m_angleDelta; }
    QPoint pixelDelta() const { return m_pixelDelta; }
    int buttons() const { return m_buttons; }
    int modifiers() const { return m_modifiers; }
    bool inverted() const { return m_inverted; }
    bool isAccepted() const { return m_accepted; }
    void setAccepted(bool accepted) { m_accepted = accepted; }

private:
    qreal m_x = 0;
    qreal m_y = 0;
    QPoint m_angleDelta;
    QPoint m_pixelDelta;
    int m_buttons = 0;
    int m_modifiers = 0;
    bool m_inverted = false;
    bool m_accepted = true;
};

// MouseArea's "drag" group: the item that a press and move drags, and where it may go.
class QQuickDrag : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *target READ target WRITE setTarget RESET resetTarget NOTIFY targetChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(Axis axis READ axis WRITE setAxis NOTIFY axisChanged)
    Q_PROPERTY(qreal minimumX READ xmin WRITE setXmin NOTIFY minimumXChanged)
    Q_PROPERTY(qreal maximumX READ xmax WRITE setXmax NOTIFY maximumXChanged)
    Q_PROPERTY(qreal minimumY READ ymin WRITE setYmin NOTIFY minimumYChanged)
    Q_PROPERTY(qreal maximumY READ ymax WRITE setYmax NOTIFY maximumYChanged)
    Q_PROPERTY(bool filterChildren READ filterChildren WRITE setFilterChildren NOTIFY filterChildrenChanged)
    Q_PROPERTY(qreal threshold READ threshold WRITE setThreshold RESET resetThreshold NOTIFY thresholdChanged)

public:
    enum Axis { XAxis = 0x01, YAxis = 0x02, XAndYAxis = 0x03, XandYAxis = XAndYAxis };
    Q_ENUM(Axis)

    explicit QQuickDrag(QObject *parent = nullptr) : QObject(parent) {}

    QQuickItem *target() const { return m_target; }
    void setTarget(QQuickItem *target);
    void resetTarget() { setTarget(nullptr); }
    bool active() const { return m_active; }
    void setActive(bool active);
    Axis axis() const { return m_axis; }
    void setAxis(Axis axis);
    qreal xmin() const { return m_xmin; }
    void setXmin(qreal x);
    qreal xmax() const { return m_xmax; }
    void setXmax(qreal x);
    qreal ymin() const { return m_ymin; }
    void setYmin(qreal y);
    qreal ymax() const { return m_ymax; }
    void setYmax(qreal y);
    bool filterChildren() const { return m_filterChildren; }
    void setFilterChildren(bool filter);
    qreal threshold() const { return m_threshold; }
    void setThreshold(qreal threshold);
    void resetThreshold() { setThreshold(10); }

signals:
    void targetChanged() { emitSignal(&QQuickDrag::targetChanged); }
    void activeChanged() { emitSignal(&QQuickDrag::activeChanged); }
    void axisChanged() { emitSignal(&QQuickDrag::axisChanged); }
    void minimumXChanged() { emitSignal(&QQuickDrag::minimumXChanged); }
    void maximumXChanged() { emitSignal(&QQuickDrag::maximumXChanged); }
    void minimumYChanged() { emitSignal(&QQuickDrag::minimumYChanged); }
    void maximumYChanged() { emitSignal(&QQuickDrag::maximumYChanged); }
    void filterChildrenChanged() { emitSignal(&QQuickDrag::filterChildrenChanged); }
    void thresholdChanged() { emitSignal(&QQuickDrag::thresholdChanged); }

private:
    QPointer<QQuickItem> m_target;
    Axis m_axis = XAndYAxis;
    qreal m_xmin = -std::numeric_limits<qreal>::max();
    qreal m_xmax = std::numeric_limits<qreal>::max();
    qreal m_ymin = -std::numeric_limits<qreal>::max();
    qreal m_ymax = std::numeric_limits<qreal>::max();
    qreal m_threshold = 10;
    bool m_active = false;
    bool m_filterChildren = false;
};

// MouseArea: an invisible item that turns presses, moves, wheel turns and hovers into signals.
class QQuickMouseArea : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal mouseX READ mouseX NOTIFY mouseXChanged)
    Q_PROPERTY(qreal mouseY READ mouseY NOTIFY mouseYChanged)
    Q_PROPERTY(bool containsMouse READ hovered NOTIFY hoveredChanged)
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)
    Q_PROPERTY(bool containsPress READ containsPress NOTIFY containsPressChanged)
    Q_PROPERTY(Qt::MouseButtons pressedButtons READ pressedButtons NOTIFY pressedButtonsChanged)
    Q_PROPERTY(
        Qt::MouseButtons acceptedButtons READ acceptedButtons WRITE setAcceptedButtons NOTIFY acceptedButtonsChanged)
    Q_PROPERTY(bool hoverEnabled READ hoverEnabled WRITE setHoverEnabled NOTIFY hoverEnabledChanged)
    Q_PROPERTY(bool preventStealing READ preventStealing WRITE setPreventStealing NOTIFY preventStealingChanged)
    Q_PROPERTY(bool propagateComposedEvents READ propagateComposedEvents WRITE setPropagateComposedEvents NOTIFY
                   propagateComposedEventsChanged)
    Q_PROPERTY(int pressAndHoldInterval READ pressAndHoldInterval WRITE setPressAndHoldInterval RESET
                   resetPressAndHoldInterval NOTIFY pressAndHoldIntervalChanged)
    Q_PROPERTY(
        Qt::CursorShape cursorShape READ cursorShape WRITE setCursorShape RESET unsetCursor NOTIFY cursorShapeChanged)
    Q_PROPERTY(QQuickDrag *drag READ drag CONSTANT)
    Q_PROPERTY(bool scrollGestureEnabled READ scrollGestureEnabled WRITE setScrollGestureEnabled NOTIFY
                   scrollGestureEnabledChanged)

public:
    explicit QQuickMouseArea(QQuickItem *parent = nullptr);
    ~QQuickMouseArea() override;

    qreal mouseX() const { return m_mouse.x(); }
    qreal mouseY() const { return m_mouse.y(); }
    bool hovered() const { return m_hovered; }
    bool isPressed() const { return m_pressed != Qt::NoButton; }
    bool containsPress() const { return isPressed() && m_hovered; }
    Qt::MouseButtons pressedButtons() const { return m_pressedButtons; }
    Qt::MouseButtons acceptedButtons() const { return acceptedMouseButtons(); }
    void setAcceptedButtons(Qt::MouseButtons buttons);
    bool hoverEnabled() const { return acceptHoverEvents(); }
    void setHoverEnabled(bool enabled);
    bool preventStealing() const { return m_preventStealing; }
    void setPreventStealing(bool prevent);
    bool propagateComposedEvents() const { return m_propagate; }
    void setPropagateComposedEvents(bool propagate);
    int pressAndHoldInterval() const { return m_holdInterval; }
    void setPressAndHoldInterval(int interval);
    void resetPressAndHoldInterval() { setPressAndHoldInterval(800); }
    Qt::CursorShape cursorShape() const;
    void setCursorShape(Qt::CursorShape shape);
    QQuickDrag *drag() const { return m_drag; }
    bool scrollGestureEnabled() const { return m_scrollGesture; }
    void setScrollGestureEnabled(bool enabled);

signals:
    void mouseXChanged(QQuickMouseEvent *mouse) { emitSignal(&QQuickMouseArea::mouseXChanged, mouse); }
    void mouseYChanged(QQuickMouseEvent *mouse) { emitSignal(&QQuickMouseArea::mouseYChanged, mouse); }
    void hoveredChanged() { emitSignal(&QQuickMouseArea::hoveredChanged); }
    void pressedChanged() { emitSignal(&QQuickMouseArea::pressedChanged); }
    void containsPressChanged() { emitSignal(&QQuickMouseArea::containsPressChanged); }
    void pressedButtonsChanged() { emitSignal(&QQuickMouseArea::pressedButtonsChanged); }
    void acceptedButtonsChanged() { emitSignal(&QQuickMouseArea::acceptedButtonsChanged); }
    void hoverEnabledChanged() { emitSignal(&QQuickMouseArea::hoverEnabledChanged); }
    void preventStealingChanged() { emitSignal(&QQuickMouseArea::preventStealingChanged); }
    void propagateComposedEventsChanged() { emitSignal(&QQuickMouseArea::propagateComposedEventsChanged); }
    void pressAndHoldIntervalChanged() { emitSignal(&QQuickMouseArea::pressAndHoldIntervalChanged); }
    void cursorShapeChanged() { emitSignal(&QQuickMouseArea::cursorShapeChanged); }
    void scrollGestureEnabledChanged() { emitSignal(&QQuickMouseArea::scrollGestureEnabledChanged); }
    void positionChanged(QQuickMouseEvent *mouse) { emitSignal(&QQuickMouseArea::positionChanged, mouse); }
    void pressed(QQuickMouseEvent *mouse) {
        emitSignal(static_cast<void (QQuickMouseArea::*)(QQuickMouseEvent *)>(&QQuickMouseArea::pressed), mouse);
    }
    void pressAndHold(QQuickMouseEvent *mouse) { emitSignal(&QQuickMouseArea::pressAndHold, mouse); }
    void released(QQuickMouseEvent *mouse) { emitSignal(&QQuickMouseArea::released, mouse); }
    void clicked(QQuickMouseEvent *mouse) { emitSignal(&QQuickMouseArea::clicked, mouse); }
    void doubleClicked(QQuickMouseEvent *mouse) { emitSignal(&QQuickMouseArea::doubleClicked, mouse); }
    void wheel(QQuickWheelEvent *wheel) { emitSignal(&QQuickMouseArea::wheel, wheel); }
    void entered() { emitSignal(&QQuickMouseArea::entered); }
    void exited() { emitSignal(&QQuickMouseArea::exited); }
    void canceled() { emitSignal(&QQuickMouseArea::canceled); }

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void hoverEnterEvent(QHoverEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool childMouseEventFilter(QQuickItem *item, QEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void setHovered(bool hovered);
    void setPressedState(Qt::MouseButton button, Qt::MouseButtons buttons);
    void moveMouse(const QPointF &position, Qt::MouseButton button, Qt::MouseButtons buttons,
                   Qt::KeyboardModifiers modifiers);
    void ungrab();

    QQuickMouseEvent m_mouse;
    QQuickWheelEvent m_wheel;
    QQuickDrag *m_drag = nullptr;
    QTimer m_holdTimer;
    QPointF m_sceneStart;
    QPointF m_targetStart;
    Qt::MouseButton m_pressed = Qt::NoButton;
    Qt::MouseButtons m_pressedButtons;
    Qt::KeyboardModifiers m_modifiers;
    int m_holdInterval = 800;
    bool m_hovered = false;
    bool m_held = false;
    bool m_doubleClick = false;
    bool m_preventStealing = false;
    bool m_propagate = false;
    bool m_scrollGesture = true;
    bool m_dragging = false;
};
