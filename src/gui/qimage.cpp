// MIT License - see LICENSE
#include <QtGui/qimage.h>

#include <QtCore/qmap.h>
#include <QtCore/qvariant.h>

#include "qimageformat_p.h"
#include <QtGui/qpainter.h>
#include <cmath>

#include "qrasterpaintengine_p.h"

#include <QtGui/qpaintengine.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <limits>
#include <vector>

namespace {

uint *asPixels(uchar *p) { return reinterpret_cast<uint *>(p); }

using QtImageFormat::bytesPerPixel;
using QtImageFormat::isGray;

// Lines start on 32-bit boundaries, as in Qt.
qsizetype alignedLine(int width, QImage::Format format) {
    return (static_cast<qsizetype>(width) * bytesPerPixel(format) + 3) / 4 * 4;
}

using QtImageFormat::fromArgb;
using QtImageFormat::toArgb;

bool isMono(QImage::Format format) { return format == QImage::Format_Mono || format == QImage::Format_MonoLSB; }

// The format in which an image of `format` is stored: Format_RGB888 and the one-bit formats are stored in 32 bits.
QImage::Format storedFormat(QImage::Format format) {
    return format == QImage::Format_RGB888 || isMono(format) ? QImage::Format_RGB32 : format;
}

// The one-bit value of a pixel: 1 (black) where it is dark and at least half opaque.
bool monoBit(QRgb argb) { return qAlpha(argb) >= 128 && qGray(argb) < 128; }

} // namespace

struct QImage::Data {
    int width = 0;
    int height = 0;
    Format format = Format_Invalid;
    qsizetype bytesPerLine = 0;
    std::vector<uchar> storage; // empty when the image wraps external memory
    uchar *ptr = nullptr;
    bool readOnly = false; // wraps const external memory
    qreal devicePixelRatio = 1.0;
    // What setText(), setDotsPerMeterX(), setDotsPerMeterY() and setOffset() set; copies of the image keep them.
    QMap<QString, QString> text;
    int dotsPerMeterX = 3780; // 96 dots per inch
    int dotsPerMeterY = 3780;
    QPoint offset;
    // cacheKey(): the serial number tells the pixels apart from those of other images, and the write count goes up
    // each time someone may write to them.
    quint32 serial = nextSerial();
    std::atomic<quint32> writes{0};

    static quint32 nextSerial() {
        static std::atomic<quint32> counter{0};
        return counter.fetch_add(1, std::memory_order_relaxed) + 1;
    }

    uchar *row(int y) const { return ptr + static_cast<qsizetype>(y) * bytesPerLine; }

    // Copies the device pixel ratio, the texts, the resolution and the offset of `from`.
    void copyMetadata(const Data &from) {
        devicePixelRatio = from.devicePixelRatio;
        text = from.text;
        dotsPerMeterX = from.dotsPerMeterX;
        dotsPerMeterY = from.dotsPerMeterY;
        offset = from.offset;
    }
};

/*!
    \class QImage
    \brief The QImage class provides a hardware-independent image of 32-bit pixels.

    QImage stores an image as an array of pixels and doubles as a paint
    device: draw on it with QPainter. Windows that paint with a
    QRasterWindow draw into a QImage as well.

    \code
    QImage image(200, 100, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.fillRect(10, 10, 50, 30, Qt::red);
    painter.end();
    QRgb pixel = image.pixel(20, 20);
    \endcode

    Copies of an image share their pixels until one of them is written to
    (implicit sharing). Constructing an image on external memory with the
    pointer constructors does not copy the data; the data must outlive the
    image and all of its copies, and changing the image changes the memory.

    The width(), height() and depth() of an image come from QPaintDevice. The
    depth is 32 (8 for Format_Grayscale8), or 0 for a null image.

    \differences
    The formats are the 32-bit Format_RGB32, Format_ARGB32, Format_ARGB32_Premultiplied and the byte-ordered
    Format_RGBX8888, Format_RGBA8888 and Format_RGBA8888_Premultiplied, and the 8-bit Format_Grayscale8, which
    a QPainter cannot paint on; Format_RGB888 data is
    converted to Format_RGB32 when an image is made from it; files with other pixel formats are
    converted when they load. The image file formats, listed in load(), are built into Nt GUI, and found by
    their contents; SVG documents load (drawn at their own size) when the program links Nt SVG. There are no image
    plugins (QImageReader reads the same formats; QImageWriter writes the raster ones). There is no
    \c transformed(), \c mirrored(), \c rgbSwapped(), no color tables and no
    metadata.
    The paint engine of an image is not shared between copies. Implicit sharing
    is not thread-safe for concurrent writers.
    \enddifferences

    \sa QPainter, QColor, QPaintDevice
*/

/*!
    \enum QImage::Format

    This enum describes how the pixels of an image are stored. Every format but
    Format_Grayscale8 has 32 bits per pixel. The ARGB formats are written in the byte order of the machine as 0xAARRGGBB;
    the RGBA8888 formats are the bytes R, G, B, A in that order, the layout OpenGL reads as
    \c GL_RGBA with \c GL_UNSIGNED_BYTE.

    \value Format_Invalid The image is invalid.
    \value Format_Mono One bit per pixel, the most significant bit first. Nt accepts it only as input: data in this
           format is converted to a Format_RGB32 image of white (0) and black (1) pixels, and so is an image made or
           converted to it, black where the pixel is dark and opaque.
    \value Format_MonoLSB One bit per pixel, the least significant bit first; otherwise as Format_Mono.
    \value Format_RGB32 The alpha byte is ignored and reads as 0xff.
    \value Format_ARGB32 The pixels have a straight, non-premultiplied alpha.
    \value Format_ARGB32_Premultiplied The color components are multiplied by the alpha; painting is fastest in this format.
    \value Format_RGB888 Three bytes R, G, B per pixel. Nt accepts it only as input: data in this format is
           converted to a Format_RGB32 image, and so is an image made or converted to it.
    \value Format_RGBX8888 The bytes R, G, B, X; the fourth byte reads as 0xff.
    \value Format_RGBA8888 The bytes R, G, B, A with a straight alpha.
    \value Format_RGBA8888_Premultiplied The bytes R, G, B, A with the colors multiplied by the alpha.
    \value Format_Grayscale8 One byte of gray per pixel, the only format that is not 32 bits. It can be read and
           written pixel by pixel or line by line, converted, scaled, drawn and saved, but a QPainter cannot paint
           on it.
*/

/*!
    Constructs a null image.

    \sa isNull()
*/
QImage::QImage() noexcept = default;

/*!
    Constructs an image of the given \a size and \a format. The pixels are not
    initialized; call fill(). If \a format is invalid or the size is not
    positive, the image is null.
*/
QImage::QImage(const QSize &size, Format format) : QImage(size.width(), size.height(), format) {}

/*!
    \overload

    Constructs an image that is \a width pixels wide and \a height pixels high.
*/
QImage::QImage(int width, int height, Format format) {
    if (width <= 0 || height <= 0 || format == Format_Invalid)
        return;
    const bool mono = isMono(format);
    format = storedFormat(format); // Format_RGB888 and the one-bit formats are stored in 32 bits
    const qsizetype bpl = alignedLine(width, format);
    if (static_cast<std::size_t>(bpl) > std::numeric_limits<std::size_t>::max() / static_cast<std::size_t>(height))
        return;
    auto data = std::make_shared<Data>();
    data->width = width;
    data->height = height;
    data->format = format;
    data->bytesPerLine = bpl;
    data->storage.assign(static_cast<std::size_t>(bpl) * static_cast<std::size_t>(height), 0);
    data->ptr = data->storage.data();
    d = std::move(data);
    if (mono)
        fill(0xffffffffu); // every bit 0: white
}

/*!
    \overload

    Constructs an image of \a width by \a height pixels in \a format that uses
    the memory at \a data, which must be 32-bit aligned, hold \a height lines of
    \c{width * 4} bytes (\c{width * 3} for Format_RGB888 and \c{width} for Format_Grayscale8, rounded up to a
    multiple of 4), and outlive the image.
*/
QImage::QImage(uchar *data, int width, int height, Format format)
    : QImage(data, width, height,
             format == Format_RGB888 ? (static_cast<qsizetype>(width) * 3 + 3) / 4 * 4
             : isMono(format)        ? (static_cast<qsizetype>(width) + 31) / 32 * 4
                                     : alignedLine(width, format),
             format) {}

/*!
    \overload

    Constructs an image on the memory at \a data, which holds \a height lines
    that start \a bytesPerLine bytes apart. \a bytesPerLine must be at least
    \c{width * 4} (\c width for Format_Grayscale8) and a multiple of 4.

    Format_RGB888 data, lines of \c{width * 3} bytes or more, is copied into a new Format_RGB32 image instead
    of being used in place.
*/
QImage::QImage(uchar *data, int width, int height, qsizetype bytesPerLine, Format format) {
    if (isMono(format)) {
        if (!data || width <= 0 || height <= 0 || bytesPerLine < (static_cast<qsizetype>(width) + 7) / 8)
            return;
        QImage copy(width, height, Format_RGB32);
        if (copy.isNull())
            return;
        const bool lsbFirst = format == Format_MonoLSB;
        for (int y = 0; y < height; ++y) {
            const uchar *src = data + static_cast<qsizetype>(y) * bytesPerLine;
            uint *dst = asPixels(copy.d->row(y));
            for (int x = 0; x < width; ++x) {
                const int bit = lsbFirst ? (src[x >> 3] >> (x & 7)) & 1 : (src[x >> 3] >> (7 - (x & 7))) & 1;
                dst[x] = bit ? 0xff000000u : 0xffffffffu;
            }
        }
        d = std::move(copy.d);
        return;
    }
    if (format == Format_RGB888) {
        if (!data || width <= 0 || height <= 0 || bytesPerLine < static_cast<qsizetype>(width) * 3)
            return;
        QImage copy(width, height, Format_RGB32);
        if (copy.isNull())
            return;
        for (int y = 0; y < height; ++y) {
            const uchar *src = data + static_cast<qsizetype>(y) * bytesPerLine;
            uint *dst = asPixels(copy.d->row(y));
            for (int x = 0; x < width; ++x, src += 3)
                dst[x] = qRgb(src[0], src[1], src[2]);
        }
        d = std::move(copy.d);
        return;
    }
    if (!data || width <= 0 || height <= 0 || format == Format_Invalid ||
        bytesPerLine < static_cast<qsizetype>(width) * bytesPerPixel(format) || bytesPerLine % 4 != 0)
        return;
    auto p = std::make_shared<Data>();
    p->width = width;
    p->height = height;
    p->format = format;
    p->bytesPerLine = bytesPerLine;
    p->ptr = data;
    d = std::move(p);
}

/*!
    \overload

    Constructs a read-only image on the constant memory at \a data. The first
    write detaches the image, which copies the pixels.
*/
QImage::QImage(const uchar *data, int width, int height, Format format)
    : QImage(const_cast<uchar *>(data), width, height, format) {
    if (d && storedFormat(format) == format)
        d->readOnly = true;
}

/*!
    \overload

    Constructs a read-only image on the constant memory at \a data, with lines
    \a bytesPerLine bytes apart.
*/
QImage::QImage(const uchar *data, int width, int height, qsizetype bytesPerLine, Format format)
    : QImage(const_cast<uchar *>(data), width, height, bytesPerLine, format) {
    if (d && storedFormat(format) == format)
        d->readOnly = true;
}

/*!
    Constructs a copy of \a other. The pixels are shared until one image is
    changed.
*/
QImage::QImage(const QImage &other) : QPaintDevice(), d(other.d) {}

/*!
    Moves \a other into the new image, which leaves \a other null.
*/
QImage::QImage(QImage &&other) noexcept : QPaintDevice(), d(std::move(other.d)), m_engine(std::move(other.m_engine)) {}

/*!
    Destroys the image.
*/
QImage::~QImage() = default;

/*!
    Assigns \a other to this image; the pixels are shared.
*/
QImage &QImage::operator=(const QImage &other) {
    if (this != &other) {
        d = other.d;
        m_engine.reset();
    }
    return *this;
}

/*!
    Moves \a other into this image, which leaves \a other null.
*/
QImage &QImage::operator=(QImage &&other) noexcept {
    d = std::move(other.d);
    m_engine = std::move(other.m_engine);
    return *this;
}

/*!
    Swaps this image with \a other.
*/
void QImage::swap(QImage &other) noexcept {
    d.swap(other.d);
    m_engine.swap(other.m_engine);
}

/*!
    Returns \c true if the image has no pixels.
*/
bool QImage::isNull() const noexcept { return !d; }

/*!
    Returns the format of the image.
*/
QImage::Format QImage::format() const noexcept { return d ? d->format : Format_Invalid; }

/*!
    \fn QSize QImage::size() const

    Returns the size of the image in pixels.
*/

/*!
    \fn QRect QImage::rect() const

    Returns the rectangle that covers the image, with its top left at the
    origin.
*/

/*!
    Returns the number of bytes in one scan line, which can be larger than four
    times the width.
*/
qsizetype QImage::bytesPerLine() const noexcept { return d ? d->bytesPerLine : 0; }

/*!
    Returns the number of bytes the pixels occupy.
*/
qsizetype QImage::sizeInBytes() const noexcept { return d ? d->bytesPerLine * d->height : 0; }

/*!
    Returns \c true if the format has an alpha channel, that is, unless it is
    Format_RGB32.
*/
bool QImage::hasAlphaChannel() const noexcept { return d && !QtImageFormat::isOpaque(d->format); }

/*!
    Returns \c true if every color of the image is a shade of gray: the image has the format Format_Grayscale8, or the
    red, green and blue components of every pixel are equal (the alpha is not looked at). A null image is not
    grayscale. As in Qt, the check reads every pixel of an image that is not Format_Grayscale8, so it is slow for large
    images. Nt has no color tables, so unlike Qt it has no palette to test instead.
*/
bool QImage::isGrayscale() const {
    if (!d || d->format == Format_Invalid)
        return false;
    if (d->format == Format_Grayscale8)
        return true;
    for (int y = 0; y < d->height; ++y) {
        for (int x = 0; x < d->width; ++x) {
            const QRgb rgb = pixel(x, y);
            if (qRed(rgb) != qGreen(rgb) || qGreen(rgb) != qBlue(rgb))
                return false;
        }
    }
    return true;
}

/*!
    \fn bool QImage::valid(int x, int y) const

    Returns \c true if the pixel at (\a x, \a y) lies inside the image.
*/

/*!
    \fn bool QImage::valid(const QPoint &pt) const
    \overload

    Returns \c true if \a pt lies inside the image.
*/

/*!
    Returns a pointer to the first pixel, detaching the image from any copies
    first. Returns \c nullptr for a null image.

    \sa constBits(), scanLine()
*/
uchar *QImage::bits() {
    if (!d)
        return nullptr;
    detach();
    return d->ptr;
}

/*!
    \fn const uchar *QImage::bits() const
    \overload

    Returns a pointer to the first pixel without detaching.
*/

/*!
    Returns a pointer to the first pixel. It does not detach; use it only to
    read.

    \sa bits()
*/
const uchar *QImage::constBits() const noexcept { return d ? d->ptr : nullptr; }

/*!
    Returns a pointer to the pixels of line \a y, detaching the image first.
    \a y must be in range.

    \sa constScanLine(), bits()
*/
uchar *QImage::scanLine(int y) {
    if (!d || y < 0 || y >= d->height)
        return nullptr;
    detach();
    return d->row(y);
}

/*!
    \fn const uchar *QImage::scanLine(int y) const
    \overload

    Returns a pointer to the pixels of line \a y without detaching.
*/

/*!
    Returns a pointer to the pixels of line \a y, or \c nullptr if \a y is out
    of range. It does not detach; use it only to read.

    \sa scanLine()
*/
const uchar *QImage::constScanLine(int y) const noexcept {
    if (!d || y < 0 || y >= d->height)
        return nullptr;
    return d->row(y);
}

/*!
    Fills the whole image with the pixel value \a pixel, which is stored as it
    is (so premultiplied in Format_ARGB32_Premultiplied).

    \sa setPixel()
*/
void QImage::fill(uint pixel) {
    if (!d)
        return;
    detach();
    for (int y = 0; y < d->height; ++y) {
        if (isGray(d->format)) {
            std::memset(d->row(y), static_cast<int>(pixel & 0xffu), static_cast<std::size_t>(d->width));
            continue;
        }
        uint *line = asPixels(d->row(y));
        std::fill(line, line + d->width, pixel);
    }
}

/*!
    \overload

    Fills the image with \a color, converted to the format of the image.
*/
void QImage::fill(const QColor &color) {
    if (d)
        fill(isGray(d->format) ? static_cast<uint>(qGray(color.rgb()))
                               : static_cast<uint>(fromArgb(color.rgba(), d->format)));
}

/*!
    \overload

    Fills the image with \a color.
*/
void QImage::fill(Qt::GlobalColor color) { fill(QColor(color)); }

/*!
    Returns the color of the pixel at (\a x, \a y) as a straight (not
    premultiplied) QRgb. Returns 0 if the position is outside the image.

    \sa setPixel(), pixelColor()
*/
QRgb QImage::pixel(int x, int y) const {
    if (!valid(x, y))
        return 0;
    if (isGray(d->format)) {
        const int v = d->row(y)[x];
        return qRgb(v, v, v);
    }
    return toArgb(asPixels(d->row(y))[x], d->format);
}

/*!
    \fn QRgb QImage::pixel(const QPoint &pt) const
    \overload

    Returns the color of the pixel at \a pt.
*/

/*!
    Sets the pixel at (\a x, \a y) to \a index_or_rgb, a straight QRgb that is
    converted to the format of the image. Does nothing outside the image.

    \sa pixel()
*/
void QImage::setPixel(int x, int y, uint index_or_rgb) {
    if (!valid(x, y))
        return;
    detach();
    if (isGray(d->format))
        d->row(y)[x] = static_cast<uchar>(qGray(index_or_rgb));
    else
        asPixels(d->row(y))[x] = fromArgb(index_or_rgb, d->format);
}

/*!
    \fn void QImage::setPixel(const QPoint &pt, uint index_or_rgb)
    \overload

    Sets the pixel at \a pt to \a index_or_rgb.
*/

/*!
    Returns the pixel at (\a x, \a y) as a QColor, which is invalid when the
    position is outside the image.

    \sa setPixelColor(), pixel()
*/
QColor QImage::pixelColor(int x, int y) const {
    if (!valid(x, y))
        return QColor();
    return QColor::fromRgba(pixel(x, y));
}

/*!
    \fn QColor QImage::pixelColor(const QPoint &pt) const
    \overload
    \since 6.0

    Returns the pixel at \a pt as a QColor.
*/

/*!
    \fn void QImage::setPixelColor(const QPoint &pt, const QColor &color)
    \overload
    \since 6.0

    Sets the pixel at \a pt to \a color.
*/

/*!
    Sets the pixel at (\a x, \a y) to \a color.

    \sa pixelColor(), setPixel()
*/
void QImage::setPixelColor(int x, int y, const QColor &color) {
    if (color.isValid())
        setPixel(x, y, color.rgba());
}

/*!
    Returns a deep copy of the part of the image inside \a rect. A null
    \a rect copies the whole image. Areas of \a rect outside the image are
    transparent black (or opaque black in formats without alpha).
*/
QImage QImage::copy(const QRect &rect) const {
    if (!d)
        return QImage();
    const QRect r = rect.isNull() ? this->rect() : rect.normalized();
    QImage out(r.width(), r.height(), d->format);
    if (out.isNull())
        return out;
    out.d->copyMetadata(*d);
    out.fill(isGray(d->format) ? 0u : QtImageFormat::clearValue(d->format));
    const QRect common = r.intersected(this->rect());
    const int bpp = bytesPerPixel(d->format);
    for (int y = common.top(); y <= common.bottom(); ++y) {
        const uchar *src = d->row(y) + static_cast<qsizetype>(common.left()) * bpp;
        uchar *dst = out.d->row(y - r.top()) + static_cast<qsizetype>(common.left() - r.left()) * bpp;
        std::memcpy(dst, src, static_cast<std::size_t>(common.width()) * static_cast<std::size_t>(bpp));
    }
    return out;
}

/*!
    \fn QImage QImage::copy(int x, int y, int w, int h) const
    \overload

    Returns a copy of the part of the image at (\a x, \a y) that is \a w by
    \a h pixels.
*/

/*!
    Returns a copy of the image in the given \a format, or a null image if
    \a format is invalid. Converting to Format_RGB32, Format_RGBX8888 or Format_Grayscale8 drops the alpha
    channel; converting to Format_Grayscale8 keeps the luminance, as qGray() gives it.
*/
QImage QImage::convertToFormat(Format format) const {
    if (!d || format == Format_Invalid)
        return QImage();
    if (isMono(format)) {
        QImage out(d->width, d->height, Format_RGB32);
        out.d->copyMetadata(*d);
        for (int y = 0; y < d->height; ++y) {
            uint *dst = asPixels(out.d->row(y));
            for (int x = 0; x < d->width; ++x)
                dst[x] = monoBit(pixel(x, y)) ? 0xff000000u : 0xffffffffu;
        }
        return out;
    }
    format = storedFormat(format);
    if (format == d->format)
        return *this;
    QImage out(d->width, d->height, format);
    out.d->copyMetadata(*d);
    for (int y = 0; y < d->height; ++y) {
        if (isGray(d->format)) {
            const uchar *src = d->row(y);
            uint *dst = asPixels(out.d->row(y));
            for (int x = 0; x < d->width; ++x)
                dst[x] = fromArgb(qRgb(src[x], src[x], src[x]), format);
        } else if (isGray(format)) {
            const uint *src = asPixels(d->row(y));
            uchar *dst = out.d->row(y);
            for (int x = 0; x < d->width; ++x)
                dst[x] = static_cast<uchar>(qGray(toArgb(src[x], d->format)));
        } else {
            const uint *src = asPixels(d->row(y));
            uint *dst = asPixels(out.d->row(y));
            for (int x = 0; x < d->width; ++x)
                dst[x] = fromArgb(toArgb(src[x], d->format), format);
        }
    }
    return out;
}

/*!
    Returns a copy of the image scaled to \a width by \a height pixels, resampled as \a mode says. \a aspectMode
    decides whether the image fills that size (Qt::IgnoreAspectRatio), fits inside it (Qt::KeepAspectRatio) or
    covers it (Qt::KeepAspectRatioByExpanding), keeping its proportions. Returns a null image for a null image or an
    empty size.
*/
QImage QImage::scaled(int width, int height, Qt::AspectRatioMode aspectMode, Qt::TransformationMode mode) const {
    return scaled(QSize(width, height), aspectMode, mode);
}

/*!
    \overload

    Returns a copy of the image scaled to \a size with \a aspectMode and \a mode.
*/
QImage QImage::scaled(const QSize &size, Qt::AspectRatioMode aspectMode, Qt::TransformationMode mode) const {
    if (!d || size.isEmpty())
        return QImage();
    const QSize target = this->size().scaled(size, aspectMode);
    if (target.isEmpty())
        return QImage();
    if (target == this->size())
        return *this;
    if (isGray(d->format))
        return convertToFormat(Format_RGB32).scaled(target, Qt::IgnoreAspectRatio, mode).convertToFormat(d->format);
    const bool opaque = QtImageFormat::isOpaque(d->format);
    QImage out(target, opaque ? Format_RGB32 : Format_ARGB32_Premultiplied);
    out.fill(opaque ? 0xff000000u : 0u);
    QPainter painter(&out);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, mode == Qt::SmoothTransformation);
    painter.drawImage(QRectF(0, 0, target.width(), target.height()), *this, QRectF(0, 0, d->width, d->height));
    painter.end();
    // The ratio is carried over only now: set before painting, it scaled the painter and cropped the result.
    out.d->copyMetadata(*d);
    return out.format() == d->format ? out : out.convertToFormat(d->format);
}

/*!
    Returns a copy of the image scaled to \a width pixels wide, keeping its proportions, resampled as \a mode says.
*/
QImage QImage::scaledToWidth(int width, Qt::TransformationMode mode) const {
    if (!d || width <= 0 || d->width == 0)
        return QImage();
    const int height = std::max(1, static_cast<int>(std::lround(static_cast<double>(d->height) * width / d->width)));
    return scaled(QSize(width, height), Qt::IgnoreAspectRatio, mode);
}

/*!
    Returns a copy of the image scaled to \a height pixels high, keeping its proportions, resampled as \a mode says.
*/
QImage QImage::scaledToHeight(int height, Qt::TransformationMode mode) const {
    if (!d || height <= 0 || d->height == 0)
        return QImage();
    const int width = std::max(1, static_cast<int>(std::lround(static_cast<double>(d->width) * height / d->height)));
    return scaled(QSize(width, height), Qt::IgnoreAspectRatio, mode);
}

/*!
    Makes the image own its pixels, copying them if they are shared with
    another image or live in external memory that the image does not own.

    \sa isDetached()
*/
void QImage::detach() {
    if (!d)
        return;
    if (d.use_count() == 1 && !d->readOnly) {
        d->writes.fetch_add(1, std::memory_order_relaxed); // the caller is about to write
        return;
    }
    auto copy = std::make_shared<Data>();
    copy->width = d->width;
    copy->height = d->height;
    copy->format = d->format;
    copy->copyMetadata(*d);
    copy->bytesPerLine = alignedLine(d->width, d->format);
    copy->storage.resize(static_cast<std::size_t>(copy->bytesPerLine) * static_cast<std::size_t>(d->height));
    copy->ptr = copy->storage.data();
    for (int y = 0; y < d->height; ++y)
        std::memcpy(copy->row(y), d->row(y),
                    static_cast<std::size_t>(d->width) * static_cast<std::size_t>(bytesPerPixel(d->format)));
    d = std::move(copy);
}

/*!
    \since 6.0

    Returns the device pixel ratio of the image, as setDevicePixelRatio() set it: 1 unless it was set. Unlike
    QPaintDevice::devicePixelRatio(), it is the value that was set, not rounded.

    \sa setDevicePixelRatio()
*/
qreal QImage::devicePixelRatio() const { return d ? d->devicePixelRatio : 1.0; }

/*!
    Sets the device pixel ratio of the image to \a ratio: the number of pixels of the image that
    stand for one unit of the coordinates of a QPainter that paints on it. A ratio of 2 makes
    a painter draw everything twice as large, and drawImage() show the image at half its size.
    Values below 1 are ignored. The backing store of a window on a high-resolution screen is an
    image with this set.

    \sa QPaintDevice::devicePixelRatio()
*/
void QImage::setDevicePixelRatio(qreal ratio) {
    if (!d || ratio < 1.0 || ratio == d->devicePixelRatio)
        return;
    if (!isDetached())
        detach();
    d->devicePixelRatio = ratio;
}

/*!
    Returns \c true if no other image shares the pixels and the image does not
    wrap read-only memory.

    \sa detach()
*/
bool QImage::isDetached() const noexcept { return !d || (d.use_count() == 1 && !d->readOnly); }

/*!
    \since 4.0
    Returns a number that identifies the pixels of the image: two images with the same key have the same pixels.
    Copies share the key until one of them is written to, and writing to an image, through bits(), scanLine(),
    fill(), setPixel() or a QPainter, changes it. A null image returns 0.

    Caches of converted images, such as the textures of the OpenGL paint engine, are keyed on it.

    \sa detach()
*/
qint64 QImage::cacheKey() const {
    if (!d)
        return 0;
    return static_cast<qint64>((static_cast<quint64>(d->serial) << 32) | d->writes.load(std::memory_order_relaxed));
}

/*!
    Returns the paint engine of the image: a raster engine. Returns
    \c nullptr for a null image, and for a Format_Grayscale8 image, which a
    painter cannot paint on.
*/
QPaintEngine *QImage::paintEngine() const {
    if (!d || isGray(d->format))
        return nullptr; // the raster engine paints 32-bit pixels
    if (!m_engine)
        m_engine = std::make_unique<QRasterPaintEngine>();
    return m_engine.get();
}

/*!
    Returns \c true if \a other has the same size and format and every pixel
    is equal.
*/
bool QImage::operator==(const QImage &other) const {
    if (d == other.d)
        return true;
    if (!d || !other.d || d->width != other.d->width || d->height != other.d->height || d->format != other.d->format)
        return false;
    for (int y = 0; y < d->height; ++y) {
        if (std::memcmp(d->row(y), other.d->row(y),
                        static_cast<std::size_t>(d->width) * static_cast<std::size_t>(bytesPerPixel(d->format))) != 0)
            return false;
    }
    return true;
}

/*!
    \fn bool QImage::operator!=(const QImage &other) const

    Returns \c true if the image differs from \a other.
*/

/*!
    \reimp
*/
int QImage::metric(PaintDeviceMetric metric) const {
    switch (metric) {
    case PdmWidth:
        return d ? d->width : 0;
    case PdmHeight:
        return d ? d->height : 0;
    case PdmDepth:
        return d ? 8 * bytesPerPixel(d->format) : 0;
    case PdmDevicePixelRatio:
        return d ? static_cast<int>(d->devicePixelRatio) : 1;
    case PdmDevicePixelRatioScaled:
        return d ? qRound(d->devicePixelRatio * 65536.0) : 65536;
    default:
        return QPaintDevice::metric(metric);
    }
}

/*!
    \overload
    \since 6.0

    Returns a copy of the image in the given \a format. Nt converts without dithering, so \a flags change nothing.
*/
QImage QImage::convertToFormat(Format format, Qt::ImageConversionFlags flags) const {
    Q_UNUSED(flags);
    return convertToFormat(format);
}

/*!
    \since 6.0

    Returns a copy of the image in the given \a format; the same as convertToFormat(). \a flags change nothing.
*/
QImage QImage::convertedTo(Format format, Qt::ImageConversionFlags flags) const {
    return convertToFormat(format, flags);
}

/*!
    \since 5.13

    Converts the image to \a format in place. \a flags change nothing.

    \sa convertToFormat()
*/
void QImage::convertTo(Format format, Qt::ImageConversionFlags flags) {
    if (!d || format == Format_Invalid || format == d->format)
        return;
    *this = convertToFormat(format, flags);
}

/*!
    \since 5.9

    Changes the format of the image to \a format without changing its pixel data, which is then read in the new
    format. Returns \c false, and changes nothing, if \a format stores a pixel in a different number of bytes.

    \sa convertToFormat()
*/
bool QImage::reinterpretAsFormat(Format format) {
    if (!d || format == Format_Invalid || storedFormat(format) != format)
        return false;
    if (format == d->format)
        return true;
    if (bytesPerPixel(format) != bytesPerPixel(d->format))
        return false;
    detach();
    d->format = format;
    return true;
}

/*!
    \since 5.4

    Returns the number of bits of a pixel that carry color and alpha: 24 for the formats without alpha, 32 for those
    with alpha, 8 for Format_Grayscale8 and 0 for a null image.
*/
int QImage::bitPlaneCount() const noexcept {
    if (!d)
        return 0;
    if (isGray(d->format))
        return 8;
    return QtImageFormat::isOpaque(d->format) ? 24 : 32;
}

/*!
    Returns a copy of the image turned over: from left to right if \a horizontally is \c true, and from top to
    bottom if \a vertically is \c true.

    \sa mirror(), flipped()
*/
QImage QImage::mirrored(bool horizontally, bool vertically) const {
    QImage out = *this;
    out.mirror(horizontally, vertically);
    return out;
}

/*!
    \since 6.0

    Turns the image over in place: from left to right if \a horizontally is \c true, and from top to bottom if
    \a vertically is \c true.

    \sa mirrored()
*/
void QImage::mirror(bool horizontally, bool vertically) {
    if (!d || (!horizontally && !vertically))
        return;
    detach();
    const int bpp = bytesPerPixel(d->format);
    const auto bytes = static_cast<std::size_t>(bpp);
    if (vertically) {
        std::vector<uchar> line(static_cast<std::size_t>(d->width) * bytes);
        for (int top = 0, bottom = d->height - 1; top < bottom; ++top, --bottom) {
            std::memcpy(line.data(), d->row(top), line.size());
            std::memcpy(d->row(top), d->row(bottom), line.size());
            std::memcpy(d->row(bottom), line.data(), line.size());
        }
    }
    if (horizontally) {
        for (int y = 0; y < d->height; ++y) {
            uchar *row = d->row(y);
            for (int left = 0, right = d->width - 1; left < right; ++left, --right)
                std::swap_ranges(row + static_cast<qsizetype>(left) * bpp, row + static_cast<qsizetype>(left + 1) * bpp,
                                 row + static_cast<qsizetype>(right) * bpp);
        }
    }
}

/*!
    \since 6.9

    Returns a copy of the image flipped in the directions of \a orient: Qt::Horizontal turns it over from left to
    right and Qt::Vertical from top to bottom.

    \sa flip(), mirrored()
*/
QImage QImage::flipped(Qt::Orientations orient) const {
    return mirrored(orient.testFlag(Qt::Horizontal), orient.testFlag(Qt::Vertical));
}

/*!
    \since 6.9

    Flips the image in place in the directions of \a orient.

    \sa flipped()
*/
void QImage::flip(Qt::Orientations orient) { mirror(orient.testFlag(Qt::Horizontal), orient.testFlag(Qt::Vertical)); }

/*!
    Returns a copy of the image with its red and blue components swapped, which turns RGB data into BGR data. A
    Format_Grayscale8 image comes back as it is.

    \sa rgbSwap()
*/
QImage QImage::rgbSwapped() const {
    QImage out = *this;
    out.rgbSwap();
    return out;
}

/*!
    \since 6.0

    Swaps the red and blue components of each pixel in place.

    \sa rgbSwapped()
*/
void QImage::rgbSwap() {
    if (!d || isGray(d->format))
        return;
    detach();
    for (int y = 0; y < d->height; ++y) {
        uint *row = asPixels(d->row(y));
        for (int x = 0; x < d->width; ++x) {
            const QRgb argb = toArgb(row[x], d->format);
            row[x] = fromArgb(qRgba(qBlue(argb), qGreen(argb), qRed(argb), qAlpha(argb)), d->format);
        }
    }
}

/*!
    Inverts each pixel: its red, green and blue, and also its alpha if \a mode is InvertRgba. The colors of a
    premultiplied image are inverted with the alpha taken out, so they stay valid.
*/
void QImage::invertPixels(InvertMode mode) {
    if (!d)
        return;
    detach();
    for (int y = 0; y < d->height; ++y) {
        if (isGray(d->format)) {
            uchar *row = d->row(y);
            for (int x = 0; x < d->width; ++x)
                row[x] = static_cast<uchar>(255 - row[x]);
            continue;
        }
        uint *row = asPixels(d->row(y));
        for (int x = 0; x < d->width; ++x) {
            const QRgb argb = toArgb(row[x], d->format);
            const int alpha = mode == InvertRgba ? 255 - qAlpha(argb) : qAlpha(argb);
            row[x] = fromArgb(qRgba(255 - qRed(argb), 255 - qGreen(argb), 255 - qBlue(argb), alpha), d->format);
        }
    }
}

/*!
    Returns the matrix that transformed() uses for an image of \a width by \a height pixels and \a matrix: \a matrix
    followed by the translation that puts the top left corner of the transformed rectangle's bounds at (0, 0).

    \sa transformed()
*/
QTransform QImage::trueMatrix(const QTransform &matrix, int width, int height) {
    const QRect bounds = matrix.mapRect(QRect(0, 0, width, height));
    return matrix * QTransform::fromTranslate(-bounds.x(), -bounds.y());
}

/*!
    Returns a copy of the image transformed by \a matrix, resampled as \a mode says, and moved so that it starts at
    (0, 0): trueMatrix() gives the matrix used. An image that keeps its rectangle shape (scaled, moved, or turned by
    a multiple of 90 degrees) keeps its format; any other comes back as Format_ARGB32_Premultiplied, with transparent
    corners.
*/
QImage QImage::transformed(const QTransform &matrix, Qt::TransformationMode mode) const {
    if (!d)
        return QImage();
    const QRect bounds = matrix.mapRect(rect());
    if (bounds.width() <= 0 || bounds.height() <= 0)
        return QImage();
    // Turns by a multiple of 90 degrees leave the matrix with no shear or rotation part, or only one.
    const bool rectangular = (qFuzzyIsNull(matrix.m12()) && qFuzzyIsNull(matrix.m21())) ||
                             (qFuzzyIsNull(matrix.m11()) && qFuzzyIsNull(matrix.m22()));
    const bool keepsShape = rectangular && matrix.type() <= QTransform::TxRotate;
    QImage source = *this;
    if (source.d->devicePixelRatio != 1.0)
        source.setDevicePixelRatio(1.0); // pixel for pixel
    if (isGray(d->format))
        source = source.convertToFormat(Format_RGB32);
    QImage out(bounds.size(), Format_ARGB32_Premultiplied);
    if (out.isNull())
        return out;
    out.fill(0u);
    {
        QPainter painter(&out);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, mode == Qt::SmoothTransformation);
        painter.setTransform(trueMatrix(matrix, d->width, d->height));
        painter.drawImage(QPointF(0, 0), source);
    }
    out.d->copyMetadata(*d);
    return keepsShape && out.format() != d->format ? out.convertToFormat(d->format) : out;
}

namespace {

// A mask image as Qt shows one: opaque black where `on` (a 1 bit), opaque white elsewhere.
constexpr QRgb kMaskOn = 0xff000000u;
constexpr QRgb kMaskOff = 0xffffffffu;

} // namespace

/*!
    Returns a mask of the alpha channel: a Format_RGB32 image that is black (Qt::color1) where the image is at
    least half opaque and white (Qt::color0) elsewhere. Returns a null image if the image has no alpha channel.
    \a flags change nothing: the alpha is cut at the middle.

    \sa createMaskFromColor(), QBitmap
*/
QImage QImage::createAlphaMask(Qt::ImageConversionFlags flags) const {
    Q_UNUSED(flags);
    if (!d || !hasAlphaChannel())
        return QImage();
    QImage mask(d->width, d->height, Format_RGB32);
    for (int y = 0; y < d->height; ++y) {
        const uint *src = asPixels(d->row(y));
        uint *dst = asPixels(mask.d->row(y));
        for (int x = 0; x < d->width; ++x)
            dst[x] = qAlpha(toArgb(src[x], d->format)) >= 128 ? kMaskOn : kMaskOff;
    }
    return mask;
}

/*!
    Returns a mask that guesses the background: the color of the top left corner, where it also reaches from the
    edges of the image, becomes white (Qt::color0) and everything else black (Qt::color1). If \a clipTight is
    \c false, the edge pixels of the background color are kept in the mask.

    \sa createAlphaMask(), createMaskFromColor()
*/
QImage QImage::createHeuristicMask(bool clipTight) const {
    if (!d)
        return QImage();
    const int w = d->width;
    const int h = d->height;
    const QRgb background = pixel(0, 0);
    QImage mask(w, h, Format_RGB32);
    mask.fill(kMaskOn);
    // Floods from every edge pixel of the background color.
    std::vector<std::pair<int, int>> pending;
    std::vector<uchar> seen(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    auto push = [&](int x, int y) {
        const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
        if (seen[at] || pixel(x, y) != background)
            return;
        seen[at] = 1;
        pending.emplace_back(x, y);
    };
    for (int x = 0; x < w; ++x) {
        push(x, 0);
        push(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        push(0, y);
        push(w - 1, y);
    }
    while (!pending.empty()) {
        const auto [x, y] = pending.back();
        pending.pop_back();
        const bool edge = x == 0 || y == 0 || x == w - 1 || y == h - 1;
        if (clipTight || !edge)
            asPixels(mask.d->row(y))[x] = kMaskOff;
        if (x > 0)
            push(x - 1, y);
        if (x < w - 1)
            push(x + 1, y);
        if (y > 0)
            push(x, y - 1);
        if (y < h - 1)
            push(x, y + 1);
    }
    return mask;
}

/*!
    Returns a mask of the pixels of the color \a color: a Format_RGB32 image that is black (Qt::color1) where the
    image has that color and white (Qt::color0) elsewhere if \a mode is Qt::MaskInColor, and the other way round if
    it is Qt::MaskOutColor. \a color is compared as the straight 0xAARRGGBB value of each pixel.

    \sa createAlphaMask(), QPixmap::createMaskFromColor()
*/
QImage QImage::createMaskFromColor(QRgb color, Qt::MaskMode mode) const {
    if (!d)
        return QImage();
    const QRgb on = mode == Qt::MaskInColor ? kMaskOn : kMaskOff;
    const QRgb off = mode == Qt::MaskInColor ? kMaskOff : kMaskOn;
    QImage mask(d->width, d->height, Format_RGB32);
    for (int y = 0; y < d->height; ++y) {
        uint *dst = asPixels(mask.d->row(y));
        for (int x = 0; x < d->width; ++x)
            dst[x] = pixel(x, y) == color ? on : off;
    }
    return mask;
}

/*!
    Returns the text stored under \a key, or, if \a key is empty, all the texts as lines of \c{key: text}, separated
    by blank lines.

    \sa setText(), textKeys()
*/
QString QImage::text(const QString &key) const {
    if (!d)
        return QString();
    if (!key.isEmpty())
        return d->text.value(key);
    QString all;
    for (auto it = d->text.cbegin(); it != d->text.cend(); ++it)
        all += it.key() + QStringLiteral(": ") + it.value().simplified() + QStringLiteral("\n\n");
    return all;
}

/*!
    Stores the text \a value under \a key, such as \c Author or \c Description.

    \sa text(), textKeys()
*/
void QImage::setText(const QString &key, const QString &value) {
    if (!d)
        return;
    detach();
    d->text.insert(key, value);
}

/*!
    Returns the keys of the stored texts, in order.

    \sa text(), setText()
*/
QStringList QImage::textKeys() const { return d ? QStringList(d->text.keys()) : QStringList(); }

/*!
    Returns the number of pixels in a meter of the image along the x axis: 3780 (96 dots per inch) unless it was
    set.

    \sa setDotsPerMeterX()
*/
int QImage::dotsPerMeterX() const { return d ? d->dotsPerMeterX : 0; }

/*!
    Returns the number of pixels in a meter of the image along the y axis: 3780 (96 dots per inch) unless it was
    set.

    \sa setDotsPerMeterY()
*/
int QImage::dotsPerMeterY() const { return d ? d->dotsPerMeterY : 0; }

/*!
    Sets the number of pixels in a meter along the x axis to \a x.

    \sa dotsPerMeterX()
*/
void QImage::setDotsPerMeterX(int x) {
    if (!d || x <= 0)
        return;
    detach();
    d->dotsPerMeterX = x;
}

/*!
    Sets the number of pixels in a meter along the y axis to \a y.

    \sa dotsPerMeterY()
*/
void QImage::setDotsPerMeterY(int y) {
    if (!d || y <= 0)
        return;
    detach();
    d->dotsPerMeterY = y;
}

/*!
    Returns where the image should be placed relative to other images, in pixels.

    \sa setOffset()
*/
QPoint QImage::offset() const { return d ? d->offset : QPoint(); }

/*!
    Sets where the image should be placed relative to other images to \a offset.

    \sa offset()
*/
void QImage::setOffset(const QPoint &offset) {
    if (!d)
        return;
    detach();
    d->offset = offset;
}

/*!
    \since 6.2

    Returns the size of the image in device-independent pixels: its size divided by devicePixelRatio().
*/
QSizeF QImage::deviceIndependentSize() const {
    if (!d)
        return QSizeF();
    return QSizeF(d->width / d->devicePixelRatio, d->height / d->devicePixelRatio);
}

/*!
    \since 6.0

    Returns the image as a QVariant, so that it can be given where a QVariant is taken, as in
    \c{item->setData(Qt::UserRole, value)}.
*/
QImage::operator QVariant() const { return QVariant::fromValue(*this); }
