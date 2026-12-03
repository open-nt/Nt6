// MIT License - see LICENSE
//
// The code is MIT licensed. The logos that the build compiles into this library are from Simple Icons (CC0 1.0) and
// are trademarks of their owners: see third_party/simple-icons.
#include <QtBrandIcons/qbrandicons.h>

#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qresource.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>
#include <QtSvg/qsvgrenderer.h>

#include <algorithm>
#include <map>
#include <mutex>

/*!
    \module NtBrandIcons
    \title Nt Brand Icons
    \brief Logos of social networks, operating systems and Linux distributions, in a package of their own (Nt only).

    The logos are from \l{https://simpleicons.org}{Simple Icons}, whose SVG files are in the public domain (CC0 1.0).
    The logos themselves are \b trademarks of their owners. A logo may say where something comes from or what it works
    with; it must not suggest that your program is endorsed by the owner. Simple Icons asks everyone who uses its icons
    to read its disclaimer, which is in \c third_party/simple-icons/DISCLAIMER.md.

    About 130 logos are included: social networks, code hosting, operating systems, some thirty Linux distributions,
    desktops and well known programs. Names are the slugs of Simple Icons (\c debian, \c archlinux, \c github).

    \code
    find_package(Nt6 REQUIRED COMPONENTS Widgets BrandIcons)
    target_link_libraries(app PRIVATE Nt6::Widgets Nt6::BrandIcons)
    \endcode
*/

/*!
    \class QBrandIcons
    \inmodule NtBrandIcons
    \since 6.2
    \brief The QBrandIcons class gives brand logos as icons, glyphs and SVG, in any color and size (Nt only).

    \code
    button->setIcon(QBrandIcons::icon("debian", QBrandIcons::brandColor("debian")));
    label->setText(QBrandIcons::glyph("github"));
    label->setFont(QBrandIcons::font(32));
    \endcode

    Names are the slugs of Simple Icons, and the Font Awesome names of the logos that Font Awesome Brands has as well work
    too (\c x-twitter, \c fa-github, \c weixin), and the font draws them at the code points of Font Awesome. A logo is
    one shape in one color, so it can be drawn in the text color of any style, light or dark, or in the
    color of the brand.

    \differences
    Qt has no such class. The package holds a selection of logos, not the whole set of Simple Icons, and removes none
    of them when an owner asks Simple Icons to take its logo away: logos that Simple Icons no longer publishes, such as
    Windows and LinkedIn, are not in it. An icon keeps the color that it was made with.
    \enddifferences

    \sa {Nt Brand Icons}
*/

static void initResources() { Q_INIT_RESOURCE(ntbrandicons); }

namespace {

constexpr const char *folder = ":/nt/brand-icons/";

struct Brand {
    QString title;
    QColor color;
    char16_t code = 0;
};

struct Data {
    std::map<QString, Brand> brands;
    std::map<QString, QString> aliases; // Font Awesome names to slugs
    QString family;
};

const Data &data() {
    static Data d;
    static std::once_flag once;
    std::call_once(once, [] {
        initResources();
        QFile info(QString::fromLatin1(folder) + QStringLiteral("brands.json"));
        if (info.open(QIODevice::ReadOnly)) {
            const QJsonObject object = QJsonDocument::fromJson(info.readAll()).object();
            for (const QString &key : object.keys()) {
                const QJsonObject entry = object.value(key).toObject();
                Brand brand;
                brand.title = entry.value(QStringLiteral("title")).toString();
                brand.color = QColor(QLatin1Char('#') + entry.value(QStringLiteral("hex")).toString());
                d.brands[key] = brand;
            }
        }
        QFile codes(QString::fromLatin1(folder) + QStringLiteral("font/codepoints.json"));
        if (codes.open(QIODevice::ReadOnly)) {
            const QJsonObject object = QJsonDocument::fromJson(codes.readAll()).object();
            for (const QString &key : object.keys()) {
                const auto it = d.brands.find(key);
                if (it != d.brands.end())
                    it->second.code = static_cast<char16_t>(object.value(key).toInt());
            }
        }
        QFile aliases(QString::fromLatin1(folder) + QStringLiteral("font/aliases.json"));
        if (aliases.open(QIODevice::ReadOnly)) {
            const QJsonObject object = QJsonDocument::fromJson(aliases.readAll()).object();
            for (const QString &key : object.keys())
                d.aliases[key] = object.value(key).toString();
        }
        QFile font(QString::fromLatin1(folder) + QStringLiteral("font/NtBrands.ttf"));
        if (font.open(QIODevice::ReadOnly)) {
            const QStringList families = QFontDatabase::applicationFontFamilies(
                QFontDatabase::addApplicationFontFromData(font.readAll()));
            if (!families.isEmpty())
                d.family = families.first();
        }
    });
    return d;
}

// The logo that a name stands for: a slug of Simple Icons, or a Font Awesome name with or without "fa-".
const Brand *find(const QString &name, QString *slug = nullptr) {
    const Data &d = data();
    auto it = d.brands.find(name);
    QString key = name;
    if (it == d.brands.end()) {
        key = name.toLower();
        if (key.startsWith(QLatin1String("fa-")))
            key = key.mid(3);
        it = d.brands.find(key);
        if (it == d.brands.end()) {
            const auto alias = d.aliases.find(key);
            if (alias == d.aliases.end())
                return nullptr;
            key = alias->second;
            it = d.brands.find(key);
            if (it == d.brands.end())
                return nullptr;
        }
    }
    if (slug)
        *slug = key;
    return &it->second;
}

} // namespace

/*!
    Returns the names of the logos that the package holds, in order.

    \sa hasBrand()
*/
QStringList QBrandIcons::names() {
    QStringList found;
    for (const auto &entry : data().brands)
        found.append(entry.first);
    return found;
}

/*!
    Returns \c true if the package holds a logo called \a name, or one that is a Font Awesome name for it (\c
    x-twitter for \c x, with or without \c fa-).

    \sa names()
*/
bool QBrandIcons::hasBrand(const QString &name) { return find(name) != nullptr; }

/*!
    Returns the name of the brand \a name as its owner writes it ("Arch Linux" for \c archlinux), or an empty string
    if there is no such logo.
*/
QString QBrandIcons::title(const QString &name) {
    const Brand *brand = find(name);
    return brand ? brand->title : QString();
}

/*!
    Returns the color of the brand \a name, as Simple Icons lists it, or an invalid color if there is no such logo.
    Some brands are almost black or white: on a background of the same kind, draw the logo in the text color instead.
*/
QColor QBrandIcons::brandColor(const QString &name) {
    const Brand *brand = find(name);
    return brand ? brand->color : QColor();
}

/*!
    Returns the SVG file of the logo \a name exactly as Simple Icons publishes it, or an empty array if there is no
    such logo.
*/
QByteArray QBrandIcons::svg(const QString &name) {
    QString slug;
    if (!find(name, &slug))
        return QByteArray();
    QFile file(QString::fromLatin1(folder) + QStringLiteral("icons/") + slug + QStringLiteral(".svg"));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/*!
    Returns the glyph of the logo \a name as a string of one character, to draw with font(), or an empty string if
    there is no such logo.
*/
QString QBrandIcons::glyph(const QString &name) {
    const Brand *brand = find(name);
    return brand && brand->code ? QString(QChar(brand->code)) : QString();
}

/*!
    Returns the family name of the font of the logos, which is registered with the application on first use. It is
    empty if the font could not be loaded.
*/
QString QBrandIcons::fontFamily() { return data().family; }

/*!
    Returns the font of the logos at \a pixelSize pixels. A logo is as wide and high as the size.
*/
QFont QBrandIcons::font(int pixelSize) {
    QFont result(fontFamily());
    result.setPixelSize(pixelSize);
    return result;
}

/*!
    Returns the logo \a name drawn \a extent wide and high in logical pixels, for a screen with \a devicePixelRatio
    device pixels to each, in \a color (black if invalid). The pixmap is null if there is no such logo or \a extent is
    not positive.
*/
QPixmap QBrandIcons::pixmap(const QString &name, int extent, const QColor &color, qreal devicePixelRatio) {
    QByteArray data = svg(name);
    if (data.isEmpty() || extent <= 0 || devicePixelRatio <= 0)
        return QPixmap();
    if (color.isValid()) {
        const QByteArray fill = "<path fill=\"" + color.name().toLatin1() + "\" fill-opacity=\"" +
                                QByteArray::number(static_cast<double>(color.alphaF())) + "\" ";
        data.replace("<path ", fill);
    }
    QSvgRenderer renderer(data);
    if (!renderer.isValid())
        return QPixmap();
    const int pixels = qRound(extent * devicePixelRatio);
    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    renderer.render(&painter, QRectF(0, 0, pixels, pixels));
    painter.end();
    image.setDevicePixelRatio(devicePixelRatio);
    return QPixmap::fromImage(image);
}

/*!
    Returns an icon of the logo \a name in \a color (black if invalid), with a faded picture for the disabled state. It
    is null if there is no such logo. Without a color the icon is drawn from the SVG file at whatever size it is shown
    at.

    \sa pixmap()
*/
QIcon QBrandIcons::icon(const QString &name, const QColor &color) {
    QString slug;
    if (!find(name, &slug))
        return QIcon();
    if (!color.isValid())
        return QIcon(QString::fromLatin1(folder) + QStringLiteral("icons/") + slug + QStringLiteral(".svg"));
    QColor faded = color;
    faded.setAlphaF(color.alphaF() * 0.4);
    QIcon result;
    for (const int pixels : {16, 20, 24, 30, 32, 36, 40, 48, 56, 64, 72, 96, 128}) {
        const QPixmap drawn = pixmap(name, pixels, color);
        if (drawn.isNull())
            return QIcon();
        result.addPixmap(drawn);
        result.addPixmap(pixmap(name, pixels, faded), QIcon::Disabled);
    }
    return result;
}
