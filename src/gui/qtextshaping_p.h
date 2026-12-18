// MIT License - see LICENSE
#pragma once

#include "qfontengine_p.h"

#include <QtCore/qstring.h>

#include <vector>

namespace QtPrivate {

// Whether `text` needs more than one glyph after another from left to right: it has right-to-left characters,
// combining marks, joiners or characters of a script whose letters change shape or order, such as Arabic, the
// Indic scripts or Thai.
bool needsShaping(const QString &text);

// One glyph of a shaped line. With `index` at -1 it is the glyph `engine` draws for `codePoint` (glyph() and
// addOutline()); otherwise it is the glyph with that index in the font of `engine` (glyphByIndex() and
// addOutlineByIndex()). `x64` is its pen position from the start of the line and `y64` how far it is raised above
// the baseline, both in 26.6 pixels.
struct LineGlyph {
    QFontEngine *engine = nullptr;
    char32_t codePoint = 0;
    int index = -1;
    long long x64 = 0;
    int y64 = 0;
};

struct ShapedLine {
    std::vector<LineGlyph> glyphs; // in visual order, left to right
    long long width64 = 0;
};

// Lays out `text`, one line drawn with `engine`, in visual order: the Unicode bidirectional algorithm puts runs of
// right-to-left text in their order, and each run is shaped with HarfBuzz where Nt has it. Without HarfBuzz the
// characters are drawn one by one, mirrored where they are mirrored in right-to-left text, and Arabic takes its
// presentation forms.
ShapedLine shapeLine(QFontEngine &engine, const QString &text);

// The bidirectional embedding level of each UTF-16 unit of `text` (the low surrogate has the level of the high one):
// even levels are left to right and odd ones right to left. Explicit embeddings, overrides and isolates are not
// followed.
std::vector<unsigned char> bidiLevels(const QString &text);

// `text` in logical order with its Arabic letters in the presentation forms that shapeLine() draws where Nt has no
// shaper, where `engine` has their glyphs.
QString presentationForms(QFontEngine &engine, const QString &text);

} // namespace QtPrivate
