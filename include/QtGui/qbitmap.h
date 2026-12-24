// MIT License - see LICENSE
#pragma once

#include <QtGui/qpixmap.h>

class QVariant;

class QBitmap : public QPixmap {
public:
    QBitmap();
    QBitmap(int width, int height);
    explicit QBitmap(const QSize &size);
    explicit QBitmap(const QString &fileName, const char *format = nullptr);
    QBitmap(const QPixmap &pixmap);
    QBitmap &operator=(const QPixmap &pixmap);
    ~QBitmap() override;

    operator QVariant() const;

    /*! Swaps this bitmap with \a other. */
    void swap(QBitmap &other) noexcept { QPixmap::swap(other); }
    void clear();

    static QBitmap fromImage(const QImage &image, Qt::ImageConversionFlags flags = Qt::AutoColor);
    static QBitmap fromData(const QSize &size, const uchar *bits, QImage::Format monoFormat = QImage::Format_MonoLSB);
    static QBitmap fromPixmap(const QPixmap &pixmap);
    QBitmap transformed(const QTransform &matrix) const;
};
