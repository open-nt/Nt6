// MIT License - see LICENSE
#include <QtCore/qhashfunctions.h>
#include <QtCore/qrandom.h>

#include <atomic>
#include <cstdlib>
#include <cstring>

namespace {

// The random seed, or 0 while none has been chosen; randomSeed() never returns 0.
std::atomic<std::size_t> &storedSeed() {
    static std::atomic<std::size_t> seed{0};
    return seed;
}

// The flag that says whether the seed is deterministic (zero).
std::atomic<bool> &deterministic() {
    static std::atomic<bool> flag{[] {
        const char *env = std::getenv("QT_HASH_SEED");
        return env != nullptr && std::strcmp(env, "0") == 0;
    }()};
    return flag;
}

std::size_t randomSeed() {
    std::size_t value = 0;
    do {
        value = static_cast<std::size_t>(QRandomGenerator::system()->generate64());
    } while (value == 0);
    return value;
}

} // namespace

/*!
    Returns the seed of the process: zero if setDeterministicGlobalSeed() was
    called or \c QT_HASH_SEED is \c 0, otherwise a random value that stays the
    same until resetRandomGlobalSeed().
*/
QHashSeed QHashSeed::globalSeed() noexcept {
    if (deterministic().load(std::memory_order_relaxed))
        return QHashSeed(0);
    std::size_t seed = storedSeed().load(std::memory_order_acquire);
    if (seed == 0) {
        std::size_t fresh = 0;
        try {
            fresh = randomSeed();
        } catch (...) {
            fresh = 1;
        }
        if (!storedSeed().compare_exchange_strong(seed, fresh, std::memory_order_acq_rel))
            return QHashSeed(seed);
        seed = fresh;
    }
    return QHashSeed(seed);
}

/*!
    Makes globalSeed() return zero from now on, so that hashes that use it are
    the same in every run. Meant for tests; call it before any hash is computed
    with the global seed.

    \sa resetRandomGlobalSeed()
*/
void QHashSeed::setDeterministicGlobalSeed() { deterministic().store(true, std::memory_order_relaxed); }

/*!
    Makes globalSeed() return a new random value from now on, also after
    setDeterministicGlobalSeed().

    \sa setDeterministicGlobalSeed()
*/
void QHashSeed::resetRandomGlobalSeed() {
    storedSeed().store(randomSeed(), std::memory_order_release);
    deterministic().store(false, std::memory_order_relaxed);
}
