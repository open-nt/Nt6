// MIT License - see LICENSE
#pragma once

// The headless platform of Nt Quick Ultralite: a screen in memory and a clock that the program moves. Tests use it,
// and so can a program that renders frames to files.

#include <qul/global.h>

#include <cstdint>

/*!
    \namespace Qul::Platform::Headless
    \brief The headless platform: a screen in memory and a clock that the program moves.

    A program linked with the headless platform runs the engine with no display and no real time: it advances the
    clock, touches the screen and reads its pixels. Tests use it, and so can a program that renders frames to
    files.

    \code
    namespace Headless = Qul::Platform::Headless;

    Headless::setScreen(320, 240);
    Qul::initHardware();
    Qul::initPlatform();
    static Qul::Application app;
    static AppScreen screen;
    app.setRootItem(&screen);
    Headless::processEvents();
    Headless::touch(30, 40, true);
    Headless::advance(500);
    uint32_t color = Headless::pixel(30, 40);
    \endcode

    \differences
    Qt for MCUs has no headless platform; it is an addition of Nt.
    \enddifferences
*/

namespace Qul {
namespace Platform {
namespace Headless {

/*!
    Sets the size of the screen to \a width by \a height pixels, and its pixel format to \a format. Call it before
    making the Application. The default is 480 x 272, RGB32.
*/
void setScreen(int width, int height, PixelFormat format = PixelFormat_RGB32);
/*!
    Makes the platform draw each frame in strips, through a partial framebuffer of \a pixels pixels that is copied
    to the screen, as a display with a small buffer does. With 0, the default, frames are drawn into the screen
    directly.
*/
void setPartialBufferPixelCount(int pixels);

/*! Returns the time of the platform's clock, in milliseconds. It starts at 0. */
uint64_t currentTime();
/*!
    Moves the clock forward by \a milliseconds, updating the engine at each time that it asked to be updated in
    between, and at the end.
*/
void advance(uint64_t milliseconds);
/*! Updates the engine now, if it asked to be updated by now. */
void processEvents();

/*! Returns the screen's pixels, bytesPerLine() bytes for each of its height() lines. */
const uchar *frameBuffer();
/*! Returns the number of bytes of one line of the screen. */
int bytesPerLine();
/*! Returns the width of the screen, in pixels. */
int width();
/*! Returns the height of the screen, in pixels. */
int height();
/*!
    Returns the pixel at (\a x, \a y) as 0xAARRGGBB, with an alpha of 0xff, or 0 outside the screen or before the
    display is on. It reads RGB16 and the 32-bit formats.
*/
uint32_t pixel(int x, int y);
/*! Writes the screen to the binary PPM file \a path. Returns \c false if it cannot. */
bool writePpm(const char *path);

/*!
    Sends a touch at (\a x, \a y) of the screen, and updates the engine if it asked to be: a press, or a move if
    the screen is already pressed, when \a pressed is \c true, and a release otherwise. A release with no press
    before it is ignored.
*/
void touch(int x, int y, bool pressed);

} // namespace Headless
} // namespace Platform
} // namespace Qul
