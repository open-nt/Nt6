// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qbytearrayview.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qcolor.h>
#include <QtGui/qpaintdevice.h>
#include <QtGui/qrgb.h>

#include <QtCore/qstringlist.h>

#include <memory>

class QIODevice;
class QTransform;

class QVariant;

class QImage : public QPaintDevice {
public:
    operator QVariant() const;
    enum Format {
        Format_Invalid = 0,
        Format_Mono = 1,
        Format_MonoLSB = 2,
        Format_RGB32 = 4,
        Format_ARGB32 = 5,
        Format_ARGB32_Premultiplied = 6,
        Format_RGB888 = 13,
        Format_RGBX8888 = 16,
        Format_RGBA8888 = 17,
        Format_RGBA8888_Premultiplied = 18,
        Format_Grayscale8 = 24
    };
    /*!
        \enum QImage::InvertMode

        This enum tells invertPixels() whether to invert the alpha channel too.

        \value InvertRgb Invert the red, green and blue; keep the alpha.
        \value InvertRgba Invert the alpha too.
    */
    enum InvertMode { InvertRgb, InvertRgba };

    QImage() noexcept;
    QImage(const QSize &size, Format format);
    QImage(int width, int height, Format format);
    QImage(uchar *data, int width, int height, Format format);
    QImage(uchar *data, int width, int height, qsizetype bytesPerLine, Format format);
    QImage(const uchar *data, int width, int height, Format format);
    QImage(const uchar *data, int width, int height, qsizetype bytesPerLine, Format format);
    explicit QImage(const QString &fileName, const char *format = nullptr);
    QImage(const QImage &other);
    QImage(QImage &&other) noexcept;
    ~QImage() override;
    QImage &operator=(const QImage &other);
    QImage &operator=(QImage &&other) noexcept;
    void swap(QImage &other) noexcept;

    bool isNull() const noexcept;
    Format format() const noexcept;
    QSize size() const noexcept { return QSize(width(), height()); }
    QRect rect() const noexcept { return QRect(0, 0, width(), height()); }
    qsizetype bytesPerLine() const noexcept;
    qsizetype sizeInBytes() const noexcept;
    bool hasAlphaChannel() const noexcept;
    bool isGrayscale() const;
    bool valid(int x, int y) const noexcept { return x >= 0 && y >= 0 && x < width() && y < height(); }
    bool valid(const QPoint &pt) const noexcept { return valid(pt.x(), pt.y()); }

    uchar *bits();
    const uchar *bits() const { return constBits(); }
    const uchar *constBits() const noexcept;
    uchar *scanLine(int y);
    const uchar *scanLine(int y) const { return constScanLine(y); }
    const uchar *constScanLine(int y) const noexcept;

    void fill(uint pixel);
    void fill(const QColor &color);
    void fill(Qt::GlobalColor color);
    QRgb pixel(int x, int y) const;
    QRgb pixel(const QPoint &pt) const { return pixel(pt.x(), pt.y()); }
    void setPixel(int x, int y, uint index_or_rgb);
    void setPixel(const QPoint &pt, uint index_or_rgb) { setPixel(pt.x(), pt.y(), index_or_rgb); }
    QColor pixelColor(int x, int y) const;
    QColor pixelColor(const QPoint &pt) const { return pixelColor(pt.x(), pt.y()); }
    void setPixelColor(int x, int y, const QColor &color);
    void setPixelColor(const QPoint &pt, const QColor &color) { setPixelColor(pt.x(), pt.y(), color); }

    bool load(const QString &fileName, const char *format = nullptr);
    bool load(QIODevice *device, const char *format = nullptr);
    bool loadFromData(const uchar *data, int len, const char *format = nullptr);
    bool loadFromData(QByteArrayView data, const char *format = nullptr);
    static QImage fromData(const uchar *data, int size, const char *format = nullptr);
    static QImage fromData(QByteArrayView data, const char *format = nullptr);
    bool save(const QString &fileName, const char *format = nullptr, int quality = -1) const;
    bool save(QIODevice *device, const char *format = nullptr, int quality = -1) const;

    QImage copy(const QRect &rect = QRect()) const;
    QImage copy(int x, int y, int w, int h) const { return copy(QRect(x, y, w, h)); }
    QImage convertToFormat(Format format) const;
    QImage convertToFormat(Format format, Qt::ImageConversionFlags flags) const;
    QImage convertedTo(Format format, Qt::ImageConversionFlags flags = Qt::AutoColor) const;
    void convertTo(Format format, Qt::ImageConversionFlags flags = Qt::AutoColor);
    bool reinterpretAsFormat(Format format);
    int bitPlaneCount() const noexcept;
    /*! Returns \c true if every pixel is a shade of gray; the same as isGrayscale(). */
    bool allGray() const { return isGrayscale(); }

    QImage mirrored(bool horizontally = false, bool vertically = true) const;
    void mirror(bool horizontally = false, bool vertically = true);
    QImage flipped(Qt::Orientations orient = Qt::Vertical) const;
    void flip(Qt::Orientations orient = Qt::Vertical);
    QImage rgbSwapped() const;
    void rgbSwap();
    void invertPixels(InvertMode mode = InvertRgb);
    QImage transformed(const QTransform &matrix, Qt::TransformationMode mode = Qt::FastTransformation) const;
    static QTransform trueMatrix(const QTransform &matrix, int width, int height);

    QImage createAlphaMask(Qt::ImageConversionFlags flags = Qt::AutoColor) const;
    QImage createHeuristicMask(bool clipTight = true) const;
    QImage createMaskFromColor(QRgb color, Qt::MaskMode mode = Qt::MaskInColor) const;

    QString text(const QString &key = QString()) const;
    void setText(const QString &key, const QString &value);
    QStringList textKeys() const;
    int dotsPerMeterX() const;
    int dotsPerMeterY() const;
    void setDotsPerMeterX(int x);
    void setDotsPerMeterY(int y);
    QPoint offset() const;
    void setOffset(const QPoint &offset);
    QSizeF deviceIndependentSize() const;
    QImage scaled(int width, int height, Qt::AspectRatioMode aspectMode = Qt::IgnoreAspectRatio,
                  Qt::TransformationMode mode = Qt::FastTransformation) const;
    QImage scaled(const QSize &size, Qt::AspectRatioMode aspectMode = Qt::IgnoreAspectRatio,
                  Qt::TransformationMode mode = Qt::FastTransformation) const;
    QImage scaledToWidth(int width, Qt::TransformationMode mode = Qt::FastTransformation) const;
    QImage scaledToHeight(int height, Qt::TransformationMode mode = Qt::FastTransformation) const;
    void detach();
    qreal devicePixelRatio() const;
    void setDevicePixelRatio(qreal ratio);
    bool isDetached() const noexcept;
    qint64 cacheKey() const;

    QPaintEngine *paintEngine() const override;

    bool operator==(const QImage &other) const;
    bool operator!=(const QImage &other) const { return !(*this == other); }

protected:
    int metric(PaintDeviceMetric metric) const override;

private:
    struct Data;
    std::shared_ptr<Data> d;
    mutable std::unique_ptr<QPaintEngine> m_engine;
};
