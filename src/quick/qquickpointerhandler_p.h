// MIT License - see LICENSE
#pragma once

// The pointer handlers of QtQuick: TapHandler, DragHandler, HoverHandler, WheelHandler, PinchHandler and
// PointHandler, their bases, and what the window needs to give them events and grabs.

#include "qquickmousearea_p.h"

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qvectornd.h>
#include <QtQuick/qquickitem.h>

#include <limits>

class QQuickPointerHandler;
class QQuickWindow;

namespace QtJSPrivate {
class Runtime;
}

// The enumerations of the QML type PointerDevice: kinds of devices and pointers, and how a grab changed.
class QQuickPointerDevice : public QObject {
    Q_OBJECT

public:
    enum DeviceType {
        Unknown = 0x0000,
        Mouse = 0x0001,
        TouchScreen = 0x0002,
        TouchPad = 0x0004,
        Puck = 0x0008,
        Stylus = 0x0010,
        Airbrush = 0x0020,
        Keyboard = 0x1000,
        AllDevices = 0x7FFFFFFF
    };
    Q_DECLARE_FLAGS(DeviceTypes, DeviceType)
    Q_FLAG(DeviceTypes)

    enum PointerType {
        Generic = 0x0001,
        Finger = 0x0002,
        Pen = 0x0004,
        Eraser = 0x0008,
        Cursor = 0x0010,
        AllPointerTypes = 0x7FFF
    };
    Q_DECLARE_FLAGS(PointerTypes, PointerType)
    Q_FLAG(PointerTypes)

    enum GrabTransition {
        GrabPassive = 0x01,
        UngrabPassive = 0x02,
        CancelGrabPassive = 0x03,
        OverrideGrabPassive = 0x04,
        GrabExclusive = 0x10,
        UngrabExclusive = 0x20,
        CancelGrabExclusive = 0x30
    };
    Q_ENUM(GrabTransition)

    explicit QQuickPointerDevice(QObject *parent = nullptr) : QObject(parent) {}
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickPointerDevice::DeviceTypes)
Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickPointerDevice::PointerTypes)

// The enumeration of the QML type EventPoint: what a point did.
class QQuickEventPointEnums : public QObject {
    Q_OBJECT

public:
    enum State {
        Unknown = QEventPoint::Unknown,
        Stationary = QEventPoint::Stationary,
        Pressed = QEventPoint::Pressed,
        Updated = QEventPoint::Updated,
        Released = QEventPoint::Released
    };
    Q_ENUM(State)

    explicit QQuickEventPointEnums(QObject *parent = nullptr) : QObject(parent) {}
};

// The point of a single-point handler, and the centroid of a multi-point handler, as QML reads them.
class QQuickHandlerPoint {
    Q_GADGET
    Q_PROPERTY(int id READ id)
    Q_PROPERTY(QPointF position READ position)
    Q_PROPERTY(QPointF scenePosition READ scenePosition)
    Q_PROPERTY(QPointF pressPosition READ pressPosition)
    Q_PROPERTY(QPointF scenePressPosition READ scenePressPosition)
    Q_PROPERTY(QPointF sceneGrabPosition READ sceneGrabPosition)
    Q_PROPERTY(Qt::MouseButtons pressedButtons READ pressedButtons)
    Q_PROPERTY(Qt::KeyboardModifiers modifiers READ modifiers)
    Q_PROPERTY(QVector2D velocity READ velocity)
    Q_PROPERTY(qreal pressure READ pressure)

public:
    int id() const { return m_id; }
    QPointF position() const { return m_position; }
    QPointF scenePosition() const { return m_scenePosition; }
    QPointF pressPosition() const { return m_pressPosition; }
    QPointF scenePressPosition() const { return m_scenePressPosition; }
    QPointF sceneGrabPosition() const { return m_sceneGrabPosition; }
    Qt::MouseButtons pressedButtons() const { return m_pressedButtons; }
    Qt::KeyboardModifiers modifiers() const { return m_modifiers; }
    QVector2D velocity() const { return m_velocity; }
    qreal pressure() const { return m_pressure; }

    bool operator==(const QQuickHandlerPoint &o) const;
    bool operator!=(const QQuickHandlerPoint &o) const { return !(*this == o); }

    int m_id = -1;
    QPointF m_position;
    QPointF m_scenePosition;
    QPointF m_pressPosition;
    QPointF m_scenePressPosition;
    QPointF m_sceneGrabPosition;
    Qt::MouseButtons m_pressedButtons;
    Qt::KeyboardModifiers m_modifiers;
    QVector2D m_velocity;
    qreal m_pressure = 0;
};

namespace QtQuickPrivate {

// The default of acceptedModifiers, which lets a handler react whatever modifiers are held: every modifier, as
// Qt.KeyboardModifierMask is in Qt.
inline constexpr Qt::KeyboardModifiers anyModifier =
    Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier | Qt::KeypadModifier;

// An event as the window offers it to handlers. Positions are in scene coordinates: each point's position() and
// scenePosition() are where it is, and its pressPosition() is where it went down.
struct PointerEvent {
    QQuickWindow *window = nullptr;
    QEvent::Type type = QEvent::None;
    bool touch = false;
    QList<QEventPoint> points;
    Qt::MouseButton button = Qt::NoButton;
    Qt::MouseButtons buttons;
    Qt::KeyboardModifiers modifiers;
    ulong timestamp = 0;
    const QWheelEvent *wheel = nullptr;
    // True once a handler took a wheel event.
    bool accepted = false;

    QQuickPointerDevice::DeviceType device() const {
        return touch ? QQuickPointerDevice::TouchScreen : QQuickPointerDevice::Mouse;
    }
    QQuickPointerDevice::PointerType pointerType() const {
        return touch ? QQuickPointerDevice::Finger : QQuickPointerDevice::Generic;
    }
    const QEventPoint *pointById(int id) const;
};

// True if the item has pointer handlers.
bool hasPointerHandlers(const QQuickItem *item);
// True if a handler of the item reaches `local`, a point in the item's coordinates, through its margin.
bool handlerMarginContains(const QQuickItem *item, const QPointF &local);
// Makes `handler` belong to `item`: QML calls this for a handler declared inside an item.
void attachPointerHandler(QQuickPointerHandler *handler, QQuickItem *item);
void hoverHandlerCreated();
void hoverHandlerDestroyed();
// Gives `item` the scale and rotation, and moves it so that `itemPoint`, a point in its own coordinates, lands on
// `parentPoint` in the coordinates of its parent; moveX and moveY say which coordinates may change.
void transformItemAround(QQuickItem *item, const QPointF &itemPoint, const QPointF &parentPoint, qreal scale,
                         qreal rotation, bool moveX = true, bool moveY = true);
// Registers the handler types with the QtQuick module, and teaches an engine to read event points.
void registerPointerHandlerTypes(const char *uri);
void installPointerHandlerValueHooks(QtJSPrivate::Runtime *rt);

} // namespace QtQuickPrivate

// PointerHandler: the base of the handlers. A handler belongs to the item it is declared in, its parent, and acts
// on its target, by default that same item.
class QQuickPointerHandler : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(QQuickItem *target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(QQuickItem *parent READ parentItem WRITE setParentItem NOTIFY parentChanged)
    Q_PROPERTY(
        GrabPermissions grabPermissions READ grabPermissions WRITE setGrabPermissions NOTIFY grabPermissionChanged)
    Q_PROPERTY(qreal margin READ margin WRITE setMargin NOTIFY marginChanged)
    Q_PROPERTY(int dragThreshold READ dragThreshold WRITE setDragThreshold RESET resetDragThreshold NOTIFY
                   dragThresholdChanged)
    Q_PROPERTY(Qt::CursorShape cursorShape READ cursorShape WRITE setCursorShape RESET resetCursorShape NOTIFY
                   cursorShapeChanged)

public:
    enum GrabPermission {
        TakeOverForbidden = 0x0,
        CanTakeOverFromHandlersOfSameType = 0x01,
        CanTakeOverFromHandlersOfDifferentType = 0x02,
        CanTakeOverFromItems = 0x04,
        CanTakeOverFromAnything = 0x0F,
        ApprovesTakeOverByHandlersOfSameType = 0x10,
        ApprovesTakeOverByHandlersOfDifferentType = 0x20,
        ApprovesTakeOverByItems = 0x40,
        ApprovesCancellation = 0x80,
        ApprovesTakeOverByAnything = 0xF0
    };
    Q_DECLARE_FLAGS(GrabPermissions, GrabPermission)
    Q_FLAG(GrabPermissions)

    explicit QQuickPointerHandler(QQuickItem *parent = nullptr);
    ~QQuickPointerHandler() override;

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool active() const { return m_active; }
    QQuickItem *target() const;
    void setTarget(QQuickItem *target);
    QQuickItem *parentItem() const { return m_parentItem; }
    void setParentItem(QQuickItem *item);
    GrabPermissions grabPermissions() const { return m_grabPermissions; }
    void setGrabPermissions(GrabPermissions permissions);
    qreal margin() const { return m_margin; }
    void setMargin(qreal margin);
    int dragThreshold() const;
    void setDragThreshold(int threshold);
    void resetDragThreshold();
    Qt::CursorShape cursorShape() const { return m_cursorShape; }
    void setCursorShape(Qt::CursorShape shape);
    void resetCursorShape();
    bool isCursorShapeExplicitlySet() const { return m_cursorSet; }

    // What the window calls. handlePointerEvent() offers an event: the handler looks at it if it wants it.
    void handlePointerEvent(QtQuickPrivate::PointerEvent *event);
    // Tells the handler that it got or lost a grab of `point`.
    virtual void onGrabChanged(QQuickPointerDevice::GrabTransition transition, const QEventPoint &point);
    virtual bool isHoverHandler() const { return false; }
    virtual bool isWheelHandler() const { return false; }
    // True if `scenePos` is inside the parent item, widened by the margin.
    bool parentContains(const QPointF &scenePos) const;

signals:
    void enabledChanged() { emitSignal(&QQuickPointerHandler::enabledChanged); }
    void activeChanged() { emitSignal(&QQuickPointerHandler::activeChanged); }
    void targetChanged() { emitSignal(&QQuickPointerHandler::targetChanged); }
    void parentChanged() { emitSignal(&QQuickPointerHandler::parentChanged); }
    void grabPermissionChanged() { emitSignal(&QQuickPointerHandler::grabPermissionChanged); }
    void marginChanged() { emitSignal(&QQuickPointerHandler::marginChanged); }
    void dragThresholdChanged() { emitSignal(&QQuickPointerHandler::dragThresholdChanged); }
    void cursorShapeChanged() { emitSignal(&QQuickPointerHandler::cursorShapeChanged); }
    void grabChanged(QQuickPointerDevice::GrabTransition transition, QEventPoint point) {
        emitSignal(&QQuickPointerHandler::grabChanged, transition, point);
    }
    void canceled(QEventPoint point) { emitSignal(&QQuickPointerHandler::canceled, point); }

protected:
    // True if the handler wants the event; the base asks canHandle().
    virtual bool wantsPointerEvent(QtQuickPrivate::PointerEvent *event);
    // True if the handler is enabled and its parent, in the event's window, can take input.
    bool canHandle(const QtQuickPrivate::PointerEvent *event) const;
    virtual void handlePointerEventImpl(QtQuickPrivate::PointerEvent *event) = 0;
    void setActive(bool active);
    virtual void onActiveChanged() {}
    // Grabs: an exclusive grab may fail when the current grabber does not let it go.
    bool setExclusiveGrab(QtQuickPrivate::PointerEvent *event, const QEventPoint &point, bool grab = true);
    void setPassiveGrab(QtQuickPrivate::PointerEvent *event, const QEventPoint &point, bool grab = true);
    bool hasExclusiveGrab(const QtQuickPrivate::PointerEvent *event, const QEventPoint &point) const;
    bool hasGrab(const QtQuickPrivate::PointerEvent *event, const QEventPoint &point) const;
    bool dragOverThreshold(qreal delta) const { return std::abs(delta) > dragThreshold(); }
    QQuickWindow *window() const;
    // A point in the coordinates of the parent item: where it is, or where it went down.
    QEventPoint localPoint(const QEventPoint &point) const;

private:
    friend void QtQuickPrivate::attachPointerHandler(QQuickPointerHandler *, QQuickItem *);
    void attach(QQuickItem *item);

    QPointer<QQuickItem> m_parentItem;
    QPointer<QQuickItem> m_target;
    GrabPermissions m_grabPermissions =
        GrabPermissions(CanTakeOverFromItems) | CanTakeOverFromHandlersOfDifferentType | ApprovesTakeOverByAnything;
    qreal m_margin = 0;
    int m_dragThreshold = -1;
    Qt::CursorShape m_cursorShape = Qt::ArrowCursor;
    bool m_enabled = true;
    bool m_active = false;
    bool m_targetSet = false;
    bool m_cursorSet = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickPointerHandler::GrabPermissions)

// PointerDeviceHandler: a handler that reacts only to some devices, pointers, buttons and modifiers.
class QQuickPointerDeviceHandler : public QQuickPointerHandler {
    Q_OBJECT
    Q_PROPERTY(QQuickPointerDevice::DeviceTypes acceptedDevices READ acceptedDevices WRITE setAcceptedDevices NOTIFY
                   acceptedDevicesChanged)
    Q_PROPERTY(QQuickPointerDevice::PointerTypes acceptedPointerTypes READ acceptedPointerTypes WRITE
                   setAcceptedPointerTypes NOTIFY acceptedPointerTypesChanged)
    Q_PROPERTY(
        Qt::MouseButtons acceptedButtons READ acceptedButtons WRITE setAcceptedButtons NOTIFY acceptedButtonsChanged)
    Q_PROPERTY(Qt::KeyboardModifiers acceptedModifiers READ acceptedModifiers WRITE setAcceptedModifiers NOTIFY
                   acceptedModifiersChanged)

public:
    explicit QQuickPointerDeviceHandler(QQuickItem *parent = nullptr) : QQuickPointerHandler(parent) {}

    QQuickPointerDevice::DeviceTypes acceptedDevices() const { return m_devices; }
    void setAcceptedDevices(QQuickPointerDevice::DeviceTypes devices);
    QQuickPointerDevice::PointerTypes acceptedPointerTypes() const { return m_pointerTypes; }
    void setAcceptedPointerTypes(QQuickPointerDevice::PointerTypes types);
    Qt::MouseButtons acceptedButtons() const { return m_buttons; }
    void setAcceptedButtons(Qt::MouseButtons buttons);
    Qt::KeyboardModifiers acceptedModifiers() const { return m_modifiers; }
    void setAcceptedModifiers(Qt::KeyboardModifiers modifiers);

signals:
    void acceptedDevicesChanged() { emitSignal(&QQuickPointerDeviceHandler::acceptedDevicesChanged); }
    void acceptedPointerTypesChanged() { emitSignal(&QQuickPointerDeviceHandler::acceptedPointerTypesChanged); }
    void acceptedButtonsChanged() { emitSignal(&QQuickPointerDeviceHandler::acceptedButtonsChanged); }
    void acceptedModifiersChanged() { emitSignal(&QQuickPointerDeviceHandler::acceptedModifiersChanged); }

protected:
    bool wantsPointerEvent(QtQuickPrivate::PointerEvent *event) override;
    // The device, pointer type and modifiers alone, without the buttons.
    bool acceptsDevice(const QtQuickPrivate::PointerEvent *event) const;
    bool acceptsButtons(const QtQuickPrivate::PointerEvent *event) const;

private:
    QQuickPointerDevice::DeviceTypes m_devices = QQuickPointerDevice::AllDevices;
    QQuickPointerDevice::PointerTypes m_pointerTypes = QQuickPointerDevice::AllPointerTypes;
    Qt::MouseButtons m_buttons = Qt::LeftButton;
    Qt::KeyboardModifiers m_modifiers = QtQuickPrivate::anyModifier;
};

// SinglePointHandler: a handler that follows one point at a time.
class QQuickSinglePointHandler : public QQuickPointerDeviceHandler {
    Q_OBJECT
    Q_PROPERTY(QQuickHandlerPoint point READ point NOTIFY pointChanged)

public:
    explicit QQuickSinglePointHandler(QQuickItem *parent = nullptr) : QQuickPointerDeviceHandler(parent) {}

    QQuickHandlerPoint point() const { return m_point; }
    void onGrabChanged(QQuickPointerDevice::GrabTransition transition, const QEventPoint &point) override;

signals:
    void pointChanged() { emitSignal(&QQuickSinglePointHandler::pointChanged); }

protected:
    bool wantsPointerEvent(QtQuickPrivate::PointerEvent *event) override;
    void handlePointerEventImpl(QtQuickPrivate::PointerEvent *event) override;
    // Called with the point that the handler follows, in scene coordinates.
    virtual void handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) = 0;
    // The handler lost its point: a grab canceled, or a point it no longer follows.
    virtual void onPointCanceled(const QEventPoint &point);
    void updatePoint(const QtQuickPrivate::PointerEvent *event, const QEventPoint &point);
    void stopTracking() { m_tracking = false; }
    bool tracking() const { return m_tracking; }
    bool trackingTouch() const { return m_touch; }

    QQuickHandlerPoint m_point;

private:
    QElapsedTimer m_clock;
    qint64 m_lastTime = 0;
    int m_pointId = -1;
    bool m_tracking = false;
    bool m_touch = false;
};

// The xAxis and yAxis groups of DragHandler and PinchHandler, and the scale and rotation axes of PinchHandler.
class QQuickDragAxis : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal minimum READ minimum WRITE setMinimum NOTIFY minimumChanged)
    Q_PROPERTY(qreal maximum READ maximum WRITE setMaximum NOTIFY maximumChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(qreal activeValue READ activeValue NOTIFY activeValueChanged)

public:
    explicit QQuickDragAxis(QObject *parent = nullptr, qreal minimum = -std::numeric_limits<qreal>::max(),
                            qreal maximum = std::numeric_limits<qreal>::max())
        : QObject(parent), m_minimum(minimum), m_maximum(maximum) {}

    qreal minimum() const { return m_minimum; }
    void setMinimum(qreal minimum);
    qreal maximum() const { return m_maximum; }
    void setMaximum(qreal maximum);
    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    qreal activeValue() const { return m_activeValue; }
    void updateActiveValue(qreal value);
    qreal bound(qreal value) const { return std::clamp(value, m_minimum, std::max(m_minimum, m_maximum)); }

signals:
    void minimumChanged() { emitSignal(&QQuickDragAxis::minimumChanged); }
    void maximumChanged() { emitSignal(&QQuickDragAxis::maximumChanged); }
    void enabledChanged() { emitSignal(&QQuickDragAxis::enabledChanged); }
    void activeValueChanged(qreal delta) { emitSignal(&QQuickDragAxis::activeValueChanged, delta); }

private:
    qreal m_minimum;
    qreal m_maximum;
    qreal m_activeValue = 0;
    bool m_enabled = true;
};

// MultiPointHandler: a handler that needs a number of points at once.
class QQuickMultiPointHandler : public QQuickPointerDeviceHandler {
    Q_OBJECT
    Q_PROPERTY(int minimumPointCount READ minimumPointCount WRITE setMinimumPointCount NOTIFY minimumPointCountChanged)
    Q_PROPERTY(int maximumPointCount READ maximumPointCount WRITE setMaximumPointCount RESET resetMaximumPointCount
                   NOTIFY maximumPointCountChanged)
    Q_PROPERTY(QQuickHandlerPoint centroid READ centroid NOTIFY centroidChanged)

public:
    explicit QQuickMultiPointHandler(QQuickItem *parent = nullptr, int minimumPoints = 1);

    int minimumPointCount() const { return m_minimum; }
    void setMinimumPointCount(int count);
    int maximumPointCount() const { return m_maximum >= 0 ? m_maximum : m_minimum; }
    void setMaximumPointCount(int count);
    void resetMaximumPointCount();
    QQuickHandlerPoint centroid() const { return m_centroid; }
    void onGrabChanged(QQuickPointerDevice::GrabTransition transition, const QEventPoint &point) override;

signals:
    void minimumPointCountChanged() { emitSignal(&QQuickMultiPointHandler::minimumPointCountChanged); }
    void maximumPointCountChanged() { emitSignal(&QQuickMultiPointHandler::maximumPointCountChanged); }
    void centroidChanged() { emitSignal(&QQuickMultiPointHandler::centroidChanged); }

protected:
    bool wantsPointerEvent(QtQuickPrivate::PointerEvent *event) override;
    void handlePointerEventImpl(QtQuickPrivate::PointerEvent *event) override;
    // Called with the points the handler follows, in scene coordinates, while there are enough of them.
    virtual void handlePoints(QtQuickPrivate::PointerEvent *event, const QList<QEventPoint> &points) = 0;
    // The gesture ends: too few points, a release or a cancel.
    virtual void endGesture() { setActive(false); }
    // Takes the exclusive grab of all `points`; false if any is refused.
    bool grabPoints(QtQuickPrivate::PointerEvent *event, const QList<QEventPoint> &points);
    bool anyPointOverThreshold(const QList<QEventPoint> &points, bool x = true, bool y = true) const;
    static QPointF sceneCentroid(const QList<QEventPoint> &points);
    static QPointF scenePressCentroid(const QList<QEventPoint> &points);

private:
    void reset();

    QList<int> m_ids;
    QQuickHandlerPoint m_centroid;
    int m_minimum;
    int m_maximum = -1;
    bool m_touch = false;
};

// TapHandler: taps, double taps and long presses.
class QQuickTapHandler : public QQuickSinglePointHandler {
    Q_OBJECT
    Q_PROPERTY(bool pressed READ isPressed NOTIFY pressedChanged)
    Q_PROPERTY(int tapCount READ tapCount NOTIFY tapCountChanged)
    Q_PROPERTY(qreal timeHeld READ timeHeld NOTIFY timeHeldChanged)
    Q_PROPERTY(qreal longPressThreshold READ longPressThreshold WRITE setLongPressThreshold RESET
                   resetLongPressThreshold NOTIFY longPressThresholdChanged)
    Q_PROPERTY(GesturePolicy gesturePolicy READ gesturePolicy WRITE setGesturePolicy NOTIFY gesturePolicyChanged)
    Q_PROPERTY(ExclusiveSignals exclusiveSignals READ exclusiveSignals WRITE setExclusiveSignals NOTIFY
                   exclusiveSignalsChanged)

public:
    enum GesturePolicy { DragThreshold, WithinBounds, ReleaseWithinBounds, DragWithinBounds };
    Q_ENUM(GesturePolicy)
    enum ExclusiveSignal { NotExclusive = 0, SingleTap = 1, DoubleTap = 2 };
    Q_DECLARE_FLAGS(ExclusiveSignals, ExclusiveSignal)
    Q_FLAG(ExclusiveSignals)

    explicit QQuickTapHandler(QQuickItem *parent = nullptr);

    bool isPressed() const { return m_pressed; }
    int tapCount() const { return m_tapCount; }
    qreal timeHeld() const { return m_timeHeld; }
    qreal longPressThreshold() const;
    void setLongPressThreshold(qreal seconds);
    void resetLongPressThreshold();
    GesturePolicy gesturePolicy() const { return m_policy; }
    void setGesturePolicy(GesturePolicy policy);
    ExclusiveSignals exclusiveSignals() const { return m_exclusive; }
    void setExclusiveSignals(ExclusiveSignals signalSet);

signals:
    void pressedChanged() { emitSignal(&QQuickTapHandler::pressedChanged); }
    void tapCountChanged() { emitSignal(&QQuickTapHandler::tapCountChanged); }
    void timeHeldChanged() { emitSignal(&QQuickTapHandler::timeHeldChanged); }
    void longPressThresholdChanged() { emitSignal(&QQuickTapHandler::longPressThresholdChanged); }
    void gesturePolicyChanged() { emitSignal(&QQuickTapHandler::gesturePolicyChanged); }
    void exclusiveSignalsChanged() { emitSignal(&QQuickTapHandler::exclusiveSignalsChanged); }
    void tapped(QEventPoint eventPoint, Qt::MouseButton button) {
        emitSignal(&QQuickTapHandler::tapped, eventPoint, button);
    }
    void singleTapped(QEventPoint eventPoint, Qt::MouseButton button) {
        emitSignal(&QQuickTapHandler::singleTapped, eventPoint, button);
    }
    void doubleTapped(QEventPoint eventPoint, Qt::MouseButton button) {
        emitSignal(&QQuickTapHandler::doubleTapped, eventPoint, button);
    }
    void longPressed() { emitSignal(&QQuickTapHandler::longPressed); }

protected:
    void handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) override;
    void onPointCanceled(const QEventPoint &point) override;

private:
    void setPressed(bool pressed, bool cancel, const QEventPoint &point);
    void setTimeHeld(qreal seconds);
    void tap(const QEventPoint &point, Qt::MouseButton button);
    void emitExclusive();

    QTimer m_longPressTimer;
    QTimer m_heldTimer;
    QTimer m_exclusiveTimer;
    QElapsedTimer m_held;
    QElapsedTimer m_lastTap;
    QPointF m_lastTapPos;
    QEventPoint m_pendingPoint;
    Qt::MouseButton m_pendingButton = Qt::NoButton;
    Qt::MouseButton m_pressButton = Qt::NoButton;
    qreal m_longPressThreshold = -1;
    qreal m_timeHeld = -1;
    GesturePolicy m_policy = DragThreshold;
    ExclusiveSignals m_exclusive = NotExclusive;
    int m_tapCount = 0;
    bool m_pressed = false;
    bool m_longPressed = false;
    bool m_movedPastThreshold = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickTapHandler::ExclusiveSignals)

// DragHandler: moves its target as one or more points are dragged.
class QQuickDragHandler : public QQuickMultiPointHandler {
    Q_OBJECT
    Q_PROPERTY(QQuickDragAxis *xAxis READ xAxis CONSTANT)
    Q_PROPERTY(QQuickDragAxis *yAxis READ yAxis CONSTANT)
    Q_PROPERTY(QVector2D translation READ activeTranslation NOTIFY translationChanged)
    Q_PROPERTY(QVector2D activeTranslation READ activeTranslation NOTIFY translationChanged)
    Q_PROPERTY(QVector2D persistentTranslation READ persistentTranslation WRITE setPersistentTranslation NOTIFY
                   translationChanged)
    Q_PROPERTY(SnapMode snapMode READ snapMode WRITE setSnapMode NOTIFY snapModeChanged)

public:
    enum SnapMode { NoSnap = 0, SnapAuto, SnapIfPressedOutsideTarget, SnapAlways };
    Q_ENUM(SnapMode)

    explicit QQuickDragHandler(QQuickItem *parent = nullptr);

    QQuickDragAxis *xAxis() const { return m_xAxis; }
    QQuickDragAxis *yAxis() const { return m_yAxis; }
    QVector2D activeTranslation() const { return m_activeTranslation; }
    QVector2D persistentTranslation() const { return m_persistentTranslation; }
    void setPersistentTranslation(const QVector2D &translation);
    SnapMode snapMode() const { return m_snapMode; }
    void setSnapMode(SnapMode mode);

signals:
    void translationChanged(QVector2D delta) { emitSignal(&QQuickDragHandler::translationChanged, delta); }
    void snapModeChanged() { emitSignal(&QQuickDragHandler::snapModeChanged); }

protected:
    void handlePoints(QtQuickPrivate::PointerEvent *event, const QList<QEventPoint> &points) override;
    void onActiveChanged() override;

private:
    QQuickDragAxis *m_xAxis;
    QQuickDragAxis *m_yAxis;
    QVector2D m_activeTranslation;
    QVector2D m_persistentTranslation;
    QVector2D m_startPersistent;
    QPointF m_pressTargetPos;
    QPointF m_snapOffset;
    QPointF m_pressCentroid;
    SnapMode m_snapMode = SnapAuto;
};

// HoverHandler: tells whether a mouse is over its parent item, and sets the cursor while it is.
class QQuickHoverHandler : public QQuickSinglePointHandler {
    Q_OBJECT
    Q_PROPERTY(bool hovered READ isHovered NOTIFY hoveredChanged)
    Q_PROPERTY(bool blocking READ isBlocking WRITE setBlocking NOTIFY blockingChanged)

public:
    explicit QQuickHoverHandler(QQuickItem *parent = nullptr);
    ~QQuickHoverHandler() override;

    bool isHovered() const { return m_hovered; }
    bool isBlocking() const { return m_blocking; }
    void setBlocking(bool blocking);
    bool isHoverHandler() const override { return true; }
    // What the window calls as the mouse moves: whether the handler accepts a hover with these modifiers, and
    // the new state.
    bool acceptsHover(Qt::KeyboardModifiers modifiers) const;
    void setHovered(bool hovered, const QPointF &scenePos, Qt::KeyboardModifiers modifiers);

signals:
    void hoveredChanged() { emitSignal(&QQuickHoverHandler::hoveredChanged); }
    void blockingChanged() { emitSignal(&QQuickHoverHandler::blockingChanged); }

protected:
    bool wantsPointerEvent(QtQuickPrivate::PointerEvent *event) override;
    void handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) override;

private:
    bool m_hovered = false;
    bool m_blocking = false;
};

// PointHandler: follows a point while it is pressed inside its parent.
class QQuickPointHandler : public QQuickSinglePointHandler {
    Q_OBJECT
    Q_PROPERTY(QVector2D translation READ translation NOTIFY translationChanged)

public:
    explicit QQuickPointHandler(QQuickItem *parent = nullptr) : QQuickSinglePointHandler(parent) {}

    QVector2D translation() const { return m_translation; }

signals:
    void translationChanged() { emitSignal(&QQuickPointHandler::translationChanged); }

protected:
    void handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) override;
    void onPointCanceled(const QEventPoint &point) override;

private:
    QVector2D m_translation;
};

// WheelHandler: turns the mouse wheel into a rotation, and into changes of a property of its target.
class QQuickWheelHandler : public QQuickSinglePointHandler {
    Q_OBJECT
    Q_PROPERTY(Qt::Orientation orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool invertible READ isInvertible WRITE setInvertible NOTIFY invertibleChanged)
    Q_PROPERTY(qreal activeTimeout READ activeTimeout WRITE setActiveTimeout NOTIFY activeTimeoutChanged)
    Q_PROPERTY(qreal rotation READ rotation WRITE setRotation NOTIFY rotationChanged)
    Q_PROPERTY(qreal rotationScale READ rotationScale WRITE setRotationScale NOTIFY rotationScaleChanged)
    Q_PROPERTY(QString property READ targetProperty WRITE setTargetProperty NOTIFY propertyChanged)
    Q_PROPERTY(qreal targetScaleMultiplier READ targetScaleMultiplier WRITE setTargetScaleMultiplier NOTIFY
                   targetScaleMultiplierChanged)
    Q_PROPERTY(bool targetTransformAroundCursor READ isTargetTransformAroundCursor WRITE setTargetTransformAroundCursor
                   NOTIFY targetTransformAroundCursorChanged)
    Q_PROPERTY(bool blocking READ isBlocking WRITE setBlocking NOTIFY blockingChanged)

public:
    explicit QQuickWheelHandler(QQuickItem *parent = nullptr);

    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);
    bool isInvertible() const { return m_invertible; }
    void setInvertible(bool invertible);
    qreal activeTimeout() const { return m_activeTimeout; }
    void setActiveTimeout(qreal seconds);
    qreal rotation() const { return m_rotation; }
    void setRotation(qreal rotation);
    qreal rotationScale() const { return m_rotationScale; }
    void setRotationScale(qreal scale);
    QString targetProperty() const { return m_property; }
    void setTargetProperty(const QString &name);
    qreal targetScaleMultiplier() const { return m_scaleMultiplier; }
    void setTargetScaleMultiplier(qreal multiplier);
    bool isTargetTransformAroundCursor() const { return m_aroundCursor; }
    void setTargetTransformAroundCursor(bool around);
    bool isBlocking() const { return m_blocking; }
    void setBlocking(bool blocking);
    bool isWheelHandler() const override { return true; }

signals:
    void orientationChanged() { emitSignal(&QQuickWheelHandler::orientationChanged); }
    void invertibleChanged() { emitSignal(&QQuickWheelHandler::invertibleChanged); }
    void activeTimeoutChanged() { emitSignal(&QQuickWheelHandler::activeTimeoutChanged); }
    void rotationChanged() { emitSignal(&QQuickWheelHandler::rotationChanged); }
    void rotationScaleChanged() { emitSignal(&QQuickWheelHandler::rotationScaleChanged); }
    void propertyChanged() { emitSignal(&QQuickWheelHandler::propertyChanged); }
    void targetScaleMultiplierChanged() { emitSignal(&QQuickWheelHandler::targetScaleMultiplierChanged); }
    void targetTransformAroundCursorChanged() { emitSignal(&QQuickWheelHandler::targetTransformAroundCursorChanged); }
    void blockingChanged() { emitSignal(&QQuickWheelHandler::blockingChanged); }
    void wheel(QQuickWheelEvent *event) { emitSignal(&QQuickWheelHandler::wheel, event); }

protected:
    bool wantsPointerEvent(QtQuickPrivate::PointerEvent *event) override;
    void handlePointerEventImpl(QtQuickPrivate::PointerEvent *event) override;
    void handleEventPoint(QtQuickPrivate::PointerEvent *event, const QEventPoint &point) override;

private:
    void applyToTarget(const QPointF &scenePos, qreal degrees);

    QQuickWheelEvent m_event;
    QTimer m_activeTimer;
    QString m_property;
    qreal m_activeTimeout = 0.1;
    qreal m_rotation = 0;
    qreal m_rotationScale = 1;
    qreal m_scaleMultiplier = 1.25992104989487316476; // the cube root of 2: three steps double the scale
    Qt::Orientation m_orientation = Qt::Vertical;
    bool m_invertible = true;
    bool m_aroundCursor = true;
    bool m_blocking = true;
};

// PinchHandler: scales, rotates and moves its target as two (or more) touch points move.
class QQuickPinchHandler : public QQuickMultiPointHandler {
    Q_OBJECT
    Q_PROPERTY(QQuickDragAxis *xAxis READ xAxis CONSTANT)
    Q_PROPERTY(QQuickDragAxis *yAxis READ yAxis CONSTANT)
    Q_PROPERTY(QQuickDragAxis *scaleAxis READ scaleAxis CONSTANT)
    Q_PROPERTY(QQuickDragAxis *rotationAxis READ rotationAxis CONSTANT)
    Q_PROPERTY(qreal minimumScale READ minimumScale WRITE setMinimumScale NOTIFY minimumScaleChanged)
    Q_PROPERTY(qreal maximumScale READ maximumScale WRITE setMaximumScale NOTIFY maximumScaleChanged)
    Q_PROPERTY(qreal minimumRotation READ minimumRotation WRITE setMinimumRotation NOTIFY minimumRotationChanged)
    Q_PROPERTY(qreal maximumRotation READ maximumRotation WRITE setMaximumRotation NOTIFY maximumRotationChanged)
    Q_PROPERTY(qreal scale READ persistentScale NOTIFY updated)
    Q_PROPERTY(qreal activeScale READ activeScale NOTIFY updated)
    Q_PROPERTY(qreal persistentScale READ persistentScale WRITE setPersistentScale NOTIFY updated)
    Q_PROPERTY(qreal rotation READ persistentRotation NOTIFY updated)
    Q_PROPERTY(qreal activeRotation READ activeRotation NOTIFY updated)
    Q_PROPERTY(qreal persistentRotation READ persistentRotation WRITE setPersistentRotation NOTIFY updated)
    Q_PROPERTY(QVector2D translation READ translation NOTIFY updated)
    Q_PROPERTY(QPointF activeTranslation READ activeTranslation NOTIFY updated)
    Q_PROPERTY(QPointF persistentTranslation READ persistentTranslation WRITE setPersistentTranslation NOTIFY updated)

public:
    explicit QQuickPinchHandler(QQuickItem *parent = nullptr);

    QQuickDragAxis *xAxis() const { return m_xAxis; }
    QQuickDragAxis *yAxis() const { return m_yAxis; }
    QQuickDragAxis *scaleAxis() const { return m_scaleAxis; }
    QQuickDragAxis *rotationAxis() const { return m_rotationAxis; }
    qreal minimumScale() const { return m_scaleAxis->minimum(); }
    void setMinimumScale(qreal scale);
    qreal maximumScale() const { return m_scaleAxis->maximum(); }
    void setMaximumScale(qreal scale);
    qreal minimumRotation() const { return m_rotationAxis->minimum(); }
    void setMinimumRotation(qreal rotation);
    qreal maximumRotation() const { return m_rotationAxis->maximum(); }
    void setMaximumRotation(qreal rotation);
    qreal activeScale() const { return m_activeScale; }
    qreal persistentScale() const { return m_persistentScale; }
    void setPersistentScale(qreal scale);
    qreal activeRotation() const { return m_activeRotation; }
    qreal persistentRotation() const { return m_persistentRotation; }
    void setPersistentRotation(qreal rotation);
    QPointF activeTranslation() const { return m_activeTranslation; }
    QVector2D translation() const { return QVector2D(m_activeTranslation); }
    QPointF persistentTranslation() const { return m_persistentTranslation; }
    void setPersistentTranslation(const QPointF &translation);

signals:
    void minimumScaleChanged() { emitSignal(&QQuickPinchHandler::minimumScaleChanged); }
    void maximumScaleChanged() { emitSignal(&QQuickPinchHandler::maximumScaleChanged); }
    void minimumRotationChanged() { emitSignal(&QQuickPinchHandler::minimumRotationChanged); }
    void maximumRotationChanged() { emitSignal(&QQuickPinchHandler::maximumRotationChanged); }
    void updated() { emitSignal(&QQuickPinchHandler::updated); }
    void scaleChanged(qreal delta) { emitSignal(&QQuickPinchHandler::scaleChanged, delta); }
    void rotationChanged(qreal delta) { emitSignal(&QQuickPinchHandler::rotationChanged, delta); }
    void translationChanged(QVector2D delta) { emitSignal(&QQuickPinchHandler::translationChanged, delta); }

protected:
    void handlePoints(QtQuickPrivate::PointerEvent *event, const QList<QEventPoint> &points) override;
    void onActiveChanged() override;

private:
    QQuickDragAxis *m_xAxis;
    QQuickDragAxis *m_yAxis;
    QQuickDragAxis *m_scaleAxis;
    QQuickDragAxis *m_rotationAxis;
    QPointF m_startCentroid;
    QPointF m_startTargetPos;
    QPointF m_startItemPoint;
    QPointF m_startPersistentTranslation;
    qreal m_startDistance = 0;
    qreal m_startAngle = 0;
    qreal m_lastAngle = 0;
    qreal m_accumulatedAngle = 0;
    qreal m_startTargetScale = 1;
    qreal m_startTargetRotation = 0;
    qreal m_startPersistentScale = 1;
    qreal m_startPersistentRotation = 0;
    qreal m_activeScale = 1;
    qreal m_persistentScale = 1;
    qreal m_activeRotation = 0;
    qreal m_persistentRotation = 0;
    QPointF m_activeTranslation;
    QPointF m_persistentTranslation;
};
