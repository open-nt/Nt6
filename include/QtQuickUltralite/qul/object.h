// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

namespace Qul {

/*!
    \class Qul::Object
    \brief The base of a C++ type that QML uses as an object.

    The public Property and Signal members of a type derived from Object, and its public functions, are what QML
    sees of it. Objects cannot be copied.

    \sa Qul::Singleton, Qul::Property
*/
struct Object {
    /*! Constructs an object. */
    Object() = default;
    Object(const Object &) = delete;
    Object &operator=(const Object &) = delete;
};

} // namespace Qul
