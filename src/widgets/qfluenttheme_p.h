// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qimage.h>
#include <QtGui/qpalette.h>

// The tokens of the Fluent style (the style "windows11"): colors and sizes of the Windows 11 look. The plan is
// doc/internal/fluent-style-plan.md. The numbers are those that the public Fluent 2 and WinUI documentation gives
// (the theme resources of WinUI 3 for light and dark, in 8-digit #AARRGGBB form, and its control sizes); only numbers
// are used.
struct QHighContrastColors;

namespace QtPrivate {

// The colors of one appearance. Many are translucent and belong on top of the window or a surface, as in Fluent.
struct FluentColors {
    // Surfaces
    QColor window;  // the solid fallback of Mica
    QColor card;    // content on the window: tab pages, group boxes, list views
    QColor popover; // menus, flyouts and tool tips (the solid fallback of Acrylic)
    // Text
    QColor text, secondaryText, tertiaryText, disabledText;
    // Controls
    QColor control, controlHover, controlPressed, controlDisabled;
    QColor controlStroke;       // the edge of a control, and its top
    QColor controlStrokeBottom; // the bottom edge, which is darker: the control stands up
    QColor strongStroke;        // the edge of check boxes, radio buttons and switches
    QColor field, fieldHover, fieldFocus;
    QColor subtle, subtleHover, subtlePressed; // controls that have no fill until the pointer comes
    QColor divider;
    // The accent and what is drawn on it
    QColor accent, accentHover, accentPressed, accentDisabled;
    QColor onAccent, onAccentDisabled;
    QColor accentText; // the accent as text, on the surfaces
    // The mark that shows keyboard focus: an outer and an inner line
    QColor focusOuter, focusInner;
    QColor critical;
    // The text on controlHover, subtleHover and the fills of selections: the text, except in high contrast, where those
    // fills are the highlight and the text on them is the highlighted text.
    QColor onHover;
    // The edge of a control in high contrast, and its width (0 elsewhere: the edges are the strokes above).
    QColor border;
    int borderWidth = 0;
    bool highContrast = false;
};

// The accent of a Windows installation that did not choose one.
QColor fluentDefaultAccent();

// The WCAG contrast ratio of two opaque colors, 1 to 21.
double fluentContrast(const QColor &a, const QColor &b);

// `top` painted over the opaque color `bottom`.
QColor fluentOver(const QColor &top, const QColor &bottom);

// The colors for a light or a dark theme with the accent `accent` (the default one if invalid). The accent is
// lightened or darkened as far as text on it, and the accent as text, need to be legible (4.5:1).
FluentColors fluentColors(bool dark, const QColor &accent);

// The colors of a high contrast theme, which is made of the eight colors that the system gives (see
// QHighContrastColors) and nothing else: no translucent color, edges of 2 pixels in the text color of the control, the
// highlight as the accent, the hot light for what the pointer is over, and every pair of text and background at least
// as contrasting as the theme's own colors are.
FluentColors fluentHighContrastColors(const QHighContrastColors &colors);

// The in-app Acrylic of WinUI made from `backdrop`, a picture of what is behind a popup: blurred (three passes of a box
// of `radius` pixels, which comes near a Gaussian), covered by `tint` to the opacity `tintOpacity`, and with a little
// noise so that its gradients do not band. The result has the format and the device pixel ratio of `backdrop`, and is
// the same for the same input.
QImage fluentAcrylic(const QImage &backdrop, const QColor &tint, double tintOpacity = 0.85, int radius = 12);

// The palette that widgets see. Its highlight is the accent.
QPalette fluentPalette(const FluentColors &colors);

// Sizes in logical pixels.
struct FluentMetrics {
    int controlHeight = 32;
    int controlRadius = 4;
    int overlayRadius = 8; // cards, menus, flyouts and dialogs
    int indicator = 20;    // check boxes and radio buttons
    int switchWidth = 40;
    int switchHeight = 20;
    int thumb = 20; // of a slider
    int track = 4;
    int scrollExtent = 12;
    int menuRow = 32;
};

FluentMetrics fluentMetrics();

// The type ramp of WinUI.
enum class FluentTextRole { Caption, Body, BodyStrong, Subtitle, Title, TitleLarge, Display };

// The role named `name` ("caption", "body", "bodyStrong", "subtitle", "title", "titleLarge", "display", in any case);
// `ok` says whether there is one.
FluentTextRole fluentTextRoleFromName(const QString &name, bool *ok = nullptr);

// The font for `role`: the family of `base`, and a size in proportion to its size, as WinUI's sizes are to its body text
// of 14 pixels (caption 12, subtitle 20, title 28, title large 40, display 68), multiplied by `textScale`. Body has the
// size of `base`. The roles above body text are semibold.
QFont fluentFont(const QFont &base, FluentTextRole role, qreal textScale = 1.0);

} // namespace QtPrivate
