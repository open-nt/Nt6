// MIT License - see LICENSE
#pragma once

#include <QtQuick/qsgnode.h>
#include <QtQuick/qsgtexture.h>

class QSGImageNode : public QSGGeometryNode {
public:
    enum TextureCoordinatesTransformFlag { NoTransform = 0x00, MirrorHorizontally = 0x01, MirrorVertically = 0x02 };
    Q_DECLARE_FLAGS(TextureCoordinatesTransformMode, TextureCoordinatesTransformFlag)

    ~QSGImageNode() override;

    virtual void setRect(const QRectF &rect) = 0;
    void setRect(qreal x, qreal y, qreal w, qreal h) { setRect(QRectF(x, y, w, h)); }
    virtual QRectF rect() const = 0;

    virtual void setSourceRect(const QRectF &r) = 0;
    void setSourceRect(qreal x, qreal y, qreal w, qreal h) { setSourceRect(QRectF(x, y, w, h)); }
    virtual QRectF sourceRect() const = 0;

    virtual void setTexture(QSGTexture *texture) = 0;
    virtual QSGTexture *texture() const = 0;

    virtual void setFiltering(QSGTexture::Filtering filtering) = 0;
    virtual QSGTexture::Filtering filtering() const = 0;

    virtual void setMipmapFiltering(QSGTexture::Filtering filtering) = 0;
    virtual QSGTexture::Filtering mipmapFiltering() const = 0;

    virtual void setAnisotropyLevel(QSGTexture::AnisotropyLevel level) = 0;
    virtual QSGTexture::AnisotropyLevel anisotropyLevel() const = 0;

    virtual void setTextureCoordinatesTransform(TextureCoordinatesTransformMode mode) = 0;
    virtual TextureCoordinatesTransformMode textureCoordinatesTransform() const = 0;

    virtual void setOwnsTexture(bool owns) = 0;
    virtual bool ownsTexture() const = 0;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QSGImageNode::TextureCoordinatesTransformMode)
