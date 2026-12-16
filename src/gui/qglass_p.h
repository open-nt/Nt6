// MIT License - see LICENSE
#pragma once

#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtGui/qcolor.h>

class QImage;
class QPainter;

// The glass material of Nt's Liquid Glass styles (doc/internal/glass-style-plan.md): a shape that blurs, bends and
// tints what lies under it. It is drawn by the CPU from the pixels already painted on the device, so that it works on
// every platform that Nt has, the offscreen one of the tests included.
namespace QtPrivate {

struct GlassOptions {
    // Over the blurred backdrop. Its alpha is how much of it covers the backdrop: a little for clear glass, more for
    // frosted glass, and an accent color for the prominent kind.
    QColor tint = QColor(255, 255, 255, 40);
    // The radius of the blur in logical pixels (about the standard deviation of a Gaussian).
    double blur = 10;
    // The width of the rim that bends the backdrop, in logical pixels, and how far, as a part of that width, the
    // backdrop is pulled in from the very edge. 0 bends nothing.
    double lens = 10;
    double refraction = 0.45;
    // How much more colorful the backdrop is through the glass (1 leaves it).
    double saturation = 1.5;
    // The light on the rim, brightest toward the top left: 0 for none, 1 for a bright one.
    double rimLight = 0.6;
    // A soft shadow under floating glass (invalid for none), how far it spreads and how far down it falls, in
    // logical pixels. It is drawn inside the rectangle that the painter may paint, so leave room around the shape.
    QColor shadow;
    double shadowSpread = 6;
    double shadowDrop = 2;
    // What the shape is filled with where there is no backdrop to read: off a raster device, under a rotation or a
    // shear, and for a window of its own (a menu) that is given no backdrop. Invalid: the tint made opaque on the
    // color of the window under the glass, light or dark as `dark` says.
    QColor fallback;
    bool dark = false;
};

struct GlassResult {
    // Whether the backdrop was read; otherwise the fallback was drawn.
    bool sampled = false;
    // The mean relative luminance of the glass as drawn, 0 to 1, which decides whether what is on it is drawn light
    // or dark.
    double luminance = 0;
};

// Draws a shape of glass: `rect` with corners of `radius` (half the shorter side or more makes a capsule), in the
// coordinates of `painter`. The backdrop is what the device of the painter holds under the shape; when `backdrop` is
// given, it is that image instead, with `backdropOrigin` the place of its top left corner in the device's pixels (a
// menu passes the window it opens over).
GlassResult drawGlass(QPainter *painter, const QRectF &rect, double radius, const GlassOptions &options,
                      const QImage *backdrop = nullptr, QPoint backdropOrigin = QPoint());

// The relative luminance of `color` (WCAG), 0 to 1, without its alpha.
double glassLuminance(const QColor &color);

// Whether text and marks on glass of luminance `luminance` are drawn dark, with a band of hysteresis around the middle
// so that they do not flicker over busy content: `wasDark` is the last choice.
bool glassWantsDarkContent(double luminance, bool wasDark);

// The image of `image` blurred with three box passes of `radius` pixels each way (about a Gaussian of that standard
// deviation). Exposed for the tests.
QImage glassBlur(const QImage &image, double radius);

} // namespace QtPrivate
