// MIT License - see LICENSE
#include "qquickimage_p.h"

#include "qquickitemgrabresult_p.h"
#include "qsgpainternode_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qfile.h>
#include <QtCore/qthreadpool.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlengine.h>

#include <algorithm>
#include <cmath>
#include <memory>

QQuickImage::QQuickImage(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

QQuickImage::~QQuickImage() { cancelPending(); }

QImage QQuickImage::load(const QUrl &url, const QSize &requestedSize, QString *error) {
    QString path;
    const QString scheme = url.scheme();
    QImage image;
    if (scheme == QLatin1String("data")) {
        // data:[<type>][;base64],<data>, as Canvas.toDataURL() and ImageCapture.preview make them.
        const QByteArray encoded = url.toEncoded();
        const qsizetype comma = encoded.indexOf(',');
        const QByteArray header = comma < 0 ? QByteArray() : encoded.mid(5, comma - 5);
        const QByteArray payload = comma < 0 ? QByteArray() : encoded.mid(comma + 1);
        const QByteArray bytes =
            header.endsWith(";base64") ? QByteArray::fromBase64(payload) : QByteArray::fromPercentEncoding(payload);
        if (comma < 0 || !image.loadFromData(bytes)) {
            if (error)
                *error = QStringLiteral("cannot read the image in a data URL");
            return QImage();
        }
    } else if (scheme.isEmpty()) {
        path = url.path();
    } else if (scheme == QLatin1String("file")) {
        path = url.toLocalFile();
    } else if (scheme == QLatin1String("qrc")) {
        path = QLatin1Char(':') + url.path();
    } else if (scheme == QLatin1String("itemgrabber")) {
        image = QtQuickPrivate::grabbedImage(url);
        if (image.isNull()) {
            if (error)
                *error = QStringLiteral("no grab result has the URL \"%1\"").arg(url.toString());
            return QImage();
        }
    } else if (scheme == QLatin1String("image")) {
        if (error)
            *error = QStringLiteral("cannot read \"%1\": image providers serve only Image items").arg(url.toString());
        return QImage();
    }
    if (image.isNull() && path.isEmpty()) {
        if (error)
            *error = QStringLiteral("cannot read \"%1\": only files, resources and data URLs are supported")
                         .arg(url.toString());
        return QImage();
    }
    if (image.isNull() && !image.load(path)) {
        if (error)
            *error = QStringLiteral("cannot open \"%1\"").arg(url.toString());
        return QImage();
    }
    if (requestedSize.width() > 0 || requestedSize.height() > 0) {
        QSize target = requestedSize;
        if (target.width() <= 0)
            target.setWidth(qRound(qreal(image.width()) * target.height() / std::max(1, image.height())));
        else if (target.height() <= 0)
            target.setHeight(qRound(qreal(image.height()) * target.width() / std::max(1, image.width())));
        else
            target = image.size().scaled(target, Qt::KeepAspectRatio);
        if (target.isValid() && target != image.size())
            image = image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

void QQuickImage::setSource(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged(m_source);
    if (isComponentComplete())
        reload();
}

void QQuickImage::setFillMode(FillMode mode) {
    if (m_fillMode == mode)
        return;
    m_fillMode = mode;
    updatePaintedGeometry();
    update();
    emit fillModeChanged();
}

QSize QQuickImage::sourceSize() const {
    if (m_sourceSize.isValid())
        return m_sourceSize;
    return m_reportedSize.isValid() ? m_reportedSize : m_image.size();
}

void QQuickImage::setSourceSize(const QSize &size) {
    if (m_sourceSize == size)
        return;
    m_sourceSize = size;
    emit sourceSizeChanged();
    if (isComponentComplete())
        reload();
}

void QQuickImage::resetSourceSize() { setSourceSize(QSize()); }

void QQuickImage::setHorizontalAlignment(HAlignment alignment) {
    if (m_hAlign == alignment)
        return;
    m_hAlign = alignment;
    update();
    emit horizontalAlignmentChanged(alignment);
}

void QQuickImage::setVerticalAlignment(VAlignment alignment) {
    if (m_vAlign == alignment)
        return;
    m_vAlign = alignment;
    update();
    emit verticalAlignmentChanged(alignment);
}

void QQuickImage::setAsynchronous(bool asynchronous) {
    if (m_async == asynchronous)
        return;
    m_async = asynchronous;
    emit asynchronousChanged();
}

void QQuickImage::setCache(bool cache) {
    if (m_cache == cache)
        return;
    m_cache = cache;
    emit cacheChanged();
}

void QQuickImage::setMirror(bool mirror) {
    if (m_mirror == mirror)
        return;
    m_mirror = mirror;
    update();
    emit mirrorChanged();
}

void QQuickImage::setMipmap(bool mipmap) {
    if (m_mipmap == mipmap)
        return;
    m_mipmap = mipmap;
    emit mipmapChanged(mipmap);
}

void QQuickImage::componentComplete() {
    QQuickItem::componentComplete();
    reload();
}

void QQuickImage::setStatus(Status status) {
    if (m_status == status)
        return;
    const qreal oldProgress = progress();
    m_status = status;
    emit statusChanged(status);
    if (!qFuzzyCompare(oldProgress + 1, progress() + 1))
        emit progressChanged(progress());
}

void QQuickImage::reload() {
    cancelPending();
    if (m_source.scheme() == QLatin1String("image")) {
        requestFromProvider();
        return;
    }
    QString error;
    const QImage image = m_source.isEmpty() ? QImage() : load(m_source, m_sourceSize, &error);
    finishLoad(image, error);
}

void QQuickImage::finishLoad(const QImage &image, const QString &error, const QSize &reportedSize) {
    const QSize oldSize = sourceSize();
    m_image = image;
    m_reportedSize = image.isNull() ? QSize() : reportedSize;
    if (m_source.isEmpty()) {
        setImplicitSize(0, 0);
        setStatus(Null);
    } else if (m_image.isNull()) {
        qWarning().noquote() << "Image:" << error;
        setImplicitSize(0, 0);
        setStatus(Error);
    } else {
        setImplicitSize(m_image.width(), m_image.height());
        setStatus(Ready);
    }
    if (sourceSize() != oldSize)
        emit sourceSizeChanged();
    updatePaintedGeometry();
    update();
}

void QQuickImage::cancelPending() {
    ++m_loadSerial;
    if (QQuickImageResponse *response = m_response) {
        m_response = nullptr;
        QObject::disconnect(response, nullptr, this, nullptr);
        // A cancelled response still emits finished(), and is deleted then.
        connect(response, &QQuickImageResponse::finished, response, &QObject::deleteLater);
        response->cancel();
    }
}

namespace {

// What an image provider of the type Image, Pixmap or Texture returns for `id`, or a null image.
QImage requestImage(QQuickImageProvider *provider, const QString &id, const QSize &requestedSize, QSize *size) {
    switch (provider->imageType()) {
    case QQmlImageProviderBase::Image:
        return provider->requestImage(id, size, requestedSize);
    case QQmlImageProviderBase::Pixmap:
        return provider->requestPixmap(id, size, requestedSize).toImage();
    case QQmlImageProviderBase::Texture: {
        const std::unique_ptr<QQuickTextureFactory> factory(provider->requestTexture(id, size, requestedSize));
        return factory ? factory->image() : QImage();
    }
    case QQmlImageProviderBase::Invalid:
    case QQmlImageProviderBase::ImageResponse:
        break;
    }
    return QImage();
}

// A request that runs on a thread of the global pool, and is answered on the thread of the application.
struct ThreadedRequest {
    QPointer<QQuickImage> item; // read on the thread of the application only
    quint64 serial = 0;
    QImage image;
    QSize size;
};

} // namespace

void QQuickImage::requestFromProvider() {
    // image://<provider>/<id>: everything after the provider and its slash is the id of the image.
    const QString url = m_source.toString();
    const QString rest = url.mid(8);
    const qsizetype slash = rest.indexOf(QLatin1Char('/'));
    const QString providerId = slash < 0 ? rest : rest.left(slash);
    const QString id = slash < 0 ? QString() : rest.mid(slash + 1);
    const QString failed = QStringLiteral("failed to get image from provider: %1").arg(url);

    QQmlEngine *engine = qmlEngine(this);
    QQmlImageProviderBase *base = engine ? engine->imageProvider(providerId) : nullptr;
    auto *provider = qobject_cast<QQuickImageProvider *>(base);
    if (!provider) {
        finishLoad(QImage(), QStringLiteral("invalid image provider: %1").arg(url));
        return;
    }
    const QSize requested = m_sourceSize;
    const quint64 serial = m_loadSerial;

    if (provider->imageType() == QQmlImageProviderBase::ImageResponse) {
        auto *asyncProvider = qobject_cast<QQuickAsyncImageProvider *>(provider);
        QQuickImageResponse *response = asyncProvider ? asyncProvider->requestImageResponse(id, requested) : nullptr;
        if (!response) {
            finishLoad(QImage(), failed);
            return;
        }
        m_response = response;
        setStatus(Loading);
        connect(response, &QQuickImageResponse::finished, this, [this, response, serial, failed] {
            if (serial != m_loadSerial || m_response != response)
                return;
            m_response = nullptr;
            QString error = response->errorString();
            QImage image;
            if (error.isEmpty()) {
                const std::unique_ptr<QQuickTextureFactory> factory(response->textureFactory());
                if (factory)
                    image = factory->image();
                if (image.isNull())
                    error = failed;
            }
            response->deleteLater();
            finishLoad(image, error, image.size());
        });
        return;
    }

    const bool threaded = provider->imageType() != QQmlImageProviderBase::Pixmap &&
                          (m_async || provider->flags().testFlag(QQmlImageProviderBase::ForceAsynchronousImageLoading));
    if (!threaded || !QCoreApplication::instance()) {
        QSize size;
        const QImage image = requestImage(provider, id, requested, &size);
        finishLoad(image, failed, size);
        return;
    }
    setStatus(Loading);
    auto request = std::make_shared<ThreadedRequest>();
    request->item = this;
    request->serial = serial;
    QThreadPool::globalInstance()->start([request, provider, id, requested, failed]() mutable {
        request->image = requestImage(provider, id, requested, &request->size);
        // The answer holds the last reference, so that the request ends on the thread of the application.
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [request = std::move(request), failed] {
                QQuickImage *item = request->item;
                if (item && item->m_loadSerial == request->serial)
                    item->finishLoad(request->image, failed, request->size);
            },
            Qt::QueuedConnection);
    });
}

void QQuickImage::setCurrentImage(const QImage &image) {
    const QSize oldSize = m_image.size();
    m_image = image;
    if (image.size() != oldSize) {
        setImplicitSize(image.width(), image.height());
        updatePaintedGeometry();
    }
    update();
}

void QQuickImage::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    updatePaintedGeometry();
}

void QQuickImage::updatePaintedGeometry() {
    QSizeF painted;
    const QSizeF image(m_image.size());
    if (!m_image.isNull()) {
        switch (m_fillMode) {
        case PreserveAspectFit:
            painted = image.scaled(QSizeF(width(), height()), Qt::KeepAspectRatio);
            if (width() <= 0 && height() <= 0)
                painted = image;
            break;
        case PreserveAspectCrop:
        case Stretch:
        case Tile:
        case TileVertically:
        case TileHorizontally:
            painted = QSizeF(width(), height());
            break;
        case Pad:
            painted = image;
            break;
        }
    }
    if (painted != m_painted) {
        m_painted = painted;
        emit paintedGeometryChanged();
    }
}

QSGNode *QQuickImage::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    if (m_image.isNull() || width() <= 0 || height() <= 0) {
        delete oldNode;
        return nullptr;
    }
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    const QRectF bounds(0, 0, width(), height());
    const QImage image = m_image;
    const bool mirrored = m_mirror;
    const QSizeF imageSize(image.size());
    const FillMode mode = m_fillMode;
    const bool smoothScale = smooth();
    auto align = [this, bounds](const QSizeF &size) {
        qreal x = 0;
        qreal y = 0;
        if (m_hAlign == AlignHCenter)
            x = (bounds.width() - size.width()) / 2;
        else if (m_hAlign == AlignRight)
            x = bounds.width() - size.width();
        if (m_vAlign == AlignVCenter)
            y = (bounds.height() - size.height()) / 2;
        else if (m_vAlign == AlignBottom)
            y = bounds.height() - size.height();
        return QPointF(x, y);
    };
    QRectF target = bounds;
    QRectF source(QPointF(0, 0), imageSize);
    switch (mode) {
    case Stretch:
    case Tile:
    case TileVertically:
    case TileHorizontally:
        break;
    case PreserveAspectFit: {
        const QSizeF fitted = imageSize.scaled(bounds.size(), Qt::KeepAspectRatio);
        target = QRectF(align(fitted), fitted);
        break;
    }
    case PreserveAspectCrop: {
        const QSizeF cropped = bounds.size().scaled(imageSize, Qt::KeepAspectRatio);
        qreal sx = (imageSize.width() - cropped.width()) / 2;
        qreal sy = (imageSize.height() - cropped.height()) / 2;
        if (m_hAlign == AlignLeft)
            sx = 0;
        else if (m_hAlign == AlignRight)
            sx = imageSize.width() - cropped.width();
        if (m_vAlign == AlignTop)
            sy = 0;
        else if (m_vAlign == AlignBottom)
            sy = imageSize.height() - cropped.height();
        source = QRectF(QPointF(sx, sy), cropped);
        break;
    }
    case Pad:
        target = QRectF(align(imageSize), imageSize);
        break;
    }
    node->setFunction([image, imageSize, mode, target, source, bounds, smoothScale, mirrored](QPainter *p) {
        p->setRenderHint(QPainter::SmoothPixmapTransform, smoothScale);
        if (mirrored) {
            p->translate(bounds.width(), 0);
            p->scale(-1, 1);
        }
        if (mode == Tile || mode == TileVertically || mode == TileHorizontally) {
            const qreal tileWidth = mode == TileVertically ? bounds.width() : imageSize.width();
            const qreal tileHeight = mode == TileHorizontally ? bounds.height() : imageSize.height();
            if (tileWidth <= 0 || tileHeight <= 0)
                return;
            p->save();
            p->setClipRect(bounds);
            const int rows = static_cast<int>(std::ceil(bounds.height() / tileHeight));
            const int columns = static_cast<int>(std::ceil(bounds.width() / tileWidth));
            for (int row = 0; row < rows; ++row) {
                for (int column = 0; column < columns; ++column) {
                    const QRectF tile(tileWidth * column, tileHeight * row, tileWidth, tileHeight);
                    p->drawImage(tile, image, QRectF(QPointF(0, 0), imageSize));
                }
            }
            p->restore();
            return;
        }
        if (mode == Pad) {
            p->save();
            p->setClipRect(bounds);
            p->drawImage(target, image, source);
            p->restore();
            return;
        }
        p->drawImage(target, image, source);
    });
    // Every fill mode draws inside the item: Pad and the tiles clip to it.
    node->setPaintBounds(bounds);
    return node;
}

#include "moc_qquickimage_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
