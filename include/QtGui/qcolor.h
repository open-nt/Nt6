// MIT License - see LICENSE
#pragma once

#include <QtCore/qnamespace.h>
#include <QtCore/qstring.h>
#include <QtGui/qrgb.h>
#include <QtGui/qrgba64.h>

#include <QtCore/qstringlist.h>

class QVariant;

class QColor {
public:
    operator QVariant() const;
    enum Spec { Invalid, Rgb, Hsv, Cmyk, Hsl, ExtendedRgb };
    enum NameFormat { HexRgb, HexArgb };

    constexpr QColor() noexcept = default;
    constexpr QColor(Qt::GlobalColor color) noexcept : QColor(FromRgba(), globalRgb(color)) {}
    constexpr QColor(int r, int g, int b, int a = 255) noexcept
        : m_r(byte(r)), m_g(byte(g)), m_b(byte(b)), m_a(byte(a)), m_valid(true) {}
    constexpr QColor(QRgb rgb) noexcept : QColor(qRed(rgb), qGreen(rgb), qBlue(rgb)) {}
    /*! Constructs a color from \a color, rounded to 8 bits a component. */
    constexpr QColor(QRgba64 color) noexcept : QColor(color.red8(), color.green8(), color.blue8(), color.alpha8()) {}
    QColor(const QString &name);
    QColor(const char *name);

    constexpr bool isValid() const noexcept { return m_valid; }
    constexpr Spec spec() const noexcept { return m_valid ? Rgb : Invalid; }

    QString name(NameFormat format = HexRgb) const;
    void setNamedColor(const QString &name);
    static bool isValidColor(const QString &name);
    static bool isValidColorName(const QString &name) { return isValidColor(name); }
    static QColor fromString(const QString &name);
    static QStringList colorNames();

    constexpr int red() const noexcept { return m_r; }
    constexpr int green() const noexcept { return m_g; }
    constexpr int blue() const noexcept { return m_b; }
    constexpr int alpha() const noexcept { return m_a; }
    void setRed(int red);
    void setGreen(int green);
    void setBlue(int blue);
    void setAlpha(int alpha);

    constexpr qreal redF() const noexcept { return m_r / 255.0; }
    constexpr qreal greenF() const noexcept { return m_g / 255.0; }
    constexpr qreal blueF() const noexcept { return m_b / 255.0; }
    constexpr qreal alphaF() const noexcept { return m_a / 255.0; }
    void setRedF(qreal red);
    void setGreenF(qreal green);
    void setBlueF(qreal blue);
    void setAlphaF(qreal alpha);

    void getRgb(int *r, int *g, int *b, int *a = nullptr) const;
    void getRgbF(float *r, float *g, float *b, float *a = nullptr) const;
    void setRgbF(float r, float g, float b, float a = 1.0F);
    void setRgb(int r, int g, int b, int a = 255);
    void setRgb(QRgb rgb);
    void setRgba(QRgb rgba);
    constexpr QRgb rgb() const noexcept { return qRgb(m_r, m_g, m_b); }
    constexpr QRgb rgba() const noexcept { return qRgba(m_r, m_g, m_b, m_a); }
    static QColor fromRgb(int r, int g, int b, int a = 255);
    static QColor fromRgb(QRgb rgb);
    static QColor fromRgba(QRgb rgba);
    static QColor fromRgbF(qreal r, qreal g, qreal b, qreal a = 1.0);
    QRgba64 rgba64() const noexcept;
    void setRgba64(QRgba64 rgba);
    static QColor fromRgba64(ushort r, ushort g, ushort b, ushort a = 0xffff) noexcept;
    static QColor fromRgba64(QRgba64 rgba) noexcept;

    int hue() const noexcept;
    int saturation() const noexcept;
    int value() const noexcept;
    int lightness() const noexcept;
    qreal lightnessF() const noexcept;
    static QColor fromHsv(int h, int s, int v, int a = 255);
    static QColor fromHsvF(float h, float s, float v, float a = 1.0F);

    /*! Returns the HSV hue, from 0 to 359, or -1 for a gray; the same as hue(). */
    int hsvHue() const noexcept { return hue(); }
    /*! Returns the HSV saturation, from 0 to 255; the same as saturation(). */
    int hsvSaturation() const noexcept { return saturation(); }
    float hueF() const noexcept;
    float saturationF() const noexcept;
    float valueF() const noexcept;
    /*! Returns the HSV hue, from 0.0 to under 1.0, or -1.0 for a gray; the same as hueF(). */
    float hsvHueF() const noexcept { return hueF(); }
    /*! Returns the HSV saturation, from 0.0 to 1.0; the same as saturationF(). */
    float hsvSaturationF() const noexcept { return saturationF(); }
    void getHsv(int *h, int *s, int *v, int *a = nullptr) const;
    void getHsvF(float *h, float *s, float *v, float *a = nullptr) const;
    void setHsv(int h, int s, int v, int a = 255);
    void setHsvF(float h, float s, float v, float a = 1.0F);
    /*! Returns the color as it is: colors are stored as RGB. */
    QColor toHsv() const noexcept { return *this; }
    /*! Returns the color as it is: colors are stored as RGB. */
    QColor toRgb() const noexcept { return *this; }
    /*! Returns the color as it is: colors are stored as RGB. */
    QColor toCmyk() const noexcept { return *this; }
    /*! Returns the color as it is: colors are stored as 8-bit RGB, which extended RGB holds exactly. */
    QColor toExtendedRgb() const noexcept { return *this; }
    /*! Returns the color as it is, whatever \a colorSpec: colors are stored as RGB. */
    QColor convertTo(Spec colorSpec) const noexcept {
        Q_UNUSED(colorSpec);
        return *this;
    }

    // CMYK, worked out from the RGB values.
    int cyan() const noexcept;
    int magenta() const noexcept;
    int yellow() const noexcept;
    int black() const noexcept;
    float cyanF() const noexcept;
    float magentaF() const noexcept;
    float yellowF() const noexcept;
    float blackF() const noexcept;
    void getCmyk(int *c, int *m, int *y, int *k, int *a = nullptr) const;
    void getCmykF(float *c, float *m, float *y, float *k, float *a = nullptr) const;
    void setCmyk(int c, int m, int y, int k, int a = 255);
    void setCmykF(float c, float m, float y, float k, float a = 1.0F);
    static QColor fromCmyk(int c, int m, int y, int k, int a = 255);
    static QColor fromCmykF(float c, float m, float y, float k, float a = 1.0F);

    // HSL. The color is stored as RGB: toHsl() returns the same color.
    int hslHue() const noexcept;
    int hslSaturation() const noexcept;
    qreal hslHueF() const noexcept;
    qreal hslSaturationF() const noexcept;
    void getHsl(int *h, int *s, int *l, int *a = nullptr) const;
    void getHslF(float *h, float *s, float *l, float *a = nullptr) const;
    void setHsl(int h, int s, int l, int a = 255);
    void setHslF(float h, float s, float l, float a = 1.0F);
    static QColor fromHsl(int h, int s, int l, int a = 255);
    static QColor fromHslF(float h, float s, float l, float a = 1.0F);
    QColor toHsl() const noexcept { return *this; }

    QColor lighter(int factor = 150) const;
    QColor darker(int factor = 200) const;

    friend constexpr bool operator==(const QColor &a, const QColor &b) noexcept {
        return a.m_valid == b.m_valid && (!a.m_valid || (a.rgba() == b.rgba()));
    }
    friend constexpr bool operator!=(const QColor &a, const QColor &b) noexcept { return !(a == b); }

private:
    struct FromRgba {};
    constexpr QColor(FromRgba, QRgb rgba) noexcept : QColor(qRed(rgba), qGreen(rgba), qBlue(rgba), qAlpha(rgba)) {}
    static constexpr unsigned char byte(int value) noexcept {
        return static_cast<unsigned char>(value < 0 ? 0 : value > 255 ? 255 : value);
    }
    static constexpr QRgb globalRgb(Qt::GlobalColor color) noexcept {
        constexpr QRgb colors[] = {
            0xff000000U, // color0 (opaque black as a color)
            0xffffffffU, // color1
            0xff000000U, // black
            0xffffffffU, // white
            0xff808080U, // darkGray
            0xffa0a0a4U, // gray
            0xffc0c0c0U, // lightGray
            0xffff0000U, // red
            0xff00ff00U, // green
            0xff0000ffU, // blue
            0xff00ffffU, // cyan
            0xffff00ffU, // magenta
            0xffffff00U, // yellow
            0xff800000U, // darkRed
            0xff008000U, // darkGreen
            0xff000080U, // darkBlue
            0xff008080U, // darkCyan
            0xff800080U, // darkMagenta
            0xff808000U, // darkYellow
            0x00000000U, // transparent
        };
        return colors[static_cast<int>(color)];
    }

    unsigned char m_r = 0;
    unsigned char m_g = 0;
    unsigned char m_b = 0;
    unsigned char m_a = 255;
    bool m_valid = false;
};

class QDebug;
QDebug operator<<(QDebug debug, const QColor &color);

// The colors of Qt::GlobalColor and of the SVG specification as constants: QColorConstants::Red,
// QColorConstants::Svg::steelblue.
namespace QColorConstants {
/*! The color of Qt::color0. */
constexpr QColor Color0{Qt::color0};
/*! The color of Qt::color1. */
constexpr QColor Color1{Qt::color1};
/*! The color of Qt::black. */
constexpr QColor Black{Qt::black};
/*! The color of Qt::white. */
constexpr QColor White{Qt::white};
/*! The color of Qt::darkGray. */
constexpr QColor DarkGray{Qt::darkGray};
/*! The color of Qt::gray. */
constexpr QColor Gray{Qt::gray};
/*! The color of Qt::lightGray. */
constexpr QColor LightGray{Qt::lightGray};
/*! The color of Qt::red. */
constexpr QColor Red{Qt::red};
/*! The color of Qt::green. */
constexpr QColor Green{Qt::green};
/*! The color of Qt::blue. */
constexpr QColor Blue{Qt::blue};
/*! The color of Qt::cyan. */
constexpr QColor Cyan{Qt::cyan};
/*! The color of Qt::magenta. */
constexpr QColor Magenta{Qt::magenta};
/*! The color of Qt::yellow. */
constexpr QColor Yellow{Qt::yellow};
/*! The color of Qt::darkRed. */
constexpr QColor DarkRed{Qt::darkRed};
/*! The color of Qt::darkGreen. */
constexpr QColor DarkGreen{Qt::darkGreen};
/*! The color of Qt::darkBlue. */
constexpr QColor DarkBlue{Qt::darkBlue};
/*! The color of Qt::darkCyan. */
constexpr QColor DarkCyan{Qt::darkCyan};
/*! The color of Qt::darkMagenta. */
constexpr QColor DarkMagenta{Qt::darkMagenta};
/*! The color of Qt::darkYellow. */
constexpr QColor DarkYellow{Qt::darkYellow};
/*! The color of Qt::transparent. */
constexpr QColor Transparent{Qt::transparent};

namespace Svg {
/*! The SVG color aliceblue, \c #f0f8ff. */
constexpr QColor aliceblue{0xf0f8ffU};
/*! The SVG color antiquewhite, \c #faebd7. */
constexpr QColor antiquewhite{0xfaebd7U};
/*! The SVG color aqua, \c #00ffff. */
constexpr QColor aqua{0x00ffffU};
/*! The SVG color aquamarine, \c #7fffd4. */
constexpr QColor aquamarine{0x7fffd4U};
/*! The SVG color azure, \c #f0ffff. */
constexpr QColor azure{0xf0ffffU};
/*! The SVG color beige, \c #f5f5dc. */
constexpr QColor beige{0xf5f5dcU};
/*! The SVG color bisque, \c #ffe4c4. */
constexpr QColor bisque{0xffe4c4U};
/*! The SVG color black, \c #000000. */
constexpr QColor black{0x000000U};
/*! The SVG color blanchedalmond, \c #ffebcd. */
constexpr QColor blanchedalmond{0xffebcdU};
/*! The SVG color blue, \c #0000ff. */
constexpr QColor blue{0x0000ffU};
/*! The SVG color blueviolet, \c #8a2be2. */
constexpr QColor blueviolet{0x8a2be2U};
/*! The SVG color brown, \c #a52a2a. */
constexpr QColor brown{0xa52a2aU};
/*! The SVG color burlywood, \c #deb887. */
constexpr QColor burlywood{0xdeb887U};
/*! The SVG color cadetblue, \c #5f9ea0. */
constexpr QColor cadetblue{0x5f9ea0U};
/*! The SVG color chartreuse, \c #7fff00. */
constexpr QColor chartreuse{0x7fff00U};
/*! The SVG color chocolate, \c #d2691e. */
constexpr QColor chocolate{0xd2691eU};
/*! The SVG color coral, \c #ff7f50. */
constexpr QColor coral{0xff7f50U};
/*! The SVG color cornflowerblue, \c #6495ed. */
constexpr QColor cornflowerblue{0x6495edU};
/*! The SVG color cornsilk, \c #fff8dc. */
constexpr QColor cornsilk{0xfff8dcU};
/*! The SVG color crimson, \c #dc143c. */
constexpr QColor crimson{0xdc143cU};
/*! The SVG color cyan, \c #00ffff. */
constexpr QColor cyan{0x00ffffU};
/*! The SVG color darkblue, \c #00008b. */
constexpr QColor darkblue{0x00008bU};
/*! The SVG color darkcyan, \c #008b8b. */
constexpr QColor darkcyan{0x008b8bU};
/*! The SVG color darkgoldenrod, \c #b8860b. */
constexpr QColor darkgoldenrod{0xb8860bU};
/*! The SVG color darkgray, \c #a9a9a9. */
constexpr QColor darkgray{0xa9a9a9U};
/*! The SVG color darkgreen, \c #006400. */
constexpr QColor darkgreen{0x006400U};
/*! The SVG color darkgrey, \c #a9a9a9. */
constexpr QColor darkgrey{0xa9a9a9U};
/*! The SVG color darkkhaki, \c #bdb76b. */
constexpr QColor darkkhaki{0xbdb76bU};
/*! The SVG color darkmagenta, \c #8b008b. */
constexpr QColor darkmagenta{0x8b008bU};
/*! The SVG color darkolivegreen, \c #556b2f. */
constexpr QColor darkolivegreen{0x556b2fU};
/*! The SVG color darkorange, \c #ff8c00. */
constexpr QColor darkorange{0xff8c00U};
/*! The SVG color darkorchid, \c #9932cc. */
constexpr QColor darkorchid{0x9932ccU};
/*! The SVG color darkred, \c #8b0000. */
constexpr QColor darkred{0x8b0000U};
/*! The SVG color darksalmon, \c #e9967a. */
constexpr QColor darksalmon{0xe9967aU};
/*! The SVG color darkseagreen, \c #8fbc8f. */
constexpr QColor darkseagreen{0x8fbc8fU};
/*! The SVG color darkslateblue, \c #483d8b. */
constexpr QColor darkslateblue{0x483d8bU};
/*! The SVG color darkslategray, \c #2f4f4f. */
constexpr QColor darkslategray{0x2f4f4fU};
/*! The SVG color darkslategrey, \c #2f4f4f. */
constexpr QColor darkslategrey{0x2f4f4fU};
/*! The SVG color darkturquoise, \c #00ced1. */
constexpr QColor darkturquoise{0x00ced1U};
/*! The SVG color darkviolet, \c #9400d3. */
constexpr QColor darkviolet{0x9400d3U};
/*! The SVG color deeppink, \c #ff1493. */
constexpr QColor deeppink{0xff1493U};
/*! The SVG color deepskyblue, \c #00bfff. */
constexpr QColor deepskyblue{0x00bfffU};
/*! The SVG color dimgray, \c #696969. */
constexpr QColor dimgray{0x696969U};
/*! The SVG color dimgrey, \c #696969. */
constexpr QColor dimgrey{0x696969U};
/*! The SVG color dodgerblue, \c #1e90ff. */
constexpr QColor dodgerblue{0x1e90ffU};
/*! The SVG color firebrick, \c #b22222. */
constexpr QColor firebrick{0xb22222U};
/*! The SVG color floralwhite, \c #fffaf0. */
constexpr QColor floralwhite{0xfffaf0U};
/*! The SVG color forestgreen, \c #228b22. */
constexpr QColor forestgreen{0x228b22U};
/*! The SVG color fuchsia, \c #ff00ff. */
constexpr QColor fuchsia{0xff00ffU};
/*! The SVG color gainsboro, \c #dcdcdc. */
constexpr QColor gainsboro{0xdcdcdcU};
/*! The SVG color ghostwhite, \c #f8f8ff. */
constexpr QColor ghostwhite{0xf8f8ffU};
/*! The SVG color gold, \c #ffd700. */
constexpr QColor gold{0xffd700U};
/*! The SVG color goldenrod, \c #daa520. */
constexpr QColor goldenrod{0xdaa520U};
/*! The SVG color gray, \c #808080. */
constexpr QColor gray{0x808080U};
/*! The SVG color green, \c #008000. */
constexpr QColor green{0x008000U};
/*! The SVG color greenyellow, \c #adff2f. */
constexpr QColor greenyellow{0xadff2fU};
/*! The SVG color grey, \c #808080. */
constexpr QColor grey{0x808080U};
/*! The SVG color honeydew, \c #f0fff0. */
constexpr QColor honeydew{0xf0fff0U};
/*! The SVG color hotpink, \c #ff69b4. */
constexpr QColor hotpink{0xff69b4U};
/*! The SVG color indianred, \c #cd5c5c. */
constexpr QColor indianred{0xcd5c5cU};
/*! The SVG color indigo, \c #4b0082. */
constexpr QColor indigo{0x4b0082U};
/*! The SVG color ivory, \c #fffff0. */
constexpr QColor ivory{0xfffff0U};
/*! The SVG color khaki, \c #f0e68c. */
constexpr QColor khaki{0xf0e68cU};
/*! The SVG color lavender, \c #e6e6fa. */
constexpr QColor lavender{0xe6e6faU};
/*! The SVG color lavenderblush, \c #fff0f5. */
constexpr QColor lavenderblush{0xfff0f5U};
/*! The SVG color lawngreen, \c #7cfc00. */
constexpr QColor lawngreen{0x7cfc00U};
/*! The SVG color lemonchiffon, \c #fffacd. */
constexpr QColor lemonchiffon{0xfffacdU};
/*! The SVG color lightblue, \c #add8e6. */
constexpr QColor lightblue{0xadd8e6U};
/*! The SVG color lightcoral, \c #f08080. */
constexpr QColor lightcoral{0xf08080U};
/*! The SVG color lightcyan, \c #e0ffff. */
constexpr QColor lightcyan{0xe0ffffU};
/*! The SVG color lightgoldenrodyellow, \c #fafad2. */
constexpr QColor lightgoldenrodyellow{0xfafad2U};
/*! The SVG color lightgray, \c #d3d3d3. */
constexpr QColor lightgray{0xd3d3d3U};
/*! The SVG color lightgreen, \c #90ee90. */
constexpr QColor lightgreen{0x90ee90U};
/*! The SVG color lightgrey, \c #d3d3d3. */
constexpr QColor lightgrey{0xd3d3d3U};
/*! The SVG color lightpink, \c #ffb6c1. */
constexpr QColor lightpink{0xffb6c1U};
/*! The SVG color lightsalmon, \c #ffa07a. */
constexpr QColor lightsalmon{0xffa07aU};
/*! The SVG color lightseagreen, \c #20b2aa. */
constexpr QColor lightseagreen{0x20b2aaU};
/*! The SVG color lightskyblue, \c #87cefa. */
constexpr QColor lightskyblue{0x87cefaU};
/*! The SVG color lightslategray, \c #778899. */
constexpr QColor lightslategray{0x778899U};
/*! The SVG color lightslategrey, \c #778899. */
constexpr QColor lightslategrey{0x778899U};
/*! The SVG color lightsteelblue, \c #b0c4de. */
constexpr QColor lightsteelblue{0xb0c4deU};
/*! The SVG color lightyellow, \c #ffffe0. */
constexpr QColor lightyellow{0xffffe0U};
/*! The SVG color lime, \c #00ff00. */
constexpr QColor lime{0x00ff00U};
/*! The SVG color limegreen, \c #32cd32. */
constexpr QColor limegreen{0x32cd32U};
/*! The SVG color linen, \c #faf0e6. */
constexpr QColor linen{0xfaf0e6U};
/*! The SVG color magenta, \c #ff00ff. */
constexpr QColor magenta{0xff00ffU};
/*! The SVG color maroon, \c #800000. */
constexpr QColor maroon{0x800000U};
/*! The SVG color mediumaquamarine, \c #66cdaa. */
constexpr QColor mediumaquamarine{0x66cdaaU};
/*! The SVG color mediumblue, \c #0000cd. */
constexpr QColor mediumblue{0x0000cdU};
/*! The SVG color mediumorchid, \c #ba55d3. */
constexpr QColor mediumorchid{0xba55d3U};
/*! The SVG color mediumpurple, \c #9370db. */
constexpr QColor mediumpurple{0x9370dbU};
/*! The SVG color mediumseagreen, \c #3cb371. */
constexpr QColor mediumseagreen{0x3cb371U};
/*! The SVG color mediumslateblue, \c #7b68ee. */
constexpr QColor mediumslateblue{0x7b68eeU};
/*! The SVG color mediumspringgreen, \c #00fa9a. */
constexpr QColor mediumspringgreen{0x00fa9aU};
/*! The SVG color mediumturquoise, \c #48d1cc. */
constexpr QColor mediumturquoise{0x48d1ccU};
/*! The SVG color mediumvioletred, \c #c71585. */
constexpr QColor mediumvioletred{0xc71585U};
/*! The SVG color midnightblue, \c #191970. */
constexpr QColor midnightblue{0x191970U};
/*! The SVG color mintcream, \c #f5fffa. */
constexpr QColor mintcream{0xf5fffaU};
/*! The SVG color mistyrose, \c #ffe4e1. */
constexpr QColor mistyrose{0xffe4e1U};
/*! The SVG color moccasin, \c #ffe4b5. */
constexpr QColor moccasin{0xffe4b5U};
/*! The SVG color navajowhite, \c #ffdead. */
constexpr QColor navajowhite{0xffdeadU};
/*! The SVG color navy, \c #000080. */
constexpr QColor navy{0x000080U};
/*! The SVG color oldlace, \c #fdf5e6. */
constexpr QColor oldlace{0xfdf5e6U};
/*! The SVG color olive, \c #808000. */
constexpr QColor olive{0x808000U};
/*! The SVG color olivedrab, \c #6b8e23. */
constexpr QColor olivedrab{0x6b8e23U};
/*! The SVG color orange, \c #ffa500. */
constexpr QColor orange{0xffa500U};
/*! The SVG color orangered, \c #ff4500. */
constexpr QColor orangered{0xff4500U};
/*! The SVG color orchid, \c #da70d6. */
constexpr QColor orchid{0xda70d6U};
/*! The SVG color palegoldenrod, \c #eee8aa. */
constexpr QColor palegoldenrod{0xeee8aaU};
/*! The SVG color palegreen, \c #98fb98. */
constexpr QColor palegreen{0x98fb98U};
/*! The SVG color paleturquoise, \c #afeeee. */
constexpr QColor paleturquoise{0xafeeeeU};
/*! The SVG color palevioletred, \c #db7093. */
constexpr QColor palevioletred{0xdb7093U};
/*! The SVG color papayawhip, \c #ffefd5. */
constexpr QColor papayawhip{0xffefd5U};
/*! The SVG color peachpuff, \c #ffdab9. */
constexpr QColor peachpuff{0xffdab9U};
/*! The SVG color peru, \c #cd853f. */
constexpr QColor peru{0xcd853fU};
/*! The SVG color pink, \c #ffc0cb. */
constexpr QColor pink{0xffc0cbU};
/*! The SVG color plum, \c #dda0dd. */
constexpr QColor plum{0xdda0ddU};
/*! The SVG color powderblue, \c #b0e0e6. */
constexpr QColor powderblue{0xb0e0e6U};
/*! The SVG color purple, \c #800080. */
constexpr QColor purple{0x800080U};
/*! The SVG color red, \c #ff0000. */
constexpr QColor red{0xff0000U};
/*! The SVG color rosybrown, \c #bc8f8f. */
constexpr QColor rosybrown{0xbc8f8fU};
/*! The SVG color royalblue, \c #4169e1. */
constexpr QColor royalblue{0x4169e1U};
/*! The SVG color saddlebrown, \c #8b4513. */
constexpr QColor saddlebrown{0x8b4513U};
/*! The SVG color salmon, \c #fa8072. */
constexpr QColor salmon{0xfa8072U};
/*! The SVG color sandybrown, \c #f4a460. */
constexpr QColor sandybrown{0xf4a460U};
/*! The SVG color seagreen, \c #2e8b57. */
constexpr QColor seagreen{0x2e8b57U};
/*! The SVG color seashell, \c #fff5ee. */
constexpr QColor seashell{0xfff5eeU};
/*! The SVG color sienna, \c #a0522d. */
constexpr QColor sienna{0xa0522dU};
/*! The SVG color silver, \c #c0c0c0. */
constexpr QColor silver{0xc0c0c0U};
/*! The SVG color skyblue, \c #87ceeb. */
constexpr QColor skyblue{0x87ceebU};
/*! The SVG color slateblue, \c #6a5acd. */
constexpr QColor slateblue{0x6a5acdU};
/*! The SVG color slategray, \c #708090. */
constexpr QColor slategray{0x708090U};
/*! The SVG color slategrey, \c #708090. */
constexpr QColor slategrey{0x708090U};
/*! The SVG color snow, \c #fffafa. */
constexpr QColor snow{0xfffafaU};
/*! The SVG color springgreen, \c #00ff7f. */
constexpr QColor springgreen{0x00ff7fU};
/*! The SVG color steelblue, \c #4682b4. */
constexpr QColor steelblue{0x4682b4U};
/*! The SVG color tan, \c #d2b48c. */
constexpr QColor tan{0xd2b48cU};
/*! The SVG color teal, \c #008080. */
constexpr QColor teal{0x008080U};
/*! The SVG color thistle, \c #d8bfd8. */
constexpr QColor thistle{0xd8bfd8U};
/*! The SVG color tomato, \c #ff6347. */
constexpr QColor tomato{0xff6347U};
/*! The SVG color turquoise, \c #40e0d0. */
constexpr QColor turquoise{0x40e0d0U};
/*! The SVG color violet, \c #ee82ee. */
constexpr QColor violet{0xee82eeU};
/*! The SVG color wheat, \c #f5deb3. */
constexpr QColor wheat{0xf5deb3U};
/*! The SVG color white, \c #ffffff. */
constexpr QColor white{0xffffffU};
/*! The SVG color whitesmoke, \c #f5f5f5. */
constexpr QColor whitesmoke{0xf5f5f5U};
/*! The SVG color yellow, \c #ffff00. */
constexpr QColor yellow{0xffff00U};
/*! The SVG color yellowgreen, \c #9acd32. */
constexpr QColor yellowgreen{0x9acd32U};
} // namespace Svg
} // namespace QColorConstants
