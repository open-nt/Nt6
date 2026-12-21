// MIT License - see LICENSE
#include <platforminterface/drawingengine.h>
#include <platforminterface/touch.h>
#include <qul/private/engine.h>
#include <qul/private/items.h>
#include <qul/private/softwaredraw.h>

#include <cmath>
#include <cstring>

namespace Qul {
namespace Private {
namespace Items {

using PlatformInterface::DrawingEngine;
using PlatformInterface::PointF;
using PlatformInterface::RectF;
using PlatformInterface::Texture;
using PlatformInterface::Transform;

namespace {

int roundToInt(qreal v) { return int(std::floor(v + 0.5)); }

bool isTranslation(const Transform &t) {
    const Transform::Type type = t.type();
    return type == Transform::Identity || type == Transform::Translation;
}

// Decodes the UTF-8 character at text[*i] and moves *i past it; malformed bytes are U+FFFD.
uint32_t nextCodePoint(const char *text, std::size_t length, std::size_t *i) {
    const auto byte = [&](std::size_t k) { return uint32_t(uchar(text[k])); };
    const uint32_t c = byte(*i);
    std::size_t extra = 0;
    uint32_t cp = 0;
    if (c < 0x80) {
        *i += 1;
        return c;
    } else if ((c & 0xe0) == 0xc0) {
        extra = 1;
        cp = c & 0x1f;
    } else if ((c & 0xf0) == 0xe0) {
        extra = 2;
        cp = c & 0x0f;
    } else if ((c & 0xf8) == 0xf0) {
        extra = 3;
        cp = c & 0x07;
    } else {
        *i += 1;
        return 0xfffd;
    }
    if (*i + extra >= length) {
        *i = length;
        return 0xfffd;
    }
    for (std::size_t k = 1; k <= extra; ++k) {
        const uint32_t b = byte(*i + k);
        if ((b & 0xc0) != 0x80) {
            *i += k;
            return 0xfffd;
        }
        cp = (cp << 6) | (b & 0x3f);
    }
    *i += extra + 1;
    return cp;
}

} // namespace

void VisualObserver::run() {
    m_item->m_visualDirty = true;
    Engine::instance().requestFrame();
}

// Item

Item::Item()
    : opacity(1.0), scale(1.0), transformOrigin(Center), visible(true), enabled(true), m_visualObserver(this) {}

Item::~Item() {
    Engine::instance().itemDestroyed(this);
    if (!m_lastSceneRect.isEmpty())
        Engine::instance().requestFrame();
    // Children are members of the compiled classes, which destroy them; they only leave the tree here.
    for (Item *c = m_firstChild; c; c = c->m_next)
        c->m_parent = nullptr;
    setParentItem(nullptr);
}

void Item::setParentItem(Item *parent, Item *after) {
    Item *const oldParent = m_parent;
    if (m_parent) {
        if (m_prev)
            m_prev->m_next = m_next;
        else
            m_parent->m_firstChild = m_next;
        if (m_next)
            m_next->m_prev = m_prev;
        else
            m_parent->m_lastChild = m_prev;
        m_prev = m_next = nullptr;
        oldParent->childrenChanged();
    }
    m_parent = parent;
    if (!parent)
        return;
    if (after && after->m_parent == parent) {
        m_prev = after;
        m_next = after->m_next;
        if (m_next)
            m_next->m_prev = this;
        else
            parent->m_lastChild = this;
        after->m_next = this;
    } else {
        m_prev = parent->m_lastChild;
        if (m_prev)
            m_prev->m_next = this;
        else
            parent->m_firstChild = this;
        parent->m_lastChild = this;
    }
    m_visualDirty = true;
    parent->childrenChanged();
    Engine::instance().requestFrame();
}

int Item::childCount() const {
    int n = 0;
    for (Item *c = m_firstChild; c; c = c->m_next)
        ++n;
    return n;
}

Transform Item::localTransform() const {
    const float tx = float(x.peek()), ty = float(y.peek());
    const qreal r = rotation.peek(), s = scale.peek();
    if (r == 0.0 && s == 1.0)
        return Transform::fromTranslation(tx, ty);
    const float w = float(width.peek()), h = float(height.peek());
    float ox = w / 2, oy = h / 2;
    switch (transformOrigin.peek()) {
    case TopLeft:
        ox = 0;
        oy = 0;
        break;
    case Top:
        oy = 0;
        break;
    case TopRight:
        ox = w;
        oy = 0;
        break;
    case Left:
        ox = 0;
        break;
    case Right:
        ox = w;
        break;
    case BottomLeft:
        ox = 0;
        oy = h;
        break;
    case Bottom:
        oy = h;
        break;
    case BottomRight:
        ox = w;
        oy = h;
        break;
    default:
        break;
    }
    return Transform::fromTranslation(-ox, -oy) * Transform::fromScale(float(s), float(s)) *
           Transform::fromRotation(float(r)) * Transform::fromTranslation(ox + tx, oy + ty);
}

Transform Item::sceneTransform() const {
    Transform t = localTransform();
    for (const Item *p = m_parent; p; p = p->m_parent)
        t = t * p->localTransform();
    return t;
}

PointF Item::mapToScene(qreal px, qreal py) const { return sceneTransform().map(PointF(float(px), float(py))); }

RectF Item::boundingRect() const { return RectF(0, 0, float(width.peek()), float(height.peek())); }

void Item::bindSizeToImplicitSize() {
    width.setBinding([this] { return implicitWidth.value(); });
    height.setBinding([this] { return implicitHeight.value(); });
}

void Item::paint(PaintContext &context) { QUL_UNUSED(context); }

void Item::trackVisualProperties() {
    (void)x.value();
    (void)y.value();
    (void)width.value();
    (void)height.value();
    (void)opacity.value();
    (void)rotation.value();
    (void)scale.value();
    (void)transformOrigin.value();
    (void)visible.value();
    (void)clip.value();
    (void)z.value();
}

bool Item::acceptsTouchAt(qreal px, qreal py) const {
    QUL_UNUSED(px);
    QUL_UNUSED(py);
    return false;
}

void Item::touchEvent(int touchState, qreal px, qreal py) {
    QUL_UNUSED(touchState);
    QUL_UNUSED(px);
    QUL_UNUSED(py);
}

void Item::touchCancel() {}

// Rectangle

Rectangle::Rectangle() = default;

void Rectangle::trackVisualProperties() {
    Item::trackVisualProperties();
    (void)color.value();
    (void)radius.value();
    (void)border.width.value();
    (void)border.color.value();
}

void Rectangle::paint(PaintContext &context) {
    const Rgba32 fill = color.peek().withOpacity(context.opacity);
    const qreal bw = border.width.peek();
    const Rgba32 edge = border.color.peek().withOpacity(context.opacity);
    const bool hasBorder = bw > 0.0 && edge.alpha() != 0;
    if (fill.alpha() == 0 && !hasBorder)
        return;
    const RectF local(0, 0, float(width.peek()), float(height.peek()));
    if (local.isEmpty())
        return;
    DrawingEngine *engine = context.device->drawingEngine();
    if (!engine)
        engine = context.device->fallbackDrawingEngine();
    if (!isTranslation(context.transform)) {
        // A rotated or scaled rectangle: a one-pixel texture of its color, transformed. Corners stay square.
        const uint32_t pixel = fill.premultiplied();
        const Texture texture(PixelFormat_ARGB32_Premultiplied, PlatformInterface::Size(1, 1),
                              reinterpret_cast<const uchar *>(&pixel), 4);
        Private::Software::blendTransformed(context.device, context.transform, local, texture, RectF(0, 0, 1, 1),
                                            context.clip, 256, false, Rgba32(), DrawingEngine::BlendMode_SourceOver,
                                            false);
        return;
    }
    const Rect r(roundToInt(qreal(context.transform.dx())), roundToInt(qreal(context.transform.dy())),
                 roundToInt(width.peek()), roundToInt(height.peek()));
    const int rad = roundToInt(radius.peek());
    if (!hasBorder) {
        if (rad <= 0)
            engine->blendRect(context.device, r.intersected(context.clip), fill);
        else
            engine->blendRoundedRect(context.device, r, context.clip, fill, rad);
        return;
    }
    const int b = roundToInt(bw);
    const Rect inner(r.x() + b, r.y() + b, r.width() - 2 * b, r.height() - 2 * b);
    const float innerRadius = rad > b ? float(rad - b) : 0.0f;
    if (fill.alpha() != 0 && !inner.isEmpty()) {
        if (innerRadius <= 0.0f)
            engine->blendRect(context.device, inner.intersected(context.clip), fill);
        else
            engine->blendRoundedRect(context.device, inner, context.clip, fill, int(innerRadius));
    }
    Private::Software::blendRoundedRing(context.device, r, float(rad), inner, innerRadius, context.clip, edge,
                                        DrawingEngine::BlendMode_SourceOver);
}

// Text

Text::Text() {
    implicitWidth.setBinding([this] {
        const FontData *f = fontData();
        int w = 0;
        for (const std::string &line : layoutLines(f, text.value(), NoWrap, 0)) {
            const int lw = textWidth(f, line.data(), line.size());
            w = lw > w ? lw : w;
        }
        return qreal(w);
    });
    implicitHeight.setBinding([this] {
        const FontData *f = fontData();
        if (!f)
            return 0.0;
        const qreal maxWidth = wrapMode.value() != NoWrap ? width.value() : 0.0;
        const std::size_t lines = layoutLines(f, text.value(), wrapMode.value(), maxWidth).size();
        return qreal(lines == 0 ? 1 : lines) * qreal(f->lineSpacing);
    });
    bindSizeToImplicitSize();
}

const FontData *Text::fontData() const {
    int size = font.pixelSize.value();
    if (size <= 0) {
        const qreal points = font.pointSize.value();
        size = points > 0 ? roundToInt(points * 96.0 / 72.0) : 16;
    }
    return findFont(font.family.value().c_str(), size, font.bold.value(), font.italic.value());
}

int Text::textWidth(const FontData *font, const char *text, std::size_t length) {
    if (!font)
        return 0;
    int w = 0;
    for (std::size_t i = 0; i < length;) {
        const GlyphData *g = font->glyph(nextCodePoint(text, length, &i));
        if (g)
            w += g->advance;
    }
    return w;
}

std::vector<std::string> Text::layoutLines(const FontData *font, const std::string &text, int wrapMode,
                                           qreal maxWidth) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    for (;;) {
        std::size_t end = text.find('\n', start);
        const std::string paragraph = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (wrapMode == NoWrap || maxWidth <= 0 || !font) {
            lines.push_back(paragraph);
        } else {
            // Greedy wrapping at spaces, or anywhere when a word is wider than the line.
            std::size_t lineStart = 0;
            while (lineStart < paragraph.size() || lineStart == 0) {
                std::size_t best = std::string::npos;
                std::size_t i = lineStart;
                int w = 0;
                std::size_t lastFit = lineStart;
                while (i < paragraph.size()) {
                    std::size_t next = i;
                    const GlyphData *g = font->glyph(nextCodePoint(paragraph.data(), paragraph.size(), &next));
                    const int adv = g ? g->advance : 0;
                    if (qreal(w + adv) > maxWidth && i > lineStart)
                        break;
                    w += adv;
                    if (paragraph[i] == ' ')
                        best = i;
                    i = next;
                    lastFit = i;
                }
                if (i >= paragraph.size()) {
                    lines.push_back(paragraph.substr(lineStart));
                    break;
                }
                std::size_t cut =
                    (best != std::string::npos && best > lineStart && wrapMode != WrapAnywhere) ? best : lastFit;
                if (cut <= lineStart)
                    cut = lineStart + 1;
                lines.push_back(paragraph.substr(lineStart, cut - lineStart));
                lineStart = cut;
                while (lineStart < paragraph.size() && paragraph[lineStart] == ' ')
                    ++lineStart;
                if (lineStart >= paragraph.size())
                    break;
            }
        }
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return lines;
}

RectF Text::boundingRect() const {
    const float w = float(width.peek() > implicitWidth.peek() ? width.peek() : implicitWidth.peek());
    const float h = float(height.peek() > implicitHeight.peek() ? height.peek() : implicitHeight.peek());
    // Glyphs may reach a little past the advance and the line.
    return RectF(-2, -2, w + 4, h + 4);
}

void Text::trackVisualProperties() {
    Item::trackVisualProperties();
    (void)text.value();
    (void)color.value();
    (void)horizontalAlignment.value();
    (void)verticalAlignment.value();
    (void)wrapMode.value();
    (void)elide.value();
    (void)fontData();
}

void Text::paint(PaintContext &context) {
    const FontData *f = fontData();
    const Rgba32 c = color.peek().withOpacity(context.opacity);
    if (!f || c.alpha() == 0)
        return;
    const qreal w = width.peek(), h = height.peek();
    std::vector<std::string> lines = layoutLines(f, text.peek(), wrapMode.peek(), w);
    if (elide.peek() == ElideRight && wrapMode.peek() == NoWrap && w > 0) {
        for (std::string &line : lines) {
            if (qreal(textWidth(f, line.data(), line.size())) <= w)
                continue;
            const char *dots = "...";
            const int dotsWidth = textWidth(f, dots, 3);
            while (!line.empty() && qreal(textWidth(f, line.data(), line.size()) + dotsWidth) > w) {
                line.pop_back();
                while (!line.empty() && (uchar(line.back()) & 0xc0) == 0x80)
                    line.pop_back();
            }
            line += dots;
        }
    }
    const qreal textHeight = qreal(lines.size()) * qreal(f->lineSpacing);
    qreal top = 0;
    const int valign = verticalAlignment.peek();
    if (valign == AlignVCenter)
        top = (h - textHeight) / 2;
    else if (valign == AlignBottom)
        top = h - textHeight;
    const bool translated = isTranslation(context.transform);
    DrawingEngine *engine = context.device->drawingEngine();
    if (!engine)
        engine = context.device->fallbackDrawingEngine();
    const int halign = horizontalAlignment.peek();
    for (std::size_t li = 0; li < lines.size(); ++li) {
        const std::string &line = lines[li];
        const int lw = textWidth(f, line.data(), line.size());
        qreal pen = 0;
        if (halign == AlignHCenter)
            pen = (w - qreal(lw)) / 2;
        else if (halign == AlignRight)
            pen = w - qreal(lw);
        const qreal baseline = top + qreal(li) * qreal(f->lineSpacing) + qreal(f->ascent);
        for (std::size_t i = 0; i < line.size();) {
            const GlyphData *g = f->glyph(nextCodePoint(line.data(), line.size(), &i));
            if (!g)
                continue;
            if (g->width > 0 && g->height > 0) {
                const Texture glyph(PixelFormat_AlphaMap, PlatformInterface::Size(g->width, g->height),
                                    f->bitmap + g->offset, g->width);
                const qreal gx = pen + qreal(g->left), gy = baseline - qreal(g->top);
                if (translated) {
                    const int dx = roundToInt(qreal(context.transform.dx()) + gx);
                    const int dy = roundToInt(qreal(context.transform.dy()) + gy);
                    const Rect target = Rect(dx, dy, g->width, g->height).intersected(context.clip);
                    if (!target.isEmpty())
                        engine->blendAlphaMap(context.device, target.topLeft(), glyph,
                                              Rect(target.x() - dx, target.y() - dy, target.width(), target.height()),
                                              c);
                } else {
                    engine->blendTransformedAlphaMap(context.device, context.transform,
                                                     RectF(float(gx), float(gy), g->width, g->height), glyph,
                                                     RectF(0, 0, g->width, g->height), context.clip, c);
                }
            }
            pen += qreal(g->advance);
        }
    }
}

// Image

Image::Image() {
    implicitWidth.setBinding([this] {
        const ImageData *d = imageData();
        return d ? qreal(d->width) : 0.0;
    });
    implicitHeight.setBinding([this] {
        const ImageData *d = imageData();
        return d ? qreal(d->height) : 0.0;
    });
    bindSizeToImplicitSize();
}

const ImageData *Image::imageData() const {
    const std::string &s = source.value();
    if (s.empty())
        return nullptr;
    return findImage(s.c_str());
}

void Image::trackVisualProperties() {
    Item::trackVisualProperties();
    (void)source.value();
    (void)fillMode.value();
    (void)horizontalAlignment.value();
    (void)verticalAlignment.value();
    (void)smooth.value();
}

void Image::paint(PaintContext &context) { paintImage(context, false, Rgba32()); }

void Image::paintImage(PaintContext &context, bool colorize, Rgba32 color) {
    const ImageData *d = imageData();
    if (!d || context.opacity <= 0)
        return;
    const Texture texture = d->texture();
    const float w = float(width.peek()), h = float(height.peek());
    const float iw = float(d->width), ih = float(d->height);
    if (w <= 0 || h <= 0)
        return;
    DrawingEngine *engine = context.device->drawingEngine();
    if (!engine)
        engine = context.device->fallbackDrawingEngine();
    const bool smoothScale = smooth.peek();
    const Rgba32 tint = color.withOpacity(context.opacity);
    const auto draw = [&](const RectF &dest, const RectF &src) {
        const bool unscaled = dest.width() == src.width() && dest.height() == src.height();
        if (isTranslation(context.transform) && unscaled) {
            const int dx = roundToInt(qreal(context.transform.dx() + dest.x()));
            const int dy = roundToInt(qreal(context.transform.dy() + dest.y()));
            const Rect srcRect = src.toAlignedRect();
            const Rect target = Rect(dx, dy, srcRect.width(), srcRect.height()).intersected(context.clip);
            if (target.isEmpty())
                return;
            const Rect part(srcRect.x() + target.x() - dx, srcRect.y() + target.y() - dy, target.width(),
                            target.height());
            if (colorize)
                engine->blendAlphaMap(context.device, target.topLeft(), texture, part, tint);
            else
                engine->blendImage(context.device, target.topLeft(), texture, part, context.opacity);
            return;
        }
        Private::Software::blendTransformed(context.device, context.transform, dest, texture, src, context.clip,
                                            colorize ? 256 : context.opacity, colorize, tint,
                                            DrawingEngine::BlendMode_SourceOver, smoothScale);
    };
    const auto aligned = [&](float contentW, float contentH) {
        float ax = (w - contentW) / 2, ay = (h - contentH) / 2;
        if (horizontalAlignment.peek() == AlignLeft)
            ax = 0;
        else if (horizontalAlignment.peek() == AlignRight)
            ax = w - contentW;
        if (verticalAlignment.peek() == AlignTop)
            ay = 0;
        else if (verticalAlignment.peek() == AlignBottom)
            ay = h - contentH;
        return PointF(ax, ay);
    };
    switch (fillMode.peek()) {
    case PreserveAspectFit:
    case PreserveAspectCrop: {
        const float sx = w / iw, sy = h / ih;
        const float s = fillMode.peek() == PreserveAspectFit ? (sx < sy ? sx : sy) : (sx > sy ? sx : sy);
        const PointF at = aligned(iw * s, ih * s);
        if (fillMode.peek() == PreserveAspectCrop) {
            // Draw the part of the image that falls inside the item.
            const float cropW = w / s, cropH = h / s;
            draw(RectF(0, 0, w, h), RectF((iw - cropW) / 2, (ih - cropH) / 2, cropW, cropH));
        } else {
            draw(RectF(at.x(), at.y(), iw * s, ih * s), RectF(0, 0, iw, ih));
        }
        break;
    }
    case Pad: {
        const PointF at = aligned(iw, ih);
        draw(RectF(std::floor(at.x()), std::floor(at.y()), iw, ih), RectF(0, 0, iw, ih));
        break;
    }
    case Tile:
    case TileVertically:
    case TileHorizontally: {
        const float tileW = fillMode.peek() == TileVertically ? w : iw;
        const float tileH = fillMode.peek() == TileHorizontally ? h : ih;
        if (!(tileW > 0) || !(tileH > 0))
            break;
        // Integer counters: a float one could stop one tile short, or long, as the sums round.
        const int rows = int(std::ceil(h / tileH)), columns = int(std::ceil(w / tileW));
        for (int row = 0; row < rows; ++row) {
            const float ty = float(row) * tileH;
            for (int column = 0; column < columns; ++column) {
                const float tx = float(column) * tileW;
                const float cw = (tx + tileW > w ? w - tx : tileW), ch = (ty + tileH > h ? h - ty : tileH);
                draw(RectF(tx, ty, cw, ch), RectF(0, 0, cw * iw / tileW, ch * ih / tileH));
            }
        }
        break;
    }
    default:
        draw(RectF(0, 0, w, h), RectF(0, 0, iw, ih));
        break;
    }
}

void ColorizedImage::trackVisualProperties() {
    Image::trackVisualProperties();
    (void)color.value();
}

void ColorizedImage::paint(PaintContext &context) { paintImage(context, true, color.peek()); }

// MouseArea

MouseArea::MouseArea() = default;

bool MouseArea::acceptsTouchAt(qreal px, qreal py) const {
    return enabled.peek() && px >= 0 && py >= 0 && px < width.peek() && py < height.peek();
}

void MouseArea::touchEvent(int touchState, qreal px, qreal py) {
    MouseEvent event;
    event.x = px;
    event.y = py;
    const bool inside = px >= 0 && py >= 0 && px < width.peek() && py < height.peek();
    BatchScope batch;
    mouseX.setValue(px);
    mouseY.setValue(py);
    switch (touchState) {
    case PlatformInterface::TouchPoint::Pressed:
        pressed.setValue(true);
        containsMouse.setValue(true);
        sigPressed(event);
        break;
    case PlatformInterface::TouchPoint::Moved:
        containsMouse.setValue(inside);
        sigPositionChanged(event);
        break;
    case PlatformInterface::TouchPoint::Released:
        pressed.setValue(false);
        containsMouse.setValue(false);
        sigReleased(event);
        if (inside)
            sigClicked(event);
        break;
    default:
        break;
    }
}

void MouseArea::touchCancel() {
    if (!pressed.peek())
        return;
    BatchScope batch;
    pressed.setValue(false);
    containsMouse.setValue(false);
    sigCanceled();
}

// Row and Column

Positioner::Positioner(bool horizontal) : m_layout(this), m_horizontal(horizontal) {
    bindSizeToImplicitSize();
    m_layout.schedule();
}

Positioner::~Positioner() = default;

void Positioner::childrenChanged() {
    // Runs the layout now, or when the current batch ends.
    BatchScope batch;
    m_layout.schedule();
}

void Positioner::relayout() {
    trackDependencies(&m_layout, [this] {
        const qreal gap = spacing.value();
        const qreal pad = padding.value();
        qreal pos = pad;
        qreal across = 0;
        bool first = true;
        for (Item *c = firstChild(); c; c = c->nextSibling()) {
            if (!c->isPositioned() || !c->visible.value())
                continue;
            if (!first)
                pos += gap;
            first = false;
            const qreal w = c->width.value(), h = c->height.value();
            untracked([&] {
                if (m_horizontal) {
                    c->x.setValueKeepBinding(pos);
                    c->y.setValueKeepBinding(pad);
                } else {
                    c->x.setValueKeepBinding(pad);
                    c->y.setValueKeepBinding(pos);
                }
            });
            pos += m_horizontal ? w : h;
            const qreal a = m_horizontal ? h : w;
            across = a > across ? a : across;
        }
        untracked([&] {
            implicitWidth.setValue(m_horizontal ? pos + pad : across + 2 * pad);
            implicitHeight.setValue(m_horizontal ? across + 2 * pad : pos + pad);
        });
    });
}

// Repeater

Repeater::Repeater() : m_modelObserver(this) { m_modelObserver.observe(model); }

Repeater::~Repeater() {
    for (Item *item : m_items)
        delete item;
    m_items.clear();
    if (m_listModel) {
        m_listModel->modelReset.disconnect(static_cast<Signal<void()>::Connection *>(m_resetConnection));
        m_listModel->dataChanged.disconnect(static_cast<Signal<void(int)>::Connection *>(m_changeConnection));
    }
}

void Repeater::setListModel(ListModelBase *listModel) {
    if (m_listModel) {
        m_listModel->modelReset.disconnect(static_cast<Signal<void()>::Connection *>(m_resetConnection));
        m_listModel->dataChanged.disconnect(static_cast<Signal<void(int)>::Connection *>(m_changeConnection));
    }
    m_listModel = listModel;
    if (listModel) {
        m_resetConnection = listModel->modelReset.connect([this] { rebuild(); });
        m_changeConnection = listModel->dataChanged.connect([this](int index) {
            if (index >= 0 && std::size_t(index) < m_items.size())
                updateDelegate(m_items[std::size_t(index)], index);
        });
    }
    m_modelObserver.schedule();
    if (!isBatching())
        rebuild();
}

Item *Repeater::itemAt(int index) const {
    if (index < 0 || std::size_t(index) >= m_items.size())
        return nullptr;
    return m_items[std::size_t(index)];
}

void Repeater::rebuild() {
    const int wanted = m_listModel ? m_listModel->count() : model.peek();
    BatchScope batch;
    for (std::size_t i = m_items.size(); i > 0; --i) {
        Item *item = m_items[i - 1];
        sigItemRemoved(int(i - 1), item);
        delete item;
    }
    m_items.clear();
    Item *after = this;
    for (int i = 0; i < wanted; ++i) {
        Item *item = createDelegate(i);
        if (!item)
            continue;
        item->setParentItem(parentItem(), after);
        after = item;
        m_items.push_back(item);
    }
    count.setValue(int(m_items.size()));
    for (std::size_t i = 0; i < m_items.size(); ++i)
        sigItemAdded(int(i), m_items[i]);
}

// Timer

Timer::Timer() : m_observer(this) {
    m_observer.observe(running);
    m_observer.observe(interval);
    m_observer.observe(repeat);
}

Timer::~Timer() = default;

void Timer::restart() {
    running.setValue(false);
    running.setValue(true);
}

void Timer::RunningObserver::run() {
    if (!timer->running.peek()) {
        timer->setDueTime(UINT64_MAX);
        return;
    }
    const uint64_t now = TimerBase::now();
    const int ms = timer->interval.peek() < 0 ? 0 : timer->interval.peek();
    timer->setDueTime(now + uint64_t(ms));
    if (timer->triggeredOnStart.peek())
        timer->sigTriggered();
}

void Timer::fire(uint64_t time) {
    const int ms = interval.peek() < 1 ? 1 : interval.peek();
    if (repeat.peek())
        setDueTime(time + uint64_t(ms));
    else
        running.setValue(false);
    sigTriggered();
}

} // namespace Items
} // namespace Private
} // namespace Qul
