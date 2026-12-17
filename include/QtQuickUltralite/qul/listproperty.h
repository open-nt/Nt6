// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

#include <cstddef>

namespace Qul {

/*!
    \class Qul::ListProperty
    \brief A list of objects, as a property of type \c{list<T>} in QML.

    A ListProperty is a pointer to an array of pointers to objects, and its length. It does not own the array.
*/
template <typename T> struct ListProperty {
    /*! Constructs an empty list. */
    ListProperty() = default;
    /*! Constructs a list of the \a count objects in the array \a items, which must outlive the list. */
    ListProperty(T *const *items, int count) : m_items(items), m_count(count) {}

    /*! Returns the number of objects in the list. */
    int count() const { return m_count; }
    /*! Returns the object at \a index, which must be in [0, count()). */
    T *at(int index) const { return m_items[index]; }
    /*! Returns \c true if this list and \a o refer to the same array with the same length. */
    bool operator==(const ListProperty &o) const { return m_items == o.m_items && m_count == o.m_count; }
    /*! Returns \c true if this list and \a o differ. */
    bool operator!=(const ListProperty &o) const { return !(*this == o); }

private:
    T *const *m_items = nullptr;
    int m_count = 0;
};

} // namespace Qul
