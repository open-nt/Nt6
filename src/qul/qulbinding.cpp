// MIT License - see LICENSE
#include <platforminterface/log.h>
#include <qul/private/binding.h>

namespace Qul {
namespace Private {

Observer *Observer::current = nullptr;

// The observers to run, in the order they were scheduled.
struct UpdateQueue {
    static Observer *head;
    static Observer *tail;
    static int batchDepth;
    static bool flushing;

    static void push(Observer *o) {
        o->m_queued = true;
        o->m_nextQueued = nullptr;
        if (tail)
            tail->m_nextQueued = o;
        else
            head = o;
        tail = o;
    }

    static void remove(Observer *o) {
        Observer *prev = nullptr;
        for (Observer *q = head; q; prev = q, q = q->m_nextQueued) {
            if (q != o)
                continue;
            if (prev)
                prev->m_nextQueued = q->m_nextQueued;
            else
                head = q->m_nextQueued;
            if (tail == q)
                tail = prev;
            break;
        }
        o->m_queued = false;
        o->m_nextQueued = nullptr;
    }

    static void flush() {
        if (flushing || batchDepth > 0)
            return;
        flushing = true;
        // A binding that changes a property it depends on, directly or through others, would run for ever.
        long budget = 100000;
        while (head) {
            Observer *o = head;
            head = o->m_nextQueued;
            if (!head)
                tail = nullptr;
            o->m_queued = false;
            o->m_nextQueued = nullptr;
            if (--budget < 0) {
                PlatformInterface::log("Qul: binding loop detected; stopped updating bindings\n");
                while (head) {
                    Observer *rest = head;
                    head = rest->m_nextQueued;
                    rest->m_queued = false;
                    rest->m_nextQueued = nullptr;
                }
                tail = nullptr;
                break;
            }
            o->run();
        }
        flushing = false;
    }
};

Observer *UpdateQueue::head = nullptr;
Observer *UpdateQueue::tail = nullptr;
int UpdateQueue::batchDepth = 0;
bool UpdateQueue::flushing = false;

bool isBatching() { return UpdateQueue::batchDepth > 0; }

BatchScope::BatchScope() { ++UpdateQueue::batchDepth; }

BatchScope::~BatchScope() {
    if (--UpdateQueue::batchDepth == 0)
        UpdateQueue::flush();
}

void Observer::unlinkFromSource(Dependency *d) {
    if (d->prevInSource)
        d->prevInSource->nextInSource = d->nextInSource;
    else if (d->source)
        d->source->m_observers = d->nextInSource;
    if (d->nextInSource)
        d->nextInSource->prevInSource = d->prevInSource;
}

Observer::~Observer() {
    clearDependencies();
    if (m_queued)
        UpdateQueue::remove(this);
    if (current == this)
        current = nullptr;
}

void Observer::observe(const PropertyBase &property) {
    for (Dependency *d = m_dependencies; d; d = d->nextOfObserver) {
        if (d->source == &property) {
            d->used = true;
            return;
        }
    }
    Dependency *d = new Dependency;
    d->source = const_cast<PropertyBase *>(&property);
    d->observer = this;
    d->nextInSource = property.m_observers;
    if (property.m_observers)
        property.m_observers->prevInSource = d;
    property.m_observers = d;
    d->nextOfObserver = m_dependencies;
    m_dependencies = d;
}

void Observer::clearDependencies() {
    while (m_dependencies) {
        Dependency *d = m_dependencies;
        m_dependencies = d->nextOfObserver;
        unlinkFromSource(d);
        delete d;
    }
}

void Observer::beginTracking() {
    for (Dependency *d = m_dependencies; d; d = d->nextOfObserver)
        d->used = false;
}

void Observer::endTracking() {
    Dependency **link = &m_dependencies;
    while (*link) {
        Dependency *d = *link;
        if (d->used) {
            link = &d->nextOfObserver;
            continue;
        }
        *link = d->nextOfObserver;
        unlinkFromSource(d);
        delete d;
    }
}

void Observer::schedule() {
    if (!m_queued)
        UpdateQueue::push(this);
}

void BindingBase::run() {
    if (m_running || m_detached)
        return;
    m_running = true;
    trackDependencies(this, [this] { evaluate(); });
    m_running = false;
}

PropertyBase::~PropertyBase() {
    removeBinding();
    while (m_observers) {
        Dependency *d = m_observers;
        m_observers = d->nextInSource;
        // Unlink d from its observer's list.
        Observer *o = d->observer;
        for (Dependency **link = &o->m_dependencies; *link; link = &(*link)->nextOfObserver) {
            if (*link == d) {
                *link = d->nextOfObserver;
                break;
            }
        }
        delete d;
    }
}

void PropertyBase::notify() {
    for (Dependency *d = m_observers; d; d = d->nextInSource) {
        if (d->observer != Observer::current)
            d->observer->schedule();
    }
    UpdateQueue::flush();
}

void PropertyBase::removeBinding() {
    if (!m_binding)
        return;
    BindingBase *b = m_binding;
    m_binding = nullptr;
    delete b;
}

BindingBase *PropertyBase::takeBinding() {
    BindingBase *b = m_binding;
    if (!b)
        return nullptr;
    m_binding = nullptr;
    b->m_detached = true;
    b->clearDependencies();
    if (b->isScheduled())
        UpdateQueue::remove(b);
    return b;
}

void PropertyBase::restoreBinding(BindingBase *binding) {
    removeBinding();
    m_binding = binding;
    if (!binding)
        return;
    binding->m_detached = false;
    if (isBatching())
        binding->schedule();
    else
        binding->run();
}

} // namespace Private
} // namespace Qul
