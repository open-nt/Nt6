// MIT License - see LICENSE
#include <QtGui/qbitmap.h>

#include <QtCore/qvariant.h>
#include <QtGui/qtransform.h>

namespace {

// The pixels of a bitmap have the values of Qt::color0 (opaque black, a bit that is 0) and Qt::color1 (opaque
// white, a bit that is 1), so that painting with those colors sets the bits.
constexpr QRgb kColor0 = 0xff000000u;
constexpr QRgb kColor1 = 0xffffffffu;

// Turns a one-bit image as Qt shows it (black for 1, white for 0) into the pixels of a bitmap.
QImage fromShownBits(QImage image) {
    image.invertPixels();
    return image;
}

// The pixels of a bitmap made from `image`: its dark, opaque pixels become 1.
QImage toBits(const QImage &image) {
    if (image.isNull())
        return QImage();
    return fromShownBits(image.convertToFormat(QImage::Format_Mono));
}

} // namespace

/*!
    \class QBitmap
    \inmodule NtGui
    \brief The QBitmap class provides monochrome (1-bit depth) pixmaps.

    A bitmap has two colors: Qt::color0, a bit that is 0, and Qt::color1, a bit that is 1. Its main use is as a mask:
    QPixmap::setMask() makes the pixels of a pixmap transparent where its mask is color0, and QWidget::setMask() and
    QCursor take bitmaps too.

    \code
    QBitmap mask(64, 64);
    mask.clear();
    QPainter painter(&mask);
    painter.setBrush(Qt::color1);
    painter.drawEllipse(0, 0, 64, 64);
    painter.end();
    pixmap.setMask(mask);
    \endcode

    \differences
    A bitmap stores its bits as the pixels of a pixmap with the colors of Qt::color0 (black) and Qt::color1 (white),
    so toImage() shows a 1 bit as white, where Qt shows it as black. Painting with other colors leaves them, and a
    light, opaque pixel counts as 1. depth() is 32. Converting a color image makes its dark, opaque pixels 1 without
    dithering, whatever the conversion flags.
    \enddifferences

    \sa QPixmap::mask(), QPixmap::setMask(), QImage::createMaskFromColor()
*/

/*!
    Constructs a null bitmap.
*/
QBitmap::QBitmap() = default;

/*!
    Constructs a bitmap of \a width by \a height pixels, cleared to color0.
*/
QBitmap::QBitmap(int width, int height) : QBitmap(QSize(width, height)) {}

/*!
    Constructs a bitmap of \a size, cleared to color0.
*/
QBitmap::QBitmap(const QSize &size) {
    if (size.width() > 0 && size.height() > 0) {
        QImage image(size, QImage::Format_RGB32);
        image.fill(kColor0);
        convertFromImage(image);
    }
}

/*!
    Constructs a bitmap from the image file \a fileName in \a format, or the format its contents give if \a format
    is \c nullptr. Dark, opaque pixels become color1.
*/
QBitmap::QBitmap(const QString &fileName, const char *format) {
    QImage image(fileName, format);
    if (!image.isNull())
        convertFromImage(toBits(image));
}

/*!
    Constructs a bitmap from \a pixmap: its dark, opaque pixels become color1 and the others color0. Qt 6 keeps it for
    code written for Qt 5; fromPixmap() is the newer name.
*/
QBitmap::QBitmap(const QPixmap &pixmap) {
    if (pixmap.isNull())
        return;
    if (dynamic_cast<const QBitmap *>(&pixmap))
        QPixmap::operator=(pixmap); // already bits
    else
        convertFromImage(toBits(pixmap.toImage()));
}

/*!
    Makes this bitmap a copy of \a pixmap converted to two colors, and returns a reference to it.
*/
QBitmap &QBitmap::operator=(const QPixmap &pixmap) {
    if (pixmap.isNull() || dynamic_cast<const QBitmap *>(&pixmap))
        QPixmap::operator=(pixmap);
    else
        convertFromImage(toBits(pixmap.toImage()));
    return *this;
}

/*!
    Destroys the bitmap.
*/
QBitmap::~QBitmap() = default;

/*!
    Returns the bitmap as a QVariant.
*/
QBitmap::operator QVariant() const { return QVariant::fromValue(*this); }

/*!
    Sets every pixel of the bitmap to color0.
*/
void QBitmap::clear() { fill(QColor::fromRgba(kColor0)); }

/*!
    Returns a bitmap made from \a image: its dark, opaque pixels become color1 and the others color0. \a flags change
    nothing.

    \sa fromPixmap(), fromData()
*/
QBitmap QBitmap::fromImage(const QImage &image, Qt::ImageConversionFlags flags) {
    Q_UNUSED(flags);
    QBitmap bitmap;
    if (!image.isNull())
        bitmap.convertFromImage(toBits(image));
    return bitmap;
}

/*!
    Returns a bitmap of \a size made from \a bits: each line starts at a new byte and has one bit for each pixel, 1
    for color1, in the order of \a monoFormat, QImage::Format_MonoLSB (the least significant bit first, as in XBM
    files) or QImage::Format_Mono.
*/
QBitmap QBitmap::fromData(const QSize &size, const uchar *bits, QImage::Format monoFormat) {
    QBitmap bitmap;
    if (!bits || size.isEmpty())
        return bitmap;
    const qsizetype bytesPerLine = (static_cast<qsizetype>(size.width()) + 7) / 8;
    const QImage image(bits, size.width(), size.height(), bytesPerLine,
                       monoFormat == QImage::Format_Mono ? QImage::Format_Mono : QImage::Format_MonoLSB);
    bitmap.convertFromImage(fromShownBits(image));
    return bitmap;
}

/*!
    \since 6.0

    Returns a bitmap made from \a pixmap: its dark, opaque pixels become color1 and the others color0.
*/
QBitmap QBitmap::fromPixmap(const QPixmap &pixmap) { return QBitmap(pixmap); }

/*!
    Returns a copy of the bitmap transformed by \a matrix. The corners that the transformation uncovers are color0.
*/
QBitmap QBitmap::transformed(const QTransform &matrix) const {
    if (isNull())
        return QBitmap();
    const QImage image = toImage().transformed(matrix);
    QImage out(image.size(), QImage::Format_RGB32);
    out.fill(kColor0);
    // The uncovered corners are transparent in the transformed image, and stay 0.
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (qAlpha(image.pixel(x, y)) >= 128 && qGray(image.pixel(x, y)) >= 128)
                out.setPixel(x, y, kColor1);
    QBitmap bitmap;
    bitmap.convertFromImage(out);
    return bitmap;
}
