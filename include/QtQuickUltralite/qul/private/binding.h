// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

#include <utility>

// The dependency tracking behind Qul::Property. This header is internal: the code that ntqmltocpp writes uses it,
// applications do not.
//
// An Observer depends on properties. A binding finds its dependencies by running: each property it reads while it
// runs adds an edge (a Dependency) from that property to the binding. When a property changes, its observers are put
// on a queue, and the queue is run once the outermost change is done, so that a property that several others depend
// on is evaluated once per change, after all of them.

namespace Qul {
namespace Private {

struct PropertyBase;
struct Observer;
struct Behavior;

struct Dependency {
    PropertyBase *source = nullptr;
    Observer *observer = nullptr;
    Dependency *prevInSource = nullptr;
    Dependency *nextInSource = nullptr;
    Dependency *nextOfObserver = nullptr;
    bool used = true;
};

// Something that runs again when one of the properties it depends on changes.
struct Observer {
    Observer() = default;
    virtual ~Observer();
    Observer(const Observer &) = delete;
    Observer &operator=(const Observer &) = delete;

    // Runs the observer; called from the queue after a property it depends on changed.
    virtual void run() = 0;

    // Adds a dependency on property.
    void observe(const PropertyBase &property);
    // Removes all dependencies.
    void clearDependencies();
    // Marks the dependencies as unused; endTracking() removes those that observe() did not mark again.
    void beginTracking();
    void endTracking();
    // Puts the observer on the queue, unless it is there already.
    void schedule();
    bool isScheduled() const { return m_queued; }

    // The observer whose run() is reading properties now, if it tracks them.
    static Observer *current;

private:
    friend struct PropertyBase;
    friend struct UpdateQueue;
    static void unlinkFromSource(Dependency *d);
    Dependency *m_dependencies = nullptr;
    Observer *m_nextQueued = nullptr;
    bool m_queued = false;
};

// Runs fn with dependency tracking for observer: what fn reads becomes the observer's dependencies.
template <typename Fn> void trackDependencies(Observer *observer, Fn &&fn) {
    observer->beginTracking();
    Observer *previous = Observer::current;
    Observer::current = observer;
    fn();
    Observer::current = previous;
    observer->endTracking();
}

// Runs fn without dependency tracking.
template <typename Fn> void untracked(Fn &&fn) {
    Observer *previous = Observer::current;
    Observer::current = nullptr;
    fn();
    Observer::current = previous;
}

// While one exists, changes only queue their observers; the queue runs when the last one is destroyed.
struct BatchScope {
    BatchScope();
    ~BatchScope();
    BatchScope(const BatchScope &) = delete;
    BatchScope &operator=(const BatchScope &) = delete;
};

// The binding of a property: an observer that evaluates an expression and stores the result in the property.
struct BindingBase : Observer {
    void run() override;
    virtual void evaluate() = 0;

private:
    friend struct PropertyBase;
    bool m_running = false;
    bool m_detached = false;
};

// Returns true while a BatchScope exists.
bool isBatching();

// The part of Qul::Property that does not depend on the type.
struct PropertyBase {
    PropertyBase() = default;
    ~PropertyBase();
    PropertyBase(const PropertyBase &) = delete;
    PropertyBase &operator=(const PropertyBase &) = delete;

    // Records that the observer that is running now read this property.
    void captured() const {
        if (Observer::current)
            Observer::current->observe(*this);
    }

    // Queues the observers of this property, and runs the queue unless a change is in progress.
    void notify();

    bool hasBinding() const { return m_binding != nullptr; }
    void removeBinding();
    // Detaches the binding without destroying it, for a state that changes the property; restoreBinding() puts it
    // back and evaluates it.
    BindingBase *takeBinding();
    void restoreBinding(BindingBase *binding);
    bool hasObservers() const { return m_observers != nullptr; }

    BindingBase *m_binding = nullptr;
    Behavior *m_behavior = nullptr;

private:
    friend struct Observer;
    mutable Dependency *m_observers = nullptr;
};

// An observer that calls a function whenever one of the properties it depends on changes. Its dependencies are
// added with observe() and stay until it is destroyed.
template <typename Fn> struct ChangeHandler : Observer {
    explicit ChangeHandler(Fn fn) : m_fn(std::move(fn)) {}
    void run() override { m_fn(); }

private:
    Fn m_fn;
};

// The behavior of a property (Behavior on x { ... }): it receives the new values in place of the property.
struct Behavior {
    virtual ~Behavior() = default;
    bool enabled = true;
    bool writing = false;
};

} // namespace Private
} // namespace Qul
