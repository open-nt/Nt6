// MIT License - see LICENSE
#pragma once

#include <QtGui/qtextlayout.h>

class QTextDocument;

namespace QtPrivate {

// The formats that a QSyntaxHighlighter gave block `block` of `document`, drawn over the block's own; the editors
// draw them too.
QList<QTextLayout::FormatRange> additionalFormats(const QTextDocument *document, int block);
void setAdditionalFormats(QTextDocument *document, int block, const QList<QTextLayout::FormatRange> &formats);
// Whether any block of `document` has such formats.
bool hasAdditionalFormats(const QTextDocument *document);

} // namespace QtPrivate
