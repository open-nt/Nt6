// MIT License - see LICENSE
#pragma once

#include <QtQuick/qsggeometry.h>
#include <QtQuick/qsgmaterial.h>
#include <QtQuick/qsgnode.h>

class QSGSimpleTextureNode : public QSGGeometryNode {
public:
    enum TextureCoordinatesTransformFlag { NoTransform = 0x00, MirrorHorizontally = 0x01, MirrorVertically = 0x02 };
    Q_DECLARE_FLAGS(TextureCoordinatesTransformMode, TextureCoordinatesTransformFlag)

    QSGSimpleTextureNode();
    ~QSGSimpleTextureNode() override;

    void setRect(const QRectF &rect);
    void setRect(qreal x, qreal y, qreal w, qreal h) { setRect(QRectF(x, y, w, h)); }
    QRectF rect() const { return m_rect; }

    void setSourceRect(const QRectF &r);
    void setSourceRect(qreal x, qreal y, qreal w, qreal h) { setSourceRect(QRectF(x, y, w, h)); }
    QRectF sourceRect() const { return m_sourceRect; }

    void setTexture(QSGTexture *texture);
    QSGTexture *texture() const;

    void setFiltering(QSGTexture::Filtering filtering);
    QSGTexture::Filtering filtering() const;

    void setTextureCoordinatesTransform(TextureCoordinatesTransformMode mode);
    TextureCoordinatesTransformMode textureCoordinatesTransform() const { return m_transform; }

    void setOwnsTexture(bool owns) { m_ownsTexture = owns; }
    bool ownsTexture() const { return m_ownsTexture; }

private:
    void updateGeometry();

    QSGGeometry m_geometry;
    QSGOpaqueTextureMaterial m_opaqueMaterial;
    QSGTextureMaterial m_material;
    QRectF m_rect;
    QRectF m_sourceRect;
    TextureCoordinatesTransformMode m_transform = NoTransform;
    bool m_ownsTexture = false;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QSGSimpleTextureNode::TextureCoordinatesTransformMode)
