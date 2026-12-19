// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::Point
    \brief A point with integer coordinates.
*/
struct Point {
    /*!
        \fn Qul::PlatformInterface::Point::Point()
        Constructs the point (0, 0).
    */
    QUL_DECL_CONSTEXPR Point() : m_x(0), m_y(0) {}
    /*!
        \fn Qul::PlatformInterface::Point::Point(int32_t x, int32_t y)
        Constructs the point (\a x, \a y).
    */
    QUL_DECL_CONSTEXPR Point(int32_t x, int32_t y) : m_x(x), m_y(y) {}

    /*!
        \fn int32_t Qul::PlatformInterface::Point::x() const
        Returns the x coordinate.
    */
    QUL_DECL_CONSTEXPR int32_t x() const { return m_x; }
    /*!
        \fn int32_t Qul::PlatformInterface::Point::y() const
        Returns the y coordinate.
    */
    QUL_DECL_CONSTEXPR int32_t y() const { return m_y; }
    /*! Sets the x coordinate to \a x. */
    void setX(int32_t x) { m_x = x; }
    /*! Sets the y coordinate to \a y. */
    void setY(int32_t y) { m_y = y; }

    /*! Returns the sum of this point and \a o, coordinate by coordinate. */
    Point operator+(const Point &o) const { return Point(m_x + o.m_x, m_y + o.m_y); }
    /*! Returns this point minus \a o, coordinate by coordinate. */
    Point operator-(const Point &o) const { return Point(m_x - o.m_x, m_y - o.m_y); }
    /*! Returns \c true if this point and \a o are the same. */
    bool operator==(const Point &o) const { return m_x == o.m_x && m_y == o.m_y; }
    /*! Returns \c true if this point and \a o differ. */
    bool operator!=(const Point &o) const { return !(*this == o); }

private:
    int32_t m_x;
    int32_t m_y;
};

/*!
    \class Qul::PlatformInterface::PointF
    \brief A point with floating-point coordinates.
*/
struct PointF {
    /*!
        \fn Qul::PlatformInterface::PointF::PointF()
        Constructs the point (0, 0).
    */
    QUL_DECL_CONSTEXPR PointF() : m_x(0), m_y(0) {}
    /*!
        \fn Qul::PlatformInterface::PointF::PointF(float x, float y)
        Constructs the point (\a x, \a y).
    */
    QUL_DECL_CONSTEXPR PointF(float x, float y) : m_x(x), m_y(y) {}
    /*!
        \fn Qul::PlatformInterface::PointF::PointF(const Point &p)
        Constructs a point with the coordinates of the integer point \a p.
    */
    QUL_DECL_CONSTEXPR PointF(const Point &p)
        : m_x(float(p.x())), m_y(float(p.y())) {} // NOLINT(google-explicit-constructor)

    /*!
        \fn float Qul::PlatformInterface::PointF::x() const
        Returns the x coordinate.
    */
    QUL_DECL_CONSTEXPR float x() const { return m_x; }
    /*!
        \fn float Qul::PlatformInterface::PointF::y() const
        Returns the y coordinate.
    */
    QUL_DECL_CONSTEXPR float y() const { return m_y; }
    /*! Sets the x coordinate to \a x. */
    void setX(float x) { m_x = x; }
    /*! Sets the y coordinate to \a y. */
    void setY(float y) { m_y = y; }

    /*! Returns the sum of this point and \a o, coordinate by coordinate. */
    PointF operator+(const PointF &o) const { return PointF(m_x + o.m_x, m_y + o.m_y); }
    /*! Returns this point minus \a o, coordinate by coordinate. */
    PointF operator-(const PointF &o) const { return PointF(m_x - o.m_x, m_y - o.m_y); }
    /*! Returns \c true if this point and \a o are exactly the same. */
    bool operator==(const PointF &o) const { return m_x == o.m_x && m_y == o.m_y; }
    /*! Returns \c true if this point and \a o differ. */
    bool operator!=(const PointF &o) const { return !(*this == o); }

private:
    float m_x;
    float m_y;
};

} // namespace PlatformInterface
} // namespace Qul
