// MIT License - see LICENSE
#pragma once

#include <qul/private/binding.h>

#include <utility>

namespace Qul {

namespace Private {
template <typename T> struct TypedBehavior : Behavior {
    virtual void newValue(const T &value) = 0;
};
} // namespace Private

/*!
    \class Qul::Property
    \brief A value that QML can read, bind to and write.

    When the value changes, the bindings that read it are evaluated again. \c T must be comparable with \c{==}:
    setting a value equal to the current one changes nothing and notifies no binding.

    \code
    struct Counter : Qul::Object
    {
        Qul::Property<int> count;
        void increment() { count.setValue(count.value() + 1); }
    };
    \endcode

    The code that \c ntqmltocpp writes uses setBinding(), setValueKeepBinding() and peek().

    \sa Qul::Object
*/
template <typename T> struct Property : Private::PropertyBase {
    /*! Constructs a property with a value-initialized \c T. */
    Property() : m_value() {}
    /*! Constructs a property with the value \a value. */
    explicit Property(const T &value) : m_value(value) {}
    /*! Destroys the property and its binding. */
    ~Property() { removeBinding(); }

    /*!
        Returns the value. A binding that is being evaluated now comes to depend on this property.

        \sa peek()
    */
    const T &value() const {
        captured();
        return m_value;
    }

    /*! Sets the value to \a v. A binding that the property had is removed, as an assignment in QML does. */
    void setValue(const T &v) {
        removeBinding();
        setValueKeepBinding(v);
    }

    /*!
        Binds the property to \a fn, which is called now and again whenever a property that it read changes. Its
        result becomes the value. A binding that the property had is replaced.
    */
    template <typename Fn> void setBinding(Fn fn) {
        removeBinding();
        m_binding = new Binding<Fn>(this, std::move(fn));
        if (Private::isBatching())
            m_binding->schedule();
        else
            m_binding->run();
    }

    /*!
        Sets the value to \a v without removing the binding: what a binding and a behavior use to store their
        result. If the property has an enabled behavior, the behavior receives \a v instead.
    */
    void setValueKeepBinding(const T &v) {
        if (m_behavior && m_behavior->enabled && !m_behavior->writing) {
            static_cast<Private::TypedBehavior<T> *>(m_behavior)->newValue(v);
            return;
        }
        if (m_value == v)
            return;
        m_value = v;
        notify();
    }

    /*!
        Returns the value without making it a dependency of the binding being evaluated.

        \sa value()
    */
    const T &peek() const { return m_value; }

private:
    template <typename Fn> struct Binding : Private::BindingBase {
        Binding(Property *p, Fn f) : property(p), fn(std::move(f)) {}
        void evaluate() override {
            T v = fn();
            Private::untracked([&] { property->setValueKeepBinding(v); });
        }
        Property *property;
        Fn fn;
    };

    T m_value;
};

} // namespace Qul
