// MIT License - see LICENSE
//
// The code of Nt Brand Icons is MIT licensed. The logos that it holds are from Simple Icons, under CC0 1.0, and are
// trademarks of their owners: see third_party/simple-icons. Nt only.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qicon.h>
#include <QtGui/qpixmap.h>

class QBrandIcons {
public:
    static QStringList names();
    static bool hasBrand(const QString &name);
    static QString title(const QString &name);
    static QColor brandColor(const QString &name);

    static QByteArray svg(const QString &name);
    static QString glyph(const QString &name);
    static QString fontFamily();
    static QFont font(int pixelSize);
    static QPixmap pixmap(const QString &name, int extent, const QColor &color = QColor(), qreal devicePixelRatio = 1.0);
    static QIcon icon(const QString &name, const QColor &color = QColor());

    QBrandIcons() = delete;
};
