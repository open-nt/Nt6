// MIT License - see LICENSE
#pragma once

#include <platforminterface/point.h>
#include <platforminterface/screen.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::TouchPoint
    \brief One point of contact of a touch event.

    \sa Qul::PlatformInterface::handleTouchEvent()
*/
struct TouchPoint {
    /*!
        The state of a point of contact.

        \value Pressed The point has just touched the screen.
        \value Moved The point moved while touching the screen.
        \value Stationary The point touches the screen and did not move.
        \value Released The point has just left the screen.
    */
    enum State { Pressed, Moved, Stationary, Released };

    /*! The identifier of the point, which tells several points of one touch apart. */
    int id = 0;
    /*! The position of the point on the screen, in pixels. */
    PointF position;
    /*! The width and height of the area of contact. */
    PointF areaSize;
    /*! The pressure of the point; 1 by default. */
    float pressure = 1.0f;
    /*! The state of the point. */
    State state = Pressed;
};

/*!
    Delivers a touch event with the \a pointCount points at \a touchPoints, at \a timestamp, to the items of
    \a screen (the first screen if null), and asks for a frame. Call it from the engine's thread, not from an
    interrupt.

    Nt uses only the first point, and ignores \a screen and \a timestamp.
*/
void handleTouchEvent(const Screen *screen, uint64_t timestamp, const TouchPoint *touchPoints, unsigned int pointCount);

/*!
    Cancels the touch that is in progress on \a screen at \a timestamp: the item that it pressed is released
    without a click. Nt ignores \a screen and \a timestamp.
*/
void handleTouchCancelEvent(const Screen *screen, uint64_t timestamp);

} // namespace PlatformInterface
} // namespace Qul
