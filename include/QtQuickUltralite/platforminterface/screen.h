// MIT License - see LICENSE
#pragma once

#include <platforminterface/rgba32.h>
#include <platforminterface/size.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::Screen
    \brief A screen of the platform: its size in pixels, the pixel format of its framebuffer and a name.

    Platform::PlatformContext::availableScreens() returns the screens. The engine fills the screen with
    backgroundColor() before it draws the items.
*/
struct Screen {
    /*! Constructs a screen of size 0 x 0, in RGB32, not resizeable, with an empty name. */
    Screen() : m_format(PixelFormat_RGB32), m_resizeable(false), m_name("") {}
    /*!
        Constructs a screen of \a size pixels whose framebuffer is in \a format, resizeable if \a resizeable is \c true,
        named \a name. The name must outlive the screen.
    */
    Screen(const Size &size, PixelFormat format = PixelFormat_RGB32, bool resizeable = false, const char *name = "")
        : m_size(size), m_format(format), m_resizeable(resizeable), m_name(name) {}

    /*! Returns the size of the screen, in pixels. */
    Size size() const { return m_size; }
    /*! Sets the size of the screen to \a size pixels. */
    void setSize(const Size &size) { m_size = size; }
    /*! Returns the pixel format of the screen's framebuffer. */
    PixelFormat outputColorFormat() const { return m_format; }
    /*! Returns \c true if the size of the screen can change. */
    bool isResizeable() const { return m_resizeable; }
    /*! Returns the name of the screen, which tells several screens apart. */
    const char *name() const { return m_name; }
    /*! Returns the color that fills the screen behind the items; opaque black by default. */
    Rgba32 backgroundColor() const { return m_background; }
    /*! Sets the color that fills the screen behind the items to \a color. */
    void setBackgroundColor(Rgba32 color) { m_background = color; }

private:
    Size m_size;
    PixelFormat m_format;
    bool m_resizeable;
    const char *m_name;
    Rgba32 m_background = Rgba32(0, 0, 0, 255);
};

} // namespace PlatformInterface
} // namespace Qul
