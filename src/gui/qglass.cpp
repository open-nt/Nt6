// MIT License - see LICENSE
#include "qglass_p.h"

#include <QtGui/qimage.h>
#include <QtGui/qpaintengine.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qtransform.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace QtPrivate {

namespace {

// Four floats a pixel: red, green, blue and alpha, premultiplied, 0 to 1.
struct Buffer {
    int width = 0;
    int height = 0;
    std::vector<float> data;

    Buffer(int w, int h) : width(w), height(h), data(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4U) {}
    float *at(int x, int y) {
        return data.data() +
               (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
    }
    const float *at(int x, int y) const {
        return data.data() +
               (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4U;
    }
};

// The pixels of `rect` of `image` (inside it), premultiplied, as floats.
Buffer readPixels(const QImage &image, const QRect &rect) {
    QImage source = image;
    if (source.format() != QImage::Format_ARGB32_Premultiplied && source.format() != QImage::Format_RGB32 &&
        source.format() != QImage::Format_ARGB32)
        source = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const bool straight = source.format() == QImage::Format_ARGB32;
    const bool opaque = source.format() == QImage::Format_RGB32;
    Buffer out(rect.width(), rect.height());
    for (int y = 0; y < rect.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(
            source.constScanLine(rect.top() + y)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        for (int x = 0; x < rect.width(); ++x) {
            const QRgb pixel = line[rect.left() + x];
            const float a = opaque ? 1.0F : static_cast<float>(qAlpha(pixel)) / 255.0F;
            const float k = straight ? a / 255.0F : 1.0F / 255.0F;
            float *p = out.at(x, y);
            p[0] = static_cast<float>(qRed(pixel)) * k;
            p[1] = static_cast<float>(qGreen(pixel)) * k;
            p[2] = static_cast<float>(qBlue(pixel)) * k;
            p[3] = a;
        }
    }
    return out;
}

// One box pass of `half` pixels each side along the rows (or the columns), with the edges repeated.
void boxPass(Buffer &buffer, int half, bool rows) {
    if (half <= 0)
        return;
    const int length = rows ? buffer.width : buffer.height;
    const int lines = rows ? buffer.height : buffer.width;
    const float scale = 1.0F / static_cast<float>(2 * half + 1);
    std::vector<float> copy(static_cast<std::size_t>(length) * 4U);
    for (int line = 0; line < lines; ++line) {
        const auto pixel = [&](int i) -> float * { return rows ? buffer.at(i, line) : buffer.at(line, i); };
        for (int i = 0; i < length; ++i)
            std::copy_n(pixel(i), 4, copy.data() + static_cast<std::size_t>(i) * 4U);
        const auto source = [&](int i) {
            return copy.data() + static_cast<std::size_t>(std::clamp(i, 0, length - 1)) * 4U;
        };
        float sum[4] = {0, 0, 0, 0};
        for (int i = -half; i <= half; ++i)
            for (int c = 0; c < 4; ++c)
                sum[c] += source(i)[c];
        for (int i = 0; i < length; ++i) {
            float *out = pixel(i);
            for (int c = 0; c < 4; ++c)
                out[c] = sum[c] * scale;
            const float *leaving = source(i - half);
            const float *entering = source(i + half + 1);
            for (int c = 0; c < 4; ++c)
                sum[c] += entering[c] - leaving[c];
        }
    }
}

// Three box passes each way, which come within a few percent of a Gaussian of standard deviation `sigma`.
void blur(Buffer &buffer, double sigma) {
    if (sigma <= 0.3)
        return;
    const double ideal = std::sqrt(12.0 * sigma * sigma / 3.0 + 1.0);
    const int half = std::max(1, static_cast<int>(std::lround((ideal - 1.0) / 2.0)));
    for (int pass = 0; pass < 3; ++pass) {
        boxPass(buffer, half, true);
        boxPass(buffer, half, false);
    }
}

// The mean of each `factor` by `factor` block.
Buffer downsample(const Buffer &in, int factor) {
    if (factor <= 1)
        return in;
    Buffer out((in.width + factor - 1) / factor, (in.height + factor - 1) / factor);
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            float sum[4] = {0, 0, 0, 0};
            int count = 0;
            for (int dy = 0; dy < factor && y * factor + dy < in.height; ++dy)
                for (int dx = 0; dx < factor && x * factor + dx < in.width; ++dx, ++count) {
                    const float *p = in.at(x * factor + dx, y * factor + dy);
                    for (int c = 0; c < 4; ++c)
                        sum[c] += p[c];
                }
            float *o = out.at(x, y);
            for (int c = 0; c < 4; ++c)
                o[c] = sum[c] / static_cast<float>(std::max(1, count));
        }
    }
    return out;
}

// The color at (x, y) of `buffer` in its own pixels, between pixel centers, with the edges repeated.
void sample(const Buffer &buffer, double x, double y, float *out) {
    x = std::clamp(x, 0.0, static_cast<double>(buffer.width - 1));
    y = std::clamp(y, 0.0, static_cast<double>(buffer.height - 1));
    const int x0 = static_cast<int>(x), y0 = static_cast<int>(y);
    const int x1 = std::min(x0 + 1, buffer.width - 1), y1 = std::min(y0 + 1, buffer.height - 1);
    const auto fx = static_cast<float>(x - x0), fy = static_cast<float>(y - y0);
    const float *a = buffer.at(x0, y0), *b = buffer.at(x1, y0), *c = buffer.at(x0, y1), *d = buffer.at(x1, y1);
    for (int i = 0; i < 4; ++i)
        out[i] = (a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (c[i] * (1 - fx) + d[i] * fx) * fy;
}

double channelLuminance(double c) { return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }

double luminanceOf(double r, double g, double b) {
    return 0.2126 * channelLuminance(r) + 0.7152 * channelLuminance(g) + 0.0722 * channelLuminance(b);
}

QPainterPath roundedPath(const QRectF &rect, double radius) {
    QPainterPath path;
    path.addRoundedRect(rect, radius, radius);
    return path;
}

// A soft shadow around the shape and below it, never under it, so that it does not darken the glass.
void drawShadow(QPainter *painter, const QRectF &rect, double radius, const GlassOptions &options) {
    const int steps = std::max(1, static_cast<int>(std::lround(options.shadowSpread)));
    const QPainterPath shape = roundedPath(rect, radius);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    for (int i = steps; i >= 1; --i) {
        const double grow = i;
        QPainterPath ring =
            roundedPath(rect.adjusted(-grow, -grow, grow, grow).translated(0, options.shadowDrop), radius + grow);
        ring = ring.subtracted(shape);
        QColor color = options.shadow;
        const double falloff = 1.0 - grow / (steps + 1.0);
        color.setAlphaF(std::clamp(options.shadow.alphaF() * falloff * falloff * 2.0 / steps, 0.0, 1.0));
        painter->setBrush(color);
        painter->drawPath(ring);
    }
    painter->restore();
}

// The light on the rim at a point whose outward normal is (nx, ny): brightest where it faces the top left, and a
// little on the opposite side, where the light comes out of the glass.
double rimShine(double nx, double ny) {
    const double facing = -(nx + ny) * 0.70710678;
    return facing >= 0 ? 0.35 + 0.65 * facing : 0.35 + 0.35 * -facing;
}

GlassResult drawFallback(QPainter *painter, const QRectF &rect, double radius, const GlassOptions &options) {
    QColor fill = options.fallback;
    if (!fill.isValid()) {
        const QColor under = options.dark ? QColor(0x1C, 0x1C, 0x1E) : QColor(0xF2, 0xF2, 0xF7);
        const double a = options.tint.alphaF();
        fill = QColor::fromRgbF(under.redF() * (1 - a) + options.tint.redF() * a,
                                under.greenF() * (1 - a) + options.tint.greenF() * a,
                                under.blueF() * (1 - a) + options.tint.blueF() * a);
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawRoundedRect(rect, radius, radius);
    if (options.rimLight > 0) {
        QColor rim(255, 255, 255);
        rim.setAlphaF(std::clamp(options.rimLight * 0.5, 0.0, 1.0));
        painter->setPen(QPen(QBrush(rim), 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), std::max(0.0, radius - 0.5),
                                 std::max(0.0, radius - 0.5));
    }
    painter->restore();
    GlassResult result;
    result.luminance = glassLuminance(fill);
    return result;
}

} // namespace

double glassLuminance(const QColor &color) { return luminanceOf(color.redF(), color.greenF(), color.blueF()); }

bool glassWantsDarkContent(double luminance, bool wasDark) {
    // Black and white text have the same contrast on a luminance of about 0.18; the glass is light to the eye well
    // above that, so the switch is placed higher, with a band so that small changes do not flip it.
    constexpr double middle = 0.36, band = 0.06;
    return wasDark ? luminance > middle - band : luminance > middle + band;
}

QImage glassBlur(const QImage &image, double radius) {
    if (image.isNull())
        return image;
    Buffer buffer = readPixels(image, image.rect());
    blur(buffer, radius);
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < buffer.height; ++y) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        for (int x = 0; x < buffer.width; ++x) {
            const float *p = buffer.at(x, y);
            const auto byte = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0F, 1.0F) * 255.0F)); };
            line[x] = qRgba(byte(p[0]), byte(p[1]), byte(p[2]), byte(p[3]));
        }
    }
    return out;
}

GlassResult drawGlass(QPainter *painter, const QRectF &rect, double radius, const GlassOptions &options,
                      const QImage *backdrop, QPoint backdropOrigin) {
    if (!painter || !painter->isActive() || rect.isEmpty())
        return GlassResult();
    radius = std::clamp(radius, 0.0, std::min(rect.width(), rect.height()) / 2.0);
    const QTransform toDevice = painter->deviceTransform();
    const bool aligned = toDevice.type() <= QTransform::TxScale && toDevice.m11() > 0 && toDevice.m22() > 0;

    const QImage *source = backdrop;
    QPoint origin = backdropOrigin;
    if (!source) {
        QPaintEngine *engine = painter->paintEngine();
        source = engine ? dynamic_cast<const QImage *>(engine->paintDevice()) : nullptr;
        origin = QPoint();
    }
    if (!aligned || !source || source->isNull()) {
        if (options.shadow.isValid())
            drawShadow(painter, rect, radius, options);
        return drawFallback(painter, rect, radius, options);
    }

    const double scale = toDevice.m11();
    const QRectF device = toDevice.mapRect(rect);
    const double blurPx = options.blur * scale;
    const double lensPx = options.lens * scale;
    const double reach = lensPx * options.refraction * 1.1;
    const int margin = static_cast<int>(std::ceil(blurPx * 2 + reach)) + 2;
    const QRect painted = device.toAlignedRect();
    // What is read, in the device's pixels and in the backdrop's.
    const QRect wanted = painted.adjusted(-margin, -margin, margin, margin);
    const QRect readable = wanted.translated(-origin).intersected(source->rect());
    if (readable.isEmpty()) {
        if (options.shadow.isValid())
            drawShadow(painter, rect, radius, options);
        return drawFallback(painter, rect, radius, options);
    }
    const QRect area = readable.translated(origin); // in the device's pixels

    Buffer pixels = readPixels(*source, readable);
    const int factor =
        std::clamp(static_cast<int>(blurPx / 2.5), 1, std::min(painted.width(), painted.height()) < 48 ? 2 : 4);
    Buffer blurred = downsample(pixels, factor);
    blur(blurred, blurPx / factor);

    // Read before the shadow is drawn, so that it does not show through.
    if (options.shadow.isValid())
        drawShadow(painter, rect, radius, options);

    const double cx = device.center().x(), cy = device.center().y();
    const double hx = device.width() / 2, hy = device.height() / 2;
    const double rr = radius * scale;
    const double band = 1.6 * scale; // the width of the light on the rim
    const auto tintA = static_cast<float>(options.tint.alphaF());
    const float tint[3] = {static_cast<float>(options.tint.redF()), static_cast<float>(options.tint.greenF()),
                           static_cast<float>(options.tint.blueF())};
    const auto saturation = static_cast<float>(options.saturation);

    QImage out(painted.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    double lumSum = 0, weightSum = 0;
    for (int y = 0; y < painted.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(out.scanLine(y)); // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
        const double py = painted.top() + y + 0.5;
        for (int x = 0; x < painted.width(); ++x) {
            const double px = painted.left() + x + 0.5;
            // The signed distance to the edge of the rounded rectangle: negative inside.
            const double dx = px - cx, dy = py - cy;
            const double qx = std::abs(dx) - (hx - rr), qy = std::abs(dy) - (hy - rr);
            const double outside = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0));
            const double distance = outside + std::min(std::max(qx, qy), 0.0) - rr;
            const double coverage = std::clamp(0.5 - distance, 0.0, 1.0);
            if (coverage <= 0)
                continue;
            double nx = 0, ny = 0; // the outward normal
            if (qx > 0 && qy > 0 && outside > 0) {
                nx = (dx < 0 ? -qx : qx) / outside;
                ny = (dy < 0 ? -qy : qy) / outside;
            } else if (qx > qy) {
                nx = dx < 0 ? -1 : 1;
            } else {
                ny = dy < 0 ? -1 : 1;
            }
            const double inside = -distance;
            // Near the rim the glass bends: it shows what lies beyond the edge, squeezed in, as a lens does.
            double shift = 0;
            if (lensPx > 0 && inside < lensPx) {
                const double t = 1.0 - std::max(0.0, inside) / lensPx;
                shift = lensPx * options.refraction * (1.0 - std::sqrt(std::max(0.0, 1.0 - t * t)));
            }
            const auto at = [&](double k, float *rgba) {
                const double sx = px + nx * shift * k - area.left(), sy = py + ny * shift * k - area.top();
                sample(blurred, sx / factor - 0.5, sy / factor - 0.5, rgba);
            };
            float rgba[4];
            at(1.0, rgba);
            if (shift > 0.5) {
                // The red and the blue part a little at the very rim.
                float red[4], blue[4];
                at(1.08, red);
                at(0.92, blue);
                rgba[0] = red[0];
                rgba[2] = blue[2];
            }
            // Over what the backdrop does not cover (a transparent window), the glass shows its tint alone.
            float c[3];
            const float alpha = rgba[3];
            for (int i = 0; i < 3; ++i)
                c[i] = alpha > 0.001F ? rgba[i] / alpha : 0.0F;
            const float luma = 0.2126F * c[0] + 0.7152F * c[1] + 0.0722F * c[2];
            for (float &v : c)
                v = std::clamp(luma + (v - luma) * saturation, 0.0F, 1.0F);
            const float cover = std::clamp(tintA + (1.0F - alpha), 0.0F, 1.0F);
            for (int i = 0; i < 3; ++i)
                c[i] = c[i] * (1.0F - cover) + tint[i] * cover;
            if (options.rimLight > 0 && inside < band) {
                const auto light =
                    static_cast<float>(options.rimLight * rimShine(nx, ny) * (1.0 - std::max(0.0, inside) / band));
                for (float &v : c)
                    v += (1.0F - v) * std::clamp(light, 0.0F, 1.0F);
            }
            lumSum +=
                luminanceOf(static_cast<double>(c[0]), static_cast<double>(c[1]), static_cast<double>(c[2])) * coverage;
            weightSum += coverage;
            const auto byte = [coverage](float v) {
                return static_cast<int>(std::lround(std::clamp(static_cast<double>(v), 0.0, 1.0) * coverage * 255.0));
            };
            line[x] = qRgba(byte(c[0]), byte(c[1]), byte(c[2]), static_cast<int>(std::lround(coverage * 255.0)));
        }
    }
    painter->save();
    painter->drawImage(toDevice.inverted().mapRect(QRectF(painted)), out);
    painter->restore();

    GlassResult result;
    result.sampled = true;
    result.luminance = weightSum > 0 ? lumSum / weightSum : 0;
    return result;
}

} // namespace QtPrivate
