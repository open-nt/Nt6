// MIT License - see LICENSE
//
// The software drawing engine: DrawingEngine's own implementation, which draws with the CPU into a framebuffer of
// 16, 24 or 32 bits a pixel. A platform with a 2D accelerator derives from DrawingEngine and calls these for what its
// hardware cannot do.

#include <platforminterface/drawingengine.h>
#include <qul/private/softwaredraw.h>

#include <cmath>
#include <cstring>

namespace Qul {
namespace PlatformInterface {

namespace {

// Premultiplied 0xAARRGGBB.
using Argb = uint32_t;

inline uint32_t div255(uint32_t x) {
    x += 128;
    return (x + (x >> 8)) >> 8;
}

// Multiplies every channel of a premultiplied pixel by a (0 to 255).
inline Argb byteMul(Argb p, uint32_t a) {
    uint32_t rb = (p & 0x00ff00ffu) * a;
    rb = ((rb + ((rb >> 8) & 0x00ff00ffu) + 0x00800080u) >> 8) & 0x00ff00ffu;
    uint32_t ag = ((p >> 8) & 0x00ff00ffu) * a;
    ag = (ag + ((ag >> 8) & 0x00ff00ffu) + 0x00800080u) & 0xff00ff00u;
    return rb | ag;
}

inline Argb sourceOver(Argb src, Argb dst) {
    const uint32_t sa = src >> 24;
    if (sa == 255)
        return src;
    if (sa == 0)
        return dst;
    return src + byteMul(dst, 255 - sa);
}

inline Argb fromRgb16(uint16_t p) {
    const uint32_t r = (p >> 11) & 0x1f;
    const uint32_t g = (p >> 5) & 0x3f;
    const uint32_t b = p & 0x1f;
    return 0xff000000u | (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
}

inline uint16_t toRgb16(Argb p) { return uint16_t(((p >> 8) & 0xf800u) | ((p >> 5) & 0x07e0u) | ((p >> 3) & 0x001fu)); }

inline Argb unpremultipliedToPremultiplied(uint32_t p) {
    const uint32_t a = p >> 24;
    if (a == 255)
        return p;
    if (a == 0)
        return 0;
    return (a << 24) | (div255(((p >> 16) & 0xff) * a) << 16) | (div255(((p >> 8) & 0xff) * a) << 8) |
           div255((p & 0xff) * a);
}

// Reads and writes the pixels of a device as premultiplied 0xAARRGGBB.
struct PixelAccess {
    PixelFormat format;
    int bytes;

    Argb load(const uchar *p) const {
        switch (format) {
        case PixelFormat_RGB16: {
            uint16_t v;
            std::memcpy(&v, p, 2);
            return fromRgb16(v);
        }
        case PixelFormat_RGB888:
            return 0xff000000u | (uint32_t(p[0]) << 16) | (uint32_t(p[1]) << 8) | p[2];
        case PixelFormat_BGR888:
            return 0xff000000u | (uint32_t(p[2]) << 16) | (uint32_t(p[1]) << 8) | p[0];
        case PixelFormat_RGB32: {
            uint32_t v;
            std::memcpy(&v, p, 4);
            return v | 0xff000000u;
        }
        case PixelFormat_ARGB32: {
            uint32_t v;
            std::memcpy(&v, p, 4);
            return unpremultipliedToPremultiplied(v);
        }
        default: {
            uint32_t v;
            std::memcpy(&v, p, 4);
            return v;
        }
        }
    }

    void store(uchar *p, Argb v) const {
        switch (format) {
        case PixelFormat_RGB16: {
            const uint16_t w = toRgb16(v);
            std::memcpy(p, &w, 2);
            break;
        }
        case PixelFormat_RGB888:
            p[0] = uchar(v >> 16);
            p[1] = uchar(v >> 8);
            p[2] = uchar(v);
            break;
        case PixelFormat_BGR888:
            p[2] = uchar(v >> 16);
            p[1] = uchar(v >> 8);
            p[0] = uchar(v);
            break;
        case PixelFormat_RGB32: {
            const uint32_t w = v | 0xff000000u;
            std::memcpy(p, &w, 4);
            break;
        }
        case PixelFormat_ARGB32: {
            const uint32_t a = v >> 24;
            uint32_t w = 0;
            if (a == 255) {
                w = v;
            } else if (a != 0) {
                const auto un = [a](uint32_t c) { return (c * 255 + a / 2) / a; };
                w = (a << 24) | (un((v >> 16) & 0xff) << 16) | (un((v >> 8) & 0xff) << 8) | un(v & 0xff);
            }
            std::memcpy(p, &w, 4);
            break;
        }
        default:
            std::memcpy(p, &v, 4);
            break;
        }
    }

    void blend(uchar *p, Argb src, DrawingEngine::BlendMode mode) const {
        if (mode == DrawingEngine::BlendMode_Source || (src >> 24) == 255)
            store(p, src);
        else if (src != 0)
            store(p, sourceOver(src, load(p)));
    }
};

PixelAccess accessFor(PixelFormat format) { return PixelAccess{format, bitsPerPixel(format) / 8}; }

bool isDrawable(PixelFormat format) {
    switch (format) {
    case PixelFormat_RGB16:
    case PixelFormat_RGB888:
    case PixelFormat_BGR888:
    case PixelFormat_RGB32:
    case PixelFormat_ARGB32:
    case PixelFormat_ARGB32_Premultiplied:
        return true;
    default:
        return false;
    }
}

// Reads a pixel of a texture as premultiplied 0xAARRGGBB.
Argb texel(const Texture &t, int x, int y) {
    const uchar *line = t.scanLine(y);
    switch (t.format()) {
    case PixelFormat_ARGB32_Premultiplied:
    case PixelFormat_RGB32:
    case PixelFormat_ARGB32:
    case PixelFormat_RGB16:
    case PixelFormat_RGB888:
    case PixelFormat_BGR888:
        return accessFor(t.format()).load(line + x * (bitsPerPixel(t.format()) / 8));
    case PixelFormat_ARGB4444:
    case PixelFormat_ARGB4444_Premultiplied: {
        uint16_t v;
        std::memcpy(&v, line + x * 2, 2);
        const auto e = [](uint32_t n) { return (n << 4) | n; };
        const Argb p =
            (e((v >> 12) & 0xfu) << 24) | (e((v >> 8) & 0xfu) << 16) | (e((v >> 4) & 0xfu) << 8) | e(v & 0xfu);
        return t.format() == PixelFormat_ARGB4444 ? unpremultipliedToPremultiplied(p) : p;
    }
    case PixelFormat_RGB332: {
        const uint32_t v = line[x];
        const uint32_t r = (v >> 5) & 7, g = (v >> 2) & 7, b = v & 3;
        return 0xff000000u | (((r * 255) / 7) << 16) | (((g * 255) / 7) << 8) | ((b * 255) / 3);
    }
    case PixelFormat_AlphaMap:
        return uint32_t(line[x]) << 24;
    case PixelFormat_Alpha1:
        return (line[x >> 3] >> (7 - (x & 7))) & 1 ? 0xff000000u : 0u;
    default:
        return 0;
    }
}

uint32_t alphaAt(const Texture &t, int x, int y) {
    if (t.format() == PixelFormat_AlphaMap)
        return t.scanLine(y)[x];
    return texel(t, x, y) >> 24;
}

// Bilinear sample at (u, v), in texel coordinates where texel centers are at +0.5; clamped to the source rect.
Argb sampleBilinear(const Texture &t, const Rect &bounds, float u, float v) {
    u -= 0.5f;
    v -= 0.5f;
    const float fu = std::floor(u), fv = std::floor(v);
    int x0 = int(fu), y0 = int(fv);
    const uint32_t wx = uint32_t((u - fu) * 256.0f), wy = uint32_t((v - fv) * 256.0f);
    const auto clampX = [&](int x) {
        return x < bounds.left() ? bounds.left() : (x >= bounds.right() ? bounds.right() - 1 : x);
    };
    const auto clampY = [&](int y) {
        return y < bounds.top() ? bounds.top() : (y >= bounds.bottom() ? bounds.bottom() - 1 : y);
    };
    const int x1 = clampX(x0 + 1), y1 = clampY(y0 + 1);
    x0 = clampX(x0);
    y0 = clampY(y0);
    const Argb a = texel(t, x0, y0), b = texel(t, x1, y0), c = texel(t, x0, y1), d = texel(t, x1, y1);
    const auto lerp = [](Argb p, Argb q, uint32_t w) {
        const uint32_t iw = 256 - w;
        const uint32_t rb = (((p & 0x00ff00ffu) * iw + (q & 0x00ff00ffu) * w) >> 8) & 0x00ff00ffu;
        const uint32_t ag = ((((p >> 8) & 0x00ff00ffu) * iw + ((q >> 8) & 0x00ff00ffu) * w)) & 0xff00ff00u;
        return rb | ag;
    };
    return lerp(lerp(a, b, wx), lerp(c, d, wx), wy);
}

Rect deviceRect(const DrawingDevice *d) { return Rect(0, 0, d->width(), d->height()); }

uint32_t opacityToByte(int opacity) {
    if (opacity <= 0)
        return 0;
    if (opacity >= 256)
        return 255;
    return uint32_t(opacity * 255 / 256);
}

// The coverage (0 to 255) of a rounded rectangle at the pixel whose top left is (px, py).
uint32_t roundedCoverage(const Rect &r, float radius, int px, int py) {
    if (radius <= 0.0f)
        return r.contains(Point(px, py)) ? 255u : 0u;
    const float cx = float(px) + 0.5f, cy = float(py) + 0.5f;
    const float left = float(r.left()) + radius, right = float(r.right()) - radius;
    const float top = float(r.top()) + radius, bottom = float(r.bottom()) - radius;
    float dx = 0.0f, dy = 0.0f;
    if (cx < left)
        dx = left - cx;
    else if (cx > right)
        dx = cx - right;
    if (cy < top)
        dy = top - cy;
    else if (cy > bottom)
        dy = cy - bottom;
    if (dx == 0.0f && dy == 0.0f) {
        if (cx < float(r.left()) || cx > float(r.right()) || cy < float(r.top()) || cy > float(r.bottom()))
            return 0;
        return 255;
    }
    const float distance = std::sqrt(dx * dx + dy * dy);
    const float coverage = radius - distance + 0.5f;
    if (coverage <= 0.0f)
        return 0;
    if (coverage >= 1.0f)
        return 255;
    return uint32_t(coverage * 255.0f);
}

} // namespace

void DrawingEngine::blendRect(DrawingDevice *device, const Rect &rect, Rgba32 color, BlendMode blendMode) {
    if (!isDrawable(device->format()))
        return;
    const Rect r = rect.intersected(deviceRect(device));
    if (r.isEmpty())
        return;
    const PixelAccess px = accessFor(device->format());
    const Argb c = color.premultiplied();
    if (blendMode == BlendMode_SourceOver && (c >> 24) == 0)
        return;
    const bool opaque = blendMode == BlendMode_Source || (c >> 24) == 255;
    for (int y = r.top(); y < r.bottom(); ++y) {
        uchar *p = device->scanLine(y) + r.left() * px.bytes;
        if (opaque && px.format == PixelFormat_RGB16) {
            const uint16_t v = toRgb16(c);
            for (int x = 0; x < r.width(); ++x, p += 2)
                std::memcpy(p, &v, 2);
        } else if (opaque && (px.format == PixelFormat_RGB32 || px.format == PixelFormat_ARGB32_Premultiplied)) {
            const uint32_t v = px.format == PixelFormat_RGB32 ? (c | 0xff000000u) : c;
            for (int x = 0; x < r.width(); ++x, p += 4)
                std::memcpy(p, &v, 4);
        } else {
            for (int x = 0; x < r.width(); ++x, p += px.bytes)
                px.blend(p, c, blendMode);
        }
    }
}

void DrawingEngine::blendRoundedRect(DrawingDevice *device, const Rect &rect, const Rect &clipRect, Rgba32 color,
                                     int radius, BlendMode blendMode) {
    Private::Software::blendRoundedRing(device, rect, float(radius), Rect(), 0.0f, clipRect, color, blendMode);
}

void DrawingEngine::blendImage(DrawingDevice *device, const Point &pos, const Texture &source, const Rect &sourceRect,
                               int sourceOpacity, BlendMode blendMode) {
    if (!isDrawable(device->format()) || source.isNull())
        return;
    Rect src = sourceRect.intersected(Rect(Point(0, 0), source.size()));
    // The source rectangle, moved to pos, clipped to the device.
    const Rect dst =
        Rect(pos.x() + (src.x() - sourceRect.x()), pos.y() + (src.y() - sourceRect.y()), src.width(), src.height())
            .intersected(deviceRect(device));
    if (dst.isEmpty())
        return;
    const int sx0 = src.x() + (dst.x() - (pos.x() + (src.x() - sourceRect.x())));
    const int sy0 = src.y() + (dst.y() - (pos.y() + (src.y() - sourceRect.y())));
    const uint32_t opacity = opacityToByte(sourceOpacity);
    if (opacity == 0 && blendMode == BlendMode_SourceOver)
        return;
    const PixelAccess px = accessFor(device->format());
    // A fast path for copying pixels of the same format.
    if (opacity == 255 && source.format() == device->format() &&
        (source.format() == PixelFormat_RGB16 || source.format() == PixelFormat_RGB32 ||
         source.format() == PixelFormat_RGB888)) {
        for (int y = 0; y < dst.height(); ++y)
            std::memcpy(device->scanLine(dst.y() + y) + dst.x() * px.bytes, source.scanLine(sy0 + y) + sx0 * px.bytes,
                        std::size_t(dst.width()) * std::size_t(px.bytes));
        return;
    }
    for (int y = 0; y < dst.height(); ++y) {
        uchar *p = device->scanLine(dst.y() + y) + dst.x() * px.bytes;
        for (int x = 0; x < dst.width(); ++x, p += px.bytes) {
            Argb s = texel(source, sx0 + x, sy0 + y);
            if (opacity != 255)
                s = byteMul(s, opacity);
            px.blend(p, s, blendMode);
        }
    }
}

void DrawingEngine::blendAlphaMap(DrawingDevice *device, const Point &pos, const Texture &source,
                                  const Rect &sourceRect, Rgba32 color, BlendMode blendMode) {
    if (!isDrawable(device->format()) || source.isNull())
        return;
    const Rect src = sourceRect.intersected(Rect(Point(0, 0), source.size()));
    const Rect placed(pos.x() + (src.x() - sourceRect.x()), pos.y() + (src.y() - sourceRect.y()), src.width(),
                      src.height());
    const Rect dst = placed.intersected(deviceRect(device));
    if (dst.isEmpty())
        return;
    const int sx0 = src.x() + (dst.x() - placed.x());
    const int sy0 = src.y() + (dst.y() - placed.y());
    const PixelAccess px = accessFor(device->format());
    const Argb c = color.premultiplied();
    for (int y = 0; y < dst.height(); ++y) {
        uchar *p = device->scanLine(dst.y() + y) + dst.x() * px.bytes;
        for (int x = 0; x < dst.width(); ++x, p += px.bytes) {
            const uint32_t a = alphaAt(source, sx0 + x, sy0 + y);
            if (a == 0)
                continue;
            px.blend(p, a == 255 ? c : byteMul(c, a), blendMode);
        }
    }
}

void DrawingEngine::blendTransformedImage(DrawingDevice *device, const Transform &transform,
                                          const RectF &destinationRect, const Texture &source, const RectF &sourceRect,
                                          const Rect &clipRect, int sourceOpacity, BlendMode blendMode) {
    Private::Software::blendTransformed(device, transform, destinationRect, source, sourceRect, clipRect, sourceOpacity,
                                        false, Rgba32(), blendMode,
                                        device->testRenderHint(RenderHint_SmoothImageTransform));
}

void DrawingEngine::blendTransformedAlphaMap(DrawingDevice *device, const Transform &transform,
                                             const RectF &destinationRect, const Texture &source,
                                             const RectF &sourceRect, const Rect &clipRect, Rgba32 color,
                                             BlendMode blendMode) {
    Private::Software::blendTransformed(device, transform, destinationRect, source, sourceRect, clipRect, 256, true,
                                        color, blendMode, device->testRenderHint(RenderHint_SmoothImageTransform));
}

DrawingEngine::Path *DrawingEngine::allocatePath(const PathData *pathData, PathFillRule fillRule) {
    QUL_UNUSED(pathData);
    QUL_UNUSED(fillRule);
    return nullptr;
}

void DrawingEngine::setStrokeProperties(Path *path, const StrokeProperties &strokeProperties) {
    QUL_UNUSED(path);
    QUL_UNUSED(strokeProperties);
}

void DrawingEngine::blendPath(DrawingDevice *device, Path *path, const Transform &transform, const Rect &clipRect,
                              const Brush *fillBrush, const Brush *strokeBrush, int sourceOpacity,
                              BlendMode blendMode) {
    QUL_UNUSED(device);
    QUL_UNUSED(path);
    QUL_UNUSED(transform);
    QUL_UNUSED(clipRect);
    QUL_UNUSED(fillBrush);
    QUL_UNUSED(strokeBrush);
    QUL_UNUSED(sourceOpacity);
    QUL_UNUSED(blendMode);
}

RenderHints DrawingEngine::supportedRenderHints() const {
    return RenderHint_Antialiasing | RenderHint_SmoothImageTransform;
}

void DrawingEngine::synchronizeForCpuAccess(DrawingDevice *device, const Rect &rect) {
    QUL_UNUSED(device);
    QUL_UNUSED(rect);
}

DrawingDevice::DrawingDevice(PixelFormat format, const Size &size, uchar *bits, int32_t bytesPerLine,
                             DrawingEngine *drawingEngine, void *platformContext)
    : m_format(format), m_size(size), m_bits(bits), m_bytesPerLine(bytesPerLine), m_engine(drawingEngine),
      m_platformContext(platformContext) {}

DrawingEngine *DrawingDevice::fallbackDrawingEngine() const {
    static DrawingEngine software;
    return &software;
}

PixelDataPointer DrawingDevice::pixelDataAt(int32_t x, int32_t y) const {
    const int32_t bpp = bitsPerPixel();
    return PixelDataPointer(m_bits + y * m_bytesPerLine + (x * bpp) / 8, bpp);
}

} // namespace PlatformInterface

namespace Private {
namespace Software {

using namespace PlatformInterface;

void blendRoundedRing(DrawingDevice *device, const Rect &outer, float outerRadius, const Rect &inner, float innerRadius,
                      const Rect &clipRect, Rgba32 color, DrawingEngine::BlendMode blendMode) {
    if (!isDrawable(device->format()))
        return;
    const Rect r = outer.intersected(clipRect).intersected(deviceRect(device));
    if (r.isEmpty())
        return;
    const PixelAccess px = accessFor(device->format());
    const Argb c = color.premultiplied();
    const bool antialias = device->testRenderHint(RenderHint_Antialiasing);
    const float maxOuter = float(outer.width() < outer.height() ? outer.width() : outer.height()) / 2.0f;
    const float ro = outerRadius > maxOuter ? maxOuter : outerRadius;
    const float maxInner = float(inner.width() < inner.height() ? inner.width() : inner.height()) / 2.0f;
    const float ri = innerRadius > maxInner ? maxInner : innerRadius;
    const bool hasInner = !inner.isEmpty();
    for (int y = r.top(); y < r.bottom(); ++y) {
        uchar *p = device->scanLine(y) + r.left() * px.bytes;
        for (int x = r.left(); x < r.right(); ++x, p += px.bytes) {
            uint32_t cov = roundedCoverage(outer, ro, x, y);
            if (cov != 0 && hasInner) {
                const uint32_t in = roundedCoverage(inner, ri, x, y);
                cov = in >= cov ? 0 : cov - in;
            }
            if (!antialias)
                cov = cov >= 128 ? 255 : 0;
            if (cov == 0)
                continue;
            px.blend(p, cov == 255 ? c : byteMul(c, cov), blendMode);
        }
    }
}

void blendTransformed(DrawingDevice *device, const Transform &transform, const RectF &destinationRect,
                      const Texture &source, const RectF &sourceRect, const Rect &clipRect, int sourceOpacity,
                      bool alphaMap, Rgba32 color, DrawingEngine::BlendMode blendMode, bool smooth) {
    if (!isDrawable(device->format()) || source.isNull() || destinationRect.isEmpty() || sourceRect.isEmpty())
        return;
    bool invertible = false;
    const Transform inverse = transform.inverted(&invertible);
    if (!invertible)
        return;
    const Rect bounds =
        transform.mapRect(destinationRect).toAlignedRect().intersected(clipRect).intersected(deviceRect(device));
    if (bounds.isEmpty())
        return;
    const uint32_t opacity = opacityToByte(sourceOpacity);
    const PixelAccess px = accessFor(device->format());
    const Argb c = color.premultiplied();
    const float sx = sourceRect.width() / destinationRect.width();
    const float sy = sourceRect.height() / destinationRect.height();
    const Rect texBounds = sourceRect.toAlignedRect().intersected(Rect(Point(0, 0), source.size()));
    if (texBounds.isEmpty())
        return;
    for (int y = bounds.top(); y < bounds.bottom(); ++y) {
        uchar *p = device->scanLine(y) + bounds.left() * px.bytes;
        for (int x = bounds.left(); x < bounds.right(); ++x, p += px.bytes) {
            const PointF item = inverse.map(PointF(float(x) + 0.5f, float(y) + 0.5f));
            if (item.x() < destinationRect.left() || item.x() >= destinationRect.right() ||
                item.y() < destinationRect.top() || item.y() >= destinationRect.bottom())
                continue;
            const float u = sourceRect.x() + (item.x() - destinationRect.x()) * sx;
            const float v = sourceRect.y() + (item.y() - destinationRect.y()) * sy;
            Argb s;
            if (smooth) {
                s = sampleBilinear(source, texBounds, u, v);
            } else {
                int tx = int(u), ty = int(v);
                tx = tx < texBounds.left() ? texBounds.left() : (tx >= texBounds.right() ? texBounds.right() - 1 : tx);
                ty = ty < texBounds.top() ? texBounds.top() : (ty >= texBounds.bottom() ? texBounds.bottom() - 1 : ty);
                s = texel(source, tx, ty);
            }
            if (alphaMap)
                s = byteMul(c, s >> 24);
            if (opacity != 255)
                s = byteMul(s, opacity);
            px.blend(p, s, blendMode);
        }
    }
}

} // namespace Software
} // namespace Private
} // namespace Qul
