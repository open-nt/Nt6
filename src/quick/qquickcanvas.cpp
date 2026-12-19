// MIT License - see LICENSE
// Canvas and its "2d" context: the HTML canvas drawing API on an image, which the item shows.
#include "qquickcanvas_p.h"
#include "qquickimage_p.h"
#include "qquickpath_p.h"
#include "qquickshapes_p.h"
#include "qsgpainternode_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qregularexpression.h>
#include <QtCore/qtimer.h>
#include <QtGui/qfontmetrics.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace {

constexpr qreal kPi = 3.14159265358979323846;

// Reads a color: a QColor, or a string in CSS or QML notation ("red", "#ff0000", "rgba(255, 0, 0, 0.5)",
// "hsl(120, 100%, 50%)").
bool toColor(const QVariant &value, QColor *out) {
    if (value.metaType().id() == QMetaType::QColor) {
        *out = value.value<QColor>();
        return out->isValid();
    }
    if (value.metaType().id() != QMetaType::QString && value.metaType().id() != QMetaType::QByteArray)
        return false;
    const QString s = value.toString().trimmed().toLower();
    static const QRegularExpression functional(QStringLiteral(R"(^(rgba?|hsla?)\(([^)]*)\)$)"));
    const QRegularExpressionMatch m = functional.match(s);
    if (m.hasMatch()) {
        const QString fn = m.captured(1);
        QStringList parts = m.captured(2).split(QRegularExpression(QStringLiteral(R"([\s,/]+)")), Qt::SkipEmptyParts);
        if (parts.size() < 3)
            return false;
        const auto number = [](QString part, qreal scaleForPercent, bool *ok) {
            const bool percent = part.endsWith(QLatin1Char('%'));
            if (percent)
                part.chop(1);
            const qreal v = part.toDouble(ok);
            return percent ? v / 100.0 * scaleForPercent : v;
        };
        bool ok = true;
        qreal alpha = 1;
        if (parts.size() >= 4) {
            bool okA = false;
            alpha = number(parts.at(3), 1, &okA);
            ok = ok && okA;
        }
        if (fn.startsWith(QLatin1String("rgb"))) {
            bool a = false;
            bool b = false;
            bool c = false;
            const qreal r = number(parts.at(0), 255, &a);
            const qreal g = number(parts.at(1), 255, &b);
            const qreal bl = number(parts.at(2), 255, &c);
            if (!(ok && a && b && c))
                return false;
            *out = QColor::fromRgbF(static_cast<float>(std::clamp(r / 255.0, 0.0, 1.0)),
                                    static_cast<float>(std::clamp(g / 255.0, 0.0, 1.0)),
                                    static_cast<float>(std::clamp(bl / 255.0, 0.0, 1.0)),
                                    static_cast<float>(std::clamp(alpha, 0.0, 1.0)));
            return true;
        }
        bool a = false;
        bool b = false;
        bool c = false;
        qreal h = number(parts.at(0), 360, &a);
        const qreal sat = number(parts.at(1), 1, &b);
        const qreal light = number(parts.at(2), 1, &c);
        if (!(ok && a && b && c))
            return false;
        h = std::fmod(std::fmod(h, 360.0) + 360.0, 360.0) / 360.0;
        *out = QColor::fromHslF(static_cast<float>(h), static_cast<float>(std::clamp(sat, 0.0, 1.0)),
                                static_cast<float>(std::clamp(light, 0.0, 1.0)),
                                static_cast<float>(std::clamp(alpha, 0.0, 1.0)));
        return true;
    }
    if (s == QLatin1String("transparent")) {
        *out = QColor(0, 0, 0, 0);
        return true;
    }
    const QColor c(value.toString().trimmed());
    if (!c.isValid())
        return false;
    *out = c;
    return true;
}

QObject *toObject(const QVariant &value) {
    if (value.metaType().flags() & QMetaType::PointerToQObject)
        return *static_cast<QObject *const *>(value.constData());
    return nullptr;
}

// Reads a CSS font ("italic bold 12px/30px Georgia, serif") into `font`; false if it is not one.
bool parseFont(const QString &css, QFont *font) {
    static const QRegularExpression sizeRe(QStringLiteral(R"(^(\d+(?:\.\d+)?|\.\d+)(px|pt|em|%)(?:/\S+)?$)"));
    const QStringList words = css.simplified().split(QLatin1Char(' '));
    QFont f;
    qsizetype i = 0;
    bool sized = false;
    for (; i < words.size(); ++i) {
        const QString w = words.at(i).toLower();
        const QRegularExpressionMatch m = sizeRe.match(w);
        if (m.hasMatch()) {
            const qreal size = m.captured(1).toDouble();
            const QString unit = m.captured(2);
            if (unit == QLatin1String("pt"))
                f.setPointSizeF(size);
            else if (unit == QLatin1String("em"))
                f.setPixelSize(std::max(1, qRound(size * 16)));
            else if (unit == QLatin1String("%"))
                f.setPixelSize(std::max(1, qRound(size / 100.0 * 16)));
            else
                f.setPixelSize(std::max(1, qRound(size)));
            sized = true;
            ++i;
            break;
        }
        if (w == QLatin1String("italic") || w == QLatin1String("oblique")) {
            f.setItalic(true);
        } else if (w == QLatin1String("bold") || w == QLatin1String("bolder")) {
            f.setBold(true);
        } else if (w == QLatin1String("lighter")) {
            f.setWeight(QFont::Light);
        } else if (w == QLatin1String("normal") || w == QLatin1String("small-caps")) {
            // the default style, variant or weight
        } else {
            bool ok = false;
            const int weight = w.toInt(&ok);
            if (!ok || weight < 1 || weight > 1000)
                return false;
            f.setWeight(static_cast<QFont::Weight>(weight));
        }
    }
    if (!sized)
        return false;
    // The first family of the list; generic families keep their CSS names, which fontconfig knows.
    const QString families = words.mid(i).join(QLatin1Char(' '));
    QString family = families.section(QLatin1Char(','), 0, 0).trimmed();
    if (family.size() >= 2 && (family.startsWith(QLatin1Char('"')) || family.startsWith(QLatin1Char('\''))))
        family = family.mid(1, family.size() - 2);
    if (!family.isEmpty())
        f.setFamily(family);
    *font = f;
    return true;
}

// Blurs `image` (premultiplied) with three box blurs, which come close to a Gaussian of `sigma` pixels.
void blur(QImage *image, qreal sigma) {
    if (sigma <= 0 || image->isNull())
        return;
    const int w = image->width();
    const int h = image->height();
    const int radius = std::max(1, static_cast<int>(std::lround(sigma * std::sqrt(3.0))) / 1);
    std::vector<uint> line(static_cast<std::size_t>(std::max(w, h)));
    const auto pass = [&](uint *data, int count, int stride) {
        for (int k = 0; k < count; ++k)
            line[static_cast<std::size_t>(k)] = data[k * stride];
        int sum[4] = {0, 0, 0, 0};
        const auto add = [&](uint p, int sign) {
            sum[0] += sign * static_cast<int>(p >> 24);
            sum[1] += sign * static_cast<int>((p >> 16) & 0xff);
            sum[2] += sign * static_cast<int>((p >> 8) & 0xff);
            sum[3] += sign * static_cast<int>(p & 0xff);
        };
        const auto at = [&](int k) { return k < 0 || k >= count ? 0u : line[static_cast<std::size_t>(k)]; };
        for (int k = -radius; k <= radius; ++k)
            add(at(k), 1);
        const int window = 2 * radius + 1;
        for (int k = 0; k < count; ++k) {
            data[k * stride] = (static_cast<uint>(sum[0] / window) << 24) | (static_cast<uint>(sum[1] / window) << 16) |
                               (static_cast<uint>(sum[2] / window) << 8) | static_cast<uint>(sum[3] / window);
            add(at(k + radius + 1), 1);
            add(at(k - radius), -1);
        }
    };
    for (int round = 0; round < 3; ++round) {
        for (int y = 0; y < h; ++y)
            pass(reinterpret_cast<uint *>(image->scanLine(y)), w, 1);
        const int stride = static_cast<int>(image->bytesPerLine() / 4);
        auto *bits = reinterpret_cast<uint *>(image->bits());
        for (int x = 0; x < w; ++x)
            pass(bits + x, h, stride);
    }
}

QImage imageFromData(const QVariant &value) {
    const QVariantMap map = value.toMap();
    const int w = map.value(QStringLiteral("width")).toInt();
    const int h = map.value(QStringLiteral("height")).toInt();
    if (w <= 0 || h <= 0)
        return QImage();
    const QVariantList data = map.value(QStringLiteral("data")).toList();
    QImage image(w, h, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    const qsizetype count = std::min<qsizetype>(data.size() / 4, qsizetype(w) * h);
    for (qsizetype i = 0; i < count; ++i) {
        const auto channel = [&](qsizetype k) { return std::clamp(data.at(i * 4 + k).toInt(), 0, 255); };
        image.setPixel(static_cast<int>(i % w), static_cast<int>(i / w),
                       qRgba(channel(0), channel(1), channel(2), channel(3)));
    }
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

QVariantMap dataFromImage(const QImage &source) {
    const QImage image = source.convertToFormat(QImage::Format_ARGB32);
    QVariantList data;
    data.reserve(static_cast<qsizetype>(image.width()) * image.height() * 4);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb p = image.pixel(x, y);
            data << qRed(p) << qGreen(p) << qBlue(p) << qAlpha(p);
        }
    }
    QVariantMap map;
    map.insert(QStringLiteral("width"), image.width());
    map.insert(QStringLiteral("height"), image.height());
    map.insert(QStringLiteral("data"), data);
    return map;
}

} // namespace

// QQuickCanvasGradient

QQuickCanvasGradient::QQuickCanvasGradient(Kind kind, const QList<qreal> &geometry, QObject *parent)
    : QObject(parent), m_kind(kind), m_geometry(geometry) {}

QQuickCanvasGradient::~QQuickCanvasGradient() = default;

void QQuickCanvasGradient::addColorStop(qreal offset, const QVariant &color) {
    QColor c;
    if (!(offset >= 0 && offset <= 1) || !toColor(color, &c))
        return;
    // Stops at the same offset keep the order they were added in.
    auto it = std::upper_bound(m_stops.begin(), m_stops.end(), offset,
                               [](qreal o, const QGradientStop &s) { return o < s.first; });
    m_stops.insert(it, {offset, c});
}

QBrush QQuickCanvasGradient::brush() const {
    const QList<qreal> &g = m_geometry;
    switch (m_kind) {
    case Linear: {
        QLinearGradient lg(g.value(0), g.value(1), g.value(2), g.value(3));
        lg.setStops(m_stops);
        return QBrush(lg);
    }
    case Radial: {
        QLinearGradient stops;
        stops.setStops(m_stops);
        // From the circle (x0, y0, r0) to the circle (x1, y1, r1).
        return QtQuickPrivate::twoCircleRadialBrush(QPointF(g.value(3), g.value(4)), g.value(5),
                                                    QPointF(g.value(0), g.value(1)), g.value(2), &stops);
    }
    default: {
        QConicalGradient cg(g.value(0), g.value(1), g.value(2) * 180.0 / kPi);
        cg.setStops(m_stops);
        return QBrush(cg);
    }
    }
}

// QQuickCanvasPattern

QQuickCanvasPattern::QQuickCanvasPattern(const QImage &image, const QString &repetition, QObject *parent)
    : QObject(parent), m_image(image), m_repetition(repetition) {}

QQuickCanvasPattern::QQuickCanvasPattern(const QColor &color, QObject *parent) : QObject(parent), m_color(color) {}

QQuickCanvasPattern::~QQuickCanvasPattern() = default;

// QQuickContext2D

QQuickContext2D::QQuickContext2D(QQuickCanvasItem *canvas) : QObject(canvas), m_canvas(canvas) {
    m_state.fill.value = QStringLiteral("#000000");
    m_state.fill.brush = QBrush(Qt::black);
    m_state.stroke.value = QStringLiteral("#000000");
    m_state.stroke.brush = QBrush(Qt::black);
    parseFont(m_state.fontString, &m_state.font);
}

QQuickContext2D::~QQuickContext2D() = default;

void QQuickContext2D::resize(const QSize &size, qreal dpr) {
    const QSize pixels(static_cast<int>(std::ceil(size.width() * dpr)),
                       static_cast<int>(std::ceil(size.height() * dpr)));
    if (pixels == m_image.size() && dpr == m_dpr)
        return;
    m_dpr = dpr;
    if (pixels.isEmpty()) {
        m_image = QImage();
        return;
    }
    m_image = QImage(pixels, QImage::Format_ARGB32_Premultiplied);
    m_image.fill(Qt::transparent);
}

void QQuickContext2D::changed() {
    if (m_canvas)
        m_canvas->contentChanged();
}

QTransform QQuickContext2D::deviceTransform() const { return m_state.transform * QTransform::fromScale(m_dpr, m_dpr); }

bool QQuickContext2D::begin(QPainter *painter) {
    if (m_image.isNull() || !painter->begin(&m_image))
        return false;
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (m_state.hasClip)
        painter->setClipPath(m_state.clip);
    painter->setTransform(deviceTransform());
    painter->setOpacity(m_state.alpha);
    painter->setCompositionMode(m_state.composite);
    return true;
}

// Styles

bool QQuickContext2D::setStyle(Style *style, const QVariant &value) {
    if (QObject *o = toObject(value)) {
        if (auto *g = qobject_cast<QQuickCanvasGradient *>(o)) {
            style->value = value;
            style->gradient = g;
            style->brush = g->brush();
            style->pattern = QImage();
            return true;
        }
        if (auto *p = qobject_cast<QQuickCanvasPattern *>(o)) {
            style->value = value;
            style->gradient = nullptr;
            if (p->image().isNull()) {
                style->brush = QBrush(p->color());
                style->pattern = QImage();
            } else {
                style->brush = QBrush(Qt::black);
                style->pattern = p->image();
                style->repetition = p->repetition();
            }
            return true;
        }
        return false;
    }
    QColor c;
    if (!toColor(value, &c))
        return false; // invalid values are ignored, as in HTML
    style->value = value.metaType().id() == QMetaType::QColor ? QVariant(c.name(QColor::HexArgb)) : value;
    style->gradient = nullptr;
    style->brush = QBrush(c);
    style->pattern = QImage();
    return true;
}

QBrush QQuickContext2D::brushOf(const Style &style) const {
    if (style.gradient)
        return style.gradient->brush(); // a gradient can still get stops after it was set
    return style.brush;
}

void QQuickContext2D::setFillStyle(const QVariant &style) { setStyle(&m_state.fill, style); }

void QQuickContext2D::setStrokeStyle(const QVariant &style) { setStyle(&m_state.stroke, style); }

void QQuickContext2D::setLineWidth(qreal width) {
    if (width > 0 && std::isfinite(width))
        m_state.lineWidth = width;
}

QString QQuickContext2D::lineCap() const {
    switch (m_state.cap) {
    case Qt::RoundCap:
        return QStringLiteral("round");
    case Qt::SquareCap:
        return QStringLiteral("square");
    default:
        return QStringLiteral("butt");
    }
}

void QQuickContext2D::setLineCap(const QString &cap) {
    if (cap == QLatin1String("butt") || cap == QLatin1String("flat"))
        m_state.cap = Qt::FlatCap;
    else if (cap == QLatin1String("round"))
        m_state.cap = Qt::RoundCap;
    else if (cap == QLatin1String("square"))
        m_state.cap = Qt::SquareCap;
}

QString QQuickContext2D::lineJoin() const {
    switch (m_state.join) {
    case Qt::RoundJoin:
        return QStringLiteral("round");
    case Qt::BevelJoin:
        return QStringLiteral("bevel");
    default:
        return QStringLiteral("miter");
    }
}

void QQuickContext2D::setLineJoin(const QString &join) {
    if (join == QLatin1String("miter"))
        m_state.join = Qt::MiterJoin;
    else if (join == QLatin1String("round"))
        m_state.join = Qt::RoundJoin;
    else if (join == QLatin1String("bevel"))
        m_state.join = Qt::BevelJoin;
}

void QQuickContext2D::setMiterLimit(qreal limit) {
    if (limit > 0 && std::isfinite(limit))
        m_state.miterLimit = limit;
}

void QQuickContext2D::setLineDashOffset(qreal offset) {
    if (std::isfinite(offset))
        m_state.dashOffset = offset;
}

void QQuickContext2D::setGlobalAlpha(qreal alpha) {
    if (alpha >= 0 && alpha <= 1)
        m_state.alpha = alpha;
}

void QQuickContext2D::setGlobalCompositeOperation(const QString &operation) {
    QString op = operation;
    if (op.startsWith(QLatin1String("qt-")))
        op = op.mid(3);
    static const struct {
        const char *name;
        QPainter::CompositionMode mode;
    } modes[] = {
        {"source-over", QPainter::CompositionMode_SourceOver},
        {"source-in", QPainter::CompositionMode_SourceIn},
        {"source-out", QPainter::CompositionMode_SourceOut},
        {"source-atop", QPainter::CompositionMode_SourceAtop},
        {"destination-over", QPainter::CompositionMode_DestinationOver},
        {"destination-in", QPainter::CompositionMode_DestinationIn},
        {"destination-out", QPainter::CompositionMode_DestinationOut},
        {"destination-atop", QPainter::CompositionMode_DestinationAtop},
        {"lighter", QPainter::CompositionMode_Plus},
        {"plus", QPainter::CompositionMode_Plus},
        {"copy", QPainter::CompositionMode_Source},
        {"source", QPainter::CompositionMode_Source},
        {"xor", QPainter::CompositionMode_Xor},
        {"clear", QPainter::CompositionMode_Clear},
    };
    for (const auto &m : modes) {
        if (op == QLatin1String(m.name)) {
            m_state.composite = m.mode;
            m_state.compositeName = operation;
            return;
        }
    }
}

void QQuickContext2D::setFont(const QString &font) {
    QFont f;
    if (!parseFont(font, &f))
        return;
    m_state.font = f;
    m_state.fontString = font;
}

void QQuickContext2D::setTextAlign(const QString &align) {
    static const char *const values[] = {"start", "end", "left", "right", "center"};
    for (const char *v : values)
        if (align == QLatin1String(v))
            m_state.textAlign = align;
}

void QQuickContext2D::setTextBaseline(const QString &baseline) {
    static const char *const values[] = {"top", "hanging", "middle", "alphabetic", "ideographic", "bottom"};
    for (const char *v : values)
        if (baseline == QLatin1String(v))
            m_state.textBaseline = baseline;
}

QVariant QQuickContext2D::shadowColor() const { return m_state.shadowColor.name(QColor::HexArgb); }

void QQuickContext2D::setShadowColor(const QVariant &color) {
    QColor c;
    if (toColor(color, &c))
        m_state.shadowColor = c;
}

void QQuickContext2D::setShadowBlur(qreal blur) {
    if (blur >= 0 && std::isfinite(blur))
        m_state.shadowBlur = blur;
}

void QQuickContext2D::setShadowOffsetX(qreal x) {
    if (std::isfinite(x))
        m_state.shadowOffset.setX(x);
}

void QQuickContext2D::setShadowOffsetY(qreal y) {
    if (std::isfinite(y))
        m_state.shadowOffset.setY(y);
}

void QQuickContext2D::setFillRule(int rule) {
    if (rule == Qt::OddEvenFill || rule == Qt::WindingFill)
        m_state.fillRule = rule;
}

// State

void QQuickContext2D::save() { m_stack.append(m_state); }

void QQuickContext2D::restore() {
    if (!m_stack.isEmpty())
        m_state = m_stack.takeLast();
}

void QQuickContext2D::reset() {
    m_stack.clear();
    m_state = State();
    m_state.fill.value = QStringLiteral("#000000");
    m_state.fill.brush = QBrush(Qt::black);
    m_state.stroke.value = QStringLiteral("#000000");
    m_state.stroke.brush = QBrush(Qt::black);
    parseFont(m_state.fontString, &m_state.font);
    m_path = QPainterPath();
    m_hasCurrent = false;
    if (!m_image.isNull())
        m_image.fill(Qt::transparent);
    changed();
}

// Transformation

void QQuickContext2D::scale(qreal x, qreal y) {
    if (std::isfinite(x) && std::isfinite(y))
        m_state.transform = QTransform::fromScale(x, y) * m_state.transform;
}

void QQuickContext2D::rotate(qreal angle) {
    if (!std::isfinite(angle))
        return;
    QTransform r;
    r.rotateRadians(angle);
    m_state.transform = r * m_state.transform;
}

void QQuickContext2D::translate(qreal x, qreal y) {
    if (std::isfinite(x) && std::isfinite(y))
        m_state.transform = QTransform::fromTranslate(x, y) * m_state.transform;
}

void QQuickContext2D::transform(qreal a, qreal b, qreal c, qreal d, qreal e, qreal f) {
    m_state.transform = QTransform(a, b, c, d, e, f) * m_state.transform;
}

void QQuickContext2D::setTransform(qreal a, qreal b, qreal c, qreal d, qreal e, qreal f) {
    m_state.transform = QTransform(a, b, c, d, e, f);
}

void QQuickContext2D::resetTransform() { m_state.transform = QTransform(); }

void QQuickContext2D::shear(qreal sh, qreal sv) {
    QTransform s;
    s.shear(sh, sv);
    m_state.transform = s * m_state.transform;
}

// Drawing

QPen QQuickContext2D::strokePen() const {
    QPen pen(brushOf(m_state.stroke), m_state.lineWidth, Qt::SolidLine, m_state.cap, m_state.join);
    pen.setMiterLimit(m_state.miterLimit);
    if (!m_state.dashes.isEmpty()) {
        // Canvas dashes are in pixels; pen dashes are in pen widths.
        const qreal unit = std::max(qreal(1), m_state.lineWidth);
        QList<qreal> pattern;
        for (const qreal d : m_state.dashes)
            pattern.append(d / unit);
        pen.setDashPattern(pattern);
        pen.setDashOffset(m_state.dashOffset / unit);
    }
    return pen;
}

template <typename Draw> void QQuickContext2D::withShadow(QPainter *painter, Draw draw) {
    const bool shadow = m_state.shadowColor.alpha() > 0 && (m_state.shadowBlur > 0 || !m_state.shadowOffset.isNull());
    if (shadow) {
        QImage layer(m_image.size(), QImage::Format_ARGB32_Premultiplied);
        layer.fill(Qt::transparent);
        {
            QPainter p(&layer);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setTransform(deviceTransform());
            draw(&p);
            p.resetTransform();
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);
            p.fillRect(QRectF(layer.rect()), m_state.shadowColor);
        }
        blur(&layer, m_state.shadowBlur * m_dpr / 2);
        painter->save();
        painter->resetTransform();
        painter->drawImage(m_state.shadowOffset * m_dpr, layer);
        painter->restore();
    }
    draw(painter);
}

void QQuickContext2D::drawPath(const QPainterPath &userPath, const Style &style, bool stroke) {
    QPainter painter;
    if (!begin(&painter))
        return;
    const QBrush brush = brushOf(style);
    const QPen pen = stroke ? strokePen() : QPen();
    const QImage pattern = style.pattern;
    const QString repetition = style.repetition;
    withShadow(&painter, [&](QPainter *p) {
        if (pattern.isNull()) {
            if (stroke)
                p->strokePath(userPath, pen);
            else
                p->fillPath(userPath, brush);
            return;
        }
        // A pattern: the image tiled inside the area that the path fills or strokes.
        QPainterPath area = userPath;
        if (stroke) {
            QPainterPathStroker stroker;
            stroker.setWidth(pen.widthF());
            stroker.setCapStyle(pen.capStyle());
            stroker.setJoinStyle(pen.joinStyle());
            stroker.setMiterLimit(pen.miterLimit());
            area = stroker.createStroke(userPath);
        }
        const QRectF bounds = area.boundingRect();
        const qreal pw = pattern.width();
        const qreal ph = pattern.height();
        if (pw <= 0 || ph <= 0 || bounds.isEmpty())
            return;
        const bool repeatX =
            repetition.isEmpty() || repetition == QLatin1String("repeat") || repetition == QLatin1String("repeat-x");
        const bool repeatY =
            repetition.isEmpty() || repetition == QLatin1String("repeat") || repetition == QLatin1String("repeat-y");
        p->save();
        p->setClipPath(area, Qt::IntersectClip);
        const qreal x0 = repeatX ? std::floor(bounds.left() / pw) * pw : 0;
        const qreal y0 = repeatY ? std::floor(bounds.top() / ph) * ph : 0;
        const qreal x1 = repeatX ? bounds.right() : pw;
        const qreal y1 = repeatY ? bounds.bottom() : ph;
        const int columns = static_cast<int>(std::ceil((x1 - x0) / pw));
        const int rows = static_cast<int>(std::ceil((y1 - y0) / ph));
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column)
                p->drawImage(QPointF(x0 + column * pw, y0 + row * ph), pattern);
        p->restore();
    });
    changed();
}

void QQuickContext2D::clearRect(qreal x, qreal y, qreal w, qreal h) {
    QPainter painter;
    if (!begin(&painter))
        return;
    painter.setOpacity(1);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillRect(QRectF(x, y, w, h), Qt::black);
    painter.end();
    changed();
}

void QQuickContext2D::fillRect(qreal x, qreal y, qreal w, qreal h) {
    QPainterPath p;
    p.addRect(QRectF(x, y, w, h).normalized());
    drawPath(p, m_state.fill, false);
}

void QQuickContext2D::strokeRect(qreal x, qreal y, qreal w, qreal h) {
    QPainterPath p;
    if (w == 0 || h == 0) {
        p.moveTo(x, y);
        p.lineTo(x + w, y + h);
    } else {
        p.addRect(QRectF(x, y, w, h).normalized());
    }
    drawPath(p, m_state.stroke, true);
}

// The path

void QQuickContext2D::beginPath() {
    m_path = QPainterPath();
    m_hasCurrent = false;
}

void QQuickContext2D::closePath() {
    if (m_hasCurrent && !m_path.isEmpty())
        m_path.closeSubpath();
}

void QQuickContext2D::moveTo(qreal x, qreal y) {
    if (!std::isfinite(x) || !std::isfinite(y))
        return;
    m_path.moveTo(deviceTransform().map(QPointF(x, y)));
    m_hasCurrent = true;
}

void QQuickContext2D::ensureSubpath(qreal x, qreal y) {
    if (!m_hasCurrent)
        moveTo(x, y);
}

void QQuickContext2D::lineTo(qreal x, qreal y) {
    if (!std::isfinite(x) || !std::isfinite(y))
        return;
    if (!m_hasCurrent) {
        moveTo(x, y);
        return;
    }
    m_path.lineTo(deviceTransform().map(QPointF(x, y)));
}

void QQuickContext2D::quadraticCurveTo(qreal cpx, qreal cpy, qreal x, qreal y) {
    ensureSubpath(cpx, cpy);
    const QTransform t = deviceTransform();
    m_path.quadTo(t.map(QPointF(cpx, cpy)), t.map(QPointF(x, y)));
}

void QQuickContext2D::bezierCurveTo(qreal cp1x, qreal cp1y, qreal cp2x, qreal cp2y, qreal x, qreal y) {
    ensureSubpath(cp1x, cp1y);
    const QTransform t = deviceTransform();
    m_path.cubicTo(t.map(QPointF(cp1x, cp1y)), t.map(QPointF(cp2x, cp2y)), t.map(QPointF(x, y)));
}

QPointF QQuickContext2D::userCurrentPoint() const {
    bool invertible = false;
    const QTransform inverse = deviceTransform().inverted(&invertible);
    return invertible ? inverse.map(m_path.currentPosition()) : m_path.currentPosition();
}

void QQuickContext2D::appendToPath(const QPainterPath &piece) {
    const QPainterPath mapped = deviceTransform().map(piece);
    for (int i = 0; i < mapped.elementCount(); ++i) {
        const QPainterPath::Element e = mapped.elementAt(i);
        if (e.type == QPainterPath::MoveToElement) {
            if (i == 0 && m_hasCurrent)
                m_path.lineTo(e);
            else
                m_path.moveTo(e);
        } else if (e.type == QPainterPath::LineToElement) {
            m_path.lineTo(e);
        } else if (e.type == QPainterPath::CurveToElement && i + 2 < mapped.elementCount()) {
            m_path.cubicTo(e, mapped.elementAt(i + 1), mapped.elementAt(i + 2));
            i += 2;
        }
    }
    m_hasCurrent = true;
}

void QQuickContext2D::arcTo(qreal x1, qreal y1, qreal x2, qreal y2, qreal radius) {
    if (radius < 0 || !std::isfinite(radius))
        return;
    if (!m_hasCurrent) {
        moveTo(x1, y1);
        return;
    }
    const QPointF p0 = userCurrentPoint();
    const QPointF p1(x1, y1);
    const QPointF p2(x2, y2);
    const QPointF v1 = p0 - p1;
    const QPointF v2 = p2 - p1;
    const qreal l1 = std::hypot(v1.x(), v1.y());
    const qreal l2 = std::hypot(v2.x(), v2.y());
    const qreal cross = v1.x() * v2.y() - v1.y() * v2.x();
    if (radius == 0 || l1 == 0 || l2 == 0 || std::fabs(cross) < 1e-9 * l1 * l2) {
        lineTo(x1, y1);
        return;
    }
    const qreal cosTheta = std::clamp((v1.x() * v2.x() + v1.y() * v2.y()) / (l1 * l2), qreal(-1), qreal(1));
    const qreal theta = std::acos(cosTheta);
    const qreal d = radius / std::tan(theta / 2);
    const QPointF t1 = p1 + v1 / l1 * d;
    const QPointF t2 = p1 + v2 / l2 * d;
    QPainterPath piece;
    piece.moveTo(t1);
    // The arc turns the way the path turns at p1.
    const qreal turn = (p1.x() - p0.x()) * (p2.y() - p1.y()) - (p1.y() - p0.y()) * (p2.x() - p1.x());
    QtQuickPrivate::addSvgArc(&piece, radius, radius, 0, false, turn > 0, t2);
    appendToPath(piece);
}

void QQuickContext2D::arc(qreal x, qreal y, qreal radius, qreal startAngle, qreal endAngle) {
    arc(x, y, radius, startAngle, endAngle, false);
}

void QQuickContext2D::arc(qreal x, qreal y, qreal radius, qreal startAngle, qreal endAngle, bool anticlockwise) {
    if (radius < 0 || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(radius) || !std::isfinite(startAngle) ||
        !std::isfinite(endAngle))
        return;
    qreal sweep = endAngle - startAngle;
    const qreal full = 2 * kPi;
    if (!anticlockwise) {
        if (sweep >= full)
            sweep = full;
        else
            sweep = std::fmod(std::fmod(sweep, full) + full, full);
    } else {
        if (-sweep >= full)
            sweep = -full;
        else
            sweep = -std::fmod(std::fmod(-sweep, full) + full, full);
    }
    QPainterPath piece;
    piece.moveTo(x + radius * std::cos(startAngle), y + radius * std::sin(startAngle));
    if (sweep != 0 && radius > 0)
        QtQuickPrivate::addEllipticArc(&piece, QPointF(x, y), radius, radius, 0, startAngle, sweep);
    appendToPath(piece);
}

void QQuickContext2D::rect(qreal x, qreal y, qreal w, qreal h) {
    moveTo(x, y);
    lineTo(x + w, y);
    lineTo(x + w, y + h);
    lineTo(x, y + h);
    closePath();
    moveTo(x, y);
}

void QQuickContext2D::roundedRect(qreal x, qreal y, qreal w, qreal h, qreal xRadius, qreal yRadius) {
    QPainterPath piece;
    piece.addRoundedRect(QRectF(x, y, w, h), xRadius, yRadius);
    const bool had = m_hasCurrent;
    m_hasCurrent = false; // a new subpath, not joined to the last
    appendToPath(piece);
    m_hasCurrent = had || !piece.isEmpty();
}

void QQuickContext2D::ellipse(qreal x, qreal y, qreal w, qreal h) {
    QPainterPath piece;
    piece.addEllipse(QRectF(x, y, w, h));
    m_hasCurrent = false;
    appendToPath(piece);
}

void QQuickContext2D::text(const QString &text, qreal x, qreal y) {
    const QPainterPath piece = textPath(text, x, y, -1);
    if (piece.isEmpty())
        return;
    m_hasCurrent = false;
    appendToPath(piece);
}

QPainterPath QQuickContext2D::textPath(const QString &text, qreal x, qreal y, qreal maxWidth) const {
    QPainterPath path;
    if (text.isEmpty())
        return path;
    const QFontMetricsF metrics(m_state.font);
    const qreal width = metrics.horizontalAdvance(text);
    qreal dx = 0;
    const QString &align = m_state.textAlign;
    if (align == QLatin1String("end") || align == QLatin1String("right"))
        dx = -width;
    else if (align == QLatin1String("center"))
        dx = -width / 2;
    qreal dy = 0;
    const QString &baseline = m_state.textBaseline;
    if (baseline == QLatin1String("top"))
        dy = metrics.ascent();
    else if (baseline == QLatin1String("hanging"))
        dy = metrics.ascent() * 0.8;
    else if (baseline == QLatin1String("middle"))
        dy = (metrics.ascent() - metrics.descent()) / 2;
    else if (baseline == QLatin1String("bottom") || baseline == QLatin1String("ideographic"))
        dy = -metrics.descent();
    path.addText(QPointF(dx, dy), m_state.font, text);
    QTransform t = QTransform::fromTranslate(x, y);
    if (maxWidth >= 0 && width > maxWidth && width > 0)
        t = QTransform::fromScale(maxWidth / width, 1) * t;
    return t.map(path);
}

void QQuickContext2D::fill() {
    bool invertible = false;
    const QTransform inverse = deviceTransform().inverted(&invertible);
    if (!invertible)
        return;
    QPainterPath path = inverse.map(m_path);
    path.setFillRule(static_cast<Qt::FillRule>(m_state.fillRule));
    drawPath(path, m_state.fill, false);
}

void QQuickContext2D::stroke() {
    bool invertible = false;
    const QTransform inverse = deviceTransform().inverted(&invertible);
    if (!invertible)
        return;
    drawPath(inverse.map(m_path), m_state.stroke, true);
}

void QQuickContext2D::clip() {
    QPainterPath path = m_path;
    path.setFillRule(static_cast<Qt::FillRule>(m_state.fillRule));
    m_state.clip = m_state.hasClip ? m_state.clip.intersected(path) : path;
    m_state.hasClip = true;
}

bool QQuickContext2D::isPointInPath(qreal x, qreal y) const {
    QPainterPath path = m_path;
    path.setFillRule(static_cast<Qt::FillRule>(m_state.fillRule));
    return path.contains(deviceTransform().map(QPointF(x, y)));
}

// Text

void QQuickContext2D::fillText(const QString &text, qreal x, qreal y) { fillText(text, x, y, -1); }

void QQuickContext2D::fillText(const QString &text, qreal x, qreal y, qreal maxWidth) {
    QPainterPath path = textPath(text, x, y, maxWidth);
    path.setFillRule(Qt::WindingFill);
    if (!path.isEmpty())
        drawPath(path, m_state.fill, false);
}

void QQuickContext2D::strokeText(const QString &text, qreal x, qreal y) { strokeText(text, x, y, -1); }

void QQuickContext2D::strokeText(const QString &text, qreal x, qreal y, qreal maxWidth) {
    const QPainterPath path = textPath(text, x, y, maxWidth);
    if (!path.isEmpty())
        drawPath(path, m_state.stroke, true);
}

QVariantMap QQuickContext2D::measureText(const QString &text) const {
    const QFontMetricsF metrics(m_state.font);
    QVariantMap result;
    const qreal width = metrics.horizontalAdvance(text);
    result.insert(QStringLiteral("width"), width);
    result.insert(QStringLiteral("actualBoundingBoxLeft"), 0.0);
    result.insert(QStringLiteral("actualBoundingBoxRight"), width);
    result.insert(QStringLiteral("fontBoundingBoxAscent"), metrics.ascent());
    result.insert(QStringLiteral("fontBoundingBoxDescent"), metrics.descent());
    return result;
}

// Images

QImage QQuickContext2D::sourceImage(const QVariant &image, qreal *dpr) const {
    *dpr = 1;
    if (QObject *o = toObject(image)) {
        if (auto *canvas = qobject_cast<QQuickCanvasItem *>(o)) {
            if (!canvas->context())
                return QImage();
            *dpr = canvas->context()->devicePixelRatio();
            return canvas->context()->image();
        }
        if (auto *item = qobject_cast<QQuickImage *>(o))
            return item->image();
        return QImage();
    }
    if (image.metaType().id() == QMetaType::QImage)
        return image.value<QImage>();
    if (image.metaType().id() == QMetaType::QVariantMap)
        return imageFromData(image);
    if (image.metaType().id() == QMetaType::QString || image.metaType().id() == QMetaType::QUrl)
        return m_canvas ? m_canvas->image(image.toUrl()) : QImage();
    return QImage();
}

void QQuickContext2D::drawImage(const QVariant &image, qreal dx, qreal dy) {
    qreal dpr = 1;
    const QImage img = sourceImage(image, &dpr);
    if (img.isNull())
        return;
    drawImage(image, 0, 0, img.width() / dpr, img.height() / dpr, dx, dy, img.width() / dpr, img.height() / dpr);
}

void QQuickContext2D::drawImage(const QVariant &image, qreal dx, qreal dy, qreal dw, qreal dh) {
    qreal dpr = 1;
    const QImage img = sourceImage(image, &dpr);
    if (img.isNull())
        return;
    drawImage(image, 0, 0, img.width() / dpr, img.height() / dpr, dx, dy, dw, dh);
}

void QQuickContext2D::drawImage(const QVariant &image, qreal sx, qreal sy, qreal sw, qreal sh, qreal dx, qreal dy,
                                qreal dw, qreal dh) {
    qreal dpr = 1;
    const QImage img = sourceImage(image, &dpr);
    if (img.isNull() || sw == 0 || sh == 0 || dw == 0 || dh == 0)
        return;
    QPainter painter;
    if (!begin(&painter))
        return;
    const QRectF target = QRectF(dx, dy, dw, dh).normalized();
    const QRectF source = QRectF(sx * dpr, sy * dpr, sw * dpr, sh * dpr).normalized();
    withShadow(&painter, [&](QPainter *p) { p->drawImage(target, img, source); });
    painter.end();
    changed();
}

QVariantMap QQuickContext2D::createImageData(const QVariant &imageData) const {
    const QVariantMap map = imageData.toMap();
    return createImageData(map.value(QStringLiteral("width")).toDouble(),
                           map.value(QStringLiteral("height")).toDouble());
}

QVariantMap QQuickContext2D::createImageData(qreal sw, qreal sh) const {
    const int w = static_cast<int>(std::fabs(sw));
    const int h = static_cast<int>(std::fabs(sh));
    if (w <= 0 || h <= 0)
        return QVariantMap();
    QImage image(w, h, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    return dataFromImage(image);
}

QVariantMap QQuickContext2D::getImageData(qreal sx, qreal sy, qreal sw, qreal sh) const {
    const QRectF rect = QRectF(sx, sy, sw, sh).normalized();
    const int w = static_cast<int>(rect.width());
    const int h = static_cast<int>(rect.height());
    if (w <= 0 || h <= 0)
        return QVariantMap();
    QImage part(w, h, QImage::Format_ARGB32_Premultiplied);
    part.fill(Qt::transparent);
    if (!m_image.isNull()) {
        QPainter p(&part);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QRectF source(rect.x() * m_dpr, rect.y() * m_dpr, w * m_dpr, h * m_dpr);
        p.drawImage(QRectF(0, 0, w, h), m_image, source);
    }
    return dataFromImage(part);
}

void QQuickContext2D::putImageData(const QVariant &imageData, qreal dx, qreal dy) {
    const QImage image = imageFromData(imageData);
    if (image.isNull())
        return;
    putImageData(imageData, dx, dy, 0, 0, image.width(), image.height());
}

void QQuickContext2D::putImageData(const QVariant &imageData, qreal dx, qreal dy, qreal dirtyX, qreal dirtyY,
                                   qreal dirtyWidth, qreal dirtyHeight) {
    const QImage image = imageFromData(imageData);
    if (image.isNull() || m_image.isNull())
        return;
    const QRectF dirty = QRectF(dirtyX, dirtyY, dirtyWidth, dirtyHeight).normalized().intersected(QRectF(image.rect()));
    if (dirty.isEmpty())
        return;
    // Image data is put as it is: no transformation, alpha, compositing, shadow or clip.
    QPainter p(&m_image);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    const QRectF target((dx + dirty.x()) * m_dpr, (dy + dirty.y()) * m_dpr, dirty.width() * m_dpr,
                        dirty.height() * m_dpr);
    p.drawImage(target, image, dirty);
    p.end();
    changed();
}

// Gradients, patterns and dashes

QQuickCanvasGradient *QQuickContext2D::createLinearGradient(qreal x0, qreal y0, qreal x1, qreal y1) {
    return new QQuickCanvasGradient(QQuickCanvasGradient::Linear, {x0, y0, x1, y1});
}

QQuickCanvasGradient *QQuickContext2D::createRadialGradient(qreal x0, qreal y0, qreal r0, qreal x1, qreal y1,
                                                            qreal r1) {
    if (r0 < 0 || r1 < 0)
        return nullptr;
    return new QQuickCanvasGradient(QQuickCanvasGradient::Radial, {x0, y0, r0, x1, y1, r1});
}

QQuickCanvasGradient *QQuickContext2D::createConicalGradient(qreal x, qreal y, qreal angle) {
    return new QQuickCanvasGradient(QQuickCanvasGradient::Conical, {x, y, angle});
}

QQuickCanvasPattern *QQuickContext2D::createPattern(const QVariant &image, const QVariant &repetition) {
    QColor color;
    if (toColor(image, &color))
        return new QQuickCanvasPattern(color);
    qreal dpr = 1;
    const QImage img = sourceImage(image, &dpr);
    if (img.isNull())
        return nullptr;
    QString rep = repetition.metaType().id() == QMetaType::QString ? repetition.toString() : QString();
    if (rep.isEmpty())
        rep = QStringLiteral("repeat");
    return new QQuickCanvasPattern(img, rep);
}

void QQuickContext2D::setLineDash(const QVariant &segments) {
    QList<qreal> dashes;
    for (const QVariant &v : segments.toList()) {
        bool ok = false;
        const qreal d = v.toDouble(&ok);
        if (!ok || d < 0 || !std::isfinite(d))
            return; // the list is ignored when a value is not a finite, non-negative number
        dashes.append(d);
    }
    if (dashes.size() % 2 != 0)
        dashes += QList<qreal>(dashes);
    bool allZero = true;
    for (const qreal d : dashes)
        allZero = allZero && d == 0;
    m_state.dashes = allZero ? QList<qreal>() : dashes;
}

QVariantList QQuickContext2D::getLineDash() const {
    QVariantList list;
    for (const qreal d : m_state.dashes)
        list.append(d);
    return list;
}

// QQuickCanvasItem

QQuickCanvasItem::QQuickCanvasItem(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

QQuickCanvasItem::~QQuickCanvasItem() = default;

void QQuickCanvasItem::setContextType(const QString &type) {
    if (type == m_contextType)
        return;
    if (m_context && !type.isEmpty() && type != QLatin1String("2d"))
        return; // the context type cannot change once there is a context
    m_contextType = type;
    emit contextTypeChanged();
}

QSizeF QQuickCanvasItem::canvasSize() const { return m_canvasSizeSet ? m_canvasSize : size(); }

void QQuickCanvasItem::setCanvasSize(const QSizeF &size) {
    m_canvasSizeSet = true;
    if (size == m_canvasSize)
        return;
    m_canvasSize = size;
    syncContextSize();
    emit canvasSizeChanged();
    requestPaint();
}

QSize QQuickCanvasItem::tileSize() const { return m_tileSize.isValid() ? m_tileSize : canvasSize().toSize(); }

void QQuickCanvasItem::setTileSize(const QSize &size) {
    if (size == m_tileSize)
        return;
    m_tileSize = size;
    emit tileSizeChanged();
}

QRectF QQuickCanvasItem::canvasWindow() const {
    return m_canvasWindowSet ? m_canvasWindow : QRectF(QPointF(0, 0), size());
}

void QQuickCanvasItem::setCanvasWindow(const QRectF &window) {
    m_canvasWindowSet = true;
    if (window == m_canvasWindow)
        return;
    m_canvasWindow = window;
    emit canvasWindowChanged();
    update();
}

void QQuickCanvasItem::setRenderTarget(RenderTarget target) {
    if (target == m_renderTarget)
        return;
    m_renderTarget = target;
    emit renderTargetChanged();
}

void QQuickCanvasItem::setRenderStrategy(RenderStrategy strategy) {
    if (strategy == m_renderStrategy)
        return;
    m_renderStrategy = strategy;
    emit renderStrategyChanged();
}

QQuickContext2D *QQuickCanvasItem::getContext(const QString &contextId) {
    if (contextId != QLatin1String("2d") && contextId != QLatin1String("context2d"))
        return nullptr;
    if (!m_context) {
        m_context = new QQuickContext2D(this);
        syncContextSize();
        if (m_contextType != QLatin1String("2d")) {
            m_contextType = QStringLiteral("2d");
            emit contextTypeChanged();
        }
        emit contextChanged();
    }
    return m_context;
}

void QQuickCanvasItem::requestPaint() { markDirty(QRectF(QPointF(0, 0), canvasSize())); }

void QQuickCanvasItem::markDirty() { requestPaint(); }

void QQuickCanvasItem::markDirty(const QRectF &dirtyRect) {
    m_dirty = m_dirty.isNull() ? dirtyRect : m_dirty.united(dirtyRect);
    m_paintRequested = true;
    if (m_available)
        polish();
}

QSize QQuickCanvasItem::pixelSize() const {
    const QSizeF s = canvasSize();
    return QSize(static_cast<int>(std::ceil(s.width())), static_cast<int>(std::ceil(s.height())));
}

void QQuickCanvasItem::syncContextSize() {
    if (!m_context)
        return;
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    m_context->resize(pixelSize(), dpr);
    update();
}

void QQuickCanvasItem::updateAvailable() {
    const bool available = isComponentComplete() && window() != nullptr;
    if (available == m_available)
        return;
    m_available = available;
    emit availableChanged();
    if (available) {
        syncContextSize();
        requestPaint();
    }
}

void QQuickCanvasItem::componentComplete() {
    QQuickItem::componentComplete();
    if (m_contextType == QLatin1String("2d"))
        getContext(m_contextType);
    updateAvailable();
}

void QQuickCanvasItem::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange) {
        updateAvailable();
    } else if (change == ItemDevicePixelRatioHasChanged) {
        syncContextSize();
        requestPaint();
    }
}

void QQuickCanvasItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() == oldGeometry.size())
        return;
    if (!m_canvasSizeSet) {
        syncContextSize();
        emit canvasSizeChanged();
        requestPaint();
    }
    if (!m_canvasWindowSet)
        emit canvasWindowChanged();
}

void QQuickCanvasItem::updatePolish() {
    QQuickItem::updatePolish();
    if (!m_paintRequested || !m_available)
        return;
    m_paintRequested = false;
    const QRect region = m_dirty.toAlignedRect();
    m_dirty = QRectF();
    syncContextSize();
    emit paint(region);
    emit painted();
    update();
}

void QQuickCanvasItem::contentChanged() { update(); }

QSGNode *QQuickCanvasItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    if (!m_context || m_context->image().isNull()) {
        delete oldNode;
        return nullptr;
    }
    auto *node = dynamic_cast<QtQuickPrivate::ImageNode *>(oldNode);
    if (!node) {
        delete oldNode;
        node = new QtQuickPrivate::ImageNode;
        node->setOwnsTexture(true);
    }
    const QImage &image = m_context->image();
    const qreal dpr = m_context->devicePixelRatio();
    node->setTexture(new QtQuickPrivate::PlainTexture(image, true));
    const QPointF origin = m_canvasWindowSet ? -m_canvasWindow.topLeft() : QPointF(0, 0);
    node->setRect(QRectF(origin, QSizeF(image.width() / dpr, image.height() / dpr)));
    node->setSourceRect(QRectF());
    node->setFiltering(smooth() ? QSGTexture::Linear : QSGTexture::Nearest);
    return node;
}

bool QQuickCanvasItem::save(const QString &filename) const {
    if (!m_context || m_context->image().isNull())
        return false;
    const QUrl url(filename);
    const QString path = url.isLocalFile() ? url.toLocalFile() : filename;
    return m_context->image().save(path);
}

QString QQuickCanvasItem::toDataURL() const { return toDataURL(QStringLiteral("image/png")); }

QString QQuickCanvasItem::toDataURL(const QString &mimeType) const {
    if (!m_context || m_context->image().isNull())
        return QStringLiteral("data:,");
    const QString mime = mimeType.toLower();
    const char *format = mime == QLatin1String("image/jpeg") || mime == QLatin1String("image/jpg") ? "JPEG"
                         : mime == QLatin1String("image/bmp")                                      ? "BMP"
                                                                                                   : "PNG";
    const QString effective = QString::fromLatin1(format) == QLatin1String("PNG") ? QStringLiteral("image/png") : mime;
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !m_context->image().save(&buffer, format))
        return QStringLiteral("data:,");
    return QStringLiteral("data:%1;base64,").arg(effective) + QString::fromLatin1(bytes.toBase64());
}

QUrl QQuickCanvasItem::resolvedUrl(const QUrl &url) const {
    if (!url.isRelative())
        return url;
    if (QQmlContext *context = qmlContext(this))
        return context->resolvedUrl(url);
    return url;
}

QImage QQuickCanvasItem::image(const QUrl &url) const {
    const QString key = resolvedUrl(url).toString();
    const auto it = m_images.constFind(key);
    if (it != m_images.cend())
        return it.value();
    return QQuickImage::load(resolvedUrl(url), QSize(), nullptr);
}

void QQuickCanvasItem::loadImage(const QUrl &url) {
    const QUrl resolved = resolvedUrl(url);
    const QString key = resolved.toString();
    QString error;
    const QImage loaded = QQuickImage::load(resolved, QSize(), &error);
    if (loaded.isNull()) {
        m_imageErrors.insert(key, true);
        return;
    }
    m_imageErrors.remove(key);
    m_images.insert(key, loaded);
    // As in Qt, imageLoaded() comes after loadImage() has returned.
    QTimer::singleShot(0, this, [this] { emit imageLoaded(); });
}

void QQuickCanvasItem::unloadImage(const QUrl &url) {
    const QString key = resolvedUrl(url).toString();
    m_images.remove(key);
    m_imageErrors.remove(key);
}

bool QQuickCanvasItem::isImageLoaded(const QUrl &url) const { return m_images.contains(resolvedUrl(url).toString()); }

bool QQuickCanvasItem::isImageLoading(const QUrl &url) const {
    (void)url;
    return false; // images load as loadImage() is called
}

bool QQuickCanvasItem::isImageError(const QUrl &url) const {
    return m_imageErrors.value(resolvedUrl(url).toString(), false);
}

int QQuickCanvasItem::requestAnimationFrame(const QJSValue &callback) {
    if (!callback.isCallable())
        return -1;
    const int handle = m_nextFrameHandle++;
    m_frameCallbacks.insert(handle, callback);
    if (!m_frameTimer) {
        m_frameTimer = new QTimer(this);
        m_frameTimer->setSingleShot(true);
        m_frameTimer->setInterval(16);
        connect(m_frameTimer, &QTimer::timeout, this, &QQuickCanvasItem::runAnimationFrames);
    }
    if (!m_frameTimer->isActive())
        m_frameTimer->start();
    return handle;
}

void QQuickCanvasItem::cancelRequestAnimationFrame(int handle) { m_frameCallbacks.remove(handle); }

void QQuickCanvasItem::runAnimationFrames() {
    const QHash<int, QJSValue> callbacks = std::exchange(m_frameCallbacks, {});
    QList<int> handles = callbacks.keys();
    std::sort(handles.begin(), handles.end());
    const double now = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
    for (const int handle : handles)
        callbacks.value(handle).call({QJSValue(now)});
}

#include "moc_qquickcanvas_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
