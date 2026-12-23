// MIT License - see LICENSE
// Path and the path elements of QtQuick, and the SVG path data that PathSvg reads.
#include "qquickpath_p.h"

#include <QtGui/qfontmetrics.h>
#include <QtGui/qpolygon.h>
#include <QtGui/qtransform.h>

#include <algorithm>
#include <cmath>

namespace QtQuickPrivate {

namespace {

constexpr qreal pi = 3.14159265358979323846;

qreal vectorAngle(qreal ux, qreal uy, qreal vx, qreal vy) {
    const qreal sign = ux * vy - uy * vx < 0 ? -1.0 : 1.0;
    const qreal len = std::sqrt((ux * ux + uy * uy) * (vx * vx + vy * vy));
    if (len <= 0)
        return 0;
    const qreal c = std::clamp((ux * vx + uy * vy) / len, qreal(-1), qreal(1));
    return sign * std::acos(c);
}

// Reads the numbers and commands of SVG path data.
class SvgReader {
public:
    explicit SvgReader(const QString &data) : m_data(data) {}

    void skipSeparators() {
        while (m_pos < m_data.size() && (m_data.at(m_pos).isSpace() || m_data.at(m_pos) == QLatin1Char(',')))
            ++m_pos;
    }
    bool atEnd() {
        skipSeparators();
        return m_pos >= m_data.size();
    }
    bool atNumber() {
        skipSeparators();
        if (m_pos >= m_data.size())
            return false;
        const QChar c = m_data.at(m_pos);
        return c.isDigit() || c == QLatin1Char('-') || c == QLatin1Char('+') || c == QLatin1Char('.');
    }
    QChar command() {
        skipSeparators();
        return m_pos < m_data.size() ? m_data.at(m_pos++) : QChar();
    }
    bool number(qreal *out) {
        skipSeparators();
        const qsizetype begin = m_pos;
        if (m_pos < m_data.size() && (m_data.at(m_pos) == QLatin1Char('-') || m_data.at(m_pos) == QLatin1Char('+')))
            ++m_pos;
        bool digits = false;
        while (m_pos < m_data.size() && m_data.at(m_pos).isDigit()) {
            ++m_pos;
            digits = true;
        }
        if (m_pos < m_data.size() && m_data.at(m_pos) == QLatin1Char('.')) {
            ++m_pos;
            while (m_pos < m_data.size() && m_data.at(m_pos).isDigit()) {
                ++m_pos;
                digits = true;
            }
        }
        if (!digits) {
            m_pos = begin;
            return false;
        }
        if (m_pos < m_data.size() && (m_data.at(m_pos) == QLatin1Char('e') || m_data.at(m_pos) == QLatin1Char('E'))) {
            qsizetype e = m_pos + 1;
            if (e < m_data.size() && (m_data.at(e) == QLatin1Char('-') || m_data.at(e) == QLatin1Char('+')))
                ++e;
            if (e < m_data.size() && m_data.at(e).isDigit()) {
                m_pos = e;
                while (m_pos < m_data.size() && m_data.at(m_pos).isDigit())
                    ++m_pos;
            }
        }
        bool ok = false;
        *out = m_data.mid(begin, m_pos - begin).toDouble(&ok);
        return ok;
    }
    // An arc flag: a single 0 or 1, which needs no separator after it.
    bool flag(bool *out) {
        skipSeparators();
        if (m_pos < m_data.size() && (m_data.at(m_pos) == QLatin1Char('0') || m_data.at(m_pos) == QLatin1Char('1'))) {
            *out = m_data.at(m_pos) == QLatin1Char('1');
            ++m_pos;
            return true;
        }
        return false;
    }

private:
    const QString &m_data;
    qsizetype m_pos = 0;
};

} // namespace

void addEllipticArc(QPainterPath *path, const QPointF &c, qreal rx, qreal ry, qreal phi, qreal t1, qreal dt) {
    const int segments = std::max(1, static_cast<int>(std::ceil(std::fabs(dt) / (pi / 2) - 1e-9)));
    const qreal step = dt / segments;
    const qreal k = 4.0 / 3.0 * std::tan(step / 4);
    const qreal cp = std::cos(phi);
    const qreal sp = std::sin(phi);
    const auto point = [&](qreal x, qreal y) { return QPointF(c.x() + x * cp - y * sp, c.y() + x * sp + y * cp); };
    qreal t = t1;
    for (int i = 0; i < segments; ++i) {
        const qreal a = t;
        const qreal b = t + step;
        const qreal ca = std::cos(a);
        const qreal sa = std::sin(a);
        const qreal cb = std::cos(b);
        const qreal sb = std::sin(b);
        const QPointF p1 = point(rx * (ca - k * sa), ry * (sa + k * ca));
        const QPointF p2 = point(rx * (cb + k * sb), ry * (sb - k * cb));
        const QPointF p3 = point(rx * cb, ry * sb);
        path->cubicTo(p1, p2, p3);
        t = b;
    }
}

void addSvgArc(QPainterPath *path, qreal rx, qreal ry, qreal xAxisRotation, bool largeArc, bool sweep,
               const QPointF &to) {
    const QPointF from = path->currentPosition();
    if (from == to)
        return;
    rx = std::fabs(rx);
    ry = std::fabs(ry);
    if (rx <= 0 || ry <= 0) {
        path->lineTo(to);
        return;
    }
    // Endpoint to centre parameterisation, as in the SVG specification (appendix B.2.4).
    const qreal phi = xAxisRotation * pi / 180.0;
    const qreal cp = std::cos(phi);
    const qreal sp = std::sin(phi);
    const qreal dx = (from.x() - to.x()) / 2;
    const qreal dy = (from.y() - to.y()) / 2;
    const qreal x1 = cp * dx + sp * dy;
    const qreal y1 = -sp * dx + cp * dy;
    const qreal lambda = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
    if (lambda > 1) {
        const qreal s = std::sqrt(lambda);
        rx *= s;
        ry *= s;
    }
    const qreal num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
    const qreal den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
    qreal coef = den > 0 ? std::sqrt(std::max(qreal(0), num / den)) : 0;
    if (largeArc == sweep)
        coef = -coef;
    const qreal cx1 = coef * rx * y1 / ry;
    const qreal cy1 = -coef * ry * x1 / rx;
    const QPointF centre(cp * cx1 - sp * cy1 + (from.x() + to.x()) / 2, sp * cx1 + cp * cy1 + (from.y() + to.y()) / 2);
    const qreal t1 = vectorAngle(1, 0, (x1 - cx1) / rx, (y1 - cy1) / ry);
    qreal dt = vectorAngle((x1 - cx1) / rx, (y1 - cy1) / ry, (-x1 - cx1) / rx, (-y1 - cy1) / ry);
    if (!sweep && dt > 0)
        dt -= 2 * pi;
    else if (sweep && dt < 0)
        dt += 2 * pi;
    addEllipticArc(path, centre, rx, ry, phi, t1, dt);
    // Rounding can leave the last point a hair away from where the arc ends.
    path->setElementPositionAt(path->elementCount() - 1, to.x(), to.y());
}

bool addSvgPath(QPainterPath *path, const QString &data) {
    SvgReader r(data);
    QPointF current = path->currentPosition();
    QPointF subpathStart = current;
    QPointF lastControl = current; // the second control point of the last C/S or the control point of Q/T
    QChar previous;
    QChar cmd;
    while (!r.atEnd()) {
        if (!r.atNumber()) {
            cmd = r.command();
        } else if (cmd.isNull()) {
            return false;
        } else if (cmd == QLatin1Char('M')) {
            cmd = QLatin1Char('L'); // further pairs after a moveto are linetos
        } else if (cmd == QLatin1Char('m')) {
            cmd = QLatin1Char('l');
        }
        const bool rel = cmd.isLower();
        const QPointF base = rel ? current : QPointF(0, 0);
        const char c = cmd.toUpper().toLatin1();
        qreal v[7];
        const auto read = [&](int n) {
            for (int i = 0; i < n; ++i)
                if (!r.number(&v[i]))
                    return false;
            return true;
        };
        switch (c) {
        case 'Z':
            path->closeSubpath();
            current = subpathStart;
            lastControl = current;
            break;
        case 'M':
            if (!read(2))
                return false;
            current = base + QPointF(v[0], v[1]);
            path->moveTo(current);
            subpathStart = current;
            lastControl = current;
            break;
        case 'L':
            if (!read(2))
                return false;
            current = base + QPointF(v[0], v[1]);
            path->lineTo(current);
            lastControl = current;
            break;
        case 'H':
            if (!read(1))
                return false;
            current.setX(rel ? current.x() + v[0] : v[0]);
            path->lineTo(current);
            lastControl = current;
            break;
        case 'V':
            if (!read(1))
                return false;
            current.setY(rel ? current.y() + v[0] : v[0]);
            path->lineTo(current);
            lastControl = current;
            break;
        case 'C': {
            if (!read(6))
                return false;
            const QPointF c1 = base + QPointF(v[0], v[1]);
            const QPointF c2 = base + QPointF(v[2], v[3]);
            current = base + QPointF(v[4], v[5]);
            path->cubicTo(c1, c2, current);
            lastControl = c2;
            break;
        }
        case 'S': {
            if (!read(4))
                return false;
            const QChar p = previous.toUpper();
            const QPointF c1 = p == QLatin1Char('C') || p == QLatin1Char('S') ? 2 * current - lastControl : current;
            const QPointF c2 = base + QPointF(v[0], v[1]);
            current = base + QPointF(v[2], v[3]);
            path->cubicTo(c1, c2, current);
            lastControl = c2;
            break;
        }
        case 'Q': {
            if (!read(4))
                return false;
            const QPointF c1 = base + QPointF(v[0], v[1]);
            current = base + QPointF(v[2], v[3]);
            path->quadTo(c1, current);
            lastControl = c1;
            break;
        }
        case 'T': {
            if (!read(2))
                return false;
            const QChar p = previous.toUpper();
            const QPointF c1 = p == QLatin1Char('Q') || p == QLatin1Char('T') ? 2 * current - lastControl : current;
            current = base + QPointF(v[0], v[1]);
            path->quadTo(c1, current);
            lastControl = c1;
            break;
        }
        case 'A': {
            bool large = false;
            bool sweep = false;
            if (!read(3) || !r.flag(&large) || !r.flag(&sweep) || !r.number(&v[3]) || !r.number(&v[4]))
                return false;
            const QPointF to = base + QPointF(v[3], v[4]);
            addSvgArc(path, v[0], v[1], v[2], large, sweep, to);
            current = to;
            lastControl = current;
            break;
        }
        default:
            return false;
        }
        previous = cmd;
    }
    return true;
}

QList<QPointF> toPointList(const QVariant &value) {
    QList<QPointF> points;
    if (value.metaType().id() == QMetaType::QPolygonF) {
        const QPolygonF polygon = value.value<QPolygonF>();
        for (const QPointF &p : polygon)
            points.append(p);
        return points;
    }
    if (value.canConvert<QList<QPointF>>() && value.metaType().id() != QMetaType::QVariantList)
        return value.value<QList<QPointF>>();
    for (const QVariant &item : value.toList()) {
        if (item.metaType().id() == QMetaType::QPointF || item.metaType().id() == QMetaType::QPoint) {
            points.append(item.toPointF());
        } else if (item.metaType().id() == QMetaType::QVariantMap) {
            const QVariantMap map = item.toMap();
            points.append(
                QPointF(map.value(QStringLiteral("x")).toDouble(), map.value(QStringLiteral("y")).toDouble()));
        } else {
            const QVariantList pair = item.toList();
            if (pair.size() >= 2)
                points.append(QPointF(pair.at(0).toDouble(), pair.at(1).toDouble()));
        }
    }
    return points;
}

} // namespace QtQuickPrivate

namespace {

constexpr qreal kPi = 3.14159265358979323846;

void lineToOrMove(QPainterPath *path, const QPointF &point) {
    if (path->elementCount() == 0)
        path->moveTo(point);
    else
        path->lineTo(point);
}

} // namespace

// QQuickPathElement

QQuickPathElement::QQuickPathElement(QObject *parent) : QObject(parent) {}
QQuickPathElement::~QQuickPathElement() = default;

void QQuickPathElement::addToPath(QPainterPath *path, QQuickPathContext *context) {
    (void)path;
    (void)context;
}

// QQuickPathAttribute

QQuickPathAttribute::QQuickPathAttribute(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathAttribute::~QQuickPathAttribute() = default;

void QQuickPathAttribute::setName(const QString &name) {
    if (name == m_name)
        return;
    m_name = name;
    emit nameChanged();
    emit changed();
}

void QQuickPathAttribute::setValue(qreal value) {
    if (value == m_value)
        return;
    m_value = value;
    emit valueChanged();
    emit changed();
}

// QQuickPathPercent

QQuickPathPercent::QQuickPathPercent(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathPercent::~QQuickPathPercent() = default;

void QQuickPathPercent::setValue(qreal value) {
    if (value == m_value)
        return;
    m_value = value;
    emit valueChanged();
    emit changed();
}

// QQuickCurve

QQuickCurve::QQuickCurve(QObject *parent) : QQuickPathElement(parent) {}
QQuickCurve::~QQuickCurve() = default;

void QQuickCurve::setX(qreal x) {
    if (x == m_x)
        return;
    m_x = x;
    emit xChanged();
    emit changed();
}

void QQuickCurve::setY(qreal y) {
    if (y == m_y)
        return;
    m_y = y;
    emit yChanged();
    emit changed();
}

void QQuickCurve::setRelativeX(qreal x) {
    if (x == m_relativeX)
        return;
    m_relativeX = x;
    emit relativeXChanged();
    emit changed();
}

void QQuickCurve::setRelativeY(qreal y) {
    if (y == m_relativeY)
        return;
    m_relativeY = y;
    emit relativeYChanged();
    emit changed();
}

qreal QQuickCurve::resolve(qreal absolute, qreal relative, qreal from) {
    if (!std::isnan(absolute))
        return absolute;
    if (!std::isnan(relative))
        return from + relative;
    return from;
}

QPointF QQuickCurve::endPoint(const QPointF &from) const {
    return QPointF(resolve(m_x, m_relativeX, from.x()), resolve(m_y, m_relativeY, from.y()));
}

// QQuickPathMove

QQuickPathMove::QQuickPathMove(QObject *parent) : QQuickCurve(parent) {}
QQuickPathMove::~QQuickPathMove() = default;

void QQuickPathMove::addToPath(QPainterPath *path, QQuickPathContext *context) {
    context->current = endPoint(context->current);
    context->start = context->current;
    path->moveTo(context->current);
}

// QQuickPathLine

QQuickPathLine::QQuickPathLine(QObject *parent) : QQuickCurve(parent) {}
QQuickPathLine::~QQuickPathLine() = default;

void QQuickPathLine::addToPath(QPainterPath *path, QQuickPathContext *context) {
    context->current = endPoint(context->current);
    lineToOrMove(path, context->current);
}

// QQuickPathQuad

QQuickPathQuad::QQuickPathQuad(QObject *parent) : QQuickCurve(parent) {}
QQuickPathQuad::~QQuickPathQuad() = default;

void QQuickPathQuad::setControlX(qreal x) {
    m_controlXSet = true;
    if (x == m_controlX)
        return;
    m_controlX = x;
    emit controlXChanged();
    emit changed();
}

void QQuickPathQuad::setControlY(qreal y) {
    m_controlYSet = true;
    if (y == m_controlY)
        return;
    m_controlY = y;
    emit controlYChanged();
    emit changed();
}

void QQuickPathQuad::setRelativeControlX(qreal x) {
    if (x == m_relativeControlX)
        return;
    m_relativeControlX = x;
    emit relativeControlXChanged();
    emit changed();
}

void QQuickPathQuad::setRelativeControlY(qreal y) {
    if (y == m_relativeControlY)
        return;
    m_relativeControlY = y;
    emit relativeControlYChanged();
    emit changed();
}

void QQuickPathQuad::addToPath(QPainterPath *path, QQuickPathContext *context) {
    const QPointF from = context->current;
    const qreal cx = m_controlXSet || std::isnan(m_relativeControlX) ? m_controlX : from.x() + m_relativeControlX;
    const qreal cy = m_controlYSet || std::isnan(m_relativeControlY) ? m_controlY : from.y() + m_relativeControlY;
    context->current = endPoint(from);
    if (path->elementCount() == 0)
        path->moveTo(from);
    path->quadTo(QPointF(cx, cy), context->current);
}

// QQuickPathCubic

QQuickPathCubic::QQuickPathCubic(QObject *parent) : QQuickCurve(parent) {}
QQuickPathCubic::~QQuickPathCubic() = default;

void QQuickPathCubic::notify(int index, bool relative) {
    switch (index) {
    case 0:
        relative ? emit relativeControl1XChanged() : emit control1XChanged();
        break;
    case 1:
        relative ? emit relativeControl1YChanged() : emit control1YChanged();
        break;
    case 2:
        relative ? emit relativeControl2XChanged() : emit control2XChanged();
        break;
    default:
        relative ? emit relativeControl2YChanged() : emit control2YChanged();
        break;
    }
    emit changed();
}

void QQuickPathCubic::set(int index, qreal value) {
    m_set[index] = true;
    if (m_c[index] == value)
        return;
    m_c[index] = value;
    notify(index, false);
}

void QQuickPathCubic::setRelative(int index, qreal value) {
    if (m_r[index] == value)
        return;
    m_r[index] = value;
    notify(index, true);
}

void QQuickPathCubic::addToPath(QPainterPath *path, QQuickPathContext *context) {
    const QPointF from = context->current;
    qreal c[4];
    for (int i = 0; i < 4; ++i) {
        const qreal origin = i % 2 == 0 ? from.x() : from.y();
        c[i] = m_set[i] || std::isnan(m_r[i]) ? m_c[i] : origin + m_r[i];
    }
    context->current = endPoint(from);
    if (path->elementCount() == 0)
        path->moveTo(from);
    path->cubicTo(QPointF(c[0], c[1]), QPointF(c[2], c[3]), context->current);
}

// QQuickPathArc

QQuickPathArc::QQuickPathArc(QObject *parent) : QQuickCurve(parent) {}
QQuickPathArc::~QQuickPathArc() = default;

void QQuickPathArc::setRadiusX(qreal radius) {
    if (radius == m_radiusX)
        return;
    m_radiusX = radius;
    emit radiusXChanged();
    emit changed();
}

void QQuickPathArc::setRadiusY(qreal radius) {
    if (radius == m_radiusY)
        return;
    m_radiusY = radius;
    emit radiusYChanged();
    emit changed();
}

void QQuickPathArc::setUseLargeArc(bool large) {
    if (large == m_largeArc)
        return;
    m_largeArc = large;
    emit useLargeArcChanged();
    emit changed();
}

void QQuickPathArc::setDirection(ArcDirection direction) {
    if (direction == m_direction)
        return;
    m_direction = direction;
    emit directionChanged();
    emit changed();
}

void QQuickPathArc::setXAxisRotation(qreal rotation) {
    if (rotation == m_rotation)
        return;
    m_rotation = rotation;
    emit xAxisRotationChanged();
    emit changed();
}

void QQuickPathArc::addToPath(QPainterPath *path, QQuickPathContext *context) {
    const QPointF from = context->current;
    context->current = endPoint(from);
    if (path->elementCount() == 0)
        path->moveTo(from);
    // With y down, a clockwise arc is SVG's positive sweep.
    QtQuickPrivate::addSvgArc(path, m_radiusX, m_radiusY, m_rotation, m_largeArc, m_direction == Clockwise,
                              context->current);
}

// QQuickPathAngleArc

QQuickPathAngleArc::QQuickPathAngleArc(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathAngleArc::~QQuickPathAngleArc() = default;

#define NT_ANGLE_ARC_SETTER(name, member, signal)                                                                      \
    void QQuickPathAngleArc::name(qreal v) {                                                                           \
        if (v == member)                                                                                               \
            return;                                                                                                    \
        member = v;                                                                                                    \
        emit signal();                                                                                                 \
        emit changed();                                                                                                \
    }
NT_ANGLE_ARC_SETTER(setCenterX, m_centerX, centerXChanged)
NT_ANGLE_ARC_SETTER(setCenterY, m_centerY, centerYChanged)
NT_ANGLE_ARC_SETTER(setRadiusX, m_radiusX, radiusXChanged)
NT_ANGLE_ARC_SETTER(setRadiusY, m_radiusY, radiusYChanged)
NT_ANGLE_ARC_SETTER(setStartAngle, m_startAngle, startAngleChanged)
NT_ANGLE_ARC_SETTER(setSweepAngle, m_sweepAngle, sweepAngleChanged)
#undef NT_ANGLE_ARC_SETTER

void QQuickPathAngleArc::setMoveToStart(bool move) {
    if (move == m_moveToStart)
        return;
    m_moveToStart = move;
    emit moveToStartChanged();
    emit changed();
}

void QQuickPathAngleArc::addToPath(QPainterPath *path, QQuickPathContext *context) {
    // Angles are in degrees, clockwise from three o'clock, as y points down.
    const qreal sweep = std::clamp(m_sweepAngle, qreal(-360), qreal(360));
    const qreal start = m_startAngle * kPi / 180.0;
    const QPointF centre(m_centerX, m_centerY);
    const QPointF first(m_centerX + m_radiusX * std::cos(start), m_centerY + m_radiusY * std::sin(start));
    if (m_moveToStart || path->elementCount() == 0) {
        path->moveTo(first);
        context->start = first;
    } else {
        path->lineTo(first);
    }
    if (sweep != 0)
        QtQuickPrivate::addEllipticArc(path, centre, m_radiusX, m_radiusY, 0, start, sweep * kPi / 180.0);
    context->current = path->currentPosition();
}

// QQuickPathCatmullRomCurve

QQuickPathCatmullRomCurve::QQuickPathCatmullRomCurve(QObject *parent) : QQuickCurve(parent) {}
QQuickPathCatmullRomCurve::~QQuickPathCatmullRomCurve() = default;

void QQuickPathCatmullRomCurve::addToPath(QPainterPath *path, QQuickPathContext *context) {
    // QQuickPath::path() draws runs of these as one spline; alone, the element is a line.
    context->current = endPoint(context->current);
    lineToOrMove(path, context->current);
}

// QQuickPathSvg

QQuickPathSvg::QQuickPathSvg(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathSvg::~QQuickPathSvg() = default;

void QQuickPathSvg::setPath(const QString &path) {
    if (path == m_path)
        return;
    m_path = path;
    emit pathChanged();
    emit changed();
}

void QQuickPathSvg::addToPath(QPainterPath *path, QQuickPathContext *context) {
    QtQuickPrivate::addSvgPath(path, m_path);
    context->current = path->currentPosition();
}

// QQuickPathPolyline

QQuickPathPolyline::QQuickPathPolyline(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathPolyline::~QQuickPathPolyline() = default;

void QQuickPathPolyline::setPath(const QVariant &path) {
    const QPointF oldStart = start();
    m_value = path;
    m_points = QtQuickPrivate::toPointList(path);
    emit pathChanged();
    if (start() != oldStart)
        emit startChanged();
    emit changed();
}

void QQuickPathPolyline::addToPath(QPainterPath *path, QQuickPathContext *context) {
    if (m_points.isEmpty())
        return;
    path->moveTo(m_points.first());
    for (qsizetype i = 1; i < m_points.size(); ++i)
        path->lineTo(m_points.at(i));
    context->current = m_points.last();
}

// QQuickPathMultiline

QQuickPathMultiline::QQuickPathMultiline(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathMultiline::~QQuickPathMultiline() = default;

QPointF QQuickPathMultiline::start() const {
    for (const QList<QPointF> &line : m_lines)
        if (!line.isEmpty())
            return line.first();
    return QPointF();
}

void QQuickPathMultiline::setPaths(const QVariant &paths) {
    const QPointF oldStart = start();
    m_value = paths;
    m_lines.clear();
    for (const QVariant &line : paths.toList())
        m_lines.append(QtQuickPrivate::toPointList(line));
    emit pathsChanged();
    if (start() != oldStart)
        emit startChanged();
    emit changed();
}

void QQuickPathMultiline::addToPath(QPainterPath *path, QQuickPathContext *context) {
    for (const QList<QPointF> &line : m_lines) {
        if (line.isEmpty())
            continue;
        path->moveTo(line.first());
        for (qsizetype i = 1; i < line.size(); ++i)
            path->lineTo(line.at(i));
        context->current = line.last();
    }
}

// QQuickPathRectangle

QQuickPathRectangle::QQuickPathRectangle(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathRectangle::~QQuickPathRectangle() = default;

void QQuickPathRectangle::setX(qreal x) {
    if (x == m_rect.x())
        return;
    m_rect.moveLeft(x);
    emit xChanged();
    emit changed();
}

void QQuickPathRectangle::setY(qreal y) {
    if (y == m_rect.y())
        return;
    m_rect.moveTop(y);
    emit yChanged();
    emit changed();
}

void QQuickPathRectangle::setWidth(qreal width) {
    if (width == m_rect.width())
        return;
    m_rect.setWidth(width);
    emit widthChanged();
    emit changed();
}

void QQuickPathRectangle::setHeight(qreal height) {
    if (height == m_rect.height())
        return;
    m_rect.setHeight(height);
    emit heightChanged();
    emit changed();
}

void QQuickPathRectangle::setStrokeAdjustment(qreal adjustment) {
    if (adjustment == m_strokeAdjustment)
        return;
    m_strokeAdjustment = adjustment;
    emit strokeAdjustmentChanged();
    emit changed();
}

void QQuickPathRectangle::setRadius(qreal radius) {
    if (radius == m_radius)
        return;
    m_radius = radius;
    emit radiusChanged();
    for (int i = 0; i < 4; ++i)
        if (m_corners[i] < 0)
            notifyCorner(i);
    emit changed();
}

qreal QQuickPathRectangle::corner(int index) const { return m_corners[index] >= 0 ? m_corners[index] : m_radius; }

void QQuickPathRectangle::notifyCorner(int index) {
    switch (index) {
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

void QQuickPathRectangle::setCorner(int index, qreal radius) {
    if (radius == m_corners[index])
        return;
    m_corners[index] = radius;
    notifyCorner(index);
    emit changed();
}

void QQuickPathRectangle::setBevel(bool bevel) {
    if (bevel == m_bevel)
        return;
    m_bevel = bevel;
    emit bevelChanged();
    emit changed();
}

void QQuickPathRectangle::addToPath(QPainterPath *path, QQuickPathContext *context) {
    const qreal a = m_strokeAdjustment / 2;
    const QRectF r = m_rect.adjusted(a, a, -a, -a);
    if (r.width() <= 0 || r.height() <= 0)
        return;
    const qreal limit = std::min(r.width(), r.height()) / 2;
    const qreal tl = std::clamp(corner(0) - a, qreal(0), limit);
    const qreal tr = std::clamp(corner(1) - a, qreal(0), limit);
    const qreal bl = std::clamp(corner(2) - a, qreal(0), limit);
    const qreal br = std::clamp(corner(3) - a, qreal(0), limit);
    const auto cornerTo = [&](const QRectF &box, qreal startAngle, const QPointF &end) {
        if (box.width() <= 0)
            return;
        if (m_bevel)
            path->lineTo(end);
        else
            path->arcTo(box, startAngle, -90);
    };
    path->moveTo(r.left() + tl, r.top());
    path->lineTo(r.right() - tr, r.top());
    cornerTo(QRectF(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr), 90, QPointF(r.right(), r.top() + tr));
    path->lineTo(r.right(), r.bottom() - br);
    cornerTo(QRectF(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br), 0, QPointF(r.right() - br, r.bottom()));
    path->lineTo(r.left() + bl, r.bottom());
    cornerTo(QRectF(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl), 270, QPointF(r.left(), r.bottom() - bl));
    path->lineTo(r.left(), r.top() + tl);
    cornerTo(QRectF(r.left(), r.top(), 2 * tl, 2 * tl), 180, QPointF(r.left() + tl, r.top()));
    path->closeSubpath();
    context->start = QPointF(r.left() + tl, r.top());
    context->current = context->start;
}

// QQuickPathText

QQuickPathText::QQuickPathText(QObject *parent) : QQuickPathElement(parent) {}
QQuickPathText::~QQuickPathText() = default;

void QQuickPathText::setX(qreal x) {
    if (x == m_x)
        return;
    m_x = x;
    emit xChanged();
    emit changed();
}

void QQuickPathText::setY(qreal y) {
    if (y == m_y)
        return;
    m_y = y;
    emit yChanged();
    emit changed();
}

void QQuickPathText::setText(const QString &text) {
    if (text == m_text)
        return;
    m_text = text;
    emit textChanged();
    emit changed();
}

void QQuickPathText::setFont(const QFont &font) {
    if (font == m_font)
        return;
    m_font = font;
    emit fontChanged();
    emit changed();
}

qreal QQuickPathText::width() const { return QFontMetricsF(m_font).horizontalAdvance(m_text); }

qreal QQuickPathText::height() const { return QFontMetricsF(m_font).height(); }

void QQuickPathText::addToPath(QPainterPath *path, QQuickPathContext *context) {
    if (m_text.isEmpty())
        return;
    // x and y are the top left corner of the text.
    path->addText(QPointF(m_x, m_y + QFontMetricsF(m_font).ascent()), m_font, m_text);
    context->current = path->currentPosition();
}

// QQuickPath

namespace {

void appendElement(QQmlListProperty<QQuickPathElement> *list, QQuickPathElement *element) {
    static_cast<QQuickPath *>(list->object)->appendElement(element);
}

qsizetype countElements(QQmlListProperty<QQuickPathElement> *list) {
    return static_cast<QQuickPath *>(list->object)->elements().size();
}

QQuickPathElement *elementAt(QQmlListProperty<QQuickPathElement> *list, qsizetype index) {
    return static_cast<QQuickPath *>(list->object)->elements().value(index);
}

void clearElements(QQmlListProperty<QQuickPathElement> *list) {
    static_cast<QQuickPath *>(list->object)->clearElements();
}

} // namespace

QQuickPath::QQuickPath(QObject *parent) : QObject(parent) {}

QQuickPath::~QQuickPath() {
    // Elements that are children go after this destructor, and must not reach the path as they go.
    for (QQuickPathElement *e : std::as_const(m_elements))
        disconnect(e, nullptr, this, nullptr);
}

QQmlListProperty<QQuickPathElement> QQuickPath::pathElements() {
    return QQmlListProperty<QQuickPathElement>(this, nullptr, &::appendElement, &countElements, &elementAt,
                                               &::clearElements);
}

void QQuickPath::appendElement(QQuickPathElement *element) {
    if (!element)
        return;
    if (!element->parent())
        element->setParent(this);
    m_elements.append(element);
    connect(element, &QQuickPathElement::changed, this, &QQuickPath::elementChanged);
    connect(element, &QObject::destroyed, this, [this, element] {
        m_elements.removeAll(element);
        invalidate();
    });
    invalidate();
}

void QQuickPath::clearElements() {
    for (QQuickPathElement *e : std::as_const(m_elements))
        disconnect(e, nullptr, this, nullptr);
    m_elements.clear();
    invalidate();
}

void QQuickPath::elementChanged() { invalidate(); }

void QQuickPath::invalidate() {
    m_cacheValid = false;
    pathChanged();
    emit changed();
}

qreal QQuickPath::startX() const { return std::isnan(m_startX) ? 0 : m_startX; }

void QQuickPath::setStartX(qreal x) {
    if (x == m_startX)
        return;
    m_startX = x;
    emit startXChanged();
    invalidate();
}

void QQuickPath::resetStartX() { setStartX(std::numeric_limits<qreal>::quiet_NaN()); }

qreal QQuickPath::startY() const { return std::isnan(m_startY) ? 0 : m_startY; }

void QQuickPath::setStartY(qreal y) {
    if (y == m_startY)
        return;
    m_startY = y;
    emit startYChanged();
    invalidate();
}

void QQuickPath::resetStartY() { setStartY(std::numeric_limits<qreal>::quiet_NaN()); }

void QQuickPath::setSimplify(bool simplify) {
    if (simplify == m_simplify)
        return;
    m_simplify = simplify;
    emit simplifyChanged();
    invalidate();
}

void QQuickPath::setScale(const QSizeF &scale) {
    if (scale == m_scale)
        return;
    m_scale = scale;
    emit scaleChanged();
    invalidate();
}

void QQuickPath::setAsynchronous(bool asynchronous) {
    if (asynchronous == m_asynchronous)
        return;
    m_asynchronous = asynchronous;
    emit asynchronousChanged();
}

QPainterPath QQuickPath::path() const {
    if (m_cacheValid)
        return m_cache;
    m_cache = buildPath(nullptr);
    m_cacheValid = true;
    return m_cache;
}

QList<qreal> QQuickPath::elementPercents() const {
    QList<qreal> lengths;
    buildPath(&lengths);
    const qreal total = lengths.isEmpty() ? 0 : lengths.constLast();
    for (qreal &l : lengths)
        l = total > 0 ? l / total : 0;
    return lengths;
}

QPainterPath QQuickPath::buildPath(QList<qreal> *lengths) const {
    if (lengths) {
        lengths->clear();
        lengths->reserve(m_elements.size());
    }
    // The length of the path so far, after each element, for elementPercents().
    const auto record = [lengths](const QPainterPath &p) {
        if (lengths)
            lengths->append(p.elementCount() > 1 ? p.length() : 0);
    };
    QPainterPath path;
    QQuickPathContext context;
    context.start = QPointF(startX(), startY());
    context.current = context.start;
    // Elements that go from where the path is need a start; the others say where they begin.
    const auto needsStart = [](const QQuickPathElement *e) {
        return qobject_cast<const QQuickCurve *>(e) && !qobject_cast<const QQuickPathMove *>(e);
    };
    bool first = true;
    const bool startSet = !std::isnan(m_startX) || !std::isnan(m_startY);
    for (qsizetype i = 0; i < m_elements.size(); ++i) {
        QQuickPathElement *e = m_elements.at(i);
        if (!e || !e->isDrawing()) {
            record(path);
            continue;
        }
        if (first) {
            first = false;
            if (startSet || needsStart(e))
                path.moveTo(context.start);
        }
        if (qobject_cast<QQuickPathCatmullRomCurve *>(e)) {
            // A run of PathCurve elements: a Catmull-Rom spline through the points.
            QList<QPointF> points{context.current};
            qsizetype j = i;
            for (; j < m_elements.size(); ++j) {
                auto *curve = qobject_cast<QQuickPathCatmullRomCurve *>(m_elements.at(j));
                if (!curve)
                    break;
                points.append(curve->endPoint(points.last()));
            }
            const qsizetype n = points.size();
            const bool loop = n > 3 && points.first() == points.last();
            const auto at = [&](qsizetype k) {
                if (k < 0)
                    return loop ? points.at(n - 2) : points.first();
                if (k >= n)
                    return loop ? points.at(1) : points.last();
                return points.at(k);
            };
            if (path.elementCount() == 0)
                path.moveTo(points.first());
            for (qsizetype k = 0; k + 1 < n; ++k) {
                const QPointF c1 = at(k) + (at(k + 1) - at(k - 1)) / 6.0;
                const QPointF c2 = at(k + 1) - (at(k + 2) - at(k)) / 6.0;
                path.cubicTo(c1, c2, at(k + 1));
                record(path);
            }
            context.current = points.last();
            i = j - 1;
            continue;
        }
        e->addToPath(&path, &context);
        record(path);
    }
    if (m_scale != QSizeF(1, 1))
        path = QTransform::fromScale(m_scale.width(), m_scale.height()).map(path);
    if (m_simplify)
        path = path.simplified();
    return path;
}

bool QQuickPath::isClosed() const {
    const QPainterPath p = path();
    if (p.elementCount() < 2)
        return false;
    const QPointF a = p.elementAt(0);
    const QPointF b = p.elementAt(p.elementCount() - 1);
    return qFuzzyCompare(a.x() + 1, b.x() + 1) && qFuzzyCompare(a.y() + 1, b.y() + 1);
}

QPointF QQuickPath::pointAtPercent(qreal t) const {
    const QPainterPath p = path();
    if (p.isEmpty())
        return QPointF();
    return p.pointAtPercent(std::clamp(t, qreal(0), qreal(1)));
}

#include "moc_qquickpath_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
