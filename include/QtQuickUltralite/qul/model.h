// MIT License - see LICENSE
#pragma once

#include <qul/object.h>
#include <qul/property.h>
#include <qul/signal.h>

namespace Qul {

namespace Private {
// The part of ListModel that does not depend on the type of the items: what a Repeater uses.
struct ListModelBase : Object {
    virtual ~ListModelBase() = default;
    // The number of items.
    virtual int count() const = 0;
    // Emitted when the item at index changed.
    Signal<void(int index)> dataChanged;
    // Emitted when items were added, removed or replaced.
    Signal<void()> modelReset;
};
} // namespace Private

/*!
    \class Qul::ListModel
    \brief A list of items of type \c T that a Repeater shows.

    A model implements \c count(), the number of items, and data(), the item at an index. It emits
    \c dataChanged with the index of an item that changed, and \c modelReset when items were added, removed or
    replaced.

    \code
    struct Numbers : Qul::ListModel<int>
    {
        int count() const override { return 3; }
        int data(int index) const override { return index * 10; }
    };
    \endcode

    ListModel must be the first base class of the model.

    \sa Qul::StaticCountListModel

    \differences
    Nt has no ListView: a Repeater shows the model.
    \enddifferences
*/
template <typename T> struct ListModel : Private::ListModelBase {
    /*! The type of the items, \c T. */
    using DataType = T;

    /*! Returns the item at \a index. */
    virtual T data(int index) const = 0;
    /*! Returns the item at \a index, as \c get() in QML does; the same as data(). */
    T get(int index) const { return data(index); }
};

/*!
    \class Qul::StaticCountListModel
    \brief A ListModel whose number of items, \c N, is fixed when it is compiled.

    It implements \c count(), which returns \c N; a derived class implements data().
*/
template <typename T, int N> struct StaticCountListModel : ListModel<T> {
    /*! The number of items, \c N. */
    static constexpr int StaticCount = N;
    int count() const override { return N; }
};

} // namespace Qul
