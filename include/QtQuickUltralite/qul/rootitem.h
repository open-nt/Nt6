// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

namespace Qul {
namespace Private {
namespace Items {
struct Item;
}
} // namespace Private

/*!
    \class Qul::RootItem
    \brief The root of a QML document that \c ntqmltocpp compiled.

    The class that \c ntqmltocpp writes for a QML document whose root is an item derives from RootItem, so that
    Application::setRootItem() can show it.
*/
struct RootItem {
    /*! Destroys the root item. */
    virtual ~RootItem() = default;
    /*! Returns the item at the root of the document. The compiled document implements it by returning itself. */
    virtual Private::Items::Item *rootItemPointer() = 0;
};

} // namespace Qul
