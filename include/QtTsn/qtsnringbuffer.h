// MIT License - see LICENSE
#pragma once

#include <QtCore/qglobal.h>

#include <atomic>
#include <cstddef>
#include <memory>
#include <utility>

/*!
    \class QTsnRingBuffer
    \brief The QTsnRingBuffer class passes values from one thread to another without locks or allocation.
    \since 6.3

    A QTsnRingBuffer is a fixed-size queue for exactly one producer thread and one consumer thread,
    such as the real-time thread of a TSN application and the thread of its event loop. push() and
    pop() never block, never allocate and never take a lock, so the real-time side can call them in
    every cycle. The capacity is rounded up to a power of two when the buffer is constructed, which is
    the only allocation it makes.

    \code
    QTsnRingBuffer<Sample> samples(256);      // made before the real-time thread starts

    // Real-time thread
    if (!samples.push(sample))
        ++dropped;                            // the GUI fell behind; never wait here

    // Event loop, for example from a QTimer
    Sample s;
    while (samples.pop(&s))
        plot(s);
    \endcode

    Calling push() from more than one thread, or pop() from more than one thread, is undefined. Use
    one buffer for each direction.

    \differences
    This class is part of Nt only; Qt has no lock-free queue.
    \enddifferences

    \sa QTsnStatistics
*/
template <typename T> class QTsnRingBuffer {
public:
    /*!
        Constructs a buffer that holds at least \a capacity values; the capacity is rounded up to a power of two.
    */
    explicit QTsnRingBuffer(qsizetype capacity) : m_mask(roundUp(capacity) - 1), m_data(new T[m_mask + 1]) {}

    QTsnRingBuffer(const QTsnRingBuffer &) = delete;
    QTsnRingBuffer &operator=(const QTsnRingBuffer &) = delete;

    /*!
        Appends \a value and returns \c true, or returns \c false and leaves the buffer unchanged when it is full.
        Only the producer thread may call this function.
    */
    bool push(const T &value) {
        const std::size_t head = m_head.load(std::memory_order_relaxed);
        if (head - m_tail.load(std::memory_order_acquire) > m_mask)
            return false;
        m_data[head & m_mask] = value;
        m_head.store(head + 1, std::memory_order_release);
        return true;
    }

    /*!
        \overload
        Moves \a value into the buffer.
    */
    bool push(T &&value) {
        const std::size_t head = m_head.load(std::memory_order_relaxed);
        if (head - m_tail.load(std::memory_order_acquire) > m_mask)
            return false;
        m_data[head & m_mask] = std::move(value);
        m_head.store(head + 1, std::memory_order_release);
        return true;
    }

    /*!
        Moves the oldest value into \a value and returns \c true, or returns \c false when the buffer is empty.
        Only the consumer thread may call this function.
    */
    bool pop(T *value) {
        const std::size_t tail = m_tail.load(std::memory_order_relaxed);
        if (tail == m_head.load(std::memory_order_acquire))
            return false;
        *value = std::move(m_data[tail & m_mask]);
        m_tail.store(tail + 1, std::memory_order_release);
        return true;
    }

    /*!
        Returns the number of values in the buffer. From any thread but the two that use it, the number may
        already be out of date when it is returned.
    */
    qsizetype size() const {
        return static_cast<qsizetype>(m_head.load(std::memory_order_acquire) - m_tail.load(std::memory_order_acquire));
    }

    /*!
        Returns \c true if the buffer holds no values.
    */
    bool isEmpty() const { return size() == 0; }

    /*!
        Returns the number of values the buffer can hold.
    */
    qsizetype capacity() const { return static_cast<qsizetype>(m_mask + 1); }

private:
    static std::size_t roundUp(qsizetype capacity) {
        std::size_t n = 1;
        while (n < static_cast<std::size_t>(qMax<qsizetype>(capacity, 1)))
            n <<= 1;
        return n;
    }

    const std::size_t m_mask;
    std::unique_ptr<T[]> m_data;
    alignas(64) std::atomic<std::size_t> m_head{0};
    alignas(64) std::atomic<std::size_t> m_tail{0};
};
