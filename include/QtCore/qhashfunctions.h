// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <type_traits>
#include <utility>

// The hashing functions of Nt: qHash() for the built-in types, qHashBits(), qHashRange(),
// qHashRangeCommutative() and qHashMulti(), which QHash, QSet and QMultiHash use through ADL.
// Hash values are not stable across Nt versions or runs; do not store them.

namespace QtPrivate {
// Brings a 64-bit hash down to a std::size_t: unchanged where that has 64 bits, and with the two halves
// combined on a 32-bit platform, so that every bit of the hash still counts.
constexpr std::size_t foldHash(std::uint64_t hash) noexcept {
    if constexpr (sizeof(std::size_t) >= sizeof(std::uint64_t))
        return static_cast<std::size_t>(hash);
    else
        return static_cast<std::size_t>(hash ^ (hash >> 32));
}
} // namespace QtPrivate

// Returns a hash of an integer or enumeration key, mixed with seed.
template <typename T, typename = std::enable_if_t<std::is_integral_v<T> || std::is_enum_v<T>>>
constexpr std::size_t qHash(T key, std::size_t seed = 0) noexcept {
    std::uint64_t v = 0;
    if constexpr (std::is_enum_v<T>)
        v = static_cast<std::uint64_t>(static_cast<std::underlying_type_t<T>>(key));
    else
        v = static_cast<std::uint64_t>(key);
    // A 64-bit finalizer (from MurmurHash3), so that nearby keys spread over the buckets.
    v ^= v >> 33;
    v *= 0xff51afd7ed558ccdULL;
    v ^= v >> 33;
    return QtPrivate::foldHash(v) ^ seed;
}

// Returns a hash of a floating-point key; 0.0 and -0.0 hash the same.
inline std::size_t qHash(double key, std::size_t seed = 0) noexcept {
    if (key == 0.0)
        key = 0.0;
    unsigned long long bits = 0;
    std::memcpy(&bits, &key, sizeof bits);
    return qHash(bits, seed);
}

// Returns a hash of a float key; 0.0f and -0.0f hash the same.
inline std::size_t qHash(float key, std::size_t seed = 0) noexcept { return qHash(static_cast<double>(key), seed); }

// Returns a hash of a pointer key.
template <typename T> std::size_t qHash(const T *key, std::size_t seed = 0) noexcept {
    return qHash(reinterpret_cast<quintptr>(key), seed);
}

// Returns a hash of nullptr.
inline std::size_t qHash(std::nullptr_t, std::size_t seed = 0) noexcept { return qHash(quintptr(0), seed); }

// Returns a hash of a pair, from both members; declared here so that the detection below sees it.
template <typename T1, typename T2> std::size_t qHash(const std::pair<T1, T2> &key, std::size_t seed = 0);

namespace QtPrivate {

template <typename K, typename = void> struct HasQHash : std::false_type {};
template <typename K>
struct HasQHash<K, std::void_t<decltype(qHash(std::declval<const K &>(), std::size_t{}))>> : std::true_type {};

template <typename T, typename = void> struct HasStdHash : std::false_type {};
template <typename T>
struct HasStdHash<T, std::void_t<decltype(std::hash<T>{}(std::declval<const T &>()))>> : std::true_type {};

// True if a value of T can be hashed with qHash() or std::hash.
template <typename T> inline constexpr bool IsHashable = HasQHash<T>::value || HasStdHash<T>::value;

// Mixes `value` into `seed`, so that the order of the values matters.
constexpr std::size_t hashCombine(std::size_t seed, std::size_t value) noexcept {
    return seed ^ static_cast<std::size_t>(std::uint64_t{value} + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2));
}

template <typename T> std::size_t hashOne(const T &value, std::size_t seed) {
    if constexpr (HasQHash<T>::value)
        return qHash(value, seed);
    else
        return hashCombine(seed, std::hash<T>{}(value));
}

} // namespace QtPrivate

// Returns a hash of the len bytes at p, mixed with seed (FNV-1a).
inline std::size_t qHashBits(const void *p, std::size_t len, std::size_t seed = 0) noexcept {
    const auto *bytes = static_cast<const unsigned char *>(p);
    std::uint64_t h = 0xcbf29ce484222325ULL ^ seed;
    for (std::size_t i = 0; i < len; ++i) {
        h ^= bytes[i];
        h *= 0x100000001b3ULL;
    }
    return QtPrivate::foldHash(h);
}

// Returns a hash of the values in [first, last), which depends on their order.
template <typename InputIterator>
std::size_t qHashRange(InputIterator first, InputIterator last, std::size_t seed = 0) {
    std::size_t h = seed;
    for (; first != last; ++first)
        h = QtPrivate::hashCombine(h, QtPrivate::hashOne(*first, 0));
    return h;
}

// Returns a hash of the values in [first, last) that does not depend on their order.
template <typename InputIterator>
std::size_t qHashRangeCommutative(InputIterator first, InputIterator last, std::size_t seed = 0) {
    std::size_t sum = 0;
    for (; first != last; ++first)
        sum += QtPrivate::hashOne(*first, 0);
    return QtPrivate::hashCombine(seed, sum);
}

// Returns a hash of args, in order, mixed with seed.
template <typename... Args> std::size_t qHashMulti(std::size_t seed, const Args &...args) {
    std::size_t h = seed;
    ((h = QtPrivate::hashCombine(h, QtPrivate::hashOne(args, 0))), ...);
    return h;
}

template <typename T1, typename T2> std::size_t qHash(const std::pair<T1, T2> &key, std::size_t seed) {
    return qHashMulti(seed, key.first, key.second);
}

/*!
    \class QHashSeed
    \since 6.2
    \brief The QHashSeed class represents a seed value for the hashing functions.

    A QHashSeed converts to and from \c{std::size_t}, so it can be passed
    wherever qHash() and the other hashing functions take a seed.
    globalSeed() is the seed of the process: random by default, or zero after
    setDeterministicGlobalSeed() or when the \c QT_HASH_SEED environment
    variable is set to \c 0 before the first call.

    \code
    const std::size_t h = qHash(QStringLiteral("key"), QHashSeed::globalSeed());
    \endcode

    \differences
    Nt's QHash, QMultiHash and QSet do not mix the global seed into their
    hashes, so their iteration order does not change between runs whatever
    globalSeed() returns. Only code that passes globalSeed() itself uses it.
    \enddifferences

    \sa QHash
*/
class QHashSeed {
public:
    /*!
        Constructs a seed with the value \a d.
    */
    constexpr QHashSeed(std::size_t d = 0) noexcept : data(d) {}
    /*!
        Returns the value of the seed.
    */
    constexpr operator std::size_t() const noexcept { return data; }

    static QHashSeed globalSeed() noexcept;
    static void setDeterministicGlobalSeed();
    static void resetRandomGlobalSeed();

private:
    std::size_t data;
};
