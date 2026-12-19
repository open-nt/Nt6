// MIT License - see LICENSE
#pragma once

// QtQuick.Shapes: Shape, ShapePath and the gradients that fill them.

#include "qquickpath_p.h"
#include "qquickrectangle_p.h"

#include <QtCore/qpointer.h>
#include <QtGui/qbrush.h>
#include <QtGui/qpen.h>
#include <QtQuick/qquickitem.h>

class QQuickShape;

namespace QtQuickPrivate {
// A radial gradient between a focal circle and a centre circle, with the stops and spread of `stopsFrom`.
QBrush twoCircleRadialBrush(const QPointF &centre, qreal centreRadius, const QPointF &focal, qreal focalRadius,
                            QGradient *stopsFrom);
} // namespace QtQuickPrivate

// The gradients of QtQuick.Shapes, which are Gradients with a geometry.
class QQuickShapeGradient : public QQuickGradient {
    Q_OBJECT
    Q_PROPERTY(SpreadMode spread READ spread WRITE setSpread NOTIFY spreadChanged)

public:
    enum SpreadMode { PadSpread, ReflectSpread, RepeatSpread };
    Q_ENUM(SpreadMode)

    explicit QQuickShapeGradient(QObject *parent = nullptr);
    ~QQuickShapeGradient() override;
    SpreadMode spread() const { return m_spread; }
    void setSpread(SpreadMode mode);

    // The gradient as a brush, in the coordinates of the shape.
    virtual QBrush brush() const;

signals:
    void spreadChanged() { emitSignal(&QQuickShapeGradient::spreadChanged); }

protected:
    void fill(QGradient *gradient) const;
    void notify();

private:
    SpreadMode m_spread = PadSpread;
};

class QQuickShapeLinearGradient : public QQuickShapeGradient {
    Q_OBJECT
    Q_PROPERTY(qreal x1 READ x1 WRITE setX1 NOTIFY x1Changed)
    Q_PROPERTY(qreal y1 READ y1 WRITE setY1 NOTIFY y1Changed)
    Q_PROPERTY(qreal x2 READ x2 WRITE setX2 NOTIFY x2Changed)
    Q_PROPERTY(qreal y2 READ y2 WRITE setY2 NOTIFY y2Changed)
    Q_CLASSINFO("DefaultProperty", "stops")

public:
    explicit QQuickShapeLinearGradient(QObject *parent = nullptr);
    ~QQuickShapeLinearGradient() override;
    qreal x1() const { return m_v[0]; }
    void setX1(qreal v) { set(0, v); }
    qreal y1() const { return m_v[1]; }
    void setY1(qreal v) { set(1, v); }
    qreal x2() const { return m_v[2]; }
    void setX2(qreal v) { set(2, v); }
    qreal y2() const { return m_v[3]; }
    void setY2(qreal v) { set(3, v); }
    QBrush brush() const override;

signals:
    void x1Changed() { emitSignal(&QQuickShapeLinearGradient::x1Changed); }
    void y1Changed() { emitSignal(&QQuickShapeLinearGradient::y1Changed); }
    void x2Changed() { emitSignal(&QQuickShapeLinearGradient::x2Changed); }
    void y2Changed() { emitSignal(&QQuickShapeLinearGradient::y2Changed); }

private:
    void set(int index, qreal value);
    qreal m_v[4] = {0, 0, 0, 0};
};

class QQuickShapeRadialGradient : public QQuickShapeGradient {
    Q_OBJECT
    Q_PROPERTY(qreal centerX READ centerX WRITE setCenterX NOTIFY centerXChanged)
    Q_PROPERTY(qreal centerY READ centerY WRITE setCenterY NOTIFY centerYChanged)
    Q_PROPERTY(qreal centerRadius READ centerRadius WRITE setCenterRadius NOTIFY centerRadiusChanged)
    Q_PROPERTY(qreal focalX READ focalX WRITE setFocalX NOTIFY focalXChanged)
    Q_PROPERTY(qreal focalY READ focalY WRITE setFocalY NOTIFY focalYChanged)
    Q_PROPERTY(qreal focalRadius READ focalRadius WRITE setFocalRadius NOTIFY focalRadiusChanged)
    Q_CLASSINFO("DefaultProperty", "stops")

public:
    explicit QQuickShapeRadialGradient(QObject *parent = nullptr);
    ~QQuickShapeRadialGradient() override;
    qreal centerX() const { return m_v[0]; }
    void setCenterX(qreal v) { set(0, v); }
    qreal centerY() const { return m_v[1]; }
    void setCenterY(qreal v) { set(1, v); }
    qreal centerRadius() const { return m_v[2]; }
    void setCenterRadius(qreal v) { set(2, v); }
    qreal focalX() const { return m_v[3]; }
    void setFocalX(qreal v) { set(3, v); }
    qreal focalY() const { return m_v[4]; }
    void setFocalY(qreal v) { set(4, v); }
    qreal focalRadius() const { return m_v[5]; }
    void setFocalRadius(qreal v) { set(5, v); }
    QBrush brush() const override;

signals:
    void centerXChanged() { emitSignal(&QQuickShapeRadialGradient::centerXChanged); }
    void centerYChanged() { emitSignal(&QQuickShapeRadialGradient::centerYChanged); }
    void centerRadiusChanged() { emitSignal(&QQuickShapeRadialGradient::centerRadiusChanged); }
    void focalXChanged() { emitSignal(&QQuickShapeRadialGradient::focalXChanged); }
    void focalYChanged() { emitSignal(&QQuickShapeRadialGradient::focalYChanged); }
    void focalRadiusChanged() { emitSignal(&QQuickShapeRadialGradient::focalRadiusChanged); }

private:
    void set(int index, qreal value);
    qreal m_v[6] = {0, 0, 0, 0, 0, 0};
};

class QQuickShapeConicalGradient : public QQuickShapeGradient {
    Q_OBJECT
    Q_PROPERTY(qreal centerX READ centerX WRITE setCenterX NOTIFY centerXChanged)
    Q_PROPERTY(qreal centerY READ centerY WRITE setCenterY NOTIFY centerYChanged)
    Q_PROPERTY(qreal angle READ angle WRITE setAngle NOTIFY angleChanged)
    Q_CLASSINFO("DefaultProperty", "stops")

public:
    explicit QQuickShapeConicalGradient(QObject *parent = nullptr);
    ~QQuickShapeConicalGradient() override;
    qreal centerX() const { return m_v[0]; }
    void setCenterX(qreal v) { set(0, v); }
    qreal centerY() const { return m_v[1]; }
    void setCenterY(qreal v) { set(1, v); }
    qreal angle() const { return m_v[2]; }
    void setAngle(qreal v) { set(2, v); }
    QBrush brush() const override;

signals:
    void centerXChanged() { emitSignal(&QQuickShapeConicalGradient::centerXChanged); }
    void centerYChanged() { emitSignal(&QQuickShapeConicalGradient::centerYChanged); }
    void angleChanged() { emitSignal(&QQuickShapeConicalGradient::angleChanged); }

private:
    void set(int index, qreal value);
    qreal m_v[3] = {0, 0, 0};
};

class QQuickShapePath : public QQuickPath {
    Q_OBJECT
    Q_PROPERTY(QColor strokeColor READ strokeColor WRITE setStrokeColor NOTIFY strokeColorChanged)
    Q_PROPERTY(qreal strokeWidth READ strokeWidth WRITE setStrokeWidth NOTIFY strokeWidthChanged)
    Q_PROPERTY(QColor fillColor READ fillColor WRITE setFillColor NOTIFY fillColorChanged)
    Q_PROPERTY(FillRule fillRule READ fillRule WRITE setFillRule NOTIFY fillRuleChanged)
    Q_PROPERTY(JoinStyle joinStyle READ joinStyle WRITE setJoinStyle NOTIFY joinStyleChanged)
    Q_PROPERTY(int miterLimit READ miterLimit WRITE setMiterLimit NOTIFY miterLimitChanged)
    Q_PROPERTY(CapStyle capStyle READ capStyle WRITE setCapStyle NOTIFY capStyleChanged)
    Q_PROPERTY(StrokeStyle strokeStyle READ strokeStyle WRITE setStrokeStyle NOTIFY strokeStyleChanged)
    Q_PROPERTY(qreal dashOffset READ dashOffset WRITE setDashOffset NOTIFY dashOffsetChanged)
    Q_PROPERTY(QList<qreal> dashPattern READ dashPattern WRITE setDashPattern NOTIFY dashPatternChanged)
    Q_PROPERTY(QQuickShapeGradient *fillGradient READ fillGradient WRITE setFillGradient RESET resetFillGradient)
    Q_PROPERTY(PathHints pathHints READ pathHints WRITE setPathHints NOTIFY pathHintsChanged)
    Q_PROPERTY(QQuickItem *fillItem READ fillItem WRITE setFillItem NOTIFY fillItemChanged)
    Q_CLASSINFO("DefaultProperty", "pathElements")

public:
    enum FillRule { OddEvenFill = Qt::OddEvenFill, WindingFill = Qt::WindingFill };
    Q_ENUM(FillRule)
    enum JoinStyle { MiterJoin = Qt::MiterJoin, BevelJoin = Qt::BevelJoin, RoundJoin = Qt::RoundJoin };
    Q_ENUM(JoinStyle)
    enum CapStyle { FlatCap = Qt::FlatCap, SquareCap = Qt::SquareCap, RoundCap = Qt::RoundCap };
    Q_ENUM(CapStyle)
    enum StrokeStyle { SolidLine = Qt::SolidLine, DashLine = Qt::DashLine };
    Q_ENUM(StrokeStyle)
    enum PathHint {
        PathLinear = 0x1,
        PathQuadratic = 0x2,
        PathConvex = 0x4,
        PathFillOnRight = 0x8,
        PathSolid = 0x10,
        PathNonIntersecting = 0x20,
        PathNonOverlappingControlPointTriangles = 0x40
    };
    Q_DECLARE_FLAGS(PathHints, PathHint)
    Q_FLAG(PathHints)

    explicit QQuickShapePath(QObject *parent = nullptr);
    ~QQuickShapePath() override;

    QColor strokeColor() const { return m_strokeColor; }
    void setStrokeColor(const QColor &color);
    qreal strokeWidth() const { return m_strokeWidth; }
    void setStrokeWidth(qreal width);
    QColor fillColor() const { return m_fillColor; }
    void setFillColor(const QColor &color);
    FillRule fillRule() const { return m_fillRule; }
    void setFillRule(FillRule rule);
    JoinStyle joinStyle() const { return m_joinStyle; }
    void setJoinStyle(JoinStyle style);
    int miterLimit() const { return m_miterLimit; }
    void setMiterLimit(int limit);
    CapStyle capStyle() const { return m_capStyle; }
    void setCapStyle(CapStyle style);
    StrokeStyle strokeStyle() const { return m_strokeStyle; }
    void setStrokeStyle(StrokeStyle style);
    qreal dashOffset() const { return m_dashOffset; }
    void setDashOffset(qreal offset);
    QList<qreal> dashPattern() const { return m_dashPattern; }
    void setDashPattern(const QList<qreal> &pattern);
    QQuickShapeGradient *fillGradient() const { return m_fillGradient; }
    void setFillGradient(QQuickShapeGradient *gradient);
    void resetFillGradient() { setFillGradient(nullptr); }
    PathHints pathHints() const { return m_pathHints; }
    void setPathHints(PathHints hints);
    QQuickItem *fillItem() const { return m_fillItem; }
    void setFillItem(QQuickItem *item);

    // What the path draws with: no brush or no pen when it does not fill or does not stroke.
    QBrush fillBrush() const;
    QPen strokePen() const;
    bool hasStroke() const;

signals:
    void shapePathChanged() { emitSignal(&QQuickShapePath::shapePathChanged); }
    void strokeColorChanged() { emitSignal(&QQuickShapePath::strokeColorChanged); }
    void strokeWidthChanged() { emitSignal(&QQuickShapePath::strokeWidthChanged); }
    void fillColorChanged() { emitSignal(&QQuickShapePath::fillColorChanged); }
    void fillRuleChanged() { emitSignal(&QQuickShapePath::fillRuleChanged); }
    void joinStyleChanged() { emitSignal(&QQuickShapePath::joinStyleChanged); }
    void miterLimitChanged() { emitSignal(&QQuickShapePath::miterLimitChanged); }
    void capStyleChanged() { emitSignal(&QQuickShapePath::capStyleChanged); }
    void strokeStyleChanged() { emitSignal(&QQuickShapePath::strokeStyleChanged); }
    void dashOffsetChanged() { emitSignal(&QQuickShapePath::dashOffsetChanged); }
    void dashPatternChanged() { emitSignal(&QQuickShapePath::dashPatternChanged); }
    void pathHintsChanged() { emitSignal(&QQuickShapePath::pathHintsChanged); }
    void fillItemChanged() { emitSignal(&QQuickShapePath::fillItemChanged); }

protected:
    void pathChanged() override;

private:
    void styleChanged();

    QColor m_strokeColor = Qt::white;
    qreal m_strokeWidth = 1;
    QColor m_fillColor = Qt::white;
    FillRule m_fillRule = OddEvenFill;
    JoinStyle m_joinStyle = BevelJoin;
    int m_miterLimit = 2;
    CapStyle m_capStyle = SquareCap;
    StrokeStyle m_strokeStyle = SolidLine;
    qreal m_dashOffset = 0;
    QList<qreal> m_dashPattern{4, 2};
    QPointer<QQuickShapeGradient> m_fillGradient;
    PathHints m_pathHints;
    QPointer<QQuickItem> m_fillItem;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QQuickShapePath::PathHints)

class QQuickShape : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(RendererType rendererType READ rendererType NOTIFY rendererChanged)
    Q_PROPERTY(RendererType preferredRendererType READ preferredRendererType WRITE setPreferredRendererType NOTIFY
                   preferredRendererTypeChanged)
    Q_PROPERTY(bool asynchronous READ asynchronous WRITE setAsynchronous NOTIFY asynchronousChanged)
    Q_PROPERTY(bool vendorExtensionsEnabled READ vendorExtensionsEnabled WRITE setVendorExtensionsEnabled NOTIFY
                   vendorExtensionsEnabledChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(ContainsMode containsMode READ containsMode WRITE setContainsMode NOTIFY containsModeChanged)
    Q_PROPERTY(QRectF boundingRect READ shapeBoundingRect NOTIFY boundingRectChanged)
    Q_PROPERTY(FillMode fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged)
    Q_PROPERTY(HAlignment horizontalAlignment READ horizontalAlignment WRITE setHorizontalAlignment NOTIFY
                   horizontalAlignmentChanged)
    Q_PROPERTY(
        VAlignment verticalAlignment READ verticalAlignment WRITE setVerticalAlignment NOTIFY verticalAlignmentChanged)
    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    enum RendererType { UnknownRenderer, GeometryRenderer, NvprRenderer, SoftwareRenderer, CurveRenderer };
    Q_ENUM(RendererType)
    enum Status { Null, Ready, Processing };
    Q_ENUM(Status)
    enum ContainsMode { BoundingRectContains, FillContains };
    Q_ENUM(ContainsMode)
    enum FillMode { NoResize, PreserveAspectFit, PreserveAspectCrop, Stretch };
    Q_ENUM(FillMode)
    enum HAlignment { AlignLeft = Qt::AlignLeft, AlignRight = Qt::AlignRight, AlignHCenter = Qt::AlignHCenter };
    Q_ENUM(HAlignment)
    enum VAlignment { AlignTop = Qt::AlignTop, AlignBottom = Qt::AlignBottom, AlignVCenter = Qt::AlignVCenter };
    Q_ENUM(VAlignment)

    explicit QQuickShape(QQuickItem *parent = nullptr);
    ~QQuickShape() override;

    RendererType rendererType() const { return SoftwareRenderer; }
    RendererType preferredRendererType() const { return m_preferred; }
    void setPreferredRendererType(RendererType type);
    bool asynchronous() const { return m_asynchronous; }
    void setAsynchronous(bool asynchronous);
    bool vendorExtensionsEnabled() const { return m_vendorExtensions; }
    void setVendorExtensionsEnabled(bool enabled);
    Status status() const { return m_status; }
    ContainsMode containsMode() const { return m_containsMode; }
    void setContainsMode(ContainsMode mode);
    QRectF shapeBoundingRect() const { return m_boundingRect; }
    FillMode fillMode() const { return m_fillMode; }
    void setFillMode(FillMode mode);
    HAlignment horizontalAlignment() const { return m_hAlign; }
    void setHorizontalAlignment(HAlignment alignment);
    VAlignment verticalAlignment() const { return m_vAlign; }
    void setVerticalAlignment(VAlignment alignment);

    QQmlListProperty<QObject> data();
    const QList<QQuickShapePath *> &paths() const { return m_paths; }
    void appendPath(QQuickShapePath *path);

    bool contains(const QPointF &point) const override;

    // Where the shape draws its paths: what fillMode and the alignments make of them in the item.
    QTransform contentTransform() const;

signals:
    void rendererChanged() { emitSignal(&QQuickShape::rendererChanged); }
    void preferredRendererTypeChanged() { emitSignal(&QQuickShape::preferredRendererTypeChanged); }
    void asynchronousChanged() { emitSignal(&QQuickShape::asynchronousChanged); }
    void vendorExtensionsEnabledChanged() { emitSignal(&QQuickShape::vendorExtensionsEnabledChanged); }
    void statusChanged() { emitSignal(&QQuickShape::statusChanged); }
    void containsModeChanged() { emitSignal(&QQuickShape::containsModeChanged); }
    void boundingRectChanged() { emitSignal(&QQuickShape::boundingRectChanged); }
    void fillModeChanged() { emitSignal(&QQuickShape::fillModeChanged); }
    void horizontalAlignmentChanged() { emitSignal(&QQuickShape::horizontalAlignmentChanged); }
    void verticalAlignmentChanged() { emitSignal(&QQuickShape::verticalAlignmentChanged); }

protected:
    void componentComplete() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void pathChanged();
    QRectF pathsRect() const;
    void setStatus(Status status);

    QList<QQuickShapePath *> m_paths;
    RendererType m_preferred = UnknownRenderer;
    bool m_asynchronous = false;
    bool m_vendorExtensions = true;
    Status m_status = Null;
    ContainsMode m_containsMode = BoundingRectContains;
    FillMode m_fillMode = NoResize;
    HAlignment m_hAlign = AlignLeft;
    VAlignment m_vAlign = AlignTop;
    QRectF m_boundingRect;
};
