// MIT License - see LICENSE
#pragma once

#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qpalette.h>

// The tokens of Nt's Liquid Glass styles, "iOS" and "macOS" (doc/internal/glass-style-plan.md): colors, sizes and
// type. The colors are the system colors of Apple's Human Interface Guidelines, light and dark; the sizes follow the
// guidelines where they give a number and were estimated from the design of iOS 26 and macOS 26 where they do not
// (marked in qglasstheme.cpp, to be measured on a device).
namespace QtPrivate {

enum class GlassPlatform { IOS, MacOS };

struct GlassColors {
    bool dark = false;
    // Surfaces
    QColor window;   // behind everything (grouped background on iOS, window background on macOS)
    QColor content;  // lists, fields, cards
    QColor elevated; // the second level of grouped content on iOS, popovers
    // Text
    QColor label, secondaryLabel, tertiaryLabel;
    QColor separator;
    // Fills of controls that are not glass: tracks, fields on iOS
    QColor fill, secondaryFill, tertiaryFill;
    // The tint of clear and of frosted glass, and the color of its shadow
    QColor glassTint, frostedTint, glassShadow;
    // System colors
    QColor accent, red, green, orange, gray;
    QColor onAccent;
    QColor selection;          // a selected row
    QColor unfocusedSelection; // a selected row in a view without focus (macOS)
    QColor focusRing;
};

// The system blue, light or dark.
QColor glassSystemBlue(bool dark);

// The colors of `platform`, light or dark, with the accent `accent` (the system blue if invalid).
GlassColors glassColors(GlassPlatform platform, bool dark, const QColor &accent = QColor());

// The palette that widgets see.
QPalette glassPalette(GlassPlatform platform, const GlassColors &colors);

// Sizes in logical pixels (points).
struct GlassMetrics {
    int bodySize = 17;      // the size of body text in pixels
    int controlHeight = 44; // buttons, fields, combo boxes
    int minimumTarget = 44; // what a finger must be able to hit (iOS); 0 on macOS
    int fieldRadius = 10;
    int cardRadius = 26; // grouped sections, tab widget panes, group boxes
    int menuRadius = 22;
    int menuRowHeight = 44;
    int tooltipRadius = 12;
    int switchWidth = 63, switchHeight = 28;
    int switchThumbWidth = 37, switchThumbHeight = 24;
    int sliderTrack = 6;
    int sliderThumbWidth = 38, sliderThumbHeight = 24;
    int progressTrack = 6;
    int indicatorSize = 22; // check boxes and radio buttons
    int segmentHeight = 36; // tab bars, which are segmented controls
    int scrollBarWidth = 7;
    int buttonPadding = 20;
    int fieldPadding = 12;
};

GlassMetrics glassMetrics(GlassPlatform platform);

// The application's font for `platform`: the system font where the system has one installed (SF Pro, on a Mac), else
// Inter, else the family of `base`, at the size of body text. Apple's fonts are not shipped: their licence allows
// them only on Apple's systems.
QFont glassFont(GlassPlatform platform, const QFont &base);

} // namespace QtPrivate
