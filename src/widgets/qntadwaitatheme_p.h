// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qpalette.h>

class QObject;

// The tokens of the NtAdwaita style, Nt's style for GNOME: colors, sizes and type. The plan, with where each value
// comes from, is doc/internal/gnome-style-plan.md.
namespace QtPrivate {

// The colors of one appearance. Some are translucent and belong on top of one of the surfaces, unless the appearance
// is the one of high contrast, whose colors are all opaque.
struct NtAdwaitaColors {
    // Surfaces
    QColor window, sidebar, card, popover;
    QColor segment; // the selected part of a view switcher
    QColor tooltip, tooltipText;
    // On the surfaces
    QColor text, secondaryText, disabledText;
    QColor hairline; // separators and the edges of cards
    QColor control, controlHover, field;
    QColor destructive;
    // Three colors of the accent, with its hue and, each only as far as it has to, another lightness:
    QColor accent;     // for marks without text; at least 3:1 against the window
    QColor accentFill; // behind text of the color onAccent, which has at least 4.5:1 on it
    QColor accentText; // as text; at least 4.5:1 on the surfaces and on the selection
    QColor onAccent;
    QColor selection;
    // The edge of controls and fields, and its width: none but in high contrast.
    QColor border;
    int borderWidth = 0;
};

// The WCAG contrast ratio of two opaque colors, 1 to 21.
double ntAdwaitaContrast(const QColor &a, const QColor &b);

// `top` painted over the opaque color `bottom`.
QColor ntAdwaitaOver(const QColor &top, const QColor &bottom);

// The accent of an application on a desktop that does not give one.
QColor ntAdwaitaDefaultAccent();

// The colors for a light or a dark desktop with the accent `accent` (the default one if invalid). High contrast asks
// for 7:1 where text meets the accent (4.5:1 for marks), borders of 2 and no translucent colors.
NtAdwaitaColors ntAdwaitaColors(bool dark, bool highContrast, const QColor &accent);

// The palette that widgets see. Its highlight is accentFill, as text is drawn on it.
QPalette ntAdwaitaPalette(const NtAdwaitaColors &colors);

enum class NtAdwaitaDensity { Compact, Default, Touch };

// The density that `name` ("compact", "default" or "touch") says, in any case; `fallback` for anything else.
NtAdwaitaDensity ntAdwaitaDensityFromName(const QString &name, NtAdwaitaDensity fallback = NtAdwaitaDensity::Default);

// The density of `application`: its property "ntDensity", else the environment variable NT_STYLE_DENSITY, else the
// default.
NtAdwaitaDensity ntAdwaitaDensity(const QObject *application);

// Sizes in logical pixels, on a grid of 4.
struct NtAdwaitaMetrics {
    int controlHeight = 34;
    int rowHeight = 54;
    int tooltipRadius = 4;
    int controlRadius = 8;
    int cardRadius = 12; // popovers too
    int windowRadius = 14;
};

NtAdwaitaMetrics ntAdwaitaMetrics(NtAdwaitaDensity density);

enum class NtAdwaitaTextRole { Title, Heading, Body, Caption };

// The font for `role`: the family of `base`, the desktop's font, with a size relative to it. Body text and controls
// have the size of `base`.
QFont ntAdwaitaFont(const QFont &base, NtAdwaitaTextRole role);

} // namespace QtPrivate
