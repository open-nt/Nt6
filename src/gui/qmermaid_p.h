// MIT License - see LICENSE
//
// Mermaid diagrams in Markdown. QTextDocument::setMarkdown() turns a fenced code block in the language "mermaid" into
// an image whose name is a mermaid: URL holding the diagram's text, and QTextDocument::resource() draws the image
// from it. The diagrams are read and laid out here, in C++, and painted with QPainter: flowcharts (graph and
// flowchart), sequence diagrams and pie charts, in the syntax of Mermaid 11 (https://mermaid.js.org).
#pragma once

#include <QtCore/qstring.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qimage.h>

class QUrl;

namespace QtPrivate {

// The colours a diagram is drawn in.
struct MermaidTheme {
    QColor text;
    QColor line;
    QColor nodeFill;
    QColor nodeStroke;
    QColor clusterFill;
    QColor clusterStroke;
    QColor edgeLabelBackground;
    QColor noteFill;
    QColor noteStroke;
    QColor activationFill;
    QColor activationStroke;
    QColor blockStroke;
    QColor blockLabelFill;
    QColor rowFill;    // the rows of a table in a diagram, such as the attributes of an entity
    QColor rowFillAlt; // every other row
};

// Mermaid's default theme, or for a dark page its dark theme.
MermaidTheme mermaidTheme(bool dark);

// Whether `source` is a diagram that can be drawn; if not, why not, in *error (with the line).
bool mermaidCheck(const QString &source, QString *error);

// The diagram drawn in `font` and `theme` at the device pixel ratio `ratio`, on a transparent background; a null
// image, and the reason in *error, if it cannot be drawn.
QImage mermaidImage(const QString &source, const QFont &font, const MermaidTheme &theme, qreal ratio,
                    QString *error = nullptr);

// The mermaid: URL of a diagram: its text in UTF-8, in base64url.
QString mermaidUrl(const QString &source);

// The text of the diagram of a mermaid: URL, in *source; false for any other URL.
bool mermaidSource(const QUrl &url, QString *source);

} // namespace QtPrivate
