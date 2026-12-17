// MIT License - see LICENSE
//
// Pictures drawn from text in Markdown: fenced code blocks in the languages mermaid, dot (or graphviz), bob (or
// svgbob) and math, and the math between dollar signs. QTextDocument::setMarkdown() turns each into an image whose
// name is a URL holding its text (mermaid:, dot:, svgbob:, math: and math-inline:), and QTextDocument::resource()
// draws the image from it. They are read, laid out and painted here, in C++, with QPainter.
#pragma once

#include "qmermaid_p.h"

namespace QtPrivate {

enum class DiagramLanguage {
    Mermaid,   // Mermaid 11 diagrams (qmermaid.cpp)
    Dot,       // Graphviz's DOT language (qmermaid.cpp, with the layout of the flowcharts)
    Svgbob,    // drawings in ASCII art, as Svgbob draws them (qsvgbob.cpp)
    Math,      // TeX math on lines of its own: ```math and $$ ... $$ (qmathtex.cpp)
    InlineMath // TeX math in a line of text: $ ... $
};

// The language of a fenced code block whose info string starts with `word` (case is ignored): mermaid; dot or
// graphviz; bob or svgbob; math. False for any other.
bool diagramLanguage(const QString &word, DiagramLanguage *language);

// The name of `language` in a fenced code block, as toMarkdown() writes it back.
QString diagramFence(DiagramLanguage language);

// Whether `source` can be drawn; if not, why not, in *error.
bool diagramCheck(DiagramLanguage language, const QString &source, QString *error);

// `source` drawn in `font` and `theme` (math in the theme's text colour) at the device pixel ratio `ratio`, on a
// transparent background; a null image, and the reason in *error, if it cannot be drawn. The image of inline math
// has its formula's baseline where QTextCharFormat::AlignMiddle puts the baseline of the text around it.
QImage diagramImage(DiagramLanguage language, const QString &source, const QFont &font, const MermaidTheme &theme,
                    qreal ratio, QString *error = nullptr);

// The URL of the image of `source`: its text in UTF-8, in base64url, after the scheme of its language.
QString diagramUrl(DiagramLanguage language, const QString &source);

// The language and the text of the URL of an image of diagramUrl(); false for any other URL.
bool diagramSource(const QUrl &url, DiagramLanguage *language, QString *source);

// ---- The languages, for diagramCheck() and diagramImage() ----

bool dotCheck(const QString &source, QString *error);
QImage dotImage(const QString &source, const QFont &font, const MermaidTheme &theme, qreal ratio,
                QString *error = nullptr);

bool svgbobCheck(const QString &source, QString *error);
QImage svgbobImage(const QString &source, const QFont &font, const MermaidTheme &theme, qreal ratio,
                   QString *error = nullptr);

bool mathCheck(const QString &source, QString *error);
QImage mathImage(const QString &source, const QFont &font, const QColor &color, qreal ratio, bool display,
                 QString *error = nullptr);

} // namespace QtPrivate
