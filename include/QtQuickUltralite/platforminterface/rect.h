// MIT License - see LICENSE
#pragma once

#include <platforminterface/point.h>
#include <platforminterface/size.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::Rect
    \brief A rectangle with integer coordinates.

    right() and bottom() are exclusive: they are x() + width() and y() + height(), the first column and row after
    the rectangle.

    \sa Qul::PlatformInterface::RectF
*/
struct Rect {
    /*!
        \fn Qul::PlatformInterface::Rect::Rect()
        Constructs an empty rectangle at (0, 0).
    */
    QUL_DECL_CONSTEXPR Rect() : m_x(0), m_y(0), m_width(0), m_height(0) {}
    /*!
        \fn Qul::PlatformInterface::Rect::Rect(int32_t x, int32_t y, int32_t width, int32_t height)
        Constructs the rectangle at (\a x, \a y) of \a width by \a height.
    */
    QUL_DECL_CONSTEXPR Rect(int32_t x, int32_t y, int32_t width, int32_t height)
        : m_x(x), m_y(y), m_width(width), m_height(height) {}
    /*! Constructs the rectangle at \a pos of \a size. */
    Rect(const Point &pos, const Size &size)
        : m_x(pos.x()), m_y(pos.y()), m_width(size.width()), m_height(size.height()) {}

    /*!
        \fn int32_t Qul::PlatformInterface::Rect::x() const
        Returns the x coordinate of the left edge.
    */
    QUL_DECL_CONSTEXPR int32_t x() const { return m_x; }
    /*!
        \fn int32_t Qul::PlatformInterface::Rect::y() const
        Returns the y coordinate of the top edge.
    */
    QUL_DECL_CONSTEXPR int32_t y() const { return m_y; }
    /*!
        \fn int32_t Qul::PlatformInterface::Rect::width() const
        Returns the width.
    */
    QUL_DECL_CONSTEXPR int32_t width() const { return m_width; }
    /*!
        \fn int32_t Qul::PlatformInterface::Rect::height() const
        Returns the height.
    */
    QUL_DECL_CONSTEXPR int32_t height() const { return m_height; }
    /*!
        \fn int32_t Qul::PlatformInterface::Rect::left() const
        Returns the x coordinate of the left edge; the same as x().
    */
    QUL_DECL_CONSTEXPR int32_t left() const { return m_x; }
    /*!
        \fn int32_t Qul::PlatformInterface::Rect::top() const
        Returns the y coordinate of the top edge; the same as y().
    */
    QUL_DECL_CONSTEXPR int32_t top() const { return m_y; }
    /*!
        \fn int32_t Qul::PlatformInterface::Rect::right() const
        Returns x() + width(), the first column after the rectangle.
    */
    QUL_DECL_CONSTEXPR int32_t right() const { return m_x + m_width; }
    /*!
        \fn int32_t Qul::PlatformInterface::Rect::bottom() const
        Returns y() + height(), the first row after the rectangle.
    */
    QUL_DECL_CONSTEXPR int32_t bottom() const { return m_y + m_height; }
    /*! Returns the top left corner. */
    Point topLeft() const { return Point(m_x, m_y); }
    /*! Returns the size. */
    Size size() const { return Size(m_width, m_height); }
    /*!
        \fn bool Qul::PlatformInterface::Rect::isEmpty() const
        Returns \c true if the width or the height is 0 or less.
    */
    QUL_DECL_CONSTEXPR bool isEmpty() const { return m_width <= 0 || m_height <= 0; }

    /*! Moves the left edge to \a x, keeping the width. */
    void setX(int32_t x) { m_x = x; }
    /*! Moves the top edge to \a y, keeping the height. */
    void setY(int32_t y) { m_y = y; }
    /*! Sets the width to \a w. */
    void setWidth(int32_t w) { m_width = w; }
    /*! Sets the height to \a h. */
    void setHeight(int32_t h) { m_height = h; }

    /*! Returns \c true if the point \a p is inside the rectangle. */
    bool contains(const Point &p) const { return p.x() >= m_x && p.y() >= m_y && p.x() < right() && p.y() < bottom(); }
    /*! Returns \c true if this rectangle and \a o overlap. */
    bool intersects(const Rect &o) const { return !intersected(o).isEmpty(); }

    /*! Returns the part of this rectangle that is also in \a o, or an empty rectangle if they do not overlap. */
    Rect intersected(const Rect &o) const {
        const int32_t l = m_x > o.m_x ? m_x : o.m_x;
        const int32_t t = m_y > o.m_y ? m_y : o.m_y;
        const int32_t r = right() < o.right() ? right() : o.right();
        const int32_t b = bottom() < o.bottom() ? bottom() : o.bottom();
        if (r <= l || b <= t)
            return Rect();
        return Rect(l, t, r - l, b - t);
    }

    /*! Returns the bounding rectangle of this rectangle and \a o; an empty rectangle counts as nothing. */
    Rect united(const Rect &o) const {
        if (isEmpty())
            return o;
        if (o.isEmpty())
            return *this;
        const int32_t l = m_x < o.m_x ? m_x : o.m_x;
        const int32_t t = m_y < o.m_y ? m_y : o.m_y;
        const int32_t r = right() > o.right() ? right() : o.right();
        const int32_t b = bottom() > o.bottom() ? bottom() : o.bottom();
        return Rect(l, t, r - l, b - t);
    }

    /*! Returns the rectangle moved by \a dx to the right and \a dy down. */
    Rect translated(int32_t dx, int32_t dy) const { return Rect(m_x + dx, m_y + dy, m_width, m_height); }
    /*! Returns the rectangle moved by the coordinates of \a p. */
    Rect translated(const Point &p) const { return translated(p.x(), p.y()); }

    /*! Returns \c true if this rectangle and \a o are the same. */
    bool operator==(const Rect &o) const {
        return m_x == o.m_x && m_y == o.m_y && m_width == o.m_width && m_height == o.m_height;
    }
    /*! Returns \c true if this rectangle and \a o differ. */
    bool operator!=(const Rect &o) const { return !(*this == o); }

private:
    int32_t m_x;
    int32_t m_y;
    int32_t m_width;
    int32_t m_height;
};

/*!
    \class Qul::PlatformInterface::RectF
    \brief A rectangle with floating-point coordinates.

    right() and bottom() are x() + width() and y() + height().
*/
struct RectF {
    /*!
        \fn Qul::PlatformInterface::RectF::RectF()
        Constructs an empty rectangle at (0, 0).
    */
    QUL_DECL_CONSTEXPR RectF() : m_x(0), m_y(0), m_width(0), m_height(0) {}
    /*!
        \fn Qul::PlatformInterface::RectF::RectF(float x, float y, float width, float height)
        Constructs the rectangle at (\a x, \a y) of \a width by \a height.
    */
    QUL_DECL_CONSTEXPR RectF(float x, float y, float width, float height)
        : m_x(x), m_y(y), m_width(width), m_height(height) {}
    /*! Constructs a rectangle with the coordinates of the integer rectangle \a r. */
    RectF(const Rect &r) // NOLINT(google-explicit-constructor)
        : m_x(float(r.x())), m_y(float(r.y())), m_width(float(r.width())), m_height(float(r.height())) {}

    /*!
        \fn float Qul::PlatformInterface::RectF::x() const
        Returns the x coordinate of the left edge.
    */
    QUL_DECL_CONSTEXPR float x() const { return m_x; }
    /*!
        \fn float Qul::PlatformInterface::RectF::y() const
        Returns the y coordinate of the top edge.
    */
    QUL_DECL_CONSTEXPR float y() const { return m_y; }
    /*!
        \fn float Qul::PlatformInterface::RectF::width() const
        Returns the width.
    */
    QUL_DECL_CONSTEXPR float width() const { return m_width; }
    /*!
        \fn float Qul::PlatformInterface::RectF::height() const
        Returns the height.
    */
    QUL_DECL_CONSTEXPR float height() const { return m_height; }
    /*!
        \fn float Qul::PlatformInterface::RectF::left() const
        Returns the x coordinate of the left edge; the same as x().
    */
    QUL_DECL_CONSTEXPR float left() const { return m_x; }
    /*!
        \fn float Qul::PlatformInterface::RectF::top() const
        Returns the y coordinate of the top edge; the same as y().
    */
    QUL_DECL_CONSTEXPR float top() const { return m_y; }
    /*!
        \fn float Qul::PlatformInterface::RectF::right() const
        Returns x() + width().
    */
    QUL_DECL_CONSTEXPR float right() const { return m_x + m_width; }
    /*!
        \fn float Qul::PlatformInterface::RectF::bottom() const
        Returns y() + height().
    */
    QUL_DECL_CONSTEXPR float bottom() const { return m_y + m_height; }
    /*!
        \fn bool Qul::PlatformInterface::RectF::isEmpty() const
        Returns \c true if the width or the height is 0 or less.
    */
    QUL_DECL_CONSTEXPR bool isEmpty() const { return m_width <= 0 || m_height <= 0; }

    /*! Returns the smallest integer rectangle that contains this one. */
    Rect toAlignedRect() const {
        const auto fl = [](float v) {
            const int32_t i = int32_t(v);
            return float(i) > v ? i - 1 : i;
        };
        const auto cl = [](float v) {
            const int32_t i = int32_t(v);
            return float(i) < v ? i + 1 : i;
        };
        const int32_t l = fl(m_x), t = fl(m_y), r = cl(right()), b = cl(bottom());
        return Rect(l, t, r - l, b - t);
    }

    /*! Returns \c true if this rectangle and \a o are exactly the same. */
    bool operator==(const RectF &o) const {
        return m_x == o.m_x && m_y == o.m_y && m_width == o.m_width && m_height == o.m_height;
    }
    /*! Returns \c true if this rectangle and \a o differ. */
    bool operator!=(const RectF &o) const { return !(*this == o); }

private:
    float m_x;
    float m_y;
    float m_width;
    float m_height;
};

} // namespace PlatformInterface
} // namespace Qul
