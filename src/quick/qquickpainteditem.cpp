// MIT License - see LICENSE
#include <QtQuick/qquickwindow.h>
#include <QtQuick/qquickpainteditem.h>

#include "qsgpainternode_p.h"

#include <QtGui/qpainter.h>

#include <cmath>

struct QQuickPaintedItem::Data {
    QSize contentsSize;
    qreal contentsScale = 1;
    QSize textureSize;
    QColor fillColor = Qt::transparent;
    QQuickPaintedItem::RenderTarget target = QQuickPaintedItem::Image;
    QQuickPaintedItem::PerformanceHints hints;
    bool opaque = false;
    bool antialiasing = false;
    bool mipmap = false;
};

/*!
    \class QQuickPaintedItem
    \inmodule NtQuick
    \since Nt 6.4
    \brief The QQuickPaintedItem class is an item that draws itself with QPainter.

    Subclasses implement paint(). The item paints into an image the size of the item, which the scene graph
    draws; call update() to have paint() called again.

    \code
    class Clock : public QQuickPaintedItem {
    public:
        void paint(QPainter *painter) override {
            painter->setPen(Qt::black);
            painter->drawEllipse(contentsBoundingRect());
        }
    };
    \endcode

    \differences
    Every render target paints into an image; framebuffer objects are not used.
    \enddifferences
*/

/*!
    \enum QQuickPaintedItem::RenderTarget

    What the item paints into. Nt paints into an image for all of them.

    \value Image An image.
    \value FramebufferObject A framebuffer object.
    \value InvertedYFramebufferObject A framebuffer object with Y upside down.
*/

/*!
    \enum QQuickPaintedItem::PerformanceHint

    Hints on painting quickly.

    \value FastFBOResizing Resize framebuffer objects in large steps; ignored by Nt.
*/

/*!
    Constructs a painted item in \a parent.
*/
QQuickPaintedItem::QQuickPaintedItem(QQuickItem *parent) : QQuickItem(parent), m_p(std::make_unique<Data>()) {
    setFlag(ItemHasContents);
}

/*!
    Destroys the item.
*/
QQuickPaintedItem::~QQuickPaintedItem() = default;

/*!
    Asks for paint() to be called before the next frame. \a rect, the part to paint again, is accepted for
    compatibility: the whole item is painted.
*/
void QQuickPaintedItem::update(const QRect &rect) {
    (void)rect;
    QQuickItem::update();
}

/*!
    Returns \c true if paint() covers every pixel of the item with opaque color.
*/
bool QQuickPaintedItem::opaquePainting() const { return m_p->opaque; }

/*!
    Says that paint() covers every pixel with opaque color if \a opaque is \c true.
*/
void QQuickPaintedItem::setOpaquePainting(bool opaque) {
    m_p->opaque = opaque;
    update();
}

/*!
    Returns \c true if the painter antialiases.
*/
bool QQuickPaintedItem::antialiasing() const { return m_p->antialiasing; }

/*!
    Makes the painter antialias if \a enable is \c true.
*/
void QQuickPaintedItem::setAntialiasing(bool enable) {
    m_p->antialiasing = enable;
    update();
}

/*!
    Returns \c true if the image has mipmaps.
*/
bool QQuickPaintedItem::mipmap() const { return m_p->mipmap; }

/*!
    Asks for mipmaps if \a enable is \c true; Nt draws the image smoothed instead.
*/
void QQuickPaintedItem::setMipmap(bool enable) {
    m_p->mipmap = enable;
    update();
}

/*!
    Returns the performance hints.
*/
QQuickPaintedItem::PerformanceHints QQuickPaintedItem::performanceHints() const { return m_p->hints; }

/*!
    Sets the performance \a hint if \a enabled is \c true, and clears it otherwise.
*/
void QQuickPaintedItem::setPerformanceHint(PerformanceHint hint, bool enabled) { m_p->hints.setFlag(hint, enabled); }

/*!
    Sets the performance hints to \a hints.
*/
void QQuickPaintedItem::setPerformanceHints(PerformanceHints hints) { m_p->hints = hints; }

/*!
    Returns the rectangle paint() paints in: the item's bounds, or the contents size scaled, whichever is
    larger.
*/
QRectF QQuickPaintedItem::contentsBoundingRect() const {
    const qreal w = std::max(width(), m_p->contentsSize.width() * m_p->contentsScale);
    const qreal h = std::max(height(), m_p->contentsSize.height() * m_p->contentsScale);
    return {0, 0, w, h};
}

/*!
    Returns the size of the contents.
*/
QSize QQuickPaintedItem::contentsSize() const { return m_p->contentsSize; }

/*!
    Sets the size of the contents to \a size.
*/
void QQuickPaintedItem::setContentsSize(const QSize &size) {
    if (m_p->contentsSize == size)
        return;
    m_p->contentsSize = size;
    update();
    emit contentsSizeChanged();
}

/*!
    Sets the size of the contents to that of the item.
*/
void QQuickPaintedItem::resetContentsSize() { setContentsSize(QSize(qRound(width()), qRound(height()))); }

/*!
    Returns the scale of the contents.
*/
qreal QQuickPaintedItem::contentsScale() const { return m_p->contentsScale; }

/*!
    Scales the contents by \a scale.
*/
void QQuickPaintedItem::setContentsScale(qreal scale) {
    if (qFuzzyCompare(m_p->contentsScale, scale))
        return;
    m_p->contentsScale = scale;
    update();
    emit contentsScaleChanged();
}

/*!
    Returns the size of the image painted into, or an invalid size to follow the item.
*/
QSize QQuickPaintedItem::textureSize() const { return m_p->textureSize; }

/*!
    Paints into an image of \a size, or of the item's size when \a size is invalid.
*/
void QQuickPaintedItem::setTextureSize(const QSize &size) {
    if (m_p->textureSize == size)
        return;
    m_p->textureSize = size;
    update();
    emit textureSizeChanged();
}

/*!
    Returns the color the image is filled with before paint().
*/
QColor QQuickPaintedItem::fillColor() const { return m_p->fillColor; }

/*!
    Fills the image with \a color before paint().
*/
void QQuickPaintedItem::setFillColor(const QColor &color) {
    if (m_p->fillColor == color)
        return;
    m_p->fillColor = color;
    update();
    emit fillColorChanged();
}

/*!
    Returns what the item paints into.
*/
QQuickPaintedItem::RenderTarget QQuickPaintedItem::renderTarget() const { return m_p->target; }

/*!
    Paints into \a target; Nt paints into an image for every target.
*/
void QQuickPaintedItem::setRenderTarget(RenderTarget target) {
    if (m_p->target == target)
        return;
    m_p->target = target;
    update();
    emit renderTargetChanged();
}

/*!
    \fn void QQuickPaintedItem::paint(QPainter *painter)
    Paints the item with \a painter, in the item's coordinates.
*/

/*!
    \reimp
*/
QSGNode *QQuickPaintedItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) {
    (void)data;
    if (width() <= 0 || height() <= 0) {
        delete oldNode;
        return nullptr;
    }
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const QSize size =
        m_p->textureSize.isValid() && !m_p->textureSize.isEmpty()
            ? m_p->textureSize
            : QSize(static_cast<int>(std::ceil(width() * dpr)), static_cast<int>(std::ceil(height() * dpr)));
    QImage image(size, m_p->opaque ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied);
    image.fill(m_p->fillColor.isValid() ? m_p->fillColor : QColor(Qt::transparent));
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, m_p->antialiasing);
        painter.scale(size.width() / width(), size.height() / height());
        if (!qFuzzyCompare(m_p->contentsScale, 1.0))
            painter.scale(m_p->contentsScale, m_p->contentsScale);
        paint(&painter);
    }
    auto *node = dynamic_cast<QtQuickPrivate::ImageNode *>(oldNode);
    if (!node) {
        delete oldNode;
        node = new QtQuickPrivate::ImageNode;
        node->setOwnsTexture(true);
    }
    node->setTexture(new QtQuickPrivate::PlainTexture(image, !m_p->opaque));
    node->setRect(boundingRect());
    node->setSourceRect(QRectF());
    node->setFiltering(smooth() ? QSGTexture::Linear : QSGTexture::Nearest);
    return node;
}

/*!
    \reimp
*/
void QQuickPaintedItem::releaseResources() { QQuickItem::releaseResources(); }

/*!
    \reimp
*/
void QQuickPaintedItem::itemChange(ItemChange change, const ItemChangeData &value) {
    if (change == ItemDevicePixelRatioHasChanged)
        update();
    QQuickItem::itemChange(change, value);
}

#include "moc_qquickpainteditem.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
