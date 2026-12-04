// MIT License - see LICENSE
#pragma once

#include <QtGui/qfont.h>

namespace QtPrivate {

// The default font that QFont() copies and QGuiApplication::setFont() replaces.
QFont applicationFont();
void setApplicationFont(const QFont &font);
// Makes the font the desktop describes the default one, unless the program chose its own; resetPlatformFont()
// takes it back. fontFromDescription() reads a GTK font description such as "Ubuntu Sans Bold 11", and returns
// false if it has no family or no size.
bool fontFromDescription(const QString &description, QFont *font);
void setPlatformFont(const QFont &font);
void resetPlatformFont();

} // namespace QtPrivate
