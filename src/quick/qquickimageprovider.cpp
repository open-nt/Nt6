// MIT License - see LICENSE
#include "qsgpainternode_p.h"

#include <QtCore/qdebug.h>
#include <QtQuick/qquickimageprovider.h>
#include <QtQuick/qquickwindow.h>

namespace {

// The factory of textureFactoryForImage(): it holds the image, and makes a texture of it.
class ImageTextureFactory : public QQuickTextureFactory {
public:
    explicit ImageTextureFactory(const QImage &image) : m_image(image) {}
    QSGTexture *createTexture(QQuickWindow *window) const override {
        if (window)
            return window->createTextureFromImage(m_image);
        return new QtQuickPrivate::PlainTexture(m_image, m_image.hasAlphaChannel());
    }
    QSize textureSize() const override { return m_image.size(); }
    int textureByteCount() const override { return static_cast<int>(m_image.sizeInBytes()); }
    QImage image() const override { return m_image; }

private:
    QImage m_image;
};

} // namespace

/*!
    \class QQuickTextureFactory
    \inmodule NtQuick
    \since 5.0
    \brief The QQuickTextureFactory class makes the texture of an image that an image provider delivers.

    A provider of the type QQmlImageProviderBase::Texture, and the responses of a QQuickAsyncImageProvider, return a
    texture factory instead of an image. textureFactoryForImage() makes one that holds a QImage, which suits most
    providers:

    \code
    QQuickTextureFactory *textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }
    \endcode

    \differences
    Nt draws an Image from the image() of the factory, so a factory must return its picture from image(); one whose
    image() returns a null image shows nothing. createTexture() is not called by Image.
    \enddifferences

    \sa QQuickImageProvider, QQuickImageResponse
*/

/*!
    Constructs a texture factory.
*/
QQuickTextureFactory::QQuickTextureFactory() = default;

/*!
    Destroys the texture factory.
*/
QQuickTextureFactory::~QQuickTextureFactory() = default;

/*!
    \fn QSGTexture *QQuickTextureFactory::createTexture(QQuickWindow *window) const

    Returns a new texture for \a window, which the caller owns.
*/

/*!
    \fn QSize QQuickTextureFactory::textureSize() const

    Returns the size of the texture, in pixels.
*/

/*!
    \fn int QQuickTextureFactory::textureByteCount() const

    Returns the number of bytes that the texture takes in memory.
*/

/*!
    Returns the picture of the texture as an image. The default implementation returns a null image.
*/
QImage QQuickTextureFactory::image() const { return QImage(); }

/*!
    Returns a new texture factory that holds \a image, or \c nullptr if \a image is null. The caller owns it.
*/
QQuickTextureFactory *QQuickTextureFactory::textureFactoryForImage(const QImage &image) {
    if (image.isNull())
        return nullptr;
    return new ImageTextureFactory(image);
}

/*!
    \class QQuickImageResponse
    \inmodule NtQuick
    \since 5.6
    \brief The QQuickImageResponse class delivers an image that a QQuickAsyncImageProvider loads in the background.

    Subclass it, start the work in the constructor or in QQuickAsyncImageProvider::requestImageResponse(), and emit
    finished() when the picture is there or the work failed. Then textureFactory() is asked for the picture, unless
    errorString() returns a message, which the Image prints as it changes to the Error status. The Image takes
    ownership of the texture factory, and deletes the response after finished().

    \code
    class ThumbnailResponse : public QQuickImageResponse {
    public:
        ThumbnailResponse(const QString &id, const QSize &size) {
            QThreadPool::globalInstance()->start([this, id, size] {
                m_image = makeThumbnail(id, size);
                emit finished();
            });
        }
        QQuickTextureFactory *textureFactory() const override {
            return QQuickTextureFactory::textureFactoryForImage(m_image);
        }
    private:
        QImage m_image;
    };
    \endcode

    \differences
    finished() must be emitted after requestImageResponse() has returned: an emission from inside it is missed.
    \enddifferences

    \sa QQuickAsyncImageProvider
*/

/*!
    Constructs a response.
*/
QQuickImageResponse::QQuickImageResponse() = default;

/*!
    Destroys the response.
*/
QQuickImageResponse::~QQuickImageResponse() = default;

/*!
    \fn QQuickTextureFactory *QQuickImageResponse::textureFactory() const

    Returns a new texture factory holding the picture, which the caller owns. It is called after finished(), and
    not at all when the response failed or was cancelled, so make the factory here.
*/

/*!
    Returns the reason why the response failed, or an empty string if it did not. The default implementation
    returns an empty string.
*/
QString QQuickImageResponse::errorString() const { return QString(); }

/*!
    Tells the response that its picture is no longer wanted, because the source of the Image changed or the Image is
    gone. Reimplement it to stop the work. The response must still emit finished(), after which it is deleted. The
    default implementation does nothing.
*/
void QQuickImageResponse::cancel() {}

/*!
    \class QQuickImageProvider
    \inmodule NtQuick
    \since 5.0
    \brief The QQuickImageProvider class gives Image items pictures made by C++ code.

    Add a provider to the engine with QQmlEngine::addImageProvider() under an id, and an Image whose source is
    \c{image://<id>/<image id>} asks it for the picture of \c{<image id>}: everything after the slash that follows
    the provider's id. The type given to the constructor decides which function is called: requestImage(),
    requestPixmap() or requestTexture(). The requested size passed to it is the \c sourceSize of the Image,
    invalid if that is not set; the provider sets the size argument to the size of the original picture.

    \code
    class ColorProvider : public QQuickImageProvider {
    public:
        ColorProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
        QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override {
            if (size)
                *size = QSize(100, 50);
            QImage image(requestedSize.isValid() ? requestedSize : QSize(100, 50), QImage::Format_ARGB32);
            image.fill(QColor(id));
            return image;
        }
    };

    engine.addImageProvider(QStringLiteral("colors"), new ColorProvider);
    \endcode

    \code
    Image { source: "image://colors/red" }
    \endcode

    Pictures are requested on the thread of the Image, unless the Image sets \c asynchronous or the provider has the
    flag QQmlImageProviderBase::ForceAsynchronousImageLoading: then requestImage() and requestTexture() run on a
    thread of QThreadPool::globalInstance() and must be thread-safe. requestPixmap() always runs on the thread of the
    Image.

    \differences
    Images from providers are not cached: every change of the source or of \c sourceSize asks the provider again.
    The picture is shown as the provider returns it, not scaled to the requested size. A provider must outlive the
    requests it is working on: removing it while a request runs on a thread is not safe.
    \enddifferences

    \sa QQuickAsyncImageProvider, QQmlEngine::addImageProvider()
*/

/*!
    Constructs a provider of pictures of the given \a type, loaded as \a flags say.
*/
QQuickImageProvider::QQuickImageProvider(ImageType type, Flags flags) : m_type(type), m_flags(flags) {}

/*!
    Destroys the provider.
*/
QQuickImageProvider::~QQuickImageProvider() = default;

/*!
    \reimp
*/
QQmlImageProviderBase::ImageType QQuickImageProvider::imageType() const { return m_type; }

/*!
    \reimp
*/
QQmlImageProviderBase::Flags QQuickImageProvider::flags() const { return m_flags; }

/*!
    Returns the picture of \a id, made at \a requestedSize if that is valid, and sets \a size to the size of the
    original picture. Reimplement it in a provider of the type QQmlImageProviderBase::Image. The default
    implementation warns and returns a null image.
*/
QImage QQuickImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    (void)id;
    (void)size;
    (void)requestedSize;
    if (m_type == Image)
        qWarning("QQuickImageProvider: the provider of images does not implement requestImage()");
    return QImage();
}

/*!
    Returns the picture of \a id as a pixmap, made at \a requestedSize if that is valid, and sets \a size to the size
    of the original picture. Reimplement it in a provider of the type QQmlImageProviderBase::Pixmap. The default
    implementation warns and returns a null pixmap.
*/
QPixmap QQuickImageProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) {
    (void)id;
    (void)size;
    (void)requestedSize;
    if (m_type == Pixmap)
        qWarning("QQuickImageProvider: the provider of pixmaps does not implement requestPixmap()");
    return QPixmap();
}

/*!
    Returns a new texture factory for the picture of \a id, made at \a requestedSize if that is valid, and sets
    \a size to the size of the original picture. The caller owns the factory. Reimplement it in a provider of the
    type QQmlImageProviderBase::Texture. The default implementation warns and returns \c nullptr.
*/
QQuickTextureFactory *QQuickImageProvider::requestTexture(const QString &id, QSize *size, const QSize &requestedSize) {
    (void)id;
    (void)size;
    (void)requestedSize;
    if (m_type == Texture)
        qWarning("QQuickImageProvider: the provider of textures does not implement requestTexture()");
    return nullptr;
}

/*!
    \class QQuickAsyncImageProvider
    \inmodule NtQuick
    \since 5.6
    \brief The QQuickAsyncImageProvider class gives Image items pictures that C++ code loads in the background.

    requestImageResponse() returns a QQuickImageResponse at once, and the Image shows the Loading status until the
    response emits QQuickImageResponse::finished(). When the source of the Image changes, or the Image is destroyed,
    before then, the response is cancelled.

    \code
    class ThumbnailProvider : public QQuickAsyncImageProvider {
    public:
        QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override {
            return new ThumbnailResponse(id, requestedSize);
        }
    };
    \endcode

    \differences
    requestImageResponse() is called on the thread of the Image, not on a thread of its own.
    \enddifferences

    \sa QQuickImageResponse, QQuickImageProvider
*/

/*!
    Constructs a provider of the type QQmlImageProviderBase::ImageResponse, with the flag
    QQmlImageProviderBase::ForceAsynchronousImageLoading.
*/
QQuickAsyncImageProvider::QQuickAsyncImageProvider()
    : QQuickImageProvider(ImageResponse, ForceAsynchronousImageLoading) {}

/*!
    Destroys the provider.
*/
QQuickAsyncImageProvider::~QQuickAsyncImageProvider() = default;

/*!
    \fn QQuickImageResponse *QQuickAsyncImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)

    Returns a new response that loads the picture of \a id, at \a requestedSize if that is valid. The Image takes
    ownership of the response.
*/

#include "moc_qquickimageprovider.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
