// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qicon.h>
#include <QtGui/qpixmap.h>

class QIconFont {
public:
    enum Style { Regular, Light, Solid, Thin };

    static QStringList names();
    static bool hasIcon(const QString &name);
    static QString glyph(const QString &name);
    static QString fontFamily(Style style = Regular);
    static QFont font(int pixelSize, Style style = Regular);
    static QPixmap pixmap(const QString &name, int extent, const QColor &color = QColor(), Style style = Regular,
                          qreal devicePixelRatio = 1.0);
    static QIcon icon(const QString &name, const QColor &color = QColor(), Style style = Regular);

    QIconFont() = delete;
};
