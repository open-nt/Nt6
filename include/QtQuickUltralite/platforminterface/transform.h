// MIT License - see LICENSE
#pragma once

#include <platforminterface/point.h>
#include <platforminterface/rect.h>

#include <cmath>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::Transform
    \brief A 2D affine transformation.

    A point (x, y) is mapped to (m11 x + m21 y + dx, m12 x + m22 y + dy).

    \code
    Transform t = Transform::fromRotation(90);
    t.translate(-10, 0); // translates first, then rotates
    PointF p = t.map(PointF(20, 0)); // about (0, 10)
    \endcode

    \differences
    type() returns only Identity, Translation, Scale or Generic.
    \enddifferences
*/
struct Transform {
    /*!
        The kinds of transformation, from the simplest.

        \value Identity No change.
        \value Translation A translation only.
        \value Scale A scale, with or without a translation.
        \value Rotation A rotation. type() does not return it.
        \value ScaleRotation A rotation with a scale. type() does not return it.
        \value Shear A shear. type() does not return it.
        \value Generic Any other transformation, including a rotation, a scale with a rotation and a shear.
    */
    enum Type { Identity, Translation, Scale, Rotation, ScaleRotation, Shear, Generic };

    /*! Constructs the identity transformation. */
    Transform() : m_m11(1), m_m12(0), m_m21(0), m_m22(1), m_dx(0), m_dy(0) {}
    /*!
        Constructs the transformation with the factors \a m11, \a m12, \a m21 and \a m22 and the translation \a dx, \a
        dy.
    */
    Transform(float m11, float m12, float m21, float m22, float dx, float dy)
        : m_m11(m11), m_m12(m12), m_m21(m21), m_m22(m22), m_dx(dx), m_dy(dy) {}

    /*! Returns a translation by \a dx and \a dy. */
    static Transform fromTranslation(float dx, float dy) { return Transform(1, 0, 0, 1, dx, dy); }
    /*! Returns a scale by \a sx horizontally and \a sy vertically. */
    static Transform fromScale(float sx, float sy) { return Transform(sx, 0, 0, sy, 0, 0); }
    /*!
        Returns a rotation by \a degrees around the origin, clockwise on the screen, where y grows downwards.
    */
    static Transform fromRotation(float degrees) {
        const float r = degrees * 3.14159265358979f / 180.0f;
        const float c = std::cos(r), s = std::sin(r);
        return Transform(c, s, -s, c, 0, 0);
    }

    /*! Returns the factor of x in the new x. */
    float m11() const { return m_m11; }
    /*! Returns the factor of x in the new y. */
    float m12() const { return m_m12; }
    /*! Returns the factor of y in the new x. */
    float m21() const { return m_m21; }
    /*! Returns the factor of y in the new y. */
    float m22() const { return m_m22; }
    /*! Returns the horizontal translation. */
    float dx() const { return m_dx; }
    /*! Returns the vertical translation. */
    float dy() const { return m_dy; }

    /*! Returns the kind of the transformation: Identity, Translation, Scale, or Generic for any other. */
    Type type() const {
        if (m_m12 == 0 && m_m21 == 0) {
            if (m_m11 == 1 && m_m22 == 1)
                return (m_dx == 0 && m_dy == 0) ? Identity : Translation;
            return Scale;
        }
        return Generic;
    }
    /*! Returns \c true if the transformation changes nothing. */
    bool isIdentity() const { return type() == Identity; }

    /*! Returns the point \a p after the transformation. */
    PointF map(const PointF &p) const {
        return PointF(m_m11 * p.x() + m_m21 * p.y() + m_dx, m_m12 * p.x() + m_m22 * p.y() + m_dy);
    }

    /*! Returns the bounding rectangle of the rectangle \a r after the transformation. */
    RectF mapRect(const RectF &r) const {
        const PointF a = map(PointF(r.left(), r.top())), b = map(PointF(r.right(), r.top()));
        const PointF c = map(PointF(r.left(), r.bottom())), d = map(PointF(r.right(), r.bottom()));
        const float l = std::fmin(std::fmin(a.x(), b.x()), std::fmin(c.x(), d.x()));
        const float t = std::fmin(std::fmin(a.y(), b.y()), std::fmin(c.y(), d.y()));
        const float rr = std::fmax(std::fmax(a.x(), b.x()), std::fmax(c.x(), d.x()));
        const float bb = std::fmax(std::fmax(a.y(), b.y()), std::fmax(c.y(), d.y()));
        return RectF(l, t, rr - l, bb - t);
    }

    /*! Returns this transformation followed by \a o. */
    Transform operator*(const Transform &o) const {
        return Transform(m_m11 * o.m_m11 + m_m12 * o.m_m21, m_m11 * o.m_m12 + m_m12 * o.m_m22,
                         m_m21 * o.m_m11 + m_m22 * o.m_m21, m_m21 * o.m_m12 + m_m22 * o.m_m22,
                         m_dx * o.m_m11 + m_dy * o.m_m21 + o.m_dx, m_dx * o.m_m12 + m_dy * o.m_m22 + o.m_dy);
    }

    /*!
        Returns the inverse, or the identity if the transformation cannot be inverted. If \a invertible is not
        null, it is set to whether the transformation can be inverted.
    */
    Transform inverted(bool *invertible = nullptr) const {
        const float det = m_m11 * m_m22 - m_m12 * m_m21;
        if (det == 0) {
            if (invertible)
                *invertible = false;
            return Transform();
        }
        if (invertible)
            *invertible = true;
        const float i11 = m_m22 / det, i12 = -m_m12 / det, i21 = -m_m21 / det, i22 = m_m11 / det;
        return Transform(i11, i12, i21, i22, -(m_dx * i11 + m_dy * i21), -(m_dx * i12 + m_dy * i22));
    }

    /*! Makes the transformation translate by \a dx and \a dy before it does what it did, and returns it. */
    Transform &translate(float dx, float dy) {
        *this = fromTranslation(dx, dy) * *this;
        return *this;
    }
    /*! Makes the transformation scale by \a sx and \a sy before it does what it did, and returns it. */
    Transform &scale(float sx, float sy) {
        *this = fromScale(sx, sy) * *this;
        return *this;
    }
    /*! Makes the transformation rotate by \a degrees before it does what it did, and returns it. */
    Transform &rotate(float degrees) {
        *this = fromRotation(degrees) * *this;
        return *this;
    }

    /*! Returns \c true if this transformation and \a o are exactly the same. */
    bool operator==(const Transform &o) const {
        return m_m11 == o.m_m11 && m_m12 == o.m_m12 && m_m21 == o.m_m21 && m_m22 == o.m_m22 && m_dx == o.m_dx &&
               m_dy == o.m_dy;
    }
    /*! Returns \c true if this transformation and \a o differ. */
    bool operator!=(const Transform &o) const { return !(*this == o); }

private:
    float m_m11, m_m12, m_m21, m_m22, m_dx, m_dy;
};

} // namespace PlatformInterface
} // namespace Qul
