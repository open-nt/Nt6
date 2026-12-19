// MIT License - see LICENSE
#pragma once

#include <cstddef>
#include <cstdint>

// Nt Quick Ultralite: the API of Qt Quick Ultralite (Qt for MCUs), in plain C++17 with no Nt Core underneath, for
// microcontrollers. These are the macros and types that its headers, and the code that ntqmltocpp writes, share.

#define QUL_DECL_OVERRIDE override
#define QUL_DECL_FINAL final
#define QUL_DECL_NOEXCEPT noexcept
#define QUL_DECL_CONSTEXPR constexpr
#define QUL_UNUSED(x) (void)(x)

#define QUL_VERSION_MAJOR 2
#define QUL_VERSION_MINOR 12
#define QUL_VERSION_PATCH 0
#define QUL_VERSION_STR "2.12.0"

// The same types as Nt Core's, so that both can be included together.
using uchar = unsigned char;
using qreal = double;

namespace Qul {

/*!
    The pixel formats of screens, drawing devices and images. bitsPerPixel() gives the size of a pixel of each.

    \value PixelFormat_Invalid No format.
    \value PixelFormat_ARGB32 32 bits, 0xAARRGGBB, not premultiplied.
    \value PixelFormat_ARGB32_Premultiplied 32 bits, 0xAARRGGBB, with red, green and blue premultiplied by alpha.
    \value PixelFormat_RGB32 32 bits, 0xffRRGGBB: the alpha byte is ignored when read and 0xff when written.
    \value PixelFormat_RGB888 24 bits: one byte each of red, green and blue, in that order.
    \value PixelFormat_RGB16 16 bits: 5 of red, 6 of green and 5 of blue.
    \value PixelFormat_ARGB4444 16 bits: 4 each of alpha, red, green and blue, not premultiplied.
    \value PixelFormat_ARGB4444_Premultiplied 16 bits: 4 each of alpha, red, green and blue, premultiplied.
    \value PixelFormat_RGB332 8 bits: 3 of red, 3 of green and 2 of blue.
    \value PixelFormat_AlphaMap 8 bits of alpha only, as in the glyphs of fonts.
    \value PixelFormat_Alpha1 1 bit of alpha only, the first pixel in the most significant bit of each byte.
    \value PixelFormat_BGR888 24 bits: one byte each of blue, green and red, in that order.
    \value PixelFormat_RGBA8888 32 bits with 8 each of red, green, blue and alpha. The software engine does not
        read or draw it.
    \value PixelFormat_Custom A format that the platform defines; bitsPerPixel() returns 0 for it.

    Nt's software drawing engine draws into RGB16, RGB888, BGR888, RGB32, ARGB32 and ARGB32_Premultiplied, and
    also reads ARGB4444, ARGB4444_Premultiplied, RGB332, AlphaMap and Alpha1 from images.
*/
enum PixelFormat {
    PixelFormat_Invalid = 0,
    PixelFormat_ARGB32,
    PixelFormat_ARGB32_Premultiplied,
    PixelFormat_RGB32,
    PixelFormat_RGB888,
    PixelFormat_RGB16,
    PixelFormat_ARGB4444,
    PixelFormat_ARGB4444_Premultiplied,
    PixelFormat_RGB332,
    PixelFormat_AlphaMap,
    PixelFormat_Alpha1,
    PixelFormat_BGR888,
    PixelFormat_RGBA8888,
    PixelFormat_Custom
};

/*!
    Returns the number of bits per pixel of \a format, or 0 for PixelFormat_Invalid and PixelFormat_Custom, which
    have no fixed size.
*/
inline int bitsPerPixel(PixelFormat format) {
    switch (format) {
    case PixelFormat_ARGB32:
    case PixelFormat_ARGB32_Premultiplied:
    case PixelFormat_RGB32:
    case PixelFormat_RGBA8888:
        return 32;
    case PixelFormat_RGB888:
    case PixelFormat_BGR888:
        return 24;
    case PixelFormat_RGB16:
    case PixelFormat_ARGB4444:
    case PixelFormat_ARGB4444_Premultiplied:
        return 16;
    case PixelFormat_RGB332:
    case PixelFormat_AlphaMap:
        return 8;
    case PixelFormat_Alpha1:
        return 1;
    default:
        return 0;
    }
}

} // namespace Qul
