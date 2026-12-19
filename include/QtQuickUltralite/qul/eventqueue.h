// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

#include <cstddef>

namespace Qul {

/*!
    What an EventQueue does with an event posted while it is full. Either way the discarded event is passed to
    EventQueue::onEventDiscarded().

    \value EventQueueOverrunPolicy_Discard The new event is discarded.
    \value EventQueueOverrunPolicy_OverwriteOldest The oldest event in the queue is discarded to make room for the
        new one.
*/
enum EventQueueOverrunPolicy {
    EventQueueOverrunPolicy_Discard,        // the new event is discarded
    EventQueueOverrunPolicy_OverwriteOldest // the oldest event in the queue is discarded
};

namespace Private {

// Interrupts and other threads may post events; the queue is guarded by the platform's critical section.
void enterCritical();
void leaveCritical();

// A queue that the engine empties at its next update. Every queue is on one list.
struct EventQueueBase {
    EventQueueBase();
    virtual ~EventQueueBase();
    EventQueueBase(const EventQueueBase &) = delete;
    EventQueueBase &operator=(const EventQueueBase &) = delete;

    // Delivers the queued events; the engine calls it.
    virtual void processEvents() = 0;
    // Asks the engine to update soon.
    static void requestUpdate(bool fromInterrupt);
    // Delivers the events of every queue.
    static void processAll();

private:
    EventQueueBase *m_next = nullptr;
    EventQueueBase *m_prev = nullptr;
};

} // namespace Private

/*!
    \class Qul::EventQueue
    \brief Passes events from C++, such as another thread or an interrupt handler, to QML.

    postEvent() queues an event, and at its next update the engine calls onEvent() with it in its own thread, where
    it may change properties. The queue holds up to \c queueSize events of type \c EventType_; \c overrunPolicy
    says which event is discarded when an event is posted while it is full. The queue is guarded by a critical
    section, so events may be posted from any thread or interrupt handler.

    \code
    struct ButtonEvents : Qul::EventQueue<int>
    {
        void onEvent(const int &button) override { pressedButton.setValue(button); }
        Qul::Property<int> pressedButton;
    };
    \endcode

    \differences
    onEventDiscarded() is called where the event was posted, which may be an interrupt handler, and not in the
    engine's thread. postEventFromInterrupt() does the same as postEvent().
    \enddifferences
*/
template <typename EventType_, EventQueueOverrunPolicy overrunPolicy = EventQueueOverrunPolicy_Discard,
          size_t queueSize = 5>
class EventQueue : public Private::EventQueueBase {
public:
    /*! The type of the events, the template parameter \c EventType_. */
    using EventType = EventType_;

    /*! Queues \a event, for the engine's thread to deliver, and asks the engine to update. */
    void postEvent(const EventType &event) { post(event, false); }
    /*! Queues \a event from an interrupt handler, as postEvent() does. */
    void postEventFromInterrupt(const EventType &event) { post(event, true); }

    /*!
        Returns \c true if an event was discarded because the queue was full, since clearOverrun(). The flag is
        set in the engine's thread, when it delivers the events after the overrun.
    */
    bool isOverrun() const { return m_overrun; }
    /*! Clears the flag that isOverrun() returns. */
    void clearOverrun() { m_overrun = false; }

protected:
    /*! Called in the engine's thread with each \a event, in the order they were posted. */
    virtual void onEvent(const EventType &event) = 0;
    /*!
        Called with an \a event that the queue discarded because it was full: the new event under
        EventQueueOverrunPolicy_Discard, or the oldest under EventQueueOverrunPolicy_OverwriteOldest. It is called
        where the event was posted, which may be an interrupt handler. An event that holds a resource frees it here.
        The default does nothing.
    */
    virtual void onEventDiscarded(const EventType &event) { QUL_UNUSED(event); }
    /*!
        Called in the engine's thread after the queue was full, once the events that it still held were delivered.
        The default does nothing.
    */
    virtual void onQueueOverrun() {}

    void processEvents() override {
        bool overrun = false;
        for (;;) {
            EventType event;
            Private::enterCritical();
            if (m_count == 0) {
                overrun = m_overrunPending;
                m_overrunPending = false;
                Private::leaveCritical();
                break;
            }
            event = m_events[m_head];
            m_head = (m_head + 1) % queueSize;
            --m_count;
            Private::leaveCritical();
            onEvent(event);
        }
        if (overrun) {
            m_overrun = true;
            onQueueOverrun();
        }
    }

private:
    void post(const EventType &event, bool fromInterrupt) {
        Private::enterCritical();
        if (m_count == queueSize) {
            m_overrunPending = true;
            if (overrunPolicy == EventQueueOverrunPolicy_Discard) {
                Private::leaveCritical();
                onEventDiscarded(event);
                Private::EventQueueBase::requestUpdate(fromInterrupt);
                return;
            }
            EventType oldest = m_events[m_head];
            m_events[m_head] = event;
            m_head = (m_head + 1) % queueSize;
            Private::leaveCritical();
            onEventDiscarded(oldest);
            Private::EventQueueBase::requestUpdate(fromInterrupt);
            return;
        }
        m_events[(m_head + m_count) % queueSize] = event;
        ++m_count;
        Private::leaveCritical();
        Private::EventQueueBase::requestUpdate(fromInterrupt);
    }

    EventType m_events[queueSize];
    size_t m_head = 0;
    size_t m_count = 0;
    bool m_overrunPending = false;
    bool m_overrun = false;
};

} // namespace Qul
