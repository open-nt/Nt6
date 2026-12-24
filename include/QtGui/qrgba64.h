// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

class QRgba64 {
public:
    /*! Constructs a color with every component 0: transparent black. */
    constexpr QRgba64() noexcept = default;

    /*! Returns the color whose components are packed in \a c, red in the lowest 16 bits and alpha in the highest. */
    static constexpr QRgba64 fromRgba64(quint64 c) noexcept {
        QRgba64 result;
        result.m_rgba = c;
        return result;
    }
    /*! Returns the color with the 16-bit components \a red, \a green, \a blue and \a alpha. */
    static constexpr QRgba64 fromRgba64(quint16 red, quint16 green, quint16 blue, quint16 alpha) noexcept {
        return fromRgba64(quint64(red) | (quint64(green) << 16) | (quint64(blue) << 32) | (quint64(alpha) << 48));
    }
    /*! Returns the color with the 8-bit components \a red, \a green, \a blue and \a alpha, widened to 16 bits. */
    static constexpr QRgba64 fromRgba(quint8 red, quint8 green, quint8 blue, quint8 alpha) noexcept {
        return fromRgba64(widen(red), widen(green), widen(blue), widen(alpha));
    }
    /*! Returns the color of the 32-bit ARGB value \a rgb, widened to 16 bits a component. */
    static constexpr QRgba64 fromArgb32(uint rgb) noexcept {
        return fromRgba(quint8(rgb >> 16), quint8(rgb >> 8), quint8(rgb), quint8(rgb >> 24));
    }

    /*! Returns \c true if the color is fully opaque. */
    constexpr bool isOpaque() const noexcept { return alpha() == 0xffff; }
    /*! Returns \c true if the color is fully transparent. */
    constexpr bool isTransparent() const noexcept { return alpha() == 0; }

    /*! Returns the 16-bit red component. */
    constexpr quint16 red() const noexcept { return quint16(m_rgba); }
    /*! Returns the 16-bit green component. */
    constexpr quint16 green() const noexcept { return quint16(m_rgba >> 16); }
    /*! Returns the 16-bit blue component. */
    constexpr quint16 blue() const noexcept { return quint16(m_rgba >> 32); }
    /*! Returns the 16-bit alpha component. */
    constexpr quint16 alpha() const noexcept { return quint16(m_rgba >> 48); }
    /*! Sets the red component to \a red. */
    void setRed(quint16 red) noexcept { m_rgba = (m_rgba & ~quint64(0xffff)) | red; }
    /*! Sets the green component to \a green. */
    void setGreen(quint16 green) noexcept { m_rgba = (m_rgba & ~(quint64(0xffff) << 16)) | (quint64(green) << 16); }
    /*! Sets the blue component to \a blue. */
    void setBlue(quint16 blue) noexcept { m_rgba = (m_rgba & ~(quint64(0xffff) << 32)) | (quint64(blue) << 32); }
    /*! Sets the alpha component to \a alpha. */
    void setAlpha(quint16 alpha) noexcept { m_rgba = (m_rgba & ~(quint64(0xffff) << 48)) | (quint64(alpha) << 48); }

    /*! Returns the red component rounded to 8 bits. */
    constexpr quint8 red8() const noexcept { return narrow(red()); }
    /*! Returns the green component rounded to 8 bits. */
    constexpr quint8 green8() const noexcept { return narrow(green()); }
    /*! Returns the blue component rounded to 8 bits. */
    constexpr quint8 blue8() const noexcept { return narrow(blue()); }
    /*! Returns the alpha component rounded to 8 bits. */
    constexpr quint8 alpha8() const noexcept { return narrow(alpha()); }

    /*! Returns the color as a 32-bit ARGB value, each component rounded to 8 bits. */
    constexpr uint toArgb32() const noexcept {
        return (uint(alpha8()) << 24) | (uint(red8()) << 16) | (uint(green8()) << 8) | uint(blue8());
    }
    /*! Returns the color as a 16-bit RGB 5-6-5 value. */
    constexpr ushort toRgb16() const noexcept {
        return ushort((red() & 0xf800) | ((green() >> 10) << 5) | (blue() >> 11));
    }

    /*! Returns the color with its red, green and blue components multiplied by its alpha. */
    constexpr QRgba64 premultiplied() const noexcept {
        if (isOpaque())
            return *this;
        if (isTransparent())
            return QRgba64();
        const quint64 a = alpha();
        return fromRgba64(quint16((red() * a + 0x7fff) / 0xffff), quint16((green() * a + 0x7fff) / 0xffff),
                          quint16((blue() * a + 0x7fff) / 0xffff), quint16(a));
    }
    /*! Returns the color with its red, green and blue components divided by its alpha. */
    constexpr QRgba64 unpremultiplied() const noexcept {
        if (isOpaque() || isTransparent())
            return *this;
        const quint64 a = alpha();
        return fromRgba64(quint16(qMin<quint64>(0xffff, (red() * quint64(0xffff) + a / 2) / a)),
                          quint16(qMin<quint64>(0xffff, (green() * quint64(0xffff) + a / 2) / a)),
                          quint16(qMin<quint64>(0xffff, (blue() * quint64(0xffff) + a / 2) / a)), quint16(a));
    }

    /*! Returns the components packed in 64 bits. */
    constexpr operator quint64() const noexcept { return m_rgba; }
    /*! Sets the components to those packed in \a rgba and returns a reference to this color. */
    QRgba64 &operator=(quint64 rgba) noexcept {
        m_rgba = rgba;
        return *this;
    }

private:
    static constexpr quint16 widen(quint8 value) noexcept { return quint16(value | (quint16(value) << 8)); }
    static constexpr quint8 narrow(quint16 value) noexcept { return quint8((uint(value) * 255 + 0x7fff) / 0xffff); }

    quint64 m_rgba = 0;
};

// Returns the color with the 16-bit components \a r, \a g, \a b and \a a.
constexpr QRgba64 qRgba64(quint16 r, quint16 g, quint16 b, quint16 a) noexcept {
    return QRgba64::fromRgba64(r, g, b, a);
}
// Returns the color whose components are packed in \a c.
constexpr QRgba64 qRgba64(quint64 c) noexcept { return QRgba64::fromRgba64(c); }
// Returns \a c premultiplied by its alpha.
constexpr QRgba64 qPremultiply(QRgba64 c) noexcept { return c.premultiplied(); }
// Returns \a c divided by its alpha.
constexpr QRgba64 qUnpremultiply(QRgba64 c) noexcept { return c.unpremultiplied(); }
// Returns the red component of \a rgb.
constexpr uint qRed(QRgba64 rgb) noexcept { return rgb.red(); }
// Returns the green component of \a rgb.
constexpr uint qGreen(QRgba64 rgb) noexcept { return rgb.green(); }
// Returns the blue component of \a rgb.
constexpr uint qBlue(QRgba64 rgb) noexcept { return rgb.blue(); }
// Returns the alpha component of \a rgb.
constexpr uint qAlpha(QRgba64 rgb) noexcept { return rgb.alpha(); }
