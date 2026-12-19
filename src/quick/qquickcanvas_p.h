// MIT License - see LICENSE
#pragma once

// The Canvas type of QtQuick and its "2d" context, which draws with the HTML canvas API: Context2D, CanvasGradient,
// CanvasPattern and image data.

#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtGui/qbrush.h>
#include <QtGui/qfont.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qtransform.h>
#include <QtQml/qjsvalue.h>
#include <QtQuick/qquickitem.h>

class QQuickCanvasItem;
class QTimer;

class QQuickCanvasGradient : public QObject {
    Q_OBJECT

public:
    enum Kind { Linear, Radial, Conical };

    QQuickCanvasGradient(Kind kind, const QList<qreal> &geometry, QObject *parent = nullptr);
    ~QQuickCanvasGradient() override;

    // Adds a stop at `offset`, from 0 to 1, with `color`: a color or a CSS color string.
    Q_INVOKABLE void addColorStop(qreal offset, const QVariant &color);

    QBrush brush() const;

private:
    Kind m_kind;
    QList<qreal> m_geometry;
    QGradientStops m_stops;
};

class QQuickCanvasPattern : public QObject {
    Q_OBJECT

public:
    QQuickCanvasPattern(const QImage &image, const QString &repetition, QObject *parent = nullptr);
    QQuickCanvasPattern(const QColor &color, QObject *parent = nullptr);
    ~QQuickCanvasPattern() override;

    QImage image() const { return m_image; }
    QString repetition() const { return m_repetition; }
    QColor color() const { return m_color; }

private:
    QImage m_image;
    QString m_repetition;
    QColor m_color;
};

class QQuickContext2D : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickCanvasItem *canvas READ canvas CONSTANT)
    Q_PROPERTY(QVariant fillStyle READ fillStyle WRITE setFillStyle)
    Q_PROPERTY(QVariant strokeStyle READ strokeStyle WRITE setStrokeStyle)
    Q_PROPERTY(qreal lineWidth READ lineWidth WRITE setLineWidth)
    Q_PROPERTY(QString lineCap READ lineCap WRITE setLineCap)
    Q_PROPERTY(QString lineJoin READ lineJoin WRITE setLineJoin)
    Q_PROPERTY(qreal miterLimit READ miterLimit WRITE setMiterLimit)
    Q_PROPERTY(qreal lineDashOffset READ lineDashOffset WRITE setLineDashOffset)
    Q_PROPERTY(qreal globalAlpha READ globalAlpha WRITE setGlobalAlpha)
    Q_PROPERTY(QString globalCompositeOperation READ globalCompositeOperation WRITE setGlobalCompositeOperation)
    Q_PROPERTY(QString font READ font WRITE setFont)
    Q_PROPERTY(QString textAlign READ textAlign WRITE setTextAlign)
    Q_PROPERTY(QString textBaseline READ textBaseline WRITE setTextBaseline)
    Q_PROPERTY(QVariant shadowColor READ shadowColor WRITE setShadowColor)
    Q_PROPERTY(qreal shadowBlur READ shadowBlur WRITE setShadowBlur)
    Q_PROPERTY(qreal shadowOffsetX READ shadowOffsetX WRITE setShadowOffsetX)
    Q_PROPERTY(qreal shadowOffsetY READ shadowOffsetY WRITE setShadowOffsetY)
    Q_PROPERTY(int fillRule READ fillRule WRITE setFillRule)

public:
    explicit QQuickContext2D(QQuickCanvasItem *canvas);
    ~QQuickContext2D() override;

    QQuickCanvasItem *canvas() const { return m_canvas; }

    QVariant fillStyle() const { return m_state.fill.value; }
    void setFillStyle(const QVariant &style);
    QVariant strokeStyle() const { return m_state.stroke.value; }
    void setStrokeStyle(const QVariant &style);
    qreal lineWidth() const { return m_state.lineWidth; }
    void setLineWidth(qreal width);
    QString lineCap() const;
    void setLineCap(const QString &cap);
    QString lineJoin() const;
    void setLineJoin(const QString &join);
    qreal miterLimit() const { return m_state.miterLimit; }
    void setMiterLimit(qreal limit);
    qreal lineDashOffset() const { return m_state.dashOffset; }
    void setLineDashOffset(qreal offset);
    qreal globalAlpha() const { return m_state.alpha; }
    void setGlobalAlpha(qreal alpha);
    QString globalCompositeOperation() const { return m_state.compositeName; }
    void setGlobalCompositeOperation(const QString &operation);
    QString font() const { return m_state.fontString; }
    void setFont(const QString &font);
    QString textAlign() const { return m_state.textAlign; }
    void setTextAlign(const QString &align);
    QString textBaseline() const { return m_state.textBaseline; }
    void setTextBaseline(const QString &baseline);
    QVariant shadowColor() const;
    void setShadowColor(const QVariant &color);
    qreal shadowBlur() const { return m_state.shadowBlur; }
    void setShadowBlur(qreal blur);
    qreal shadowOffsetX() const { return m_state.shadowOffset.x(); }
    void setShadowOffsetX(qreal x);
    qreal shadowOffsetY() const { return m_state.shadowOffset.y(); }
    void setShadowOffsetY(qreal y);
    int fillRule() const { return m_state.fillRule; }
    void setFillRule(int rule);

    // The state.
    Q_INVOKABLE void save();
    Q_INVOKABLE void restore();
    Q_INVOKABLE void reset();

    // The transformation.
    Q_INVOKABLE void scale(qreal x, qreal y);
    Q_INVOKABLE void rotate(qreal angle);
    Q_INVOKABLE void translate(qreal x, qreal y);
    Q_INVOKABLE void transform(qreal a, qreal b, qreal c, qreal d, qreal e, qreal f);
    Q_INVOKABLE void setTransform(qreal a, qreal b, qreal c, qreal d, qreal e, qreal f);
    Q_INVOKABLE void resetTransform();
    Q_INVOKABLE void shear(qreal sh, qreal sv);

    // Rectangles.
    Q_INVOKABLE void clearRect(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE void fillRect(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE void strokeRect(qreal x, qreal y, qreal w, qreal h);

    // The current path.
    Q_INVOKABLE void beginPath();
    Q_INVOKABLE void closePath();
    Q_INVOKABLE void moveTo(qreal x, qreal y);
    Q_INVOKABLE void lineTo(qreal x, qreal y);
    Q_INVOKABLE void quadraticCurveTo(qreal cpx, qreal cpy, qreal x, qreal y);
    Q_INVOKABLE void bezierCurveTo(qreal cp1x, qreal cp1y, qreal cp2x, qreal cp2y, qreal x, qreal y);
    Q_INVOKABLE void arcTo(qreal x1, qreal y1, qreal x2, qreal y2, qreal radius);
    Q_INVOKABLE void arc(qreal x, qreal y, qreal radius, qreal startAngle, qreal endAngle);
    Q_INVOKABLE void arc(qreal x, qreal y, qreal radius, qreal startAngle, qreal endAngle, bool anticlockwise);
    Q_INVOKABLE void rect(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE void roundedRect(qreal x, qreal y, qreal w, qreal h, qreal xRadius, qreal yRadius);
    Q_INVOKABLE void ellipse(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE void text(const QString &text, qreal x, qreal y);
    Q_INVOKABLE void fill();
    Q_INVOKABLE void stroke();
    Q_INVOKABLE void clip();
    Q_INVOKABLE bool isPointInPath(qreal x, qreal y) const;

    // Text.
    Q_INVOKABLE void fillText(const QString &text, qreal x, qreal y);
    Q_INVOKABLE void fillText(const QString &text, qreal x, qreal y, qreal maxWidth);
    Q_INVOKABLE void strokeText(const QString &text, qreal x, qreal y);
    Q_INVOKABLE void strokeText(const QString &text, qreal x, qreal y, qreal maxWidth);
    Q_INVOKABLE QVariantMap measureText(const QString &text) const;

    // Images and pixels.
    Q_INVOKABLE void drawImage(const QVariant &image, qreal dx, qreal dy);
    Q_INVOKABLE void drawImage(const QVariant &image, qreal dx, qreal dy, qreal dw, qreal dh);
    Q_INVOKABLE void drawImage(const QVariant &image, qreal sx, qreal sy, qreal sw, qreal sh, qreal dx, qreal dy,
                               qreal dw, qreal dh);
    Q_INVOKABLE QVariantMap createImageData(const QVariant &imageData) const;
    Q_INVOKABLE QVariantMap createImageData(qreal sw, qreal sh) const;
    Q_INVOKABLE QVariantMap getImageData(qreal sx, qreal sy, qreal sw, qreal sh) const;
    Q_INVOKABLE void putImageData(const QVariant &imageData, qreal dx, qreal dy);
    Q_INVOKABLE void putImageData(const QVariant &imageData, qreal dx, qreal dy, qreal dirtyX, qreal dirtyY,
                                  qreal dirtyWidth, qreal dirtyHeight);

    // Gradients, patterns and dashes.
    Q_INVOKABLE QQuickCanvasGradient *createLinearGradient(qreal x0, qreal y0, qreal x1, qreal y1);
    Q_INVOKABLE QQuickCanvasGradient *createRadialGradient(qreal x0, qreal y0, qreal r0, qreal x1, qreal y1, qreal r1);
    Q_INVOKABLE QQuickCanvasGradient *createConicalGradient(qreal x, qreal y, qreal angle);
    Q_INVOKABLE QQuickCanvasPattern *createPattern(const QVariant &image, const QVariant &repetition);
    Q_INVOKABLE void setLineDash(const QVariant &segments);
    Q_INVOKABLE QVariantList getLineDash() const;

    // What has been drawn, in device pixels.
    const QImage &image() const { return m_image; }
    qreal devicePixelRatio() const { return m_dpr; }
    // Makes the drawing `size` (in canvas units) at `dpr` device pixels each; a new size clears it.
    void resize(const QSize &size, qreal dpr);

private:
    struct Style {
        QVariant value;
        QBrush brush;
        QPointer<QQuickCanvasGradient> gradient;
        QImage pattern;
        QString repetition;
    };
    struct State {
        QTransform transform;
        Style fill;
        Style stroke;
        qreal lineWidth = 1;
        Qt::PenCapStyle cap = Qt::FlatCap;
        Qt::PenJoinStyle join = Qt::MiterJoin;
        qreal miterLimit = 10;
        QList<qreal> dashes;
        qreal dashOffset = 0;
        qreal alpha = 1;
        QPainter::CompositionMode composite = QPainter::CompositionMode_SourceOver;
        QString compositeName = QStringLiteral("source-over");
        QString fontString = QStringLiteral("10px sans-serif");
        QFont font;
        QString textAlign = QStringLiteral("start");
        QString textBaseline = QStringLiteral("alphabetic");
        QColor shadowColor = QColor(0, 0, 0, 0);
        qreal shadowBlur = 0;
        QPointF shadowOffset;
        QPainterPath clip;
        bool hasClip = false;
        int fillRule = Qt::WindingFill;
    };

    bool setStyle(Style *style, const QVariant &value);
    QBrush brushOf(const Style &style) const;
    QTransform deviceTransform() const;
    bool begin(QPainter *painter);
    QPen strokePen() const;
    void drawPath(const QPainterPath &userPath, const Style &style, bool stroke);
    template <typename Draw> void withShadow(QPainter *painter, Draw draw);
    void appendToPath(const QPainterPath &piece);
    void ensureSubpath(qreal x, qreal y);
    QPointF userCurrentPoint() const;
    QPainterPath textPath(const QString &text, qreal x, qreal y, qreal maxWidth) const;
    QImage sourceImage(const QVariant &image, qreal *dpr) const;
    void changed();

    QQuickCanvasItem *m_canvas;
    QImage m_image;
    qreal m_dpr = 1;
    State m_state;
    QList<State> m_stack;
    QPainterPath m_path; // in device pixels
    bool m_hasCurrent = false;
};

class QQuickCanvasItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool available READ isAvailable NOTIFY availableChanged)
    Q_PROPERTY(QString contextType READ contextType WRITE setContextType NOTIFY contextTypeChanged)
    Q_PROPERTY(QQuickContext2D *context READ context NOTIFY contextChanged)
    Q_PROPERTY(QSizeF canvasSize READ canvasSize WRITE setCanvasSize NOTIFY canvasSizeChanged)
    Q_PROPERTY(QSize tileSize READ tileSize WRITE setTileSize NOTIFY tileSizeChanged)
    Q_PROPERTY(QRectF canvasWindow READ canvasWindow WRITE setCanvasWindow NOTIFY canvasWindowChanged)
    Q_PROPERTY(RenderTarget renderTarget READ renderTarget WRITE setRenderTarget NOTIFY renderTargetChanged)
    Q_PROPERTY(RenderStrategy renderStrategy READ renderStrategy WRITE setRenderStrategy NOTIFY renderStrategyChanged)

public:
    enum RenderTarget { Image, FramebufferObject };
    Q_ENUM(RenderTarget)
    enum RenderStrategy { Immediate, Threaded, Cooperative };
    Q_ENUM(RenderStrategy)

    explicit QQuickCanvasItem(QQuickItem *parent = nullptr);
    ~QQuickCanvasItem() override;

    bool isAvailable() const { return m_available; }
    QString contextType() const { return m_contextType; }
    void setContextType(const QString &type);
    QQuickContext2D *context() const { return m_context; }
    QSizeF canvasSize() const;
    void setCanvasSize(const QSizeF &size);
    QSize tileSize() const;
    void setTileSize(const QSize &size);
    QRectF canvasWindow() const;
    void setCanvasWindow(const QRectF &window);
    RenderTarget renderTarget() const { return m_renderTarget; }
    void setRenderTarget(RenderTarget target);
    RenderStrategy renderStrategy() const { return m_renderStrategy; }
    void setRenderStrategy(RenderStrategy strategy);

    Q_INVOKABLE QQuickContext2D *getContext(const QString &contextId);
    Q_INVOKABLE void requestPaint();
    Q_INVOKABLE void markDirty(const QRectF &dirtyRect);
    Q_INVOKABLE void markDirty();
    Q_INVOKABLE bool save(const QString &filename) const;
    Q_INVOKABLE QString toDataURL() const;
    Q_INVOKABLE QString toDataURL(const QString &mimeType) const;
    Q_INVOKABLE void loadImage(const QUrl &url);
    Q_INVOKABLE void unloadImage(const QUrl &url);
    Q_INVOKABLE bool isImageLoaded(const QUrl &url) const;
    Q_INVOKABLE bool isImageLoading(const QUrl &url) const;
    Q_INVOKABLE bool isImageError(const QUrl &url) const;
    Q_INVOKABLE int requestAnimationFrame(const QJSValue &callback);
    Q_INVOKABLE void cancelRequestAnimationFrame(int handle);

    // An image loaded with loadImage(), or loaded now from `url`; null if it cannot be read.
    QImage image(const QUrl &url) const;
    QUrl resolvedUrl(const QUrl &url) const;

signals:
    void paint(const QRect &region) { emitSignal(&QQuickCanvasItem::paint, region); }
    void painted() { emitSignal(&QQuickCanvasItem::painted); }
    void imageLoaded() { emitSignal(&QQuickCanvasItem::imageLoaded); }
    void availableChanged() { emitSignal(&QQuickCanvasItem::availableChanged); }
    void contextTypeChanged() { emitSignal(&QQuickCanvasItem::contextTypeChanged); }
    void contextChanged() { emitSignal(&QQuickCanvasItem::contextChanged); }
    void canvasSizeChanged() { emitSignal(&QQuickCanvasItem::canvasSizeChanged); }
    void tileSizeChanged() { emitSignal(&QQuickCanvasItem::tileSizeChanged); }
    void canvasWindowChanged() { emitSignal(&QQuickCanvasItem::canvasWindowChanged); }
    void renderTargetChanged() { emitSignal(&QQuickCanvasItem::renderTargetChanged); }
    void renderStrategyChanged() { emitSignal(&QQuickCanvasItem::renderStrategyChanged); }

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void updatePolish() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    friend class QQuickContext2D;
    void updateAvailable();
    void syncContextSize();
    void contentChanged();
    void runAnimationFrames();
    QSize pixelSize() const;

    QQuickContext2D *m_context = nullptr;
    QString m_contextType;
    QSizeF m_canvasSize;
    bool m_canvasSizeSet = false;
    QSize m_tileSize;
    QRectF m_canvasWindow;
    bool m_canvasWindowSet = false;
    RenderTarget m_renderTarget = Image;
    RenderStrategy m_renderStrategy = Immediate;
    bool m_available = false;
    QRectF m_dirty;
    bool m_paintRequested = false;
    QHash<QString, QImage> m_images;
    QHash<QString, bool> m_imageErrors;
    QHash<int, QJSValue> m_frameCallbacks;
    int m_nextFrameHandle = 1;
    QTimer *m_frameTimer = nullptr;
};
