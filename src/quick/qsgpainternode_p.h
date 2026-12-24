// MIT License - see LICENSE
#pragma once

// The private side of Nt Quick's scene graph: nodes that paint with QPainter, textures that hold a QImage, and
// the renderer that walks a tree of nodes with a QPainter. The software backend renders through it onto the backing
// store of the window; the GPU backend (qsgrhirenderer_p.h) draws the nodes it can itself and rasterizes the rest
// with it.

#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtQuick/qsggeometry.h>
#include <QtQuick/qsgimagenode.h>
#include <QtQuick/qsgnode.h>
#include <QtQuick/qsgrectanglenode.h>
#include <QtQuick/qsgtexture.h>

#include <array>
#include <functional>

namespace QtQuickPrivate {

// A node that paints itself with QPainter, in the coordinates of the item that made it.
//
// A node may say where it paints with setPaintBounds(): a rectangle in its coordinates that holds all that it paints,
// with what it paints depending on nothing but what the node holds. The GPU backend then rasterizes the node once into
// a texture and draws the texture in the frames that follow, until markContentChanged() (or setPaintBounds()) says the
// painting changed, or the node is drawn with another scale or rotation. A node with no bounds is painted again each
// frame. setSolidFill() says that the node paints nothing but a rectangle of one color, which the GPU backend draws
// without rasterizing.
class PainterNode : public QSGNode {
public:
    PainterNode();
    ~PainterNode() override;
    virtual void paint(QPainter *painter) = 0;

    QRectF paintBounds() const { return m_bounds; }
    void setPaintBounds(const QRectF &bounds);
    void clearPaintBounds();
    bool hasPaintBounds() const { return m_hasBounds; }
    void setSolidFill(const QRectF &rect, const QColor &color);
    QRectF solidRect() const { return m_solidRect; }
    QColor solidColor() const { return m_solidColor; }
    // A number that changes each time what the node paints changes; never the same for two nodes.
    quint64 contentVersion() const { return m_version; }
    void markContentChanged();

private:
    QRectF m_bounds;
    QRectF m_solidRect;
    QColor m_solidColor;
    quint64 m_version;
    bool m_hasBounds = false;
};

// A node that calls a function to paint. Setting another function clears the bounds and the solid fill: set them
// again after setFunction() when they still hold.
class FunctionNode : public PainterNode {
public:
    explicit FunctionNode(std::function<void(QPainter *)> paint) : m_paint(std::move(paint)) {}
    void setFunction(std::function<void(QPainter *)> paint) {
        m_paint = std::move(paint);
        clearPaintBounds();
    }
    void paint(QPainter *painter) override {
        if (m_paint)
            m_paint(painter);
    }

private:
    std::function<void(QPainter *)> m_paint;
};

// A texture that is a QImage.
class PlainTexture : public QSGTexture {
public:
    explicit PlainTexture(const QImage &image, bool hasAlpha = true);
    ~PlainTexture() override;
    qint64 comparisonKey() const override;
    QSize textureSize() const override;
    bool hasAlphaChannel() const override;
    bool hasMipmaps() const override;
    const QImage &image() const { return m_image; }
    void setImage(const QImage &image) { m_image = image; }

private:
    QImage m_image;
    bool m_hasAlpha;
};

// The image of any texture, or a null image for one that does not hold an image.
QImage textureImage(const QSGTexture *texture);

class RectangleNode : public QSGRectangleNode {
public:
    RectangleNode();
    ~RectangleNode() override;
    void setRect(const QRectF &rect) override { m_rect = rect; }
    QRectF rect() const override { return m_rect; }
    void setColor(const QColor &color) override { m_color = color; }
    QColor color() const override { return m_color; }

private:
    QRectF m_rect;
    QColor m_color = Qt::white;
};

class ImageNode : public QSGImageNode {
public:
    ImageNode();
    ~ImageNode() override;
    void setRect(const QRectF &rect) override { m_rect = rect; }
    QRectF rect() const override { return m_rect; }
    void setSourceRect(const QRectF &rect) override { m_sourceRect = rect; }
    QRectF sourceRect() const override { return m_sourceRect; }
    void setTexture(QSGTexture *texture) override;
    QSGTexture *texture() const override { return m_texture; }
    void setFiltering(QSGTexture::Filtering filtering) override { m_filtering = filtering; }
    QSGTexture::Filtering filtering() const override { return m_filtering; }
    void setMipmapFiltering(QSGTexture::Filtering filtering) override { m_mipmap = filtering; }
    QSGTexture::Filtering mipmapFiltering() const override { return m_mipmap; }
    void setAnisotropyLevel(QSGTexture::AnisotropyLevel level) override { m_anisotropy = level; }
    QSGTexture::AnisotropyLevel anisotropyLevel() const override { return m_anisotropy; }
    void setTextureCoordinatesTransform(TextureCoordinatesTransformMode mode) override { m_transform = mode; }
    TextureCoordinatesTransformMode textureCoordinatesTransform() const override { return m_transform; }
    void setOwnsTexture(bool owns) override { m_owns = owns; }
    bool ownsTexture() const override { return m_owns; }

private:
    QRectF m_rect;
    QRectF m_sourceRect;
    QSGTexture *m_texture = nullptr;
    QSGTexture::Filtering m_filtering = QSGTexture::Nearest;
    QSGTexture::Filtering m_mipmap = QSGTexture::None;
    QSGTexture::AnisotropyLevel m_anisotropy = QSGTexture::AnisotropyNone;
    TextureCoordinatesTransformMode m_transform = NoTransform;
    bool m_owns = false;
};

// The node of an item: its transformation, and the rectangle, in the item's coordinates, that the item and its children
// draw in (its clip, if it clips). The renderer passes over an item that is out of sight with all its children: a long
// page in a Flickable is mostly outside the view, and would otherwise be painted whole on every frame of a scroll.
class ItemNode : public QSGTransformNode {
public:
    QRectF bounds;
    // Whether bounds holds what the subtree draws; not for a layer, whose effect may draw anywhere.
    bool bounded = false;
};

// How far, in the item's units, an item may draw outside its rectangle and still be painted: shadows, text that is
// wider or taller than its item, the antialiased edges.
constexpr qreal kCullMargin = 48.0;

// Paints the tree under root with painter, whose transformation maps the scene into the device.
void renderTree(QPainter *painter, QSGNode *root);

// Paints node, and its children if withChildren is true, with painter at the inherited opacity. The node itself is
// not preprocessed: the caller has done it.
void renderSubtree(QPainter *painter, QSGNode *node, qreal opacity, bool withChildren = true);

// The triangles of a geometry, as indexes of its vertices, and the position of a vertex. A geometry that is lines or
// points has no triangles.
QList<std::array<int, 3>> geometryTriangles(const QSGGeometry *geometry);
QPointF geometryVertex(const QSGGeometry *geometry, int index);

// Draws a texture into target, from the part source of the texture in its pixels (the whole for a null rect).
void drawTexture(QPainter *painter, const QRectF &target, const QSGTexture *texture, const QRectF &source, bool mirrorH,
                 bool mirrorV, bool smooth);

struct NodeAccess {
    static void setType(QSGNode *node, QSGNode::NodeType type) { node->m_type = type; }
};

} // namespace QtQuickPrivate
