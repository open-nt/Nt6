// MIT License - see LICENSE
//
// The code of Nt Font Awesome is MIT licensed. The fonts that it holds are Font Awesome Free, under the SIL Open Font
// License 1.1 (the fonts) and CC BY 4.0 (the icons): see third_party/fontawesome-free. Nt only.
#pragma once

#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qicon.h>
#include <QtGui/qpixmap.h>

class QFontAwesome {
public:
    enum Style { Solid, Regular, Brands };

    static QStringList names(Style style = Solid);
    static bool hasIcon(const QString &name, Style style = Solid);
    static QString title(const QString &name);
    static QString glyph(const QString &name, Style style = Solid);
    static QString fontFamily(Style style = Solid);
    static QFont font(int pixelSize, Style style = Solid);
    static QPixmap pixmap(const QString &name, int extent, const QColor &color = QColor(), Style style = Solid,
                          qreal devicePixelRatio = 1.0);
    static QIcon icon(const QString &name, const QColor &color = QColor(), Style style = Solid);

    QFontAwesome() = delete;
};
