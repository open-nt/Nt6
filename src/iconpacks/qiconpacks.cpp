// MIT License - see LICENSE
//
// The code is MIT licensed. The fonts that the build compiles into this library are of other projects, each under its
// own license: see third_party/icon-packs.
#include <QtIconPacks/qiconpacks.h>

#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qresource.h>
#include <QtGui/qfontdatabase.h>
#include <QtGui/qimage.h>
#include <QtGui/qpainter.h>

#include <map>
#include <mutex>

/*!
    \module NtIconPacks
    \title Nt Icon Packs
    \brief Icon fonts of Lucide, Material Design Icons, Phosphor, Tabler, Codicons, Eva, Simple Line and Bootstrap, in a package of their own (Nt only).

    The fonts are the work of other projects and are \b not MIT licensed. Each keeps its own license: Lucide is ISC,
    Material Design Icons Apache-2.0, Phosphor, Tabler, Eva, Simple Line and Bootstrap Icons MIT, and Codicons CC-BY-4.0
    (attribution to Microsoft). A
    program that ships a pack has to do what its license asks, in the main to keep the copyright notice and give its
    users the license text. The rest of Nt does not use this library; \c third_party/icon-packs has the licenses and where
    the fonts come from.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Widgets IconPacks)
    target_link_libraries(app PRIVATE Nt6::Widgets Nt6::IconPacks)
    \endcode

    The packs, by id:

    \table
    \header
        \li Id
        \li Icons
        \li License
    \row
        \li \c lucide
        \li Lucide, about 2,500 line icons
        \li ISC
    \row
        \li \c material-design
        \li Material Design Icons, about 7,400 icons
        \li Apache-2.0
    \row
        \li \c phosphor, \c phosphor-bold, \c phosphor-light, \c phosphor-thin, \c phosphor-fill
        \li Phosphor, about 1,500 icons in five weights
        \li MIT
    \row
        \li \c tabler, \c tabler-filled
        \li Tabler, about 5,600 line icons and 1,400 filled ones
        \li MIT
    \row
        \li \c codicons
        \li Codicons, about 750 icons of tools and code
        \li CC-BY-4.0
    \row
        \li \c bootstrap-icons
        \li Bootstrap Icons, about 2,000 icons
        \li MIT
    \row
        \li \c eva-icons
        \li Eva Icons, about 490 icons, filled and outlined
        \li MIT
    \row
        \li \c simple-line-icons
        \li Simple Line Icons, about 190 thin line icons
        \li MIT
    \endtable
*/

/*!
    \class QIconPacks
    \inmodule NtIconPacks
    \since 6.2
    \brief The QIconPacks class gives the icons of several open icon fonts as glyphs, fonts, pixmaps and icons (Nt only).

    A pack is chosen by its id, an icon by the name that its project gives it:

    \code
    button->setIcon(QIconPacks::icon("lucide", "house", button->palette().color(QPalette::ButtonText)));
    label->setFont(QIconPacks::font("phosphor-fill", 24));
    label->setText(QIconPacks::glyph("phosphor-fill", "heart"));
    \endcode

    A pack is loaded when it is first asked for. A build can hold only some of the packs, so ask packs() for what is
    there. Names differ from pack to pack: \c house is Lucide's, \c house-simple Phosphor's.

    \differences
    Qt has no such class. A glyph is one color in one font: there are no duotone or multi-color icons, and the Phosphor
    duotone and the thinner and heavier Tabler weights are not included. An icon keeps the color that it was made with.
    \enddifferences

    \sa {Nt Icon Packs}
*/

static void initResources() { Q_INIT_RESOURCE(nticonpacks); }

namespace {

const QString folder = QStringLiteral(":/nt/icon-packs/");

struct Pack {
    QString title;
    QString license;
    QString version;
    QString fontFile;
    QString namesFile;
    bool loaded = false;
    QString family;
    std::map<QString, char32_t> codes;
};

struct Data {
    std::map<QString, Pack> packs;
    std::mutex mutex;
};

Data &data() {
    static Data d;
    static std::once_flag once;
    std::call_once(once, [] {
        initResources();
        QFile json(folder + QStringLiteral("packs.json"));
        if (!json.open(QIODevice::ReadOnly))
            return;
        const QJsonObject object = QJsonDocument::fromJson(json.readAll()).object();
        for (const QString &key : object.keys()) {
            const QJsonObject entry = object.value(key).toObject();
            Pack pack;
            pack.title = entry.value(QStringLiteral("title")).toString();
            pack.license = entry.value(QStringLiteral("license")).toString();
            pack.version = entry.value(QStringLiteral("version")).toString();
            pack.fontFile = folder + entry.value(QStringLiteral("font")).toString();
            pack.namesFile = folder + entry.value(QStringLiteral("names")).toString();
            // A build can hold some of the packs only.
            if (QFile::exists(pack.fontFile) && QFile::exists(pack.namesFile))
                d.packs[key] = pack;
        }
    });
    return d;
}

// The pack with the font loaded and its names read, or null. The caller holds no lock; the data of a loaded pack does
// not change.
const Pack *load(const QString &id) {
    Data &d = data();
    std::lock_guard<std::mutex> lock(d.mutex);
    const auto it = d.packs.find(id);
    if (it == d.packs.end())
        return nullptr;
    Pack &pack = it->second;
    if (!pack.loaded) {
        pack.loaded = true;
        QFile names(pack.namesFile);
        if (names.open(QIODevice::ReadOnly)) {
            const QJsonObject object = QJsonDocument::fromJson(names.readAll()).object();
            for (const QString &key : object.keys())
                pack.codes[key] = static_cast<char32_t>(object.value(key).toString().toUInt(nullptr, 16));
        }
        QFile font(pack.fontFile);
        if (font.open(QIODevice::ReadOnly)) {
            const QStringList families =
                QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFontFromData(font.readAll()));
            if (!families.isEmpty())
                pack.family = families.first();
        }
    }
    return &pack;
}

} // namespace

/*!
    Returns the ids of the packs that this build holds, in order.
*/
QStringList QIconPacks::packs() {
    QStringList ids;
    for (const auto &entry : data().packs)
        ids.append(entry.first);
    return ids;
}

/*!
    Returns the name of the pack \a pack as its project writes it ("Phosphor Bold"), or an empty string if there is no
    such pack.
*/
QString QIconPacks::title(const QString &pack) {
    const auto &packs = data().packs;
    const auto it = packs.find(pack);
    return it == packs.end() ? QString() : it->second.title;
}

/*!
    Returns the SPDX name of the license of the pack \a pack ("MIT", "ISC"), or an empty string if there is no such
    pack. The text is in \c third_party/icon-packs and in the package that holds the fonts.
*/
QString QIconPacks::license(const QString &pack) {
    const auto &packs = data().packs;
    const auto it = packs.find(pack);
    return it == packs.end() ? QString() : it->second.license;
}

/*!
    Returns the version of the project that the pack \a pack is from, or an empty string if there is no such pack.
*/
QString QIconPacks::version(const QString &pack) {
    const auto &packs = data().packs;
    const auto it = packs.find(pack);
    return it == packs.end() ? QString() : it->second.version;
}

/*!
    Returns the names of the icons of the pack \a pack, in order, or an empty list if there is no such pack.
*/
QStringList QIconPacks::names(const QString &pack) {
    const Pack *p = load(pack);
    QStringList found;
    if (p)
        for (const auto &entry : p->codes)
            found.append(entry.first);
    return found;
}

/*!
    Returns \c true if the pack \a pack has an icon called \a name.

    \sa names()
*/
bool QIconPacks::hasIcon(const QString &pack, const QString &name) {
    const Pack *p = load(pack);
    return p && p->codes.count(name) != 0;
}

/*!
    Returns the glyph of the icon \a name of \a pack as a string, to draw with font(), or an empty string if there is no
    such icon.
*/
QString QIconPacks::glyph(const QString &pack, const QString &name) {
    const Pack *p = load(pack);
    if (!p)
        return QString();
    const auto it = p->codes.find(name);
    return it == p->codes.end() ? QString() : QString::fromUcs4(&it->second, 1);
}

/*!
    Returns the family name of the font of \a pack, which is registered with the application when the pack is first
    used. It is empty if there is no such pack or the font could not be loaded.
*/
QString QIconPacks::fontFamily(const QString &pack) {
    const Pack *p = load(pack);
    return p ? p->family : QString();
}

/*!
    Returns the font of \a pack at \a pixelSize pixels. An icon is as wide and high as the size.
*/
QFont QIconPacks::font(const QString &pack, int pixelSize) {
    QFont result(fontFamily(pack));
    result.setPixelSize(pixelSize);
    return result;
}

/*!
    Returns the icon \a name of \a pack drawn \a extent wide and high in logical pixels, for a screen with
    \a devicePixelRatio device pixels to each, in \a color (black if invalid). The pixmap is null if there is no such
    icon, \a extent is not positive, or the font could not be loaded or drawn.
*/
QPixmap QIconPacks::pixmap(const QString &pack, const QString &name, int extent, const QColor &color,
                           qreal devicePixelRatio) {
    const QString text = glyph(pack, name);
    if (text.isEmpty() || extent <= 0 || devicePixelRatio <= 0 || fontFamily(pack).isEmpty())
        return QPixmap();
    const int pixels = qRound(extent * devicePixelRatio);
    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setFont(font(pack, pixels));
    painter.setPen(color.isValid() ? color : QColor(Qt::black));
    painter.drawText(QRectF(0, 0, pixels, pixels), Qt::AlignCenter, text);
    painter.end();
    image.setDevicePixelRatio(devicePixelRatio);
    return QPixmap::fromImage(image);
}

/*!
    Returns an icon of \a name of \a pack in \a color (black if invalid), which holds pixmaps of the common sizes and
    screen densities, and a faded one for the disabled state. It is null if there is no such icon.

    \sa pixmap()
*/
QIcon QIconPacks::icon(const QString &pack, const QString &name, const QColor &color) {
    if (!hasIcon(pack, name))
        return QIcon();
    const QColor normal = color.isValid() ? color : QColor(Qt::black);
    QColor faded = normal;
    faded.setAlphaF(normal.alphaF() * 0.4);
    QIcon result;
    for (const int pixels : {16, 20, 24, 30, 32, 36, 40, 48, 56, 64, 72, 96, 128}) {
        const QPixmap drawn = pixmap(pack, name, pixels, normal);
        if (drawn.isNull())
            return QIcon();
        result.addPixmap(drawn);
        result.addPixmap(pixmap(pack, name, pixels, faded), QIcon::Disabled);
    }
    return result;
}
