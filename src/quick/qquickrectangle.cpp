// MIT License - see LICENSE
#include "qquickrectangle_p.h"

#include "qsgpainternode_p.h"

#include <QtGui/qbrush.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>

#include <algorithm>

namespace {

// A rectangle whose corners each have their own radius.
QPainterPath roundedPath(const QRectF &r, const qreal radii[4]) {
    const qreal limit = std::min(r.width(), r.height()) / 2;
    const qreal tl = std::clamp(radii[0], qreal(0), limit);
    const qreal tr = std::clamp(radii[1], qreal(0), limit);
    const qreal bl = std::clamp(radii[2], qreal(0), limit);
    const qreal br = std::clamp(radii[3], qreal(0), limit);
    QPainterPath path;
    path.moveTo(r.left() + tl, r.top());
    path.lineTo(r.right() - tr, r.top());
    if (tr > 0)
        path.arcTo(QRectF(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr), 90, -90);
    path.lineTo(r.right(), r.bottom() - br);
    if (br > 0)
        path.arcTo(QRectF(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br), 0, -90);
    path.lineTo(r.left() + bl, r.bottom());
    if (bl > 0)
        path.arcTo(QRectF(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl), 270, -90);
    path.lineTo(r.left(), r.top() + tl);
    if (tl > 0)
        path.arcTo(QRectF(r.left(), r.top(), 2 * tl, 2 * tl), 180, -90);
    path.closeSubpath();
    return path;
}

} // namespace

// QQuickPen

QQuickPen::QQuickPen(QObject *parent) : QObject(parent) {}
QQuickPen::~QQuickPen() = default;

void QQuickPen::setWidth(qreal width) {
    if (qFuzzyCompare(width, m_width))
        return;
    m_width = width;
    emit widthChanged();
    emit penChanged();
}

void QQuickPen::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    emit colorChanged();
    emit penChanged();
}

void QQuickPen::setPixelAligned(bool aligned) {
    if (aligned == m_pixelAligned)
        return;
    m_pixelAligned = aligned;
    emit pixelAlignedChanged();
    emit penChanged();
}

// QQuickGradientStop

QQuickGradientStop::QQuickGradientStop(QObject *parent) : QObject(parent) {}
QQuickGradientStop::~QQuickGradientStop() = default;

void QQuickGradientStop::changed() {
    if (auto *gradient = qobject_cast<QQuickGradient *>(parent()))
        emit gradient->updated();
}

void QQuickGradientStop::setPosition(qreal position) {
    m_position = position;
    changed();
}

void QQuickGradientStop::setColor(const QColor &color) {
    m_color = color;
    changed();
}

// QQuickGradient

QQuickGradient::QQuickGradient(QObject *parent) : QObject(parent) {}
QQuickGradient::~QQuickGradient() = default;

QQmlListProperty<QQuickGradientStop> QQuickGradient::stops() {
    return QQmlListProperty<QQuickGradientStop>(this, &m_stops);
}

void QQuickGradient::setOrientation(Orientation orientation) {
    if (orientation == m_orientation)
        return;
    m_orientation = orientation;
    emit orientationChanged();
    emit updated();
}

// QQuickRectangle

QQuickRectangle::QQuickRectangle(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

QQuickRectangle::~QQuickRectangle() = default;

void QQuickRectangle::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged();
}

void QQuickRectangle::setGradient(QQuickGradient *gradient) {
    if (gradient == m_gradient)
        return;
    if (m_gradient)
        disconnect(m_gradient.data(), &QQuickGradient::updated, this, &QQuickRectangle::changed);
    m_gradient = gradient;
    if (gradient)
        connect(gradient, &QQuickGradient::updated, this, &QQuickRectangle::changed);
    update();
}

QQuickPen *QQuickRectangle::border() {
    if (!m_border) {
        m_border = new QQuickPen(this);
        connect(m_border, &QQuickPen::penChanged, this, &QQuickRectangle::changed);
    }
    return m_border;
}

void QQuickRectangle::setRadius(qreal radius) {
    if (qFuzzyCompare(radius, m_radius))
        return;
    m_radius = radius;
    update();
    emit radiusChanged();
    if (m_corners[0] < 0)
        emit topLeftRadiusChanged();
    if (m_corners[1] < 0)
        emit topRightRadiusChanged();
    if (m_corners[2] < 0)
        emit bottomLeftRadiusChanged();
    if (m_corners[3] < 0)
        emit bottomRightRadiusChanged();
}

void QQuickRectangle::setCorner(int corner, qreal radius) {
    const auto i = static_cast<size_t>(corner);
    if (qFuzzyCompare(radius, m_corners[i]))
        return;
    m_corners[i] = radius;
    update();
    switch (corner) {
    case 0:
        emit topLeftRadiusChanged();
        break;
    case 1:
        emit topRightRadiusChanged();
        break;
    case 2:
        emit bottomLeftRadiusChanged();
        break;
    default:
        emit bottomRightRadiusChanged();
        break;
    }
}

QSGNode *QQuickRectangle::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    auto *node = static_cast<QtQuickPrivate::FunctionNode *>(oldNode);
    if (!node)
        node = new QtQuickPrivate::FunctionNode(nullptr);
    const QRectF rect(0, 0, width(), height());
    const qreal radii[4] = {topLeftRadius(), topRightRadius(), bottomLeftRadius(), bottomRightRadius()};
    QBrush brush(m_color);
    if (m_gradient && !m_gradient->stopList().isEmpty()) {
        const bool horizontal = m_gradient->orientation() == QQuickGradient::Horizontal;
        QLinearGradient g(QPointF(0, 0), horizontal ? QPointF(rect.width(), 0) : QPointF(0, rect.height()));
        for (const QQuickGradientStop *s : m_gradient->stopList())
            if (s)
                g.setColorAt(std::clamp(s->position(), qreal(0), qreal(1)), s->color());
        brush = QBrush(g);
    }
    const bool hasBorder = m_border && m_border->isValid();
    const qreal bw = hasBorder ? m_border->width() : 0;
    const QColor bc = hasBorder ? m_border->color() : QColor();
    const bool rounded = radii[0] > 0 || radii[1] > 0 || radii[2] > 0 || radii[3] > 0;
    const bool smoothEdges = antialiasing() || rounded;
    // A transparent color fills nothing (the state layers of controls are, until they are hovered or pressed): only
    // its border, if it has one, is drawn.
    const bool filled = brush.gradient() || brush.color().alpha() > 0;
    node->setFunction([rect, radii0 = radii[0], radii1 = radii[1], radii2 = radii[2], radii3 = radii[3], brush, bw, bc,
                       rounded, smoothEdges, filled](QPainter *p) {
        if (rect.isEmpty() || (!filled && bw <= 0))
            return;
        p->setRenderHint(QPainter::Antialiasing, smoothEdges);
        const qreal r[4] = {radii0, radii1, radii2, radii3};
        const QPainterPath outer = rounded ? roundedPath(rect, r) : QPainterPath();
        if (bw <= 0) {
            if (rounded)
                p->fillPath(outer, brush);
            else
                p->fillRect(rect, brush);
            return;
        }
        // The border is drawn inside the rectangle, as with Qt Quick, and the fill inside the border.
        const QRectF in = rect.adjusted(bw, bw, -bw, -bw);
        QPainterPath frame;
        frame.setFillRule(Qt::OddEvenFill);
        if (rounded)
            frame.addPath(outer);
        else
            frame.addRect(rect);
        if (in.isValid() && !in.isEmpty()) {
            QPainterPath inner;
            if (rounded) {
                const qreal ir[4] = {std::max(qreal(0), r[0] - bw), std::max(qreal(0), r[1] - bw),
                                     std::max(qreal(0), r[2] - bw), std::max(qreal(0), r[3] - bw)};
                inner = roundedPath(in, ir);
            } else {
                inner.addRect(in);
            }
            if (filled)
                p->fillPath(inner, brush);
            frame.addPath(inner);
        }
        p->fillPath(frame, bc);
    });
    // The rectangle paints inside itself, so the GPU backend can keep its picture; a plain one is drawn without one.
    node->setPaintBounds(rect);
    if (!rounded && bw <= 0 && brush.style() == Qt::SolidPattern)
        node->setSolidFill(rect, filled ? m_color : QColor(Qt::transparent));
    return node;
}

#include "moc_qquickrectangle_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
