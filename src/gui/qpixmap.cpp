// MIT License - see LICENSE
#include <QtGui/qpixmap.h>

#include <QtGui/qbitmap.h>

#include <QtCore/qvariant.h>
#include <QtGui/qimagereader.h>
#include <QtGui/qpaintengine.h>
#include <QtGui/qpainter.h>
#include <QtGui/qregion.h>
#include <QtGui/qtransform.h>

#include <QtCore/qiodevice.h>

#include <cstring>
#include <utility>

/*!
    \class QPixmap
    \brief The QPixmap class is an image to paint and to show, such as a splash screen or a picture in a label.

    A pixmap is a picture with an alpha channel that a QPainter paints on and that widgets show:

    \code
    QPixmap picture(200, 100);
    picture.fill(Qt::white);
    QPainter painter(&picture);
    painter.drawText(picture.rect(), Qt::AlignCenter, "Nt");
    painter.end();
    label->setPixmap(picture);
    \endcode

    Pixmaps share their data: copying one is cheap, and it is copied when one of the copies is painted on.

    \differences
    A pixmap is a QImage in memory, not a resource of the window system. Files load and save through QImage, in the
    formats QImage::load() lists, and the format is found from the contents of the file. There is no
    \c transformed(), \c mask(), \c QPixmapCache or device pixel ratio.
    \enddifferences

    \sa QImage, QPainter
*/

/*!
    \fn QPixmap QPixmap::scaled(int width, int height, Qt::AspectRatioMode aspectMode, Qt::TransformationMode mode) const

    Returns a copy of the pixmap scaled to \a width by \a height pixels with \a aspectMode and \a mode; see
    QImage::scaled().
*/

/*!
    \fn QPixmap QPixmap::scaled(const QSize &size, Qt::AspectRatioMode aspectMode, Qt::TransformationMode mode) const
    \overload

    Returns a copy of the pixmap scaled to \a size with \a aspectMode and \a mode.
*/

/*!
    \fn QPixmap QPixmap::scaledToWidth(int width, Qt::TransformationMode mode) const

    Returns a copy of the pixmap scaled to \a width pixels wide, keeping its proportions, with \a mode.
*/

/*!
    \fn QPixmap QPixmap::scaledToHeight(int height, Qt::TransformationMode mode) const

    Returns a copy of the pixmap scaled to \a height pixels high, keeping its proportions, with \a mode.
*/

/*!
    Constructs a null pixmap.

    \sa isNull()
*/
QPixmap::QPixmap() = default;

/*!
    Constructs a pixmap of \a width by \a height pixels. Its contents are transparent until it is filled or painted
    on.
*/
QPixmap::QPixmap(int width, int height) : QPixmap(QSize(width, height)) {}

/*!
    Constructs a pixmap of the given \a size, transparent.
*/
QPixmap::QPixmap(const QSize &size) {
    if (size.width() > 0 && size.height() > 0) {
        m_image = QImage(size, QImage::Format_ARGB32_Premultiplied);
        m_image.fill(Qt::transparent);
    }
}

/*!
    Constructs a pixmap from the image file \a fileName. The pixmap is null if the file cannot be loaded. The
    \a format is ignored, as in QImage::load().

    \sa load()
*/
QPixmap::QPixmap(const QString &fileName, const char *format) { load(fileName, format); }

/*!
    Constructs a pixmap that shares the data of \a other.
*/
QPixmap::QPixmap(const QPixmap &other) : QPaintDevice(), m_image(other.m_image) {}

/*!
    Constructs a pixmap that takes the data of \a other.
*/
QPixmap::QPixmap(QPixmap &&other) noexcept : QPaintDevice(), m_image(std::move(other.m_image)) {}

/*!
    Destroys the pixmap.
*/
QPixmap::~QPixmap() = default;

/*!
    Makes the pixmap share the data of \a other and returns it.
*/
QPixmap &QPixmap::operator=(const QPixmap &other) {
    m_image = other.m_image;
    return *this;
}

/*!
    Makes the pixmap take the data of \a other and returns it.
*/
QPixmap &QPixmap::operator=(QPixmap &&other) noexcept {
    m_image = std::move(other.m_image);
    return *this;
}

/*!
    \fn void QPixmap::swap(QPixmap &other)

    Swaps the pixmap with \a other.
*/

/*!
    \fn bool QPixmap::isNull() const

    Returns \c true if the pixmap has no pixels.
*/

/*!
    \fn QSize QPixmap::size() const

    Returns the size of the pixmap.
*/

/*!
    \fn QRect QPixmap::rect() const

    Returns the rectangle of the pixmap, at the origin.
*/

/*!
    \fn bool QPixmap::hasAlphaChannel() const

    Returns \c true if the pixmap has an alpha channel; pixmaps made by Nt do.
*/

/*!
    Fills the pixmap with \a color.
*/
void QPixmap::fill(const QColor &color) {
    if (!m_image.isNull())
        m_image.fill(color);
}

/*!
    Returns a copy of the part \a rect of the pixmap, or of all of it if \a rect is empty.
*/
QPixmap QPixmap::copy(const QRect &rect) const { return fromImage(m_image.copy(rect)); }

/*!
    \fn QImage QPixmap::toImage() const

    Returns the pixmap as an image.

    \sa fromImage()
*/

/*!
    \fn qint64 QPixmap::cacheKey() const

    Returns a number that identifies the contents of the pixmap: the QImage::cacheKey() of its pixels.

    Copies share the key until one of them is drawn on or filled, which changes it. A null pixmap returns 0.
*/

/*!
    \fn void QPixmap::detach()

    Gives the pixmap its own copy of the pixels, if it shares them with another pixmap or image.

    \sa isDetached()
*/

/*!
    \fn bool QPixmap::isDetached() const

    Returns \c true if the pixmap shares its pixels with no other pixmap or image.

    \sa detach()
*/

/*!
    \fn bool QPixmap::hasAlpha() const

    Returns \c true if the pixmap has an alpha channel: the same as hasAlphaChannel().
*/

/*!
    \fn int QPixmap::defaultDepth()

    Returns the depth of a new pixmap in bits: always 32.
*/

/*!
    Returns the pixmap transformed by \a transform, in a pixmap just large enough to hold the result. The
    translation of \a transform is ignored: the matrix used is trueMatrix(). Pixels the result does not cover are
    transparent. With \a mode Qt::SmoothTransformation the pixels are filtered.

    Returns a null pixmap for a null pixmap, and where the result has no area.

    \sa trueMatrix(), scaled()
*/
QPixmap QPixmap::transformed(const QTransform &transform, Qt::TransformationMode mode) const {
    if (m_image.isNull())
        return QPixmap();
    const QRect bounds = transform.mapRect(m_image.rect());
    if (bounds.width() <= 0 || bounds.height() <= 0)
        return QPixmap();
    QImage source = m_image;
    if (source.devicePixelRatio() != 1.0)
        source.setDevicePixelRatio(1.0); // pixel for pixel
    QImage out(bounds.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    {
        QPainter painter(&out);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, mode == Qt::SmoothTransformation);
        painter.setTransform(trueMatrix(transform, m_image.width(), m_image.height()));
        painter.drawImage(QPointF(0, 0), source);
    }
    out.setDevicePixelRatio(m_image.devicePixelRatio());
    return fromImage(std::move(out));
}

/*!
    Returns the matrix transformed() uses for a pixmap of \a width by \a height pixels and \a matrix: \a matrix
    followed by the translation that puts the top left corner of the transformed rectangle's bounds at (0, 0).

    \sa transformed()
*/
QTransform QPixmap::trueMatrix(const QTransform &matrix, int width, int height) {
    const QRect bounds = matrix.mapRect(QRect(0, 0, width, height));
    return matrix * QTransform::fromTranslate(-bounds.x(), -bounds.y());
}

/*!
    \fn void QPixmap::scroll(int dx, int dy, int x, int y, int width, int height, QRegion *exposed)
    \overload

    Moves the pixels of the rectangle at (\a x, \a y) of \a width by \a height pixels by (\a dx, \a dy), and sets
    \a exposed, if given, to the part that nothing moved onto.
*/

/*!
    Moves the pixels of \a rect by (\a dx, \a dy), in pixels. Pixels moved out of \a rect are lost, and the
    pixels nothing moved onto keep what they held; \a exposed, if given, is set to that part of \a rect.
*/
void QPixmap::scroll(int dx, int dy, const QRect &rect, QRegion *exposed) {
    const QRect area = rect.intersected(m_image.rect());
    if (m_image.isNull() || area.isEmpty() || (dx == 0 && dy == 0)) {
        if (exposed)
            *exposed = QRegion();
        return;
    }
    const QRect dest = area.translated(dx, dy).intersected(area);
    if (!dest.isEmpty()) {
        const QImage moved = m_image.copy(dest.translated(-dx, -dy));
        const int bytesPerPixel = m_image.depth() / 8;
        for (int y = 0; y < dest.height(); ++y)
            std::memcpy(m_image.scanLine(dest.y() + y) + dest.x() * bytesPerPixel, moved.constScanLine(y),
                        static_cast<size_t>(dest.width()) * static_cast<size_t>(bytesPerPixel));
    }
    if (exposed)
        *exposed = dest.isEmpty() ? QRegion(area) : QRegion(area).subtracted(QRegion(dest));
}

/*!
    Returns a pixmap with the pixels of \a image. Nt keeps the colors as they are, so \a flags change nothing.

    \sa toImage()
*/
QPixmap QPixmap::fromImage(const QImage &image, Qt::ImageConversionFlags flags) {
    Q_UNUSED(flags);
    QPixmap pixmap;
    if (!image.isNull())
        pixmap.m_image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    return pixmap;
}

/*!
    \overload

    Takes the pixels of \a image without copying them where its format is already the pixmap's. \a flags change
    nothing.
*/
QPixmap QPixmap::fromImage(QImage &&image, Qt::ImageConversionFlags flags) {
    Q_UNUSED(flags);
    QPixmap pixmap;
    if (image.isNull())
        return pixmap;
    if (image.format() == QImage::Format_ARGB32_Premultiplied)
        pixmap.m_image = std::move(image);
    else
        pixmap.m_image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    return pixmap;
}

/*!
    Returns a pixmap of the image \a imageReader reads next, or a null pixmap if it reads none or is \c nullptr.
    \a flags change nothing.

    \sa fromImage()
*/
QPixmap QPixmap::fromImageReader(QImageReader *imageReader, Qt::ImageConversionFlags flags) {
    return imageReader ? fromImage(imageReader->read(), flags) : QPixmap();
}

/*!
    Replaces the pixmap with the pixels of \a image and returns \c true, or makes it null and returns \c false
    if \a image is null. \a flags change nothing.

    \sa fromImage()
*/
bool QPixmap::convertFromImage(const QImage &image, Qt::ImageConversionFlags flags) {
    *this = fromImage(image, flags);
    return !isNull();
}

/*!
    Loads the image file \a fileName and returns \c true if it succeeded; otherwise returns \c false and leaves the
    pixmap null. The \a format names the format of a file without a signature, as in QImage::load(). \a flags
    change nothing.

    \sa QImage::load(), save()
*/
bool QPixmap::load(const QString &fileName, const char *format, Qt::ImageConversionFlags flags) {
    Q_UNUSED(flags);
    QImage image;
    if (!image.load(fileName, format)) {
        m_image = QImage();
        return false;
    }
    *this = fromImage(image);
    return true;
}

/*!
    Loads the pixmap from the \a len bytes at \a data and returns \c true if it succeeded. The \a format names the
    format of data without a signature. \a flags change nothing.

    \sa QImage::loadFromData()
*/
bool QPixmap::loadFromData(const uchar *data, uint len, const char *format, Qt::ImageConversionFlags flags) {
    return loadFromData(QByteArrayView(reinterpret_cast<const char *>(data), static_cast<qsizetype>(len)), format,
                        flags);
}

/*!
    \overload

    Loads the pixmap from \a data in \a format; \a flags change nothing.
*/
bool QPixmap::loadFromData(QByteArrayView data, const char *format, Qt::ImageConversionFlags flags) {
    Q_UNUSED(flags);
    QImage image;
    if (!image.loadFromData(data, format)) {
        m_image = QImage();
        return false;
    }
    *this = fromImage(image);
    return true;
}

/*!
    Saves the pixmap to the file \a fileName and returns \c true if it succeeded. See QImage::save() for the
    \a format and the \a quality.
*/
bool QPixmap::save(const QString &fileName, const char *format, int quality) const {
    return m_image.save(fileName, format, quality);
}

/*!
    \overload

    Writes the pixmap to \a device, which must be open for writing.
*/
bool QPixmap::save(QIODevice *device, const char *format, int quality) const {
    return m_image.save(device, format, quality);
}

/*!
    \reimp
*/
QPaintEngine *QPixmap::paintEngine() const { return m_image.paintEngine(); }

/*!
    \fn qreal QPixmap::devicePixelRatio() const
    \since 6.0

    Returns the number of image pixels per device-independent pixel, as setDevicePixelRatio() set it: 1 unless it
    was set. Unlike QPaintDevice::devicePixelRatio(), it is the value that was set, not rounded.

    \sa setDevicePixelRatio()
*/

/*!
    \fn void QPixmap::setDevicePixelRatio(qreal scaleFactor)
    \since 6.0

    Sets the number of image pixels per device-independent pixel to \a scaleFactor. A painter draws a pixmap
    of ratio 2 at half its size in pixels, and a QLabel shows it so.

    \sa deviceIndependentSize()
*/

/*!
    \since 6.0

    Returns the size of the pixmap in device-independent pixels: its size divided by its device pixel ratio.
*/
QSizeF QPixmap::deviceIndependentSize() const {
    const qreal ratio = m_image.devicePixelRatio() > 0 ? m_image.devicePixelRatio() : 1.0;
    return QSizeF(m_image.width() / ratio, m_image.height() / ratio);
}

/*!
    \reimp
*/
int QPixmap::metric(PaintDeviceMetric metric) const {
    switch (metric) {
    case PdmWidth:
        return m_image.width();
    case PdmHeight:
        return m_image.height();
    case PdmDepth:
        return m_image.isNull() ? 0 : 32;
    case PdmDevicePixelRatio:
        return static_cast<int>(m_image.devicePixelRatio());
    case PdmDevicePixelRatioScaled:
        return qRound(m_image.devicePixelRatio() * 65536.0);
    default:
        return QPaintDevice::metric(metric);
    }
}

/*!
    \reimp

    A painter paints on the image of the pixmap, which is detached from the copies first.
*/
QPaintDevice *QPixmap::redirected(QPoint *offset) const {
    (void)offset;
    if (m_image.isNull())
        return nullptr;
    m_image.detach();
    return &m_image;
}

/*!
    \fn QPixmap QPixmap::copy(int x, int y, int width, int height) const
    \overload
    \since 6.0

    Returns a copy of the rectangle at \a x, \a y of \a width by \a height.
*/

/*!
    Returns the mask of the pixmap: a bitmap that is color1 where the pixmap is at least half opaque and color0
    elsewhere, or a null bitmap if the pixmap has no alpha channel.

    \sa setMask(), QBitmap
*/
QBitmap QPixmap::mask() const {
    if (m_image.isNull())
        return QBitmap();
    // Pixmaps keep an alpha channel; one with no transparent pixel has no mask, as in Qt.
    bool transparent = false;
    for (int y = 0; y < m_image.height() && !transparent; ++y)
        for (int x = 0; x < m_image.width() && !transparent; ++x)
            transparent = qAlpha(m_image.pixel(x, y)) < 255;
    if (!transparent)
        return QBitmap();
    return QBitmap::fromImage(m_image.createAlphaMask());
}

/*!
    Makes the pixels of the pixmap transparent where \a mask is color0, and keeps the others. A null mask makes the
    whole pixmap opaque. A mask of another size than the pixmap is ignored.

    \sa mask()
*/
void QPixmap::setMask(const QBitmap &mask) {
    if (m_image.isNull())
        return;
    if (mask.isNull()) {
        for (int y = 0; y < m_image.height(); ++y)
            for (int x = 0; x < m_image.width(); ++x)
                m_image.setPixel(x, y, m_image.pixel(x, y) | 0xff000000u);
        return;
    }
    if (mask.size() != size())
        return;
    const QImage bits = mask.toImage();
    m_image.detach();
    for (int y = 0; y < m_image.height(); ++y) {
        uint *row = reinterpret_cast<uint *>(m_image.scanLine(y));
        for (int x = 0; x < m_image.width(); ++x) {
            const QRgb bit = bits.pixel(x, y); // Qt::color1, white, is a 1
            if (qAlpha(bit) < 128 || qGray(bit) < 128)
                row[x] = 0; // premultiplied transparent
        }
    }
}

/*!
    Returns a bitmap that is color1 where the pixmap has the color \a maskColor and color0 elsewhere if \a mode is
    Qt::MaskInColor, and the other way round if it is Qt::MaskOutColor.

    \sa QImage::createMaskFromColor()
*/
QBitmap QPixmap::createMaskFromColor(const QColor &maskColor, Qt::MaskMode mode) const {
    return QBitmap::fromImage(m_image.createMaskFromColor(maskColor.rgba(), mode));
}

/*!
    Returns a bitmap that guesses the background of the pixmap, as QImage::createHeuristicMask() does with
    \a clipTight.
*/
QBitmap QPixmap::createHeuristicMask(bool clipTight) const {
    return QBitmap::fromImage(m_image.createHeuristicMask(clipTight));
}

/*!
    \since 6.0

    Returns the pixmap as a QVariant, so that it can be given where a QVariant is taken, as in
    \c{item->setData(Qt::UserRole, value)}.
*/
QPixmap::operator QVariant() const { return QVariant::fromValue(*this); }
