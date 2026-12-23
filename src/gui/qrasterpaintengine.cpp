// MIT License - see LICENSE
#include "qrasterpaintengine_p.h"

#include "qimageformat_p.h"
#include "qrasterizer_p.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdint>

namespace {

uint *asPixels(uchar *p) { return reinterpret_cast<uint *>(p); }
const uint *asPixels(const uchar *p) { return reinterpret_cast<const uint *>(p); }

using QtImageFormat::fromPremultiplied;
using QtImageFormat::toPremultiplied;

QRgb scaleChannels(QRgb p, int factor255) {
    if (factor255 >= 255)
        return p;
    auto mul = [factor255](int c) { return (c * factor255 + 127) / 255; };
    return qRgba(mul(qRed(p)), mul(qGreen(p)), mul(qBlue(p)), mul(qAlpha(p)));
}

void subtractRect(const QRect &p, const QRect &o, std::vector<QRect> &out) {
    if (!p.intersects(o)) {
        out.push_back(p);
        return;
    }
    const QRect i = p.intersected(o);
    if (p.top() < i.top())
        out.emplace_back(p.left(), p.top(), p.width(), i.top() - p.top());
    if (i.bottom() < p.bottom())
        out.emplace_back(p.left(), i.bottom() + 1, p.width(), p.bottom() - i.bottom());
    if (p.left() < i.left())
        out.emplace_back(p.left(), i.top(), i.left() - p.left(), i.height());
    if (i.right() < p.right())
        out.emplace_back(i.right() + 1, i.top(), p.right() - i.right(), i.height());
}

// Splits overlapping rectangles into disjoint ones so that translucent fills do not blend twice.
std::vector<QRect> makeDisjoint(const std::vector<QRect> &in) {
    std::vector<QRect> out;
    for (const QRect &r : in) {
        std::vector<QRect> pieces{r};
        for (const QRect &o : out) {
            std::vector<QRect> next;
            for (const QRect &p : pieces)
                subtractRect(p, o, next);
            pieces.swap(next);
        }
        out.insert(out.end(), pieces.begin(), pieces.end());
    }
    return out;
}

} // namespace

QRasterPaintEngine::~QRasterPaintEngine() = default;

bool QRasterPaintEngine::begin(QPaintDevice *device) {
    auto *image = dynamic_cast<QImage *>(device);
    if (!image || image->isNull() || isActive())
        return false;
    image->detach();
    m_image = image;
    setPaintDevice(device);
    m_state = QPaintEngineState();
    m_clip.assign(1, image->rect());
    m_masked = false;
    m_maskId = 0;
    setActive(true);
    return true;
}

bool QRasterPaintEngine::end() {
    m_image = nullptr;
    setPaintDevice(nullptr);
    setActive(false);
    return true;
}

void QRasterPaintEngine::updateState(const QPaintEngineState &state) {
    m_state = state;
    const QRect bounds = m_image->rect();
    if (!state.hasClipping()) {
        m_clip.assign(1, bounds);
        m_masked = false;
        return;
    }
    m_clip = makeDisjoint(state.clipRegion().intersected(bounds).rects());
    updateClipMask(state);
}

namespace {

// Whether `polygons` is one rectangle with its edges along the axes (four corners, possibly closed by a fifth),
// and if so its left, top, right and bottom. Either fill rule fills it the same way.
bool axisAlignedRect(const QtRasterPrivate::Polygons &polygons, double *x0, double *y0, double *x1, double *y1) {
    if (polygons.ends.size() != 1)
        return false;
    std::size_t n = polygons.ends.front();
    if (n == 5 && polygons.points[4].x == polygons.points[0].x && polygons.points[4].y == polygons.points[0].y)
        n = 4;
    if (n != 4)
        return false;
    const QtRasterPrivate::Pt *p = polygons.points.data();
    for (std::size_t i = 0; i < 4; ++i) {
        const QtRasterPrivate::Pt &a = p[i], &b = p[(i + 1) % 4];
        // Each side runs along one axis, and the sides turn: horizontal, vertical, horizontal, vertical.
        const bool horizontal = a.y == b.y && a.x != b.x;
        const bool vertical = a.x == b.x && a.y != b.y;
        if (!(horizontal || vertical) || horizontal == (p[(i + 1) % 4].y == p[(i + 2) % 4].y))
            return false;
    }
    *x0 = std::min({p[0].x, p[1].x, p[2].x});
    *x1 = std::max({p[0].x, p[1].x, p[2].x});
    *y0 = std::min({p[0].y, p[1].y, p[2].y});
    *y1 = std::max({p[0].y, p[1].y, p[2].y});
    return true;
}

// How much of the pixel `pixel` (one unit wide) lies between `a` and `b`.
double pixelOverlap(int pixel, double a, double b) {
    return std::max(0.0, std::min<double>(pixel + 1, b) - std::max<double>(pixel, a));
}

// The coverage of the pixel by the span from `a` to `b`: the overlap, or else whether the centre lies within it, the
// start excluded and the end included, as Qt strokes aliased.
double pixelCoverage(int pixel, double a, double b, bool antialias) {
    if (antialias)
        return pixelOverlap(pixel, a, b);
    return a < pixel + 0.5 && pixel + 0.5 <= b ? 1.0 : 0.0;
}

} // namespace

void QRasterPaintEngine::updateClipMask(const QPaintEngineState &state) {
    if (state.m_clipPaths.isEmpty()) {
        m_masked = false;
        return;
    }
    QRect bounds;
    for (const QRect &c : m_clip)
        bounds = bounds.united(c);
    // The same paths over pixels that the mask already covers: the mask made for them still holds. The clip
    // region often narrows for a moment and comes back (drawText() clips to its rectangle and restores): a
    // table of text under a rounded clip path made its whole mask again for every cell.
    if (m_masked && state.m_clipPathsId == m_maskId && m_maskRect.contains(bounds))
        return;
    m_masked = true;
    m_maskId = state.m_clipPathsId;
    m_maskRect = bounds;
    m_mask.assign(static_cast<std::size_t>(bounds.width()) * static_cast<std::size_t>(bounds.height()), 255);
    if (bounds.isEmpty())
        return;
    // Each path is filled as white on a surface over the bounds; its alpha is how much of each pixel it covers. Where
    // there are several, a pixel is inside all of them.
    bool whole = true; // no path has cut the mask yet
    for (const QPaintEngineState::ClipPath &clip : state.m_clipPaths) {
        QtRasterPrivate::PathGeometry geometry;
        if (!QtRasterPrivate::pathGeometry(clip.path, QTransform::fromTranslate(-bounds.x(), -bounds.y()), true,
                                           QPen(Qt::NoPen), false, &geometry)) {
            std::fill(m_mask.begin(), m_mask.end(), uchar(0)); // an empty path clips everything
            return;
        }
        // A rectangle along the axes (setClipRect() under a scale: a video or an item of a fitted view, set again
        // for every frame) covers a pixel by its column times its row; no fill is needed to find that.
        double cx0 = 0.0, cy0 = 0.0, cx1 = 0.0, cy1 = 0.0;
        if (axisAlignedRect(geometry.fill, &cx0, &cy0, &cx1, &cy1)) {
            // The coverage of each column in a fully covered row, which is most rows: while the mask is still
            // whole (the first path, the usual one) such a row is that line, copied.
            std::vector<uchar> line(static_cast<std::size_t>(bounds.width()));
            for (int x = 0; x < bounds.width(); ++x) {
                unsigned c = static_cast<unsigned>(std::lround(pixelOverlap(x, cx0, cx1) * 255.0));
                if (!clip.antialias)
                    c = c >= 128u ? 255u : 0u;
                line[static_cast<std::size_t>(x)] = static_cast<uchar>(c);
            }
            for (int y = 0; y < bounds.height(); ++y) {
                const unsigned row = static_cast<unsigned>(std::lround(pixelOverlap(y, cy0, cy1) * 255.0));
                uchar *mask = m_mask.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(bounds.width());
                if (whole && row == 255u) {
                    std::memcpy(mask, line.data(), line.size());
                    continue;
                }
                for (int x = 0; x < bounds.width(); ++x) {
                    unsigned c = static_cast<unsigned>(
                        std::lround(pixelOverlap(x, cx0, cx1) * pixelOverlap(y, cy0, cy1) * 255.0));
                    if (!clip.antialias)
                        c = c >= 128u ? 255u : 0u;
                    mask[x] = static_cast<uchar>((mask[x] * c + 127u) / 255u);
                }
            }
            whole = false;
            continue;
        }
        QtRasterPrivate::Surface coverage(bounds.width(), bounds.height());
        QtRasterPrivate::Shader white;
        white.color = 0xffffffffu;
        coverage.fill(geometry.fill,
                      geometry.evenOdd ? QtRasterPrivate::FillRule::EvenOdd : QtRasterPrivate::FillRule::NonZero,
                      white);
        for (std::size_t i = 0; i < m_mask.size(); ++i) {
            unsigned c = coverage.pixels[i] >> 24u;
            if (!clip.antialias)
                c = c >= 128u ? 255u : 0u;
            m_mask[i] = static_cast<uchar>((m_mask[i] * c + 127u) / 255u);
        }
        whole = false;
    }
}

QRgb QRasterPaintEngine::premultiplied(const QColor &color) const {
    const int a = qRound(color.alpha() * m_state.opacity());
    return qPremultiply(qRgba(color.red(), color.green(), color.blue(), std::clamp(a, 0, 255)));
}

void QRasterPaintEngine::blend(uint *dst, QRgb src, int coverage) const {
    const QImage::Format f = m_image->format();
    const QPainter::CompositionMode mode = m_state.compositionMode();
    if (mode != QPainter::CompositionMode_SourceOver) {
        compose(dst, src, coverage);
        return;
    }
    if (coverage < 255)
        src = scaleChannels(src, coverage);
    const uint sa = static_cast<uint>(qAlpha(src));
    if (sa == 255u) {
        *dst = fromPremultiplied(src, f);
        return;
    }
    if (sa == 0u)
        return;
    const QRgb d = toPremultiplied(*dst, f);
    const int ia = static_cast<int>(255u - sa);
    auto mix = [ia](int s, int dc) { return std::min(255, s + (dc * ia + 127) / 255); };
    const QRgb out = qRgba(mix(qRed(src), qRed(d)), mix(qGreen(src), qGreen(d)), mix(qBlue(src), qBlue(d)),
                           mix(qAlpha(src), qAlpha(d)));
    *dst = fromPremultiplied(out, f);
}

// The other Porter-Duff operators, and Plus: of premultiplied pixels, the result is a part of the source and a part of
// the destination, each part set by the mode from the other's alpha. Where a shape covers a pixel only in part, that
// part of the pixel gets the result and the rest keeps what it had.
void QRasterPaintEngine::compose(uint *dst, QRgb src, int coverage) const {
    const QImage::Format f = m_image->format();
    const QPainter::CompositionMode mode = m_state.compositionMode();
    const QRgb d = toPremultiplied(*dst, f);
    const int sa = qAlpha(src), da = qAlpha(d);
    int ofSource = 0, ofDestination = 0; // from 0 to 255
    switch (mode) {
    case QPainter::CompositionMode_SourceOver:
        ofSource = 255;
        ofDestination = 255 - sa;
        break;
    case QPainter::CompositionMode_DestinationOver:
        ofSource = 255 - da;
        ofDestination = 255;
        break;
    case QPainter::CompositionMode_Clear:
        break;
    case QPainter::CompositionMode_Source:
        ofSource = 255;
        break;
    case QPainter::CompositionMode_Destination:
        ofDestination = 255;
        break;
    case QPainter::CompositionMode_SourceIn:
        ofSource = da;
        break;
    case QPainter::CompositionMode_DestinationIn:
        ofDestination = sa;
        break;
    case QPainter::CompositionMode_SourceOut:
        ofSource = 255 - da;
        break;
    case QPainter::CompositionMode_DestinationOut:
        ofDestination = 255 - sa;
        break;
    case QPainter::CompositionMode_SourceAtop:
        ofSource = da;
        ofDestination = 255 - sa;
        break;
    case QPainter::CompositionMode_DestinationAtop:
        ofSource = 255 - da;
        ofDestination = sa;
        break;
    case QPainter::CompositionMode_Xor:
        ofSource = 255 - da;
        ofDestination = 255 - sa;
        break;
    case QPainter::CompositionMode_Plus:
        ofSource = ofDestination = 255;
        break;
    }
    const auto channel = [=](int s, int dc) {
        const int result = std::min(255, (s * ofSource + dc * ofDestination + 127) / 255);
        return coverage >= 255 ? result : (result * coverage + dc * (255 - coverage) + 127) / 255;
    };
    QRgb out = qRgba(channel(qRed(src), qRed(d)), channel(qGreen(src), qGreen(d)), channel(qBlue(src), qBlue(d)),
                     channel(sa, da));
    if (QtImageFormat::isOpaque(f))
        out |= 0xff000000u;
    *dst = fromPremultiplied(out, f);
}

void QRasterPaintEngine::fillRect(const QRect &rect, QRgb premult) {
    if (!m_image || rect.isEmpty())
        return;
    const bool plain = m_state.compositionMode() == QPainter::CompositionMode_Source ||
                       (m_state.compositionMode() == QPainter::CompositionMode_SourceOver && qAlpha(premult) == 255);
    const QRgb solid = fromPremultiplied(premult, m_image->format());
    for (const QRect &clip : m_clip) {
        const QRect r = rect.normalized().intersected(clip);
        if (r.isEmpty())
            continue;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            uint *line = asPixels(m_image->scanLine(y)) + r.left();
            if (m_masked) {
                for (int x = 0; x < r.width(); ++x)
                    if (const int c = clipped(r.left() + x, y, 255); c != 0)
                        blend(line + x, premult, c);
            } else if (plain) {
                std::fill(line, line + r.width(), solid);
            } else {
                for (int x = 0; x < r.width(); ++x)
                    blend(line + x, premult);
            }
        }
    }
}

void QRasterPaintEngine::fillSpan(int y, int x0, int x1, QRgb premult) {
    if (x1 > x0)
        fillRect(QRect(x0, y, x1 - x0, 1), premult);
}

namespace {

void squareAt(int cx, int cy, int width, const QtRasterPrivate::RectSink &sink, bool pen) {
    const int half = (width - 1) / 2;
    sink(QRect(cx - half, cy - half, width, width), pen);
}

void outlineRect(const QRect &rect, int width, const QtRasterPrivate::RectSink &sink) {
    const int half = (width - 1) / 2;
    const QRect outer(rect.x() - half, rect.y() - half, rect.width() + width, rect.height() + width);
    if (outer.width() <= 2 * width || outer.height() <= 2 * width) {
        sink(outer, true);
        return;
    }
    sink(QRect(outer.x(), outer.y(), outer.width(), width), true);
    sink(QRect(outer.x(), outer.bottom() - width + 1, outer.width(), width), true);
    sink(QRect(outer.x(), outer.y() + width, width, outer.height() - 2 * width), true);
    sink(QRect(outer.right() - width + 1, outer.y() + width, width, outer.height() - 2 * width), true);
}

} // namespace

void QtRasterPrivate::rectsOfRects(const QRect *rects, int rectCount, const QPen &pen, bool fill,
                                   const RectSink &sink) {
    const bool stroke = pen.style() != Qt::NoPen;
    const int pw = std::max(1, pen.width());
    for (int i = 0; i < rectCount; ++i) {
        const QRect r = rects[i].normalized();
        if (fill) {
            QRect fillArea = r;
            if (stroke)
                fillArea = QRect(r.x() - (pw - 1) / 2 + pw, r.y() - (pw - 1) / 2 + pw, r.width() + pw - 2 * pw,
                                 r.height() + pw - 2 * pw);
            sink(fillArea, false);
        }
        if (stroke)
            outlineRect(r, pw, sink);
    }
}

void QtRasterPrivate::rectsOfLines(const QLine *lines, int lineCount, const QPen &pen, const RectSink &sink) {
    if (pen.style() == Qt::NoPen)
        return;
    const int pw = std::max(1, pen.width());
    const int half = (pw - 1) / 2;
    for (int i = 0; i < lineCount; ++i) {
        int x0 = lines[i].x1(), y0 = lines[i].y1();
        const int x1 = lines[i].x2(), y1 = lines[i].y2();
        if (y0 == y1) {
            sink(QRect(std::min(x0, x1) - half, y0 - half, std::abs(x1 - x0) + pw, pw), true);
            continue;
        }
        if (x0 == x1) {
            sink(QRect(x0 - half, std::min(y0, y1) - half, pw, std::abs(y1 - y0) + pw), true);
            continue;
        }
        const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
        const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (;;) {
            squareAt(x0, y0, pw, sink, true);
            if (x0 == x1 && y0 == y1)
                break;
            const int e2 = 2 * err;
            if (e2 >= dy) {
                err += dy;
                x0 += sx;
            }
            if (e2 <= dx) {
                err += dx;
                y0 += sy;
            }
        }
    }
}

void QtRasterPrivate::rectsOfPoints(const QPoint *points, int pointCount, const QPen &pen, const RectSink &sink) {
    if (pen.style() == Qt::NoPen)
        return;
    for (int i = 0; i < pointCount; ++i)
        squareAt(points[i].x(), points[i].y(), std::max(1, pen.width()), sink, true);
}

void QtRasterPrivate::rectsOfEllipse(const QRect &rectIn, const QPen &pen, bool fill, const RectSink &sink) {
    const QRect rect = rectIn.normalized();
    if (rect.isEmpty())
        return;
    const bool stroke = pen.style() != Qt::NoPen;
    if (!stroke && !fill)
        return;
    const int pw = std::max(1, pen.width());
    const double cx = rect.x() + rect.width() / 2.0;
    const double cy = rect.y() + rect.height() / 2.0;
    const double rx = rect.width() / 2.0;
    const double ry = rect.height() / 2.0;
    const double irx = stroke ? rx - pw : rx;
    const double iry = stroke ? ry - pw : ry;
    const auto span = [&sink](int y, int x0, int x1, bool withPen) {
        if (x1 > x0)
            sink(QRect(x0, y, x1 - x0, 1), withPen);
    };
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        const double dy = y + 0.5 - cy;
        const double t = 1.0 - (dy * dy) / (ry * ry);
        if (t <= 0.0)
            continue;
        const double hx = rx * std::sqrt(t);
        const int oL = qRound(cx - hx), oR = qRound(cx + hx);
        int iL = 0, iR = 0;
        bool hasInner = false;
        if (irx > 0.0 && iry > 0.0) {
            const double ti = 1.0 - (dy * dy) / (iry * iry);
            if (ti > 0.0) {
                const double hi = irx * std::sqrt(ti);
                iL = qRound(cx - hi);
                iR = qRound(cx + hi);
                hasInner = iR > iL;
            }
        }
        if (stroke) {
            if (hasInner) {
                span(y, oL, iL, true);
                span(y, iR, oR, true);
                if (fill)
                    span(y, iL, iR, false);
            } else {
                span(y, oL, oR, true);
            }
        } else {
            span(y, oL, oR, false);
        }
    }
}

void QRasterPaintEngine::drawRects(const QRect *rects, int rectCount) {
    const QRgb penColor = premultiplied(m_state.pen().color());
    const QRgb brushColor = premultiplied(m_state.brush().color());
    QtRasterPrivate::rectsOfRects(rects, rectCount, m_state.pen(), m_state.brush().style() != Qt::NoBrush,
                                  [&](const QRect &r, bool pen) { fillRect(r, pen ? penColor : brushColor); });
}

void QRasterPaintEngine::drawLines(const QLine *lines, int lineCount) {
    const QRgb color = premultiplied(m_state.pen().color());
    QtRasterPrivate::rectsOfLines(lines, lineCount, m_state.pen(), [&](const QRect &r, bool) { fillRect(r, color); });
}

void QRasterPaintEngine::drawPoints(const QPoint *points, int pointCount) {
    const QRgb color = premultiplied(m_state.pen().color());
    QtRasterPrivate::rectsOfPoints(points, pointCount, m_state.pen(),
                                   [&](const QRect &r, bool) { fillRect(r, color); });
}

void QRasterPaintEngine::drawEllipse(const QRect &rect) {
    const QRgb penColor = premultiplied(m_state.pen().color());
    const QRgb brushColor = premultiplied(m_state.brush().color());
    QtRasterPrivate::rectsOfEllipse(rect, m_state.pen(), m_state.brush().style() != Qt::NoBrush,
                                    [&](const QRect &r, bool pen) { fillRect(r, pen ? penColor : brushColor); });
}

void QRasterPaintEngine::drawImage(const QRect &rect, const QImage &image, const QRect &sourceRect) {
    if (image.isNull())
        return;
    const QRect sr = sourceRect.isNull() ? image.rect() : sourceRect.normalized().intersected(image.rect());
    if (sr.isEmpty())
        return;
    const QRect target = rect.isNull() ? QRect(rect.topLeft(), sr.size()) : rect.normalized();
    if (target.isEmpty())
        return;
    const int opacity = std::clamp(qRound(m_state.opacity() * 255.0), 0, 255);
    const QImage::Format srcFormat = image.format();
    const bool opaqueFast = opacity == 255 && srcFormat != QImage::Format_ARGB32;
    const bool over = m_state.compositionMode() == QPainter::CompositionMode_SourceOver;
    const QImage::Format dstFormat = m_image->format();
    // The usual case, an opaque picture onto a 32-bit device (a map tile, a buffer onto the window): the pixels are
    // stored as they are read, with no conversion of the format and no call for each one.
    const bool plainSource = srcFormat == QImage::Format_ARGB32_Premultiplied || srcFormat == QImage::Format_RGB32 ||
                             srcFormat == QImage::Format_ARGB32;
    const bool plainDevice = dstFormat == QImage::Format_ARGB32_Premultiplied || dstFormat == QImage::Format_RGB32;
    const bool plain = plainSource && plainDevice && over && opacity == 255 && !m_masked;
    const uint opaqueBits = srcFormat == QImage::Format_RGB32 ? 0xff000000u : 0u;
    std::vector<int> columns; // the column of the image for each pixel of a row: the same for every row
    for (const QRect &clip : m_clip) {
        const QRect r = target.intersected(clip);
        if (r.isEmpty())
            continue;
        columns.resize(static_cast<std::size_t>(r.width()));
        for (int x = r.left(); x <= r.right(); ++x)
            columns[static_cast<std::size_t>(x - r.left())] =
                static_cast<int>(sr.left() + static_cast<qint64>(x - target.left()) * sr.width() / target.width());
        for (int y = r.top(); y <= r.bottom(); ++y) {
            const qint64 sy = sr.top() + static_cast<qint64>(y - target.top()) * sr.height() / target.height();
            const uint *srcLine = asPixels(image.constScanLine(static_cast<int>(sy)));
            uint *dstLine = asPixels(m_image->scanLine(y));
            // The mask of the clip paths along this row, to index with x.
            const uchar *maskLine = m_masked ? m_mask.data() + static_cast<std::size_t>(y - m_maskRect.top()) *
                                                                   static_cast<std::size_t>(m_maskRect.width())
                                             : nullptr;
            const int maskLeft = m_maskRect.left();
            if (plain) {
                const int *column = columns.data();
                for (int x = r.left(); x <= r.right(); ++x, ++column) {
                    const QRgb p = srcLine[*column] | opaqueBits;
                    const uint alpha = p >> 24;
                    if (alpha == 255u)
                        dstLine[x] = p; // premultiplied or not, an opaque pixel is stored the same
                    else if (alpha != 0u)
                        blend(dstLine + x, srcFormat == QImage::Format_ARGB32 ? qPremultiply(p) : p, 255);
                }
                continue;
            }
            for (int x = r.left(); x <= r.right(); ++x) {
                QRgb p = toPremultiplied(srcLine[columns[static_cast<std::size_t>(x - r.left())]], srcFormat);
                if (!opaqueFast)
                    p = scaleChannels(p, opacity);
                const int c = maskLine ? maskLine[x - maskLeft] : 255;
                if (c == 0)
                    continue;
                // An opaque pixel that is not clipped replaces what is there (a frame of video): no blending.
                if (over && c == 255 && qAlpha(p) == 255)
                    dstLine[x] = fromPremultiplied(p, dstFormat);
                else
                    blend(dstLine + x, p, c);
            }
        }
    }
}

namespace {

// Bilinear interpolation of four premultiplied pixels, with the weights fx and fy (0 to 256) of the right and lower
// pixels.
QRgb bilinear(QRgb tl, QRgb tr, QRgb bl, QRgb br, int fx, int fy) {
    auto lerp = [](int a, int b, int f) { return a + (((b - a) * f) >> 8); };
    auto channel = [&](int shift) {
        const int top = lerp(static_cast<int>((tl >> shift) & 0xffu), static_cast<int>((tr >> shift) & 0xffu), fx);
        const int bottom = lerp(static_cast<int>((bl >> shift) & 0xffu), static_cast<int>((br >> shift) & 0xffu), fx);
        return static_cast<uint>(std::clamp(lerp(top, bottom, fy), 0, 255)) << shift;
    };
    return channel(24) | channel(16) | channel(8) | channel(0);
}

} // namespace

// Maps each device pixel back through the transformation into the image. The edge of the image is antialiased
// with four samples per pixel when the painter antialiases; the pixels are the nearest one, or a bilinear mix of
// four with SmoothPixmapTransform.
void QRasterPaintEngine::drawTransformedImage(const QRectF &rect, const QImage &image, const QRectF &sourceRect) {
    if (!m_image || image.isNull())
        return;
    const QRectF sr = sourceRect.normalized().intersected(QRectF(image.rect()));
    const QRectF target = rect.normalized();
    if (sr.isEmpty() || target.isEmpty())
        return;
    const QTransform &toDevice = m_state.transform();
    bool invertible = false;
    const QTransform toUser = toDevice.inverted(&invertible);
    if (!invertible)
        return;
    const QRect bounds = toDevice.mapRect(target).toAlignedRect();
    // The mirrored axes of the target rectangle, which normalized() undid.
    const double scaleX = sr.width() / target.width() * (rect.width() < 0 ? -1.0 : 1.0);
    const double scaleY = sr.height() / target.height() * (rect.height() < 0 ? -1.0 : 1.0);
    const double originX = rect.width() < 0 ? target.right() : target.left();
    const double originY = rect.height() < 0 ? target.bottom() : target.top();
    const int opacity = std::clamp(qRound(m_state.opacity() * 255.0), 0, 255);
    const bool smooth = m_state.renderHints() & QPainter::SmoothPixmapTransform;
    const bool antialias = m_state.renderHints() & QPainter::Antialiasing;
    const QImage::Format srcFormat = image.format();
    const int left = static_cast<int>(std::floor(sr.left())), top = static_cast<int>(std::floor(sr.top()));
    const int right = std::max(left, static_cast<int>(std::ceil(sr.right())) - 1);
    const int bottom = std::max(top, static_cast<int>(std::ceil(sr.bottom())) - 1);
    // The pixels are read straight from the image's memory: scanLine() for each one costs a call.
    const uchar *const bits = image.constBits();
    const qsizetype stride = image.bytesPerLine();
    auto stored = [&](int x, int y) { return asPixels(bits + static_cast<qsizetype>(y) * stride)[x]; };
    auto pixelAt = [&](int x, int y) {
        x = std::clamp(x, left, right);
        y = std::clamp(y, top, bottom);
        return toPremultiplied(stored(x, y), srcFormat);
    };
    // The position in the image of the device point (x, y).
    auto toImage = [&](double x, double y) {
        const QPointF user = toUser.map(QPointF(x, y));
        return QPointF((user.x() - originX) * scaleX + sr.left(), (user.y() - originY) * scaleY + sr.top());
    };
    auto inside = [&](const QPointF &p) {
        return p.x() >= sr.left() && p.x() < sr.right() && p.y() >= sr.top() && p.y() < sr.bottom();
    };
    auto sample = [&](const QPointF &center) {
        if (!smooth)
            return pixelAt(static_cast<int>(std::floor(center.x())), static_cast<int>(std::floor(center.y())));
        const double u = center.x() - 0.5, v = center.y() - 0.5;
        const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
        const int fx = static_cast<int>((u - ix) * 256.0), fy = static_cast<int>((v - iy) * 256.0);
        return bilinear(pixelAt(ix, iy), pixelAt(ix + 1, iy), pixelAt(ix, iy + 1), pixelAt(ix + 1, iy + 1), fx, fy);
    };
    // A pixel that may lie on the edge of the image, or outside it: each sample is tested.
    auto edgePixel = [&](int x, int y, uint *dstLine) {
        const QPointF center = toImage(x + 0.5, y + 0.5);
        int coverage = 255;
        if (antialias) {
            int samples = 0;
            for (const double dy : {0.25, 0.75}) {
                for (const double dx : {0.25, 0.75})
                    samples += inside(toImage(x + dx, y + dy)) ? 1 : 0;
            }
            if (samples == 0)
                return;
            coverage = samples * 255 / 4;
        } else if (!inside(center)) {
            return;
        }
        if (coverage = clipped(x, y, coverage); coverage != 0)
            blend(dstLine + x, scaleChannels(sample(center), opacity), coverage);
    };

    // Without perspective the position in the image is linear in x and y, so along a row of the device the image
    // is entered and left once: the pixels in between are all inside, and need no test and no matrix product.
    // Only the few pixels round the two crossings are drawn as edge pixels. This is most of a rotated picture
    // (a map turned to the heading), which is drawn again on every frame of a drag.
    const bool affine = toUser.isAffine();
    const double dudx = toUser.m11() * scaleX, dudy = toUser.m21() * scaleX;
    const double dvdx = toUser.m12() * scaleY, dvdy = toUser.m22() * scaleY;
    const double u00 = (toUser.dx() - originX) * scaleX + sr.left();
    const double v00 = (toUser.dy() - originY) * scaleY + sr.top();
    // Narrows [lo, hi] to the x where min <= at0 + step * x <= max. Returns false if there is none.
    auto narrow = [](double at0, double step, double min, double max, double *lo, double *hi) {
        if (step == 0.0)
            return at0 >= min && at0 <= max;
        double a = (min - at0) / step, b = (max - at0) / step;
        if (a > b)
            std::swap(a, b);
        *lo = std::max(*lo, a);
        *hi = std::min(*hi, b);
        return *lo <= *hi;
    };
    const bool sourceOver = m_state.compositionMode() == QPainter::CompositionMode_SourceOver;
    const QImage::Format dstFormat = m_image->format();
    // The sample points of a pixel: the rows and the first and last column offsets.
    const double rowsAA[] = {0.25, 0.75}, rowsCenter[] = {0.5};
    const double *const rows = antialias ? rowsAA : rowsCenter;
    const int rowCount = antialias ? 2 : 1;
    const double firstOffset = antialias ? 0.25 : 0.5, lastOffset = antialias ? 0.75 : 0.5;

    for (const QRect &clip : m_clip) {
        const QRect r = bounds.intersected(clip);
        if (r.isEmpty())
            continue;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            uint *dstLine = asPixels(m_image->scanLine(y));
            if (!affine) {
                for (int x = r.left(); x <= r.right(); ++x)
                    edgePixel(x, y, dstLine);
                continue;
            }
            // Where the sample rows of this row of pixels cross the image: `any` holds every x that some row has
            // inside, `all` the x that every row has inside.
            const double far = 1e18;
            double anyLo = far, anyHi = -far, allLo = -far, allHi = far;
            bool every = true;
            for (int i = 0; i < rowCount; ++i) {
                const double sy = y + rows[i];
                double lo = -far, hi = far;
                if (narrow(u00 + dudy * sy, dudx, sr.left(), sr.right(), &lo, &hi) &&
                    narrow(v00 + dvdy * sy, dvdx, sr.top(), sr.bottom(), &lo, &hi)) {
                    anyLo = std::min(anyLo, lo);
                    anyHi = std::max(anyHi, hi);
                    allLo = std::max(allLo, lo);
                    allHi = std::min(allHi, hi);
                } else {
                    every = false;
                }
            }
            if (anyLo > anyHi)
                continue; // no row touches the image
            // As pixels, each range a pixel wider or narrower than computed, so that rounding cannot put an edge
            // pixel among the inner ones or leave one out.
            const double minX = r.left() - 2.0, maxX = r.right() + 2.0;
            const int touchLo = std::max(r.left(), static_cast<int>(std::floor(std::clamp(anyLo - lastOffset, minX, maxX))) - 1);
            const int touchHi = std::min(r.right(), static_cast<int>(std::ceil(std::clamp(anyHi - firstOffset, minX, maxX))) + 1);
            int innerLo = touchHi + 1, innerHi = touchHi; // empty
            if (every && allLo <= allHi) {
                innerLo = std::max(touchLo, static_cast<int>(std::ceil(std::clamp(allLo - firstOffset, minX, maxX))) + 1);
                innerHi = std::min(touchHi, static_cast<int>(std::floor(std::clamp(allHi - lastOffset, minX, maxX))) - 1);
                if (innerLo > innerHi) {
                    innerLo = touchHi + 1;
                    innerHi = touchHi;
                }
            }
            for (int x = touchLo; x < innerLo; ++x)
                edgePixel(x, y, dstLine);
            const double rowU = u00 + dudy * (y + 0.5), rowV = v00 + dvdy * (y + 0.5);
            for (int x = innerLo; x <= innerHi; ++x) {
                const double u = rowU + dudx * (x + 0.5), v = rowV + dvdx * (x + 0.5);
                // Clamped as the edge pixels are: a row that runs along the far edge of the image maps onto it.
                QRgb p = smooth ? sample(QPointF(u, v)) : pixelAt(static_cast<int>(u), static_cast<int>(v));
                if (opacity != 255)
                    p = scaleChannels(p, opacity);
                // An opaque pixel that is not clipped replaces what is there: no blending.
                if (sourceOver && !m_masked && qAlpha(p) == 255) {
                    dstLine[x] = fromPremultiplied(p, dstFormat);
                } else if (const int coverage = clipped(x, y, 255); coverage != 0) {
                    blend(dstLine + x, p, coverage);
                }
            }
            for (int x = innerHi + 1; x <= touchHi; ++x)
                edgePixel(x, y, dstLine);
        }
    }
}

void QRasterPaintEngine::drawAlphaMask(const QPoint &topLeft, const uchar *mask, int width, int height,
                                       qsizetype stride) {
    if (!m_image || width <= 0 || height <= 0)
        return;
    const QRgb color = premultiplied(m_state.pen().color());
    const QRect target(topLeft, QSize(width, height));
    for (const QRect &clip : m_clip) {
        const QRect r = target.intersected(clip);
        if (r.isEmpty())
            continue;
        for (int y = r.top(); y <= r.bottom(); ++y) {
            const uchar *coverage =
                mask + static_cast<qsizetype>(y - target.top()) * stride + (r.left() - target.left());
            uint *line = asPixels(m_image->scanLine(y)) + r.left();
            for (int x = 0; x < r.width(); ++x) {
                const int c = coverage[x] != 0 ? clipped(r.left() + x, y, coverage[x]) : 0;
                if (c != 0)
                    blend(line + x, color, c);
            }
        }
    }
}

// ---- Paths ----

namespace {

namespace raster = QtRasterPrivate;

raster::Mat toMat(const QTransform &t) { return {t.m11(), t.m12(), t.m21(), t.m22(), t.dx(), t.dy()}; }

} // namespace

raster::Path QtRasterPrivate::toRasterPath(const QPainterPath &path) {
    raster::Path out;
    QPointF start;
    bool open = false;
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element e = path.elementAt(i);
        switch (e.type) {
        case QPainterPath::MoveToElement:
            out.moveTo({e.x, e.y});
            start = QPointF(e.x, e.y);
            open = true;
            break;
        case QPainterPath::LineToElement:
            // A line back to the start that ends the subpath closes it, so that its corner gets a join.
            if (open && QPointF(e.x, e.y) == start &&
                (i + 1 == path.elementCount() || path.elementAt(i + 1).type == QPainterPath::MoveToElement)) {
                out.close();
                open = false;
            } else {
                out.lineTo({e.x, e.y});
            }
            break;
        case QPainterPath::CurveToElement:
            if (i + 2 < path.elementCount()) {
                const QPainterPath::Element c2 = path.elementAt(i + 1), end = path.elementAt(i + 2);
                out.cubicTo({e.x, e.y}, {c2.x, c2.y}, {end.x, end.y});
                i += 2;
                // A curve back to the start that ends the subpath closes it, as a line does: its corner gets a join
                // and not two caps, which a square cap would push out of the shape.
                if (open && QPointF(end.x, end.y) == start &&
                    (i + 1 == path.elementCount() || path.elementAt(i + 1).type == QPainterPath::MoveToElement)) {
                    out.close();
                    open = false;
                }
            }
            break;
        case QPainterPath::CurveToDataElement:
            break;
        }
    }
    return out;
}

bool QtRasterPrivate::pathGeometry(const QPainterPath &path, const QTransform &toDevice, bool fill, const QPen &pen,
                                   bool shiftAliased, PathGeometry *out) {
    out->fill.clear();
    out->stroke.clear();
    out->evenOdd = path.fillRule() == Qt::OddEvenFill;
    if (path.isEmpty())
        return false;
    const raster::Mat m = toMat(toDevice);
    const double scale = std::max(1e-9, m.scale());
    const double tolerance = 0.2 / scale;
    const raster::Path p = toRasterPath(path);
    const std::vector<raster::Path::Contour> contours = p.flatten(tolerance);
    if (contours.empty())
        return false;
    if (fill)
        raster::fillContours(contours, m, &out->fill);
    if (pen.style() == Qt::NoPen || pen.color().alpha() == 0)
        return true;
    raster::StrokeStyle style;
    const double width = pen.widthF() > 0.0 ? pen.widthF() : 1.0;
    style.width = pen.isCosmetic() ? width / scale : width;
    style.cap = pen.capStyle() == Qt::RoundCap    ? raster::LineCap::Round
                : pen.capStyle() == Qt::SquareCap ? raster::LineCap::Square
                                                  : raster::LineCap::Butt;
    style.join = pen.joinStyle() == Qt::RoundJoin   ? raster::LineJoin::Round
                 : pen.joinStyle() == Qt::BevelJoin ? raster::LineJoin::Bevel
                                                    : raster::LineJoin::Miter;
    style.miterLimit = pen.miterLimit();
    const QList<qreal> dashes = pen.dashPattern();
    const double unit = std::max(1.0, width);
    for (const qreal d : dashes)
        style.dashes.push_back(std::max(1e-3, d) * (pen.isCosmetic() ? unit / scale : unit));
    style.dashOffset = pen.dashOffset() * (pen.isCosmetic() ? unit / scale : unit);
    raster::strokeContours(contours, style, m, tolerance, &out->stroke);
    // An aliased stroke of an odd number of device pixels is moved half a pixel, so that a line on whole coordinates
    // covers whole pixels; one of an even number does so already. Pixels filled by coverage are those covered at least
    // half, so every stroke is also moved by 1/64 of a pixel, so that an edge through the middle of a pixel takes it
    // on one side only and the stroke is as many pixels wide as the pen, wherever it lies.
    if (shiftAliased) {
        const double shift = (std::lround(style.width * scale) % 2 != 0 ? 0.5 : 0.0) + 1.0 / 64.0;
        for (raster::Pt &pt : out->stroke.points) {
            pt.x += shift;
            pt.y += shift;
        }
    }
    return true;
}

bool QtRasterPrivate::gradientShader(const QBrush &brush, const QTransform &toDevice, double opacity, Shader *shader) {
    const QGradient *gradient = brush.gradient();
    if (!gradient)
        return false;
    shader->gradient = true;
    std::vector<raster::GradientStop> stops;
    for (const QGradientStop &s : gradient->stops())
        stops.push_back({s.first, s.second.redF(), s.second.greenF(), s.second.blueF(), s.second.alphaF()});
    shader->setStops(stops, opacity);
    bool invertible = false;
    const QTransform toGradient = (brush.transform() * toDevice).inverted(&invertible);
    if (!invertible)
        return false;
    shader->toGradient = toMat(toGradient);
    shader->spread = gradient->spread() == QGradient::RepeatSpread    ? raster::Spread::Repeat
                     : gradient->spread() == QGradient::ReflectSpread ? raster::Spread::Reflect
                                                                      : raster::Spread::Pad;
    if (gradient->type() == QGradient::LinearGradient) {
        const auto *g = static_cast<const QLinearGradient *>(gradient);
        shader->p1 = {g->start().x(), g->start().y()};
        shader->p2 = {g->finalStop().x(), g->finalStop().y()};
    } else if (gradient->type() == QGradient::RadialGradient) {
        const auto *g = static_cast<const QRadialGradient *>(gradient);
        shader->radial = true;
        shader->p1 = {g->center().x(), g->center().y()};
        shader->p2 = {g->focalPoint().x(), g->focalPoint().y()};
        shader->radius = g->radius();
    } else {
        const auto *g = static_cast<const QConicalGradient *>(gradient);
        shader->conical = true;
        shader->p1 = {g->center().x(), g->center().y()};
        shader->angle = g->angle();
    }
    return true;
}

void QRasterPaintEngine::drawPath(const QPainterPath &path) {
    if (!m_image || path.isEmpty())
        return;
    const QTransform t = m_state.transform();
    raster::PathGeometry geometry;
    const bool fill = m_state.brush().style() != Qt::NoBrush;
    // Aliased, the raster engine fills the pixels whose centres are inside, which needs no shift.
    if (!raster::pathGeometry(path, t, fill, m_state.pen(), false, &geometry))
        return;
    if (fill)
        paintCoverage(&geometry.fill, geometry.evenOdd, m_state.brush(), false, t);
    if (!geometry.stroke.points.empty() && !drawThinStroke(path, t))
        paintCoverage(&geometry.stroke, false, m_state.pen().brush(), true, t);
}

bool QRasterPaintEngine::drawThinStroke(const QPainterPath &path, const QTransform &toDevice) {
    const QPen &pen = m_state.pen();
    if ((m_state.renderHints() & QPainter::Antialiasing) || pen.style() != Qt::SolidLine ||
        pen.brush().style() != Qt::SolidPattern)
        return false;
    const raster::Mat m = toMat(toDevice);
    const double scale = std::max(1e-9, m.scale());
    const double width = pen.widthF() > 0.0 ? pen.widthF() : 1.0;
    if ((pen.isCosmetic() ? width : width * scale) > 1.0 + 1e-9)
        return false;
    const QRgb color = premultiplied(pen.color());
    const auto plot = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= m_image->width() || y >= m_image->height())
            return;
        for (const QRect &c : m_clip) {
            if (c.contains(x, y)) {
                const int coverage = clipped(x, y, 255);
                if (coverage != 0)
                    blend(asPixels(m_image->scanLine(y)) + x, color, coverage);
                return;
            }
        }
    };
    // The pixels of the line from `a` to `b`, as Qt draws them. Along the axis on which the line is longer, those
    // whose middles lie within it, the start excluded and the end included; each end is moved out half a pixel if
    // `extendA` or `extendB` is set. Across it, the pixel that holds the line at the same place in each pixel along:
    // where its first end, on that axis, is in its own. Unless `withB` is set, the pixel that holds `b` is left out:
    // the next line starts with it.
    const double limit = 1e7;
    const auto segment = [&](raster::Pt a, raster::Pt b, bool extendA, bool extendB, bool withB) {
        const bool steep = std::fabs(b.y - a.y) > std::fabs(b.x - a.x);
        if (steep) {
            std::swap(a.x, a.y);
            std::swap(b.x, b.y);
        }
        a.x = std::clamp(a.x, -limit, limit);
        b.x = std::clamp(b.x, -limit, limit);
        const double skip = withB ? -limit * 2.0 : std::floor(b.x);
        if (b.x < a.x) {
            std::swap(a, b);
            std::swap(extendA, extendB);
        }
        const double slope = b.x != a.x ? (b.y - a.y) / (b.x - a.x) : 0.0;
        const double lo = a.x - (extendA ? 0.5 : 0.0), hi = b.x + (extendB ? 0.5 : 0.0);
        const double offset = a.x - std::floor(a.x);
        // The pixels i with lo < i + 0.5 <= hi, within the image.
        const double extent = steep ? m_image->height() : m_image->width();
        const double first = std::max(0.0, std::floor(lo + 0.5)), end = std::min(extent, std::floor(hi + 0.5));
        for (int u = static_cast<int>(first); u < static_cast<int>(end); ++u) {
            const double along = u;
            if (along == skip)
                continue;
            const double at = std::clamp(along + offset, a.x, b.x); // within the line, which may be a piece of a curve
            const double across = std::floor(std::clamp(a.y + (at - a.x) * slope, -limit, limit));
            const int v = static_cast<int>(across);
            if (steep)
                plot(v, u);
            else
                plot(u, v);
        }
    };
    const raster::Path p = raster::toRasterPath(path);
    for (const raster::Path::Contour &c : p.flatten(0.2 / scale)) {
        std::vector<raster::Pt> points;
        for (const raster::Pt &pt : c.points) {
            const raster::Pt d = m.map(pt);
            if (!std::isfinite(d.x) || !std::isfinite(d.y))
                return true;
            if (points.empty() || points.back().x != d.x || points.back().y != d.y)
                points.push_back(d);
        }
        if (points.empty())
            continue;
        if (c.closed && points.size() > 1 &&
            (points.front().x != points.back().x || points.front().y != points.back().y))
            points.push_back(points.front());
        if (points.size() == 1) {
            if (pen.capStyle() != Qt::FlatCap)
                plot(static_cast<int>(std::floor(std::clamp(points[0].x, -limit, limit))),
                     static_cast<int>(std::floor(std::clamp(points[0].y, -limit, limit))));
            continue;
        }
        // Where lines meet, the pixel is drawn once, by the second line. The ends of an open outline have the cap.
        const bool cap = pen.capStyle() != Qt::FlatCap;
        for (std::size_t i = 1; i < points.size(); ++i) {
            const bool start = i == 1 && !c.closed, finish = i + 1 == points.size() && !c.closed;
            segment(points[i - 1], points[i], start ? cap : true, finish ? cap : true, finish);
        }
    }
    return true;
}

void QRasterPaintEngine::paintCoverage(const void *polygonData, bool evenOdd, const QBrush &brush, bool pen,
                                       const QTransform &toDevice) {
    const auto &polygons = *static_cast<const raster::Polygons *>(polygonData);
    if (polygons.points.empty())
        return;
    // The pixels the polygons can touch, within the image and the clip.
    double x0 = polygons.points.front().x, x1 = x0, y0 = polygons.points.front().y, y1 = y0;
    for (const raster::Pt &pt : polygons.points) {
        if (!std::isfinite(pt.x) || !std::isfinite(pt.y))
            return;
        x0 = std::min(x0, pt.x);
        x1 = std::max(x1, pt.x);
        y0 = std::min(y0, pt.y);
        y1 = std::max(y1, pt.y);
    }
    QRect clipBounds;
    for (const QRect &c : m_clip)
        clipBounds = clipBounds.united(c);
    const double limit = 1e7;
    const QRect box = QRect(QPoint(static_cast<int>(std::floor(std::max(x0, -limit))),
                                   static_cast<int>(std::floor(std::max(y0, -limit)))),
                            QPoint(static_cast<int>(std::ceil(std::min(x1, limit))),
                                   static_cast<int>(std::ceil(std::min(y1, limit)))))
                          .intersected(clipBounds);
    if (box.isEmpty())
        return;

    // The color of each pixel: one color, or the gradient of the brush.
    const QGradient *gradient = pen ? nullptr : brush.gradient();
    raster::Shader shader;
    const QRgb solid = premultiplied(gradient ? QColor(Qt::black) : brush.color());
    if (gradient && !raster::gradientShader(brush, toDevice, m_state.opacity(), &shader))
        return;
    const bool antialias = m_state.renderHints() & QPainter::Antialiasing;
    // An opaque color over whole pixels replaces them: they are written as they are, not blended one by one.
    const bool plain = !gradient && !m_masked &&
                       (m_state.compositionMode() == QPainter::CompositionMode_Source ||
                        (m_state.compositionMode() == QPainter::CompositionMode_SourceOver && qAlpha(solid) == 255));
    const QRgb stored = fromPremultiplied(solid, m_image->format());

    // An axis-aligned rectangle (fillRect(), a QGraphicsRectItem, a background under a scaling view) covers a
    // pixel by the overlap of its column times that of its row, so it needs no coverage buffer: the same
    // coverage as the general fill below, found per row and column instead of accumulated over the whole box.
    double rx0 = 0.0, rx1 = 0.0, ry0 = 0.0, ry1 = 0.0;
    if (axisAlignedRect(polygons, &rx0, &ry0, &rx1, &ry1)) {
        // The coverage of each column in a fully covered row, and the run of columns that are fully covered too.
        std::vector<unsigned> columns(static_cast<std::size_t>(box.width()));
        int fullFirst = box.right() + 1, fullLast = box.left() - 1;
        for (int x = box.left(); x <= box.right(); ++x) {
            const unsigned c =
                static_cast<unsigned>(std::lround(pixelCoverage(x, rx0, rx1, antialias || !pen) * 255.0));
            columns[static_cast<std::size_t>(x - box.left())] = c;
            if (c == 255u) {
                fullFirst = std::min(fullFirst, x);
                fullLast = x;
            }
        }
        for (const QRect &clip : m_clip) {
            const QRect r = clip.intersected(box);
            for (int y = r.top(); y <= r.bottom(); ++y) {
                const unsigned row =
                    static_cast<unsigned>(std::lround(pixelCoverage(y, ry0, ry1, antialias || !pen) * 255.0));
                if (row == 0u)
                    continue;
                uint *line = asPixels(m_image->scanLine(y));
                const int runFirst = std::max(r.left(), fullFirst), runLast = std::min(r.right(), fullLast);
                const bool run = plain && row == 255u && runFirst <= runLast;
                if (run)
                    std::fill(line + runFirst, line + runLast + 1, stored);
                for (int x = r.left(); x <= r.right(); ++x) {
                    if (run && x == runFirst) {
                        x = runLast;
                        continue;
                    }
                    unsigned c = (row * columns[static_cast<std::size_t>(x - box.left())] + 127u) / 255u;
                    if (!antialias)
                        c = c >= 128u ? 255u : 0u;
                    if (c != 0u)
                        c = static_cast<unsigned>(clipped(x, y, static_cast<int>(c)));
                    if (c != 0u)
                        blend(line + x, gradient ? shader.at(x + 0.5, y + 0.5) : solid, static_cast<int>(c));
                }
            }
        }
        return;
    }

    // The coverage of each pixel of `area`, as the alpha of a white fill, blended where `area` meets `clips`.
    const auto paintArea = [&](const QRect &area, const QRect *clips, std::size_t count) {
        raster::Surface coverage(area.width(), area.height());
        raster::Polygons shifted = polygons;
        for (raster::Pt &pt : shifted.points) {
            pt.x -= area.x();
            pt.y -= area.y();
        }
        raster::Shader white;
        white.color = 0xffffffffu;
        // An aliased stroke covers a pixel if the pixel's centre is inside, as in Qt; an aliased fill covers it if it
        // covers at least half of it, which is what Qt fills.
        if (antialias || !pen)
            coverage.fill(shifted, evenOdd ? raster::FillRule::EvenOdd : raster::FillRule::NonZero, white);
        else
            coverage.fillAliased(shifted, evenOdd ? raster::FillRule::EvenOdd : raster::FillRule::NonZero, white);
        for (std::size_t i = 0; i < count; ++i) {
            const QRect r = clips[i].intersected(area);
            for (int y = r.top(); y <= r.bottom(); ++y) {
                uint *line = asPixels(m_image->scanLine(y));
                const std::uint32_t *cov = coverage.pixels.data() + static_cast<std::size_t>(y - area.y()) *
                                                                        static_cast<std::size_t>(area.width());
                for (int x = r.left(); x <= r.right(); ++x) {
                    unsigned c = cov[x - area.x()] >> 24u;
                    if (!antialias)
                        c = c >= 128u ? 255u : 0u;
                    if (c == 0u)
                        continue;
                    // The inside of an opaque shape (most of a rounded rectangle) replaces the pixels.
                    if (c == 255u && plain) {
                        line[x] = stored;
                        continue;
                    }
                    c = static_cast<unsigned>(clipped(x, y, static_cast<int>(c)));
                    if (c != 0u)
                        blend(line + x, gradient ? shader.at(x + 0.5, y + 0.5) : solid, static_cast<int>(c));
                }
            }
        }
    };
    // A clip of a few rectangles (the parts of a window that changed) is filled one rectangle at a time: two
    // small ones far apart would otherwise cost the whole box between them, for every shape painted. A clip of
    // many rectangles shares one coverage over their bounds, so that the edges are not walked for each.
    const std::size_t separately = 8;
    if (m_clip.size() <= separately) {
        for (const QRect &clip : m_clip) {
            if (const QRect area = clip.intersected(box); !area.isEmpty())
                paintArea(area, &clip, 1);
        }
    } else {
        paintArea(box, m_clip.data(), m_clip.size());
    }
}
