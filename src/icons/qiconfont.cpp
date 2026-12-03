// MIT License - see LICENSE
#include <QtIcons/qiconfont.h>

#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qresource.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

/*!
    \module NtIcons
    \title Nt Icons
    \brief An icon font of user interface symbols in the look of the GNOME symbolic icons (Nt only, MIT).

    The icons are drawn for Nt and are MIT licensed like the rest of it. They come in four weights, as one font
    each: regular, light and thin outlines, and solid shapes. A glyph takes the color of the text that it is drawn in,
    so one font serves a light and a dark style. The names are those of the freedesktop icon naming specification
    where there is one (\c list-add, \c go-next, \c dialog-warning), so that they can stand in for an icon theme.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Widgets Icons)
    target_link_libraries(app PRIVATE Nt6::Widgets Nt6::Icons)
    \endcode

    Logos of social networks, operating systems and Linux distributions are in \l{Nt Brand Icons}.
*/

/*!
    \class QIconFont
    \inmodule NtIcons
    \since 6.2
    \brief The QIconFont class gives the Nt icon font as glyphs, fonts, pixmaps and icons (Nt only).

    An icon is asked for by name and comes in one of four styles. As text, in any widget that shows text:

    \code
    auto *label = new QLabel(QIconFont::glyph("dialog-warning"));
    label->setFont(QIconFont::font(24, QIconFont::Solid));
    \endcode

    or as an icon:

    \code
    button->setIcon(QIconFont::icon("edit-find", button->palette().color(QPalette::ButtonText)));
    \endcode

    The glyphs are in the Private Use Area, from U+E000, and a name keeps its code point in every release. The icons
    that Font Awesome has as well answer to its names too (\c house for \c user-home, \c fa-magnifying-glass for
    \c edit-find, and the names of older versions such as \c home), and the fonts draw them at the code points of Font
    Awesome, so that text and code written for Font Awesome work with this font. Where Font Awesome has an icon that
    this font lacks, the font of \l{Nt Font Awesome} has it.

    \differences
    Qt has no such class. The font has some 550 symbols, not a complete icon set. An icon keeps the color that it was
    made with: it does not follow a change of the palette. Without a color it is black.
    \enddifferences

    \sa {Nt Icons}
*/

/*!
    \enum QIconFont::Style
    The weight and form of the icons.
    \value Regular Outlines with strokes of 2 pixels on a grid of 16.
    \value Light Outlines with thinner strokes.
    \value Solid Filled shapes, with heavier strokes where an icon has only strokes.
    \value Thin Outlines of hairlines, thinner than Light.
*/

static void initResources() { Q_INIT_RESOURCE(nticons); }

namespace {

constexpr const char *fileNames[] = {":/nt/icons/NtIcons.ttf", ":/nt/icons/NtIcons-Light.ttf",
                                     ":/nt/icons/NtIcons-Solid.ttf", ":/nt/icons/NtIcons-Thin.ttf"};
constexpr int styleCount = 4;

struct Data {
    std::map<QString, char16_t> codes;
    std::map<QString, QString> aliases; // Font Awesome names (and those of its older versions) to ours
    QString families[styleCount];
};

const Data &data() {
    static Data d;
    static std::once_flag once;
    std::call_once(once, [] {
        initResources();
        QFile json(QStringLiteral(":/nt/icons/codepoints.json"));
        if (json.open(QIODevice::ReadOnly)) {
            const QJsonObject object = QJsonDocument::fromJson(json.readAll()).object();
            for (const QString &key : object.keys())
                d.codes[key] = static_cast<char16_t>(object.value(key).toInt());
        }
        QFile aliases(QStringLiteral(":/nt/icons/aliases.json"));
        if (aliases.open(QIODevice::ReadOnly)) {
            const QJsonObject object = QJsonDocument::fromJson(aliases.readAll()).object();
            for (const QString &key : object.keys())
                d.aliases[key] = object.value(key).toString();
        }
        for (int i = 0; i < styleCount; ++i) {
            QFile file(QString::fromLatin1(fileNames[i]));
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const int id = QFontDatabase::addApplicationFontFromData(file.readAll());
            const QStringList families = QFontDatabase::applicationFontFamilies(id);
            if (!families.isEmpty())
                d.families[i] = families.first();
        }
    });
    return d;
}

// The name of our icon that \a name stands for: ours, or a Font Awesome name with or without "fa-"; empty if none.
QString resolve(const QString &name) {
    const Data &d = data();
    if (d.codes.count(name))
        return name;
    QString key = name.toLower();
    if (key.startsWith(QLatin1String("fa-")))
        key = key.mid(3);
    if (d.codes.count(key))
        return key;
    const auto it = d.aliases.find(key);
    return it == d.aliases.end() ? QString() : it->second;
}

} // namespace

/*!
    Returns the names of the icons, in the order of their code points.

    \sa hasIcon()
*/
QStringList QIconFont::names() {
    const Data &d = data();
    std::vector<std::pair<char16_t, QString>> sorted;
    sorted.reserve(d.codes.size());
    for (const auto &entry : d.codes)
        sorted.emplace_back(entry.second, entry.first);
    std::sort(sorted.begin(), sorted.end());
    QStringList result;
    for (const auto &entry : sorted)
        result.append(entry.second);
    return result;
}

/*!
    Returns \c true if the font has an icon called \a name, or one that is a Font Awesome name for it (see QIconFont).

    \sa names()
*/
bool QIconFont::hasIcon(const QString &name) { return !resolve(name).isEmpty(); }

/*!
    Returns the glyph of the icon \a name as a string of one character, to draw with font(), or an empty string if
    there is no such icon.
*/
QString QIconFont::glyph(const QString &name) {
    const Data &d = data();
    const auto it = d.codes.find(resolve(name));
    return it == d.codes.end() ? QString() : QString(QChar(it->second));
}

/*!
    Returns the family name of the font of \a style, which is registered with the application on first use. It is
    empty if the font could not be loaded.
*/
QString QIconFont::fontFamily(Style style) { return data().families[static_cast<int>(style)]; }

/*!
    Returns the font of \a style at \a pixelSize pixels. An icon is as wide and high as the size.
*/
QFont QIconFont::font(int pixelSize, Style style) {
    QFont result(fontFamily(style));
    result.setPixelSize(pixelSize);
    return result;
}

/*!
    Returns the icon \a name drawn \a extent wide and high in logical pixels, for a screen with
    \a devicePixelRatio device pixels to each, in \a color (black if invalid) and \a style. The pixmap is null if
    there is no such icon, \a extent is not positive, or the font could not be loaded or drawn.
*/
QPixmap QIconFont::pixmap(const QString &name, int extent, const QColor &color, Style style, qreal devicePixelRatio) {
    const QString text = glyph(name);
    if (text.isEmpty() || extent <= 0 || devicePixelRatio <= 0 || fontFamily(style).isEmpty())
        return QPixmap();
    const int pixels = qRound(extent * devicePixelRatio);
    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setFont(font(pixels, style));
    painter.setPen(color.isValid() ? color : QColor(Qt::black));
    painter.drawText(QRectF(0, 0, pixels, pixels), Qt::AlignCenter, text);
    painter.end();
    image.setDevicePixelRatio(devicePixelRatio);
    return QPixmap::fromImage(image);
}

/*!
    Returns an icon of \a name in \a color (black if invalid) and \a style, which holds pixmaps of the common sizes
    and screen densities, and a faded one for the disabled state. It is null if there is no such icon.

    \sa pixmap()
*/
QIcon QIconFont::icon(const QString &name, const QColor &color, Style style) {
    if (!hasIcon(name))
        return QIcon();
    QColor normal = color.isValid() ? color : QColor(Qt::black);
    QColor faded = normal;
    faded.setAlphaF(normal.alphaF() * 0.4);
    QIcon result;
    for (const int pixels : {16, 20, 24, 30, 32, 36, 40, 48, 56, 64, 72, 96, 128}) {
        const QPixmap drawn = pixmap(name, pixels, normal, style);
        if (drawn.isNull())
            return QIcon();
        result.addPixmap(drawn);
        result.addPixmap(pixmap(name, pixels, faded, style), QIcon::Disabled);
    }
    return result;
}
