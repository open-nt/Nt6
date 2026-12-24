// MIT License - see LICENSE
#include <QtGui/qpainter.h>

#include <QtGui/qpaintdevice.h>
#include <QtGui/qpaintengine.h>

#include <QtGui/qfontinfo.h>
#include <QtGui/qstatictext.h>

#include "qfontengine_p.h"
#include "qstatictext_p.h"
#include "qpdfengine_p.h"
#include "qtextlayout_p.h"
#include "qtextshaping_p.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <vector>

struct QPainter::Data {
    struct State {
        QPen pen;
        QBrush brush;
        QPoint translation;
        QRegion clip; // device coordinates
        bool clipping = false;
        // Paths that cut the clip further, in device pixels (the scale applied), and what changes with them.
        QList<QPaintEngineState::ClipPath> clipPaths;
        quint64 clipPathsId = 0;
        qreal opacity = 1.0;
        CompositionMode mode = CompositionMode_SourceOver;
        RenderHints hints;
        QFont font;
        QTransform world; // the transformation of the painter's coordinates, translations included
        bool worldEnabled = true;
        QRect window;   // what the view transformation maps onto the viewport
        QRect viewport; // in the device's coordinates
        bool viewEnabled = false;
        QBrush background{Qt::white};
        bool backgroundSet = false; // eraseRect() fills with the background once one is set
        Qt::BGMode backgroundMode = Qt::TransparentMode;
        QPointF brushOrigin;
        Qt::LayoutDirection layoutDirection = Qt::LayoutDirectionAuto;
    };

    QPaintDevice *device = nullptr;
    QPaintEngine *engine = nullptr;
    State state;
    std::vector<State> saved;
    bool active = false;
    QPoint baseOffset;  // where painting at (0, 0) lands on the target device
    QRegion systemClip; // device coordinates; applies when hasSystemClip is set
    bool hasSystemClip = false;
    qreal scale = 1.0; // device pixels per unit of the painter's coordinates
    // What font sizes are multiplied by: the scale, and the device's dots per inch over 96, so that a point is a
    // point on a printer or PDF page, as in Qt.
    qreal fontScale = 1.0;

    int dev(int v) const { return scale == 1.0 ? v : qRound(v * scale); }
    QPoint devPoint(const QPoint &p) const { return scale == 1.0 ? p : QPoint(dev(p.x()), dev(p.y())); }
    QRect devRect(const QRect &r) const {
        if (scale == 1.0)
            return r;
        const int left = dev(r.x());
        const int top = dev(r.y());
        return QRect(left, top, std::max(r.width() > 0 ? 1 : 0, dev(r.x() + r.width()) - left),
                     std::max(r.height() > 0 ? 1 : 0, dev(r.y() + r.height()) - top));
    }
    // Lays out `text` in `r` (in the painter's coordinates) in device pixels, with `font` (made at fontScale). Wrapped
    // text breaks where it does unscaled, where QFontMetrics measured it: the hinted widths at twice the size are not
    // exactly twice the others, and a word-wrapped label sized by its metrics would get a line it has no room for.
    QtPrivate::TextBlock layoutText(QFontEngine &font, const QRect &r, int flags, const QString &text) const {
        if (scale == 1.0 || !(flags & (Qt::TextWordWrap | Qt::TextWrapAnywhere)))
            return QtPrivate::layoutText(font, devRect(r), flags, text);
        const std::shared_ptr<QFontEngine> unscaled = QFontEngine::create(state.font, fontScale / scale);
        const QtPrivate::LineBreaking breaking{unscaled.get(), r.width()};
        return QtPrivate::layoutText(font, devRect(r), flags, text, &breaking);
    }
    // The smallest rectangle in the painter's coordinates that covers `r`, given in device pixels.
    QRect logicalRect(const QRect &r) const {
        if (scale == 1.0 || r.isNull())
            return r;
        const int left = static_cast<int>(std::floor(r.left() / scale));
        const int top = static_cast<int>(std::floor(r.top() / scale));
        const int right = static_cast<int>(std::ceil((r.right() + 1) / scale));
        const int bottom = static_cast<int>(std::ceil((r.bottom() + 1) / scale));
        return QRect(left, top, right - left, bottom - top);
    }
    QRegion devRegion(const QRegion &region) const {
        if (scale == 1.0)
            return region;
        QRegion out;
        for (const QRect &r : region.rects())
            out += devRect(r);
        return out;
    }
    int devPenWidth(int width) const { return scale == 1.0 || width <= 0 ? width : std::max(1, qRound(width * scale)); }

    // The window to viewport mapping, or the identity while the view transformation is off.
    QTransform view() const {
        const State &s = state;
        if (!s.viewEnabled || s.window.width() == 0 || s.window.height() == 0)
            return QTransform();
        const qreal sx = static_cast<qreal>(s.viewport.width()) / s.window.width();
        const qreal sy = static_cast<qreal>(s.viewport.height()) / s.window.height();
        return QTransform(sx, 0, 0, sy, s.viewport.x() - s.window.x() * sx, s.viewport.y() - s.window.y() * sy);
    }
    QTransform user() const { return (state.worldEnabled ? state.world : QTransform()) * view(); }
    // Text is drawn upright: under a transformation it is laid out in device space, at the font size scaled by
    // how much the transformation enlarges. This turns the transformations off for that and restores them.
    struct Upright {
        Data &d;
        State saved;
        qreal savedFontScale;
        explicit Upright(Data &data) : d(data), saved(data.state), savedFontScale(data.fontScale) {
            const QTransform t = d.user();
            const qreal enlargement = std::sqrt(std::fabs(t.m11() * t.m22() - t.m12() * t.m21()));
            if (enlargement > 0.0)
                d.fontScale *= enlargement;
            d.state.world = QTransform();
            d.state.viewEnabled = false;
            d.updateTranslation();
        }
        ~Upright() {
            d.state.world = saved.world;
            d.state.viewEnabled = saved.viewEnabled;
            d.fontScale = savedFontScale;
            d.updateTranslation();
        }
        Upright(const Upright &) = delete;
        Upright &operator=(const Upright &) = delete;
    };
    // True if the coordinates are only moved by whole pixels: integer drawing can keep its exact path.
    bool simple() const {
        const QTransform t = user();
        return t.type() <= QTransform::TxTranslate && t.dx() == std::floor(t.dx()) && t.dy() == std::floor(t.dy()) &&
               std::fabs(t.dx()) < 1e9 && std::fabs(t.dy()) < 1e9;
    }
    void updateTranslation() {
        const QTransform t = user();
        state.translation =
            simple() ? baseOffset + QPoint(static_cast<int>(t.dx()), static_cast<int>(t.dy())) : baseOffset;
    }
    QTransform toDevice() const {
        return user() * QTransform::fromTranslate(baseOffset.x(), baseOffset.y()) * QTransform::fromScale(scale, scale);
    }
    static bool fancy(const QBrush &brush) { return brush.gradient() != nullptr; }
    static bool dashed(const QPen &pen) { return pen.style() != Qt::NoPen && pen.style() != Qt::SolidLine; }
    // Whether the device is drawn by the raster engine, whose paths cover the pixels Qt covers, so that integer
    // shapes the engine cannot draw exactly go through them. Other engines (SVG, PDF) keep the shapes.
    bool rasterPaths() const { return engine && engine->type() == QPaintEngine::Raster; }

    // Draws `path`, in the painter's coordinates, with `pen` and `brush`.
    void drawPath(const QPainterPath &path, const QPen &pen, const QBrush &brush) {
        const State before = state;
        state.pen = pen;
        state.brush = brush;
        sync(true);
        engine->drawPath(path);
        state = before;
        sync();
    }

    // Fills `deviceRect` (in device pixels) with `brush`, whatever the current pen is.
    void fillDevice(const QRect &deviceRect, const QBrush &brush, CompositionMode mode, qreal opacity) {
        const State before = state;
        state.pen = QPen(Qt::NoPen);
        state.brush = brush;
        state.mode = mode;
        state.opacity = opacity;
        sync();
        engine->drawRects(&deviceRect, 1);
        state = before;
        sync();
    }

    // Hands the state to the engine. For a path, which the engine strokes through the transformation that holds the
    // device pixel ratio already, the pen keeps its width, except for a cosmetic pen; the other drawing functions
    // take device coordinates and get the width in device pixels.
    void sync(bool forPath = false) {
        QPaintEngineState s;
        s.m_pen = state.pen;
        if (scale != 1.0) {
            if (!forPath)
                s.m_pen.setWidth(devPenWidth(state.pen.width()));
            else if (state.pen.isCosmetic() && state.pen.widthF() > 0.0)
                s.m_pen.setWidthF(state.pen.widthF() * scale);
        }
        s.m_brush = state.brush;
        s.m_clip = devRegion(state.clip);
        s.m_clipping = state.clipping;
        if (hasSystemClip) {
            s.m_clip = state.clipping ? s.m_clip.intersected(devRegion(systemClip)) : devRegion(systemClip);
            s.m_clipping = true;
        }
        if (state.clipping && !state.clipPaths.isEmpty()) {
            s.m_clipPaths = state.clipPaths;
            s.m_clipPathsId = state.clipPathsId;
        }
        s.m_opacity = state.opacity;
        s.m_mode = state.mode;
        s.m_transform = toDevice();
        s.m_hints = state.hints;
        engine->m_lastState = s;
        engine->updateState(s);
    }
};

/*!
    \class QPainter
    \brief The QPainter class performs low-level painting on widgets and other paint devices.

    A painter draws shapes and images on a QPaintDevice, such as a QImage or a
    window, using its pen, brush and clipping:

    \code
    QImage image(100, 60, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setPen(QPen(Qt::darkBlue, 2));
    painter.setBrush(Qt::yellow);
    painter.drawRect(10, 10, 80, 40);
    \endcode

    The painter begins when it is constructed with a device, or when begin() is
    called, and ends in the destructor or at end(). Only one painter can
    paint on a device at a time.

    \section1 Paths, Transformations and Antialiasing

    Shapes with real coordinates, paths, polygons, arcs, pies and chords are drawn through the
    transformation of the painter (translate(), scale(), rotate(), shear(), setTransform()), with the cap,
    join and dash styles of the pen and the gradients of the brush. With the Antialiasing render hint their
    edges are smooth:

    \code
    QPainterPath petal;
    petal.moveTo(0, 0);
    petal.cubicTo(30, -40, 90, -40, 120, 0);
    petal.cubicTo(90, 40, 30, 40, 0, 0);

    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(size.width() / 2, size.height() / 2);
    painter.scale(size.height() / 300, size.height() / 300);
    painter.rotate(phase);
    for (int i = 0; i < 12; ++i) {
        QRadialGradient shade(QPointF(60, 0), 60);
        shade.setColorAt(0, QColor::fromHsv(i * 30, 160, 255));
        shade.setColorAt(1, QColor::fromHsv(i * 30, 255, 170));
        painter.setPen(QPen(QColor(60, 30, 60), 1.5));
        painter.setBrush(shade);
        painter.drawPath(petal);
        painter.rotate(30);
    }
    painter.setBrush(QColor(250, 210, 60));
    painter.drawEllipse(QPointF(0, 0), 22, 22);
    \endcode

    \image painter/flower.png A flower of Bezier petals, rotated around a center

    Shapes with integer coordinates, drawn without antialiasing and with no transformation other than a
    translation by whole pixels, are drawn on whole pixels as before: a rectangle of width 10 with a pen of
    width 1 covers 11 pixels.

    \differences
    There is no viewport or window. Text follows the transformation in position, not in rotation: it is drawn
    upright at the size of its font. Images are rotated, sheared and mirrored with the transformation. Text is kerned
    but not shaped, and drawn in the color of the pen. The composition modes are the Porter-Duff ones and Plus;
    there are no blend modes such as Multiply, and no raster operations. A mode changes only the pixels that the
    shape, image or text drawn covers. Pens draw with the color of their brush. The background mode and the brush
    origin are kept but not used in drawing; the background is used by eraseRect() once it is set. The render hints
    VerticalSubpixelPositioning, LosslessImageRendering and NonCosmeticBrushPatterns change nothing.
    beginNativePainting() and endNativePainting() do nothing. clipPath() returns a clip path as its bounding
    rectangle.
    \enddifferences

    \sa QPaintDevice, QPaintEngine, QPen, QBrush, QImage
*/

/*!
    \enum QPainter::RenderHint

    This enum describes optional drawing quality settings. The RenderHints type
    is a typedef for \c{QFlags<RenderHint>}.

    \value Antialiasing Smooth the edges of paths and of shapes with real coordinates or a transformation.
    \value TextAntialiasing Smooth the edges of text; glyphs are always smooth in Nt.
    \value VerticalSubpixelPositioning Accepted; text is placed on whole pixels vertically.
    \value LosslessImageRendering Accepted; images are always drawn without loss.
    \value NonCosmeticBrushPatterns Accepted; brush patterns are not scaled.
    \value SmoothPixmapTransform Use bilinear filtering when scaling images; Nt picks the nearest pixel.
*/

/*!
    \enum QPainter::CompositionMode

    This enum describes how drawn pixels combine with the pixels below them.

    \value CompositionMode_SourceOver The source is blended over the destination. This is the default.
    \value CompositionMode_Clear The destination pixels become transparent.
    \value CompositionMode_Source The source replaces the destination.
    \value CompositionMode_DestinationOver The destination is blended over the source.
    \value CompositionMode_Destination The destination is left as it is.
    \value CompositionMode_SourceIn The source, where the destination is opaque: it takes the destination's shape.
           Drawing a color over an icon with this mode tints the icon.
    \value CompositionMode_DestinationIn The destination, where the source is opaque.
    \value CompositionMode_SourceOut The source, where the destination is transparent.
    \value CompositionMode_DestinationOut The destination, where the source is transparent.
    \value CompositionMode_SourceAtop The source blended over the destination, keeping the destination's alpha.
    \value CompositionMode_DestinationAtop The destination blended over the source, keeping the source's alpha.
    \value CompositionMode_Xor Each where the other is transparent.
    \value CompositionMode_Plus The sum of the two, no more than full.
*/

/*!
    Constructs a painter that is not active.

    \sa begin()
*/
QPainter::QPainter() : d(std::make_unique<Data>()) {}

/*!
    Constructs a painter that paints on \a device, as begin() does.
*/
QPainter::QPainter(QPaintDevice *device) : d(std::make_unique<Data>()) { begin(device); }

/*!
    Destroys the painter, ending painting if it is active.
*/
QPainter::~QPainter() {
    if (d->active)
        end();
}

/*!
    Begins painting on \a device and returns \c true on success. It fails and
    returns \c false if the painter is already active, if \a device is null,
    already has a painter, or has no paint engine that can paint on it.

    \sa end(), isActive()
*/
bool QPainter::begin(QPaintDevice *device) {
    if (d->active || !device || device->paintingActive())
        return false;
    QPaintDevice *target = device;
    QPoint redirection;
    QRegion clip;
    bool clipped = false;
    for (QPaintDevice *current = device; current;) {
        QRegion part;
        if (!clipped && current->systemClip(&part)) {
            clip = part;
            clipped = true;
        }
        QPaintDevice *next = current->redirected(&redirection);
        if (next)
            target = next;
        current = next;
    }
    QPaintEngine *engine = target->paintEngine();
    if (!engine || !engine->begin(target))
        return false;
    d->device = device;
    d->engine = engine;
    d->state = Data::State();
    d->state.translation = redirection;
    d->state.window = d->state.viewport = QRect(0, 0, device->width(), device->height());
    d->baseOffset = redirection;
    d->systemClip = clip;
    d->hasSystemClip = clipped;
    d->scale = target->devicePixelRatio() > 0 ? target->devicePixelRatio() : 1.0;
    d->fontScale = d->scale * (target->logicalDpiY() > 0 ? target->logicalDpiY() / 96.0 : 1.0);
    d->saved.clear();
    d->active = true;
    device->m_active = true;
    d->sync();
    return true;
}

/*!
    Ends painting and returns \c true if the painter was active.

    \sa begin()
*/
bool QPainter::end() {
    if (!d->active)
        return false;
    d->engine->end();
    d->device->m_active = false;
    d->active = false;
    d->engine = nullptr;
    d->device = nullptr;
    return true;
}

/*!
    Returns \c true if the painter is painting.
*/
bool QPainter::isActive() const { return d->active; }

/*!
    Returns the device the painter paints on, or \c nullptr.
*/
QPaintDevice *QPainter::device() const { return d->device; }

/*!
    Returns the paint engine that the painter uses, or \c nullptr.
*/
QPaintEngine *QPainter::paintEngine() const { return d->engine; }

/*!
    Sets the pen to \a pen.

    \sa pen(), setBrush()
*/
void QPainter::setPen(const QPen &pen) {
    d->state.pen = pen;
    if (d->active)
        d->sync();
}

/*!
    \overload

    Sets a solid pen of one pixel with the given \a color.
*/
void QPainter::setPen(const QColor &color) { setPen(QPen(color)); }

/*!
    \overload

    Sets a black pen with the given \a style.
*/
void QPainter::setPen(Qt::PenStyle style) { setPen(QPen(style)); }

/*!
    Returns the current pen.
*/
const QPen &QPainter::pen() const { return d->state.pen; }

/*!
    Sets the brush to \a brush.

    \sa brush(), setPen()
*/
void QPainter::setBrush(const QBrush &brush) {
    d->state.brush = brush;
    if (d->active)
        d->sync();
}

/*!
    \overload

    Sets a black brush with the given \a style.
*/
void QPainter::setBrush(Qt::BrushStyle style) { setBrush(QBrush(style)); }

/*!
    Returns the current brush.
*/
const QBrush &QPainter::brush() const { return d->state.brush; }

/*!
    Sets the opacity of everything drawn afterwards to \a opacity, from 0.0
    (transparent) to 1.0 (opaque). Values outside the range are clamped.

    \sa opacity()
*/
void QPainter::setOpacity(qreal opacity) {
    d->state.opacity = opacity < 0.0 ? 0.0 : (opacity > 1.0 ? 1.0 : opacity);
    if (d->active)
        d->sync();
}

/*!
    Returns the opacity.
*/
qreal QPainter::opacity() const { return d->state.opacity; }

/*!
    Sets the composition mode to \a mode.

    \sa compositionMode()
*/
void QPainter::setCompositionMode(CompositionMode mode) {
    d->state.mode = mode;
    if (d->active)
        d->sync();
}

/*!
    Returns the composition mode.
*/
QPainter::CompositionMode QPainter::compositionMode() const { return d->state.mode; }

/*!
    Sets \a hint on if \a on is \c true and off otherwise. The hints are stored and
    have no effect.

    \sa renderHints()
*/
void QPainter::setRenderHint(RenderHint hint, bool on) {
    if (on)
        d->state.hints |= hint;
    else
        d->state.hints &= ~RenderHints(hint);
}

/*!
    Sets the render hints in \a hints on if \a on is \c true and off otherwise.

    \sa setRenderHint()
*/
void QPainter::setRenderHints(RenderHints hints, bool on) {
    if (on)
        d->state.hints |= hints;
    else
        d->state.hints &= ~hints;
}

/*!
    Returns the render hints that are on.
*/
QPainter::RenderHints QPainter::renderHints() const { return d->state.hints; }

/*!
    Sets the font used by drawText() to \a font.

    \sa font()
*/
void QPainter::setFont(const QFont &font) { d->state.font = font; }

/*!
    Returns the current font.

    \sa setFont()
*/
const QFont &QPainter::font() const { return d->state.font; }

/*!
    Saves the state of the painter (pen, brush, opacity, font, translation, clipping
    and composition mode) on a stack.

    \sa restore()
*/
void QPainter::save() { d->saved.push_back(d->state); }

/*!
    Restores the state that save() stored last. Does nothing if nothing was
    saved.

    \sa save()
*/
void QPainter::restore() {
    if (d->saved.empty())
        return;
    d->state = d->saved.back();
    d->saved.pop_back();
    if (d->active)
        d->sync();
}

/*!
    Returns the metrics of the painter's current font.

    \sa font(), setFont()
*/
QFontMetrics QPainter::fontMetrics() const {
    return d->device ? QFontMetrics(font(), d->device) : QFontMetrics(font());
}

/*!
    Moves the origin of the coordinate system by \a offset.

    \sa translation(), resetTransform()
*/
void QPainter::translate(const QPoint &offset) { translate(QPointF(offset)); }

/*!
    \overload

    Moves the origin of the coordinate system by \a offset.
*/
void QPainter::translate(const QPointF &offset) {
    d->state.world.translate(offset.x(), offset.y());
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    \fn void QPainter::translate(qreal dx, qreal dy)
    \overload

    Moves the origin by \a dx and \a dy.
*/

/*!
    Scales the coordinate system by \a sx horizontally and \a sy vertically.
*/
void QPainter::scale(qreal sx, qreal sy) {
    d->state.world.scale(sx, sy);
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    Rotates the coordinate system clockwise by \a angle degrees.
*/
void QPainter::rotate(qreal angle) {
    d->state.world.rotate(angle);
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    Shears the coordinate system by \a sh horizontally and \a sv vertically.
*/
void QPainter::shear(qreal sh, qreal sv) {
    d->state.world.shear(sh, sv);
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    Returns the translation of the transformation, rounded to whole pixels.
*/
QPoint QPainter::translation() const { return QPoint(qRound(d->state.world.dx()), qRound(d->state.world.dy())); }

/*!
    Makes the transformation the identity.
*/
void QPainter::resetTransform() {
    d->state.world = QTransform();
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    Sets the transformation of the coordinate system to \a transform, or to \a transform followed by the
    current one if \a combine is \c true.
*/
void QPainter::setTransform(const QTransform &transform, bool combine) {
    d->state.world = combine ? transform * d->state.world : transform;
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    Returns the transformation of the coordinate system.
*/
const QTransform &QPainter::transform() const { return d->state.world; }

/*!
    \fn void QPainter::setWorldTransform(const QTransform &matrix, bool combine)

    Sets the transformation to \a matrix, combined with the current one if \a combine is \c true, as
    setTransform() does.
*/

/*!
    \fn const QTransform &QPainter::worldTransform() const

    Returns the transformation of the coordinate system.
*/

/*!
    Returns the transformation of the coordinate system combined with the view transformation, which maps
    window() onto viewport().
*/
QTransform QPainter::combinedTransform() const { return d->user(); }

/*!
    \since 6.0

    Returns the window: the rectangle in the painter's coordinates that the view transformation maps onto the
    viewport(). It is the rectangle of the device until setWindow() changes it.

    \sa setWindow(), viewport()
*/
QRect QPainter::window() const { return d->state.window; }

/*!
    \since 6.0

    Sets the window to \a window and turns the view transformation on.

    \sa window(), setViewport()
*/
void QPainter::setWindow(const QRect &window) {
    d->state.window = window;
    setViewTransformEnabled(true);
}

/*!
    \fn void QPainter::setWindow(int x, int y, int w, int h)
    \overload
    \since 6.0

    Sets the window to the rectangle at (\a x, \a y) of \a w by \a h.
*/

/*!
    \since 6.0

    Returns the viewport: the rectangle of the device that the window() is mapped onto. It is the rectangle of
    the device, from (0, 0) to its width() and height(), until setViewport() changes it.

    \sa setViewport(), window()
*/
QRect QPainter::viewport() const { return d->state.viewport; }

/*!
    \since 6.0

    Sets the viewport to \a viewport and turns the view transformation on.

    \sa viewport(), setWindow()
*/
void QPainter::setViewport(const QRect &viewport) {
    d->state.viewport = viewport;
    setViewTransformEnabled(true);
}

/*!
    \fn void QPainter::setViewport(int x, int y, int w, int h)
    \overload
    \since 6.0

    Sets the viewport to the rectangle at (\a x, \a y) of \a w by \a h.
*/

/*!
    \since 6.0

    Turns the view transformation, from window() to viewport(), on if \a enable is \c true and off otherwise.
*/
void QPainter::setViewTransformEnabled(bool enable) {
    d->state.viewEnabled = enable;
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    \since 6.0

    Returns \c true if the view transformation is on. It is off until setWindow() or setViewport() is called.
*/
bool QPainter::viewTransformEnabled() const { return d->state.viewEnabled; }

/*!
    Returns the transformation from the painter's coordinates to device pixels: the transformation of the
    coordinate system, the redirection of the device, and its device pixel ratio.
*/
QTransform QPainter::deviceTransform() const { return d->toDevice(); }

/*!
    Uses the transformation if \a enabled is \c true, the default, and ignores it otherwise.
*/
void QPainter::setWorldMatrixEnabled(bool enabled) {
    d->state.worldEnabled = enabled;
    d->updateTranslation();
    if (d->active)
        d->sync();
}

/*!
    Returns \c true if the transformation is used; otherwise returns \c false.
*/
bool QPainter::worldMatrixEnabled() const { return d->state.worldEnabled; }

/*!
    Sets the clip to \a rect, given in the current coordinate system, combined with the current clip as
    \a operation says, and turns clipping on.

    \sa setClipRegion(), setClipping()
*/
void QPainter::setClipRect(const QRect &rect, Qt::ClipOperation operation) {
    if (operation == Qt::ReplaceClip)
        setClipRegion(QRegion(rect));
    else
        setClipRect(QRectF(rect), operation);
}

/*!
    \fn void QPainter::setClipRect(int x, int y, int width, int height, Qt::ClipOperation operation)
    \overload

    Sets the clip to the rectangle at (\a x, \a y) that is \a width by
    \a height pixels, combined with the current clip as \a operation says.
*/

/*!
    \overload

    Sets the clip to \a rect, rounded out to whole pixels, combined with the current clip as \a operation says.
*/
void QPainter::setClipRect(const QRectF &rect, Qt::ClipOperation operation) {
    if (operation == Qt::NoClip) {
        setClipping(false);
        return;
    }
    if (!d->simple()) {
        // Under a transformation that scales, rotates or moves by part of a pixel, the rectangle is a clip path.
        QPainterPath path;
        path.addRect(rect);
        setClipPath(path, operation);
        return;
    }
    if (operation == Qt::IntersectClip && hasClipping()) {
        // The clip paths stay, and cut the smaller region.
        const QList<QPaintEngineState::ClipPath> paths = d->state.clipPaths;
        const quint64 id = d->state.clipPathsId;
        setClipRegion(clipRegion().intersected(QRegion(rect.toAlignedRect())));
        d->state.clipPaths = paths;
        d->state.clipPathsId = id;
        if (d->active)
            d->sync();
        return;
    }
    setClipRegion(QRegion(rect.toAlignedRect()));
}

/*!
    Sets the clip to \a path, combined with the current clip as \a operation says. The path is filled with its
    fill rule, and its edge is antialiased if the painter antialiases (QPainter::Antialiasing) when the clip is set.
    clipRegion() returns the bounding rectangle of the clip.

    \sa setClipRect(), setClipRegion()
*/
void QPainter::setClipPath(const QPainterPath &path, Qt::ClipOperation operation) {
    if (operation == Qt::NoClip) {
        setClipping(false);
        return;
    }
    // A lock rather than an eight-byte atomic, which a 32-bit Cortex-M has no instructions for (and its toolchains no
    // libatomic).
    static std::mutex lastIdMutex;
    static quint64 lastId = 0;
    // The region holds the path's bounding rectangle, through the transformation, as clipRegion() reports it.
    const QTransform toBase = d->user() * QTransform::fromTranslate(d->baseOffset.x(), d->baseOffset.y());
    const QPainterPath inBase = toBase.map(path);
    const QRegion bounds(inBase.boundingRect().toAlignedRect());
    const bool intersect = operation == Qt::IntersectClip && d->state.clipping;
    QList<QPaintEngineState::ClipPath> paths = intersect ? d->state.clipPaths : QList<QPaintEngineState::ClipPath>();
    QPaintEngineState::ClipPath clip;
    clip.path = d->scale == 1.0 ? inBase : QTransform::fromScale(d->scale, d->scale).map(inBase);
    clip.path.setFillRule(path.fillRule());
    clip.antialias = d->state.hints.testFlag(Antialiasing);
    paths.append(clip);
    d->state.clip = intersect ? d->state.clip.intersected(bounds) : bounds;
    d->state.clipping = true;
    d->state.clipPaths = paths;
    {
        const std::lock_guard<std::mutex> lock(lastIdMutex);
        d->state.clipPathsId = ++lastId;
    }
    if (d->active)
        d->sync();
}

/*!
    Sets the clip to \a region, given in the current coordinate system, combined with the current clip as
    \a operation says, and turns clipping on. An empty region clips everything. With Qt::ReplaceClip, a clip path
    set before is replaced.

    \sa setClipRect(), clipRegion()
*/
void QPainter::setClipRegion(const QRegion &region, Qt::ClipOperation operation) {
    if (operation == Qt::NoClip) {
        setClipping(false);
        return;
    }
    if (operation == Qt::IntersectClip && hasClipping()) {
        if (!d->simple()) {
            QPainterPath path;
            path.setFillRule(Qt::WindingFill);
            for (const QRect &r : region.rects())
                path.addRect(QRectF(r));
            setClipPath(path, Qt::IntersectClip);
            return;
        }
        // The clip paths stay, and cut the smaller region.
        const QList<QPaintEngineState::ClipPath> paths = d->state.clipPaths;
        const quint64 id = d->state.clipPathsId;
        setClipRegion(clipRegion().intersected(region));
        d->state.clipPaths = paths;
        d->state.clipPathsId = id;
        if (d->active)
            d->sync();
        return;
    }
    if (!d->simple()) {
        // Under a transformation that scales, rotates or moves by part of a pixel, the region is a clip path.
        QPainterPath path;
        path.setFillRule(Qt::WindingFill);
        for (const QRect &r : region.rects())
            path.addRect(QRectF(r));
        if (path.isEmpty()) {
            d->state.clip = QRegion();
            d->state.clipping = true;
            d->state.clipPaths.clear();
            d->state.clipPathsId = 0;
            if (d->active)
                d->sync();
            return;
        }
        setClipPath(path, Qt::ReplaceClip);
        return;
    }
    d->state.clip = region.translated(d->state.translation);
    d->state.clipping = true;
    d->state.clipPaths.clear();
    d->state.clipPathsId = 0;
    if (d->active)
        d->sync();
}

/*!
    Returns the clip region in the current coordinate system, or an empty
    region if clipping is off.

    \sa setClipRegion()
*/
QRegion QPainter::clipRegion() const {
    return d->state.clipping ? d->state.clip.translated(-d->state.translation.x(), -d->state.translation.y())
                             : QRegion();
}

/*!
    Returns the clip as a path in the current coordinate system, or an empty path if clipping is off. A clip that
    setClipPath() set comes back as its bounding rectangle.

    \sa clipRegion(), clipBoundingRect()
*/
QPainterPath QPainter::clipPath() const {
    QPainterPath path;
    if (!d->state.clipping)
        return path;
    path.setFillRule(Qt::WindingFill);
    for (const QRect &r : clipRegion().rects())
        path.addRect(QRectF(r));
    return path;
}

/*!
    \since 4.8

    Returns the bounding rectangle of the clip in the current coordinate system, or an empty rectangle if clipping is
    off.

    \sa clipRegion()
*/
QRectF QPainter::clipBoundingRect() const { return QRectF(clipRegion().boundingRect()); }

/*!
    Turns clipping on or off according to \a enable.

    \sa hasClipping()
*/
void QPainter::setClipping(bool enable) {
    d->state.clipping = enable;
    if (d->active)
        d->sync();
}

/*!
    Returns \c true if clipping is on.

    \sa setClipping()
*/
bool QPainter::hasClipping() const { return d->state.clipping; }

/*!
    Fills \a rect with \a brush, leaving the pen and the current brush alone.
*/
void QPainter::fillRect(const QRect &rect, const QBrush &brush) {
    if (!d->active || brush.style() == Qt::NoBrush)
        return;
    if (!d->simple() || Data::fancy(brush)) {
        fillRect(QRectF(rect), brush);
        return;
    }
    d->fillDevice(d->devRect(rect.translated(d->state.translation)), brush, d->state.mode, d->state.opacity);
}

/*!
    \overload

    Fills \a rect with the solid \a color.
*/
void QPainter::fillRect(const QRect &rect, const QColor &color) { fillRect(rect, QBrush(color)); }

/*!
    \overload

    Fills \a rect with the solid \a color.
*/
void QPainter::fillRect(const QRect &rect, Qt::GlobalColor color) { fillRect(rect, QBrush(color)); }

/*!
    \overload

    Fills \a rect with a black brush of the given \a style; nothing is drawn for
    Qt::NoBrush.
*/
void QPainter::fillRect(const QRect &rect, Qt::BrushStyle style) { fillRect(rect, QBrush(style)); }

/*!
    \fn void QPainter::fillRect(int x, int y, int width, int height, const QBrush &brush)
    \overload

    Fills the rectangle at (\a x, \a y) of \a width by \a height with \a brush.
*/

/*!
    \fn void QPainter::fillRect(int x, int y, int width, int height, const QColor &color)
    \overload

    Fills the rectangle at (\a x, \a y) of \a width by \a height with \a color.
*/

/*!
    \fn void QPainter::fillRect(int x, int y, int width, int height, Qt::GlobalColor color)
    \overload

    Fills the rectangle at (\a x, \a y) of \a width by \a height with \a color.
*/

/*!
    \fn void QPainter::fillRect(int x, int y, int width, int height, Qt::BrushStyle style)
    \overload

    Fills the rectangle at (\a x, \a y) of \a width by \a height with a black brush of
    the given \a style.
*/

/*!
    Erases \a rect: it is filled with background() once setBackground() was called, and otherwise becomes
    transparent, or black on an image without alpha.
*/
void QPainter::eraseRect(const QRect &rect) {
    if (!d->active)
        return;
    if (d->state.backgroundSet) {
        fillRect(rect, d->state.background);
        return;
    }
    if (!d->simple()) {
        eraseRect(QRectF(rect));
        return;
    }
    d->fillDevice(d->devRect(rect.translated(d->state.translation)), QBrush(Qt::black), CompositionMode_Clear, 1.0);
}

/*!
    Draws \a point with the current pen.
*/
void QPainter::drawPoint(const QPoint &point) {
    if (!d->active)
        return;
    if (!d->simple()) {
        drawPoint(QPointF(point));
        return;
    }
    if (d->rasterPaths() && (d->scale != 1.0 || d->state.pen.width() > 1)) {
        drawPoint(QPointF(point));
        return;
    }
    const QPoint p = point + d->state.translation;
    if (d->scale == 1.0) {
        d->engine->drawPoints(&p, 1);
        return;
    }
    if (d->state.pen.style() == Qt::NoPen)
        return;
    const int half = (d->state.pen.width() - 1) / 2;
    const int pw = std::max(1, d->state.pen.width());
    d->fillDevice(d->devRect(QRect(p.x() - half, p.y() - half, pw, pw)), QBrush(d->state.pen.color()), d->state.mode,
                  d->state.opacity);
}

/*!
    \fn void QPainter::drawPoint(int x, int y)
    \overload

    Draws the point (\a x, \a y).
*/

/*!
    Draws \a line with the current pen.
*/
void QPainter::drawLine(const QLine &line) {
    if (!d->active)
        return;
    if (!d->simple() || (d->state.hints & Antialiasing) || Data::dashed(d->state.pen) ||
        d->state.pen.capStyle() == Qt::RoundCap) {
        drawLine(QLineF(line));
        return;
    }
    // The engine draws lines along the axes with pens of one pixel exactly; slanted lines, wider pens, flat caps and
    // devices of more pixels per unit go through the path, whose pixels are those Qt covers.
    if (d->rasterPaths() && (d->scale != 1.0 || d->state.pen.width() > 1 || d->state.pen.capStyle() == Qt::FlatCap ||
                             (line.x1() != line.x2() && line.y1() != line.y2()))) {
        drawLine(QLineF(line));
        return;
    }
    const QLine l = line.translated(d->state.translation);
    if (d->scale == 1.0) {
        d->engine->drawLines(&l, 1);
        return;
    }
    const QPen &pen = d->state.pen;
    if (pen.style() == Qt::NoPen)
        return;
    const int pw = std::max(1, pen.width());
    const int half = (pw - 1) / 2;
    if (l.y1() == l.y2() || l.x1() == l.x2()) {
        // Axis-aligned lines cover whole pixels of the painter's coordinates; keep them exact.
        const QRect covered =
            l.y1() == l.y2()
                ? QRect(std::min(l.x1(), l.x2()) - half, l.y1() - half, std::abs(l.x2() - l.x1()) + pw, pw)
                : QRect(l.x1() - half, std::min(l.y1(), l.y2()) - half, pw, std::abs(l.y2() - l.y1()) + pw);
        d->fillDevice(d->devRect(covered), QBrush(pen.color()), d->state.mode, d->state.opacity);
        return;
    }
    // Aim at the centres of the pixels that the line passes through.
    const auto centre = [&](const QPoint &p) {
        return QPoint(qRound((p.x() + 0.5) * d->scale - 0.5), qRound((p.y() + 0.5) * d->scale - 0.5));
    };
    const QLine device(centre(l.p1()), centre(l.p2()));
    d->engine->drawLines(&device, 1);
}

/*!
    \fn void QPainter::drawLine(const QPoint &p1, const QPoint &p2)
    \overload

    Draws a line from \a p1 to \a p2.
*/

/*!
    \fn void QPainter::drawLine(int x1, int y1, int x2, int y2)
    \overload

    Draws a line from (\a x1, \a y1) to (\a x2, \a y2).
*/

/*!
    Draws \a rect, outlined with the current pen and filled with the current
    brush. With a pen of width 1 the outline covers one pixel more to the
    right and below than the width and height of \a rect.
*/
void QPainter::drawRect(const QRect &rect) {
    if (!d->active)
        return;
    if (!d->simple() || Data::fancy(d->state.brush) || (d->state.hints & Antialiasing) || Data::dashed(d->state.pen) ||
        d->state.pen.joinStyle() == Qt::RoundJoin) {
        drawRect(QRectF(rect));
        return;
    }
    // The engine outlines with a pen of one pixel exactly; wider pens and devices of more pixels per unit go
    // through the outline of the stroke, which covers the pixels Qt covers.
    if (d->rasterPaths() && (d->scale != 1.0 || d->state.pen.width() > 1) && d->state.pen.style() != Qt::NoPen) {
        drawRect(QRectF(rect));
        return;
    }
    const QRect r = rect.translated(d->state.translation);
    if (d->scale == 1.0 || d->state.pen.style() == Qt::NoPen) {
        const QRect device = d->devRect(r);
        d->engine->drawRects(&device, 1);
        return;
    }
    // The outline of a rectangle lies half a pen width outside it; scale the area it covers and let
    // the engine stroke back inside that.
    const int pw = std::max(1, d->state.pen.width());
    const int half = (pw - 1) / 2;
    const QRect outer = d->devRect(QRect(r.x() - half, r.y() - half, r.width() + pw, r.height() + pw));
    const int devPw = d->devPenWidth(pw);
    const int devHalf = (devPw - 1) / 2;
    const QRect device(outer.x() + devHalf, outer.y() + devHalf, outer.width() - devPw, outer.height() - devPw);
    d->engine->drawRects(&device, 1);
}

/*!
    \fn void QPainter::drawRect(int x, int y, int width, int height)
    \overload

    Draws the rectangle at (\a x, \a y) of \a width by \a height.
*/

/*!
    Draws the ellipse that fits in \a rect, outlined with the current pen and
    filled with the current brush.
*/
void QPainter::drawEllipse(const QRect &rect) {
    if (!d->active)
        return;
    // On the raster engine the ellipse is a path, as in Qt: its pixels are those of the same ellipse given as a
    // QRectF.
    if (d->rasterPaths() || !d->simple() || Data::fancy(d->state.brush) || (d->state.hints & Antialiasing) ||
        Data::dashed(d->state.pen)) {
        drawEllipse(QRectF(rect));
        return;
    }
    d->engine->drawEllipse(d->devRect(rect.translated(d->state.translation)));
}

/*!
    \fn void QPainter::drawEllipse(int x, int y, int width, int height)
    \overload

    Draws the ellipse in the rectangle at (\a x, \a y) of \a width by
    \a height.
*/

/*!
    Draws \a image with its top left at \a point.
*/
void QPainter::drawImage(const QPoint &point, const QImage &image) { drawImage(point, image, QRect()); }

/*!
    \fn void QPainter::drawImage(int x, int y, const QImage &image)
    \overload

    Draws \a image with its top left at (\a x, \a y).
*/

/*!
    \fn void QPainter::drawPixmap(const QPoint &point, const QPixmap &pixmap)

    Draws \a pixmap with its top left corner at \a point.
*/

/*!
    \fn void QPainter::drawPixmap(int x, int y, const QPixmap &pixmap)

    \overload

    Draws \a pixmap with its top left corner at \a x, \a y.
*/

/*!
    \fn void QPainter::drawPixmap(const QRect &target, const QPixmap &pixmap, const QRect &source)

    \overload

    Draws the part \a source of \a pixmap, or all of it if \a source is null, scaled to fill \a target.
*/

/*!
    \fn void QPainter::drawPixmap(int x, int y, int width, int height, const QPixmap &pixmap)

    \overload

    Draws \a pixmap scaled to the rectangle at \a x, \a y of \a width by \a height.
*/

/*!
    \overload

    Draws the part \a source of \a image, scaled to fill \a target. A null
    \a source stands for the whole image. Scaling picks the nearest pixel.
*/
void QPainter::drawImage(const QRect &target, const QImage &image, const QRect &source) {
    if (!d->active || image.isNull())
        return;
    if (image.depth() != 32) { // the engines draw 32-bit pixels
        drawImage(target, image.convertToFormat(QImage::Format_RGB32), source);
        return;
    }
    if (!d->simple()) {
        drawImage(QRectF(target), image, QRectF(source));
        return;
    }
    d->engine->drawImage(d->devRect(target.translated(d->state.translation)), image, source);
}

/*!
    \overload

    Draws the part \a source of \a image with its top left at \a point, without
    scaling.
*/
void QPainter::drawImage(const QPoint &point, const QImage &image, const QRect &source) {
    const QRect src = source.isNull() ? image.rect() : source;
    const qreal ratio = image.devicePixelRatio();
    const QSize size = ratio == 1.0 ? src.size() : QSize(qRound(src.width() / ratio), qRound(src.height() / ratio));
    drawImage(QRect(point, size), image, src);
}

namespace {

// Draws the underline, overline and strike-out of `qfont` along a line of text `width` pixels wide, in the color of the
// pen, as a mask the engine fills.
void drawDecorations(QPaintEngine *engine, const QFont &qfont, const QFontEngine &font, int x, int baseline, int width,
                     const QPoint &offset) {
    if (width <= 0 || !(qfont.underline() || qfont.overline() || qfont.strikeOut()))
        return;
    const int thickness = std::max(1, font.ascent() / 14);
    const std::vector<uchar> mask(static_cast<std::size_t>(width) * static_cast<std::size_t>(thickness), 255);
    const auto line = [&](int y) {
        engine->drawAlphaMask(QPoint(x, y) + offset, mask.data(), width, thickness, width);
    };
    if (qfont.underline())
        line(baseline + std::max(1, font.descent() / 3));
    if (qfont.overline())
        line(baseline - font.ascent());
    if (qfont.strikeOut())
        line(baseline - font.ascent() / 3);
}

// Draws a line that needsShaping(): its glyphs in visual order, as shapeLine() places them.
void drawShapedLine(QPaintEngine *engine, QFontEngine &font, const QtPrivate::PlacedLine &line, const QPoint &offset,
                    const QFont *decorations) {
    const QtPrivate::ShapedLine shaped = QtPrivate::shapeLine(font, line.text);
    if (engine->type() == QPaintEngine::Pdf) {
        std::vector<QtPrivate::PdfGlyph> glyphs;
        glyphs.reserve(shaped.glyphs.size());
        for (const QtPrivate::LineGlyph &g : shaped.glyphs)
            glyphs.push_back({g.codePoint,
                              QPointF(offset.x() + line.x + static_cast<double>(g.x64) / 64.0,
                                      offset.y() + line.baseline - g.y64 / 64.0),
                              g.engine, g.index});
        static_cast<QtPrivate::PdfEngine *>(engine)->drawGlyphs(font, glyphs);
        return;
    }
    for (const QtPrivate::LineGlyph &g : shaped.glyphs) {
        const QGlyph &glyph =
            g.index >= 0 ? g.engine->glyphByIndex(static_cast<unsigned>(g.index)) : g.engine->glyph(g.codePoint);
        if (glyph.width <= 0 || glyph.height <= 0)
            continue;
        const QPoint topLeft(line.x + static_cast<int>((g.x64 + 32) >> 6) + glyph.left,
                             line.baseline - ((g.y64 + 32) >> 6) - glyph.top);
        engine->drawAlphaMask(topLeft + offset, glyph.bitmap.data(), glyph.width, glyph.height, glyph.stride);
    }
    if (decorations)
        drawDecorations(engine, *decorations, font, line.x, line.baseline, static_cast<int>((shaped.width64 + 32) >> 6),
                        offset);
}

void drawLineOfText(QPaintEngine *engine, QFontEngine &font, const QtPrivate::PlacedLine &line, const QPoint &offset,
                    const QFont *decorations = nullptr) {
    if (QtPrivate::needsShaping(line.text)) {
        drawShapedLine(engine, font, line, offset, decorations);
        return;
    }
    int pen64 = 0;
    char32_t previous = 0;
    if (engine->type() == QPaintEngine::Pdf) {
        // PDF gets the outlines, at the unrounded pen positions, so the text stays sharp when zoomed.
        std::vector<QtPrivate::PdfGlyph> glyphs;
        QtPrivate::forEachCodePoint(line.text, [&](char32_t cp) {
            if (cp < 0x20 && cp != '\t')
                return;
            pen64 += QtPrivate::kerning64(font, previous, cp);
            previous = cp;
            if (cp != '\t')
                glyphs.push_back({cp, QPointF(offset.x() + line.x + pen64 / 64.0, offset.y() + line.baseline)});
            pen64 += QtPrivate::advance64(font, cp);
        });
        static_cast<QtPrivate::PdfEngine *>(engine)->drawGlyphs(font, glyphs);
        return;
    }
    QtPrivate::forEachCodePoint(line.text, [&](char32_t cp) {
        if (cp < 0x20 && cp != '\t')
            return;
        pen64 += QtPrivate::kerning64(font, previous, cp);
        previous = cp;
        if (cp != '\t') {
            const QGlyph &g = font.glyph(cp);
            if (g.width > 0 && g.height > 0) {
                const QPoint topLeft(line.x + ((pen64 + 32) >> 6) + g.left, line.baseline - g.top);
                engine->drawAlphaMask(topLeft + offset, g.bitmap.data(), g.width, g.height, g.stride);
            }
        }
        pen64 += QtPrivate::advance64(font, cp);
    });
    if (decorations)
        drawDecorations(engine, *decorations, font, line.x, line.baseline, (pen64 + 32) >> 6, offset);
}

} // namespace

/*!
    Draws \a text with the current font and pen. \a position is the left end
    of the baseline of the first line. Each new line in \a text starts a line
    below the one before.

    \sa setFont(), QFontMetrics
*/
void QPainter::drawText(const QPoint &position, const QString &text) {
    if (!d->active || text.isEmpty())
        return;
    if (!d->simple()) {
        drawText(QPointF(position), text);
        return;
    }
    const std::shared_ptr<QFontEngine> font = QFontEngine::create(d->state.font, d->fontScale);
    const QtPrivate::TextBlock block =
        QtPrivate::layoutAtPoint(*font, d->devPoint(position + d->state.translation), text);
    for (const QtPrivate::PlacedLine &line : block.lines)
        drawLineOfText(d->engine, *font, line, QPoint(), &d->state.font);
}

/*!
    \fn void QPainter::drawText(int x, int y, const QString &text)
    \overload

    Draws \a text with the left end of the baseline at (\a x, \a y).
*/

/*!
    \overload

    Draws \a text in \a rectangle. The \a flags are Qt::AlignmentFlag values (left, right,
    centered, top, bottom) and Qt::TextFlag values (word wrap, single line, no clipping). Text
    is clipped to the rectangle unless Qt::TextDontClip is set. If \a boundingRect is not
    \c nullptr, it receives the rectangle that the text covers.

    \sa QFontMetrics::boundingRect()
*/
void QPainter::drawText(const QRect &rectangle, int flags, const QString &text, QRect *boundingRect) {
    if (!d->active)
        return;
    if (!d->simple()) {
        // Text is laid out in the bounding rectangle of the transformed one, upright.
        const QTransform t = d->user();
        const QRect mapped = t.mapRect(QRectF(rectangle)).toAlignedRect();
        {
            const Data::Upright upright(*d);
            drawText(mapped, flags, text, boundingRect);
        }
        if (boundingRect)
            *boundingRect = t.inverted().mapRect(QRectF(*boundingRect)).toAlignedRect();
        return;
    }
    const std::shared_ptr<QFontEngine> font = QFontEngine::create(d->state.font, d->fontScale);
    const QRect target = rectangle.translated(d->state.translation);
    const QtPrivate::TextBlock block = d->layoutText(*font, target, flags, text);
    if (boundingRect)
        *boundingRect = d->logicalRect(block.bounds).translated(-d->state.translation);
    if (text.isEmpty())
        return;
    const Data::State saved = d->state;
    if (!(flags & Qt::TextDontClip)) {
        d->state.clip = d->state.clipping ? d->state.clip.intersected(target) : QRegion(target);
        d->state.clipping = true;
        d->sync();
    }
    for (const QtPrivate::PlacedLine &line : block.lines)
        drawLineOfText(d->engine, *font, line, QPoint(), &d->state.font);
    d->state = saved;
    d->sync();
}

/*!
    \fn void QPainter::drawText(int x, int y, int width, int height, int flags, const QString &text, QRect *boundingRect)
    \overload

    Draws \a text in the rectangle at (\a x, \a y) of \a width by \a height.
*/

/*!
    Returns the rectangle that drawText() covers for \a text in \a rectangle with the given
    \a flags, using the current font.
*/
QRect QPainter::boundingRect(const QRect &rectangle, int flags, const QString &text) {
    const std::shared_ptr<QFontEngine> font = QFontEngine::create(d->state.font, d->fontScale);
    return d->logicalRect(d->layoutText(*font, rectangle, flags, text).bounds);
}

/*!
    \fn QRect QPainter::boundingRect(int x, int y, int w, int h, int flags, const QString &text)
    \overload

    Returns the rectangle that drawText() covers for \a text in the rectangle at (\a x, \a y) of
    \a w by \a h.
*/

/*!
    Sets the background brush to \a brush: what eraseRect() fills with, and what fills behind text and patterned
    brushes in Qt::OpaqueMode.

    \sa background(), setBackgroundMode()
*/
void QPainter::setBackground(const QBrush &brush) {
    d->state.background = brush;
    d->state.backgroundSet = true;
}

/*!
    Returns the background brush: white unless setBackground() changed it.

    \sa setBackground()
*/
const QBrush &QPainter::background() const { return d->state.background; }

/*!
    Sets whether the background is filled behind text and patterned brushes to \a mode.

    \sa backgroundMode(), setBackground()
*/
void QPainter::setBackgroundMode(Qt::BGMode mode) { d->state.backgroundMode = mode; }

/*!
    Returns whether the background is filled behind text and patterned brushes: Qt::TransparentMode unless
    setBackgroundMode() changed it.
*/
Qt::BGMode QPainter::backgroundMode() const { return d->state.backgroundMode; }

/*!
    Sets the origin of patterned and textured brushes to \a position.

    \sa brushOrigin()
*/
void QPainter::setBrushOrigin(const QPointF &position) { d->state.brushOrigin = position; }

/*!
    Returns the origin of patterned and textured brushes, (0, 0) unless setBrushOrigin() changed it.
*/
QPoint QPainter::brushOrigin() const { return d->state.brushOrigin.toPoint(); }

/*!
    Sets the layout direction of text to \a direction.

    \sa layoutDirection()
*/
void QPainter::setLayoutDirection(Qt::LayoutDirection direction) { d->state.layoutDirection = direction; }

/*!
    Returns the layout direction of text: Qt::LayoutDirectionAuto unless setLayoutDirection() changed it.
*/
Qt::LayoutDirection QPainter::layoutDirection() const { return d->state.layoutDirection; }

/*!
    Marks the start of drawing with native graphics calls, such as OpenGL, between QPainter calls.

    \sa endNativePainting()
*/
void QPainter::beginNativePainting() {}

/*!
    Marks the end of drawing with native graphics calls.

    \sa beginNativePainting()
*/
void QPainter::endNativePainting() {}

/*!
    Returns the information about the painter's current font.

    \sa fontMetrics(), font()
*/
QFontInfo QPainter::fontInfo() const { return QFontInfo(font()); }

/*!
    \overload

    Draws the part \a source of \a image, or all of it if \a source is null, with its top left at \a point.
*/
void QPainter::drawImage(const QPointF &point, const QImage &image, const QRectF &source) {
    if (image.isNull())
        return;
    const QRectF src = source.isNull() ? QRectF(image.rect()) : source;
    const qreal ratio = image.devicePixelRatio() > 0 ? image.devicePixelRatio() : 1.0;
    drawImage(QRectF(point, QSizeF(src.width() / ratio, src.height() / ratio)), image, src);
}

/*!
    \overload

    Draws the part of \a image at (\a sx, \a sy) of \a sw by \a sh pixels with its top left at (\a x, \a y). A
    negative \a sw or \a sh reaches to the right or bottom edge of the image.
*/
void QPainter::drawImage(int x, int y, const QImage &image, int sx, int sy, int sw, int sh) {
    if (image.isNull())
        return;
    const QRect source(sx, sy, sw < 0 ? image.width() - sx : sw, sh < 0 ? image.height() - sy : sh);
    drawImage(QPoint(x, y), image, source);
}

/*!
    Fills \a rectangle with copies of \a pixmap side by side, starting from the point \a position of the pixmap at
    the top left corner of \a rectangle.
*/
void QPainter::drawTiledPixmap(const QRectF &rectangle, const QPixmap &pixmap, const QPointF &position) {
    if (!d->active || pixmap.isNull() || rectangle.isEmpty())
        return;
    const QSizeF tile = pixmap.deviceIndependentSize();
    if (tile.width() <= 0 || tile.height() <= 0)
        return;
    qreal startX = rectangle.left() - std::fmod(position.x(), tile.width());
    qreal startY = rectangle.top() - std::fmod(position.y(), tile.height());
    if (startX > rectangle.left())
        startX -= tile.width();
    if (startY > rectangle.top())
        startY -= tile.height();
    const int columns = static_cast<int>(std::ceil((rectangle.right() - startX) / tile.width()));
    const int rows = static_cast<int>(std::ceil((rectangle.bottom() - startY) / tile.height()));
    save();
    setClipRect(rectangle, Qt::IntersectClip);
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column)
            drawPixmap(QPointF(startX + column * tile.width(), startY + row * tile.height()), pixmap);
    restore();
}

/*!
    \since 4.7

    Draws \a staticText with its top left at \a topLeftPosition, laid out with the painter's font.

    \sa QStaticText
*/
void QPainter::drawStaticText(const QPointF &topLeftPosition, const QStaticText &staticText) {
    if (!d->active || staticText.text().isEmpty())
        return;
    QtPrivate::drawStaticText(this, topLeftPosition, staticText);
}

/*!
    \overload

    Returns the rectangle that drawText() covers for \a text in \a rectangle with the given \a flags, using the
    current font. The rectangle is rounded out to whole pixels first.
*/
QRectF QPainter::boundingRect(const QRectF &rectangle, int flags, const QString &text) {
    return QRectF(boundingRect(rectangle.toAlignedRect(), flags, text));
}

/*!
    \overload

    Returns the rectangle that drawText() covers for \a text in \a rectangle laid out as \a option says.
*/
QRectF QPainter::boundingRect(const QRectF &rectangle, const QString &text, const QTextOption &option) {
    int flags = static_cast<int>(option.alignment());
    if (option.wrapMode() != QTextOption::NoWrap)
        flags |= Qt::TextWordWrap;
    return boundingRect(rectangle, flags, text);
}

/*!
    \fn void QPainter::drawPixmap(const QPointF &point, const QPixmap &pixmap, const QRectF &source)
    \overload

    Draws the part \a source of \a pixmap with its top left at \a point.
*/

/*!
    \fn void QPainter::drawPixmap(const QPoint &point, const QPixmap &pixmap, const QRect &source)
    \overload

    Draws the part \a source of \a pixmap with its top left at \a point.
*/

/*!
    \fn void QPainter::drawPixmap(int x, int y, const QPixmap &pixmap, int sx, int sy, int sw, int sh)
    \overload

    Draws the part of \a pixmap at (\a sx, \a sy) of \a sw by \a sh pixels with its top left at (\a x, \a y).
*/

/*!
    \fn void QPainter::drawPixmap(int x, int y, int w, int h, const QPixmap &pixmap, int sx, int sy, int sw, int sh)
    \overload

    Draws the part of \a pixmap at (\a sx, \a sy) of \a sw by \a sh pixels scaled to fill the rectangle at
    (\a x, \a y) of \a w by \a h.
*/

/*!
    \fn void QPainter::drawTiledPixmap(const QRect &rectangle, const QPixmap &pixmap, const QPoint &position)
    \overload

    Fills \a rectangle with copies of \a pixmap, starting from its point \a position.
*/

/*!
    \fn void QPainter::drawTiledPixmap(int x, int y, int width, int height, const QPixmap &pixmap, int sx, int sy)
    \overload

    Fills the rectangle at (\a x, \a y) of \a width by \a height with copies of \a pixmap, starting from its
    point (\a sx, \a sy).
*/

/*!
    \fn void QPainter::drawStaticText(const QPoint &topLeftPosition, const QStaticText &staticText)
    \overload

    Draws \a staticText with its top left at \a topLeftPosition.
*/

/*!
    \fn void QPainter::drawStaticText(int left, int top, const QStaticText &staticText)
    \overload

    Draws \a staticText with its top left at (\a left, \a top).
*/

// ---- Floating-point coordinates, paths and transformations ----

/*!
    \overload

    Fills \a rect with \a brush, leaving the pen and the current brush alone.
*/
void QPainter::fillRect(const QRectF &rect, const QBrush &brush) {
    if (!d->active || brush.style() == Qt::NoBrush)
        return;
    QPainterPath path;
    path.addRect(rect);
    d->drawPath(path, QPen(Qt::NoPen), brush);
}

/*!
    \fn void QPainter::fillRect(const QRectF &rect, const QColor &color)
    \overload

    Fills \a rect with \a color.
*/

/*!
    \fn void QPainter::fillRect(const QRectF &rect, Qt::GlobalColor color)
    \overload

    Fills \a rect with \a color.
*/

/*!
    \overload

    Erases \a rect: it becomes transparent, or black on an image without alpha.
*/
void QPainter::eraseRect(const QRectF &rect) {
    if (!d->active)
        return;
    const CompositionMode mode = d->state.mode;
    d->state.mode = CompositionMode_Clear;
    fillRect(rect, QBrush(Qt::black));
    d->state.mode = mode;
    d->sync();
}

/*!
    Fills \a path with the current brush and strokes it with the current pen, through the transformation.
    With the Antialiasing render hint, edges are smooth.

    \sa fillPath(), strokePath(), setRenderHint()
*/
void QPainter::drawPath(const QPainterPath &path) {
    if (d->active)
        d->drawPath(path, d->state.pen, d->state.brush);
}

/*!
    Fills \a path with \a brush, without an outline.
*/
void QPainter::fillPath(const QPainterPath &path, const QBrush &brush) {
    if (d->active && brush.style() != Qt::NoBrush)
        d->drawPath(path, QPen(Qt::NoPen), brush);
}

/*!
    Draws the outline of \a path with \a pen, without filling it.
*/
void QPainter::strokePath(const QPainterPath &path, const QPen &pen) {
    if (d->active && pen.style() != Qt::NoPen)
        d->drawPath(path, pen, QBrush());
}

/*!
    \overload

    Draws \a point as a dot the width of the pen: round with Qt::RoundCap, square otherwise.
*/
void QPainter::drawPoint(const QPointF &point) { drawPoints(&point, 1); }

/*!
    Draws the \a pointCount points in \a points.
*/
void QPainter::drawPoints(const QPointF *points, int pointCount) {
    if (!d->active || !points || pointCount <= 0)
        return;
    const QPen &pen = d->state.pen;
    if (pen.style() == Qt::NoPen)
        return;
    const qreal w = pen.widthF() > 0 ? pen.widthF() : 1.0;
    const bool aliased = !(d->state.hints & Antialiasing);
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    const QTransform toDevice = d->toDevice();
    if (aliased && pen.capStyle() != Qt::RoundCap && toDevice.type() <= QTransform::TxScale) {
        // An aliased square covers the pixels whose centres it covers, as in Qt: its edges, in device pixels, are
        // rounded halves up. A cosmetic pen is as wide as that many device pixels.
        bool invertible = false;
        const QTransform back = toDevice.inverted(&invertible);
        const qreal sx = std::fabs(toDevice.m11()), sy = std::fabs(toDevice.m22());
        const qreal wx = pen.isCosmetic() ? w : w * sx, wy = pen.isCosmetic() ? w : w * sy;
        const auto edge = [](qreal v) { return std::floor(v + 0.5); };
        for (int i = 0; invertible && i < pointCount; ++i) {
            const QPointF c = toDevice.map(points[i]);
            const qreal left = edge(c.x() - wx / 2.0), top = edge(c.y() - wy / 2.0);
            const qreal right = std::max(left + 1.0, edge(c.x() + wx / 2.0));
            const qreal bottom = std::max(top + 1.0, edge(c.y() + wy / 2.0));
            path.addRect(back.mapRect(QRectF(QPointF(left, top), QPointF(right, bottom))));
        }
        if (invertible) {
            d->drawPath(path, QPen(Qt::NoPen), pen.brush());
            return;
        }
    }
    // Aliased points cover the pixel whose top left corner is the point, as integer drawing does.
    const qreal shift = aliased ? 0.5 : 0.0;
    for (int i = 0; i < pointCount; ++i) {
        const QPointF c = points[i] + QPointF(shift, shift);
        if (pen.capStyle() == Qt::RoundCap)
            path.addEllipse(c, w / 2.0, w / 2.0);
        else
            path.addRect(QRectF(c.x() - w / 2.0, c.y() - w / 2.0, w, w));
    }
    d->drawPath(path, QPen(Qt::NoPen), pen.brush());
}

/*!
    \overload

    Draws the \a pointCount points in \a points.
*/
void QPainter::drawPoints(const QPoint *points, int pointCount) {
    if (!points || pointCount <= 0)
        return;
    if (d->simple()) {
        for (int i = 0; i < pointCount; ++i)
            drawPoint(points[i]);
        return;
    }
    QPolygonF p;
    for (int i = 0; i < pointCount; ++i)
        p.append(QPointF(points[i]));
    drawPoints(p.constData(), pointCount);
}

/*!
    \fn void QPainter::drawPoints(const QPolygonF &points)
    \overload
    Draws \a points.
*/

/*!
    \fn void QPainter::drawPoints(const QPolygon &points)
    \overload
    Draws \a points.
*/

/*!
    \overload

    Draws \a line with the current pen, through the transformation.
*/
void QPainter::drawLine(const QLineF &line) { drawLines(&line, 1); }

/*!
    \fn void QPainter::drawLine(const QPointF &p1, const QPointF &p2)
    \overload
    Draws a line from \a p1 to \a p2.
*/

/*!
    Draws the \a lineCount lines in \a lines.
*/
void QPainter::drawLines(const QLineF *lines, int lineCount) {
    if (!d->active || !lines || lineCount <= 0 || d->state.pen.style() == Qt::NoPen)
        return;
    QPainterPath path;
    for (int i = 0; i < lineCount; ++i) {
        path.moveTo(lines[i].p1());
        path.lineTo(lines[i].p2());
    }
    d->drawPath(path, d->state.pen, QBrush());
}

/*!
    \overload

    Draws the \a lineCount lines in \a lines.
*/
void QPainter::drawLines(const QLine *lines, int lineCount) {
    if (!lines)
        return;
    for (int i = 0; i < lineCount; ++i)
        drawLine(lines[i]);
}

/*!
    \fn void QPainter::drawLines(const QList<QLineF> &lines)
    \overload
    Draws \a lines.
*/

/*!
    \fn void QPainter::drawLines(const QList<QLine> &lines)
    \overload
    Draws \a lines.
*/

/*!
    \overload

    Draws \a rect, filled with the brush and outlined with the pen, through the transformation.
*/
void QPainter::drawRect(const QRectF &rect) { drawRects(&rect, 1); }

/*!
    Draws the \a rectCount rectangles in \a rects.
*/
void QPainter::drawRects(const QRectF *rects, int rectCount) {
    if (!d->active || !rects || rectCount <= 0)
        return;
    QPainterPath path;
    for (int i = 0; i < rectCount; ++i)
        path.addRect(rects[i]);
    d->drawPath(path, d->state.pen, d->state.brush);
}

/*!
    \overload

    Draws the \a rectCount rectangles in \a rects.
*/
void QPainter::drawRects(const QRect *rects, int rectCount) {
    if (!rects)
        return;
    for (int i = 0; i < rectCount; ++i)
        drawRect(rects[i]);
}

/*!
    \fn void QPainter::drawRects(const QList<QRectF> &rects)
    \overload
    Draws \a rects.
*/

/*!
    \fn void QPainter::drawRects(const QList<QRect> &rects)
    \overload
    Draws \a rects.
*/

/*!
    Draws \a rect with corners rounded by \a xRadius and \a yRadius, in units or, with \a mode
    Qt::RelativeSize, in percent of half the width and height.
*/
void QPainter::drawRoundedRect(const QRectF &rect, qreal xRadius, qreal yRadius, Qt::SizeMode mode) {
    if (!d->active)
        return;
    QPainterPath path;
    path.addRoundedRect(rect, xRadius, yRadius, mode);
    d->drawPath(path, d->state.pen, d->state.brush);
}

/*!
    \fn void QPainter::drawRoundedRect(int x, int y, int w, int h, qreal xRadius, qreal yRadius, Qt::SizeMode mode)
    \overload
    Draws the rectangle at (\a x, \a y) of \a w by \a h with corners rounded by \a xRadius and \a yRadius
    in the given \a mode.
*/

/*!
    \fn void QPainter::drawRoundedRect(const QRect &rect, qreal xRadius, qreal yRadius, Qt::SizeMode mode)
    \overload
    Draws \a rect with corners rounded by \a xRadius and \a yRadius in the given \a mode.
*/

/*!
    \overload

    Draws the ellipse that fits in \a rect, through the transformation.
*/
void QPainter::drawEllipse(const QRectF &rect) {
    if (!d->active)
        return;
    QPainterPath path;
    path.addEllipse(rect);
    d->drawPath(path, d->state.pen, d->state.brush);
}

/*!
    \fn void QPainter::drawEllipse(const QPointF &center, qreal rx, qreal ry)
    \overload
    Draws the ellipse at \a center with the radii \a rx and \a ry.
*/

/*!
    \fn void QPainter::drawEllipse(const QPoint &center, int rx, int ry)
    \overload
    Draws the ellipse at \a center with the radii \a rx and \a ry.
*/

/*!
    Draws the arc of the ellipse that fits in \a rectangle, from \a startAngle for \a spanAngle, both in
    sixteenths of a degree, counterclockwise from 3 o'clock. The pen draws it; the brush is not used.
*/
void QPainter::drawArc(const QRectF &rectangle, int startAngle, int spanAngle) {
    if (!d->active)
        return;
    QPainterPath path;
    path.arcMoveTo(rectangle, startAngle / 16.0);
    path.arcTo(rectangle, startAngle / 16.0, spanAngle / 16.0);
    d->drawPath(path, d->state.pen, QBrush());
}

/*!
    \fn void QPainter::drawArc(const QRect &rectangle, int startAngle, int spanAngle)
    \overload
    Draws the arc of the ellipse in \a rectangle from \a startAngle for \a spanAngle sixteenths of a degree.
*/

/*!
    \fn void QPainter::drawArc(int x, int y, int width, int height, int startAngle, int spanAngle)
    \overload
    Draws the arc of the ellipse in the rectangle at (\a x, \a y) of \a width by \a height, from
    \a startAngle for \a spanAngle sixteenths of a degree.
*/

/*!
    Draws the pie of the ellipse that fits in \a rectangle, from \a startAngle for \a spanAngle, in
    sixteenths of a degree: the arc and the lines to the center, filled with the brush.
*/
void QPainter::drawPie(const QRectF &rectangle, int startAngle, int spanAngle) {
    if (!d->active)
        return;
    QPainterPath path;
    path.moveTo(rectangle.center());
    path.arcTo(rectangle, startAngle / 16.0, spanAngle / 16.0);
    path.closeSubpath();
    d->drawPath(path, d->state.pen, d->state.brush);
}

/*!
    \fn void QPainter::drawPie(const QRect &rectangle, int startAngle, int spanAngle)
    \overload
    Draws the pie of the ellipse in \a rectangle from \a startAngle for \a spanAngle.
*/

/*!
    \fn void QPainter::drawPie(int x, int y, int width, int height, int startAngle, int spanAngle)
    \overload
    Draws the pie of the ellipse in the rectangle at (\a x, \a y) of \a width by \a height, from
    \a startAngle for \a spanAngle.
*/

/*!
    Draws the chord of the ellipse that fits in \a rectangle, from \a startAngle for \a spanAngle, in
    sixteenths of a degree: the arc closed by a straight line, filled with the brush.
*/
void QPainter::drawChord(const QRectF &rectangle, int startAngle, int spanAngle) {
    if (!d->active)
        return;
    QPainterPath path;
    path.arcMoveTo(rectangle, startAngle / 16.0);
    path.arcTo(rectangle, startAngle / 16.0, spanAngle / 16.0);
    path.closeSubpath();
    d->drawPath(path, d->state.pen, d->state.brush);
}

/*!
    \fn void QPainter::drawChord(const QRect &rectangle, int startAngle, int spanAngle)
    \overload
    Draws the chord of the ellipse in \a rectangle from \a startAngle for \a spanAngle.
*/

/*!
    \fn void QPainter::drawChord(int x, int y, int width, int height, int startAngle, int spanAngle)
    \overload
    Draws the chord of the ellipse in the rectangle at (\a x, \a y) of \a width by \a height, from
    \a startAngle for \a spanAngle.
*/

/*!
    Draws the open line through the \a pointCount points in \a points.
*/
void QPainter::drawPolyline(const QPointF *points, int pointCount) {
    if (!d->active || !points || pointCount < 2)
        return;
    QPainterPath path;
    path.moveTo(points[0]);
    for (int i = 1; i < pointCount; ++i)
        path.lineTo(points[i]);
    d->drawPath(path, d->state.pen, QBrush());
}

/*!
    \overload

    Draws the open line through the \a pointCount points in \a points.
*/
void QPainter::drawPolyline(const QPoint *points, int pointCount) {
    if (!points || pointCount < 2)
        return;
    QPolygonF p;
    for (int i = 0; i < pointCount; ++i)
        p.append(QPointF(points[i]));
    drawPolyline(p.constData(), pointCount);
}

/*!
    \fn void QPainter::drawPolyline(const QPolygonF &polyline)
    \overload
    Draws \a polyline.
*/

/*!
    \fn void QPainter::drawPolyline(const QPolygon &polyline)
    \overload
    Draws \a polyline.
*/

/*!
    Draws the polygon of the \a pointCount points in \a points, closed, filled with the brush by
    \a fillRule and outlined with the pen.
*/
void QPainter::drawPolygon(const QPointF *points, int pointCount, Qt::FillRule fillRule) {
    if (!d->active || !points || pointCount < 2)
        return;
    QPainterPath path;
    path.setFillRule(fillRule);
    path.moveTo(points[0]);
    for (int i = 1; i < pointCount; ++i)
        path.lineTo(points[i]);
    path.closeSubpath();
    d->drawPath(path, d->state.pen, d->state.brush);
}

/*!
    \overload

    Draws the polygon of the \a pointCount points in \a points, filled by \a fillRule.
*/
void QPainter::drawPolygon(const QPoint *points, int pointCount, Qt::FillRule fillRule) {
    if (!points || pointCount < 2)
        return;
    QPolygonF p;
    for (int i = 0; i < pointCount; ++i)
        p.append(QPointF(points[i]));
    drawPolygon(p.constData(), pointCount, fillRule);
}

/*!
    \fn void QPainter::drawPolygon(const QPolygonF &points, Qt::FillRule fillRule)
    \overload
    Draws the polygon \a points, filled by \a fillRule.
*/

/*!
    \fn void QPainter::drawPolygon(const QPolygon &points, Qt::FillRule fillRule)
    \overload
    Draws the polygon \a points, filled by \a fillRule.
*/

/*!
    \fn void QPainter::drawConvexPolygon(const QPointF *points, int pointCount)
    Draws the convex polygon of the \a pointCount points in \a points.
*/

/*!
    \fn void QPainter::drawConvexPolygon(const QPoint *points, int pointCount)
    \overload
    Draws the convex polygon of the \a pointCount points in \a points.
*/

/*!
    \fn void QPainter::drawConvexPolygon(const QPolygonF &polygon)
    \overload
    Draws the convex \a polygon.
*/

/*!
    \fn void QPainter::drawConvexPolygon(const QPolygon &polygon)
    \overload
    Draws the convex \a polygon.
*/

/*!
    \overload

    Draws \a image with its top left at \a point, through the transformation.
*/
void QPainter::drawImage(const QPointF &point, const QImage &image) {
    const qreal ratio = image.devicePixelRatio() > 0 ? image.devicePixelRatio() : 1.0;
    drawImage(QRectF(point, QSizeF(image.width() / ratio, image.height() / ratio)), image, QRectF());
}

/*!
    \overload

    Draws the part \a source of \a image, or all of it if \a source is null, scaled to fill \a target.
    Under a transformation that rotates, shears or mirrors, the image is transformed with it.
*/
void QPainter::drawImage(const QRectF &target, const QImage &image, const QRectF &source) {
    if (!d->active || image.isNull() || target.isEmpty())
        return;
    if (image.depth() != 32) {
        drawImage(target, image.convertToFormat(QImage::Format_RGB32), source);
        return;
    }
    const QTransform toDevice = d->toDevice();
    // Rotated, sheared and mirrored images need the transformation; mapRect() would draw them upright.
    if (toDevice.type() > QTransform::TxScale || toDevice.m11() < 0 || toDevice.m22() < 0) {
        d->engine->drawTransformedImage(target, image, source.isNull() ? QRectF(image.rect()) : source);
        return;
    }
    const QRect src = source.isNull() ? image.rect() : source.toAlignedRect();
    const QRectF exact = toDevice.mapRect(target);
    // A smooth scale samples between the pixels, as Qt does; the raster engine does that for transformed images.
    if ((d->state.hints & SmoothPixmapTransform) && d->engine->type() == QPaintEngine::Raster &&
        (std::abs(exact.width() - src.width()) > 0.01 || std::abs(exact.height() - src.height()) > 0.01)) {
        d->engine->drawTransformedImage(target, image, source.isNull() ? QRectF(image.rect()) : source);
        return;
    }
    const QRect device = exact.toRect();
    if (device.isEmpty())
        return;
    d->engine->drawImage(device, image, src);
}

/*!
    \fn void QPainter::drawPixmap(const QPointF &point, const QPixmap &pixmap)
    \overload
    Draws \a pixmap with its top left at \a point.
*/

/*!
    \fn void QPainter::drawPixmap(const QRectF &target, const QPixmap &pixmap, const QRectF &source)
    \overload
    Draws the part \a source of \a pixmap scaled to fill \a target.
*/

/*!
    \overload

    Draws \a text with the left end of its baseline at \a position, mapped by the transformation. The
    glyphs are drawn upright: the transformation moves the text and scales its size, but does not rotate it.
*/
void QPainter::drawText(const QPointF &position, const QString &text) {
    if (!d->active || text.isEmpty())
        return;
    const QPointF p = d->user().map(position);
    const Data::Upright upright(*d);
    drawText(QPoint(qRound(p.x()), qRound(p.y())), text);
}

/*!
    \overload

    Draws \a text in \a rectangle with \a flags, as the QRect version does. If \a boundingRect is not
    \c nullptr, it receives the rectangle that the text covers.
*/
void QPainter::drawText(const QRectF &rectangle, int flags, const QString &text, QRectF *boundingRect) {
    QRect covered;
    // The edges are rounded to the nearest pixel in device space, after the transformation, as Qt places text drawn
    // in a real-valued rectangle, so that a rectangle moved by a fraction and a translation by the same fraction draw
    // the same, and a rectangle that differs by rounding error draws the same.
    const QTransform t = d->user();
    const QRectF mapped = t.mapRect(rectangle);
    const int left = qRound(mapped.left()), top = qRound(mapped.top());
    const QRect device(QPoint(left, top),
                       QSize(qMax(0, qRound(mapped.right()) - left), qMax(0, qRound(mapped.bottom()) - top)));
    if (d->simple()) {
        drawText(device.translated(-QPoint(static_cast<int>(t.dx()), static_cast<int>(t.dy()))), flags, text,
                 boundingRect ? &covered : nullptr);
    } else {
        const Data::Upright upright(*d);
        drawText(device, flags, text, boundingRect ? &covered : nullptr);
        if (boundingRect && !covered.isNull()) {
            *boundingRect = t.inverted().mapRect(QRectF(covered));
            return;
        }
    }
    if (boundingRect)
        *boundingRect = QRectF(covered);
}

/*!
    \overload
    \since 6.0

    Draws \a text in \a rectangle with the alignment of \a option, wrapped at
    word boundaries unless its wrap mode is QTextOption::NoWrap. The text is
    clipped to the rectangle.

    \sa QTextOption
*/
void QPainter::drawText(const QRectF &rectangle, const QString &text, const QTextOption &option) {
    int flags = static_cast<int>(option.alignment());
    if (option.wrapMode() != QTextOption::NoWrap)
        flags |= Qt::TextWordWrap;
    drawText(rectangle, flags, text);
}

/*!
    \class QPainterStateGuard
    \inmodule NtGui
    \since 6.9
    \brief The QPainterStateGuard is a RAII convenience class for balanced QPainter::save() and QPainter::restore()
    calls.

    A guard saves the state of a painter when it is made and restores it when it goes out of scope, however the
    function returns:

    \code
    void Dial::paintNeedle(QPainter *painter) {
        QPainterStateGuard guard(painter);
        painter->rotate(m_angle);
        painter->drawLine(0, 0, 0, -m_length);
    }
    \endcode

    \differences
    None.
    \enddifferences

    \sa QPainter::save()
*/
