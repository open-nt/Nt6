// MIT License - see LICENSE
//
// Private: remembers the size hints that layouts get from their items and widgets for as long as one layout pass lasts.
#pragma once

#include <QtCore/qsize.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>

namespace QtPrivate {

// What is remembered about an object: each answer a layout asks of an item or a widget has its own kind.
enum class HintKind : int {
    ItemSizeHint,
    ItemMinimumSize,
    ItemMaximumSize,
    ItemExpandingDirections,
    ItemHasHeightForWidth,
    ItemHeightForWidth,
    ItemMinimumHeightForWidth,
    WidgetSizeHint,
    WidgetMinimumSizeHint,
};

struct HintKey {
    const void *object;
    int argument; // the width of a height for width, else 0
    HintKind kind;
    bool operator==(const HintKey &o) const { return object == o.object && argument == o.argument && kind == o.kind; }
};

struct HintKeyHash {
    std::size_t operator()(const HintKey &k) const {
        std::uint64_t h = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(k.object));
        h = (h ^ (h >> 33)) * 0xff51afd7ed558ccdULL;
        h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(k.argument)) * 0x9e3779b97f4a7c15ULL;
        h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(static_cast<int>(k.kind))) * 0x100000001b3ULL;
        h ^= h >> 29;
        return static_cast<std::size_t>(h);
    }
};

struct HintValue {
    QSize size;
    int number = 0;
};

// A layout asks each of its items for several hints, and an item that holds a widget asks the widget, whose own layout
// asks its items again. Without memory the work multiplies at every level of nesting, which makes a form of a few
// dozen controls take seconds to show.
//
// Layout and item functions open a Scope. While the outermost one lasts, each answer is computed once and then
// remembered; when it ends the memory is dropped, so nothing outlives one pass and no widget has to say that its hint
// changed. Widgets that say so anyway (updateGeometry()) and layouts that are invalidated drop the memory at once.
class LayoutMemo {
public:
    class Scope {
    public:
        Scope() { ++state().depth; }
        ~Scope() {
            State &s = state();
            if (--s.depth == 0)
                s.values.clear();
        }
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;
    };

    // Drops what is remembered, if a pass is under way: something that the answers depend on has changed.
    static void forget() {
        State &s = state();
        if (s.depth > 0)
            s.values.clear();
    }

    // The size that compute() gives, computed once while a Scope lasts.
    template <class Compute> static QSize size(const void *object, HintKind kind, int argument, Compute &&compute) {
        State &s = state();
        if (s.depth == 0) // no pass is under way: nothing to remember it for
            return compute();
        const HintKey key{object, argument, kind};
        if (const auto it = s.values.find(key); it != s.values.end())
            return it->second.size;
        const QSize result = compute();
        s.values[key].size = result; // compute() may have changed the table: look up again
        return result;
    }

    // The same for a number: a height, or flags.
    template <class Compute> static int number(const void *object, HintKind kind, int argument, Compute &&compute) {
        State &s = state();
        if (s.depth == 0)
            return compute();
        const HintKey key{object, argument, kind};
        if (const auto it = s.values.find(key); it != s.values.end())
            return it->second.number;
        const int result = compute();
        s.values[key].number = result;
        return result;
    }

private:
    struct State {
        int depth = 0;
        std::unordered_map<HintKey, HintValue, HintKeyHash> values;
    };
    static State &state() {
        static thread_local State s;
        return s;
    }
};

} // namespace QtPrivate
