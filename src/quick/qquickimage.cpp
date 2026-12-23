// MIT License - see LICENSE
#include "qquickimage_p.h"

#include "qsgpainternode_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qfile.h>

#include <algorithm>
#include <cmath>

QQuickImage::QQuickImage(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

QQuickImage::~QQuickImage() = default;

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

QSize QQuickImage::sourceSize() const { return m_sourceSize.isValid() ? m_sourceSize : m_image.size(); }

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
    const QSize oldSize = sourceSize();
    if (m_source.isEmpty()) {
        m_image = QImage();
        setImplicitSize(0, 0);
        setStatus(Null);
    } else {
        QString error;
        m_image = load(m_source, m_sourceSize, &error);
        if (m_image.isNull()) {
            qWarning().noquote() << "Image:" << error;
            setImplicitSize(0, 0);
            setStatus(Error);
        } else {
            setImplicitSize(m_image.width(), m_image.height());
            setStatus(Ready);
        }
    }
    if (sourceSize() != oldSize)
        emit sourceSizeChanged();
    updatePaintedGeometry();
    update();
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
