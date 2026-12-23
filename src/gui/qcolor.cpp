// MIT License - see LICENSE
#include <QtGui/qcolor.h>

#include <QtCore/qdebug.h>
#include <QtCore/qvariant.h>

#include <algorithm>
#include <cmath>

namespace {

struct NamedColor {
    const char *name;
    QRgb rgb;
};

// The names besides the #rgb forms: the color keywords of SVG 1.1 and CSS, in alphabetical order, and "transparent".
constexpr NamedColor kNamedColors[] = {
    {"aliceblue", 0xfff0f8ffu},
    {"antiquewhite", 0xfffaebd7u},
    {"aqua", 0xff00ffffu},
    {"aquamarine", 0xff7fffd4u},
    {"azure", 0xfff0ffffu},
    {"beige", 0xfff5f5dcu},
    {"bisque", 0xffffe4c4u},
    {"black", 0xff000000u},
    {"blanchedalmond", 0xffffebcdu},
    {"blue", 0xff0000ffu},
    {"blueviolet", 0xff8a2be2u},
    {"brown", 0xffa52a2au},
    {"burlywood", 0xffdeb887u},
    {"cadetblue", 0xff5f9ea0u},
    {"chartreuse", 0xff7fff00u},
    {"chocolate", 0xffd2691eu},
    {"coral", 0xffff7f50u},
    {"cornflowerblue", 0xff6495edu},
    {"cornsilk", 0xfffff8dcu},
    {"crimson", 0xffdc143cu},
    {"cyan", 0xff00ffffu},
    {"darkblue", 0xff00008bu},
    {"darkcyan", 0xff008b8bu},
    {"darkgoldenrod", 0xffb8860bu},
    {"darkgray", 0xffa9a9a9u},
    {"darkgreen", 0xff006400u},
    {"darkgrey", 0xffa9a9a9u},
    {"darkkhaki", 0xffbdb76bu},
    {"darkmagenta", 0xff8b008bu},
    {"darkolivegreen", 0xff556b2fu},
    {"darkorange", 0xffff8c00u},
    {"darkorchid", 0xff9932ccu},
    {"darkred", 0xff8b0000u},
    {"darksalmon", 0xffe9967au},
    {"darkseagreen", 0xff8fbc8fu},
    {"darkslateblue", 0xff483d8bu},
    {"darkslategray", 0xff2f4f4fu},
    {"darkslategrey", 0xff2f4f4fu},
    {"darkturquoise", 0xff00ced1u},
    {"darkviolet", 0xff9400d3u},
    {"deeppink", 0xffff1493u},
    {"deepskyblue", 0xff00bfffu},
    {"dimgray", 0xff696969u},
    {"dimgrey", 0xff696969u},
    {"dodgerblue", 0xff1e90ffu},
    {"firebrick", 0xffb22222u},
    {"floralwhite", 0xfffffaf0u},
    {"forestgreen", 0xff228b22u},
    {"fuchsia", 0xffff00ffu},
    {"gainsboro", 0xffdcdcdcu},
    {"ghostwhite", 0xfff8f8ffu},
    {"gold", 0xffffd700u},
    {"goldenrod", 0xffdaa520u},
    {"gray", 0xff808080u},
    {"green", 0xff008000u},
    {"greenyellow", 0xffadff2fu},
    {"grey", 0xff808080u},
    {"honeydew", 0xfff0fff0u},
    {"hotpink", 0xffff69b4u},
    {"indianred", 0xffcd5c5cu},
    {"indigo", 0xff4b0082u},
    {"ivory", 0xfffffff0u},
    {"khaki", 0xfff0e68cu},
    {"lavender", 0xffe6e6fau},
    {"lavenderblush", 0xfffff0f5u},
    {"lawngreen", 0xff7cfc00u},
    {"lemonchiffon", 0xfffffacdu},
    {"lightblue", 0xffadd8e6u},
    {"lightcoral", 0xfff08080u},
    {"lightcyan", 0xffe0ffffu},
    {"lightgoldenrodyellow", 0xfffafad2u},
    {"lightgray", 0xffd3d3d3u},
    {"lightgreen", 0xff90ee90u},
    {"lightgrey", 0xffd3d3d3u},
    {"lightpink", 0xffffb6c1u},
    {"lightsalmon", 0xffffa07au},
    {"lightseagreen", 0xff20b2aau},
    {"lightskyblue", 0xff87cefau},
    {"lightslategray", 0xff778899u},
    {"lightslategrey", 0xff778899u},
    {"lightsteelblue", 0xffb0c4deu},
    {"lightyellow", 0xffffffe0u},
    {"lime", 0xff00ff00u},
    {"limegreen", 0xff32cd32u},
    {"linen", 0xfffaf0e6u},
    {"magenta", 0xffff00ffu},
    {"maroon", 0xff800000u},
    {"mediumaquamarine", 0xff66cdaau},
    {"mediumblue", 0xff0000cdu},
    {"mediumorchid", 0xffba55d3u},
    {"mediumpurple", 0xff9370dbu},
    {"mediumseagreen", 0xff3cb371u},
    {"mediumslateblue", 0xff7b68eeu},
    {"mediumspringgreen", 0xff00fa9au},
    {"mediumturquoise", 0xff48d1ccu},
    {"mediumvioletred", 0xffc71585u},
    {"midnightblue", 0xff191970u},
    {"mintcream", 0xfff5fffau},
    {"mistyrose", 0xffffe4e1u},
    {"moccasin", 0xffffe4b5u},
    {"navajowhite", 0xffffdeadu},
    {"navy", 0xff000080u},
    {"oldlace", 0xfffdf5e6u},
    {"olive", 0xff808000u},
    {"olivedrab", 0xff6b8e23u},
    {"orange", 0xffffa500u},
    {"orangered", 0xffff4500u},
    {"orchid", 0xffda70d6u},
    {"palegoldenrod", 0xffeee8aau},
    {"palegreen", 0xff98fb98u},
    {"paleturquoise", 0xffafeeeeu},
    {"palevioletred", 0xffdb7093u},
    {"papayawhip", 0xffffefd5u},
    {"peachpuff", 0xffffdab9u},
    {"peru", 0xffcd853fu},
    {"pink", 0xffffc0cbu},
    {"plum", 0xffdda0ddu},
    {"powderblue", 0xffb0e0e6u},
    {"purple", 0xff800080u},
    {"red", 0xffff0000u},
    {"rosybrown", 0xffbc8f8fu},
    {"royalblue", 0xff4169e1u},
    {"saddlebrown", 0xff8b4513u},
    {"salmon", 0xfffa8072u},
    {"sandybrown", 0xfff4a460u},
    {"seagreen", 0xff2e8b57u},
    {"seashell", 0xfffff5eeu},
    {"sienna", 0xffa0522du},
    {"silver", 0xffc0c0c0u},
    {"skyblue", 0xff87ceebu},
    {"slateblue", 0xff6a5acdu},
    {"slategray", 0xff708090u},
    {"slategrey", 0xff708090u},
    {"snow", 0xfffffafau},
    {"springgreen", 0xff00ff7fu},
    {"steelblue", 0xff4682b4u},
    {"tan", 0xffd2b48cu},
    {"teal", 0xff008080u},
    {"thistle", 0xffd8bfd8u},
    {"tomato", 0xffff6347u},
    {"transparent", 0x00000000u},
    {"turquoise", 0xff40e0d0u},
    {"violet", 0xffee82eeu},
    {"wheat", 0xfff5deb3u},
    {"white", 0xffffffffu},
    {"whitesmoke", 0xfff5f5f5u},
    {"yellow", 0xffffff00u},
    {"yellowgreen", 0xff9acd32u},
};

int clamp255(int v) { return std::clamp(v, 0, 255); }

int hexDigit(QChar c) {
    const ushort u = c.unicode();
    if (u >= '0' && u <= '9')
        return u - '0';
    if (u >= 'a' && u <= 'f')
        return u - 'a' + 10;
    if (u >= 'A' && u <= 'F')
        return u - 'A' + 10;
    return -1;
}

// Parses #RGB, #RRGGBB and #AARRGGBB; returns false if `s` is not one of them.
bool parseHex(const QString &s, QRgb *out) {
    if (s.size() < 2 || s.at(0) != QChar('#'))
        return false;
    const qsizetype digits = s.size() - 1;
    if (digits != 3 && digits != 6 && digits != 8)
        return false;
    unsigned values[8] = {};
    for (qsizetype i = 0; i < digits; ++i) {
        const int d = hexDigit(s.at(i + 1));
        if (d < 0)
            return false;
        values[i] = static_cast<unsigned>(d);
    }
    if (digits == 3)
        *out =
            qRgb(static_cast<int>(values[0] * 17), static_cast<int>(values[1] * 17), static_cast<int>(values[2] * 17));
    else if (digits == 6)
        *out = qRgb(static_cast<int>(values[0] * 16 + values[1]), static_cast<int>(values[2] * 16 + values[3]),
                    static_cast<int>(values[4] * 16 + values[5]));
    else
        *out = qRgba(static_cast<int>(values[2] * 16 + values[3]), static_cast<int>(values[4] * 16 + values[5]),
                     static_cast<int>(values[6] * 16 + values[7]), static_cast<int>(values[0] * 16 + values[1]));
    return true;
}

bool lookup(const QString &name, QRgb *out) {
    if (parseHex(name, out))
        return true;
    const QByteArray key = name.toLower().toLatin1();
    for (const NamedColor &c : kNamedColors) {
        if (key == c.name) {
            *out = c.rgb;
            return true;
        }
    }
    return false;
}

} // namespace

/*!
    \class QColor
    \brief The QColor class provides colors based on RGB values.

    A color is a red, green, blue and alpha value, each from 0 to 255. It can
    be built from components, a QRgb, a Qt::GlobalColor or a name such as
    \c{"#ff8000"} or \c{"steelblue"}:

    \code
    QColor orange(255, 128, 0);
    QColor translucent = QColor::fromRgb(0, 0, 255, 128);
    QColor named("#336699");
    \endcode

    A default-constructed QColor is invalid; isValid() returns \c false.

    \differences
    A color is always stored as RGB: HSV, HSL and CMYK values are worked out from
    the RGB ones, so that they may come back off by one, spec() reports \c Rgb,
    and toHsv(), toHsl(), toCmyk(), toExtendedRgb() and convertTo() return the
    color as it is. Each component has 8 bits, so the floating-point accessors and
    rgba64() are quantized to 1/255, and extended RGB values outside 0 to 1 are
    clamped. Color names are the \c #rgb, \c #rrggbb and \c #aarrggbb forms and
    the SVG color names. There are no QDataStream conversions and no constructor
    from a Spec and raw components.
    \enddifferences

    \sa QBrush, QPen, QImage
*/

/*!
    \enum QColor::Spec

    This enum describes how a color is specified.

    \value Invalid The color is not valid.
    \value Rgb The color is specified by red, green and blue.
    \value Hsv Accepted for compatibility; colors are always reported as Rgb.
    \value Cmyk Accepted for compatibility; colors are always reported as Rgb.
    \value Hsl Accepted for compatibility; colors are always reported as Rgb.
    \value ExtendedRgb Accepted for compatibility; colors are always reported as Rgb.
*/

/*!
    \namespace QColorConstants
    \inmodule NtGui
    \since 5.14
    \brief The QColorConstants namespace contains QColor constants: the colors of Qt::GlobalColor and, in
    QColorConstants::Svg, the colors of the SVG specification.

    \code
    painter.setPen(QColorConstants::Svg::steelblue);
    painter.fillRect(rect, QColorConstants::DarkGray);
    \endcode
*/

/*!
    \namespace QColorConstants::Svg
    \inmodule NtGui
    \since 5.14
    \brief The QColorConstants::Svg namespace contains the colors of the SVG specification as QColor constants.
*/

/*!
    \class QRgba64
    \inmodule NtGui
    \since 5.6
    \brief The QRgba64 struct contains a 64-bit RGB color: red, green, blue and alpha, 16 bits each.

    \code
    QRgba64 c = qRgba64(0xffff, 0x8000, 0, 0xffff);
    uint argb = c.toArgb32(); // 0xffff8000
    \endcode

    \differences
    None.
    \enddifferences

    \sa QColor::rgba64(), QColor::fromRgba64()
*/

/*!
    \enum QColor::NameFormat

    This enum selects the form of name().

    \value HexRgb \c #RRGGBB.
    \value HexArgb \c #AARRGGBB.
*/

/*!
    \fn QColor::QColor()

    Constructs an invalid color.

    \sa isValid()
*/

/*!
    \fn QColor::QColor(Qt::GlobalColor color)

    Constructs a color for the predefined \a color.
*/

/*!
    \fn QColor::QColor(int r, int g, int b, int a)

    Constructs a color with the components \a r, \a g, \a b and \a a, each
    clamped to the range 0 to 255.
*/

/*!
    \fn QColor::QColor(QRgb rgb)

    Constructs an opaque color from \a rgb. The alpha byte of \a rgb is
    ignored; use fromRgba() to keep it.
*/

/*!
    Constructs a color from \a name, which is a hex form or a color name. The
    color is invalid if the name is not recognized.

    \sa setNamedColor()
*/
QColor::QColor(const QString &name) { setNamedColor(name); }

/*!
    \overload

    Constructs a color from the Latin-1 string \a name.
*/
QColor::QColor(const char *name) { setNamedColor(QString::fromLatin1(name)); }

/*!
    \fn bool QColor::isValid() const

    Returns \c true if the color is valid; otherwise returns \c false.
*/

/*!
    \fn QColor::Spec QColor::spec() const

    Returns \c Rgb for a valid color and \c Invalid otherwise.
*/

/*!
    Returns the name of the color in the given \a format: \c #RRGGBB for \c HexRgb
    and \c #AARRGGBB for \c HexArgb. An invalid color gives an empty string.

    \sa setNamedColor()
*/
QString QColor::name(NameFormat format) const {
    if (!m_valid)
        return QString();
    static const char digits[] = "0123456789abcdef";
    QString s = QString::fromLatin1("#");
    auto append = [&s](int v) {
        s.append(QChar(static_cast<ushort>(digits[(v >> 4) & 0xf])));
        s.append(QChar(static_cast<ushort>(digits[v & 0xf])));
    };
    if (format == HexArgb)
        append(m_a);
    append(m_r);
    append(m_g);
    append(m_b);
    return s;
}

/*!
    Sets the color to the one called \a name: \c #rgb, \c #rrggbb,
    \c #aarrggbb or a color name, in any case. The color becomes invalid if
    \a name is not recognized.

    \sa isValidColor(), name()
*/
void QColor::setNamedColor(const QString &name) {
    QRgb rgb = 0;
    if (!lookup(name, &rgb)) {
        *this = QColor();
        return;
    }
    *this = fromRgba(rgb);
}

/*!
    Returns \c true if \a name is a color name that setNamedColor() accepts.
*/
bool QColor::isValidColor(const QString &name) {
    QRgb rgb = 0;
    return lookup(name, &rgb);
}

/*!
    Returns the color called \a name, or an invalid color.

    \sa setNamedColor()
*/
QColor QColor::fromString(const QString &name) { return QColor(name); }

/*!
    \fn int QColor::red() const

    Returns the red component, from 0 to 255.

    \sa setRed(), redF()
*/

/*!
    \fn int QColor::green() const

    Returns the green component, from 0 to 255.

    \sa setGreen(), greenF()
*/

/*!
    \fn int QColor::blue() const

    Returns the blue component, from 0 to 255.

    \sa setBlue(), blueF()
*/

/*!
    \fn int QColor::alpha() const

    Returns the alpha component, from 0 (transparent) to 255 (opaque).

    \sa setAlpha(), alphaF()
*/

/*!
    Sets the red component to \a red, clamped to 0 to 255. The color becomes
    valid.

    \sa red()
*/
void QColor::setRed(int red) {
    m_r = static_cast<unsigned char>(clamp255(red));
    m_valid = true;
}

/*!
    Sets the green component to \a green, clamped to 0 to 255. The color
    becomes valid.

    \sa green()
*/
void QColor::setGreen(int green) {
    m_g = static_cast<unsigned char>(clamp255(green));
    m_valid = true;
}

/*!
    Sets the blue component to \a blue, clamped to 0 to 255. The color becomes
    valid.

    \sa blue()
*/
void QColor::setBlue(int blue) {
    m_b = static_cast<unsigned char>(clamp255(blue));
    m_valid = true;
}

/*!
    Sets the alpha component to \a alpha, clamped to 0 to 255. The color
    becomes valid.

    \sa alpha()
*/
void QColor::setAlpha(int alpha) {
    m_a = static_cast<unsigned char>(clamp255(alpha));
    m_valid = true;
}

/*!
    \fn qreal QColor::redF() const

    Returns the red component from 0.0 to 1.0.

    \sa red(), setRedF()
*/

/*!
    \fn qreal QColor::greenF() const

    Returns the green component from 0.0 to 1.0.

    \sa green(), setGreenF()
*/

/*!
    \fn qreal QColor::blueF() const

    Returns the blue component from 0.0 to 1.0.

    \sa blue(), setBlueF()
*/

/*!
    \fn qreal QColor::alphaF() const

    Returns the alpha component from 0.0 to 1.0.

    \sa alpha(), setAlphaF()
*/

/*!
    Sets the red component to \a red, from 0.0 to 1.0.

    \sa redF()
*/
void QColor::setRedF(qreal red) { setRed(qRound(red * 255.0)); }

/*!
    Sets the green component to \a green, from 0.0 to 1.0.

    \sa greenF()
*/
void QColor::setGreenF(qreal green) { setGreen(qRound(green * 255.0)); }

/*!
    Sets the blue component to \a blue, from 0.0 to 1.0.

    \sa blueF()
*/
void QColor::setBlueF(qreal blue) { setBlue(qRound(blue * 255.0)); }

/*!
    Sets the alpha component to \a alpha, from 0.0 to 1.0.

    \sa alphaF()
*/
void QColor::setAlphaF(qreal alpha) { setAlpha(qRound(alpha * 255.0)); }

/*!
    Stores the components in \a r, \a g, \a b and, if not null, \a a.

    \sa setRgb()
*/
void QColor::getRgb(int *r, int *g, int *b, int *a) const {
    *r = m_r;
    *g = m_g;
    *b = m_b;
    if (a)
        *a = m_a;
}

/*!
    Sets the color to the components \a r, \a g, \a b and \a a.

    \sa getRgb()
*/
void QColor::setRgb(int r, int g, int b, int a) { *this = QColor(r, g, b, a); }

/*!
    \overload

    Sets the color to \a rgb, with full opacity.
*/
void QColor::setRgb(QRgb rgb) { *this = QColor(rgb); }

/*!
    Sets the color to \a rgba, including its alpha byte.

    \sa rgba()
*/
void QColor::setRgba(QRgb rgba) { *this = fromRgba(rgba); }

/*!
    \fn QRgb QColor::rgb() const

    Returns the color as an opaque QRgb; the alpha component is dropped.

    \sa rgba()
*/

/*!
    \fn QRgb QColor::rgba() const

    Returns the color as a QRgb that includes the alpha component.

    \sa rgb()
*/

/*!
    Returns the color with the components \a r, \a g, \a b and \a a.
*/
QColor QColor::fromRgb(int r, int g, int b, int a) { return QColor(r, g, b, a); }

/*!
    \overload

    Returns the opaque color for \a rgb.
*/
QColor QColor::fromRgb(QRgb rgb) { return QColor(rgb); }

/*!
    Returns the color for \a rgba, including its alpha byte.
*/
QColor QColor::fromRgba(QRgb rgba) { return QColor(qRed(rgba), qGreen(rgba), qBlue(rgba), qAlpha(rgba)); }

/*!
    Returns the color with the components \a r, \a g, \a b and \a a, each from
    0.0 to 1.0.
*/
QColor QColor::fromRgbF(qreal r, qreal g, qreal b, qreal a) {
    return QColor(qRound(r * 255.0), qRound(g * 255.0), qRound(b * 255.0), qRound(a * 255.0));
}

namespace {

struct HsvValue {
    int h; // -1 for grays
    int s;
    int v;
};

HsvValue hsvValue(int r, int g, int b) {
    const int mx = std::max({r, g, b});
    const int mn = std::min({r, g, b});
    const int delta = mx - mn;
    HsvValue out{-1, mx == 0 ? 0 : delta * 255 / mx, mx};
    if (delta == 0)
        return out;
    double h;
    if (mx == r)
        h = static_cast<double>(g - b) / delta;
    else if (mx == g)
        h = 2.0 + static_cast<double>(b - r) / delta;
    else
        h = 4.0 + static_cast<double>(r - g) / delta;
    h *= 60.0;
    if (h < 0.0)
        h += 360.0;
    out.h = static_cast<int>(h) % 360;
    return out;
}

} // namespace

/*!
    Returns the hue, from 0 to 359, or -1 for a gray.

    \sa saturation(), value()
*/
int QColor::hue() const noexcept { return hsvValue(m_r, m_g, m_b).h; }

/*!
    Returns the HSV saturation, from 0 to 255.

    \sa hue(), value()
*/
int QColor::saturation() const noexcept { return hsvValue(m_r, m_g, m_b).s; }

/*!
    Returns the HSV value, from 0 to 255.

    \sa hue(), saturation()
*/
int QColor::value() const noexcept { return hsvValue(m_r, m_g, m_b).v; }

/*!
    Returns the lightness of the color in the HSL model, from 0 (black) to 255 (white): the mean of its largest and
    smallest component.

    \sa lightnessF(), value()
*/
int QColor::lightness() const noexcept {
    const int hi = std::max({m_r, m_g, m_b});
    const int lo = std::min({m_r, m_g, m_b});
    return (hi + lo) / 2;
}

/*!
    Returns the lightness from 0.0 to 1.0.

    \sa lightness()
*/
qreal QColor::lightnessF() const noexcept { return lightness() / 255.0; }

/*!
    Returns the color with hue \a h (0 to 359), saturation \a s, value \a v
    and alpha \a a (each 0 to 255). A negative \a h gives a gray.
*/
QColor QColor::fromHsv(int h, int s, int v, int a) {
    s = clamp255(s);
    v = clamp255(v);
    if (s == 0 || h < 0)
        return QColor(v, v, v, a);
    const double hh = (h % 360) / 60.0;
    const int sector = static_cast<int>(hh);
    const double f = hh - sector;
    const int p = qRound(v * (1.0 - s / 255.0));
    const int q = qRound(v * (1.0 - s / 255.0 * f));
    const int t = qRound(v * (1.0 - s / 255.0 * (1.0 - f)));
    switch (sector) {
    case 0:
        return QColor(v, t, p, a);
    case 1:
        return QColor(q, v, p, a);
    case 2:
        return QColor(p, v, t, a);
    case 3:
        return QColor(p, q, v, a);
    case 4:
        return QColor(t, p, v, a);
    default:
        return QColor(v, p, q, a);
    }
}

namespace {

struct HslValue {
    double h; // from 0 to under 360; -1 for grays
    double s; // from 0 to 1
    double l;
};

HslValue hslOf(int r, int g, int b) {
    const int hi = std::max({r, g, b});
    const int lo = std::min({r, g, b});
    const int delta = hi - lo;
    HslValue out{-1.0, 0.0, (hi + lo) / 510.0};
    if (delta == 0)
        return out;
    out.s = static_cast<double>(delta) / (hi + lo <= 255 ? hi + lo : 510 - hi - lo);
    double h = hi == r   ? static_cast<double>(g - b) / delta
               : hi == g ? 2.0 + static_cast<double>(b - r) / delta
                         : 4.0 + static_cast<double>(r - g) / delta;
    h *= 60.0;
    out.h = h < 0.0 ? h + 360.0 : h;
    return out;
}

// The red, green and blue, from 0 to 1, of a hue in degrees (negative for a gray), saturation and lightness.
void rgbOfHsl(double h, double s, double l, double rgb[3]) {
    const double chroma = h < 0.0 ? 0.0 : (1.0 - std::fabs(2.0 * l - 1.0)) * s;
    const double sector = h < 0.0 ? 0.0 : std::fmod(h, 360.0) / 60.0;
    const double second = chroma * (1.0 - std::fabs(std::fmod(sector, 2.0) - 1.0));
    const double low = l - chroma / 2.0;
    const int at = static_cast<int>(sector) % 6;
    // Which of red, green and blue is the largest in this sector, and which the second.
    const int largest[] = {0, 1, 1, 2, 2, 0};
    const int middle[] = {1, 0, 2, 1, 0, 2};
    rgb[0] = rgb[1] = rgb[2] = low;
    rgb[largest[at]] += chroma;
    rgb[middle[at]] += second;
}

} // namespace

/*!
    Returns the hue in the HSL model, from 0 to 359, or -1 for a gray. It is the same as hue().

    \sa hslSaturation(), lightness()
*/
int QColor::hslHue() const noexcept { return hue(); }

/*!
    Returns the saturation in the HSL model, from 0 to 255.

    \sa hslHue(), lightness()
*/
int QColor::hslSaturation() const noexcept { return qRound(hslOf(m_r, m_g, m_b).s * 255.0); }

/*!
    Returns the hue in the HSL model as a part of a turn, from 0.0 to under 1.0, or -1.0 for a gray.
*/
qreal QColor::hslHueF() const noexcept {
    const double h = hslOf(m_r, m_g, m_b).h;
    return h < 0.0 ? -1.0 : h / 360.0;
}

/*!
    Returns the saturation in the HSL model, from 0.0 to 1.0.
*/
qreal QColor::hslSaturationF() const noexcept { return hslOf(m_r, m_g, m_b).s; }

/*!
    Stores the hue in \a h, the saturation in \a s, the lightness in \a l and, if it is not null, the alpha in \a a.

    \sa setHsl(), getHslF()
*/
void QColor::getHsl(int *h, int *s, int *l, int *a) const {
    *h = hslHue();
    *s = hslSaturation();
    *l = lightness();
    if (a)
        *a = m_a;
}

/*!
    Stores the hue in \a h (a part of a turn, -1 for a gray), the saturation in \a s, the lightness in \a l and, if
    it is not null, the alpha in \a a, the last three from 0.0 to 1.0.

    \sa setHslF(), getHsl()
*/
void QColor::getHslF(float *h, float *s, float *l, float *a) const {
    const HslValue value = hslOf(m_r, m_g, m_b);
    *h = value.h < 0.0 ? -1.0F : static_cast<float>(value.h / 360.0);
    *s = static_cast<float>(value.s);
    *l = static_cast<float>(value.l);
    if (a)
        *a = static_cast<float>(alphaF());
}

/*!
    Returns the color with the hue \a h (0 to 359, or -1 for a gray; 360 and more go round again), the saturation
    \a s, the lightness \a l and the alpha \a a (each 0 to 255). The color is invalid if a value is out of range.

    \sa setHsl()
*/
QColor QColor::fromHsl(int h, int s, int l, int a) {
    if (h < -1 || s < 0 || s > 255 || l < 0 || l > 255 || a < 0 || a > 255)
        return QColor();
    double rgb[3];
    rgbOfHsl(h, s / 255.0, l / 255.0, rgb);
    return QColor(qRound(rgb[0] * 255.0), qRound(rgb[1] * 255.0), qRound(rgb[2] * 255.0), a);
}

/*!
    Returns the color with the hue \a h (a part of a turn from 0.0 to 1.0, or -1.0 for a gray), the saturation \a s,
    the lightness \a l and the alpha \a a (each 0.0 to 1.0). The color is invalid if a value is out of range.

    \sa setHslF()
*/
QColor QColor::fromHslF(float h, float s, float l, float a) {
    const auto outside = [](float v) { return !(v >= 0.0F && v <= 1.0F); };
    if ((outside(h) && h != -1.0F) || outside(s) || outside(l) || outside(a))
        return QColor();
    double rgb[3];
    rgbOfHsl(h == -1.0F ? -1.0 : static_cast<double>(h) * 360.0, static_cast<double>(s), static_cast<double>(l), rgb);
    return fromRgbF(rgb[0], rgb[1], rgb[2], static_cast<double>(a));
}

/*!
    Sets the color from the hue \a h, the saturation \a s, the lightness \a l and the alpha \a a, as fromHsl()
    takes them.
*/
void QColor::setHsl(int h, int s, int l, int a) { *this = fromHsl(h, s, l, a); }

/*!
    Sets the color from the hue \a h, the saturation \a s, the lightness \a l and the alpha \a a, as fromHslF()
    takes them.
*/
void QColor::setHslF(float h, float s, float l, float a) { *this = fromHslF(h, s, l, a); }

/*!
    \fn QColor QColor::toHsl() const

    Returns the color. Nt stores every color as RGB, so there is nothing to convert; hslHue(), hslSaturation() and
    lightness() work on any color.
*/

/*!
    Returns a lighter color. A \a factor of 150 makes the value 50% higher;
    100 or less returns the color unchanged. Black becomes dark gray.

    \sa darker()
*/
QColor QColor::lighter(int factor) const {
    if (factor <= 0)
        return *this;
    if (factor < 100)
        return darker(10000 / factor);
    HsvValue c = hsvValue(m_r, m_g, m_b);
    c.v = c.v * factor / 100;
    if (c.v > 255) {
        c.s -= c.v - 255;
        if (c.s < 0)
            c.s = 0;
        c.v = 255;
    }
    if (c.v == 0 && factor > 100)
        c.v = factor * 255 / 1000;
    QColor out = fromHsv(c.h, c.s, c.v, m_a);
    out.m_valid = m_valid;
    return out;
}

/*!
    Returns a darker color. A \a factor of 200 halves the value; 100 or less
    returns the color unchanged.

    \sa lighter()
*/
QColor QColor::darker(int factor) const {
    if (factor <= 0)
        return *this;
    if (factor < 100)
        return lighter(10000 / factor);
    const HsvValue c = hsvValue(m_r, m_g, m_b);
    QColor out = fromHsv(c.h, c.s, c.v * 100 / factor, m_a);
    out.m_valid = m_valid;
    return out;
}

/*!
    \since 6.0
    Returns the names of the colors that setNamedColor() knows: the colors of the SVG specification and
    \c transparent.
*/
QStringList QColor::colorNames() {
    QStringList names;
    names.reserve(static_cast<qsizetype>(sizeof(kNamedColors) / sizeof(kNamedColors[0])));
    for (const NamedColor &c : kNamedColors)
        names.append(QString::fromLatin1(c.name));
    return names;
}

/*!
    \fn bool QColor::isValidColorName(const QString &name)
    \since 6.4

    Returns \c true if \a name is a color name that setNamedColor() accepts; the same as isValidColor().
*/

/*!
    Stores the components, each from 0.0 to 1.0, in \a r, \a g, \a b and, if not null, \a a.

    \sa setRgbF(), getRgb()
*/
void QColor::getRgbF(float *r, float *g, float *b, float *a) const {
    *r = static_cast<float>(m_r) / 255.0F;
    *g = static_cast<float>(m_g) / 255.0F;
    *b = static_cast<float>(m_b) / 255.0F;
    if (a)
        *a = static_cast<float>(m_a) / 255.0F;
}

/*!
    Sets the color to the components \a r, \a g, \a b and \a a, each from 0.0 to 1.0.

    \sa getRgbF(), fromRgbF()
*/
void QColor::setRgbF(float r, float g, float b, float a) {
    *this = fromRgbF(static_cast<qreal>(r), static_cast<qreal>(g), static_cast<qreal>(b), static_cast<qreal>(a));
}

namespace {

quint16 wide(int value) { return static_cast<quint16>(value * 257); }
int narrowTo8(quint16 value) { return (value * 255 + 0x7fff) / 0xffff; }

} // namespace

/*!
    \since 5.6
    Returns the color as a QRgba64, each component widened to 16 bits.

    \sa fromRgba64()
*/
QRgba64 QColor::rgba64() const noexcept { return QRgba64::fromRgba64(wide(m_r), wide(m_g), wide(m_b), wide(m_a)); }

/*!
    \since 5.6
    Sets the color to \a rgba, rounded to 8 bits a component.

    \sa rgba64()
*/
void QColor::setRgba64(QRgba64 rgba) { *this = fromRgba64(rgba); }

/*!
    \since 5.6
    Returns the color with the 16-bit components \a r, \a g, \a b and \a a, rounded to 8 bits each.
*/
QColor QColor::fromRgba64(ushort r, ushort g, ushort b, ushort a) noexcept {
    return QColor(narrowTo8(r), narrowTo8(g), narrowTo8(b), narrowTo8(a));
}

/*!
    \since 5.6
    \overload
    Returns the color for \a rgba, rounded to 8 bits a component.
*/
QColor QColor::fromRgba64(QRgba64 rgba) noexcept {
    return fromRgba64(rgba.red(), rgba.green(), rgba.blue(), rgba.alpha());
}

namespace {

struct HsvF {
    double h; // degrees from 0 to under 360; -1 for grays
    double s; // 0 to 1
    double v; // 0 to 1
};

HsvF hsvOf(int r, int g, int b) {
    const int mx = std::max({r, g, b});
    const int mn = std::min({r, g, b});
    const int delta = mx - mn;
    HsvF out{-1.0, mx == 0 ? 0.0 : static_cast<double>(delta) / mx, mx / 255.0};
    if (delta == 0)
        return out;
    double h = mx == r   ? static_cast<double>(g - b) / delta
               : mx == g ? 2.0 + static_cast<double>(b - r) / delta
                         : 4.0 + static_cast<double>(r - g) / delta;
    h *= 60.0;
    out.h = h < 0.0 ? h + 360.0 : h;
    return out;
}

int clampFloat255(float value) { return qRound(static_cast<double>(qBound(0.0F, value, 1.0F) * 255.0F)); }

} // namespace

/*!
    Returns the color with the hue \a h, from 0.0 to 1.0 (a turn; negative for a gray), the saturation \a s, the
    value \a v and the alpha \a a, each from 0.0 to 1.0.

    \sa fromHsv(), getHsvF()
*/
QColor QColor::fromHsvF(float h, float s, float v, float a) {
    const float sat = qBound(0.0F, s, 1.0F);
    const float val = qBound(0.0F, v, 1.0F);
    if (h < 0.0F || sat == 0.0F)
        return QColor(clampFloat255(val), clampFloat255(val), clampFloat255(val), clampFloat255(a));
    const double hh = std::fmod(static_cast<double>(h) * 360.0, 360.0) / 60.0;
    const int sector = static_cast<int>(hh) % 6;
    const double f = hh - std::floor(hh);
    const double p = static_cast<double>(val) * (1.0 - static_cast<double>(sat));
    const double q = static_cast<double>(val) * (1.0 - static_cast<double>(sat) * f);
    const double t = static_cast<double>(val) * (1.0 - static_cast<double>(sat) * (1.0 - f));
    const double vv = static_cast<double>(val);
    const double table[6][3] = {{vv, t, p}, {q, vv, p}, {p, vv, t}, {p, q, vv}, {t, p, vv}, {vv, p, q}};
    const double *rgb = table[sector];
    return QColor(qRound(rgb[0] * 255.0), qRound(rgb[1] * 255.0), qRound(rgb[2] * 255.0), clampFloat255(a));
}

/*!
    Returns the HSV hue as a part of a turn, from 0.0 to under 1.0, or -1.0 for a gray.

    \sa hue(), saturationF(), valueF()
*/
float QColor::hueF() const noexcept {
    const double h = hsvOf(m_r, m_g, m_b).h;
    return h < 0.0 ? -1.0F : static_cast<float>(h / 360.0);
}

/*!
    Returns the HSV saturation, from 0.0 to 1.0.

    \sa saturation()
*/
float QColor::saturationF() const noexcept { return static_cast<float>(hsvOf(m_r, m_g, m_b).s); }

/*!
    Returns the HSV value, from 0.0 to 1.0.

    \sa value()
*/
float QColor::valueF() const noexcept { return static_cast<float>(hsvOf(m_r, m_g, m_b).v); }

/*!
    Stores the hue in \a h, the saturation in \a s, the value in \a v and, if it is not null, the alpha in \a a.

    \sa setHsv(), getHsvF()
*/
void QColor::getHsv(int *h, int *s, int *v, int *a) const {
    *h = hue();
    *s = saturation();
    *v = value();
    if (a)
        *a = m_a;
}

/*!
    Stores the hue in \a h, the saturation in \a s, the value in \a v and, if it is not null, the alpha in \a a,
    each from 0.0 to 1.0 (the hue -1.0 for a gray).

    \sa setHsvF(), getHsv()
*/
void QColor::getHsvF(float *h, float *s, float *v, float *a) const {
    *h = hueF();
    *s = saturationF();
    *v = valueF();
    if (a)
        *a = static_cast<float>(m_a) / 255.0F;
}

/*!
    Sets the color to the hue \a h (0 to 359, negative for a gray), saturation \a s, value \a v and alpha \a a
    (each 0 to 255).

    \sa getHsv(), fromHsv()
*/
void QColor::setHsv(int h, int s, int v, int a) { *this = fromHsv(h, s, v, a); }

/*!
    Sets the color to the hue \a h, saturation \a s, value \a v and alpha \a a, each from 0.0 to 1.0.

    \sa getHsvF(), fromHsvF()
*/
void QColor::setHsvF(float h, float s, float v, float a) { *this = fromHsvF(h, s, v, a); }

namespace {

struct CmykF {
    double c, m, y, k;
};

CmykF cmykOf(int r, int g, int b) {
    const double rr = r / 255.0, gg = g / 255.0, bb = b / 255.0;
    const double k = 1.0 - std::max({rr, gg, bb});
    if (k >= 1.0)
        return {0.0, 0.0, 0.0, 1.0};
    return {(1.0 - rr - k) / (1.0 - k), (1.0 - gg - k) / (1.0 - k), (1.0 - bb - k) / (1.0 - k), k};
}

} // namespace

/*!
    Returns the cyan component of the color, from 0 to 255.

    \sa getCmyk()
*/
int QColor::cyan() const noexcept { return qRound(cmykOf(m_r, m_g, m_b).c * 255.0); }

/*!
    Returns the magenta component of the color, from 0 to 255.

    \sa getCmyk()
*/
int QColor::magenta() const noexcept { return qRound(cmykOf(m_r, m_g, m_b).m * 255.0); }

/*!
    Returns the yellow component of the color, from 0 to 255.

    \sa getCmyk()
*/
int QColor::yellow() const noexcept { return qRound(cmykOf(m_r, m_g, m_b).y * 255.0); }

/*!
    Returns the black component of the color, from 0 to 255.

    \sa getCmyk()
*/
int QColor::black() const noexcept { return qRound(cmykOf(m_r, m_g, m_b).k * 255.0); }

/*!
    Returns the cyan component of the color, from 0.0 to 1.0.
*/
float QColor::cyanF() const noexcept { return static_cast<float>(cmykOf(m_r, m_g, m_b).c); }

/*!
    Returns the magenta component of the color, from 0.0 to 1.0.
*/
float QColor::magentaF() const noexcept { return static_cast<float>(cmykOf(m_r, m_g, m_b).m); }

/*!
    Returns the yellow component of the color, from 0.0 to 1.0.
*/
float QColor::yellowF() const noexcept { return static_cast<float>(cmykOf(m_r, m_g, m_b).y); }

/*!
    Returns the black component of the color, from 0.0 to 1.0.
*/
float QColor::blackF() const noexcept { return static_cast<float>(cmykOf(m_r, m_g, m_b).k); }

/*!
    Stores the cyan in \a c, the magenta in \a m, the yellow in \a y, the black in \a k and, if it is not null, the
    alpha in \a a, each from 0 to 255.

    \sa setCmyk(), getCmykF()
*/
void QColor::getCmyk(int *c, int *m, int *y, int *k, int *a) const {
    *c = cyan();
    *m = magenta();
    *y = yellow();
    *k = black();
    if (a)
        *a = m_a;
}

/*!
    Stores the cyan in \a c, the magenta in \a m, the yellow in \a y, the black in \a k and, if it is not null, the
    alpha in \a a, each from 0.0 to 1.0.

    \sa setCmykF(), getCmyk()
*/
void QColor::getCmykF(float *c, float *m, float *y, float *k, float *a) const {
    *c = cyanF();
    *m = magentaF();
    *y = yellowF();
    *k = blackF();
    if (a)
        *a = static_cast<float>(m_a) / 255.0F;
}

/*!
    Sets the color to the cyan \a c, magenta \a m, yellow \a y, black \a k and alpha \a a, each from 0 to 255.

    \sa getCmyk(), fromCmyk()
*/
void QColor::setCmyk(int c, int m, int y, int k, int a) { *this = fromCmyk(c, m, y, k, a); }

/*!
    Sets the color to the cyan \a c, magenta \a m, yellow \a y, black \a k and alpha \a a, each from 0.0 to 1.0.

    \sa getCmykF(), fromCmykF()
*/
void QColor::setCmykF(float c, float m, float y, float k, float a) { *this = fromCmykF(c, m, y, k, a); }

/*!
    Returns the color with the cyan \a c, magenta \a m, yellow \a y, black \a k and alpha \a a, each from 0 to 255.
*/
QColor QColor::fromCmyk(int c, int m, int y, int k, int a) {
    return fromCmykF(static_cast<float>(clamp255(c)) / 255.0F, static_cast<float>(clamp255(m)) / 255.0F,
                     static_cast<float>(clamp255(y)) / 255.0F, static_cast<float>(clamp255(k)) / 255.0F,
                     static_cast<float>(clamp255(a)) / 255.0F);
}

/*!
    Returns the color with the cyan \a c, magenta \a m, yellow \a y, black \a k and alpha \a a, each from 0.0 to 1.0.
*/
QColor QColor::fromCmykF(float c, float m, float y, float k, float a) {
    const double kk = static_cast<double>(qBound(0.0F, k, 1.0F));
    auto channel = [kk](float v) {
        return qRound((1.0 - static_cast<double>(qBound(0.0F, v, 1.0F))) * (1.0 - kk) * 255.0);
    };
    return QColor(channel(c), channel(m), channel(y), clampFloat255(a));
}

/*!
    \since 6.0

    Returns the color as a QVariant, so that it can be given where a QVariant is taken, as in
    \c{item->setData(Qt::UserRole, value)}.
*/
QColor::operator QVariant() const { return QVariant::fromValue(*this); }

// Writes `color` to `debug` as Qt does: "QColor(ARGB 1, 1, 0.5, 0)", or "QColor(Invalid)". Without it a QColor would
// be streamed through QVariant, which streams it through its meta type again, without end.
QDebug operator<<(QDebug debug, const QColor &color) {
    const QDebugStateSaver saver(debug);
    debug.nospace();
    if (!color.isValid())
        return debug << "QColor(Invalid)";
    return debug << "QColor(ARGB " << color.alphaF() << ", " << color.redF() << ", " << color.greenF() << ", "
                 << color.blueF() << ")";
}
