// MIT License - see LICENSE
#pragma once

#include <platforminterface/size.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::Texture
    \brief Pixel data that a drawing engine reads from: an image or an alpha map.

    A texture does not own its data.

    \sa Qul::PlatformInterface::DrawingEngine
*/
struct Texture {
    /*! Constructs a null texture. */
    Texture() : m_format(PixelFormat_Invalid), m_data(nullptr), m_bytesPerLine(0), m_layoutFlags(0) {}
    /*!
        Constructs a texture of \a size pixels in \a format, stored at \a data with \a bytesPerLine bytes for each line.
        \a layoutFlags describe how the platform lays the data out; the software engine does not read them.
    */
    Texture(PixelFormat format, const Size &size, const uchar *data, int32_t bytesPerLine, uint32_t layoutFlags = 0)
        : m_format(format), m_size(size), m_data(data), m_bytesPerLine(bytesPerLine), m_layoutFlags(layoutFlags) {}

    /*! Returns the pixel format of the texture. */
    PixelFormat format() const { return m_format; }
    /*! Returns the size of the texture, in pixels. */
    Size size() const { return m_size; }
    /*! Returns the width of the texture, in pixels. */
    int32_t width() const { return m_size.width(); }
    /*! Returns the height of the texture, in pixels. */
    int32_t height() const { return m_size.height(); }
    /*! Returns the first byte of the pixel data. */
    const uchar *data() const { return m_data; }
    /*! Returns the number of bytes from one line of pixels to the next. */
    int32_t bytesPerLine() const { return m_bytesPerLine; }
    /*! Returns the layout flags that the texture was constructed with. */
    uint32_t layoutFlags() const { return m_layoutFlags; }
    /*! Returns \c true if the texture has no data or an empty size. */
    bool isNull() const { return m_data == nullptr || m_size.isEmpty(); }

    /*! Returns the first byte of line \a y. */
    const uchar *scanLine(int32_t y) const { return m_data + y * m_bytesPerLine; }

    /*! Sets the pixel format of the texture to \a format. */
    void setFormat(PixelFormat format) { m_format = format; }
    /*! Sets the size of the texture to \a size pixels. */
    void setSize(const Size &size) { m_size = size; }
    /*! Sets the pixel data to \a data, which the texture does not own. */
    void setData(const uchar *data) { m_data = data; }
    /*! Sets the number of bytes from one line of pixels to the next to \a bpl. */
    void setBytesPerLine(int32_t bpl) { m_bytesPerLine = bpl; }

private:
    PixelFormat m_format;
    Size m_size;
    const uchar *m_data;
    int32_t m_bytesPerLine;
    uint32_t m_layoutFlags;
};

} // namespace PlatformInterface
} // namespace Qul
