// MIT License - see LICENSE
#include "qsgrhirenderer_p.h"

#include "qsgpainternode_p.h"

#include <QtGui/qmatrix4x4.h>
#include <QtGui/qpainter.h>
#include <QtGui/qtransform.h>
#include <QtQuick/qsggeometry.h>
#include <QtQuick/qsgmaterial.h>
#include <rhi/qrhi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

namespace QtQuickPrivate {

namespace {

// The vertex shader maps device pixels to clip space with one matrix; the fragment shader multiplies the color,
// premultiplied, by the texture, premultiplied too. Drawing without a texture samples a white one.
const char vertexShaderSource[] = R"(#version 300 es
layout(location = 0) in vec4 vertexCoord;
layout(location = 1) in vec4 vertexColor;
out vec2 texCoord;
out vec4 color;
layout(std140, binding = 0) uniform buf {
    mat4 matrix;
} ubuf;
void main() {
    texCoord = vertexCoord.zw;
    color = vertexColor;
    gl_Position = ubuf.matrix * vec4(vertexCoord.xy, 0.0, 1.0);
}
)";

const char fragmentShaderSource[] = R"(#version 300 es
precision highp float;
in vec2 texCoord;
in vec4 color;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform highp sampler2D tex;
void main() {
    fragColor = texture(tex, texCoord) * color;
}
)";

QShader glslShader(const char *source, QShader::Stage stage) {
    QShader shader;
    shader.setStage(stage);
    shader.setShader(QShaderKey(QShader::GlslShader, QShaderVersion(300, QShaderVersion::GlslEs)),
                     QShaderCode(QByteArray(source)));
    return shader;
}

struct Vertex {
    float x, y, u, v;
    float r, g, b, a;
};

struct Color {
    float r = 1, g = 1, b = 1, a = 1;
};

// A color that is not premultiplied, premultiplied and multiplied by opacity.
Color premultiplied(const QColor &c, qreal opacity) {
    const float a = static_cast<float>(c.alphaF() * opacity);
    return Color{static_cast<float>(c.redF()) * a, static_cast<float>(c.greenF()) * a,
                 static_cast<float>(c.blueF()) * a, a};
}

Color white(qreal opacity) {
    const float o = static_cast<float>(opacity);
    return Color{o, o, o, o};
}

Vertex vertex(const QPointF &p, qreal u, qreal v, const Color &c) {
    return Vertex{static_cast<float>(p.x()),
                  static_cast<float>(p.y()),
                  static_cast<float>(u),
                  static_cast<float>(v),
                  c.r,
                  c.g,
                  c.b,
                  c.a};
}

bool isAxisAligned(const QTransform &t) { return t.type() <= QTransform::TxScale; }

// A rectangle in device pixels with its edges rounded to whole pixels, as the raster engine clips.
QRect roundedRect(const QRectF &r) {
    const int left = qRound(r.left());
    const int top = qRound(r.top());
    return QRect(left, top, qRound(r.right()) - left, qRound(r.bottom()) - top);
}

// The pixels of a part of an image as RGBA8, premultiplied, rows from the top.
QByteArray rgbaPixels(const QImage &source, const QRect &part) {
    const QImage image = source.format() == QImage::Format_ARGB32_Premultiplied
                             ? source
                             : source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QByteArray out(static_cast<qsizetype>(part.width()) * part.height() * 4, Qt::Uninitialized);
    auto *dst = reinterpret_cast<uchar *>(out.data());
    for (int y = 0; y < part.height(); ++y) {
        const auto *line = reinterpret_cast<const quint32 *>(image.constScanLine(part.top() + y)) + part.left();
        for (int x = 0; x < part.width(); ++x) {
            const quint32 p = line[x];
            *dst++ = static_cast<uchar>((p >> 16) & 0xff);
            *dst++ = static_cast<uchar>((p >> 8) & 0xff);
            *dst++ = static_cast<uchar>(p & 0xff);
            *dst++ = static_cast<uchar>(p >> 24);
        }
    }
    return out;
}

QRhiSampler::AddressMode addressMode(QSGTexture::WrapMode mode) {
    switch (mode) {
    case QSGTexture::Repeat:
        return QRhiSampler::Repeat;
    case QSGTexture::MirroredRepeat:
        return QRhiSampler::Mirror;
    case QSGTexture::ClampToEdge:
        break;
    }
    return QRhiSampler::ClampToEdge;
}

} // namespace

struct RhiRenderer::Private {
    explicit Private(QRhi *r) : rhi(r) {}

    // The state that the walk carries down the tree.
    struct State {
        QTransform transform; // node coordinates to device pixels
        qreal opacity = 1;
        QRect scissor; // device pixels, from the top left
    };

    struct Draw {
        QRhiTexture *texture = nullptr;
        QRhiSampler *sampler = nullptr;
        QRect scissor;
        quint32 first = 0;
        quint32 count = 0;
    };

    struct ImageTexture {
        QRhiTexture *texture = nullptr;
        quint64 frame = 0;
    };

    struct Raster {
        quint64 version = 0;
        qreal m11 = 0, m12 = 0, m21 = 0, m22 = 0, fx = 0, fy = 0;
        // Where the texture was painted: the translation then and the device rectangle it covered.
        qreal dx = 0, dy = 0;
        QPoint origin;
        bool clipped = false;
        // The translation in the last frame that drew the node, to tell a node that moves from one at rest.
        qreal lastDx = 0, lastDy = 0;
        QSize size;
        QRhiTexture *texture = nullptr;
        quint64 frame = 0;
    };

    struct PooledTexture {
        QRhiTexture *texture = nullptr;
        quint64 frame = 0;
    };

    // The picture of the target that painter nodes and fallbacks are painted into, between two draws of the GPU.
    struct Segment {
        QImage image;
        QPainter painter;
        QRect dirty;    // what was painted since the segment began
        QRect leftover; // what the last segment painted, cleared when the next begins
        bool active = false;
    };

    bool ensureResources(QRhiRenderPassDescriptor *pass);
    QRhiGraphicsPipeline *newPipeline(QRhiRenderPassDescriptor *pass);
    QRhiSampler *sampler(bool linear, QRhiSampler::AddressMode u, QRhiSampler::AddressMode v);
    QRhiShaderResourceBindings *bindings(QRhiTexture *texture, QRhiSampler *sampler);
    QRhiTexture *newTexture(const QSize &size);
    void deleteTexture(QRhiTexture *texture);
    QRhiTexture *imageTexture(const QImage &image);
    QRhiTexture *pooledTexture(const QSize &size);
    void upload(QRhiTexture *texture, const QImage &image, const QRect &part);

    void walk(QSGNode *node, const State &state);
    void walkChildren(QSGNode *node, const State &state);
    void append(const Vertex *vertices, int count, QRhiTexture *texture, QRhiSampler *sampler, const QRect &scissor);
    void quad(const QTransform &t, const QRectF &rect, const QRectF &uv, const Color &color, QRhiTexture *texture,
              QRhiSampler *sampler, const QRect &scissor);
    void geometry(QSGGeometryNode *node, const State &state);
    void painterNode(PainterNode *node, const State &state);
    void beginSegment(const State &state);
    void flushSegment();
    void fallback(QSGNode *node, const State &state, bool withChildren);
    void endFrame();

    QRhi *rhi;
    QPainter **painterSlot = nullptr;
    // Kept for the life of the renderer: the pipeline is made for a render pass of RGBA8 of its own.
    QRhiTexture *probeTexture = nullptr;
    QRhiTextureRenderTarget *probeTarget = nullptr;
    QRhiRenderPassDescriptor *probePass = nullptr;
    QRhiGraphicsPipeline *pipeline = nullptr;
    QRhiShaderResourceBindings *layoutBindings = nullptr;
    QRhiBuffer *uniforms = nullptr;
    QRhiBuffer *vertexBuffer = nullptr;
    QRhiTexture *whiteTexture = nullptr;
    std::map<int, QRhiSampler *> samplers;
    std::map<std::pair<QRhiTexture *, QRhiSampler *>, QRhiShaderResourceBindings *> srbs;
    QHash<qint64, ImageTexture> images;
    QHash<const PainterNode *, Raster> rasters;
    std::vector<PooledTexture> pool;
    bool whiteUploaded = false;

    // The frame being built.
    QRhiResourceUpdateBatch *updates = nullptr;
    std::vector<Vertex> vertices;
    std::vector<Draw> draws;
    QSize targetSize;
    QRect fullRect;
    Segment segment;
    quint64 frame = 0;
    Stats stats;
};

bool RhiRenderer::Private::ensureResources(QRhiRenderPassDescriptor *pass) {
    if (pipeline)
        return true;
    (void)pass;
    probeTexture = rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1), 1, QRhiTexture::RenderTarget);
    if (!probeTexture->create())
        return false;
    probeTarget = rhi->newTextureRenderTarget(QRhiTextureRenderTargetDescription(QRhiColorAttachment(probeTexture)));
    probePass = probeTarget->newCompatibleRenderPassDescriptor();
    probeTarget->setRenderPassDescriptor(probePass);
    if (!probePass->create() || !probeTarget->create())
        return false;
    uniforms = rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 64);
    whiteTexture = rhi->newTexture(QRhiTexture::RGBA8, QSize(1, 1));
    if (!uniforms->create() || !whiteTexture->create())
        return false;
    QRhiSampler *nearest = sampler(false, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
    layoutBindings = rhi->newShaderResourceBindings();
    layoutBindings->setBindings(
        {QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage, uniforms),
         QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, whiteTexture,
                                                   nearest)});
    if (!layoutBindings->create())
        return false;
    pipeline = newPipeline(probePass);
    return pipeline != nullptr;
}

QRhiGraphicsPipeline *RhiRenderer::Private::newPipeline(QRhiRenderPassDescriptor *pass) {
    auto *p = rhi->newGraphicsPipeline();
    p->setFlags(QRhiGraphicsPipeline::UsesScissor);
    p->setTopology(QRhiGraphicsPipeline::Triangles);
    QRhiGraphicsPipeline::TargetBlend blend;
    blend.enable = true;
    blend.srcColor = QRhiGraphicsPipeline::One;
    blend.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
    blend.srcAlpha = QRhiGraphicsPipeline::One;
    blend.dstAlpha = QRhiGraphicsPipeline::OneMinusSrcAlpha;
    // From a vector rather than an array of one: GCC 15 takes the copy from an array, under ASan, for one past its end.
    const std::vector<QRhiGraphicsPipeline::TargetBlend> blends(1, blend);
    p->setTargetBlends(blends.begin(), blends.end());
    p->setShaderStages(
        {QRhiShaderStage(QRhiShaderStage::Vertex, glslShader(vertexShaderSource, QShader::VertexStage)),
         QRhiShaderStage(QRhiShaderStage::Fragment, glslShader(fragmentShaderSource, QShader::FragmentStage))});
    QRhiVertexInputLayout layout;
    const std::vector<QRhiVertexInputBinding> inputs(1, QRhiVertexInputBinding(sizeof(Vertex)));
    layout.setBindings(inputs.begin(), inputs.end());
    layout.setAttributes({QRhiVertexInputAttribute(0, 0, QRhiVertexInputAttribute::Float4, 0),
                          QRhiVertexInputAttribute(0, 1, QRhiVertexInputAttribute::Float4, 4 * sizeof(float))});
    p->setVertexInputLayout(layout);
    p->setShaderResourceBindings(layoutBindings);
    p->setRenderPassDescriptor(pass);
    if (!p->create()) {
        delete p;
        return nullptr;
    }
    return p;
}

QRhiSampler *RhiRenderer::Private::sampler(bool linear, QRhiSampler::AddressMode u, QRhiSampler::AddressMode v) {
    const int key = (linear ? 1 : 0) | (static_cast<int>(u) << 1) | (static_cast<int>(v) << 3);
    auto it = samplers.find(key);
    if (it != samplers.end())
        return it->second;
    const QRhiSampler::Filter filter = linear ? QRhiSampler::Linear : QRhiSampler::Nearest;
    QRhiSampler *s = rhi->newSampler(filter, filter, QRhiSampler::None, u, v);
    s->create();
    samplers.emplace(key, s);
    return s;
}

QRhiShaderResourceBindings *RhiRenderer::Private::bindings(QRhiTexture *texture, QRhiSampler *s) {
    const auto key = std::make_pair(texture, s);
    auto it = srbs.find(key);
    if (it != srbs.end())
        return it->second;
    QRhiShaderResourceBindings *srb = rhi->newShaderResourceBindings();
    srb->setBindings(
        {QRhiShaderResourceBinding::uniformBuffer(0, QRhiShaderResourceBinding::VertexStage, uniforms),
         QRhiShaderResourceBinding::sampledTexture(1, QRhiShaderResourceBinding::FragmentStage, texture, s)});
    srb->create();
    srbs.emplace(key, srb);
    return srb;
}

QRhiTexture *RhiRenderer::Private::newTexture(const QSize &size) {
    QRhiTexture *t = rhi->newTexture(QRhiTexture::RGBA8, size);
    if (!t->create()) {
        delete t;
        return nullptr;
    }
    return t;
}

void RhiRenderer::Private::deleteTexture(QRhiTexture *texture) {
    for (auto it = srbs.begin(); it != srbs.end();) {
        if (it->first.first == texture) {
            delete it->second;
            it = srbs.erase(it);
        } else {
            ++it;
        }
    }
    delete texture;
}

void RhiRenderer::Private::upload(QRhiTexture *texture, const QImage &image, const QRect &part) {
    QRhiTextureSubresourceUploadDescription desc;
    desc.setData(rgbaPixels(image, part));
    desc.setSourceSize(part.size());
    updates->uploadTexture(texture, QRhiTextureUploadDescription(QRhiTextureUploadEntry(0, 0, desc)));
}

QRhiTexture *RhiRenderer::Private::imageTexture(const QImage &source) {
    if (source.isNull())
        return nullptr;
    auto it = images.find(source.cacheKey());
    if (it != images.end()) {
        it->frame = frame;
        return it->texture;
    }
    QImage image = source;
    const int maxSize = rhi->resourceLimit(QRhi::TextureSizeMax);
    if (maxSize > 0 && (image.width() > maxSize || image.height() > maxSize))
        image = image.scaled(std::min(image.width(), maxSize), std::min(image.height(), maxSize), Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    QRhiTexture *t = newTexture(image.size());
    if (!t)
        return nullptr;
    upload(t, image, image.rect());
    images.insert(source.cacheKey(), ImageTexture{t, frame});
    return t;
}

QRhiTexture *RhiRenderer::Private::pooledTexture(const QSize &size) {
    for (PooledTexture &p : pool) {
        if (p.frame != frame && p.texture->pixelSize() == size) {
            p.frame = frame;
            return p.texture;
        }
    }
    QRhiTexture *t = newTexture(size);
    if (t)
        pool.push_back(PooledTexture{t, frame});
    return t;
}

void RhiRenderer::Private::append(const Vertex *v, int count, QRhiTexture *texture, QRhiSampler *s,
                                  const QRect &scissor) {
    if (count <= 0 || scissor.isEmpty())
        return;
    flushSegment();
    const auto first = static_cast<quint32>(vertices.size());
    vertices.insert(vertices.end(), v, v + count);
    if (!draws.empty()) {
        Draw &last = draws.back();
        if (last.texture == texture && last.sampler == s && last.scissor == scissor &&
            last.first + last.count == first) {
            last.count += static_cast<quint32>(count);
            return;
        }
    }
    draws.push_back(Draw{texture, s, scissor, first, static_cast<quint32>(count)});
}

void RhiRenderer::Private::quad(const QTransform &t, const QRectF &rect, const QRectF &uv, const Color &color,
                                QRhiTexture *texture, QRhiSampler *s, const QRect &scissor) {
    const QPointF tl = t.map(rect.topLeft()), tr = t.map(rect.topRight());
    const QPointF bl = t.map(rect.bottomLeft()), br = t.map(rect.bottomRight());
    const Vertex v[6] = {vertex(tl, uv.left(), uv.top(), color),    vertex(tr, uv.right(), uv.top(), color),
                         vertex(bl, uv.left(), uv.bottom(), color), vertex(bl, uv.left(), uv.bottom(), color),
                         vertex(tr, uv.right(), uv.top(), color),   vertex(br, uv.right(), uv.bottom(), color)};
    append(v, 6, texture, s, scissor);
}

void RhiRenderer::Private::walkChildren(QSGNode *node, const State &state) {
    for (QSGNode *c = node->firstChild(); c; c = c->nextSibling())
        walk(c, state);
}

void RhiRenderer::Private::walk(QSGNode *node, const State &state) {
    if (node->isSubtreeBlocked())
        return;
    if (node->flags() & QSGNode::UsePreprocess)
        node->preprocess();
    switch (node->type()) {
    case QSGNode::TransformNodeType: {
        State s = state;
        s.transform = static_cast<QSGTransformNode *>(node)->matrix().toTransform() * state.transform;
        // An item whose subtree draws only out of sight is passed over with its children, as in software.
        if (const auto *item = dynamic_cast<const ItemNode *>(node); item && item->bounded) {
            const QRectF device =
                s.transform.mapRect(item->bounds.adjusted(-kCullMargin, -kCullMargin, kCullMargin, kCullMargin));
            if (!device.intersects(QRectF(state.scissor))) {
                ++stats.culled;
                return;
            }
        }
        walkChildren(node, s);
        return;
    }
    case QSGNode::OpacityNodeType: {
        auto *o = static_cast<QSGOpacityNode *>(node);
        State s = state;
        s.opacity = state.opacity * o->opacity();
        o->setCombinedOpacity(s.opacity);
        if (s.opacity > 0.001)
            walkChildren(node, s);
        return;
    }
    case QSGNode::ClipNodeType: {
        auto *c = static_cast<QSGClipNode *>(node);
        if ((c->isRectangular() || !c->geometry()) && isAxisAligned(state.transform)) {
            State s = state;
            s.scissor = roundedRect(state.transform.mapRect(c->clipRect())) & state.scissor;
            if (!s.scissor.isEmpty())
                walkChildren(node, s);
            return;
        }
        // A clip that is not a rectangle of the device: QPainter clips the subtree.
        fallback(node, state, true);
        return;
    }
    case QSGNode::GeometryNodeType: {
        if (auto *rect = dynamic_cast<RectangleNode *>(node)) {
            quad(state.transform, rect->rect(), QRectF(0, 0, 1, 1), premultiplied(rect->color(), state.opacity),
                 whiteTexture, sampler(false, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge), state.scissor);
        } else if (auto *image = dynamic_cast<ImageNode *>(node)) {
            const QImage img = textureImage(image->texture());
            if (QRhiTexture *t = imageTexture(img)) {
                const QSizeF size(img.size());
                QRectF src = image->sourceRect().isEmpty() ? QRectF(QPointF(0, 0), size) : image->sourceRect();
                QRectF uv(src.left() / size.width(), src.top() / size.height(), src.width() / size.width(),
                          src.height() / size.height());
                const auto mode = image->textureCoordinatesTransform();
                if (mode & QSGImageNode::MirrorHorizontally)
                    uv = QRectF(uv.right(), uv.top(), -uv.width(), uv.height());
                if (mode & QSGImageNode::MirrorVertically)
                    uv = QRectF(uv.left(), uv.bottom(), uv.width(), -uv.height());
                quad(state.transform, image->rect(), uv, white(state.opacity), t,
                     sampler(image->filtering() == QSGTexture::Linear, QRhiSampler::ClampToEdge,
                             QRhiSampler::ClampToEdge),
                     state.scissor);
            }
        } else {
            geometry(static_cast<QSGGeometryNode *>(node), state);
        }
        walkChildren(node, state);
        return;
    }
    case QSGNode::RenderNodeType: {
        if (auto *p = dynamic_cast<PainterNode *>(node))
            painterNode(p, state);
        walkChildren(node, state);
        return;
    }
    default:
        walkChildren(node, state);
        return;
    }
}

void RhiRenderer::Private::geometry(QSGGeometryNode *node, const State &state) {
    const QSGGeometry *g = node->geometry();
    QSGMaterial *m = node->activeMaterial();
    if (!g || !m || g->vertexCount() == 0)
        return;
    node->setInheritedOpacity(state.opacity);
    const unsigned int mode = g->drawingMode();
    const bool triangles = mode == QSGGeometry::DrawTriangles || mode == QSGGeometry::DrawTriangleStrip ||
                           mode == QSGGeometry::DrawTriangleFan;
    if (!triangles) {
        // Lines and points: QPainter strokes them with their width.
        fallback(node, state, false);
        return;
    }
    const QList<std::array<int, 3>> tris = geometryTriangles(g);
    std::vector<Vertex> out;
    out.reserve(static_cast<size_t>(tris.size()) * 3);
    const auto *base = static_cast<const unsigned char *>(g->vertexData());
    const auto stride = static_cast<size_t>(g->sizeOfVertex());
    QRhiSampler *nearest = sampler(false, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
    if (auto *flat = dynamic_cast<QSGFlatColorMaterial *>(m)) {
        const Color c = premultiplied(flat->color(), state.opacity);
        for (const auto &t : tris)
            for (int k : t)
                out.push_back(vertex(state.transform.map(geometryVertex(g, k)), 0, 0, c));
        append(out.data(), static_cast<int>(out.size()), whiteTexture, nearest, state.scissor);
        return;
    }
    if (dynamic_cast<QSGVertexColorMaterial *>(m)) {
        if (stride < 2 * sizeof(float) + 4)
            return;
        for (const auto &t : tris) {
            for (int k : t) {
                const unsigned char *rgba = base + static_cast<size_t>(k) * stride + 2 * sizeof(float);
                const Color c = premultiplied(QColor(rgba[0], rgba[1], rgba[2], rgba[3]), state.opacity);
                out.push_back(vertex(state.transform.map(geometryVertex(g, k)), 0, 0, c));
            }
        }
        append(out.data(), static_cast<int>(out.size()), whiteTexture, nearest, state.scissor);
        return;
    }
    if (auto *tex = dynamic_cast<QSGOpaqueTextureMaterial *>(m)) {
        if (!tex->texture() || stride < 4 * sizeof(float))
            return;
        QRhiTexture *t = imageTexture(textureImage(tex->texture()));
        if (!t)
            return;
        const Color c = white(state.opacity);
        for (const auto &tri : tris) {
            for (int k : tri) {
                float uv[2];
                std::memcpy(uv, base + static_cast<size_t>(k) * stride + 2 * sizeof(float), sizeof(uv));
                out.push_back(vertex(state.transform.map(geometryVertex(g, k)), static_cast<qreal>(uv[0]),
                                     static_cast<qreal>(uv[1]), c));
            }
        }
        append(out.data(), static_cast<int>(out.size()), t,
               sampler(tex->filtering() == QSGTexture::Linear, addressMode(tex->horizontalWrapMode()),
                       addressMode(tex->verticalWrapMode())),
               state.scissor);
        return;
    }
    // A material that the renderer does not know: QPainter draws what it can of it.
    fallback(node, state, false);
}

void RhiRenderer::Private::painterNode(PainterNode *node, const State &state) {
    if (node->solidColor().isValid() && isAxisAligned(state.transform)) {
        ++stats.solidFills;
        if (node->solidColor().alpha() == 0)
            return; // a transparent fill draws nothing
        quad(state.transform, node->solidRect(), QRectF(0, 0, 1, 1), premultiplied(node->solidColor(), state.opacity),
             whiteTexture, sampler(false, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge), state.scissor);
        return;
    }
    if (!node->hasPaintBounds()) {
        beginSegment(state);
        QPainter &p = segment.painter;
        p.save();
        p.setClipRect(state.scissor);
        p.setTransform(state.transform);
        p.setOpacity(state.opacity);
        if (painterSlot)
            *painterSlot = &p;
        node->paint(&p);
        if (painterSlot)
            *painterSlot = nullptr;
        p.restore();
        segment.dirty |= state.scissor;
        return;
    }
    if (node->paintBounds().isEmpty())
        return;
    // One pixel more on each side for the edges that antialiasing softens.
    QRect device = state.transform.mapRect(node->paintBounds()).toAlignedRect().adjusted(-1, -1, 1, 1);
    const QRect visible = device & state.scissor;
    if (visible.isEmpty())
        return;
    const int maxSize = rhi->resourceLimit(QRhi::TextureSizeMax);
    const bool tooLarge = device.width() > maxSize || device.height() > maxSize ||
                          qint64(device.width()) * device.height() > 4 * qint64(fullRect.width()) * fullRect.height();
    if (tooLarge)
        device = visible;
    const QTransform &t = state.transform;
    const qreal fx = t.dx() - std::floor(t.dx());
    const qreal fy = t.dy() - std::floor(t.dy());
    Raster &r = rasters[node];
    const bool sameContent = !tooLarge && !r.clipped && r.texture && r.version == node->contentVersion() &&
                             r.m11 == t.m11() && r.m12 == t.m12() && r.m21 == t.m21() && r.m22 == t.m22();
    const bool samePlace = sameContent && r.fx == fx && r.fy == fy && r.size == device.size();
    // A node that moves (a flicked page) lands on a new fraction of a pixel in each frame: painting it again each
    // time would rasterize and upload the whole page in every frame of the flick. While it moves its texture is
    // drawn where it now is; once it is at rest it is painted again at the fraction where it stopped.
    const bool moving = t.dx() != r.lastDx || t.dy() != r.lastDy;
    r.lastDx = t.dx();
    r.lastDy = t.dy();
    r.frame = frame;
    if (samePlace || (sameContent && moving)) {
        ++stats.cached;
    } else {
        ++stats.rasterized;
        QImage image(device.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        {
            QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.setTransform(t * QTransform::fromTranslate(-device.x(), -device.y()));
            if (painterSlot)
                *painterSlot = &p;
            node->paint(&p);
            if (painterSlot)
                *painterSlot = nullptr;
        }
        if (!r.texture || r.texture->pixelSize() != device.size()) {
            if (r.texture)
                deleteTexture(r.texture);
            r.texture = newTexture(device.size());
            if (!r.texture)
                return;
        }
        upload(r.texture, image, image.rect());
        r.version = node->contentVersion();
        r.m11 = t.m11();
        r.m12 = t.m12();
        r.m21 = t.m21();
        r.m22 = t.m22();
        r.fx = fx;
        r.fy = fy;
        r.dx = t.dx();
        r.dy = t.dy();
        r.origin = device.topLeft();
        r.clipped = tooLarge;
        r.size = device.size();
    }
    const QRectF placed = QRectF(QPointF(r.origin), QSizeF(r.size)).translated(t.dx() - r.dx, t.dy() - r.dy);
    quad(QTransform(), placed, QRectF(0, 0, 1, 1), white(state.opacity), r.texture,
         sampler(false, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge), state.scissor);
}

void RhiRenderer::Private::beginSegment(const State &state) {
    (void)state;
    if (segment.active)
        return;
    if (segment.image.size() != targetSize) {
        segment.image = QImage(targetSize, QImage::Format_ARGB32_Premultiplied);
        segment.image.fill(Qt::transparent);
        segment.leftover = QRect();
    }
    segment.painter.begin(&segment.image);
    if (!segment.leftover.isEmpty()) {
        segment.painter.setCompositionMode(QPainter::CompositionMode_Source);
        segment.painter.fillRect(segment.leftover, Qt::transparent);
        segment.painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    segment.painter.setRenderHint(QPainter::Antialiasing, true);
    segment.painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    segment.dirty = QRect();
    segment.active = true;
}

void RhiRenderer::Private::flushSegment() {
    if (!segment.active)
        return;
    segment.painter.end();
    segment.active = false;
    const QRect dirty = segment.dirty & fullRect;
    segment.leftover = dirty;
    if (dirty.isEmpty())
        return;
    ++stats.segments;
    QRhiTexture *t = pooledTexture(dirty.size());
    if (!t)
        return;
    upload(t, segment.image, dirty);
    quad(QTransform(), QRectF(dirty), QRectF(0, 0, 1, 1), white(1), t,
         sampler(false, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge), fullRect);
}

void RhiRenderer::Private::fallback(QSGNode *node, const State &state, bool withChildren) {
    beginSegment(state);
    QPainter &p = segment.painter;
    p.save();
    p.setClipRect(state.scissor);
    p.setTransform(state.transform);
    if (painterSlot)
        *painterSlot = &p;
    renderSubtree(&p, node, state.opacity, withChildren);
    if (painterSlot)
        *painterSlot = nullptr;
    p.restore();
    segment.dirty |= state.scissor;
}

void RhiRenderer::Private::endFrame() {
    // What was not drawn in this frame is let go.
    for (auto it = images.begin(); it != images.end();) {
        if (it->frame != frame) {
            deleteTexture(it->texture);
            it = images.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = rasters.begin(); it != rasters.end();) {
        if (it->frame != frame) {
            if (it->texture)
                deleteTexture(it->texture);
            it = rasters.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = pool.begin(); it != pool.end();) {
        if (it->frame != frame) {
            deleteTexture(it->texture);
            it = pool.erase(it);
        } else {
            ++it;
        }
    }
    stats.textures = static_cast<int>(images.size() + rasters.size()) + static_cast<int>(pool.size());
}

RhiRenderer::RhiRenderer(QRhi *rhi) : d(std::make_unique<Private>(rhi)) {}

RhiRenderer::~RhiRenderer() {
    releaseResources();
    if (d->segment.active)
        d->segment.painter.end();
    delete d->pipeline;
    delete d->layoutBindings;
    for (auto &s : d->samplers)
        delete s.second;
    delete d->whiteTexture;
    delete d->vertexBuffer;
    delete d->uniforms;
    delete d->probeTarget;
    delete d->probePass;
    delete d->probeTexture;
}

void RhiRenderer::setPainterSlot(QPainter **slot) { d->painterSlot = slot; }

const RhiRenderer::Stats &RhiRenderer::lastStats() const { return d->stats; }

void RhiRenderer::releaseResources() {
    for (auto &s : d->srbs)
        delete s.second;
    d->srbs.clear();
    for (const auto &i : std::as_const(d->images))
        delete i.texture;
    d->images.clear();
    for (const auto &r : std::as_const(d->rasters))
        delete r.texture;
    d->rasters.clear();
    for (const auto &p : d->pool)
        delete p.texture;
    d->pool.clear();
    d->segment.image = QImage();
    d->segment.leftover = QRect();
}

void RhiRenderer::render(QRhiCommandBuffer *cb, QRhiRenderTarget *target, QSGNode *root, const QColor &clear,
                         qreal scale) {
    Private *p = d.get();
    QRhiRenderPassDescriptor *pass = target->renderPassDescriptor();
    if (!p->ensureResources(pass))
        return;
    // A pipeline for a render pass that is not compatible with the renderer's own, for this frame only.
    QRhiGraphicsPipeline *pipeline = p->pipeline;
    QRhiGraphicsPipeline *foreign = nullptr;
    if (pass && !pass->isCompatible(p->probePass)) {
        foreign = p->newPipeline(pass);
        if (!foreign)
            return;
        pipeline = foreign;
    }
    ++p->frame;
    p->stats = Stats();
    p->targetSize = target->pixelSize();
    p->fullRect = QRect(QPoint(0, 0), p->targetSize);
    p->vertices.clear();
    p->draws.clear();
    p->updates = p->rhi->nextResourceUpdateBatch();
    if (!p->whiteUploaded) {
        QImage white(1, 1, QImage::Format_ARGB32_Premultiplied);
        white.fill(Qt::white);
        p->upload(p->whiteTexture, white, white.rect());
        p->whiteUploaded = true;
    }

    if (root) {
        Private::State state;
        state.transform = QTransform::fromScale(scale, scale);
        state.scissor = p->fullRect;
        p->walk(root, state);
    }
    p->flushSegment();

    QMatrix4x4 matrix = p->rhi->clipSpaceCorrMatrix();
    matrix.ortho(0, static_cast<float>(p->targetSize.width()), static_cast<float>(p->targetSize.height()), 0, -1, 1);
    p->updates->updateDynamicBuffer(p->uniforms, 0, 64, matrix.constData());
    const auto bytes = static_cast<quint32>(p->vertices.size() * sizeof(Vertex));
    if (bytes > 0) {
        if (!p->vertexBuffer || p->vertexBuffer->size() < bytes) {
            quint32 size = 64 * 1024;
            while (size < bytes)
                size *= 2;
            delete p->vertexBuffer;
            p->vertexBuffer = p->rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::VertexBuffer, size);
            if (!p->vertexBuffer->create()) {
                delete p->vertexBuffer;
                p->vertexBuffer = nullptr;
            }
        }
        if (p->vertexBuffer)
            p->updates->updateDynamicBuffer(p->vertexBuffer, 0, bytes, p->vertices.data());
    }

    const qreal a = clear.alphaF();
    const QColor premultipliedClear = QColor::fromRgbF(clear.redF() * a, clear.greenF() * a, clear.blueF() * a, a);
    cb->beginPass(target, premultipliedClear, QRhiDepthStencilClearValue(1.0f, 0), p->updates);
    p->updates = nullptr;
    if (p->vertexBuffer && !p->draws.empty()) {
        cb->setGraphicsPipeline(pipeline);
        cb->setViewport(
            QRhiViewport(0, 0, static_cast<float>(p->targetSize.width()), static_cast<float>(p->targetSize.height())));
        const QRhiCommandBuffer::VertexInput input(p->vertexBuffer, 0);
        cb->setVertexInput(0, 1, &input);
        const bool yUp = p->rhi->isYUpInFramebuffer();
        for (const Private::Draw &draw : p->draws) {
            cb->setShaderResources(p->bindings(draw.texture, draw.sampler));
            const QRect &s = draw.scissor;
            cb->setScissor(
                QRhiScissor(s.x(), yUp ? p->targetSize.height() - s.y() - s.height() : s.y(), s.width(), s.height()));
            cb->draw(draw.count, 1, draw.first, 0);
        }
    }
    cb->endPass();
    p->stats.drawCalls = static_cast<int>(p->draws.size());
    p->stats.vertices = static_cast<int>(p->vertices.size());
    p->endFrame();
    delete foreign;
}

QImage RhiRenderer::grab(QSGNode *root, const QSize &pixelSize, const QColor &clear, qreal scale) {
    if (pixelSize.isEmpty())
        return QImage();
    QRhi *rhi = d->rhi;
    std::unique_ptr<QRhiTexture> color(rhi->newTexture(QRhiTexture::RGBA8, pixelSize, 1,
                                                       QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    if (!color->create())
        return QImage();
    std::unique_ptr<QRhiTextureRenderTarget> target(
        rhi->newTextureRenderTarget(QRhiTextureRenderTargetDescription(QRhiColorAttachment(color.get()))));
    std::unique_ptr<QRhiRenderPassDescriptor> pass(target->newCompatibleRenderPassDescriptor());
    target->setRenderPassDescriptor(pass.get());
    if (!pass->create() || !target->create())
        return QImage();
    QRhiCommandBuffer *cb = nullptr;
    if (rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess)
        return QImage();
    render(cb, target.get(), root, clear, scale);
    QRhiReadbackResult result;
    QRhiResourceUpdateBatch *readback = rhi->nextResourceUpdateBatch();
    readback->readBackTexture(QRhiReadbackDescription(color.get()), &result);
    cb->resourceUpdate(readback);
    if (rhi->endOffscreenFrame() != QRhi::FrameOpSuccess)
        return QImage();
    const QSize size = result.pixelSize;
    if (size != pixelSize || result.data.size() < qsizetype(size.width()) * size.height() * 4)
        return QImage();
    QImage image(size, QImage::Format_RGBA8888_Premultiplied);
    const bool flip = rhi->isYUpInFramebuffer();
    for (int y = 0; y < size.height(); ++y) {
        const int row = flip ? size.height() - 1 - y : y;
        std::memcpy(image.scanLine(y), result.data.constData() + static_cast<qsizetype>(row) * size.width() * 4,
                    static_cast<size_t>(size.width()) * 4);
    }
    return image;
}

} // namespace QtQuickPrivate
