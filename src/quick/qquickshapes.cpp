// MIT License - see LICENSE
// QtQuick.Shapes: Shape draws the paths of its ShapePaths with QPainter, filled with colours or gradients and
// stroked with pens.
#include "qquickshapes_p.h"
#include "qsgpainternode_p.h"

#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>

#include <algorithm>
#include <cmath>

// QQuickShapeGradient

QQuickShapeGradient::QQuickShapeGradient(QObject *parent) : QQuickGradient(parent) {}
QQuickShapeGradient::~QQuickShapeGradient() = default;

void QQuickShapeGradient::setSpread(SpreadMode mode) {
    if (mode == m_spread)
        return;
    m_spread = mode;
    emit spreadChanged();
    notify();
}

void QQuickShapeGradient::notify() { emit updated(); }

void QQuickShapeGradient::fill(QGradient *gradient) const {
    QGradientStops stops;
    for (const QQuickGradientStop *s : stopList())
        if (s)
            stops.append({std::clamp(s->position(), qreal(0), qreal(1)), s->color()});
    std::stable_sort(stops.begin(), stops.end(),
                     [](const QGradientStop &a, const QGradientStop &b) { return a.first < b.first; });
    gradient->setStops(stops);
    gradient->setSpread(m_spread == ReflectSpread  ? QGradient::ReflectSpread
                        : m_spread == RepeatSpread ? QGradient::RepeatSpread
                                                   : QGradient::PadSpread);
}

QBrush QQuickShapeGradient::brush() const {
    // A plain ShapeGradient has no geometry: it fills like a vertical Gradient of the shape's height.
    QLinearGradient g(0, 0, 0, 1);
    fill(&g);
    return QBrush(g);
}

// QQuickShapeLinearGradient

QQuickShapeLinearGradient::QQuickShapeLinearGradient(QObject *parent) : QQuickShapeGradient(parent) {}
QQuickShapeLinearGradient::~QQuickShapeLinearGradient() = default;

void QQuickShapeLinearGradient::set(int index, qreal value) {
    if (m_v[index] == value)
        return;
    m_v[index] = value;
    switch (index) {
    case 0:
        emit x1Changed();
        break;
    case 1:
        emit y1Changed();
        break;
    case 2:
        emit x2Changed();
        break;
    default:
        emit y2Changed();
        break;
    }
    notify();
}

QBrush QQuickShapeLinearGradient::brush() const {
    QLinearGradient g(m_v[0], m_v[1], m_v[2], m_v[3]);
    fill(&g);
    return QBrush(g);
}

// QQuickShapeRadialGradient

QQuickShapeRadialGradient::QQuickShapeRadialGradient(QObject *parent) : QQuickShapeGradient(parent) {}
QQuickShapeRadialGradient::~QQuickShapeRadialGradient() = default;

void QQuickShapeRadialGradient::set(int index, qreal value) {
    if (m_v[index] == value)
        return;
    m_v[index] = value;
    switch (index) {
    case 0:
        emit centerXChanged();
        break;
    case 1:
        emit centerYChanged();
        break;
    case 2:
        emit centerRadiusChanged();
        break;
    case 3:
        emit focalXChanged();
        break;
    case 4:
        emit focalYChanged();
        break;
    default:
        emit focalRadiusChanged();
        break;
    }
    notify();
}

namespace QtQuickPrivate {

// A gradient between a focal circle and a centre circle. Nt's raster engine draws radial gradients from a focal
// point; a focal circle is drawn by moving the stops out to where it ends.
QBrush twoCircleRadialBrush(const QPointF &centre, qreal centreRadius, const QPointF &focal, qreal focalRadius,
                            QGradient *stopsFrom) {
    QRadialGradient g(centre, std::max(centreRadius, qreal(0)), focal);
    QGradientStops stops = stopsFrom->stops();
    if (centreRadius > 0 && focalRadius > 0 && focalRadius < centreRadius) {
        const qreal inner = focalRadius / centreRadius;
        for (QGradientStop &s : stops)
            s.first = inner + s.first * (1 - inner);
        if (!stops.isEmpty())
            stops.prepend({0, stops.first().second});
    }
    g.setStops(stops);
    g.setSpread(stopsFrom->spread());
    g.setFocalRadius(focalRadius);
    return QBrush(g);
}

} // namespace QtQuickPrivate

QBrush QQuickShapeRadialGradient::brush() const {
    QLinearGradient stops;
    fill(&stops);
    return QtQuickPrivate::twoCircleRadialBrush(QPointF(m_v[0], m_v[1]), m_v[2], QPointF(m_v[3], m_v[4]), m_v[5],
                                                &stops);
}

// QQuickShapeConicalGradient

QQuickShapeConicalGradient::QQuickShapeConicalGradient(QObject *parent) : QQuickShapeGradient(parent) {}
QQuickShapeConicalGradient::~QQuickShapeConicalGradient() = default;

void QQuickShapeConicalGradient::set(int index, qreal value) {
    if (m_v[index] == value)
        return;
    m_v[index] = value;
    switch (index) {
    case 0:
        emit centerXChanged();
        break;
    case 1:
        emit centerYChanged();
        break;
    default:
        emit angleChanged();
        break;
    }
    notify();
}

QBrush QQuickShapeConicalGradient::brush() const {
    QConicalGradient g(m_v[0], m_v[1], m_v[2]);
    fill(&g);
    return QBrush(g);
}

// QQuickShapePath

QQuickShapePath::QQuickShapePath(QObject *parent) : QQuickPath(parent) {}
QQuickShapePath::~QQuickShapePath() = default;

void QQuickShapePath::pathChanged() { emit shapePathChanged(); }

void QQuickShapePath::styleChanged() { emit shapePathChanged(); }

void QQuickShapePath::setStrokeColor(const QColor &color) {
    if (color == m_strokeColor)
        return;
    m_strokeColor = color;
    emit strokeColorChanged();
    styleChanged();
}

void QQuickShapePath::setStrokeWidth(qreal width) {
    if (width == m_strokeWidth)
        return;
    m_strokeWidth = width;
    emit strokeWidthChanged();
    styleChanged();
}

void QQuickShapePath::setFillColor(const QColor &color) {
    if (color == m_fillColor)
        return;
    m_fillColor = color;
    emit fillColorChanged();
    styleChanged();
}

void QQuickShapePath::setFillRule(FillRule rule) {
    if (rule == m_fillRule)
        return;
    m_fillRule = rule;
    emit fillRuleChanged();
    styleChanged();
}

void QQuickShapePath::setJoinStyle(JoinStyle style) {
    if (style == m_joinStyle)
        return;
    m_joinStyle = style;
    emit joinStyleChanged();
    styleChanged();
}

void QQuickShapePath::setMiterLimit(int limit) {
    if (limit == m_miterLimit)
        return;
    m_miterLimit = limit;
    emit miterLimitChanged();
    styleChanged();
}

void QQuickShapePath::setCapStyle(CapStyle style) {
    if (style == m_capStyle)
        return;
    m_capStyle = style;
    emit capStyleChanged();
    styleChanged();
}

void QQuickShapePath::setStrokeStyle(StrokeStyle style) {
    if (style == m_strokeStyle)
        return;
    m_strokeStyle = style;
    emit strokeStyleChanged();
    styleChanged();
}

void QQuickShapePath::setDashOffset(qreal offset) {
    if (offset == m_dashOffset)
        return;
    m_dashOffset = offset;
    emit dashOffsetChanged();
    styleChanged();
}

void QQuickShapePath::setDashPattern(const QList<qreal> &pattern) {
    if (pattern == m_dashPattern)
        return;
    m_dashPattern = pattern;
    emit dashPatternChanged();
    styleChanged();
}

void QQuickShapePath::setFillGradient(QQuickShapeGradient *gradient) {
    if (gradient == m_fillGradient)
        return;
    if (m_fillGradient)
        disconnect(m_fillGradient.data(), &QQuickGradient::updated, this, &QQuickShapePath::styleChanged);
    m_fillGradient = gradient;
    if (gradient)
        connect(gradient, &QQuickGradient::updated, this, &QQuickShapePath::styleChanged);
    styleChanged();
}

void QQuickShapePath::setPathHints(PathHints hints) {
    if (hints == m_pathHints)
        return;
    m_pathHints = hints;
    emit pathHintsChanged();
}

void QQuickShapePath::setFillItem(QQuickItem *item) {
    if (item == m_fillItem)
        return;
    m_fillItem = item;
    emit fillItemChanged();
    styleChanged();
}

QBrush QQuickShapePath::fillBrush() const {
    if (m_fillGradient)
        return m_fillGradient->brush();
    if (!m_fillColor.isValid() || m_fillColor.alpha() == 0)
        return QBrush();
    return QBrush(m_fillColor);
}

bool QQuickShapePath::hasStroke() const {
    return m_strokeWidth >= 0 && m_strokeColor.isValid() && m_strokeColor.alpha() > 0;
}

QPen QQuickShapePath::strokePen() const {
    if (!hasStroke())
        return QPen(Qt::NoPen);
    QPen pen(QBrush(m_strokeColor), m_strokeWidth, Qt::SolidLine, static_cast<Qt::PenCapStyle>(m_capStyle),
             static_cast<Qt::PenJoinStyle>(m_joinStyle));
    pen.setMiterLimit(m_miterLimit);
    if (m_strokeStyle == DashLine && !m_dashPattern.isEmpty()) {
        QList<qreal> pattern = m_dashPattern;
        if (pattern.size() % 2 != 0)
            pattern += m_dashPattern; // an odd pattern repeats to make dashes and gaps pairs
        pen.setDashPattern(pattern);
        pen.setDashOffset(m_dashOffset);
    }
    return pen;
}

// QQuickShape

QQuickShape::QQuickShape(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

QQuickShape::~QQuickShape() {
    // Paths that are children go after this destructor, and must not reach the shape as they go.
    for (QQuickShapePath *p : std::as_const(m_paths))
        disconnect(p, nullptr, this, nullptr);
}

namespace {

void appendData(QQmlListProperty<QObject> *list, QObject *object) {
    auto *shape = static_cast<QQuickShape *>(list->object);
    if (auto *path = qobject_cast<QQuickShapePath *>(object)) {
        shape->appendPath(path);
        return;
    }
    QQmlListProperty<QObject> base = static_cast<QQuickItem *>(shape)->QQuickItem::data();
    if (base.append)
        base.append(&base, object);
}

qsizetype countData(QQmlListProperty<QObject> *list) {
    auto *shape = static_cast<QQuickShape *>(list->object);
    QQmlListProperty<QObject> base = shape->QQuickItem::data();
    return shape->paths().size() + (base.count ? base.count(&base) : 0);
}

QObject *dataAt(QQmlListProperty<QObject> *list, qsizetype index) {
    auto *shape = static_cast<QQuickShape *>(list->object);
    if (index < shape->paths().size())
        return shape->paths().at(index);
    QQmlListProperty<QObject> base = shape->QQuickItem::data();
    return base.at ? base.at(&base, index - shape->paths().size()) : nullptr;
}

void clearData(QQmlListProperty<QObject> *list) {
    auto *shape = static_cast<QQuickShape *>(list->object);
    QQmlListProperty<QObject> base = shape->QQuickItem::data();
    if (base.clear)
        base.clear(&base);
}

} // namespace

QQmlListProperty<QObject> QQuickShape::data() {
    return QQmlListProperty<QObject>(this, nullptr, &appendData, &countData, &dataAt, &clearData);
}

void QQuickShape::appendPath(QQuickShapePath *path) {
    if (!path || m_paths.contains(path))
        return;
    if (!path->parent())
        path->setParent(this);
    m_paths.append(path);
    connect(path, &QQuickShapePath::shapePathChanged, this, &QQuickShape::pathChanged);
    connect(path, &QObject::destroyed, this, [this, path] {
        m_paths.removeAll(path);
        pathChanged();
    });
    pathChanged();
}

void QQuickShape::setStatus(Status status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

QRectF QQuickShape::pathsRect() const {
    QRectF rect;
    for (const QQuickShapePath *p : m_paths) {
        const QPainterPath path = p->path();
        if (path.isEmpty())
            continue;
        QRectF r = path.boundingRect();
        if (p->hasStroke()) {
            const qreal half = std::max(p->strokeWidth(), qreal(1)) / 2;
            r.adjust(-half, -half, half, half);
        }
        rect = rect.isNull() ? r : rect.united(r);
    }
    return rect;
}

void QQuickShape::pathChanged() {
    const QRectF rect = pathsRect();
    if (rect != m_boundingRect) {
        m_boundingRect = rect;
        emit boundingRectChanged();
    }
    if (isComponentComplete())
        setStatus(Ready);
    update();
}

void QQuickShape::componentComplete() {
    QQuickItem::componentComplete();
    setStatus(Ready);
    emit rendererChanged();
}

void QQuickShape::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (m_fillMode != NoResize && newGeometry.size() != oldGeometry.size())
        update();
}

QTransform QQuickShape::contentTransform() const {
    if (m_fillMode == NoResize || m_boundingRect.isEmpty() || width() <= 0 || height() <= 0)
        return QTransform();
    const QRectF b = m_boundingRect;
    qreal sx = width() / b.width();
    qreal sy = height() / b.height();
    if (m_fillMode == PreserveAspectFit)
        sx = sy = std::min(sx, sy);
    else if (m_fillMode == PreserveAspectCrop)
        sx = sy = std::max(sx, sy);
    const qreal w = b.width() * sx;
    const qreal h = b.height() * sy;
    const qreal x = m_hAlign == AlignRight ? width() - w : m_hAlign == AlignHCenter ? (width() - w) / 2 : 0;
    const qreal y = m_vAlign == AlignBottom ? height() - h : m_vAlign == AlignVCenter ? (height() - h) / 2 : 0;
    QTransform t;
    t.translate(x, y);
    t.scale(sx, sy);
    t.translate(-b.x(), -b.y());
    return t;
}

bool QQuickShape::contains(const QPointF &point) const {
    if (m_containsMode == BoundingRectContains)
        return QQuickItem::contains(point);
    bool invertible = false;
    const QPointF p = contentTransform().inverted(&invertible).map(point);
    if (!invertible)
        return false;
    for (const QQuickShapePath *sp : m_paths) {
        if (sp->fillBrush().style() == Qt::NoBrush)
            continue;
        QPainterPath path = sp->path();
        path.setFillRule(static_cast<Qt::FillRule>(sp->fillRule()));
        if (path.contains(p))
            return true;
    }
    return false;
}

void QQuickShape::setPreferredRendererType(RendererType type) {
    if (type == m_preferred)
        return;
    m_preferred = type;
    emit preferredRendererTypeChanged();
    update();
}

void QQuickShape::setAsynchronous(bool asynchronous) {
    if (asynchronous == m_asynchronous)
        return;
    m_asynchronous = asynchronous;
    emit asynchronousChanged();
}

void QQuickShape::setVendorExtensionsEnabled(bool enabled) {
    if (enabled == m_vendorExtensions)
        return;
    m_vendorExtensions = enabled;
    emit vendorExtensionsEnabledChanged();
}

void QQuickShape::setContainsMode(ContainsMode mode) {
    if (mode == m_containsMode)
        return;
    m_containsMode = mode;
    emit containsModeChanged();
}

void QQuickShape::setFillMode(FillMode mode) {
    if (mode == m_fillMode)
        return;
    m_fillMode = mode;
    emit fillModeChanged();
    update();
}

void QQuickShape::setHorizontalAlignment(HAlignment alignment) {
    if (alignment == m_hAlign)
        return;
    m_hAlign = alignment;
    emit horizontalAlignmentChanged();
    update();
}

void QQuickShape::setVerticalAlignment(VAlignment alignment) {
    if (alignment == m_vAlign)
        return;
    m_vAlign = alignment;
    emit verticalAlignmentChanged();
    update();
}

QSGNode *QQuickShape::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    struct Item {
        QPainterPath path;
        QBrush brush;
        QPen pen;
    };
    QList<Item> items;
    for (const QQuickShapePath *sp : std::as_const(m_paths)) {
        Item item;
        item.path = sp->path();
        if (item.path.isEmpty())
            continue;
        item.path.setFillRule(static_cast<Qt::FillRule>(sp->fillRule()));
        item.brush = sp->fillBrush();
        item.pen = sp->strokePen();
        if (item.brush.style() == Qt::NoBrush && item.pen.style() == Qt::NoPen)
            continue;
        items.append(item);
    }
    if (items.isEmpty()) {
        delete oldNode;
        return nullptr;
    }
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    // Shapes are drawn smooth when the item asks for antialiasing or for the curve renderer, which Qt draws smooth.
    const bool smooth = antialiasing() || m_preferred == CurveRenderer;
    const QTransform transform = contentTransform();
    node->setFunction([items, smooth, transform](QPainter *p) {
        p->setRenderHint(QPainter::Antialiasing, smooth);
        if (!transform.isIdentity())
            p->setTransform(transform, true);
        for (const Item &item : items) {
            if (item.brush.style() != Qt::NoBrush)
                p->fillPath(item.path, item.brush);
            if (item.pen.style() != Qt::NoPen)
                p->strokePath(item.path, item.pen);
        }
    });
    // Where the shape paints: its paths' control points, which hold the curves, and half the stroke past them (more
    // for miter joins). With bounds the GPU backend draws the shape into a texture of its own size, not into a
    // window-sized image uploaded every frame. A cosmetic pen is as wide in pixels at any scale: no bounds then.
    QRectF bounds;
    bool bounded = true;
    for (const Item &item : std::as_const(items)) {
        QRectF r = item.path.controlPointRect();
        if (item.pen.style() != Qt::NoPen) {
            if (item.pen.isCosmetic()) {
                bounded = false;
                break;
            }
            // A miter reaches up to miterLimit pen widths from its point, a square cap half the width diagonally.
            const qreal width = item.pen.widthF();
            qreal reach = width / 2;
            if (item.pen.joinStyle() == Qt::MiterJoin || item.pen.joinStyle() == Qt::SvgMiterJoin)
                reach = std::max(reach, item.pen.miterLimit() * width);
            if (item.pen.capStyle() == Qt::SquareCap)
                reach = std::max(reach, width / 2 * std::sqrt(qreal(2)));
            r.adjust(-reach, -reach, reach, reach);
        }
        bounds |= r;
    }
    if (bounded && bounds.isValid())
        node->setPaintBounds(transform.mapRect(bounds));
    return node;
}

#include "moc_qquickshapes_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
