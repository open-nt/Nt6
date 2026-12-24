// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearrayview.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qpaintdevice.h>

class QBitmap;
class QIODevice;
class QImageReader;
class QRegion;
class QTransform;

class QVariant;

class QPixmap : public QPaintDevice {
public:
    operator QVariant() const;
    QPixmap();
    QPixmap(int width, int height);
    explicit QPixmap(const QSize &size);
    explicit QPixmap(const QString &fileName, const char *format = nullptr);
    QPixmap(const QPixmap &other);
    QPixmap(QPixmap &&other) noexcept;
    ~QPixmap() override;
    QPixmap &operator=(const QPixmap &other);
    QPixmap &operator=(QPixmap &&other) noexcept;
    void swap(QPixmap &other) noexcept { m_image.swap(other.m_image); }

    bool isNull() const { return m_image.isNull(); }
    QSize size() const { return m_image.size(); }
    QRect rect() const { return m_image.rect(); }
    bool hasAlphaChannel() const { return m_image.hasAlphaChannel(); }
    bool hasAlpha() const { return m_image.hasAlphaChannel(); }
    static int defaultDepth() { return 32; }
    void fill(const QColor &color = Qt::white);
    QPixmap copy(const QRect &rect = QRect()) const;
    QPixmap copy(int x, int y, int width, int height) const { return copy(QRect(x, y, width, height)); }
    QPixmap scaled(int width, int height, Qt::AspectRatioMode aspectMode = Qt::IgnoreAspectRatio,
                   Qt::TransformationMode mode = Qt::FastTransformation) const {
        return fromImage(m_image.scaled(width, height, aspectMode, mode));
    }
    QPixmap scaled(const QSize &size, Qt::AspectRatioMode aspectMode = Qt::IgnoreAspectRatio,
                   Qt::TransformationMode mode = Qt::FastTransformation) const {
        return fromImage(m_image.scaled(size, aspectMode, mode));
    }
    QPixmap scaledToWidth(int width, Qt::TransformationMode mode = Qt::FastTransformation) const {
        return fromImage(m_image.scaledToWidth(width, mode));
    }
    QPixmap scaledToHeight(int height, Qt::TransformationMode mode = Qt::FastTransformation) const {
        return fromImage(m_image.scaledToHeight(height, mode));
    }
    QImage toImage() const { return m_image; }
    QBitmap mask() const;
    void setMask(const QBitmap &mask);
    QBitmap createMaskFromColor(const QColor &maskColor, Qt::MaskMode mode = Qt::MaskInColor) const;
    QBitmap createHeuristicMask(bool clipTight = true) const;
    qint64 cacheKey() const { return m_image.cacheKey(); }
    void detach() { m_image.detach(); }
    bool isDetached() const { return m_image.isDetached(); }
    QPixmap transformed(const QTransform &transform, Qt::TransformationMode mode = Qt::FastTransformation) const;
    static QTransform trueMatrix(const QTransform &matrix, int width, int height);
    void scroll(int dx, int dy, const QRect &rect, QRegion *exposed = nullptr);
    void scroll(int dx, int dy, int x, int y, int width, int height, QRegion *exposed = nullptr) {
        scroll(dx, dy, QRect(x, y, width, height), exposed);
    }
    qreal devicePixelRatio() const { return m_image.devicePixelRatio(); }
    void setDevicePixelRatio(qreal scaleFactor) { m_image.setDevicePixelRatio(scaleFactor); }
    QSizeF deviceIndependentSize() const;
    static QPixmap fromImage(const QImage &image, Qt::ImageConversionFlags flags = Qt::AutoColor);
    static QPixmap fromImage(QImage &&image, Qt::ImageConversionFlags flags = Qt::AutoColor);
    static QPixmap fromImageReader(QImageReader *imageReader, Qt::ImageConversionFlags flags = Qt::AutoColor);
    bool convertFromImage(const QImage &image, Qt::ImageConversionFlags flags = Qt::AutoColor);
    bool load(const QString &fileName, const char *format = nullptr, Qt::ImageConversionFlags flags = Qt::AutoColor);
    bool loadFromData(const uchar *data, uint len, const char *format = nullptr,
                      Qt::ImageConversionFlags flags = Qt::AutoColor);
    bool loadFromData(QByteArrayView data, const char *format = nullptr,
                      Qt::ImageConversionFlags flags = Qt::AutoColor);
    bool save(const QString &fileName, const char *format = nullptr, int quality = -1) const;
    bool save(QIODevice *device, const char *format = nullptr, int quality = -1) const;

    QPaintEngine *paintEngine() const override;

protected:
    int metric(PaintDeviceMetric metric) const override;
    QPaintDevice *redirected(QPoint *offset) const override;

private:
    mutable QImage m_image;
};
