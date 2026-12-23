// MIT License - see LICENSE
#pragma once

#include <QtCore/qvariant.h>

#include <QtCore/qcoreevent.h>
#include <QtCore/qiodevice.h>
#include <QtCore/qlist.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qpoint.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>
#include <QtGui/qinputdevice.h>
#include <QtGui/qkeysequence.h>
#include <QtGui/qpointingdevice.h>
#include <QtGui/qregion.h>
#include <QtGui/qvectornd.h>

#include <limits>

class QAction;
class QFile;
class QWindow;

class QInputEvent : public QEvent {
public:
    QInputEvent(Type type, Qt::KeyboardModifiers modifiers = Qt::NoModifier) : QEvent(type), m_modifiers(modifiers) {}
    QInputEvent(Type type, const QInputDevice *device, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
        : QEvent(type), m_device(device), m_modifiers(modifiers) {}
    ~QInputEvent() override;
    /*!
        \reimp
    */
    QInputEvent *clone() const override { return new QInputEvent(*this); }

    const QInputDevice *device() const;
    /*! Returns the kind of the device() that produced the event. */
    QInputDevice::DeviceType deviceType() const { return device()->type(); }
    Qt::KeyboardModifiers modifiers() const { return m_modifiers; }
    void setModifiers(Qt::KeyboardModifiers modifiers) { m_modifiers = modifiers; }
    quint64 timestamp() const { return m_timestamp; }
    virtual void setTimestamp(quint64 timestamp) { m_timestamp = timestamp; }

private:
    const QInputDevice *m_device = nullptr;
    Qt::KeyboardModifiers m_modifiers;
    quint64 m_timestamp = 0;
};

class QContextMenuEvent : public QInputEvent {
public:
    /*!
        \enum QContextMenuEvent::Reason

        This enum tells how the user asked for the menu.

        \value Mouse With the right mouse button.
        \value Keyboard With the Menu key, or Shift+F10.
        \value Other Some other way.
    */
    enum Reason { Mouse, Keyboard, Other };

    QContextMenuEvent(Reason reason, const QPoint &pos, const QPoint &globalPos,
                      Qt::KeyboardModifiers modifiers = Qt::NoModifier);
    QContextMenuEvent(Reason reason, const QPoint &pos);
    ~QContextMenuEvent() override;
    /*!
        \reimp
    */
    QContextMenuEvent *clone() const override { return new QContextMenuEvent(*this); }

    /*! Returns where the menu was asked for, in the widget. */
    const QPoint &pos() const { return m_pos; }
    /*! Returns where the menu was asked for, on the screen. */
    const QPoint &globalPos() const { return m_globalPos; }
    /*! Returns the x coordinate of pos(). */
    int x() const { return m_pos.x(); }
    /*! Returns the y coordinate of pos(). */
    int y() const { return m_pos.y(); }
    /*! Returns the x coordinate of globalPos(). */
    int globalX() const { return m_globalPos.x(); }
    /*! Returns the y coordinate of globalPos(). */
    int globalY() const { return m_globalPos.y(); }
    /*! Returns how the user asked for the menu. */
    Reason reason() const { return m_reason; }

private:
    QPoint m_pos;
    QPoint m_globalPos;
    Reason m_reason;
};

class QMimeData;

class QDropEvent : public QEvent {
public:
    QDropEvent(const QPointF &pos, Qt::DropActions actions, const QMimeData *data, Qt::MouseButtons buttons,
               Qt::KeyboardModifiers modifiers, Type type = Drop);
    ~QDropEvent() override;
    /*!
        \reimp
    */
    QDropEvent *clone() const override { return new QDropEvent(*this); }

    /*! Returns where the drag is, in the receiving widget. */
    QPointF position() const { return m_pos; }
    /*! Returns where the drag is, in whole pixels of the receiving widget. */
    QPoint pos() const { return m_pos.toPoint(); }
    /*! Returns the mouse buttons held during the drag. */
    Qt::MouseButtons buttons() const { return m_buttons; }
    /*! Returns the keyboard modifiers held during the drag. */
    Qt::KeyboardModifiers modifiers() const { return m_modifiers; }
    /*! Returns the actions that the source of the drag allows. */
    Qt::DropActions possibleActions() const { return m_actions; }
    /*! Returns the action that the source proposes. */
    Qt::DropAction proposedAction() const { return m_proposed; }
    /*! Sets the proposed action to \a action. */
    void setProposedAction(Qt::DropAction action) { m_proposed = action; }
    /*! Accepts the event with the proposed action. */
    void acceptProposedAction() {
        m_action = m_proposed;
        accept();
    }
    /*! Returns the action the receiver takes; the proposed one until setDropAction() changes it. */
    Qt::DropAction dropAction() const { return m_action; }
    /*! Sets the action the receiver takes to \a action, one of possibleActions(). */
    void setDropAction(Qt::DropAction action) { m_action = action; }
    /*! Returns the object that started the drag, if it is in this program. */
    QObject *source() const { return m_source; }
    /*! Returns the data of the drag. */
    const QMimeData *mimeData() const { return m_data; }

    /*!
        \internal
        Sets the source of the drag to \a source.
    */
    void setSource(QObject *source) { m_source = source; }

private:
    QPointF m_pos;
    Qt::DropActions m_actions;
    Qt::DropAction m_proposed = Qt::IgnoreAction;
    Qt::DropAction m_action = Qt::IgnoreAction;
    const QMimeData *m_data;
    Qt::MouseButtons m_buttons;
    Qt::KeyboardModifiers m_modifiers;
    QObject *m_source = nullptr;
};

class QDragMoveEvent : public QDropEvent {
public:
    QDragMoveEvent(const QPoint &pos, Qt::DropActions actions, const QMimeData *data, Qt::MouseButtons buttons,
                   Qt::KeyboardModifiers modifiers, Type type = DragMove);
    ~QDragMoveEvent() override;
    /*!
        \reimp
    */
    QDragMoveEvent *clone() const override { return new QDragMoveEvent(*this); }

    /*! Returns the rectangle in which moving the drag gives the same answer; the point of the drag in Nt. */
    QRect answerRect() const { return m_rect; }
    using QDropEvent::accept;
    using QDropEvent::ignore;
    /*! Accepts the drag while it is in \a rectangle. */
    void accept(const QRect &rectangle) {
        m_rect = rectangle;
        accept();
    }
    /*! Refuses the drag while it is in \a rectangle. */
    void ignore(const QRect &rectangle) {
        m_rect = rectangle;
        ignore();
    }

private:
    QRect m_rect;
};

class QDragEnterEvent : public QDragMoveEvent {
public:
    QDragEnterEvent(const QPoint &pos, Qt::DropActions actions, const QMimeData *data, Qt::MouseButtons buttons,
                    Qt::KeyboardModifiers modifiers);
    ~QDragEnterEvent() override;
    /*!
        \reimp
    */
    QDragEnterEvent *clone() const override { return new QDragEnterEvent(*this); }
};

class QDragLeaveEvent : public QEvent {
public:
    QDragLeaveEvent();
    ~QDragLeaveEvent() override;
    /*!
        \reimp
    */
    QDragLeaveEvent *clone() const override { return new QDragLeaveEvent(*this); }
};

class QEventPoint {
public:
    enum State : quint8 {
        Unknown = Qt::TouchPointUnknownState,
        Stationary = Qt::TouchPointStationary,
        Pressed = Qt::TouchPointPressed,
        Updated = Qt::TouchPointMoved,
        Released = Qt::TouchPointReleased
    };
    Q_DECLARE_FLAGS(States, State)

    explicit QEventPoint(int pointId = -1, const QPointingDevice *device = nullptr);
    QEventPoint(int pointId, State state, const QPointF &scenePosition, const QPointF &globalPosition);

    /*! Returns the identifier of the point, the same for the whole sequence of a touch. */
    int id() const { return m_id; }
    /*! Returns the identifier of the token or pen of the point; invalid if the device has none. */
    QPointingDeviceUniqueId uniqueId() const { return m_uniqueId; }
    /*! Returns the device that reported the point, or \c nullptr. */
    const QPointingDevice *device() const { return m_device; }
    /*! Returns what the point did. */
    State state() const { return m_state; }
    /*! Returns the position in the coordinates of the receiver. */
    QPointF position() const { return m_position; }
    /*! Returns where the point went down, in the coordinates of the receiver. */
    QPointF pressPosition() const { return m_pressPosition; }
    /*! Returns where the point was when it was grabbed, in the coordinates of the receiver; where it went down in Nt. */
    QPointF grabPosition() const { return m_pressPosition; }
    /*! Returns the position of the point in the previous event, in the coordinates of the receiver. */
    QPointF lastPosition() const { return m_lastPosition; }
    /*! Returns the position in scene or window coordinates. */
    QPointF scenePosition() const { return m_scenePosition; }
    /*! Returns where the point went down, in scene coordinates. */
    QPointF scenePressPosition() const { return m_scenePressPosition; }
    /*! Returns where the point was when it was grabbed, in scene coordinates; where it went down in Nt. */
    QPointF sceneGrabPosition() const { return m_scenePressPosition; }
    /*! Returns the position of the point in the previous event, in scene coordinates. */
    QPointF sceneLastPosition() const { return m_sceneLastPosition; }
    /*! Returns the position on the screen. */
    QPointF globalPosition() const { return m_globalPosition; }
    /*! Returns where the point went down, on the screen. */
    QPointF globalPressPosition() const { return m_globalPressPosition; }
    /*! Returns where the point was when it was grabbed, on the screen; where it went down in Nt. */
    QPointF globalGrabPosition() const { return m_globalPressPosition; }
    /*! Returns the position of the point in the previous event, on the screen. */
    QPointF globalLastPosition() const { return m_globalLastPosition; }
    /*! Returns the position on the surface of the device, from (0, 0) to (1, 1); (0, 0) if the device does not tell. */
    QPointF normalizedPosition() const { return m_normalizedPosition; }
    /*! Returns the velocity of the point in pixels per second, or a null vector if the device does not tell. */
    QVector2D velocity() const { return m_velocity; }
    /*! Returns the time of the event in which the point was, in milliseconds. */
    ulong timestamp() const { return m_timestamp; }
    /*! Returns the time of the previous event of the point, in milliseconds. */
    ulong lastTimestamp() const { return m_lastTimestamp; }
    /*! Returns the time at which the point went down, in milliseconds. */
    ulong pressTimestamp() const { return m_pressTimestamp; }
    /*! Returns how long the point has been down, in seconds. */
    qreal timeHeld() const { return static_cast<qreal>(m_timestamp - m_pressTimestamp) / 1000.0; }
    /*! Returns the pressure from 0.0 to 1.0; 1.0 if the device does not tell. */
    qreal pressure() const { return m_pressure; }
    /*! Returns the rotation of the point or the pen in degrees clockwise; 0 if the device does not tell. */
    qreal rotation() const { return m_rotation; }
    /*! Returns the width and height of the ellipse that the point covers, in pixels; empty if the device does not tell. */
    QSizeF ellipseDiameters() const { return m_ellipseDiameters; }
    /*! Returns \c true if the receiver took the point. */
    bool isAccepted() const { return m_accepted; }
    /*! Sets whether the receiver took the point to \a accepted. */
    void setAccepted(bool accepted = true) { m_accepted = accepted; }

    /*!
        \internal
        Sets the position in the coordinates of the receiver to \a position.
    */
    void setPosition(const QPointF &position) { m_position = position; }
    /*!
        \internal
        Sets where the point went down to \a position.
    */
    void setPressPosition(const QPointF &position) { m_pressPosition = position; }
    /*!
        \internal
        Sets the pressure to \a pressure.
    */
    void setPressure(qreal pressure) { m_pressure = pressure; }
    /*!
        \internal
        Sets what the point did to \a state.
    */
    void setState(State state) { m_state = state; }
    /*!
        \internal
        Sets the position in scene coordinates to \a position.
    */
    void setScenePosition(const QPointF &position) { m_scenePosition = position; }
    /*!
        \internal
        Sets the position on the screen to \a position.
    */
    void setGlobalPosition(const QPointF &position) { m_globalPosition = position; }
    /*!
        \internal
        Sets the device of the point to \a device.
    */
    void setDevice(const QPointingDevice *device) { m_device = device; }
    /*!
        \internal
        Sets the time of the event to \a timestamp, which also becomes the press time of a point that went down.
    */
    void setTimestamp(ulong timestamp);
    /*!
        \internal
        Sets the rotation to \a rotation degrees.
    */
    void setRotation(qreal rotation) { m_rotation = rotation; }
    /*!
        \internal
        Sets the velocity to \a velocity.
    */
    void setVelocity(const QVector2D &velocity) { m_velocity = velocity; }
    /*!
        \internal
        Sets the diameters of the ellipse that the point covers to \a diameters.
    */
    void setEllipseDiameters(const QSizeF &diameters) { m_ellipseDiameters = diameters; }
    /*!
        \internal
        Sets the identifier of the token or pen to \a uniqueId.
    */
    void setUniqueId(QPointingDeviceUniqueId uniqueId) { m_uniqueId = uniqueId; }

    /*! Swaps this point with \a other. */
    void swap(QEventPoint &other) noexcept { std::swap(*this, other); }
    bool operator==(const QEventPoint &other) const noexcept;
    /*! Returns \c true if this point differs from \a other. */
    bool operator!=(const QEventPoint &other) const noexcept { return !(*this == other); }

private:
    int m_id = -1;
    State m_state = Unknown;
    bool m_accepted = false;
    const QPointingDevice *m_device = nullptr;
    QPointingDeviceUniqueId m_uniqueId;
    QPointF m_position;
    QPointF m_pressPosition;
    QPointF m_lastPosition;
    QPointF m_scenePosition;
    QPointF m_scenePressPosition;
    QPointF m_sceneLastPosition;
    QPointF m_globalPosition;
    QPointF m_globalPressPosition;
    QPointF m_globalLastPosition;
    QPointF m_normalizedPosition;
    QVector2D m_velocity;
    QSizeF m_ellipseDiameters;
    ulong m_timestamp = 0;
    ulong m_lastTimestamp = 0;
    ulong m_pressTimestamp = 0;
    qreal m_pressure = 1.0;
    qreal m_rotation = 0;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QEventPoint::States)

class QPointerEvent : public QInputEvent {
public:
    explicit QPointerEvent(Type type, const QPointingDevice *device, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                           const QList<QEventPoint> &points = {});
    ~QPointerEvent() override;
    /*!
        \reimp
    */
    QPointerEvent *clone() const override { return new QPointerEvent(*this); }

    const QPointingDevice *pointingDevice() const;
    /*! Returns the kind of pointer of pointingDevice(). */
    QPointingDevice::PointerType pointerType() const { return pointingDevice()->pointerType(); }
    void setTimestamp(quint64 timestamp) override;
    /*! Returns the number of points of the event. */
    qsizetype pointCount() const { return m_points.size(); }
    /*! Returns the point at \a i, which must be less than pointCount(). */
    QEventPoint &point(qsizetype i) { return m_points[i]; }
    /*! Returns the points of the event. */
    const QList<QEventPoint> &points() const { return m_points; }
    QEventPoint *pointById(int id);
    bool allPointsGrabbed() const;
    /*! Returns \c true if the event begins a sequence, such as a press; \c false for a plain pointer event. */
    virtual bool isBeginEvent() const { return false; }
    /*! Returns \c true if the event continues a sequence, such as a move; \c false for a plain pointer event. */
    virtual bool isUpdateEvent() const { return false; }
    /*! Returns \c true if the event ends a sequence, such as a release; \c false for a plain pointer event. */
    virtual bool isEndEvent() const { return false; }
    bool allPointsAccepted() const;
    void setAccepted(bool accept);
    QObject *exclusiveGrabber(const QEventPoint &point) const;
    void setExclusiveGrabber(const QEventPoint &point, QObject *exclusiveGrabber);
    QList<QPointer<QObject>> passiveGrabbers(const QEventPoint &point) const;
    void clearPassiveGrabbers(const QEventPoint &point);
    bool addPassiveGrabber(const QEventPoint &point, QObject *grabber);
    bool removePassiveGrabber(const QEventPoint &point, QObject *grabber);

protected:
    /*!
        \internal
        Returns the points of the event for subclasses to change.
    */
    QList<QEventPoint> &mutablePoints() { return m_points; }

private:
    struct Grab {
        int id;
        QPointer<QObject> exclusive;
        QList<QPointer<QObject>> passive;
    };
    Grab *grabFor(int id, bool create);
    const Grab *grabFor(int id) const;

    QList<QEventPoint> m_points;
    QList<Grab> m_grabs;
};

class QSinglePointEvent : public QPointerEvent {
public:
    ~QSinglePointEvent() override;
    /*!
        \reimp
    */
    QSinglePointEvent *clone() const override { return new QSinglePointEvent(*this); }

    /*! Returns the button that caused the event, or Qt::NoButton for a move. */
    Qt::MouseButton button() const { return m_button; }
    /*! Returns the buttons that were down when the event happened. */
    Qt::MouseButtons buttons() const { return m_buttons; }
    /*! Returns the position of the point in the coordinates of the receiver. */
    QPointF position() const { return points().first().position(); }
    /*! Returns the position of the point in the coordinates of the window or scene. */
    QPointF scenePosition() const { return points().first().scenePosition(); }
    /*! Returns the position of the point on the screen. */
    QPointF globalPosition() const { return points().first().globalPosition(); }
    bool isBeginEvent() const override;
    bool isUpdateEvent() const override;
    bool isEndEvent() const override;
    QObject *exclusivePointGrabber() const;
    void setExclusivePointGrabber(QObject *exclusiveGrabber);

protected:
    QSinglePointEvent(Type type, const QPointingDevice *device, const QEventPoint &point, Qt::MouseButton button,
                      Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers, Qt::MouseEventSource source);
    QSinglePointEvent(Type type, const QPointingDevice *device, const QPointF &localPos, const QPointF &scenePos,
                      const QPointF &globalPos, Qt::MouseButton button, Qt::MouseButtons buttons,
                      Qt::KeyboardModifiers modifiers, Qt::MouseEventSource source = Qt::MouseEventNotSynthesized);

    /*!
        \internal
        Returns where the event comes from.
    */
    Qt::MouseEventSource sourceOfEvent() const { return m_source; }
    /*!
        \internal
        Sets the buttons that were down to \a buttons.
    */
    void setButtons(Qt::MouseButtons buttons) { m_buttons = buttons; }

private:
    Qt::MouseButton m_button = Qt::NoButton;
    Qt::MouseButtons m_buttons;
    Qt::MouseEventSource m_source = Qt::MouseEventNotSynthesized;
};

class QMouseEvent : public QSinglePointEvent {
public:
    QMouseEvent(Type type, const QPointF &localPos, Qt::MouseButton button, Qt::MouseButtons buttons,
                Qt::KeyboardModifiers modifiers,
                const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    QMouseEvent(Type type, const QPointF &localPos, const QPointF &globalPos, Qt::MouseButton button,
                Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    QMouseEvent(Type type, const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos,
                Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    QMouseEvent(Type type, const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos,
                Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers,
                Qt::MouseEventSource source, const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    ~QMouseEvent() override;
    /*!
        \reimp
    */
    QMouseEvent *clone() const override { return new QMouseEvent(*this); }

    /*! Returns the position in the receiving window, rounded to whole pixels. */
    QPoint pos() const { return position().toPoint(); }
    /*! Returns the position on the screen, rounded to whole pixels. */
    QPoint globalPos() const { return globalPosition().toPoint(); }
    /*! Returns the x coordinate of pos(). */
    int x() const { return pos().x(); }
    /*! Returns the y coordinate of pos(). */
    int y() const { return pos().y(); }
    /*! Returns the x coordinate of globalPos(). */
    int globalX() const { return globalPos().x(); }
    /*! Returns the y coordinate of globalPos(). */
    int globalY() const { return globalPos().y(); }
    /*! Returns the position in the receiver; the same as position(), which new code uses. */
    QPointF localPos() const { return position(); }
    /*! Returns the position in the window; the same as scenePosition(), which new code uses. */
    QPointF windowPos() const { return scenePosition(); }
    /*! Returns the position on the screen; the same as globalPosition(), which new code uses. */
    QPointF screenPos() const { return globalPosition(); }
    /*! Returns where the event comes from: a mouse, or synthesized from touch by the system or by Qt. */
    Qt::MouseEventSource source() const { return sourceOfEvent(); }
    /*! Returns the flags of the event, such as Qt::MouseEventCreatedDoubleClick. */
    Qt::MouseEventFlags flags() const { return m_flags; }
    /*!
        \internal
        Sets the flags of the event to \a flags.
    */
    void setFlags(Qt::MouseEventFlags flags) { m_flags = flags; }

private:
    Qt::MouseEventFlags m_flags;
};

class QHoverEvent : public QSinglePointEvent {
public:
    QHoverEvent(Type type, const QPointF &pos, const QPointF &globalPos, const QPointF &oldPos,
                Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    QHoverEvent(Type type, const QPointF &pos, const QPointF &oldPos, Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    ~QHoverEvent() override;
    /*!
        \reimp
    */
    QHoverEvent *clone() const override { return new QHoverEvent(*this); }

    /*! Returns the previous position of the mouse, in the coordinates of the receiver. */
    QPointF oldPosF() const { return m_oldPos; }
    /*! Returns the previous position of the mouse, rounded. */
    QPoint oldPos() const { return m_oldPos.toPoint(); }
    /*! Returns the position of the mouse, rounded. */
    QPoint pos() const { return position().toPoint(); }
    /*! Returns the position of the mouse; the same as position(), which new code uses. */
    QPointF posF() const { return position(); }
    /*! Returns \c true for a move of the mouse over the item (QEvent::HoverMove). */
    bool isUpdateEvent() const override { return type() == HoverMove; }

private:
    QPointF m_oldPos;
};

class QWheelEvent : public QSinglePointEvent {
public:
    QWheelEvent(const QPointF &pos, const QPointF &globalPos, const QPoint &pixelDelta, const QPoint &angleDelta,
                Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers);
    QWheelEvent(const QPointF &pos, const QPointF &globalPos, const QPoint &pixelDelta, const QPoint &angleDelta,
                Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers, Qt::ScrollPhase phase, bool inverted,
                Qt::MouseEventSource source = Qt::MouseEventNotSynthesized,
                const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    ~QWheelEvent() override;
    /*!
        \reimp
    */
    QWheelEvent *clone() const override { return new QWheelEvent(*this); }

    QPoint pixelDelta() const { return m_pixelDelta; }
    QPoint angleDelta() const { return m_angleDelta; }
    /*!
        Returns the scrolling phase of the event: \c Qt::NoScrollPhase for a wheel that has no phases.
    */
    Qt::ScrollPhase phase() const { return m_phase; }
    /*!
        Returns \c true if the deltas are inverted from the direction of the device ("natural" scrolling).
    */
    bool inverted() const { return m_inverted; }
    /*!
        Returns \c true if the event begins a scrolling sequence (phase \c Qt::ScrollBegin).
    */
    bool isBeginEvent() const override { return m_phase == Qt::ScrollBegin; }
    /*!
        Returns \c true if the event continues a scrolling sequence (phase \c Qt::ScrollUpdate or
        \c Qt::ScrollMomentum).
    */
    bool isUpdateEvent() const override { return m_phase == Qt::ScrollUpdate || m_phase == Qt::ScrollMomentum; }
    /*!
        Returns \c true if the event ends a scrolling sequence (phase \c Qt::ScrollEnd).
    */
    bool isEndEvent() const override { return m_phase == Qt::ScrollEnd; }
    /*!
        Returns where the event comes from: a wheel, or synthesized by the system or by Qt.
    */
    Qt::MouseEventSource source() const { return sourceOfEvent(); }

private:
    QPoint m_pixelDelta;
    QPoint m_angleDelta;
    Qt::ScrollPhase m_phase = Qt::NoScrollPhase;
    bool m_inverted = false;
};

class QTabletEvent : public QSinglePointEvent {
public:
    QTabletEvent(Type type, const QPointingDevice *device, const QPointF &pos, const QPointF &globalPos, qreal pressure,
                 float xTilt, float yTilt, float tangentialPressure, qreal rotation, float z,
                 Qt::KeyboardModifiers keyState, Qt::MouseButton button, Qt::MouseButtons buttons);
    ~QTabletEvent() override;
    /*!
        \reimp
    */
    QTabletEvent *clone() const override { return new QTabletEvent(*this); }

    /*! Returns the position of the stylus in the receiver, rounded to whole pixels. */
    QPoint pos() const { return position().toPoint(); }
    /*! Returns the position of the stylus on the screen, rounded to whole pixels. */
    QPoint globalPos() const { return globalPosition().toPoint(); }
    /*! Returns the position of the stylus in the receiver; the same as position(), which new code uses. */
    QPointF posF() const { return position(); }
    /*! Returns the position of the stylus on the screen; the same as globalPosition(), which new code uses. */
    QPointF globalPosF() const { return globalPosition(); }
    /*! Returns the x coordinate of pos(). */
    int x() const { return pos().x(); }
    /*! Returns the y coordinate of pos(). */
    int y() const { return pos().y(); }
    /*! Returns the x coordinate of globalPos(). */
    int globalX() const { return globalPos().x(); }
    /*! Returns the y coordinate of globalPos(). */
    int globalY() const { return globalPos().y(); }
    /*! Returns the pressure of the stylus, from 0.0 (none) to 1.0 (the most the device measures). */
    qreal pressure() const { return points().first().pressure(); }
    /*! Returns the rotation of the stylus in degrees clockwise, from -180 to 180. */
    qreal rotation() const { return points().first().rotation(); }
    /*! Returns the height of the stylus above the tablet, from 0 upwards, where the device measures it. */
    qreal z() const { return static_cast<qreal>(m_z); }
    /*! Returns the pressure of the finger wheel of an airbrush, from -1.0 to 1.0. */
    qreal tangentialPressure() const { return static_cast<qreal>(m_tangentialPressure); }
    /*! Returns the tilt of the stylus along the x axis in degrees, from -60 to 60; positive towards the right. */
    qreal xTilt() const { return static_cast<qreal>(m_xTilt); }
    /*! Returns the tilt of the stylus along the y axis in degrees, from -60 to 60; positive towards the user. */
    qreal yTilt() const { return static_cast<qreal>(m_yTilt); }

private:
    float m_tangentialPressure;
    float m_xTilt;
    float m_yTilt;
    float m_z;
};

class QNativeGestureEvent : public QSinglePointEvent {
public:
    QNativeGestureEvent(Qt::NativeGestureType type, const QPointingDevice *device, int fingerCount,
                        const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos, qreal value,
                        const QPointF &delta, quint64 sequenceId = std::numeric_limits<quint64>::max());
    ~QNativeGestureEvent() override;
    /*!
        \reimp
    */
    QNativeGestureEvent *clone() const override { return new QNativeGestureEvent(*this); }

    /*! Returns the kind of the gesture. */
    Qt::NativeGestureType gestureType() const { return m_gestureType; }
    /*! Returns the number of fingers that make the gesture, or 0 if the platform does not tell. */
    int fingerCount() const { return m_fingerCount; }
    /*! Returns the amount of the gesture: the change of scale of a zoom, or the degrees of a rotation or swipe. */
    qreal value() const { return m_value; }
    /*! Returns how far a pan moved, in pixels. */
    QPointF delta() const { return m_delta; }
    /*! Returns the position of the gesture in the receiver, rounded to whole pixels. */
    QPoint pos() const { return position().toPoint(); }
    /*! Returns the position of the gesture on the screen, rounded to whole pixels. */
    QPoint globalPos() const { return globalPosition().toPoint(); }
    /*! Returns the position of the gesture in the receiver; the same as position(), which new code uses. */
    QPointF localPos() const { return position(); }
    /*! Returns the position of the gesture in the window; the same as scenePosition(), which new code uses. */
    QPointF windowPos() const { return scenePosition(); }
    /*! Returns the position of the gesture on the screen; the same as globalPosition(), which new code uses. */
    QPointF screenPos() const { return globalPosition(); }

private:
    QPointF m_delta;
    qreal m_value;
    int m_fingerCount;
    Qt::NativeGestureType m_gestureType;
};

class QKeyEvent : public QInputEvent {
public:
    QKeyEvent(Type type, int key, Qt::KeyboardModifiers modifiers, const QString &text = QString(),
              bool autorep = false, ushort count = 1);
    QKeyEvent(Type type, int key, Qt::KeyboardModifiers modifiers, quint32 nativeScanCode, quint32 nativeVirtualKey,
              quint32 nativeModifiers, const QString &text = QString(), bool autorep = false, ushort count = 1);
    ~QKeyEvent() override;
    /*!
        \reimp
    */
    QKeyEvent *clone() const override { return new QKeyEvent(*this); }

    int key() const { return m_key; }
    QString text() const { return m_text; }
    bool isAutoRepeat() const { return m_autorep; }
    int count() const { return m_count; }
    bool matches(QKeySequence::StandardKey key) const;
    /*!
        \since 6.0
        Returns the key and the modifiers of the event as one combination.
    */
    QKeyCombination keyCombination() const { return QKeyCombination(modifiers(), static_cast<Qt::Key>(m_key)); }
    /*!
        Returns the scan code of the key on the platform: the X11 key code on \c xcb, 0 if the platform gave none.
    */
    quint32 nativeScanCode() const { return m_nativeScanCode; }
    /*!
        Returns the virtual key of the platform: the X11 keysym on \c xcb, 0 if the platform gave none.
    */
    quint32 nativeVirtualKey() const { return m_nativeVirtualKey; }
    /*!
        Returns the modifier state of the platform: the X11 key state mask on \c xcb, 0 if the platform gave none.
    */
    quint32 nativeModifiers() const { return m_nativeModifiers; }

private:
    int m_key;
    QString m_text;
    bool m_autorep;
    ushort m_count;
    quint32 m_nativeScanCode = 0;
    quint32 m_nativeVirtualKey = 0;
    quint32 m_nativeModifiers = 0;
};

class QActionEvent : public QEvent {
public:
    QActionEvent(int type, QAction *action, QAction *before = nullptr);
    ~QActionEvent() override;
    /*!
        \reimp
    */
    QActionEvent *clone() const override { return new QActionEvent(*this); }

    QAction *action() const { return m_action; }
    QAction *before() const { return m_before; }

private:
    QAction *m_action;
    QAction *m_before;
};

class QHelpEvent : public QEvent {
public:
    QHelpEvent(Type type, const QPoint &pos, const QPoint &globalPos) : QEvent(type), m_pos(pos), m_global(globalPos) {}
    ~QHelpEvent() override;
    /*!
        \reimp
    */
    QHelpEvent *clone() const override { return new QHelpEvent(*this); }

    int x() const { return m_pos.x(); }
    int y() const { return m_pos.y(); }
    int globalX() const { return m_global.x(); }
    int globalY() const { return m_global.y(); }
    QPoint pos() const { return m_pos; }
    QPoint globalPos() const { return m_global; }

private:
    QPoint m_pos;
    QPoint m_global;
};

class QFocusEvent : public QEvent {
public:
    explicit QFocusEvent(Type type, Qt::FocusReason reason = Qt::OtherFocusReason) : QEvent(type), m_reason(reason) {}
    ~QFocusEvent() override;
    /*!
        \reimp
    */
    QFocusEvent *clone() const override { return new QFocusEvent(*this); }

    bool gotFocus() const { return type() == FocusIn; }
    bool lostFocus() const { return type() == FocusOut; }
    Qt::FocusReason reason() const { return m_reason; }

private:
    Qt::FocusReason m_reason = Qt::OtherFocusReason;
};

class QEnterEvent : public QSinglePointEvent {
public:
    QEnterEvent(const QPointF &localPos, const QPointF &globalPos)
        : QEnterEvent(localPos, localPos, globalPos, QPointingDevice::primaryPointingDevice()) {}
    QEnterEvent(const QPointF &localPos, const QPointF &scenePos, const QPointF &globalPos,
                const QPointingDevice *device = QPointingDevice::primaryPointingDevice());
    ~QEnterEvent() override;
    /*!
        \reimp
    */
    QEnterEvent *clone() const override { return new QEnterEvent(*this); }

    /*! Returns the position of the mouse in the receiver, rounded to whole pixels. */
    QPoint pos() const { return position().toPoint(); }
    /*! Returns the position of the mouse on the screen, rounded to whole pixels. */
    QPoint globalPos() const { return globalPosition().toPoint(); }
    /*! Returns the x coordinate of pos(). */
    int x() const { return pos().x(); }
    /*! Returns the y coordinate of pos(). */
    int y() const { return pos().y(); }
    /*! Returns the x coordinate of globalPos(). */
    int globalX() const { return globalPos().x(); }
    /*! Returns the y coordinate of globalPos(). */
    int globalY() const { return globalPos().y(); }
    /*! Returns the position in the receiver; the same as position(), which new code uses. */
    QPointF localPos() const { return position(); }
    /*! Returns the position in the window; the same as scenePosition(), which new code uses. */
    QPointF windowPos() const { return scenePosition(); }
    /*! Returns the position on the screen; the same as globalPosition(), which new code uses. */
    QPointF screenPos() const { return globalPosition(); }
};

class QPaintEvent : public QEvent {
public:
    explicit QPaintEvent(const QRegion &paintRegion) : QEvent(Paint), m_region(paintRegion) {}
    explicit QPaintEvent(const QRect &paintRect) : QEvent(Paint), m_region(paintRect) {}
    ~QPaintEvent() override;
    /*!
        \reimp
    */
    QPaintEvent *clone() const override { return new QPaintEvent(*this); }

    const QRegion &region() const { return m_region; }
    QRect rect() const { return m_region.boundingRect(); }

private:
    QRegion m_region;
};

class QExposeEvent : public QEvent {
public:
    explicit QExposeEvent(const QRegion &exposeRegion) : QEvent(Expose), m_region(exposeRegion) {}
    ~QExposeEvent() override;
    /*!
        \reimp
    */
    QExposeEvent *clone() const override { return new QExposeEvent(*this); }

    const QRegion &region() const { return m_region; }

private:
    QRegion m_region;
};

class QResizeEvent : public QEvent {
public:
    QResizeEvent(const QSize &size, const QSize &oldSize) : QEvent(Resize), m_size(size), m_oldSize(oldSize) {}
    ~QResizeEvent() override;
    /*!
        \reimp
    */
    QResizeEvent *clone() const override { return new QResizeEvent(*this); }

    const QSize &size() const { return m_size; }
    const QSize &oldSize() const { return m_oldSize; }

private:
    QSize m_size;
    QSize m_oldSize;
};

class QMoveEvent : public QEvent {
public:
    QMoveEvent(const QPoint &pos, const QPoint &oldPos) : QEvent(Move), m_pos(pos), m_oldPos(oldPos) {}
    ~QMoveEvent() override;
    /*!
        \reimp
    */
    QMoveEvent *clone() const override { return new QMoveEvent(*this); }

    const QPoint &pos() const { return m_pos; }
    const QPoint &oldPos() const { return m_oldPos; }

private:
    QPoint m_pos;
    QPoint m_oldPos;
};

class QShowEvent : public QEvent {
public:
    QShowEvent() : QEvent(Show) {}
    ~QShowEvent() override;
    /*!
        \reimp
    */
    QShowEvent *clone() const override { return new QShowEvent(*this); }
};

class QHideEvent : public QEvent {
public:
    QHideEvent() : QEvent(Hide) {}
    ~QHideEvent() override;
    /*!
        \reimp
    */
    QHideEvent *clone() const override { return new QHideEvent(*this); }
};

class QCloseEvent : public QEvent {
public:
    QCloseEvent() : QEvent(Close) {}
    ~QCloseEvent() override;
    /*!
        \reimp
    */
    QCloseEvent *clone() const override { return new QCloseEvent(*this); }
};

class QTouchEvent : public QPointerEvent {
public:
    using TouchPoint = QEventPoint;

    explicit QTouchEvent(Type eventType, const QPointingDevice *device = nullptr,
                         Qt::KeyboardModifiers modifiers = Qt::NoModifier, const QList<QEventPoint> &touchPoints = {});
    QTouchEvent(Type eventType, const QPointingDevice *device, Qt::KeyboardModifiers modifiers,
                QEventPoint::States touchPointStates, const QList<QEventPoint> &touchPoints = {});
    QTouchEvent(Type eventType, Qt::KeyboardModifiers modifiers, const QList<QEventPoint> &touchPoints = {});
    ~QTouchEvent() override;
    /*!
        \reimp
    */
    QTouchEvent *clone() const override { return new QTouchEvent(*this); }

    /*! Returns the touch points; the same as points(), which new code uses. */
    const QList<QEventPoint> &touchPoints() const { return points(); }
    /*! Returns the object that the event was first sent to; \c nullptr in Nt. */
    QObject *target() const { return nullptr; }
    Qt::TouchPointStates touchPointStates() const;
    /*! Returns \c true for QEvent::TouchBegin. */
    bool isBeginEvent() const override { return type() == TouchBegin; }
    /*! Returns \c true for QEvent::TouchUpdate. */
    bool isUpdateEvent() const override { return type() == TouchUpdate; }
    /*! Returns \c true for QEvent::TouchEnd and QEvent::TouchCancel. */
    bool isEndEvent() const override { return type() == TouchEnd || type() == TouchCancel; }
};

class QShortcutEvent : public QEvent {
public:
    QShortcutEvent(const QKeySequence &key, int id, bool ambiguous = false);
    ~QShortcutEvent() override;

    /*! Returns the key sequence that was pressed. */
    const QKeySequence &key() const { return m_key; }
    /*! Returns the id that QWidget::grabShortcut() returned for the shortcut. */
    int shortcutId() const { return m_id; }
    /*! Returns \c true if more than one widget has the shortcut; never in Nt. */
    bool isAmbiguous() const { return m_ambiguous; }

private:
    QKeySequence m_key;
    int m_id;
    bool m_ambiguous;
};

class QInputMethodEvent : public QEvent {
public:
    enum AttributeType { TextFormat, Cursor, Language, Ruby, Selection, MimeData };

    class Attribute {
    public:
        Attribute(AttributeType typ, int s, int l, QVariant val)
            : type(typ), start(s), length(l), value(std::move(val)) {}
        Attribute(AttributeType typ, int s, int l) : type(typ), start(s), length(l) {}

        AttributeType type;
        int start;
        int length;
        QVariant value;
    };

    QInputMethodEvent();
    QInputMethodEvent(const QString &preeditText, const QList<Attribute> &attributes);
    ~QInputMethodEvent() override;

    void setCommitString(const QString &commitString, int replaceFrom = 0, int replaceLength = 0);
    const QList<Attribute> &attributes() const { return m_attributes; }
    const QString &preeditString() const { return m_preedit; }
    const QString &commitString() const { return m_commit; }
    int replacementStart() const { return m_replaceFrom; }
    int replacementLength() const { return m_replaceLength; }

private:
    QString m_preedit;
    QList<Attribute> m_attributes;
    QString m_commit;
    int m_replaceFrom = 0;
    int m_replaceLength = 0;
};

class QInputMethodQueryEvent : public QEvent {
public:
    explicit QInputMethodQueryEvent(Qt::InputMethodQueries queries);
    ~QInputMethodQueryEvent() override;

    /*! Returns the properties that the input method asks for. */
    Qt::InputMethodQueries queries() const { return m_queries; }
    void setValue(Qt::InputMethodQuery query, const QVariant &value);
    QVariant value(Qt::InputMethodQuery query) const;

private:
    struct Answer {
        Qt::InputMethodQuery query;
        QVariant value;
    };
    Qt::InputMethodQueries m_queries;
    QList<Answer> m_values;
};

class QWindowStateChangeEvent : public QEvent {
public:
    explicit QWindowStateChangeEvent(Qt::WindowStates oldState, bool isOverride = false)
        : QEvent(WindowStateChange), m_oldStates(oldState), m_override(isOverride) {}
    ~QWindowStateChangeEvent() override;
    /*!
        \reimp
    */
    QWindowStateChangeEvent *clone() const override { return new QWindowStateChangeEvent(*this); }

    /*! Returns the state that the window had before the change. */
    Qt::WindowStates oldState() const { return m_oldStates; }
    /*! Returns \c true if the change replaced a state that the application had asked for. */
    bool isOverride() const { return m_override; }

private:
    Qt::WindowStates m_oldStates;
    bool m_override;
};

class QStatusTipEvent : public QEvent {
public:
    explicit QStatusTipEvent(const QString &tip) : QEvent(StatusTip), m_tip(tip) {}
    ~QStatusTipEvent() override;
    /*!
        \reimp
    */
    QStatusTipEvent *clone() const override { return new QStatusTipEvent(*this); }

    /*! Returns the text to show in the status bar; empty to clear it. */
    QString tip() const { return m_tip; }

private:
    QString m_tip;
};

class QWhatsThisClickedEvent : public QEvent {
public:
    explicit QWhatsThisClickedEvent(const QString &href) : QEvent(WhatsThisClicked), m_href(href) {}
    ~QWhatsThisClickedEvent() override;
    /*!
        \reimp
    */
    QWhatsThisClickedEvent *clone() const override { return new QWhatsThisClickedEvent(*this); }

    /*! Returns the target of the link that was clicked. */
    QString href() const { return m_href; }

private:
    QString m_href;
};

class QFileOpenEvent : public QEvent {
public:
    explicit QFileOpenEvent(const QString &file);
    explicit QFileOpenEvent(const QUrl &url);
    ~QFileOpenEvent() override;
    /*!
        \reimp
    */
    QFileOpenEvent *clone() const override { return new QFileOpenEvent(*this); }

    /*! Returns the local file to open, or an empty string if the event names a URL that is not a local file. */
    QString file() const { return m_file; }
    /*! Returns the URL to open. */
    QUrl url() const { return m_url; }
    bool openFile(QFile &file, QIODevice::OpenMode flags) const;

private:
    QString m_file;
    QUrl m_url;
};

class QIconDragEvent : public QEvent {
public:
    QIconDragEvent() : QEvent(IconDrag) { ignore(); }
    ~QIconDragEvent() override;
    /*!
        \reimp
    */
    QIconDragEvent *clone() const override { return new QIconDragEvent(*this); }
};

class QToolBarChangeEvent : public QEvent {
public:
    explicit QToolBarChangeEvent(bool shown) : QEvent(ToolBarChange), m_toggle(shown) {}
    ~QToolBarChangeEvent() override;
    /*!
        \reimp
    */
    QToolBarChangeEvent *clone() const override { return new QToolBarChangeEvent(*this); }

    /*! Returns \c true if the tool bar should be shown. */
    bool toggle() const { return m_toggle; }

private:
    bool m_toggle;
};

class QPlatformSurfaceEvent : public QEvent {
public:
    /*!
        \enum QPlatformSurfaceEvent::SurfaceEventType

        This enum tells what happened to the native surface.

        \value SurfaceCreated The surface was created.
        \value SurfaceAboutToBeDestroyed The surface is about to be destroyed; a renderer releases what it holds on it.
    */
    enum SurfaceEventType { SurfaceCreated, SurfaceAboutToBeDestroyed };

    explicit QPlatformSurfaceEvent(SurfaceEventType surfaceEventType)
        : QEvent(PlatformSurface), m_surfaceEventType(surfaceEventType) {}
    ~QPlatformSurfaceEvent() override;
    /*!
        \reimp
    */
    QPlatformSurfaceEvent *clone() const override { return new QPlatformSurfaceEvent(*this); }

    /*! Returns what happened to the surface. */
    SurfaceEventType surfaceEventType() const { return m_surfaceEventType; }

private:
    SurfaceEventType m_surfaceEventType;
};

class QScrollPrepareEvent : public QEvent {
public:
    explicit QScrollPrepareEvent(const QPointF &startPos) : QEvent(ScrollPrepare), m_startPos(startPos) { ignore(); }
    ~QScrollPrepareEvent() override;
    /*!
        \reimp
    */
    QScrollPrepareEvent *clone() const override { return new QScrollPrepareEvent(*this); }

    /*! Returns where the scrolling started, in the coordinates of the receiver. */
    QPointF startPos() const { return m_startPos; }
    /*! Returns the size of the area that shows the content. */
    QSizeF viewportSize() const { return m_viewportSize; }
    /*! Returns the range of positions that the content can take. */
    QRectF contentPosRange() const { return m_contentPosRange; }
    /*! Returns the position of the content now. */
    QPointF contentPos() const { return m_contentPos; }
    /*! Sets the size of the area that shows the content to \a size. */
    void setViewportSize(const QSizeF &size) { m_viewportSize = size; }
    /*! Sets the range of positions that the content can take to \a rect. */
    void setContentPosRange(const QRectF &rect) { m_contentPosRange = rect; }
    /*! Sets the position of the content now to \a pos. */
    void setContentPos(const QPointF &pos) { m_contentPos = pos; }

private:
    QPointF m_startPos;
    QSizeF m_viewportSize;
    QRectF m_contentPosRange;
    QPointF m_contentPos;
};

class QScrollEvent : public QEvent {
public:
    /*!
        \enum QScrollEvent::ScrollState

        This enum tells where a scroll is.

        \value ScrollStarted The first event of a scroll.
        \value ScrollUpdated The content moved.
        \value ScrollFinished The last event of a scroll.
    */
    enum ScrollState { ScrollStarted, ScrollUpdated, ScrollFinished };

    QScrollEvent(const QPointF &contentPos, const QPointF &overshoot, ScrollState scrollState)
        : QEvent(Scroll), m_contentPos(contentPos), m_overshoot(overshoot), m_state(scrollState) {}
    ~QScrollEvent() override;
    /*!
        \reimp
    */
    QScrollEvent *clone() const override { return new QScrollEvent(*this); }

    /*! Returns the position to which the content should move. */
    QPointF contentPos() const { return m_contentPos; }
    /*! Returns how far the scroll goes past the end of the content. */
    QPointF overshootDistance() const { return m_overshoot; }
    /*! Returns where the scroll is. */
    ScrollState scrollState() const { return m_state; }

private:
    QPointF m_contentPos;
    QPointF m_overshoot;
    ScrollState m_state;
};

class QApplicationStateChangeEvent : public QEvent {
public:
    explicit QApplicationStateChangeEvent(Qt::ApplicationState state)
        : QEvent(ApplicationStateChange), m_state(state) {}
    ~QApplicationStateChangeEvent() override;
    /*!
        \reimp
    */
    QApplicationStateChangeEvent *clone() const override { return new QApplicationStateChangeEvent(*this); }

    /*! Returns the new state of the application. */
    Qt::ApplicationState applicationState() const { return m_state; }

private:
    Qt::ApplicationState m_state;
};

class QChildWindowEvent : public QEvent {
public:
    QChildWindowEvent(Type type, QWindow *childWindow) : QEvent(type), m_child(childWindow) {}
    ~QChildWindowEvent() override;
    /*!
        \reimp
    */
    QChildWindowEvent *clone() const override { return new QChildWindowEvent(*this); }

    /*! Returns the child window that was added or removed. */
    QWindow *child() const { return m_child; }

private:
    QWindow *m_child;
};
