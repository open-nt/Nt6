// MIT License - see LICENSE
// QtQuick.Effects: MultiEffect and RectangularShadow, computed with QPainter and plain loops over premultiplied
// ARGB pixels, since Nt Quick paints its scene graph with QPainter.

#include "qquickeffects_p.h"

#include "qqmlengine_p.h"
#include "qquickimage_p.h"
#include "qquickitem_p.h"
#include "qquickitemlayer_p.h"
#include "qsgpainternode_p.h"

#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtQml/qqml.h>
#include <QtQuick/qquickwindow.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

// --- Pixel operations on premultiplied ARGB32 --------------------------------------------------------------------

// One pass of a box blur of radius `r` along rows (horizontal) or columns, with transparent pixels beyond the edges.
void boxBlurPass(QImage *image, int r, bool horizontal) {
    const int w = image->width();
    const int h = image->height();
    const int lines = horizontal ? h : w;
    const int length = horizontal ? w : h;
    const int window = 2 * r + 1;
    const qsizetype stride = image->bytesPerLine() / 4;
    auto *bits = reinterpret_cast<quint32 *>(image->bits());
    std::vector<quint32> line(static_cast<std::size_t>(length));
    for (int l = 0; l < lines; ++l) {
        quint32 *start = horizontal ? bits + l * stride : bits + l;
        const qsizetype step = horizontal ? 1 : stride;
        for (int i = 0; i < length; ++i)
            line[static_cast<std::size_t>(i)] = start[i * step];
        quint32 sum[4] = {0, 0, 0, 0};
        const auto add = [&](int index, int sign) {
            if (index < 0 || index >= length)
                return;
            const quint32 px = line[static_cast<std::size_t>(index)];
            for (int c = 0; c < 4; ++c) {
                const quint32 v = (px >> (c * 8)) & 0xFF;
                sum[c] = sign > 0 ? sum[c] + v : sum[c] - v;
            }
        };
        for (int i = -r; i < r; ++i)
            add(i, 1);
        for (int i = 0; i < length; ++i) {
            add(i + r, 1);
            quint32 out = 0;
            for (int c = 0; c < 4; ++c)
                out |= ((sum[c] + static_cast<quint32>(window) / 2) / static_cast<quint32>(window)) << (c * 8);
            start[i * step] = out;
            add(i - r, -1);
        }
    }
}

// A blur close to a Gaussian of standard deviation `sigma` pixels: three box blurs whose sizes add up to its
// variance.
void blurImage(QImage *image, qreal sigma) {
    if (sigma < 0.3)
        return;
    const double ideal = std::sqrt(12.0 * sigma * sigma / 3.0 + 1.0);
    int lower = static_cast<int>(std::floor(ideal));
    if (lower % 2 == 0)
        --lower;
    const int upper = lower + 2;
    const double m = std::round((12.0 * sigma * sigma - 3.0 * lower * lower - 12.0 * lower - 9.0) / (-4.0 * lower - 4.0));
    for (int pass = 0; pass < 3; ++pass) {
        const int r = ((pass < m ? lower : upper) - 1) / 2;
        if (r <= 0)
            continue;
        boxBlurPass(image, r, true);
        boxBlurPass(image, r, false);
    }
}

// The standard deviation, in units, of the blur of a MultiEffect: measured from what Qt draws, it grows faster
// than both the blur amount and blurMax.
qreal effectSigma(qreal amount, int blurMax, qreal multiplier) {
    if (amount <= 0 || blurMax <= 0)
        return 0;
    return 0.031 * std::pow(static_cast<qreal>(blurMax), 1.5) * std::pow(amount, 1.4) * (1.0 + multiplier);
}

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

// Brightness, contrast, saturation and colorization, on the colours without their alpha.
void adjustColors(QImage *image, qreal brightness, qreal contrast, qreal saturation, qreal colorization,
                  const QColor &color) {
    const qsizetype count = static_cast<qsizetype>(image->width()) * image->height();
    auto *px = reinterpret_cast<quint32 *>(image->bits());
    const double cr = color.redF();
    const double cg = color.greenF();
    const double cb = color.blueF();
    for (qsizetype i = 0; i < count; ++i) {
        const quint32 p = px[i];
        const auto a = static_cast<int>(p >> 24);
        if (a == 0)
            continue;
        const double alpha = a / 255.0;
        double rgb[3] = {((p >> 16) & 0xFF) / 255.0 / alpha, ((p >> 8) & 0xFF) / 255.0 / alpha,
                         (p & 0xFF) / 255.0 / alpha};
        for (double &c : rgb) {
            c += brightness;
            c = (c - 0.5) * (1.0 + contrast) + 0.5;
        }
        const double gray = 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2];
        for (double &c : rgb)
            c = gray + (c - gray) * (1.0 + saturation);
        if (colorization > 0) {
            const double g = clamp01(0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2]);
            rgb[0] += (g * cr - rgb[0]) * colorization;
            rgb[1] += (g * cg - rgb[1]) * colorization;
            rgb[2] += (g * cb - rgb[2]) * colorization;
        }
        const auto channel = [alpha](double c) { return static_cast<quint32>(std::lround(clamp01(c) * alpha * 255)); };
        px[i] = (static_cast<quint32>(a) << 24) | (channel(rgb[0]) << 16) | (channel(rgb[1]) << 8) | channel(rgb[2]);
    }
}

// The alpha of `source` in `color`, premultiplied.
QImage tinted(const QImage &source, const QColor &color, qreal opacity) {
    QImage out(source.size(), QImage::Format_ARGB32_Premultiplied);
    const qsizetype count = static_cast<qsizetype>(source.width()) * source.height();
    const auto *in = reinterpret_cast<const quint32 *>(source.constBits());
    auto *dst = reinterpret_cast<quint32 *>(out.bits());
    const double alpha = color.alphaF() * opacity;
    for (qsizetype i = 0; i < count; ++i) {
        const double a = (in[i] >> 24) / 255.0 * alpha;
        const auto ch = [a](double c) { return static_cast<quint32>(std::lround(c * a * 255)); };
        dst[i] = (static_cast<quint32>(std::lround(a * 255)) << 24) | (ch(color.redF()) << 16) |
                 (ch(color.greenF()) << 8) | ch(color.blueF());
    }
    return out;
}

double smoothstep(double edge0, double edge1, double x) {
    if (edge1 <= edge0)
        return x > edge0 ? 1.0 : 0.0;
    const double t = clamp01((x - edge0) / (edge1 - edge0));
    return t * t * (3 - 2 * t);
}

} // namespace

// --- MultiEffect -------------------------------------------------------------------------------------------------

QQuickMultiEffect::QQuickMultiEffect(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

QQuickMultiEffect::~QQuickMultiEffect() = default;

void QQuickMultiEffect::changed() {
    m_settingsChanged = true;
    const QRectF rect = itemRect();
    if (rect != m_lastItemRect) {
        m_lastItemRect = rect;
        emit itemRectChanged();
    }
    update();
}

void QQuickMultiEffect::setSource(QQuickItem *source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    emit hasProxySourceChanged();
    changed();
}

#define NT_EFFECT_SETTER(Type, setter, member, signal)                                                                \
    void QQuickMultiEffect::setter(Type value) {                                                                       \
        if (member == value)                                                                                           \
            return;                                                                                                    \
        member = value;                                                                                                \
        emit signal();                                                                                                 \
        changed();                                                                                                     \
    }

NT_EFFECT_SETTER(bool, setAutoPaddingEnabled, m_autoPadding, autoPaddingEnabledChanged)
NT_EFFECT_SETTER(const QRectF &, setPaddingRect, m_paddingRect, paddingRectChanged)
NT_EFFECT_SETTER(qreal, setBrightness, m_brightness, brightnessChanged)
NT_EFFECT_SETTER(qreal, setContrast, m_contrast, contrastChanged)
NT_EFFECT_SETTER(qreal, setSaturation, m_saturation, saturationChanged)
NT_EFFECT_SETTER(qreal, setColorization, m_colorization, colorizationChanged)
NT_EFFECT_SETTER(const QColor &, setColorizationColor, m_colorizationColor, colorizationColorChanged)
NT_EFFECT_SETTER(bool, setBlurEnabled, m_blurEnabled, blurEnabledChanged)
NT_EFFECT_SETTER(qreal, setBlur, m_blur, blurChanged)
NT_EFFECT_SETTER(int, setBlurMax, m_blurMax, blurMaxChanged)
NT_EFFECT_SETTER(qreal, setBlurMultiplier, m_blurMultiplier, blurMultiplierChanged)
NT_EFFECT_SETTER(bool, setShadowEnabled, m_shadowEnabled, shadowEnabledChanged)
NT_EFFECT_SETTER(qreal, setShadowOpacity, m_shadowOpacity, shadowOpacityChanged)
NT_EFFECT_SETTER(qreal, setShadowBlur, m_shadowBlur, shadowBlurChanged)
NT_EFFECT_SETTER(qreal, setShadowHorizontalOffset, m_shadowHorizontalOffset, shadowHorizontalOffsetChanged)
NT_EFFECT_SETTER(qreal, setShadowVerticalOffset, m_shadowVerticalOffset, shadowVerticalOffsetChanged)
NT_EFFECT_SETTER(const QColor &, setShadowColor, m_shadowColor, shadowColorChanged)
NT_EFFECT_SETTER(qreal, setShadowScale, m_shadowScale, shadowScaleChanged)
NT_EFFECT_SETTER(bool, setMaskEnabled, m_maskEnabled, maskEnabledChanged)
NT_EFFECT_SETTER(qreal, setMaskThresholdMin, m_maskThresholdMin, maskThresholdMinChanged)
NT_EFFECT_SETTER(qreal, setMaskSpreadAtMin, m_maskSpreadAtMin, maskSpreadAtMinChanged)
NT_EFFECT_SETTER(qreal, setMaskThresholdMax, m_maskThresholdMax, maskThresholdMaxChanged)
NT_EFFECT_SETTER(qreal, setMaskSpreadAtMax, m_maskSpreadAtMax, maskSpreadAtMaxChanged)
NT_EFFECT_SETTER(bool, setMaskInverted, m_maskInverted, maskInvertedChanged)

#undef NT_EFFECT_SETTER

void QQuickMultiEffect::setMaskSource(QQuickItem *source) {
    if (m_maskSource == source)
        return;
    m_maskSource = source;
    emit maskSourceChanged();
    changed();
}

bool QQuickMultiEffect::hasProxySource() const {
    // Qt renders a source that is no texture provider, such as a Rectangle, into a proxy first; Nt renders every
    // source into an image, but reports what Qt would.
    return m_source && !qobject_cast<QQuickImage *>(m_source.data());
}

QMarginsF QQuickMultiEffect::padding() const {
    if (!m_autoPadding)
        return QMarginsF(m_paddingRect.x(), m_paddingRect.y(), m_paddingRect.width(), m_paddingRect.height());
    // As Qt does: blurMax on every side once blur or shadow is on, whatever the amounts and offsets.
    if (!m_blurEnabled && !m_shadowEnabled)
        return QMarginsF();
    const qreal pad = std::ceil(std::max(0, m_blurMax) * (1.0 + std::max<qreal>(0, m_blurMultiplier)));
    return QMarginsF(pad, pad, pad, pad);
}

QRectF QQuickMultiEffect::itemRect() const {
    const QMarginsF pad = padding();
    return QRectF(-pad.left(), -pad.top(), width() + pad.left() + pad.right(), height() + pad.top() + pad.bottom());
}

void QQuickMultiEffect::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        changed();
}

QImage QQuickMultiEffect::renderEffect(qreal scale, QPointF *topLeft) {
    const QMarginsF pad = padding();
    *topLeft = QPointF(-pad.left(), -pad.top());
    if (!m_source || width() <= 0 || height() <= 0 || m_rendering)
        return QImage();
    // An effect inside its own source would paint itself without end.
    for (QQuickItem *p = this; p; p = p->parentItem()) {
        if (p == m_source || p == m_maskSource)
            return QImage();
    }
    m_rendering = true;
    const QImage source = QtQuickPrivate::renderItemImage(m_source, size(), scale);
    const QImage mask = m_maskEnabled && m_maskSource ? QtQuickPrivate::renderItemImage(m_maskSource, size(), scale) : QImage();
    m_rendering = false;
    if (!m_settingsChanged && scale == m_cachedScale && source == m_cachedSource && mask == m_cachedMask &&
        !m_cachedResult.isNull())
        return m_cachedResult;

    const int left = static_cast<int>(std::lround(pad.left() * scale));
    const int top = static_cast<int>(std::lround(pad.top() * scale));
    const QSize canvasSize(source.width() + left + static_cast<int>(std::lround(pad.right() * scale)),
                           source.height() + top + static_cast<int>(std::lround(pad.bottom() * scale)));
    QImage layer(canvasSize, QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    {
        QPainter p(&layer);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(QPoint(left, top), source);
    }

    QImage shadow;
    if (m_shadowEnabled) {
        // The shadow is the alpha of the source, scaled about the centre of the item, moved, blurred and tinted.
        QImage moved(canvasSize, QImage::Format_ARGB32_Premultiplied);
        moved.fill(Qt::transparent);
        {
            QPainter p(&moved);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            const QPointF centre(left + source.width() / 2.0, top + source.height() / 2.0);
            p.translate(centre + QPointF(m_shadowHorizontalOffset * scale, m_shadowVerticalOffset * scale));
            p.scale(m_shadowScale, m_shadowScale);
            p.translate(-source.width() / 2.0, -source.height() / 2.0);
            p.drawImage(QPointF(0, 0), source);
        }
        shadow = tinted(moved, m_shadowColor, std::clamp<qreal>(m_shadowOpacity, 0, 1));
        blurImage(&shadow, effectSigma(m_shadowBlur, m_blurMax, m_blurMultiplier) * scale);
    }
    if (m_blurEnabled)
        blurImage(&layer, effectSigma(m_blur, m_blurMax, m_blurMultiplier) * scale);
    if (m_brightness != 0 || m_contrast != 0 || m_saturation != 0 || m_colorization != 0)
        adjustColors(&layer, m_brightness, m_contrast, m_saturation, std::clamp<qreal>(m_colorization, 0, 1),
                     m_colorizationColor);

    QImage result = layer;
    if (!shadow.isNull()) {
        result = shadow;
        QPainter p(&result);
        p.drawImage(QPoint(0, 0), layer);
    }

    if (!mask.isNull()) {
        // The mask covers the item; outside it nothing shows, or everything when it is inverted.
        for (int y = 0; y < result.height(); ++y) {
            auto *line = reinterpret_cast<quint32 *>(result.scanLine(y));
            const int my = y - top;
            const auto *maskLine = my >= 0 && my < mask.height()
                                       ? reinterpret_cast<const quint32 *>(mask.constScanLine(my))
                                       : nullptr;
            for (int x = 0; x < result.width(); ++x) {
                const int mx = x - left;
                const double m = maskLine && mx >= 0 && mx < mask.width() ? (maskLine[mx] >> 24) / 255.0 : 0.0;
                double factor = smoothstep(m_maskThresholdMin, m_maskThresholdMin + m_maskSpreadAtMin, m) *
                                (1.0 - smoothstep(m_maskThresholdMax, m_maskThresholdMax + m_maskSpreadAtMax, m));
                if (m_maskInverted)
                    factor = 1.0 - factor;
                if (factor >= 1.0)
                    continue;
                const quint32 px = line[x];
                quint32 out = 0;
                for (int c = 0; c < 4; ++c)
                    out |= static_cast<quint32>(std::lround(((px >> (c * 8)) & 0xFF) * factor)) << (c * 8);
                line[x] = out;
            }
        }
    }

    m_cachedSource = source;
    m_cachedMask = mask;
    m_cachedResult = result;
    m_cachedScale = scale;
    m_settingsChanged = false;
    return result;
}

QSGNode *QQuickMultiEffect::updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) {
    Q_UNUSED(data)
    if (old)
        return old;
    // The node renders the effect each time it is painted, so that changes of the source show without the effect
    // being told of them; the result is cached while the source looks the same.
    return new QtQuickPrivate::FunctionNode([this](QPainter *painter) {
        const qreal scale = QtQuickPrivate::deviceScale(painter);
        QPointF topLeft;
        const QImage image = renderEffect(scale, &topLeft);
        if (image.isNull())
            return;
        painter->drawImage(QRectF(topLeft, QSizeF(image.width() / scale, image.height() / scale)), image);
    });
}

// --- RectangularShadow -------------------------------------------------------------------------------------------

QQuickRectangularShadow::QQuickRectangularShadow(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
}

QQuickRectangularShadow::~QQuickRectangularShadow() = default;

void QQuickRectangularShadow::setOffset(const QVector2D &offset) {
    if (m_offset == offset)
        return;
    m_offset = offset;
    m_cachedResult = QImage();
    emit offsetChanged();
    update();
}

void QQuickRectangularShadow::setColor(const QColor &color) {
    if (m_color == color)
        return;
    m_color = color;
    m_cachedResult = QImage();
    emit colorChanged();
    update();
}

void QQuickRectangularShadow::setBlur(qreal blur) {
    blur = std::max<qreal>(0, blur);
    if (qFuzzyCompare(m_blur, blur))
        return;
    m_blur = blur;
    m_cachedResult = QImage();
    emit blurChanged();
    update();
}

void QQuickRectangularShadow::setRadius(qreal radius) {
    radius = std::max<qreal>(0, radius);
    if (qFuzzyCompare(m_radius, radius))
        return;
    m_radius = radius;
    m_cachedResult = QImage();
    emit radiusChanged();
    update();
}

void QQuickRectangularShadow::setSpread(qreal spread) {
    if (qFuzzyCompare(m_spread, spread))
        return;
    m_spread = spread;
    m_cachedResult = QImage();
    emit spreadChanged();
    update();
}

void QQuickRectangularShadow::setCached(bool cached) {
    if (m_cached == cached)
        return;
    m_cached = cached;
    emit cachedChanged();
}

void QQuickRectangularShadow::setMaterial(QQuickItem *material) {
    if (m_material == material)
        return;
    m_material = material;
    emit materialChanged();
}

void QQuickRectangularShadow::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        m_cachedResult = QImage();
        update();
    }
}

QImage QQuickRectangularShadow::renderShadow(qreal scale, QPointF *topLeft) {
    if (!m_cachedResult.isNull() && scale == m_cachedScale) {
        *topLeft = m_cachedTopLeft;
        return m_cachedResult;
    }
    // The rectangle grown by the spread and moved by the offset, its edge blurred with a standard deviation of
    // 0.43 times `blur`, as measured from what Qt draws.
    const qreal sigma = 0.43 * m_blur;
    const QRectF shape = QRectF(0, 0, width(), height())
                             .adjusted(-m_spread, -m_spread, m_spread, m_spread)
                             .translated(static_cast<qreal>(m_offset.x()), static_cast<qreal>(m_offset.y()));
    if (shape.width() <= 0 || shape.height() <= 0)
        return QImage();
    const qreal reach = std::ceil(3 * sigma);
    const QRectF area = shape.adjusted(-reach, -reach, reach, reach);
    *topLeft = area.topLeft();
    QImage image(std::max(1, static_cast<int>(std::ceil(area.width() * scale))),
                 std::max(1, static_cast<int>(std::ceil(area.height() * scale))), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(scale, scale);
        p.translate(-area.topLeft());
        p.setPen(Qt::NoPen);
        p.setBrush(m_color);
        const qreal radius = std::min({m_radius + std::max<qreal>(0, m_spread), shape.width() / 2, shape.height() / 2});
        p.drawRoundedRect(shape, radius, radius);
    }
    blurImage(&image, sigma * scale);
    m_cachedResult = image;
    m_cachedScale = scale;
    m_cachedTopLeft = *topLeft;
    return image;
}

QSGNode *QQuickRectangularShadow::updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) {
    Q_UNUSED(data)
    if (old)
        return old;
    return new QtQuickPrivate::FunctionNode([this](QPainter *painter) {
        const qreal scale = QtQuickPrivate::deviceScale(painter);
        QPointF topLeft;
        const QImage image = renderShadow(scale, &topLeft);
        if (image.isNull())
            return;
        painter->drawImage(QRectF(topLeft, QSizeF(image.width() / scale, image.height() / scale)), image);
    });
}

// --- Registration ------------------------------------------------------------------------------------------------

namespace {

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                const char *uri = "QtQuick.Effects";
                qmlRegisterModule(uri, 6, 9);
                qmlRegisterType<QQuickMultiEffect>(uri, 6, 0, "MultiEffect");
                qmlRegisterType<QQuickRectangularShadow>(uri, 6, 0, "RectangularShadow");
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_effects_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_effects_qml_types = 1;        // NOLINT(readability-identifier-naming)

#include "moc_qquickeffects_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
