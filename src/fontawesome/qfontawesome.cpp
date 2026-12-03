// MIT License - see LICENSE
//
// The code is MIT licensed. The fonts that the build compiles into this library are Font Awesome Free (SIL OFL 1.1 for
// the fonts, CC BY 4.0 for the icons): see third_party/fontawesome-free.
#include <QtFontAwesome/qfontawesome.h>

#include <QtCore/qfile.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qresource.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>

#include <map>
#include <mutex>

/*!
    \module NtFontAwesome
    \title Nt Font Awesome
    \brief The Font Awesome Free icon fonts, in a package of their own (Nt only, SIL OFL and CC BY 4.0).

    The fonts are \l{https://fontawesome.com}{Font Awesome Free} 7, which are \b not MIT licensed: the fonts are under
    the SIL Open Font License 1.1 and the icons in them under Creative Commons Attribution 4.0, which asks for
    attribution to Fonticons, Inc. in a program that ships them. They are included unmodified, under their own name.
    The rest of Nt does not use this library; \c third_party/fontawesome-free has the licenses and where the fonts come
    from. Font Awesome Pro is not included.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Widgets FontAwesome)
    target_link_libraries(app PRIVATE Nt6::Widgets Nt6::FontAwesome)
    \endcode

    The free download has some 1,400 solid icons, 170 regular outlines and 570 brand logos. \l{Nt Icons and Brand
    Icons}{Nt Icons} is Nt's own set in the look of GNOME, in MIT licensed code, and answers to the names of Font
    Awesome too.
*/

/*!
    \class QFontAwesome
    \inmodule NtFontAwesome
    \since 6.2
    \brief The QFontAwesome class gives Font Awesome Free icons as glyphs, fonts, pixmaps and icons (Nt only).

    An icon is asked for by its Font Awesome name, with or without the prefix \c fa-, in one of the three styles of the
    free download. Names from before version 6 (\c home for \c house) work too.

    \code
    button->setIcon(QFontAwesome::icon("magnifying-glass", button->palette().color(QPalette::ButtonText)));
    label->setFont(QFontAwesome::font(20, QFontAwesome::Brands));
    label->setText(QFontAwesome::glyph("github", QFontAwesome::Brands));
    \endcode

    \differences
    Qt has no such class. The package holds the free icons only. Font Awesome's layers, duotone and animation, its
    ligatures and \c fa-* style classes are not part of it: an icon is one glyph of one font in one color.
    \enddifferences

    \sa {Nt Font Awesome}
*/

/*!
    \enum QFontAwesome::Style
    The family of the icons.
    \value Solid Filled icons: nearly all of the free download.
    \value Regular Outlined icons: a smaller set, the Solid icon in outline.
    \value Brands Logos of brands. They are trademarks of their owners.
*/

static void initResources() { Q_INIT_RESOURCE(ntfontawesome); }

namespace {

constexpr const char *fileNames[] = {":/nt/fontawesome/fonts/FontAwesome7Free-Solid-900.otf",
                                     ":/nt/fontawesome/fonts/FontAwesome7Free-Regular-400.otf",
                                     ":/nt/fontawesome/fonts/FontAwesome7Brands-Regular-400.otf"};
const char *const styleNames[] = {"solid", "regular", "brands"};
constexpr QFont::Weight weights[] = {QFont::Black, QFont::Normal, QFont::Normal};

struct Entry {
    char32_t code = 0;
    unsigned styles = 0;
    QString label;
};

struct Data {
    std::map<QString, Entry> icons;
    std::map<QString, QString> aliases;
    QString families[3];
};

const Data &data() {
    static Data d;
    static std::once_flag once;
    std::call_once(once, [] {
        initResources();
        QFile json(QStringLiteral(":/nt/fontawesome/names.json"));
        if (json.open(QIODevice::ReadOnly)) {
            const QJsonObject object = QJsonDocument::fromJson(json.readAll()).object();
            for (const QString &key : object.keys()) {
                const QJsonObject value = object.value(key).toObject();
                Entry entry;
                entry.code = static_cast<char32_t>(value.value(QStringLiteral("u")).toString().toUInt(nullptr, 16));
                entry.label = value.value(QStringLiteral("l")).toString();
                const auto styles = value.value(QStringLiteral("s")).toArray();
                for (const auto &style : styles)
                    for (int i = 0; i < 3; ++i)
                        if (style.toString() == QLatin1String(styleNames[i]))
                            entry.styles |= 1u << i;
                d.icons[key] = entry;
                const auto aliases = value.value(QStringLiteral("a")).toArray();
                for (const auto &alias : aliases)
                    d.aliases[alias.toString()] = key;
            }
        }
        for (int i = 0; i < 3; ++i) {
            QFile file(QString::fromLatin1(fileNames[i]));
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QStringList families = QFontDatabase::applicationFontFamilies(
                QFontDatabase::addApplicationFontFromData(file.readAll()));
            if (!families.isEmpty())
                d.families[i] = families.first();
        }
    });
    return d;
}

// The icon that a name stands for: the name itself, with or without "fa-", or an alias of an older version.
const Entry *find(const QString &name, QString *canonical = nullptr) {
    const Data &d = data();
    QString key = name.toLower();
    if (key.startsWith(QLatin1String("fa-")))
        key = key.mid(3);
    auto it = d.icons.find(key);
    if (it == d.icons.end()) {
        const auto alias = d.aliases.find(key);
        if (alias == d.aliases.end())
            return nullptr;
        key = alias->second;
        it = d.icons.find(key);
        if (it == d.icons.end())
            return nullptr;
    }
    if (canonical)
        *canonical = key;
    return &it->second;
}

} // namespace

/*!
    Returns the names of the icons of \a style, in order.

    \sa hasIcon()
*/
QStringList QFontAwesome::names(Style style) {
    QStringList found;
    for (const auto &entry : data().icons)
        if (entry.second.styles & (1u << static_cast<int>(style)))
            found.append(entry.first);
    return found;
}

/*!
    Returns \c true if the package has an icon called \a name in \a style. The name may have the prefix \c fa-, and may
    be one that older versions of Font Awesome used.

    \sa names()
*/
bool QFontAwesome::hasIcon(const QString &name, Style style) {
    const Entry *entry = find(name);
    return entry && (entry->styles & (1u << static_cast<int>(style)));
}

/*!
    Returns the label of the icon \a name as Font Awesome writes it ("House" for \c house), or an empty string if
    there is no such icon.
*/
QString QFontAwesome::title(const QString &name) {
    const Entry *entry = find(name);
    return entry ? entry->label : QString();
}

/*!
    Returns the glyph of the icon \a name in \a style as a string of one character, to draw with font(), or an empty
    string if there is no such icon in that style.
*/
QString QFontAwesome::glyph(const QString &name, Style style) {
    const Entry *entry = find(name);
    if (!entry || !(entry->styles & (1u << static_cast<int>(style))))
        return QString();
    return QString::fromUcs4(&entry->code, 1);
}

/*!
    Returns the family name of the font of \a style, which is registered with the application on first use. The Solid
    and Regular fonts are one family, told apart by weight: use font(). It is empty if the font could not be loaded.
*/
QString QFontAwesome::fontFamily(Style style) { return data().families[static_cast<int>(style)]; }

/*!
    Returns the font of \a style at \a pixelSize pixels. An icon is as high as the size.
*/
QFont QFontAwesome::font(int pixelSize, Style style) {
    QFont result(fontFamily(style));
    result.setPixelSize(pixelSize);
    result.setWeight(weights[static_cast<int>(style)]);
    return result;
}

/*!
    Returns the icon \a name drawn \a extent high in logical pixels, centered in a square of that size, for a screen
    with \a devicePixelRatio device pixels to each, in \a color (black if invalid) and \a style. The pixmap is null if
    there is no such icon, \a extent is not positive, or the font could not be loaded or drawn.
*/
QPixmap QFontAwesome::pixmap(const QString &name, int extent, const QColor &color, Style style,
                             qreal devicePixelRatio) {
    const QString text = glyph(name, style);
    if (text.isEmpty() || extent <= 0 || devicePixelRatio <= 0 || fontFamily(style).isEmpty())
        return QPixmap();
    const int pixels = qRound(extent * devicePixelRatio);
    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    // The glyphs of Font Awesome are about seven eighths of the em: a little smaller keeps them inside the square.
    painter.setFont(font(qRound(pixels * 0.875), style));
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
QIcon QFontAwesome::icon(const QString &name, const QColor &color, Style style) {
    if (!hasIcon(name, style))
        return QIcon();
    const QColor normal = color.isValid() ? color : QColor(Qt::black);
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
