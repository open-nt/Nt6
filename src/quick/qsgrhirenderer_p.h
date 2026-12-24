// MIT License - see LICENSE
#pragma once

// The GPU backend of Nt Quick's scene graph: a renderer that draws a tree of nodes with QRhi.
//
// It walks the tree in paint order and turns each node into triangles in device pixels, with one vertex format (a
// position, a texture coordinate and a premultiplied color) and one pipeline (the color times a texture), so that
// draws that follow each other with the same texture and clip merge into one draw call. Rectangles, images and
// geometry with the flat color, vertex color and texture materials are drawn as triangles. Rectangular clips that
// stay axis aligned are scissor rectangles. A node that paints with QPainter is rasterized into a texture of the
// part of the target it covers, which is kept while the node and its scale and rotation stay the same (see
// QtQuickPrivate::PainterNode); a painter node with no bounds, a clip that is not a rectangle in device pixels, and
// geometry drawn as lines or points are painted with QPainter into a picture of the target, a "segment", that is
// drawn as one texture before whatever the GPU draws next, so that the order of the nodes is kept.

#include <QtCore/qrect.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>

#include <memory>

class QPainter;
class QRhi;
class QRhiCommandBuffer;
class QRhiRenderTarget;
class QSGNode;

namespace QtQuickPrivate {

class RhiRenderer {
public:
    // What the last frame did, for tests and for tuning.
    struct Stats {
        int drawCalls = 0;  // draw calls recorded
        int vertices = 0;   // vertices uploaded
        int rasterized = 0; // painter nodes with bounds that were rasterized
        int cached = 0;     // painter nodes with bounds drawn from the texture of an earlier frame
        int segments = 0;   // pictures painted with QPainter for the nodes the GPU does not draw itself
        int solidFills = 0; // painter nodes drawn as a rectangle of one color
        int culled = 0;     // items passed over with their children, as out of sight
        int textures = 0;   // textures held by the renderer at the end of the frame
    };

    explicit RhiRenderer(QRhi *rhi);
    ~RhiRenderer();
    RhiRenderer(const RhiRenderer &) = delete;
    RhiRenderer &operator=(const RhiRenderer &) = delete;

    // The painter that painter nodes are painted with, stored in *slot while they paint (and nullptr after), so that
    // QSGRendererInterface::PainterResource can give it.
    void setPainterSlot(QPainter **slot);

    // Records a frame of the tree under root into target, in a render pass that clears target to clear (a color that
    // is not premultiplied). The scene is scaled by scale (the device pixel ratio). The command buffer must be in a
    // frame and outside a pass.
    void render(QRhiCommandBuffer *cb, QRhiRenderTarget *target, QSGNode *root, const QColor &clear, qreal scale);

    // Renders the tree under root into a texture of pixelSize in an offscreen frame and returns it as an image
    // (Format_RGBA8888_Premultiplied), or a null image if it cannot be drawn.
    QImage grab(QSGNode *root, const QSize &pixelSize, const QColor &clear, qreal scale);

    // Frees the textures and buffers kept between frames.
    void releaseResources();

    const Stats &lastStats() const;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace QtQuickPrivate
