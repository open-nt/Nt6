// MIT License - see LICENSE
#pragma once

// States: the State, PropertyChanges and when of QML, compiled. A StateGroup watches the state property of an item
// and, when it changes, reverts the changes of the old state and applies those of the new.

#include <qul/property.h>

#include <functional>
#include <string>
#include <vector>

namespace Qul {
namespace Private {
namespace Items {

// One change that a state makes to a property.
struct StateChange {
    virtual ~StateChange() = default;
    virtual void apply() = 0;
    virtual void revert() = 0;
};

// Sets a property to a value, or binds it to an expression, while the state is active.
template <typename T> struct PropertyChange : StateChange {
    PropertyChange(Property<T> *property, T value) : m_property(property), m_value(value) {}
    PropertyChange(Property<T> *property, std::function<T()> binding)
        : m_property(property), m_binding(std::move(binding)) {}

    void apply() override {
        m_saved = m_property->peek();
        m_savedBinding = m_property->takeBinding();
        if (m_binding) {
            std::function<T()> fn = m_binding;
            m_property->setBinding([fn] { return fn(); });
        } else {
            m_property->setValueKeepBinding(m_value);
        }
    }
    void revert() override {
        m_property->removeBinding();
        if (m_savedBinding) {
            m_property->restoreBinding(m_savedBinding);
            m_savedBinding = nullptr;
        } else {
            m_property->setValueKeepBinding(m_saved);
        }
    }

private:
    Property<T> *m_property;
    T m_value{};
    std::function<T()> m_binding;
    T m_saved{};
    BindingBase *m_savedBinding = nullptr;
};

// A named state and its changes.
struct State {
    std::string name;
    std::vector<StateChange *> changes;
};

// The states of an item: applies the one that the state property names.
struct StateGroup : Observer {
    explicit StateGroup(Property<std::string> *stateProperty) : m_stateProperty(stateProperty) {}
    ~StateGroup() override;

    void addState(State *state) { m_states.push_back(state); }
    // Starts watching the state property; the compiled code calls it after the states are added.
    void start();
    void run() override;

private:
    Property<std::string> *m_stateProperty;
    std::vector<State *> m_states;
    State *m_current = nullptr;
};

} // namespace Items
} // namespace Private
} // namespace Qul
