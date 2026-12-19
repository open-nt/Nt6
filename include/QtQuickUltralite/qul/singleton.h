// MIT License - see LICENSE
#pragma once

#include <qul/object.h>

namespace Qul {

/*!
    \class Qul::Singleton
    \brief The base of a C++ type that QML uses as a singleton.

    A singleton has one instance, which QML names by the type. The type \c T derives from
    \c{Qul::Singleton<T>}:

    \code
    struct Settings : Qul::Singleton<Settings>
    {
        Qul::Property<int> volume;
    };
    \endcode
*/
template <typename T> struct Singleton : Object {
    /*! Returns the one instance of \c T, which is made the first time it is called. */
    static T &instance() {
        static T theInstance;
        return theInstance;
    }
};

} // namespace Qul
