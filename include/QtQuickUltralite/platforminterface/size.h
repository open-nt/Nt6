// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::Size
    \brief A size with integer width and height.
*/
struct Size {
    /*!
        \fn Qul::PlatformInterface::Size::Size()
        Constructs the size 0 x 0, which is empty.
    */
    QUL_DECL_CONSTEXPR Size() : m_width(0), m_height(0) {}
    /*!
        \fn Qul::PlatformInterface::Size::Size(int32_t width, int32_t height)
        Constructs the size \a width x \a height.
    */
    QUL_DECL_CONSTEXPR Size(int32_t width, int32_t height) : m_width(width), m_height(height) {}

    /*!
        \fn int32_t Qul::PlatformInterface::Size::width() const
        Returns the width.
    */
    QUL_DECL_CONSTEXPR int32_t width() const { return m_width; }
    /*!
        \fn int32_t Qul::PlatformInterface::Size::height() const
        Returns the height.
    */
    QUL_DECL_CONSTEXPR int32_t height() const { return m_height; }
    /*! Sets the width to \a w. */
    void setWidth(int32_t w) { m_width = w; }
    /*! Sets the height to \a h. */
    void setHeight(int32_t h) { m_height = h; }
    /*!
        \fn bool Qul::PlatformInterface::Size::isEmpty() const
        Returns \c true if the width or the height is 0 or less.
    */
    QUL_DECL_CONSTEXPR bool isEmpty() const { return m_width <= 0 || m_height <= 0; }

    /*! Returns \c true if this size and \a o are the same. */
    bool operator==(const Size &o) const { return m_width == o.m_width && m_height == o.m_height; }
    /*! Returns \c true if this size and \a o differ. */
    bool operator!=(const Size &o) const { return !(*this == o); }

private:
    int32_t m_width;
    int32_t m_height;
};

/*!
    \class Qul::PlatformInterface::SizeF
    \brief A size with floating-point width and height.
*/
struct SizeF {
    /*!
        \fn Qul::PlatformInterface::SizeF::SizeF()
        Constructs the size 0 x 0, which is empty.
    */
    QUL_DECL_CONSTEXPR SizeF() : m_width(0), m_height(0) {}
    /*!
        \fn Qul::PlatformInterface::SizeF::SizeF(float width, float height)
        Constructs the size \a width x \a height.
    */
    QUL_DECL_CONSTEXPR SizeF(float width, float height) : m_width(width), m_height(height) {}

    /*!
        \fn float Qul::PlatformInterface::SizeF::width() const
        Returns the width.
    */
    QUL_DECL_CONSTEXPR float width() const { return m_width; }
    /*!
        \fn float Qul::PlatformInterface::SizeF::height() const
        Returns the height.
    */
    QUL_DECL_CONSTEXPR float height() const { return m_height; }
    /*!
        \fn bool Qul::PlatformInterface::SizeF::isEmpty() const
        Returns \c true if the width or the height is 0 or less.
    */
    QUL_DECL_CONSTEXPR bool isEmpty() const { return m_width <= 0 || m_height <= 0; }

    /*! Returns \c true if this size and \a o are exactly the same. */
    bool operator==(const SizeF &o) const { return m_width == o.m_width && m_height == o.m_height; }
    /*! Returns \c true if this size and \a o differ. */
    bool operator!=(const SizeF &o) const { return !(*this == o); }

private:
    float m_width;
    float m_height;
};

} // namespace PlatformInterface
} // namespace Qul
