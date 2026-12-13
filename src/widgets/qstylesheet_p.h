// MIT License - see LICENSE
#pragma once

#include <QtCore/qmargins.h>
#include <QtCore/qstring.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qpalette.h>

#include <optional>

class QPainter;
class QWidget;

namespace QtPrivate {

// What the style sheets that reach a widget say about it: the properties Nt understands.
struct StyleSheetRule {
    std::optional<QColor> color;
    std::optional<QColor> background;
    // selection-background-color and selection-color: the Highlight and HighlightedText of the palette.
    std::optional<QColor> selectionBackground;
    std::optional<QColor> selectionColor;
    std::optional<int> borderWidth;
    std::optional<QColor> borderColor;
    std::optional<int> borderRadius;
    // Left, top, right and bottom.
    std::optional<int> padding[4];
    std::optional<int> fontWeight;
    std::optional<bool> italic;
    std::optional<double> pointSize;
    std::optional<int> pixelSize;
    QString fontFamily;

    // Whether the sheet draws the box of the widget itself, in place of the style.
    bool hasBox() const { return background || borderWidth; }
    bool hasFont() const { return fontWeight || italic || pointSize || pixelSize || !fontFamily.isEmpty(); }
    // The room that the border and the padding take at each side.
    QMargins boxMargins() const;
};

// What polishing a widget with its style sheets replaced, so that it can be put back.
struct StyleSheetSaved {
    bool paletteChanged = false;
    bool paletteSet = false;
    QPalette palette;
    bool fontChanged = false;
    bool fontSet = false;
    QFont font;
    bool marginsChanged = false;
    QMargins margins;
};

// Whether the program has set any style sheet. Without one there is nothing to look up.
bool styleSheetsInUse();
void noteStyleSheet(const QString &sheet);

// The rule for `widget`. With `withStates`, rules for the states it is in now (:hover, :pressed, :checked,
// :disabled, :enabled and :focus) take part; without, only those that hold in every state.
StyleSheetRule styleSheetRule(const QWidget *widget, bool withStates);

// Draws the background and the border that the style sheets give `widget`, before it paints itself.
void paintStyleSheetBox(QWidget *widget);

} // namespace QtPrivate
