// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtQuick/qquickitem.h>

class QPainter;

class QQuickPaintedItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QSize contentsSize READ contentsSize WRITE setContentsSize NOTIFY contentsSizeChanged)
    Q_PROPERTY(QColor fillColor READ fillColor WRITE setFillColor NOTIFY fillColorChanged)
    Q_PROPERTY(qreal contentsScale READ contentsScale WRITE setContentsScale NOTIFY contentsScaleChanged)
    Q_PROPERTY(RenderTarget renderTarget READ renderTarget WRITE setRenderTarget NOTIFY renderTargetChanged)
    Q_PROPERTY(QSize textureSize READ textureSize WRITE setTextureSize NOTIFY textureSizeChanged)

public:
    enum RenderTarget { Image, FramebufferObject, InvertedYFramebufferObject };
    Q_ENUM(RenderTarget)

    enum PerformanceHint { FastFBOResizing = 0x1 };
    Q_DECLARE_FLAGS(PerformanceHints, PerformanceHint)

    explicit QQuickPaintedItem(QQuickItem *parent = nullptr);
    ~QQuickPaintedItem() override;

    void update(const QRect &rect = QRect());

    bool opaquePainting() const;
    void setOpaquePainting(bool opaque);

    bool antialiasing() const;
    void setAntialiasing(bool enable);

    bool mipmap() const;
    void setMipmap(bool enable);

    PerformanceHints performanceHints() const;
    void setPerformanceHint(PerformanceHint hint, bool enabled = true);
    void setPerformanceHints(PerformanceHints hints);

    QRectF contentsBoundingRect() const;

    QSize contentsSize() const;
    void setContentsSize(const QSize &size);
    void resetContentsSize();

    qreal contentsScale() const;
    void setContentsScale(qreal scale);

    QSize textureSize() const;
    void setTextureSize(const QSize &size);

    QColor fillColor() const;
    void setFillColor(const QColor &color);

    RenderTarget renderTarget() const;
    void setRenderTarget(RenderTarget target);

    virtual void paint(QPainter *painter) = 0;

signals:
    /*!
        This signal is emitted when the fill color changes.
    */
    void fillColorChanged() { emitSignal(&QQuickPaintedItem::fillColorChanged); }
    /*!
        This signal is emitted when the contents size changes.
    */
    void contentsSizeChanged() { emitSignal(&QQuickPaintedItem::contentsSizeChanged); }
    /*!
        This signal is emitted when the contents scale changes.
    */
    void contentsScaleChanged() { emitSignal(&QQuickPaintedItem::contentsScaleChanged); }
    /*!
        This signal is emitted when the render target changes.
    */
    void renderTargetChanged() { emitSignal(&QQuickPaintedItem::renderTargetChanged); }
    /*!
        This signal is emitted when the texture size changes.
    */
    void textureSizeChanged() { emitSignal(&QQuickPaintedItem::textureSizeChanged); }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void releaseResources() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    struct Data;
    std::unique_ptr<Data> m_p;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickPaintedItem::PerformanceHints)
