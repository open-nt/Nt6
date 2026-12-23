// MIT License - see LICENSE
#include "qsgpainternode_p.h"

#include <QtGui/qpainterpath.h>
#include <QtGui/qpolygon.h>
#include <QtQuick/qsggeometry.h>
#include <QtQuick/qsgmaterial.h>

#include <array>
#include <cmath>
#include <atomic>

namespace QtQuickPrivate {

namespace {
std::atomic<qint64> g_textureKeys{1};
std::atomic<quint64> g_contentVersions{1};
} // namespace

PainterNode::PainterNode() : QSGNode(RenderNodeType), m_version(g_contentVersions.fetch_add(1)) {}
PainterNode::~PainterNode() = default;

void PainterNode::markContentChanged() { m_version = g_contentVersions.fetch_add(1); }

void PainterNode::setPaintBounds(const QRectF &bounds) {
    m_bounds = bounds;
    m_hasBounds = true;
    markContentChanged();
}

void PainterNode::clearPaintBounds() {
    m_bounds = QRectF();
    m_hasBounds = false;
    m_solidRect = QRectF();
    m_solidColor = QColor();
    markContentChanged();
}

void PainterNode::setSolidFill(const QRectF &rect, const QColor &color) {
    m_solidRect = rect;
    m_solidColor = color;
    markContentChanged();
}

PlainTexture::PlainTexture(const QImage &image, bool hasAlpha) : m_image(image), m_hasAlpha(hasAlpha) {
    setObjectName(QString::number(g_textureKeys.fetch_add(1)));
}
PlainTexture::~PlainTexture() = default;
qint64 PlainTexture::comparisonKey() const { return m_image.cacheKey(); }
QSize PlainTexture::textureSize() const { return m_image.size(); }
bool PlainTexture::hasAlphaChannel() const { return m_hasAlpha && m_image.hasAlphaChannel(); }
bool PlainTexture::hasMipmaps() const { return false; }

QImage textureImage(const QSGTexture *texture) {
    const auto *plain = dynamic_cast<const PlainTexture *>(texture);
    return plain ? plain->image() : QImage();
}

RectangleNode::RectangleNode() = default;
RectangleNode::~RectangleNode() = default;

ImageNode::ImageNode() = default;
ImageNode::~ImageNode() {
    if (m_owns)
        delete m_texture;
}

void ImageNode::setTexture(QSGTexture *texture) {
    if (m_owns && m_texture != texture)
        delete m_texture;
    m_texture = texture;
}

void drawTexture(QPainter *painter, const QRectF &target, const QSGTexture *texture, const QRectF &source, bool mirrorH,
                 bool mirrorV, bool smooth) {
    const QImage image = textureImage(texture);
    if (image.isNull() || target.isEmpty())
        return;
    QRectF src = source.isEmpty() ? QRectF(QPointF(0, 0), QSizeF(image.size())) : source;
    // A texture that is as big on the screen as it is in pixels, give or take one, is copied to whole pixels of the
    // device rather than resampled. That is what a painted item is (QQuickPaintedItem makes its image at the device
    // pixel ratio, rounded up), and what a picture shown at its own size is; at a ratio such as 1.75, and as the
    // content of a Flickable moves by fractions of a pixel, it would otherwise go through the transformed path of
    // the raster engine, which samples every pixel, on every frame.
    const QTransform toDevice = painter->deviceTransform();
    if (!mirrorH && !mirrorV && toDevice.type() <= QTransform::TxScale && toDevice.m11() > 0 && toDevice.m22() > 0 &&
        src == QRectF(src.toAlignedRect())) {
        const QRectF exact = toDevice.mapRect(target);
        if (std::abs(exact.width() - src.width()) < 1.0 && std::abs(exact.height() - src.height()) < 1.0) {
            const QRectF pixels(QPointF(std::round(exact.left()), std::round(exact.top())), src.size());
            painter->drawImage(toDevice.inverted().mapRect(pixels), image, src);
            return;
        }
    }
    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, smooth);
    if (mirrorH || mirrorV) {
        painter->translate(target.center());
        painter->scale(mirrorH ? -1 : 1, mirrorV ? -1 : 1);
        painter->translate(-target.center());
    }
    painter->drawImage(target, image, src);
    painter->restore();
}

namespace {

QPointF vertexPosition(const QSGGeometry *g, int i) {
    const auto *base = static_cast<const unsigned char *>(g->vertexData());
    const auto *f =
        reinterpret_cast<const float *>(base + static_cast<size_t>(i) * static_cast<size_t>(g->sizeOfVertex()));
    return QPointF(static_cast<qreal>(f[0]), static_cast<qreal>(f[1]));
}

int vertexIndex(const QSGGeometry *g, int i) {
    if (g->indexCount() <= 0)
        return i;
    switch (g->indexType()) {
    case QSGGeometry::UnsignedIntType:
        return static_cast<int>(g->indexDataAsUInt()[i]);
    case QSGGeometry::UnsignedByteType:
        return static_cast<const unsigned char *>(g->indexData())[i];
    default:
        return g->indexDataAsUShort()[i];
    }
}

// The triangles of a geometry, as indexes of vertices.
QList<std::array<int, 3>> triangles(const QSGGeometry *g) {
    QList<std::array<int, 3>> out;
    const int n = g->indexCount() > 0 ? g->indexCount() : g->vertexCount();
    switch (g->drawingMode()) {
    case QSGGeometry::DrawTriangles:
        for (int i = 0; i + 2 < n; i += 3)
            out.append({vertexIndex(g, i), vertexIndex(g, i + 1), vertexIndex(g, i + 2)});
        break;
    case QSGGeometry::DrawTriangleStrip:
        for (int i = 0; i + 2 < n; ++i)
            out.append({vertexIndex(g, i), vertexIndex(g, i + 1), vertexIndex(g, i + 2)});
        break;
    case QSGGeometry::DrawTriangleFan:
        for (int i = 1; i + 1 < n; ++i)
            out.append({vertexIndex(g, 0), vertexIndex(g, i), vertexIndex(g, i + 1)});
        break;
    default:
        break;
    }
    return out;
}

QPainterPath geometryPath(const QSGGeometry *g) {
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (const auto &t : triangles(g)) {
        QPolygonF poly;
        for (int k : t)
            poly << vertexPosition(g, k);
        path.addPolygon(poly);
        path.closeSubpath();
    }
    return path;
}

bool isRectStrip(const QSGGeometry *g) {
    return g->vertexCount() == 4 && g->indexCount() == 0 && g->drawingMode() == QSGGeometry::DrawTriangleStrip;
}

void drawLines(QPainter *painter, const QSGGeometry *g, const QColor &color) {
    QPen pen(color);
    pen.setWidthF(static_cast<qreal>(g->lineWidth()));
    painter->setPen(pen);
    const int n = g->indexCount() > 0 ? g->indexCount() : g->vertexCount();
    QPolygonF points;
    for (int i = 0; i < n; ++i)
        points << vertexPosition(g, vertexIndex(g, i));
    switch (g->drawingMode()) {
    case QSGGeometry::DrawPoints:
        painter->drawPoints(points);
        break;
    case QSGGeometry::DrawLines:
        for (qsizetype i = 0; i + 1 < points.size(); i += 2)
            painter->drawLine(points.at(i), points.at(i + 1));
        break;
    case QSGGeometry::DrawLineLoop:
        painter->drawPolygon(points);
        break;
    default:
        painter->drawPolyline(points);
        break;
    }
}

void drawGeometryNode(QPainter *painter, QSGGeometryNode *node, qreal opacity) {
    const QSGGeometry *g = node->geometry();
    QSGMaterial *m = node->activeMaterial();
    if (!g || !m || g->vertexCount() == 0)
        return;
    node->setInheritedOpacity(opacity);
    painter->setOpacity(opacity);
    const unsigned int mode = g->drawingMode();
    const bool lines = mode == QSGGeometry::DrawPoints || mode == QSGGeometry::DrawLines ||
                       mode == QSGGeometry::DrawLineLoop || mode == QSGGeometry::DrawLineStrip;
    if (auto *flat = dynamic_cast<QSGFlatColorMaterial *>(m)) {
        if (lines) {
            drawLines(painter, g, flat->color());
        } else if (isRectStrip(g)) {
            const QPointF a = vertexPosition(g, 0), d = vertexPosition(g, 3);
            painter->fillRect(QRectF(a, d).normalized(), flat->color());
        } else {
            painter->fillPath(geometryPath(g), flat->color());
        }
        return;
    }
    if (dynamic_cast<QSGVertexColorMaterial *>(m)) {
        const auto *v = g->vertexDataAsColoredPoint2D();
        for (const auto &t : triangles(g)) {
            const auto &c = v[t[0]];
            QPolygonF poly;
            for (int k : t)
                poly << vertexPosition(g, k);
            QPainterPath path;
            path.addPolygon(poly);
            path.closeSubpath();
            painter->fillPath(path, QColor(c.r, c.g, c.b, c.a));
        }
        return;
    }
    if (auto *tex = dynamic_cast<QSGOpaqueTextureMaterial *>(m)) {
        if (!tex->texture() || !isRectStrip(g) || g->sizeOfVertex() < static_cast<int>(4 * sizeof(float)))
            return;
        const auto *v = g->vertexDataAsTexturedPoint2D();
        const QSize size = tex->texture()->textureSize();
        const QRectF target(QPointF(static_cast<qreal>(v[0].x), static_cast<qreal>(v[0].y)),
                            QPointF(static_cast<qreal>(v[3].x), static_cast<qreal>(v[3].y)));
        const qreal tl = static_cast<qreal>(v[0].tx), tt = static_cast<qreal>(v[0].ty);
        const qreal tr = static_cast<qreal>(v[3].tx), tb = static_cast<qreal>(v[3].ty);
        const QRectF source(qMin(tl, tr) * size.width(), qMin(tt, tb) * size.height(), qAbs(tr - tl) * size.width(),
                            qAbs(tb - tt) * size.height());
        drawTexture(painter, target.normalized(), tex->texture(), source, tr < tl, tb < tt,
                    tex->filtering() == QSGTexture::Linear);
    }
}

// The part of the device that can still be painted, in its pixels: the device, within the clips met on the way down.
// Null when the device has no size (nothing is passed over then).
QRectF g_visible;

void narrowVisible(QPainter *painter, const QRectF &clip) {
    if (!g_visible.isNull())
        g_visible &= painter->deviceTransform().mapRect(clip);
}

// Whether `bounds`, in the painter's coordinates, is so far outside what can be painted that nothing in it shows.
bool outOfSight(QPainter *painter, const QRectF &bounds) {
    if (g_visible.isNull())
        return false;
    const QRectF device = painter->deviceTransform().mapRect(
        bounds.adjusted(-kCullMargin, -kCullMargin, kCullMargin, kCullMargin));
    return !device.intersects(g_visible);
}

void renderNode(QPainter *painter, QSGNode *node, qreal opacity, bool withChildren = true, bool preprocess = true) {
    if (node->isSubtreeBlocked())
        return;
    const auto children = [&](qreal o) {
        if (!withChildren)
            return;
        for (QSGNode *c = node->firstChild(); c; c = c->nextSibling())
            renderNode(painter, c, o);
    };
    if (preprocess && (node->flags() & QSGNode::UsePreprocess))
        node->preprocess();
    switch (node->type()) {
    case QSGNode::TransformNodeType: {
        auto *t = static_cast<QSGTransformNode *>(node);
        painter->save();
        painter->setTransform(t->matrix().toTransform(), true);
        const auto *item = dynamic_cast<const ItemNode *>(t);
        if (!item || !item->bounded || !outOfSight(painter, item->bounds))
            children(opacity);
        painter->restore();
        return;
    }
    case QSGNode::OpacityNodeType: {
        auto *o = static_cast<QSGOpacityNode *>(node);
        const qreal combined = opacity * o->opacity();
        o->setCombinedOpacity(combined);
        if (combined > 0.001)
            children(combined);
        return;
    }
    case QSGNode::ClipNodeType: {
        auto *c = static_cast<QSGClipNode *>(node);
        painter->save();
        const QRectF visible = g_visible;
        if (c->isRectangular() || !c->geometry()) {
            painter->setClipRect(c->clipRect(), Qt::IntersectClip);
            narrowVisible(painter, c->clipRect());
        } else {
            const QPainterPath path = geometryPath(c->geometry());
            painter->setClipPath(path, Qt::IntersectClip);
            narrowVisible(painter, path.boundingRect());
        }
        children(opacity);
        g_visible = visible;
        painter->restore();
        return;
    }
    case QSGNode::GeometryNodeType: {
        if (auto *rect = dynamic_cast<RectangleNode *>(node)) {
            painter->setOpacity(opacity);
            painter->fillRect(rect->rect(), rect->color());
        } else if (auto *image = dynamic_cast<ImageNode *>(node)) {
            painter->setOpacity(opacity);
            drawTexture(painter, image->rect(), image->texture(), image->sourceRect(),
                        image->textureCoordinatesTransform() & QSGImageNode::MirrorHorizontally,
                        image->textureCoordinatesTransform() & QSGImageNode::MirrorVertically,
                        image->filtering() == QSGTexture::Linear);
        } else {
            painter->save();
            drawGeometryNode(painter, static_cast<QSGGeometryNode *>(node), opacity);
            painter->restore();
        }
        children(opacity);
        return;
    }
    case QSGNode::RenderNodeType: {
        if (auto *p = dynamic_cast<PainterNode *>(node)) {
            painter->save();
            painter->setOpacity(opacity);
            p->paint(painter);
            painter->restore();
        }
        children(opacity);
        return;
    }
    default:
        children(opacity);
        return;
    }
}

} // namespace

void renderTree(QPainter *painter, QSGNode *root) {
    if (!root)
        return;
    const QRectF outer = g_visible; // a tree may be painted while another is (an item into its layer)
    const QPaintDevice *device = painter->device();
    g_visible = device && device->width() > 0 && device->height() > 0
                    ? QRectF(0, 0, device->width(), device->height())
                    : QRectF();
    renderNode(painter, root, 1.0);
    g_visible = outer;
}

void renderSubtree(QPainter *painter, QSGNode *node, qreal opacity, bool withChildren) {
    if (node)
        renderNode(painter, node, opacity, withChildren, false);
}

QList<std::array<int, 3>> geometryTriangles(const QSGGeometry *geometry) { return triangles(geometry); }

QPointF geometryVertex(const QSGGeometry *geometry, int index) { return vertexPosition(geometry, index); }

} // namespace QtQuickPrivate
