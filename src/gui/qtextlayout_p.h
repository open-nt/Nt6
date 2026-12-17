// MIT License - see LICENSE
#pragma once

#include "qfontengine_p.h"

#include <QtCore/qrect.h>
#include <QtCore/qstring.h>

#include <vector>

class QFont;
class QTextCharFormat;

namespace QtPrivate {

// How far an inline image, as tall as the ImageHeight of its `format`, reaches above the baseline, in a layout whose
// font is `font`: all of its height, or with QTextCharFormat::AlignMiddle half of it and a quarter of the x-height
// of its font (so that its middle is at the middle of the x-height), as in Qt. With AlignTop it is `lineAscent`, and
// with AlignBottom the height less `lineDescent`.
qreal imageAscent(const QFont &font, const QTextCharFormat &format, qreal lineAscent = 0, qreal lineDescent = 0);

// Calls f(codePoint) for each Unicode code point of `text`.
template <typename F> void forEachCodePoint(const QString &text, F f) {
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n; ++i) {
        char32_t cp = text.at(i).unicode();
        if (cp >= 0xd800 && cp < 0xdc00 && i + 1 < n) {
            const char32_t low = text.at(i + 1).unicode();
            if (low >= 0xdc00 && low < 0xe000) {
                cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                ++i;
            }
        }
        f(cp);
    }
}

// Advance of one code point in 26.6 pixels; a tab is eight spaces.
int advance64(QFontEngine &engine, char32_t codePoint);
// The kerning between `previous` and `codePoint`, one after the other, in 26.6 pixels; 0 when either is a tab, a
// control character or 0 (none).
int kerning64(QFontEngine &engine, char32_t previous, char32_t codePoint);
// Width of `text` in pixels, on one line.
int textWidth(QFontEngine &engine, const QString &text);
// Width of `text` in fractional pixels, on one line.
double textWidthF(QFontEngine &engine, const QString &text);

struct PlacedLine {
    QString text;
    int x; // left edge of the text
    int baseline;
    int width;
};

struct TextBlock {
    std::vector<PlacedLine> lines;
    QRect bounds; // of all lines
};

// What decides where wrapped lines break when it is not the engine the text is placed with: a painter on a device with
// a device pixel ratio places text in device pixels, but breaks it where QFontMetrics does, with the unscaled engine
// in a rectangle `maxWidth` wide.
struct LineBreaking {
    QFontEngine *engine;
    int maxWidth;
};

// Breaks `text` into lines and places them in `rect` as the Qt::AlignmentFlag and Qt::TextFlag
// values in `flags` say.
TextBlock layoutText(QFontEngine &engine, const QRect &rect, int flags, const QString &text,
                     const LineBreaking *breaking = nullptr);
// The lines of `text` when drawn from a single point: one per new line.
TextBlock layoutAtPoint(QFontEngine &engine, const QPoint &baselineStart, const QString &text);

} // namespace QtPrivate
