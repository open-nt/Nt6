// MIT License - see LICENSE
#pragma once

#include <QtCore/qpoint.h>

class QPainter;
class QStaticText;

namespace QtPrivate {
// Draws `text` at `topLeft`, laid out with the font of `painter`.
void drawStaticText(QPainter *painter, const QPointF &topLeft, const QStaticText &text);
} // namespace QtPrivate
