// MIT License - see LICENSE
//
// The code of Nt Icon Packs is MIT licensed. The fonts that it holds are of other projects, each under its own license
// (ISC, Apache-2.0, MIT, CC-BY-4.0): see third_party/icon-packs. Nt only.
#pragma once

#include <QtCore/qstring.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qcolor.h>
#include <QtGui/qfont.h>
#include <QtGui/qicon.h>
#include <QtGui/qpixmap.h>

class QIconPacks {
public:
    static QStringList packs();
    static QString title(const QString &pack);
    static QString license(const QString &pack);
    static QString version(const QString &pack);

    static QStringList names(const QString &pack);
    static bool hasIcon(const QString &pack, const QString &name);
    static QString glyph(const QString &pack, const QString &name);
    static QString fontFamily(const QString &pack);
    static QFont font(const QString &pack, int pixelSize);
    static QPixmap pixmap(const QString &pack, const QString &name, int extent, const QColor &color = QColor(),
                          qreal devicePixelRatio = 1.0);
    static QIcon icon(const QString &pack, const QString &name, const QColor &color = QColor());

    QIconPacks() = delete;
};
