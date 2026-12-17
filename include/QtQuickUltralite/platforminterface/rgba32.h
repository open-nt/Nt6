// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::Rgba32
    \brief A color with 8 bits for each of red, green, blue and alpha, not premultiplied.

    value() is the color as 0xAARRGGBB. The setters take the lowest 8 bits of their argument.
*/
struct Rgba32 {
    /*!
        \fn Qul::PlatformInterface::Rgba32::Rgba32()
        Constructs a transparent black color, 0x00000000.
    */
    QUL_DECL_CONSTEXPR Rgba32() : m_value(0) {}
    /*!
        \fn Qul::PlatformInterface::Rgba32::Rgba32(uint32_t argb)
        Constructs the color \a argb, given as 0xAARRGGBB.
    */
    QUL_DECL_CONSTEXPR explicit Rgba32(uint32_t argb) : m_value(argb) {}
    /*!
        \fn Qul::PlatformInterface::Rgba32::Rgba32(int red, int green, int blue, int alpha = 255)
        Constructs the color with \a red, \a green, \a blue and \a alpha, each from 0 to 255.
    */
    QUL_DECL_CONSTEXPR Rgba32(int red, int green, int blue, int alpha = 255)
        : m_value((uint32_t(alpha & 0xff) << 24) | (uint32_t(red & 0xff) << 16) | (uint32_t(green & 0xff) << 8) |
                  uint32_t(blue & 0xff)) {}

    /*!
        \fn int Qul::PlatformInterface::Rgba32::red() const
        Returns the red component, from 0 to 255.
    */
    QUL_DECL_CONSTEXPR int red() const { return int((m_value >> 16) & 0xff); }
    /*!
        \fn int Qul::PlatformInterface::Rgba32::green() const
        Returns the green component, from 0 to 255.
    */
    QUL_DECL_CONSTEXPR int green() const { return int((m_value >> 8) & 0xff); }
    /*!
        \fn int Qul::PlatformInterface::Rgba32::blue() const
        Returns the blue component, from 0 to 255.
    */
    QUL_DECL_CONSTEXPR int blue() const { return int(m_value & 0xff); }
    /*!
        \fn int Qul::PlatformInterface::Rgba32::alpha() const
        Returns the alpha component, from 0 (transparent) to 255 (opaque).
    */
    QUL_DECL_CONSTEXPR int alpha() const { return int(m_value >> 24); }
    /*!
        \fn uint32_t Qul::PlatformInterface::Rgba32::value() const
        Returns the color as 0xAARRGGBB.
    */
    QUL_DECL_CONSTEXPR uint32_t value() const { return m_value; }

    /*! Sets the red component to \a v. */
    void setRed(int v) { m_value = (m_value & 0xff00ffffu) | (uint32_t(v & 0xff) << 16); }
    /*! Sets the green component to \a v. */
    void setGreen(int v) { m_value = (m_value & 0xffff00ffu) | (uint32_t(v & 0xff) << 8); }
    /*! Sets the blue component to \a v. */
    void setBlue(int v) { m_value = (m_value & 0xffffff00u) | uint32_t(v & 0xff); }
    /*! Sets the alpha component to \a v. */
    void setAlpha(int v) { m_value = (m_value & 0x00ffffffu) | (uint32_t(v & 0xff) << 24); }

    /*! Returns the color with its alpha multiplied by \a opacity, which goes from 0 to 256 (opaque). */
    Rgba32 withOpacity(int opacity) const {
        Rgba32 c = *this;
        c.setAlpha((alpha() * opacity) >> 8);
        return c;
    }

    /*! Returns the color with red, green and blue multiplied by alpha, as 0xAARRGGBB. */
    uint32_t premultiplied() const {
        const uint32_t a = uint32_t(alpha());
        const auto mul = [a](uint32_t c) {
            const uint32_t t = c * a + 128;
            return (t + (t >> 8)) >> 8;
        };
        return (a << 24) | (mul(uint32_t(red())) << 16) | (mul(uint32_t(green())) << 8) | mul(uint32_t(blue()));
    }

    /*! Returns \c true if this color and \a o are the same. */
    bool operator==(const Rgba32 &o) const { return m_value == o.m_value; }
    /*! Returns \c true if this color and \a o differ. */
    bool operator!=(const Rgba32 &o) const { return m_value != o.m_value; }

private:
    uint32_t m_value;
};

} // namespace PlatformInterface
} // namespace Qul
