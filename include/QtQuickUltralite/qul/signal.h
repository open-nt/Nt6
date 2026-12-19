// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

#include <functional>
#include <utility>

namespace Qul {

template <typename Signature> struct Signal;

// A signal that QML can handle (onName) and C++ can emit. A signal member named onName is exposed to QML as name.
template <typename... Args> struct Signal<void(Args...)> {
    // Identifies one connection, for disconnect().
    struct Connection {
        std::function<void(Args...)> slot;
        Connection *next = nullptr;
    };

    Signal() = default;
    ~Signal() {
        while (m_first) {
            Connection *c = m_first;
            m_first = c->next;
            delete c;
        }
    }
    Signal(const Signal &) = delete;
    Signal &operator=(const Signal &) = delete;

    // Calls every connected function, in the order they were connected.
    void operator()(Args... args) const {
        for (Connection *c = m_first; c;) {
            Connection *next = c->next;
            c->slot(args...);
            c = next;
        }
    }

    // Connects fn; it is called each time the signal is emitted.
    template <typename Fn> Connection *connect(Fn fn) {
        Connection *c = new Connection{std::function<void(Args...)>(std::move(fn)), nullptr};
        Connection **tail = &m_first;
        while (*tail)
            tail = &(*tail)->next;
        *tail = c;
        return c;
    }

    // Removes a connection that connect() returned.
    void disconnect(Connection *connection) {
        for (Connection **p = &m_first; *p; p = &(*p)->next) {
            if (*p == connection) {
                *p = connection->next;
                delete connection;
                return;
            }
        }
    }

    // Returns true if a function is connected.
    bool isConnected() const { return m_first != nullptr; }

private:
    Connection *m_first = nullptr;
};

} // namespace Qul
