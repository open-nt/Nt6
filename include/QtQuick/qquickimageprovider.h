// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qimage.h>
#include <QtGui/qpixmap.h>
#include <QtQml/qqmlimageproviderbase.h>

class QQuickWindow;
class QSGTexture;

class QQuickTextureFactory : public QObject {
    Q_OBJECT
public:
    QQuickTextureFactory();
    ~QQuickTextureFactory() override;

    virtual QSGTexture *createTexture(QQuickWindow *window) const = 0;
    virtual QSize textureSize() const = 0;
    virtual int textureByteCount() const = 0;
    virtual QImage image() const;

    static QQuickTextureFactory *textureFactoryForImage(const QImage &image);
};

class QQuickImageResponse : public QObject {
    Q_OBJECT
public:
    QQuickImageResponse();
    ~QQuickImageResponse() override;

    virtual QQuickTextureFactory *textureFactory() const = 0;
    virtual QString errorString() const;

public slots:
    virtual void cancel();

signals:
    /*!
        This signal is emitted when the response has its picture, or has failed and says why in errorString().
        It may be emitted from any thread.
    */
    void finished() { emitSignal(&QQuickImageResponse::finished); }
};

class QQuickImageProvider : public QQmlImageProviderBase {
    Q_OBJECT
public:
    explicit QQuickImageProvider(ImageType type, Flags flags = Flags());
    ~QQuickImageProvider() override;

    ImageType imageType() const override;
    Flags flags() const override;

    virtual QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize);
    virtual QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize);
    virtual QQuickTextureFactory *requestTexture(const QString &id, QSize *size, const QSize &requestedSize);

private:
    ImageType m_type;
    Flags m_flags;
};

class QQuickAsyncImageProvider : public QQuickImageProvider {
    Q_OBJECT
public:
    QQuickAsyncImageProvider();
    ~QQuickAsyncImageProvider() override;

    virtual QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) = 0;
};
