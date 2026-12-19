// MIT License - see LICENSE
#pragma once

#include <platforminterface/screen.h>
#include <platforminterface/touch.h>

namespace Qul {
namespace Platform {

/*!
    \class Qul::Platform::SinglePointTouchEvent
    \brief A touch with one point of contact, as a touch controller reports it.

    \sa Qul::Platform::SinglePointTouchEventDispatcher
*/
struct SinglePointTouchEvent {
    /*! The horizontal position of the touch on the screen, in pixels. */
    int x = 0;
    /*! The vertical position of the touch on the screen, in pixels. */
    int y = 0;
    /*! Whether the screen is pressed. */
    bool pressed = false;
    /*! The time of the event, in milliseconds of the platform's clock. */
    uint64_t timestamp = 0;
};

/*!
    \class Qul::Platform::SinglePointTouchEventDispatcher
    \brief Turns the SinglePointTouchEvent reports of a touch controller into touch events for the engine.

    A platform passes each report to dispatch(), in the engine's thread. The dispatcher remembers whether the
    screen is pressed, so that a series of reports becomes a press, the moves and a release.
*/
class SinglePointTouchEventDispatcher {
public:
    /*! Constructs a dispatcher for the touches of \a screen. */
    explicit SinglePointTouchEventDispatcher(const PlatformInterface::Screen *screen = nullptr) : m_screen(screen) {}

    /*!
        Sends \a event to the engine with PlatformInterface::handleTouchEvent(): a press if the screen was not
        pressed, a move if it was, and a release when \a event is not pressed. A release with no press before it
        is ignored.
    */
    void dispatch(const SinglePointTouchEvent &event) {
        PlatformInterface::TouchPoint point;
        point.position = PlatformInterface::PointF(float(event.x), float(event.y));
        if (event.pressed)
            point.state = m_pressed ? PlatformInterface::TouchPoint::Moved : PlatformInterface::TouchPoint::Pressed;
        else if (m_pressed)
            point.state = PlatformInterface::TouchPoint::Released;
        else
            return; // A release without a press.
        m_pressed = event.pressed;
        PlatformInterface::handleTouchEvent(m_screen, event.timestamp, &point, 1);
    }

private:
    const PlatformInterface::Screen *m_screen;
    bool m_pressed = false;
};

} // namespace Platform
} // namespace Qul
