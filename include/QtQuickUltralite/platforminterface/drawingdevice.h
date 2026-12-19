// MIT License - see LICENSE
#pragma once

#include <platforminterface/point.h>
#include <platforminterface/size.h>

/*!
    \namespace Qul::PlatformInterface
    \brief The Qul::PlatformInterface namespace holds the types that the engine and a platform port exchange.

    A port draws with DrawingEngine into a DrawingDevice, describes its screens with Screen, and passes touches
    and updates to the engine with handleTouchEvent() and updateEngine().
*/

namespace Qul {
namespace PlatformInterface {

class DrawingEngine;

/*!
    Hints that a drawing device gives its engine.

    \value RenderHint_None No hint.
    \value RenderHint_Antialiasing Draw the edges of shapes antialiased.
    \value RenderHint_SmoothImageTransform Filter images that are drawn transformed, rather than take the nearest
        pixel.
*/
enum RenderHint {
    RenderHint_None = 0,
    RenderHint_Antialiasing = 0x1,
    RenderHint_SmoothImageTransform = 0x2,
};
/*! A combination of RenderHint values, ORed together. */
using RenderHints = uint32_t;

/*!
    \class Qul::PlatformInterface::PixelDataPointer
    \brief A pointer to the pixel at a position in a drawing device, with the number of bits of its pixels.

    \sa Qul::PlatformInterface::DrawingDevice::pixelDataAt()
*/
struct PixelDataPointer {
    /*! Constructs a null pointer. */
    PixelDataPointer() = default;
    /*! Constructs a pointer to \a data, the first byte of a pixel of \a bitsPerPixel bits. */
    PixelDataPointer(uchar *data, int32_t bitsPerPixel) : m_data(data), m_bitsPerPixel(bitsPerPixel) {}
    /*! Returns the byte that holds the pixel. */
    uchar *data() const { return m_data; }
    /*! Returns the number of bits of a pixel. */
    int32_t bitsPerPixel() const { return m_bitsPerPixel; }

private:
    uchar *m_data = nullptr;
    int32_t m_bitsPerPixel = 0;
};

/*!
    \class Qul::PlatformInterface::DrawingDevice
    \brief The pixels that a frame is drawn into, a framebuffer or part of one, and the engine that draws there.

    Platform::PlatformContext::beginFrame() returns a drawing device. The device does not own its pixels. Both
    antialiasing and smooth image transforms are on by default.
*/
class DrawingDevice {
public:
    /*!
        Constructs a device of \a size pixels in \a format, stored at \a bits with \a bytesPerLine bytes for
        each line, that \a drawingEngine draws into. \a platformContext is data of the platform's own, which the
        device keeps for it.
    */
    DrawingDevice(PixelFormat format, const Size &size, uchar *bits, int32_t bytesPerLine, DrawingEngine *drawingEngine,
                  void *platformContext = nullptr);

    /*! Returns the first byte of the device's pixels. */
    uchar *bits() const { return m_bits; }
    /*! Returns the number of bits of a pixel of format(). */
    int32_t bitsPerPixel() const { return Qul::bitsPerPixel(m_format); }
    /*! Returns the number of bytes from one line of pixels to the next. */
    int32_t bytesPerLine() const { return m_bytesPerLine; }
    /*! Returns the engine that draws into the device. The engine uses fallbackDrawingEngine() if it is null. */
    DrawingEngine *drawingEngine() const { return m_engine; }
    /*! Returns the software engine, which draws whatever the device's own engine does not. */
    DrawingEngine *fallbackDrawingEngine() const;
    /*! Returns the pixel format of the device. */
    PixelFormat format() const { return m_format; }
    /*! Returns the width of the device, in pixels. */
    int32_t width() const { return m_size.width(); }
    /*! Returns the height of the device, in pixels. */
    int32_t height() const { return m_size.height(); }
    /*! Returns the size of the device, in pixels. */
    const Size &size() const { return m_size; }
    /*! Returns a pointer to the pixel at \a pos. */
    PixelDataPointer pixelDataAt(Point pos) const { return pixelDataAt(pos.x(), pos.y()); }
    /*! Returns a pointer to the pixel at (\a x, \a y). */
    PixelDataPointer pixelDataAt(int32_t x, int32_t y) const;
    /*! Returns the first byte of line \a y. */
    uchar *scanLine(int32_t y) const { return m_bits + y * m_bytesPerLine; }
    /*! Returns the data of the platform's own that was given to the device. */
    void *platformContext() const { return m_platformContext; }
    /*! Returns the render hints of the device. */
    RenderHints renderHints() const { return m_hints; }
    /*! Returns \c true if the render hint \a hint is on. */
    bool testRenderHint(RenderHint hint) const { return (m_hints & uint32_t(hint)) != 0; }

    /*! Sets the first byte of the device's pixels to \a bits, as for another buffer of a double-buffered screen. */
    void setBits(uchar *bits) { m_bits = bits; }
    /*! Sets the number of bytes from one line of pixels to the next to \a bytesPerLine. */
    void setBytesPerLine(int32_t bytesPerLine) { m_bytesPerLine = bytesPerLine; }
    /*! Sets the data of the platform's own that the device keeps to \a context. */
    void setPlatformContext(void *context) { m_platformContext = context; }
    /*! Turns the render hint \a hint on if \a on is \c true, and off otherwise. */
    void setRenderHint(RenderHint hint, bool on = true) {
        m_hints = on ? (m_hints | uint32_t(hint)) : (m_hints & ~uint32_t(hint));
    }
    /*! Sets the size of the device to \a size pixels. */
    void setSize(Size size) { m_size = size; }

    /*!
        Returns the position of the device's pixel (0, 0) on the screen, for platforms that draw a frame in parts
        (partial framebuffers). The engine subtracts it from everything it draws. The default is (0, 0).
    */
    Point origin() const { return m_origin; }
    /*! Sets the position of the device's pixel (0, 0) on the screen to \a origin. */
    void setOrigin(Point origin) { m_origin = origin; }

private:
    PixelFormat m_format;
    Size m_size;
    uchar *m_bits;
    int32_t m_bytesPerLine;
    DrawingEngine *m_engine;
    void *m_platformContext;
    RenderHints m_hints = RenderHint_Antialiasing | RenderHint_SmoothImageTransform;
    Point m_origin;
};

} // namespace PlatformInterface
} // namespace Qul
