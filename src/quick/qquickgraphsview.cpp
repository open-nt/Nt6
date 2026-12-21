// MIT License - see LICENSE
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>

#include "../qml/qqmlengine_p.h"
#include "qquickgraphs_p.h"

#include <algorithm>
#include <cmath>

// The layout of Qt Graphs, measured from what it draws: the axes take a band of 60 by the left side and 40 along
// the bottom; the grid lines lie inside the plot area by half their width; ticks are 15 long; the labels of a
// vertical axis end 20 left of the plot, those of a horizontal axis start below its ticks.

namespace {

constexpr qreal kVerticalAxisBand = 60;
constexpr qreal kHorizontalAxisBand = 40;
constexpr qreal kTickLength = 15;
constexpr qreal kLabelGap = 5;
constexpr qreal kTitleOffset = 29;
constexpr qreal kBarRadius = 4;
constexpr qreal kBarSpacing = 2;
constexpr qreal kScatterMarker = 16;
constexpr qreal kHitDistance = 8;
constexpr double kPi = 3.14159265358979323846;

QColor pick(const QList<QColor> &colors, qsizetype index) {
    if (colors.isEmpty())
        return QColor(Qt::black);
    return colors[index % colors.size()];
}

// Bézier control points through \a points: the curve of a natural cubic spline, with continuous first and second
// derivatives, as smooth lines through data are usually drawn.
QPainterPath splinePath(const QList<QPointF> &points) {
    QPainterPath path;
    if (points.isEmpty())
        return path;
    path.moveTo(points.first());
    const qsizetype n = points.size() - 1;
    if (n < 1)
        return path;
    if (n == 1) {
        path.lineTo(points[1]);
        return path;
    }
    // Solves for the first control points, x and y apart, with the Thomas algorithm.
    const auto solve = [n](const std::vector<double> &rhs) {
        std::vector<double> x(static_cast<std::size_t>(n)), tmp(static_cast<std::size_t>(n));
        double b = 2.0;
        x[0] = rhs[0] / b;
        for (qsizetype i = 1; i < n; ++i) {
            const auto u = static_cast<std::size_t>(i);
            tmp[u] = 1 / b;
            b = (i < n - 1 ? 4.0 : 3.5) - tmp[u];
            x[u] = (rhs[u] - x[u - 1]) / b;
        }
        for (qsizetype i = 1; i < n; ++i) {
            const auto u = static_cast<std::size_t>(n - i - 1);
            x[u] -= tmp[u + 1] * x[u + 1];
        }
        return x;
    };
    std::vector<double> rx(static_cast<std::size_t>(n)), ry(static_cast<std::size_t>(n));
    for (qsizetype i = 1; i < n - 1; ++i) {
        rx[static_cast<std::size_t>(i)] = 4 * points[i].x() + 2 * points[i + 1].x();
        ry[static_cast<std::size_t>(i)] = 4 * points[i].y() + 2 * points[i + 1].y();
    }
    rx[0] = points[0].x() + 2 * points[1].x();
    ry[0] = points[0].y() + 2 * points[1].y();
    rx[static_cast<std::size_t>(n - 1)] = (8 * points[n - 1].x() + points[n].x()) / 2.0;
    ry[static_cast<std::size_t>(n - 1)] = (8 * points[n - 1].y() + points[n].y()) / 2.0;
    const std::vector<double> fx = solve(rx), fy = solve(ry);
    for (qsizetype i = 0; i < n; ++i) {
        const auto u = static_cast<std::size_t>(i);
        const QPointF first(fx[u], fy[u]);
        const QPointF second = i < n - 1 ? QPointF(2 * points[i + 1].x() - fx[u + 1], 2 * points[i + 1].y() - fy[u + 1])
                                         : QPointF((points[n].x() + fx[u]) / 2, (points[n].y() + fy[u]) / 2);
        path.cubicTo(first, second, points[i + 1]);
    }
    return path;
}

// The range of an axis that has values, or [0, 10] of the default axis.
struct Range {
    double lo = 0;
    double hi = 10;
    bool category = false;
    int categories = 0;
};

Range rangeOf(const QQuickGraphsAbstractAxis *axis) {
    Range r;
    if (const auto *v = qobject_cast<const QQuickGraphsValueAxis *>(axis)) {
        r.lo = v->visualMin();
        r.hi = v->visualMax();
    } else if (const auto *d = qobject_cast<const QQuickGraphsDateTimeAxis *>(axis)) {
        r.lo = d->minValue();
        r.hi = d->maxValue();
    } else if (const auto *c = qobject_cast<const QQuickGraphsBarCategoryAxis *>(axis)) {
        r.category = true;
        r.categories = static_cast<int>(c->shownCategories().size());
        r.lo = c->firstShown() - 0.5;
        r.hi = r.lo + std::max(1, r.categories);
    }
    return r;
}

// Where a value lies along an axis from 0 to 1, the screen direction aside.
double fraction(const Range &r, double v) { return r.hi > r.lo ? (v - r.lo) / (r.hi - r.lo) : 0.0; }

} // namespace

// The geometry and drawing of a graph, worked out anew for each paint and each placing of the delegates.
class QQuickGraphsPainter {
public:
    explicit QQuickGraphsPainter(const QQuickGraphsView *view) : v(view), theme(view->theme()) {
        horizontalAxis = v->m_orientation == Qt::Horizontal ? effectiveAxisY() : effectiveAxisX();
        verticalAxis = v->m_orientation == Qt::Horizontal ? effectiveAxisX() : effectiveAxisY();
        const bool hShown = horizontalAxis && horizontalAxis->isVisible();
        const bool vShown = verticalAxis && verticalAxis->isVisible();
        // A horizontal graph, as Qt Graphs draws it, has its values along the top and its categories down the
        // right side, the first at the top.
        topDown = v->m_orientation == Qt::Horizontal;
        verticalOnRight =
            verticalAxis && (verticalAxis->alignment() ? (verticalAxis->alignment() & Qt::AlignRight) : topDown);
        horizontalOnTop =
            horizontalAxis && (horizontalAxis->alignment() ? (horizontalAxis->alignment() & Qt::AlignTop) : topDown);
        QRectF r(v->m_marginLeft, v->m_marginTop, v->width() - v->m_marginLeft - v->m_marginRight,
                 v->height() - v->m_marginTop - v->m_marginBottom);
        if (vShown) {
            if (verticalOnRight)
                r.setRight(r.right() - kVerticalAxisBand);
            else
                r.setLeft(r.left() + kVerticalAxisBand);
        }
        if (hShown) {
            if (horizontalOnTop)
                r.setTop(r.top() + kHorizontalAxisBand);
            else
                r.setBottom(r.bottom() - kHorizontalAxisBand);
        }
        plot = QRectF(r.topLeft(), QSizeF(std::max<qreal>(0, r.width()), std::max<qreal>(0, r.height())));
    }

    // The axes of the view, or the first that a series has of its own.
    QQuickGraphsAbstractAxis *effectiveAxisX() const {
        if (v->m_axisX)
            return v->m_axisX;
        for (const QQuickGraphsAbstractSeries *s : v->m_series)
            if (s->axisX())
                return s->axisX();
        return nullptr;
    }
    QQuickGraphsAbstractAxis *effectiveAxisY() const {
        if (v->m_axisY)
            return v->m_axisY;
        for (const QQuickGraphsAbstractSeries *s : v->m_series)
            if (s->axisY())
                return s->axisY();
        return nullptr;
    }

    // A position along the axis of the screen \a o, at \a f of the plot from its start (left or bottom).
    qreal along(Qt::Orientation o, double f) const {
        if (o == Qt::Horizontal)
            return plot.left() + f * plot.width();
        return topDown ? plot.top() + f * plot.height() : plot.bottom() - f * plot.height();
    }
    // The same, inset by half of \a width as the grid lines and ticks are.
    qreal alongInset(Qt::Orientation o, double f, qreal width) const {
        if (o == Qt::Horizontal)
            return plot.left() + width / 2 + f * (plot.width() - width);
        if (topDown)
            return plot.top() + width / 2 + f * (plot.height() - width);
        return plot.bottom() - width / 2 - f * (plot.height() - width);
    }

    // The screen direction of the values of the axisX of \a series: horizontal unless the view is horizontal.
    Qt::Orientation xDirection() const { return v->m_orientation == Qt::Horizontal ? Qt::Vertical : Qt::Horizontal; }

    QPointF map(const QQuickGraphsAbstractSeries *s, const QPointF &value) const {
        const Range rx = rangeOf(v->seriesAxisX(s));
        const Range ry = rangeOf(v->seriesAxisY(s));
        const double fx = fraction(rx, value.x());
        const double fy = fraction(ry, value.y() * s->valuesMultiplier());
        if (xDirection() == Qt::Horizontal)
            return {along(Qt::Horizontal, fx), along(Qt::Vertical, fy)};
        return {along(Qt::Horizontal, fy), along(Qt::Vertical, fx)};
    }

    QPointF unmap(const QQuickGraphsAbstractSeries *s, const QPointF &point) const {
        const Range rx = rangeOf(v->seriesAxisX(s));
        const Range ry = rangeOf(v->seriesAxisY(s));
        const double fh = plot.width() > 0 ? (point.x() - plot.left()) / plot.width() : 0;
        double fv = plot.height() > 0 ? (plot.bottom() - point.y()) / plot.height() : 0;
        if (topDown)
            fv = 1 - fv;
        const double fx = xDirection() == Qt::Horizontal ? fh : fv;
        const double fy = xDirection() == Qt::Horizontal ? fv : fh;
        return {rx.lo + fx * (rx.hi - rx.lo), ry.lo + fy * (ry.hi - ry.lo)};
    }

    // The colour of an XY or area series: its own, or the theme's by its place among them.
    QColor seriesColor(const QQuickGraphsAbstractSeries *s, const QColor &own) const {
        if (own.isValid())
            return own;
        int index = 0;
        for (const QQuickGraphsAbstractSeries *other : v->m_series) {
            if (other == s)
                break;
            if (other->type() != QQuickGraphsAbstractSeries::SeriesType::Bar &&
                other->type() != QQuickGraphsAbstractSeries::SeriesType::Pie)
                ++index;
        }
        return pick(theme->seriesColors(), index);
    }

    struct Bar {
        QRectF rect;
        QQuickGraphsBarSet *set;
        int setIndex;
        int index;
        qreal value;
    };

    QList<Bar> bars(const QQuickGraphsBarSeries *s) const {
        QList<Bar> out;
        const QList<QQuickGraphsBarSet *> &sets = s->sets();
        if (sets.isEmpty())
            return out;
        const QQuickGraphsAbstractAxis *catAxis = v->seriesAxisX(s);
        const auto *cat = qobject_cast<const QQuickGraphsBarCategoryAxis *>(catAxis);
        int first = 0;
        int n = 0;
        if (cat) {
            first = cat->firstShown();
            n = static_cast<int>(cat->shownCategories().size());
        } else {
            for (const QQuickGraphsBarSet *set : sets)
                n = std::max(n, set->count());
        }
        if (n <= 0)
            return out;
        const Range valueRange = rangeOf(v->seriesAxisY(s));
        const Qt::Orientation catDir = xDirection();
        const Qt::Orientation valDir = catDir == Qt::Horizontal ? Qt::Vertical : Qt::Horizontal;
        const qreal catLength = catDir == Qt::Horizontal ? plot.width() : plot.height();
        const qreal catSize = catLength / n;
        const qreal group = s->barWidth() * catSize;
        const auto type = s->barsType();
        const int setCount = static_cast<int>(sets.size());
        const qreal mult = s->valuesMultiplier();
        for (int c = 0; c < n; ++c) {
            const int index = first + c;
            const qreal catStart = c * catSize;
            const qreal groupStart = catStart + (catSize - group) / 2 - 1;
            qreal total = 0;
            if (type == QQuickGraphsBarSeries::BarsType::StackedPercent)
                for (const QQuickGraphsBarSet *set : sets)
                    total += std::fabs(set->at(index));
            qreal up = 0;
            qreal down = 0;
            for (int k = 0; k < setCount; ++k) {
                QQuickGraphsBarSet *set = sets[k];
                if (index >= set->count())
                    continue;
                const qreal value = set->at(index);
                qreal from = 0;
                qreal to = value;
                qreal offset = groupStart;
                qreal thickness = group;
                if (type == QQuickGraphsBarSeries::BarsType::Groups) {
                    thickness = std::max<qreal>(1, (group - (setCount - 1) * kBarSpacing) / setCount);
                    offset = groupStart + k * (thickness + kBarSpacing);
                } else {
                    const qreal scaled = type == QQuickGraphsBarSeries::BarsType::StackedPercent
                                             ? (total > 0 ? 100 * value / total : 0)
                                             : value;
                    if (scaled >= 0) {
                        from = up;
                        up += scaled;
                        to = up;
                    } else {
                        from = down;
                        down += scaled;
                        to = down;
                    }
                }
                from = std::max(from, valueRange.lo);
                const qreal a = along(valDir, fraction(valueRange, from * mult));
                const qreal b = along(valDir, fraction(valueRange, to * mult));
                QRectF rect;
                if (catDir == Qt::Horizontal)
                    rect = QRectF(QPointF(plot.left() + offset, std::min(a, b)), QSizeF(thickness, std::fabs(b - a)));
                else
                    rect = QRectF(
                        QPointF(std::min(a, b), topDown ? plot.top() + offset : plot.bottom() - offset - thickness),
                        QSizeF(std::fabs(b - a), thickness));
                out.append({rect, set, k, index, value});
            }
        }
        return out;
    }

    struct Slice {
        QQuickGraphsPieSlice *slice;
        QPointF centre;
        qreal radius;
        qreal hole;
        qreal start; // degrees from twelve o'clock, clockwise
        qreal span;
    };

    QList<Slice> slices(const QQuickGraphsPieSeries *s) const {
        QList<Slice> out;
        const QPointF centre(plot.left() + s->horizontalPosition() * plot.width(),
                             plot.top() + s->verticalPosition() * plot.height());
        const qreal size = std::min(plot.width(), plot.height());
        const qreal radius = s->pieSize() * size / 2 * s->valuesMultiplier();
        const qreal hole = s->holeSize() * s->pieSize() * size / 2;
        for (QQuickGraphsPieSlice *slice : s->sliceList()) {
            QPointF c = centre;
            if (slice->isExploded()) {
                const qreal mid = (slice->startAngle() + slice->angleSpan() / 2) * kPi / 180;
                const qreal d = slice->explodeDistanceFactor() * radius;
                c += QPointF(std::sin(mid) * d, -std::cos(mid) * d);
            }
            out.append({slice, c, radius, hole, slice->startAngle(), slice->angleSpan()});
        }
        return out;
    }

    static QPainterPath slicePath(const Slice &s) {
        QPainterPath path;
        const QRectF outer(s.centre - QPointF(s.radius, s.radius), QSizeF(2 * s.radius, 2 * s.radius));
        // QPainterPath angles start at three o'clock and go anticlockwise.
        const qreal start = 90 - s.start;
        if (s.span >= 360) {
            // A whole circle, or ring, has no edges along its radii.
            path.addEllipse(outer);
            if (s.hole > 0)
                path.addEllipse(QRectF(s.centre - QPointF(s.hole, s.hole), QSizeF(2 * s.hole, 2 * s.hole)));
            return path;
        }
        if (s.hole > 0) {
            const QRectF inner(s.centre - QPointF(s.hole, s.hole), QSizeF(2 * s.hole, 2 * s.hole));
            path.arcMoveTo(outer, start);
            path.arcTo(outer, start, -s.span);
            path.arcTo(inner, start - s.span, s.span);
            path.closeSubpath();
        } else {
            path.moveTo(s.centre);
            path.arcTo(outer, start, -s.span);
            path.closeSubpath();
        }
        return path;
    }

    // The area of an area series, between its upper and lower series or down to the bottom of the plot.
    QPainterPath areaPath(const QQuickGraphsAreaSeries *s) const {
        QPainterPath path;
        const QQuickGraphsXYSeries *upper = s->upperSeries();
        if (!upper || upper->points().isEmpty())
            return path;
        QList<QPointF> top;
        for (const QPointF &p : upper->points())
            top.append(map(s, p));
        path.moveTo(top.first());
        for (qsizetype i = 1; i < top.size(); ++i)
            path.lineTo(top[i]);
        const QQuickGraphsXYSeries *lower = s->lowerSeries();
        if (lower && !lower->points().isEmpty()) {
            const QList<QPointF> &points = lower->points();
            for (qsizetype i = points.size() - 1; i >= 0; --i)
                path.lineTo(map(s, points[i]));
        } else if (xDirection() == Qt::Horizontal) {
            path.lineTo(top.last().x(), plot.bottom());
            path.lineTo(top.first().x(), plot.bottom());
        } else {
            path.lineTo(plot.left(), top.last().y());
            path.lineTo(plot.left(), top.first().y());
        }
        path.closeSubpath();
        return path;
    }

    QPainterPath xyPath(const QQuickGraphsXYSeries *s) const {
        QList<QPointF> points;
        for (const QPointF &p : s->points())
            points.append(map(s, p));
        if (s->type() == QQuickGraphsAbstractSeries::SeriesType::Spline)
            return splinePath(points);
        QPainterPath path;
        if (points.isEmpty())
            return path;
        path.moveTo(points.first());
        for (qsizetype i = 1; i < points.size(); ++i)
            path.lineTo(points[i]);
        return path;
    }

    // --- Drawing ---

    void paint(QPainter *p) const {
        p->setRenderHint(QPainter::Antialiasing, true);
        p->setRenderHint(QPainter::TextAntialiasing, true);
        if (theme->isBackgroundVisible())
            p->fillRect(QRectF(0, 0, v->width(), v->height()), theme->backgroundColor());
        const bool hasAxes = horizontalAxis || verticalAxis;
        if (theme->isPlotAreaBackgroundVisible() && hasAxes)
            p->fillRect(plot, theme->plotAreaBackgroundColor());
        if (hasAxes) {
            paintGrid(p);
            paintAxisLines(p);
        }
        paintSeries(p);
        if (hasAxes)
            paintAxisLabels(p);
    }

    struct AxisTicks {
        QList<double> main;    // fractions along the axis
        QList<QString> labels; // at the label fractions
        QList<double> labelAt; // fractions of the labels
        QList<double> sub;     // fractions of the sub-ticks
        bool category = false;
    };

    AxisTicks ticksOf(const QQuickGraphsAbstractAxis *axis) const {
        AxisTicks t;
        const Range r = rangeOf(axis);
        if (const auto *c = qobject_cast<const QQuickGraphsBarCategoryAxis *>(axis)) {
            t.category = true;
            const QStringList shown = c->shownCategories();
            const int n = static_cast<int>(shown.size());
            for (int i = 0; i <= n && n > 0; ++i)
                t.main.append(static_cast<double>(i) / n);
            for (int i = 0; i < n; ++i) {
                t.labels.append(shown[i]);
                t.labelAt.append((i + 0.5) / n);
                t.sub.append((i + 0.5) / n);
            }
            return t;
        }
        QList<QQuickGraphsAbstractAxis::Tick> ticks;
        QList<double> subs;
        if (const auto *va = qobject_cast<const QQuickGraphsValueAxis *>(axis)) {
            ticks = va->ticks();
            subs = va->subTicks();
        } else if (const auto *da = qobject_cast<const QQuickGraphsDateTimeAxis *>(axis)) {
            ticks = da->ticks();
            subs = da->subTicks();
        }
        for (const auto &tick : std::as_const(ticks)) {
            const double f = fraction(r, tick.value);
            t.main.append(f);
            t.labels.append(tick.label);
            t.labelAt.append(f);
        }
        for (double s : std::as_const(subs))
            t.sub.append(fraction(r, s));
        return t;
    }

    QGraphsThemeLine *themeLineOf(const QQuickGraphsAbstractAxis *axis) const {
        return axis == effectiveAxisX() ? theme->axisX() : theme->axisY();
    }

    void paintGrid(QPainter *p) const {
        if (!theme->isGridVisible())
            return;
        const QGraphsThemeLine *grid = theme->grid();
        const auto lines = [&](const QQuickGraphsAbstractAxis *axis, Qt::Orientation o) {
            if (!axis)
                return;
            const AxisTicks t = ticksOf(axis);
            if (axis->isSubGridVisible() && !t.sub.isEmpty() && grid->subWidth() > 0) {
                p->setPen(QPen(axis->subColor().isValid() ? axis->subColor() : grid->subColor(), grid->subWidth(),
                               Qt::SolidLine, Qt::FlatCap));
                for (double f : t.sub)
                    line(p, o, alongInset(o, f, grid->mainWidth()));
            }
            if (axis->isGridVisible() && grid->mainWidth() > 0) {
                p->setPen(QPen(grid->mainColor(), grid->mainWidth(), Qt::SolidLine, Qt::FlatCap));
                for (double f : t.main)
                    if (f >= -1e-9 && f <= 1 + 1e-9)
                        line(p, o, alongInset(o, f, grid->mainWidth()));
            }
        };
        p->save();
        p->setClipRect(plot);
        lines(horizontalAxis, Qt::Horizontal);
        lines(verticalAxis, Qt::Vertical);
        p->restore();
    }

    // A grid line across the plot at \a pos along \a o.
    void line(QPainter *p, Qt::Orientation o, qreal pos) const {
        if (o == Qt::Horizontal)
            p->drawLine(QPointF(pos, plot.top()), QPointF(pos, plot.bottom()));
        else
            p->drawLine(QPointF(plot.left(), pos), QPointF(plot.right(), pos));
    }

    void paintAxisLines(QPainter *p) const {
        const auto draw = [&](const QQuickGraphsAbstractAxis *axis, Qt::Orientation o) {
            if (!axis || !axis->isVisible())
                return;
            const QGraphsThemeLine *tl = themeLineOf(axis);
            const QColor main = axis->color().isValid() ? axis->color() : tl->mainColor();
            const qreal w = tl->mainWidth();
            const AxisTicks t = ticksOf(axis);
            const bool far = o == Qt::Horizontal ? horizontalOnTop : verticalOnRight;
            // The edge of the plot that the axis lies on, and the way out of the plot.
            const qreal edge =
                o == Qt::Horizontal ? (far ? plot.top() : plot.bottom()) : (far ? plot.right() : plot.left());
            const qreal sign = o == Qt::Horizontal ? (far ? -1 : 1) : (far ? 1 : -1);
            if (axis->isLineVisible() && w > 0) {
                p->setPen(QPen(main, w, Qt::SolidLine, Qt::FlatCap));
                if (o == Qt::Horizontal)
                    p->drawLine(QPointF(plot.left(), edge), QPointF(plot.right(), edge));
                else
                    p->drawLine(QPointF(edge, plot.top()), QPointF(edge, plot.bottom()));
            }
            const auto tick = [&](qreal pos, qreal length) {
                if (o == Qt::Horizontal)
                    p->drawLine(QPointF(pos, edge), QPointF(pos, edge + sign * length));
                else
                    p->drawLine(QPointF(edge, pos), QPointF(edge + sign * length, pos));
            };
            if (w > 0) {
                p->setPen(QPen(main, w, Qt::SolidLine, Qt::FlatCap));
                for (double f : t.main)
                    if (f >= -1e-9 && f <= 1 + 1e-9)
                        tick(alongInset(o, f, w), kTickLength);
            }
        };
        draw(horizontalAxis, Qt::Horizontal);
        draw(verticalAxis, Qt::Vertical);
    }

    // The rectangle of the label at \a f of an axis along \a o, \a size big.
    QRectF labelRect(Qt::Orientation o, double f, const QSizeF &size, qreal lineWidth) const {
        const qreal pos = alongInset(o, f, lineWidth);
        if (o == Qt::Horizontal) {
            const qreal top = horizontalOnTop ? plot.top() - kTickLength - size.height() : plot.bottom() + kTickLength;
            return {QPointF(pos - size.width() / 2, top), size};
        }
        const qreal left = verticalOnRight ? plot.right() + kTickLength + kLabelGap
                                           : plot.left() - kTickLength - kLabelGap - size.width();
        return {QPointF(left, pos - size.height() / 2), size};
    }

    void paintAxisLabels(QPainter *p) const {
        const auto draw = [&](const QQuickGraphsAbstractAxis *axis, Qt::Orientation o) {
            if (!axis || !axis->isVisible())
                return;
            const QGraphsThemeLine *tl = themeLineOf(axis);
            const AxisTicks t = ticksOf(axis);
            const QFont font = theme->axisFont(o);
            const QFontMetricsF fm(font);
            if (axis->labelsVisible() && theme->labelsVisible() && !axis->labelDelegate()) {
                p->setFont(font);
                p->setPen(tl->labelTextColor());
                for (qsizetype i = 0; i < t.labels.size(); ++i) {
                    const double f = t.labelAt[i];
                    if (f < -1e-9 || f > 1 + 1e-9)
                        continue;
                    QString text = t.labels[i];
                    if (axis->textElideMode() != Qt::ElideNone) {
                        const qreal room =
                            o == Qt::Horizontal
                                ? plot.width() / static_cast<qreal>(std::max<qsizetype>(1, t.labels.size()))
                                : kVerticalAxisBand - kTickLength - kLabelGap;
                        text = fm.elidedText(text, static_cast<Qt::TextElideMode>(axis->textElideMode()), room);
                    }
                    const QSizeF size(fm.horizontalAdvance(text), fm.height());
                    const QRectF rect = labelRect(o, f, size, tl->mainWidth());
                    drawRotated(p, rect, axis->labelsAngle(), text);
                }
            }
            if (axis->isTitleVisible() && !axis->titleText().isEmpty()) {
                const QFont titleFont = axis->titleFontSet() ? axis->titleFont() : theme->axisFont(o);
                const QFontMetricsF tm(titleFont);
                p->setFont(titleFont);
                p->setPen(axis->titleColor().isValid() ? axis->titleColor() : theme->labelTextColor());
                const QString text = axis->titleText();
                const QSizeF size(tm.horizontalAdvance(text), tm.height());
                if (o == Qt::Horizontal) {
                    const qreal top =
                        horizontalOnTop ? plot.top() - kTitleOffset - size.height() : plot.bottom() + kTitleOffset;
                    drawRotated(p, QRectF(QPointF(plot.center().x() - size.width() / 2, top), size), 0, text);
                } else {
                    const qreal cx = verticalOnRight ? plot.right() + kVerticalAxisBand * 2 / 3
                                                     : plot.left() - kVerticalAxisBand * 2 / 3;
                    const QRectF rect(QPointF(cx - size.width() / 2, plot.center().y() - size.height() / 2), size);
                    drawRotated(p, rect, verticalOnRight ? 90 : -90, text);
                }
            }
        };
        draw(horizontalAxis, Qt::Horizontal);
        draw(verticalAxis, Qt::Vertical);
    }

    static void drawRotated(QPainter *p, const QRectF &rect, qreal angle, const QString &text) {
        if (qFuzzyIsNull(angle)) {
            p->drawText(rect, Qt::AlignCenter, text);
            return;
        }
        // QPainter draws text upright, so rotated text is filled as the outlines of its glyphs.
        const QFontMetricsF fm(p->font());
        QPainterPath path;
        path.addText(QPointF(-fm.horizontalAdvance(text) / 2, -fm.height() / 2 + fm.ascent()), p->font(), text);
        p->save();
        p->translate(rect.center());
        p->rotate(angle);
        p->setBrush(p->pen().color());
        p->setPen(Qt::NoPen);
        p->drawPath(path);
        p->restore();
    }

    QList<QQuickGraphsAbstractSeries *> paintOrder() const {
        QList<QQuickGraphsAbstractSeries *> order = v->m_series;
        std::stable_sort(order.begin(), order.end(),
                         [](const auto *a, const auto *b) { return a->zValue() < b->zValue(); });
        return order;
    }

    void paintSeries(QPainter *p) const {
        for (const QQuickGraphsAbstractSeries *s : paintOrder()) {
            if (!s->isVisible())
                continue;
            p->save();
            const bool clip = v->m_clipPlotArea && s->type() != QQuickGraphsAbstractSeries::SeriesType::Pie;
            if (clip)
                p->setClipRect(plot);
            p->setOpacity(s->opacity());
            switch (s->type()) {
            case QQuickGraphsAbstractSeries::SeriesType::Line:
            case QQuickGraphsAbstractSeries::SeriesType::Spline:
                paintLine(p, static_cast<const QQuickGraphsLineSeries *>(s));
                break;
            case QQuickGraphsAbstractSeries::SeriesType::Scatter:
                paintScatter(p, static_cast<const QQuickGraphsScatterSeries *>(s));
                break;
            case QQuickGraphsAbstractSeries::SeriesType::Area:
                paintArea(p, static_cast<const QQuickGraphsAreaSeries *>(s));
                break;
            case QQuickGraphsAbstractSeries::SeriesType::Bar:
                paintBars(p, static_cast<const QQuickGraphsBarSeries *>(s));
                break;
            case QQuickGraphsAbstractSeries::SeriesType::Pie:
                paintPie(p, static_cast<const QQuickGraphsPieSeries *>(s));
                break;
            case QQuickGraphsAbstractSeries::SeriesType::Custom:
                break;
            }
            p->restore();
        }
    }

    void paintLine(QPainter *p, const QQuickGraphsLineSeries *s) const {
        if (s->points().size() < 2 || s->width() <= 0)
            return;
        QPen pen(seriesColor(s, s->color()), s->width());
        pen.setCapStyle(static_cast<Qt::PenCapStyle>(s->capStyle()));
        pen.setJoinStyle(Qt::BevelJoin);
        p->setPen(pen);
        p->setBrush(Qt::NoBrush);
        p->drawPath(xyPath(s));
    }

    void paintScatter(QPainter *p, const QQuickGraphsScatterSeries *s) const {
        if (s->pointDelegate())
            return;
        const QColor color = seriesColor(s, s->color());
        const QColor selected = s->selectedColor().isValid() ? s->selectedColor() : theme->singleHighlightColor();
        p->setPen(Qt::NoPen);
        const QList<QPointF> &points = s->points();
        for (qsizetype i = 0; i < points.size(); ++i) {
            const QPointF c = map(s, points[i]);
            p->setBrush(s->isPointSelected(static_cast<int>(i)) ? selected : color);
            p->drawRect(QRectF(c.x() - kScatterMarker / 2, c.y() - kScatterMarker / 2, kScatterMarker, kScatterMarker));
        }
    }

    // The index of an area series among the series of the view, for its theme colours.
    int areaIndex(const QQuickGraphsAbstractSeries *s) const {
        int index = 0;
        for (const QQuickGraphsAbstractSeries *other : v->m_series) {
            if (other == s)
                break;
            if (other->type() != QQuickGraphsAbstractSeries::SeriesType::Bar &&
                other->type() != QQuickGraphsAbstractSeries::SeriesType::Pie)
                ++index;
        }
        return index;
    }

    void paintArea(QPainter *p, const QQuickGraphsAreaSeries *s) const {
        const QPainterPath path = areaPath(s);
        if (path.isEmpty())
            return;
        const int index = areaIndex(s);
        QColor fill = s->color().isValid() && s->color().alpha() > 0 ? s->color() : pick(theme->seriesColors(), index);
        QColor border = s->borderColor().isValid() && s->borderColor().alpha() > 0 ? s->borderColor()
                                                                                   : pick(theme->borderColors(), index);
        if (s->isSelected()) {
            fill = s->selectedColor().isValid() && s->selectedColor().alpha() > 0 ? s->selectedColor()
                                                                                  : theme->singleHighlightColor();
            if (s->selectedBorderColor().isValid() && s->selectedBorderColor().alpha() > 0)
                border = s->selectedBorderColor();
        }
        const qreal width = s->borderWidth() >= 0 ? s->borderWidth() : theme->borderWidth();
        p->setBrush(fill);
        p->setPen(width > 0 ? QPen(border, width) : QPen(Qt::NoPen));
        p->drawPath(path);
    }

    QColor barColor(const QQuickGraphsBarSeries *s, const Bar &bar) const {
        if (bar.set->isBarSelected(bar.index))
            return bar.set->selectedColor().isValid() ? bar.set->selectedColor() : theme->singleHighlightColor();
        if (bar.set->color().isValid())
            return bar.set->color();
        return pick(s->seriesColors().isEmpty() ? theme->seriesColors() : s->seriesColors(), bar.setIndex);
    }

    QColor barBorderColor(const QQuickGraphsBarSeries *s, const Bar &bar) const {
        if (bar.set->borderColor().isValid())
            return bar.set->borderColor();
        return pick(s->borderColors().isEmpty() ? theme->borderColors() : s->borderColors(), bar.setIndex);
    }

    qreal barBorderWidth(const Bar &bar) const {
        return bar.set->borderWidth() >= 0 ? bar.set->borderWidth() : theme->borderWidth();
    }

    void paintBars(QPainter *p, const QQuickGraphsBarSeries *s) const {
        const QList<Bar> list = bars(s);
        if (!s->barDelegate()) {
            for (const Bar &bar : list) {
                const qreal w = barBorderWidth(bar);
                const QRectF r = w > 0 ? bar.rect.adjusted(w / 2, w / 2, -w / 2, -w / 2) : bar.rect;
                const qreal radius = std::min({kBarRadius, r.width() / 2, r.height() / 2});
                p->setBrush(barColor(s, bar));
                p->setPen(w > 0 ? QPen(barBorderColor(s, bar), w) : QPen(Qt::NoPen));
                p->drawRoundedRect(r, radius, radius);
            }
        }
        if (!s->labelsVisible())
            return;
        p->setFont(theme->textFont());
        const QFontMetricsF fm(theme->textFont());
        const bool vertical = xDirection() == Qt::Horizontal;
        for (const Bar &bar : list) {
            if (qFuzzyIsNull(bar.value))
                continue;
            const QString text = s->labelText(bar.value);
            const QSizeF size(fm.horizontalAdvance(text), fm.height());
            const bool negative = bar.value < 0;
            QPointF c = bar.rect.center();
            const qreal m = s->labelsMargin();
            const qreal along = (vertical ? size.height() : size.width()) / 2 + m;
            // The end of the bar is its top, or its right for horizontal bars; negative bars turn around.
            const qreal endSign = negative ? -1 : 1;
            switch (s->labelsPosition()) {
            case QQuickGraphsBarSeries::LabelsPosition::Center:
                break;
            case QQuickGraphsBarSeries::LabelsPosition::InsideEnd:
                if (vertical)
                    c.setY((negative ? bar.rect.bottom() : bar.rect.top()) + endSign * along);
                else
                    c.setX((negative ? bar.rect.left() : bar.rect.right()) - endSign * along);
                break;
            case QQuickGraphsBarSeries::LabelsPosition::InsideBase:
                if (vertical)
                    c.setY((negative ? bar.rect.top() : bar.rect.bottom()) - endSign * along);
                else
                    c.setX((negative ? bar.rect.right() : bar.rect.left()) + endSign * along);
                break;
            case QQuickGraphsBarSeries::LabelsPosition::OutsideEnd:
                if (vertical)
                    c.setY((negative ? bar.rect.bottom() : bar.rect.top()) - endSign * along);
                else
                    c.setX((negative ? bar.rect.left() : bar.rect.right()) + endSign * along);
                break;
            }
            p->setPen(bar.set->labelColor().isValid() ? bar.set->labelColor() : QColor(Qt::white));
            drawRotated(p, QRectF(c - QPointF(size.width() / 2, size.height() / 2), size), s->labelsAngle(), text);
        }
    }

    void paintPie(QPainter *p, const QQuickGraphsPieSeries *s) const {
        const QList<Slice> list = slices(s);
        for (qsizetype i = 0; i < list.size(); ++i) {
            const Slice &sl = list[i];
            if (sl.span <= 0)
                continue;
            const QColor fill = sl.slice->color().isValid() ? sl.slice->color() : pick(theme->seriesColors(), i);
            const QColor border =
                sl.slice->borderColor().isValid() ? sl.slice->borderColor() : pick(theme->borderColors(), i);
            const qreal width = sl.slice->borderWidth() > 0 ? sl.slice->borderWidth() : theme->borderWidth();
            p->setBrush(fill);
            p->setPen(width > 0 ? QPen(border, width) : QPen(Qt::NoPen));
            p->drawPath(slicePath(sl));
        }
        for (qsizetype i = 0; i < list.size(); ++i) {
            if (!s->labelShown(static_cast<int>(i)))
                continue;
            paintSliceLabel(p, list[i]);
        }
    }

    void paintSliceLabel(QPainter *p, const Slice &sl) const {
        const QQuickGraphsPieSlice *slice = sl.slice;
        const QFont font = slice->labelFontSet() ? slice->labelFont() : theme->textFont();
        const QFontMetricsF fm(font);
        const QColor color = slice->labelColor().isValid() ? slice->labelColor() : theme->labelTextColor();
        const QString text = slice->label();
        const QSizeF size(fm.horizontalAdvance(text), fm.height());
        const qreal mid = sl.start + sl.span / 2;
        const qreal rad = mid * kPi / 180;
        const QPointF dir(std::sin(rad), -std::cos(rad));
        p->setFont(font);
        if (slice->labelPosition() == QQuickGraphsPieSlice::LabelPosition::Outside) {
            const qreal arm = slice->labelArmLengthFactor() * sl.radius;
            const QPointF a = sl.centre + dir * sl.radius;
            const QPointF b = sl.centre + dir * (sl.radius + arm);
            const qreal side = dir.x() >= 0 ? 1 : -1;
            const QPointF c = b + QPointF(side * size.width(), 0); // the arm runs under the whole label
            p->setPen(QPen(color, 1));
            p->drawLine(a, b);
            p->drawLine(b, c);
            p->setPen(color);
            const QPointF centre((b.x() + c.x()) / 2, b.y() - size.height() / 2);
            p->drawText(QRectF(centre - QPointF(size.width() / 2, size.height() / 2), size), Qt::AlignCenter, text);
            return;
        }
        const QPointF centre = sl.centre + dir * (sl.hole + (sl.radius - sl.hole) * 0.6);
        qreal angle = 0;
        if (slice->labelPosition() == QQuickGraphsPieSlice::LabelPosition::InsideTangential) {
            angle = mid;
        } else if (slice->labelPosition() == QQuickGraphsPieSlice::LabelPosition::InsideNormal) {
            angle = mid + 90;
        }
        p->setPen(color);
        drawRotated(p, QRectF(centre - QPointF(size.width() / 2, size.height() / 2), size), angle, text);
    }

    const QQuickGraphsView *v;
    QGraphsTheme *theme;
    QQuickGraphsAbstractAxis *horizontalAxis = nullptr;
    QQuickGraphsAbstractAxis *verticalAxis = nullptr;
    QRectF plot;
    bool verticalOnRight = false;
    bool horizontalOnTop = false;
    bool topDown = false;
};

// --- GraphsView ----------------------------------------------------------------------------------------------------

QQuickGraphsView::QQuickGraphsView(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
}

QQuickGraphsView::~QQuickGraphsView() {
    for (QQuickGraphsAbstractSeries *s : std::as_const(m_series))
        disconnect(s, nullptr, this, nullptr);
}

QGraphsTheme *QQuickGraphsView::theme() const {
    if (m_theme)
        return m_theme;
    if (!m_defaultTheme) {
        auto *self = const_cast<QQuickGraphsView *>(this);
        self->m_defaultTheme = new QGraphsTheme(self);
        connect(self->m_defaultTheme, &QGraphsTheme::update, self, &QQuickGraphsView::scheduleUpdate);
    }
    return m_defaultTheme;
}

void QQuickGraphsView::setTheme(QGraphsTheme *theme) {
    if (m_theme == theme)
        return;
    if (m_theme)
        disconnect(m_theme, nullptr, this, nullptr);
    m_theme = theme;
    if (theme)
        connect(theme, &QGraphsTheme::update, this, &QQuickGraphsView::scheduleUpdate);
    emit themeChanged();
    scheduleUpdate();
}

QQmlListProperty<QObject> QQuickGraphsView::seriesList() {
    return {this,
            nullptr,
            &QQuickGraphsView::appendSeries,
            &QQuickGraphsView::seriesCount,
            &QQuickGraphsView::seriesAt,
            &QQuickGraphsView::clearSeries};
}

void QQuickGraphsView::appendSeries(QQmlListProperty<QObject> *list, QObject *object) {
    auto *self = static_cast<QQuickGraphsView *>(list->object);
    if (auto *series = qobject_cast<QQuickGraphsAbstractSeries *>(object)) {
        self->addSeries(series);
        return;
    }
    // Other children, such as a Timer or an item: items are shown in the view.
    self->m_otherChildren.append(object);
    if (auto *item = qobject_cast<QQuickItem *>(object))
        item->setParentItem(self);
}

qsizetype QQuickGraphsView::seriesCount(QQmlListProperty<QObject> *list) {
    return static_cast<QQuickGraphsView *>(list->object)->m_series.size();
}

QObject *QQuickGraphsView::seriesAt(QQmlListProperty<QObject> *list, qsizetype index) {
    return static_cast<QQuickGraphsView *>(list->object)->m_series.value(index);
}

void QQuickGraphsView::clearSeries(QQmlListProperty<QObject> *list) {
    auto *self = static_cast<QQuickGraphsView *>(list->object);
    while (!self->m_series.isEmpty())
        self->removeSeries(QVariant(0));
}

void QQuickGraphsView::attach(QQuickGraphsAbstractSeries *series) {
    series->setGraph(this);
    connect(series, &QQuickGraphsAbstractSeries::update, this, &QQuickGraphsView::scheduleUpdate, Qt::UniqueConnection);
    connect(series, &QQuickGraphsAbstractSeries::hoverableChanged, this, &QQuickGraphsView::updateHoverable,
            Qt::UniqueConnection);
    connect(series, &QObject::destroyed, this, [this, series] {
        m_series.removeAll(series);
        for (QQuickItem *item : m_delegateItems.take(series))
            item->deleteLater();
        scheduleUpdate();
    });
    watchAxis(series->axisX());
    watchAxis(series->axisY());
    connect(series, &QQuickGraphsAbstractSeries::axisXChanged, this, &QQuickGraphsView::watchAxis);
    connect(series, &QQuickGraphsAbstractSeries::axisYChanged, this, &QQuickGraphsView::watchAxis);
    updateHoverable();
}

void QQuickGraphsView::detach(QQuickGraphsAbstractSeries *series) {
    disconnect(series, nullptr, this, nullptr);
    series->setGraph(nullptr);
    for (QQuickItem *item : m_delegateItems.take(series))
        item->deleteLater();
    updateHoverable();
}

void QQuickGraphsView::watchAxis(QQuickGraphsAbstractAxis *axis) {
    if (axis)
        connect(axis, &QQuickGraphsAbstractAxis::update, this, &QQuickGraphsView::scheduleUpdate, Qt::UniqueConnection);
}

void QQuickGraphsView::updateHoverable() {
    bool any = false;
    for (const QQuickGraphsAbstractSeries *s : std::as_const(m_series))
        any = any || s->isHoverable();
    setAcceptHoverEvents(any);
}

void QQuickGraphsView::addSeries(QObject *series) { insertSeries(static_cast<int>(m_series.size()), series); }

void QQuickGraphsView::insertSeries(int index, QObject *object) {
    auto *series = qobject_cast<QQuickGraphsAbstractSeries *>(object);
    if (!series)
        return;
    const qsizetype existing = m_series.indexOf(series);
    if (existing >= 0) {
        m_series.removeAt(existing);
        if (index > existing)
            --index;
    } else {
        attach(series);
    }
    m_series.insert(std::clamp<qsizetype>(index, 0, m_series.size()), series);
    scheduleUpdate();
}

void QQuickGraphsView::removeSeries(const QVariant &seriesOrIndex) {
    auto *series = qobject_cast<QQuickGraphsAbstractSeries *>(seriesOrIndex.value<QObject *>());
    const qsizetype index = series ? m_series.indexOf(series) : seriesOrIndex.toInt();
    if (index < 0 || index >= m_series.size())
        return;
    detach(m_series.takeAt(index));
    scheduleUpdate();
}

bool QQuickGraphsView::hasSeries(QObject *series) const {
    return m_series.contains(qobject_cast<QQuickGraphsAbstractSeries *>(series));
}

void QQuickGraphsView::setAxisX(QQuickGraphsAbstractAxis *axis) {
    if (m_axisX == axis)
        return;
    m_axisX = axis;
    watchAxis(axis);
    emit axisXChanged();
    scheduleUpdate();
}

void QQuickGraphsView::setAxisY(QQuickGraphsAbstractAxis *axis) {
    if (m_axisY == axis)
        return;
    m_axisY = axis;
    watchAxis(axis);
    emit axisYChanged();
    scheduleUpdate();
}

QQuickGraphsAbstractAxis *QQuickGraphsView::seriesAxisX(const QQuickGraphsAbstractSeries *series) const {
    if (series && series->axisX())
        return series->axisX();
    if (m_axisX)
        return m_axisX;
    if (!m_defaultAxisX)
        const_cast<QQuickGraphsView *>(this)->m_defaultAxisX =
            new QQuickGraphsValueAxis(const_cast<QQuickGraphsView *>(this));
    return m_defaultAxisX;
}

QQuickGraphsAbstractAxis *QQuickGraphsView::seriesAxisY(const QQuickGraphsAbstractSeries *series) const {
    if (series && series->axisY())
        return series->axisY();
    if (m_axisY)
        return m_axisY;
    if (!m_defaultAxisY)
        const_cast<QQuickGraphsView *>(this)->m_defaultAxisY =
            new QQuickGraphsValueAxis(const_cast<QQuickGraphsView *>(this));
    return m_defaultAxisY;
}

QPointF QQuickGraphsView::mapToGraph(const QQuickGraphsAbstractSeries *series, const QPointF &value) const {
    return QQuickGraphsPainter(this).map(series, value);
}

QPointF QQuickGraphsView::mapFromGraph(const QQuickGraphsAbstractSeries *series, const QPointF &point) const {
    return QQuickGraphsPainter(this).unmap(series, point);
}

#define NT_GRAPHS_VIEW_SET(member, value, signal)                                                                      \
    if (member == value)                                                                                               \
        return;                                                                                                        \
    member = value;                                                                                                    \
    emit signal();                                                                                                     \
    scheduleUpdate();

void QQuickGraphsView::setMarginTop(qreal margin) { NT_GRAPHS_VIEW_SET(m_marginTop, margin, marginTopChanged) }
void QQuickGraphsView::setMarginBottom(qreal margin) { NT_GRAPHS_VIEW_SET(m_marginBottom, margin, marginBottomChanged) }
void QQuickGraphsView::setMarginLeft(qreal margin) { NT_GRAPHS_VIEW_SET(m_marginLeft, margin, marginLeftChanged) }
void QQuickGraphsView::setMarginRight(qreal margin) { NT_GRAPHS_VIEW_SET(m_marginRight, margin, marginRightChanged) }
void QQuickGraphsView::setOrientation(int orientation) {
    NT_GRAPHS_VIEW_SET(m_orientation, orientation, orientationChanged)
}
void QQuickGraphsView::setClipPlotArea(bool clip) { NT_GRAPHS_VIEW_SET(m_clipPlotArea, clip, clipPlotAreaChanged) }
void QQuickGraphsView::setAxisXSmoothing(qreal smoothing) {
    NT_GRAPHS_VIEW_SET(m_axisXSmoothing, smoothing, axisXSmoothingChanged)
}
void QQuickGraphsView::setAxisYSmoothing(qreal smoothing) {
    NT_GRAPHS_VIEW_SET(m_axisYSmoothing, smoothing, axisYSmoothingChanged)
}
void QQuickGraphsView::setGridSmoothing(qreal smoothing) {
    NT_GRAPHS_VIEW_SET(m_gridSmoothing, smoothing, gridSmoothingChanged)
}
void QQuickGraphsView::setShadowVisible(bool visible) {
    NT_GRAPHS_VIEW_SET(m_shadowVisible, visible, shadowVisibleChanged)
}
void QQuickGraphsView::setShadowColor(const QColor &color) {
    NT_GRAPHS_VIEW_SET(m_shadowColor, color, shadowColorChanged)
}
void QQuickGraphsView::setShadowBarWidth(qreal width) {
    NT_GRAPHS_VIEW_SET(m_shadowBarWidth, width, shadowBarWidthChanged)
}
void QQuickGraphsView::setShadowXOffset(qreal offset) {
    NT_GRAPHS_VIEW_SET(m_shadowXOffset, offset, shadowXOffsetChanged)
}
void QQuickGraphsView::setShadowYOffset(qreal offset) {
    NT_GRAPHS_VIEW_SET(m_shadowYOffset, offset, shadowYOffsetChanged)
}
void QQuickGraphsView::setShadowSmoothing(qreal smoothing) {
    NT_GRAPHS_VIEW_SET(m_shadowSmoothing, smoothing, shadowSmoothingChanged)
}
void QQuickGraphsView::setPanStyle(PanStyle style) { NT_GRAPHS_VIEW_SET(m_panStyle, style, panStyleChanged) }
void QQuickGraphsView::setZoomStyle(ZoomStyle style) { NT_GRAPHS_VIEW_SET(m_zoomStyle, style, zoomStyleChanged) }
void QQuickGraphsView::setZoomSensitivity(qreal sensitivity) {
    NT_GRAPHS_VIEW_SET(m_zoomSensitivity, sensitivity, zoomSensitivityChanged)
}
void QQuickGraphsView::setZoomAreaEnabled(bool enabled) {
    NT_GRAPHS_VIEW_SET(m_zoomAreaEnabled, enabled, zoomAreaEnabledChanged)
}

#undef NT_GRAPHS_VIEW_SET

void QQuickGraphsView::setZoomAreaDelegate(QQmlComponent *delegate) {
    if (m_zoomAreaDelegate == delegate)
        return;
    m_zoomAreaDelegate = delegate;
    delete m_zoomAreaItem;
    m_zoomAreaItem = nullptr;
    emit zoomAreaDelegateChanged();
}

QRectF QQuickGraphsView::plotArea() const { return QQuickGraphsPainter(this).plot; }

void QQuickGraphsView::scheduleUpdate() {
    update();
    polish();
}

void QQuickGraphsView::componentComplete() {
    QQuickPaintedItem::componentComplete();
    scheduleUpdate();
}

void QQuickGraphsView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    scheduleUpdate();
}

void QQuickGraphsView::updatePolish() {
    QQuickPaintedItem::updatePolish();
    const QRectF area = plotArea();
    if (area != m_lastPlotArea) {
        m_lastPlotArea = area;
        emit plotAreaChanged();
    }
    updateDelegates();
}

void QQuickGraphsView::paint(QPainter *painter) { QQuickGraphsPainter(this).paint(painter); }

namespace {

// Makes an item of \a component for the view, with the context of the component.
QQuickItem *createDelegate(QQmlComponent *component, QQuickItem *parent) {
    QQmlContext *context = component->creationContext();
    if (!context)
        context = qmlContext(parent);
    QObject *object = component->beginCreate(context);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        delete object;
        return nullptr;
    }
    item->setParent(parent); // the view owns it; a parent item alone does not
    item->setParentItem(parent);
    component->completeCreate();
    return item;
}

void setIfExists(QObject *object, const char *name, const QVariant &value) {
    if (object->metaObject()->indexOfProperty(name) >= 0 || object->property(name).isValid())
        object->setProperty(name, value);
}

} // namespace

void QQuickGraphsView::updateDelegates() {
    const QQuickGraphsPainter g(this);
    // The items of each series and axis, made as needed and dropped when no longer needed.
    QHash<QObject *, QList<QQuickItem *>> kept;
    const auto take = [&](QObject *owner, QQmlComponent *component, qsizetype index) -> QQuickItem * {
        QList<QQuickItem *> &list = m_delegateItems[owner];
        QList<QQuickItem *> &now = kept[owner];
        QQuickItem *item = index < list.size() ? list[index] : nullptr;
        if (!item) {
            item = createDelegate(component, this);
            if (!item)
                return nullptr;
            if (index < list.size())
                list[index] = item;
            else
                list.append(item);
        }
        now.append(item);
        item->setVisible(true);
        return item;
    };
    for (QQuickGraphsAbstractSeries *s : std::as_const(m_series)) {
        if (!s->isVisible())
            continue;
        if (auto *xy = qobject_cast<QQuickGraphsXYSeries *>(s)) {
            QQmlComponent *delegate = xy->pointDelegate();
            if (!delegate)
                continue;
            const QColor color = g.seriesColor(xy, xy->color());
            const QColor selected =
                xy->selectedColor().isValid() ? xy->selectedColor() : theme()->singleHighlightColor();
            const QList<QPointF> &points = xy->points();
            for (qsizetype i = 0; i < points.size(); ++i) {
                QQuickItem *item = take(xy, delegate, i);
                if (!item)
                    break;
                const bool isSelected = xy->isPointSelected(static_cast<int>(i));
                setIfExists(item, "pointSelected", isSelected);
                setIfExists(item, "pointColor", color);
                setIfExists(item, "pointBorderColor", color);
                setIfExists(item, "pointSelectedColor", selected);
                setIfExists(item, "pointBorderWidth", theme()->borderWidth());
                setIfExists(item, "pointValueX", points[i].x());
                setIfExists(item, "pointValueY", points[i].y());
                setIfExists(item, "pointIndex", static_cast<int>(i));
                const QPointF c = g.map(xy, points[i]);
                item->setPosition(c - QPointF(item->width() / 2, item->height() / 2));
            }
        } else if (auto *bars = qobject_cast<QQuickGraphsBarSeries *>(s)) {
            QQmlComponent *delegate = bars->barDelegate();
            if (!delegate)
                continue;
            const QList<QQuickGraphsPainter::Bar> list = g.bars(bars);
            for (qsizetype i = 0; i < list.size(); ++i) {
                const QQuickGraphsPainter::Bar &bar = list[i];
                QQuickItem *item = take(bars, delegate, i);
                if (!item)
                    break;
                setIfExists(item, "barColor", g.barColor(bars, bar));
                setIfExists(item, "barBorderColor", g.barBorderColor(bars, bar));
                setIfExists(item, "barBorderWidth", g.barBorderWidth(bar));
                setIfExists(item, "barValue", bar.value);
                setIfExists(item, "barLabel", bar.set->label());
                setIfExists(item, "barSelected", bar.set->isBarSelected(bar.index));
                setIfExists(item, "barIndex", bar.index);
                item->setPosition(bar.rect.topLeft());
                item->setSize(bar.rect.size());
            }
        }
    }
    // The label delegates of the axes.
    for (QQuickGraphsAbstractAxis *axis : {g.horizontalAxis, g.verticalAxis}) {
        if (!axis || !axis->labelDelegate() || !axis->isVisible() || !axis->labelsVisible())
            continue;
        const Qt::Orientation o = axis == g.horizontalAxis ? Qt::Horizontal : Qt::Vertical;
        const QQuickGraphsPainter::AxisTicks t = g.ticksOf(axis);
        qsizetype n = 0;
        for (qsizetype i = 0; i < t.labels.size(); ++i) {
            if (t.labelAt[i] < -1e-9 || t.labelAt[i] > 1 + 1e-9)
                continue;
            QQuickItem *item = take(axis, axis->labelDelegate(), n++);
            if (!item)
                break;
            item->setProperty("text", t.labels[i]);
            const QRectF r =
                g.labelRect(o, t.labelAt[i], QSizeF(item->width(), item->height()), g.themeLineOf(axis)->mainWidth());
            item->setPosition(r.topLeft());
            item->setRotation(axis->labelsAngle());
        }
    }
    // Items no longer needed are hidden, and dropped with their series.
    for (auto it = m_delegateItems.begin(); it != m_delegateItems.end(); ++it) {
        const QList<QQuickItem *> &now = kept.value(it.key());
        for (QQuickItem *item : std::as_const(it.value()))
            if (item && !now.contains(item))
                item->setVisible(false);
    }
}

// --- Input ---------------------------------------------------------------------------------------------------------

QQuickGraphsView::Hit QQuickGraphsView::hitTest(const QPointF &pos) const {
    const QQuickGraphsPainter g(this);
    QList<QQuickGraphsAbstractSeries *> order = g.paintOrder();
    std::reverse(order.begin(), order.end());
    for (QQuickGraphsAbstractSeries *s : std::as_const(order)) {
        if (!s->isVisible())
            continue;
        Hit hit;
        hit.series = s;
        if (auto *xy = qobject_cast<QQuickGraphsXYSeries *>(s)) {
            const QList<QPointF> &points = xy->points();
            const qreal reach =
                xy->type() == QQuickGraphsAbstractSeries::SeriesType::Scatter ? kScatterMarker / 2 : kHitDistance;
            for (qsizetype i = points.size() - 1; i >= 0; --i) {
                const QPointF c = g.map(xy, points[i]);
                if (std::fabs(c.x() - pos.x()) <= reach && std::fabs(c.y() - pos.y()) <= reach) {
                    hit.index = static_cast<int>(i);
                    hit.value = points[i];
                    return hit;
                }
            }
            // On the line between points.
            if (auto *line = qobject_cast<QQuickGraphsLineSeries *>(xy)) {
                QPainterPathStroker stroker;
                stroker.setWidth(std::max<qreal>(line->width(), 2 * kHitDistance));
                if (points.size() > 1 && stroker.createStroke(g.xyPath(xy)).contains(pos)) {
                    hit.value = g.unmap(xy, pos);
                    return hit;
                }
            }
        } else if (auto *area = qobject_cast<QQuickGraphsAreaSeries *>(s)) {
            if (g.areaPath(area).contains(pos)) {
                hit.value = g.unmap(area, pos);
                return hit;
            }
        } else if (auto *bars = qobject_cast<QQuickGraphsBarSeries *>(s)) {
            for (const QQuickGraphsPainter::Bar &bar : g.bars(bars)) {
                if (bar.rect.contains(pos)) {
                    hit.index = bar.index;
                    hit.set = bar.set;
                    return hit;
                }
            }
        } else if (auto *pie = qobject_cast<QQuickGraphsPieSeries *>(s)) {
            const QList<QQuickGraphsPainter::Slice> list = g.slices(pie);
            for (qsizetype i = 0; i < list.size(); ++i) {
                if (QQuickGraphsPainter::slicePath(list[i]).contains(pos)) {
                    hit.index = static_cast<int>(i);
                    hit.set = list[i].slice;
                    return hit;
                }
            }
        }
    }
    return {};
}

// The signal of \a kind (0 pressed, 1 released, 2 clicked, 3 double-clicked) for what was hit.
void QQuickGraphsView::emitHit(const Hit &hit, int kind) {
    if (!hit.series)
        return;
    if (auto *xy = qobject_cast<QQuickGraphsXYSeries *>(hit.series)) {
        const QPointF p = hit.index >= 0 ? xy->at(hit.index) : hit.value;
        switch (kind) {
        case 0:
            emit xy->pressed(p);
            break;
        case 1:
            emit xy->released(p);
            break;
        case 2:
            emit xy->clicked(p);
            break;
        default:
            emit xy->doubleClicked(p);
            break;
        }
    } else if (auto *area = qobject_cast<QQuickGraphsAreaSeries *>(hit.series)) {
        switch (kind) {
        case 0:
            emit area->pressed(hit.value);
            break;
        case 1:
            emit area->released(hit.value);
            break;
        case 2:
            emit area->clicked(hit.value);
            break;
        default:
            emit area->doubleClicked(hit.value);
            break;
        }
    } else if (auto *bars = qobject_cast<QQuickGraphsBarSeries *>(hit.series)) {
        auto *set = static_cast<QQuickGraphsBarSet *>(hit.set);
        switch (kind) {
        case 0:
            emit bars->pressed(hit.index, set);
            break;
        case 1:
            emit bars->released(hit.index, set);
            break;
        case 2:
            emit bars->clicked(hit.index, set);
            break;
        default:
            emit bars->doubleClicked(hit.index, set);
            break;
        }
    } else if (auto *pie = qobject_cast<QQuickGraphsPieSeries *>(hit.series)) {
        auto *slice = static_cast<QQuickGraphsPieSlice *>(hit.set);
        switch (kind) {
        case 0:
            emit pie->pressed(slice);
            break;
        case 1:
            emit pie->released(slice);
            break;
        case 2:
            emit pie->clicked(slice);
            break;
        default:
            emit pie->doubleClicked(slice);
            break;
        }
    }
}

QQuickGraphsValueAxis *QQuickGraphsView::valueAxis(Qt::Orientation orientation) const {
    const QQuickGraphsPainter g(this);
    return qobject_cast<QQuickGraphsValueAxis *>(orientation == Qt::Horizontal ? g.horizontalAxis : g.verticalAxis);
}

void QQuickGraphsView::mousePressEvent(QMouseEvent *event) {
    m_pressPos = m_lastPos = event->position();
    m_pressed = hitTest(event->position());
    m_dragged = {};
    if (m_pressed.series && m_pressed.index >= 0) {
        auto *xy = qobject_cast<QQuickGraphsXYSeries *>(m_pressed.series);
        if (xy && xy->isDraggable())
            m_dragged = m_pressed;
    }
    m_panning = !m_dragged.series && m_panStyle == PanStyle::Drag;
    m_zoomDragging = !m_dragged.series && !m_panning && m_zoomAreaEnabled;
    emitHit(m_pressed, 0);
    event->accept();
}

void QQuickGraphsView::mouseMoveEvent(QMouseEvent *event) {
    const QPointF pos = event->position();
    const QQuickGraphsPainter g(this);
    if (m_dragged.series) {
        auto *xy = static_cast<QQuickGraphsXYSeries *>(m_dragged.series);
        if (m_dragged.index < xy->count())
            xy->replace(QVariant(m_dragged.index), QVariant(g.unmap(xy, pos)));
    } else if (m_panning) {
        const QPointF delta = pos - m_lastPos;
        if (QQuickGraphsValueAxis *h = valueAxis(Qt::Horizontal); h && g.plot.width() > 0)
            h->setPan(h->pan() - delta.x() / g.plot.width() * (h->visualMax() - h->visualMin()));
        if (QQuickGraphsValueAxis *vert = valueAxis(Qt::Vertical); vert && g.plot.height() > 0)
            vert->setPan(vert->pan() + delta.y() / g.plot.height() * (vert->visualMax() - vert->visualMin()));
    } else if (m_zoomDragging) {
        if (m_zoomAreaDelegate && !m_zoomAreaItem)
            m_zoomAreaItem = createDelegate(m_zoomAreaDelegate, this);
        if (m_zoomAreaItem) {
            const QRectF r = QRectF(m_pressPos, pos).normalized();
            m_zoomAreaItem->setVisible(true);
            m_zoomAreaItem->setPosition(r.topLeft());
            m_zoomAreaItem->setSize(r.size());
        }
    }
    m_lastPos = pos;
    event->accept();
}

void QQuickGraphsView::mouseReleaseEvent(QMouseEvent *event) {
    const QPointF pos = event->position();
    const Hit released = m_dragged.series ? m_dragged : hitTest(pos);
    emitHit(m_pressed.series ? m_pressed : released, 1);
    const bool moved = (pos - m_pressPos).manhattanLength() > 4;
    if (m_zoomDragging && moved) {
        // Zooms the value axes to the box dragged.
        const QQuickGraphsPainter g(this);
        const QRectF box = QRectF(m_pressPos, pos).normalized().intersected(g.plot);
        if (box.width() > 1 && box.height() > 1) {
            if (QQuickGraphsValueAxis *h = valueAxis(Qt::Horizontal)) {
                const qreal lo =
                    h->visualMin() + (box.left() - g.plot.left()) / g.plot.width() * (h->visualMax() - h->visualMin());
                const qreal hi =
                    h->visualMin() + (box.right() - g.plot.left()) / g.plot.width() * (h->visualMax() - h->visualMin());
                h->setZoom((h->max() - h->min()) / (hi - lo));
                h->setPan((lo + hi) / 2 - (h->min() + h->max()) / 2);
            }
            if (QQuickGraphsValueAxis *vert = valueAxis(Qt::Vertical)) {
                const qreal span = vert->visualMax() - vert->visualMin();
                const qreal lo = vert->visualMin() + (g.plot.bottom() - box.bottom()) / g.plot.height() * span;
                const qreal hi = vert->visualMin() + (g.plot.bottom() - box.top()) / g.plot.height() * span;
                vert->setZoom((vert->max() - vert->min()) / (hi - lo));
                vert->setPan((lo + hi) / 2 - (vert->min() + vert->max()) / 2);
            }
        }
    }
    if (m_zoomAreaItem)
        m_zoomAreaItem->setVisible(false);
    if (!moved && m_pressed.series && released.series == m_pressed.series) {
        // A click selects what it is on, in a selectable series.
        if (m_pressed.series->isSelectable()) {
            if (auto *xy = qobject_cast<QQuickGraphsXYSeries *>(m_pressed.series); xy && m_pressed.index >= 0)
                xy->setPointSelected(m_pressed.index, !xy->isPointSelected(m_pressed.index));
            else if (auto *area = qobject_cast<QQuickGraphsAreaSeries *>(m_pressed.series))
                area->setSelected(!area->isSelected());
            else if (auto *set = qobject_cast<QQuickGraphsBarSet *>(m_pressed.set))
                set->setBarSelected(m_pressed.index, !set->isBarSelected(m_pressed.index));
            else if (auto *slice = qobject_cast<QQuickGraphsPieSlice *>(m_pressed.set))
                slice->setExploded(!slice->isExploded());
        }
        emitHit(m_pressed, 2);
    }
    m_pressed = {};
    m_dragged = {};
    m_panning = false;
    m_zoomDragging = false;
    event->accept();
}

void QQuickGraphsView::mouseDoubleClickEvent(QMouseEvent *event) {
    emitHit(hitTest(event->position()), 3);
    event->accept();
}

void QQuickGraphsView::hoverMoveEvent(QHoverEvent *event) {
    const Hit hit = hitTest(event->position());
    for (QQuickGraphsAbstractSeries *s : std::as_const(m_series))
        if (s->isHoverable())
            s->setHovered(s == hit.series);
}

void QQuickGraphsView::hoverLeaveEvent(QHoverEvent *) {
    for (QQuickGraphsAbstractSeries *s : std::as_const(m_series))
        s->setHovered(false);
}

void QQuickGraphsView::wheelEvent(QWheelEvent *event) {
    if (m_zoomStyle != ZoomStyle::Center) {
        event->ignore();
        return;
    }
    const qreal steps = event->angleDelta().y() / 120.0;
    const qreal factor = std::pow(1.0 + 0.1 * m_zoomSensitivity, steps);
    for (Qt::Orientation o : {Qt::Horizontal, Qt::Vertical})
        if (QQuickGraphsValueAxis *axis = valueAxis(o))
            axis->setZoom(std::clamp(axis->zoom() * factor, 0.01, 1000.0));
    event->accept();
}

// --- Registration --------------------------------------------------------------------------------------------------

namespace {

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                const char *uri = "QtGraphs";
                qmlRegisterModule(uri, 6, 10);
                qmlRegisterType<QQuickGraphsView>(uri, 6, 0, "GraphsView");
                qmlRegisterType<QGraphsTheme>(uri, 6, 0, "GraphsTheme");
                qmlRegisterAnonymousType<QGraphsThemeLine>(uri, 6);
                qmlRegisterType<QGraphsThemeLine>(uri, 6, 0, "GraphsLine");
                qmlRegisterUncreatableType<QQuickGraphsAbstractAxis>(uri, 6, 0, "AbstractAxis",
                                                                     QStringLiteral("AbstractAxis is abstract"));
                qmlRegisterType<QQuickGraphsValueAxis>(uri, 6, 0, "ValueAxis");
                qmlRegisterType<QQuickGraphsBarCategoryAxis>(uri, 6, 0, "BarCategoryAxis");
                qmlRegisterType<QQuickGraphsDateTimeAxis>(uri, 6, 0, "DateTimeAxis");
                qmlRegisterUncreatableType<QQuickGraphsAbstractSeries>(uri, 6, 0, "AbstractSeries",
                                                                       QStringLiteral("AbstractSeries is abstract"));
                qmlRegisterUncreatableType<QQuickGraphsXYSeries>(uri, 6, 0, "XYSeries",
                                                                 QStringLiteral("XYSeries is abstract"));
                qmlRegisterType<QQuickGraphsXYPoint>(uri, 6, 0, "XYPoint");
                qmlRegisterType<QQuickGraphsLineSeries>(uri, 6, 0, "LineSeries");
                qmlRegisterType<QQuickGraphsSplineSeries>(uri, 6, 0, "SplineSeries");
                qmlRegisterType<QQuickGraphsScatterSeries>(uri, 6, 0, "ScatterSeries");
                qmlRegisterType<QQuickGraphsAreaSeries>(uri, 6, 0, "AreaSeries");
                qmlRegisterType<QQuickGraphsBarSet>(uri, 6, 0, "BarSet");
                qmlRegisterType<QQuickGraphsBarSeries>(uri, 6, 0, "BarSeries");
                qmlRegisterType<QQuickGraphsPieSlice>(uri, 6, 0, "PieSlice");
                qmlRegisterType<QQuickGraphsPieSeries>(uri, 6, 0, "PieSeries");
                qmlRegisterUncreatableType<QQuickGraphsModelMapper>(uri, 6, 0, "ModelMapper",
                                                                    QStringLiteral("ModelMapper is abstract"));
                qmlRegisterType<QQuickGraphsXYModelMapper>(uri, 6, 0, "XYModelMapper");
                qmlRegisterType<QQuickGraphsBarModelMapper>(uri, 6, 0, "BarModelMapper");
                qmlRegisterType<QQuickGraphsPieModelMapper>(uri, 6, 0, "PieModelMapper");
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_graphs_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_graphs_qml_types = 1;        // NOLINT(readability-identifier-naming)
