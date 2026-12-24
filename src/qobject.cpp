// MIT License - see LICENSE

/*!
    \page signals-and-slots.html
    \title Signals and Slots
    \ingroup start
    \brief How Nt objects notify each other without knowing about each other.

    Objects often need to react to each other: a label shows a new value, a timer starts work, a
    network reply hands over its data. In Nt, as in Qt, the object where something happens emits a
    \e signal, and every function connected to that signal, a \e slot, is called. The sender does
    not know who is listening, so classes stay independent and can be reused and tested alone.

    This page builds up the pattern step by step with the \c signals example in
    the \l{Nt Examples}{examples repository}, which checks each step when it runs. Build it on its own against an
    installed Nt:

    \code
    cmake -S signals -B build-signals
    cmake --build build-signals
    build-signals/signals
    \endcode

    \section1 Declaring Signals and Slots

    A class with signals derives from QObject, starts with \c Q_OBJECT, and lists its signals in a
    \c signals: section. Signals are only declared; \c ntmoc writes their bodies. Slots are
    ordinary member functions:

    \code
    // A class with signals and slots derives from QObject and starts with Q_OBJECT. ntmoc reads the
    // header and writes the code behind the signals; nt_enable_automoc() in CMake runs it.
    class Thermostat : public QObject {
        Q_OBJECT
    public:
        explicit Thermostat(QObject *parent = nullptr) : QObject(parent) {}

        double temperature() const { return m_temperature; }

    public slots:
        // A slot is an ordinary member function. Putting it under "slots" also lets it be connected
        // by name with SLOT() and called with QMetaObject::invokeMethod().
        void setTemperature(double celsius) {
            if (celsius == m_temperature)
                return; // emit only on a real change, so connected objects cannot loop forever
            m_temperature = celsius;
            emit temperatureChanged(celsius);
            if (celsius > 30.0)
                emit overheated();
        }

    signals:
        // Signals are declared, never defined: ntmoc writes their bodies.
        void temperatureChanged(double celsius);
        void overheated();

    private:
        double m_temperature = 20.0;
    };
    \endcode

    \c emit is an empty word that marks the call as a signal for the reader. Emit a signal only
    when something really changed, as setTemperature() does: when two objects are connected to
    each other, this is what stops them from updating each other forever.

    The receiving class is a QObject too, so that Nt can remove its connections when it is
    destroyed:

    \code
    class Display : public QObject {
        Q_OBJECT
    public:
        QString text;

    public slots:
        void show(double celsius) { text = QString::number(celsius) + " C"; }
    };
    \endcode

    \section2 Building with ntmoc

    \c ntmoc must process every header that declares a \c Q_OBJECT class. With CMake, list the
    header among the sources of the target and call \c nt_enable_automoc(), as for
    \c CMAKE_AUTOMOC with Qt:

    \code
    find_package(Nt6 6 REQUIRED)
    add_executable(signals main.cpp thermostat.h)
    target_link_libraries(signals PRIVATE Nt6::Core)
    nt_enable_automoc(signals)
    \endcode

    If the linker reports an undefined reference to a signal, or to \c staticMetaObject, the class
    was not processed: check that the header is listed and that it has \c Q_OBJECT.

    \section1 Connecting a Signal to a Slot

    QObject::connect() takes the sender, a pointer to the signal, the receiver and a pointer to the
    slot. The compiler checks that the slot can take the signal's arguments:

    \code
    Thermostat thermostat;
    Display display;
    // Sender, &Class::signal, receiver, &Class::slot.
    QObject::connect(&thermostat, &Thermostat::temperatureChanged, &display, &Display::show);
    thermostat.setTemperature(21.5);
    // display.text is now "21.5 C": the slot ran inside setTemperature().
    \endcode

    By default the slot runs at once, inside the \c emit, before setTemperature() returns. A
    signal can be connected to many slots, which run in the order they were connected, and a slot
    can be connected to many signals.

    \section2 Lambdas and Other Functions

    Any callable can be a slot: a lambda, a free function or a member of a class that is not a
    QObject. Pass a context object before the lambda: the connection lives only as long as the
    context, and with threads, the lambda runs in the context's thread:

    \code
    int alarms = 0;
    // A lambda needs no receiver. Give it a context object anyway (here &display) when it uses
    // something that can be destroyed: the connection is removed together with the context.
    QObject::connect(&thermostat, &Thermostat::overheated, &display, [&alarms] { ++alarms; });
    thermostat.setTemperature(35.0);
    \endcode

    \warning A lambda that captures \c this, or a reference to a local variable, must not outlive
    what it captures. Connecting it with \c this, or the object it uses, as the context object
    removes the connection in time.

    \section2 Arguments

    A slot may take fewer arguments than the signal; the trailing ones are dropped. The types must
    match or convert implicitly:

    \code
    // A slot may ignore the trailing arguments of the signal.
    int changes = 0;
    QObject::connect(&thermostat, &Thermostat::temperatureChanged, [&changes] { ++changes; });
    \endcode

    When a signal is overloaded, name the overload with \c qOverload, for example
    \c{qOverload<int>(&QSpinBox::valueChanged)}.

    \section1 Lifetime and Disconnecting

    When the sender or the receiver is destroyed, its connections are removed, so a slot is never
    called on a deleted object:

    \code
    {
        auto window = std::make_unique<Display>();
        QObject::connect(&thermostat, &Thermostat::temperatureChanged, window.get(), &Display::show);
    } // the Display is destroyed here, and so is its connection
    thermostat.setTemperature(19.0); // safe: nothing calls into the destroyed object
    \endcode

    To stop listening earlier, keep the QMetaObject::Connection that connect() returns, or
    disconnect by sender, signal and receiver:

    \code
    const QMetaObject::Connection logging =
        QObject::connect(&thermostat, &Thermostat::temperatureChanged, [](double c) { std::printf("%.1f\n", c); });
    QObject::disconnect(logging); // remove just this connection
    // ...or every connection from a signal to one receiver:
    QObject::disconnect(&thermostat, &Thermostat::temperatureChanged, &display, nullptr);
    \endcode

    Inside a slot, sender() returns the object that emitted the signal. Do not delete the sender
    from its own signal; call \c deleteLater() on it instead, which deletes it once control
    returns to the event loop.

    \section1 Connection Flags

    Two flags change how often a slot runs. Combine them with a connection type with \c{|} and a
    cast to \c Qt::ConnectionType:

    \code
    // Called once, then disconnected automatically.
    int firstReading = 0;
    QObject::connect(
        &thermostat, &Thermostat::temperatureChanged, &display, [&firstReading] { ++firstReading; },
        Qt::SingleShotConnection);
    // Not connected twice, however often this line runs.
    QObject::connect(&thermostat, &Thermostat::temperatureChanged, &display, &Display::show, Qt::UniqueConnection);
    QObject::connect(&thermostat, &Thermostat::temperatureChanged, &display, &Display::show, Qt::UniqueConnection);
    \endcode

    \c Qt::UniqueConnection recognizes member function slots and slots named with \c SLOT();
    every lambda is a new slot.

    \section1 Queued Connections and the Event Loop

    A queued connection copies the arguments and calls the slot later, from the event loop of the
    receiver's thread. Connections between threads are queued automatically. Nothing is delivered
    until the event loop runs, which QCoreApplication::exec() does:

    \code
    // A queued connection runs the slot later, from the event loop, as connections to objects in
    // other threads do. Nothing happens until the loop runs.
    double queued = 0;
    QObject::connect(
        &thermostat, &Thermostat::temperatureChanged, &display, [&queued](double c) { queued = c; },
        Qt::QueuedConnection);
    thermostat.setTemperature(22.0);
    // queued is still 0 here.
    QTimer::singleShot(0, &app, &QCoreApplication::quit);
    app.exec(); // the slot runs now: queued becomes 22
    \endcode

    The arguments of a queued signal must be copyable types that the meta-type system knows:
    built-in types, Nt's value classes, and your own types registered with
    \c Q_DECLARE_METATYPE().

    \section1 Common Mistakes

    \list
        \li \b{Nothing happens.} The connection failed or was never made. connect() returns a
             QMetaObject::Connection that converts to \c false when it failed, and string-based
             connections print a warning.
        \li \b{A queued slot, a timer or a reply never fires.} No event loop is running. Call
             QCoreApplication::exec(), or use a QEventLoop while waiting.
        \li \b{A crash in a lambda.} It used an object that was destroyed. Pass that object as the
             context of the connection.
        \li \b{A slot is called twice.} The same connection was made twice, for example each time
             a dialog opens. Connect once, disconnect first, or use \c Qt::UniqueConnection.
        \li \b{Endless updates.} Two objects set each other's values. Emit only when the value
             changes.
        \li \b{A signal emitted in a constructor is lost.} Nobody could connect to the object yet.
    \endlist

    \section1 Delivery

    \table
    \header
        \li Connection type
        \li Behaviour
    \row
        \li \c Qt::DirectConnection
        \li The slot runs immediately, inside the emit.
    \row
        \li \c Qt::QueuedConnection
        \li The arguments are copied and the slot runs from the event loop.
    \row
        \li \c Qt::BlockingQueuedConnection
        \li Like \c Qt::QueuedConnection, but the emitting thread waits until the slot has run.
    \row
        \li \c Qt::AutoConnection
        \li The default. Direct if the receiver lives in the emitting thread, queued otherwise.
    \endtable

    \section1 Threads

    Every object lives in a thread: the one that created it, or the one it was moved to with
    \c{QObject::moveToThread()}. That thread's event loop runs the object's timers and
    delivers its posted events and queued signals. \c Qt::AutoConnection compares the
    receiver's thread with the emitting thread each time the signal is emitted, so a signal
    emitted in a worker thread reaches a slot of an object in the main thread through the
    main thread's event loop:

    \code
    auto *worker = new Worker;
    worker->moveToThread(&thread);
    QObject::connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    QObject::connect(this, &Controller::start, worker, &Worker::run);   // queued
    QObject::connect(worker, &Worker::result, this, &Controller::show); // queued
    thread.start();
    \endcode

    Connecting, disconnecting and emitting are safe from any thread. An object must be
    deleted from its own thread, or while its thread is not running events for it; use
    \c deleteLater() to delete an object in another thread.

    \section1 String-based Connections

    The \c SIGNAL() and \c SLOT() macros name a signal or slot by its
    signature, which lets you connect to members that you only know at run
    time. The class must have gone through \c ntmoc, which records its signals
    and slots:

    \code
    QObject::connect(&counter, SIGNAL(valueChanged(int)), &display, SLOT(show(int)));
    \endcode

    A connection that names a member that does not exist, or one whose
    arguments do not match, prints a warning and is not made. Signals that
    a class declares with a body of its own, and classes that \c ntmoc has not
    processed, can only be connected with the pointer-to-member syntax.

    \sa QTimer, QThread
*/
#include <QtCore/qobject.h>

#include "dispatcher.h"
#include "qabstracteventdispatcher_p.h"
#include "ntnormalize_p.h"
#include "qobject_p.h"
#include "threaddata_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdebug.h>
#include <QtCore/qregularexpression.h>

#include <algorithm>

/*!
    \class QMetaObject::Connection
    \brief The Connection class represents a handle to a signal-slot connection.

    A Connection is returned by QObject::connect() and can be passed to
    QObject::disconnect() to remove the connection. It does not keep the
    connection alive, and may be copied freely.

    \differences
    A Connection is only a weak handle; it has no \c operator==().
    \enddifferences

    \sa QObject::connect(), QObject::disconnect()
*/

/*!
    \class QObject
    \brief The QObject class is the base class of all Nt objects that use signals and slots.

    QObject provides the object tree (parent and children), signals and slots
    connected with connect(), per-object timers and event delivery. Deleting a
    parent deletes its children, and destroying an object removes every
    connection involving it.

    Classes that declare signals must contain the \c Q_OBJECT macro; the
    \c ntmoc tool generates their bodies. See \l{Signals and Slots} for an
    overview.

    The \c Q_OBJECT macro also declares \c{static QString tr(const char *sourceText,
    const char *disambiguation = nullptr, int n = -1)}, which returns the translation of
    \a sourceText from the translators installed with
    QCoreApplication::installTranslator(), using the class name as the context.

    \code
    QObject parent;
    auto *child = new QObject(&parent);
    child->setObjectName("worker");
    Q_ASSERT(parent.findChild<QObject *>("worker") == child);
    \endcode

    \differences
    \c Qt::UniqueConnection does not detect duplicate functor slots. A queued
    invocation that has not run yet is discarded if its connection is
    disconnected, where Qt still runs it. A \c Qt::BlockingQueuedConnection to
    a receiver in the emitting thread calls the slot directly, where Qt
    reports a deadlock. QObject does not warn when an object is deleted from
    a thread other than its own. Connection lists are guarded by one
    process-wide lock, which is held while arguments are copied for queued
    delivery but never while a slot or a functor runs. Signal bodies are generated by
    \c ntmoc and emit through emitSignal(). \c qobject_cast() is a wrapper
    around \c dynamic_cast.
    The meta-object of a class exists only if \c ntmoc processed the class;
    metaObject() of any other class returns that of its nearest registered
    base class, which is \c QObject::staticMetaObject at the least. There
    is no \c qt_metacast(), and no bindable properties. When the receiver
    or context object of a connection is destroyed, disconnectNotify() of the
    sender is called in the thread that destroys it, without a lock held; a
    sender that is destroyed at the same time in another thread is skipped.
    It is not called when the sender is destroyed. isQuickItemType() always
    returns \c false. \c property() and
    \c setProperty() cover the static properties that \c Q_PROPERTY()
    declares and dynamic properties, and send a QDynamicPropertyChangeEvent
    when a dynamic property changes; they are not thread-safe, so call them
    from the thread that the object lives in.
    \enddifferences

    \sa QPointer, QTimer, QCoreApplication, QThread, {Signals and Slots}
*/

namespace {

// One lock for every connection list, guard and `alive` flag. It is a leaf lock: nothing that
// runs user code (slots, functor destructors) may run while it is held. Leaked so that objects
// with static storage can still use it during exit.
std::mutex &signalSlotLock() {
    static std::mutex *m = new std::mutex;
    return *m;
}

} // namespace

namespace QtPrivate {
bool objectNameMatches(const QObject *o, const QRegularExpression &re) { return re.match(o->objectName()).hasMatch(); }

ObjectData &Access::d(const QObject *o) { return *o->d_ptr; }

std::shared_ptr<PointerData> Access::guard(const QObject *o) {
    std::lock_guard<std::mutex> lk(signalSlotLock());
    auto &d = *o->d_ptr;
    if (!d.guard) {
        d.guard = std::make_shared<PointerData>();
        d.guard->obj = const_cast<QObject *>(o);
    }
    return d.guard;
}

QMetaMethod Access::signalMethod(const QObject *sender, const SignalId &id) {
    return QMetaMethod::fromSignalImpl(sender->metaObject(), id);
}

void Access::connectNotify(QObject *sender, const SignalId &id) { sender->connectNotify(signalMethod(sender, id)); }

void Access::disconnectNotify(QObject *sender, const SignalId &id) {
    sender->disconnectNotify(signalMethod(sender, id));
}
} // namespace QtPrivate

namespace {

using QtPrivate::Access;
using QtPrivate::ConnectionData;
using ConnPtr = std::shared_ptr<ConnectionData>;

thread_local QObject *g_sender = nullptr;
thread_local const QtPrivate::SignalId *g_signal = nullptr;

struct SenderScope {
    QObject *prev;
    const QtPrivate::SignalId *prevSignal;
    SenderScope(QObject *s, const QtPrivate::SignalId *id) : prev(g_sender), prevSignal(g_signal) {
        g_sender = s;
        g_signal = id;
    }
    ~SenderScope() {
        g_sender = prev;
        g_signal = prevSignal;
    }
    Q_DISABLE_COPY(SenderScope)
};

// The caller holds the signal-slot lock. `dead` keeps the connection, and with it the functor,
// alive so that it is destroyed after the lock is released.
void unlinkConn(const ConnPtr &c, std::vector<ConnPtr> &dead) {
    if (!c->alive.exchange(false))
        return;
    if (c->sender)
        Access::d(c->sender).outgoing.remove(c.get(), &ConnectionData::senderIndex);
    if (c->receiver)
        Access::d(c->receiver).incoming.remove(c.get(), &ConnectionData::receiverIndex);
    dead.push_back(c);
}

// Removes `child` from its parent's children, where it is once. Children usually go last to first (a QObject
// parent being destroyed) or first to last (a QQuickItem parent), so look at the last one before searching from the
// front; destroying a parent with many children then stays linear.
void removeChild(QObjectList &siblings, QObject *child) {
    if (!siblings.isEmpty() && siblings.at(siblings.size() - 1) == child) {
        siblings.removeAt(siblings.size() - 1);
        return;
    }
    const qsizetype index = siblings.indexOf(child);
    if (index >= 0)
        siblings.removeAt(index);
}

// Tells the senders of connections removed by a disconnect call; runs after the lock is released.
void notifyDisconnected(const std::vector<ConnPtr> &dead) {
    for (const ConnPtr &c : dead)
        if (c->sender)
            Access::disconnectNotify(c->sender, c->signal);
}

} // namespace

namespace QtPrivate {
void setConnectionMethod(const std::shared_ptr<ConnectionData> &c, const std::string &method) {
    std::lock_guard<std::mutex> lk(signalSlotLock());
    c->method = method;
}

void finishSingleShot(const std::shared_ptr<ConnectionData> &c) {
    std::vector<ConnPtr> dead; // released after the lock
    {
        std::lock_guard<std::mutex> lk(signalSlotLock());
        unlinkConn(c, dead);
    }
    notifyDisconnected(dead);
}

// Removes the connections from `sender` that match; a null argument matches every connection.
bool disconnectConnections(const QObject *sender, const SignalId *id, const QObject *receiver,
                           const std::string *method, bool onlyOne) {
    if (!sender)
        return false;
    bool any = false;
    std::vector<ConnPtr> dead;
    {
        std::lock_guard<std::mutex> lk(signalSlotLock());
        const auto out = Access::d(sender).outgoing.entries;
        for (const ConnPtr &c : out) {
            if (!c)
                continue;
            if (id && !(c->signal == *id))
                continue;
            if (receiver && c->receiver != receiver)
                continue;
            if (method && c->method != *method)
                continue;
            if (!c->alive)
                continue;
            unlinkConn(c, dead);
            any = true;
            if (onlyOne)
                break;
        }
    }
    notifyDisconnected(dead);
    return any;
}

int Access::connectionCount(const QObject *sender, const SignalId *id) {
    std::lock_guard<std::mutex> lk(signalSlotLock());
    int n = 0;
    for (const ConnPtr &c : d(sender).outgoing.entries)
        if (c && c->alive && (!id || c->signal == *id))
            ++n;
    return n;
}
} // namespace QtPrivate

/*!
    Returns \c true if the connection is still valid; otherwise returns
    \c false. A connection becomes invalid when it is disconnected or when
    its sender or receiver is destroyed.
*/
QMetaObject::Connection::operator RestrictedBool() const noexcept {
    auto p = d.lock();
    return p && p->alive ? &Connection::d : nullptr;
}

namespace QtPrivate {

void BlockingLatch::release() {
    {
        std::lock_guard<std::mutex> lk(m_);
        done_ = true;
    }
    cv_.notify_all();
}

void BlockingLatch::wait() {
    std::unique_lock<std::mutex> lk(m_);
    cv_.wait(lk, [this] { return done_; });
}

} // namespace QtPrivate

QMetaCallEvent::~QMetaCallEvent() {
    if (m_latch)
        m_latch->release();
}

void QMetaCallEvent::place() {
    if (m_function) {
        m_function();
    } else if (m_conn->alive) {
        SenderScope scope(m_conn->sender, &m_conn->signal);
        m_conn->invoke(m_args.argv.data());
        if (m_conn->singleShot)
            QtPrivate::finishSingleShot(m_conn);
    }
    if (m_latch)
        m_latch->release();
}

/*!
    Constructs an object with the given \a parent. The parent takes ownership
    and deletes the object when it is destroyed.

    \sa setParent()
*/
QObject::QObject(QObject *parent) : d_ptr(new QtPrivate::ObjectData) {
    QtPrivate::initObjectThread(this);
    if (parent && QtPrivate::objectThreadData(parent) != QtPrivate::objectThreadData(this)) {
        qWarning("QObject: Cannot create children for a parent that is in a different thread.");
        parent = nullptr;
    }
    setParent(parent);
}

/*!
    Filters the events for \a watched, an object that this one is installed on as an event filter. Return \c true to
    stop \a event, so that \a watched does not get it, or \c false to let it go on. The default implementation returns
    \c false.

    \code
    bool KeyLogger::eventFilter(QObject *watched, QEvent *event) {
        if (event->type() == QEvent::KeyPress)
            qDebug() << "key for" << watched;
        return false;
    }
    \endcode

    \sa installEventFilter()
*/
bool QObject::eventFilter(QObject *watched, QEvent *event) {
    (void)watched;
    (void)event;
    return false;
}

/*!
    Installs \a filterObj as an event filter of this object: its eventFilter() sees the events of this object before
    this object does. A filter installed on the application sees the events of all objects. The filter installed last
    runs first; installing a filter again moves it to the front. A deleted filter is removed.

    \sa removeEventFilter(), eventFilter()
*/
void QObject::installEventFilter(QObject *filterObj) {
    if (!filterObj)
        return;
    removeEventFilter(filterObj);
    d_ptr->eventFilters.emplace_back(filterObj);
}

/*!
    Removes \a obj from the event filters of this object.

    \sa installEventFilter()
*/
void QObject::removeEventFilter(QObject *obj) {
    auto &filters = d_ptr->eventFilters;
    filters.erase(std::remove_if(filters.begin(), filters.end(),
                                 [obj](const QPointer<QObject> &f) { return f.isNull() || f.data() == obj; }),
                  filters.end());
}

/*!
    Destroys the object, emitting destroyed() first. Every connection to or
    from the object is removed, its timers are stopped, its pending posted
    events are discarded, and its children are deleted.
*/
QObject::~QObject() {
    d_ptr->deleting = true;
    destroyed(this);

    auto &d = *d_ptr;
    std::vector<ConnPtr> dead;
    std::vector<std::pair<std::shared_ptr<QtPrivate::PointerData>, ConnPtr>> lostReceivers;
    {
        std::lock_guard<std::mutex> lk(signalSlotLock());
        if (d.guard)
            d.guard->obj = nullptr;
        const auto out = d.outgoing.entries;
        for (const ConnPtr &c : out)
            if (c)
                unlinkConn(c, dead);
        const auto in = d.incoming.entries;
        for (const ConnPtr &c : in) {
            if (!c)
                continue;
            const bool removed = c->alive;
            unlinkConn(c, dead);
            // A sender that outlives this object is told that its signal lost a receiver. Its guard is taken
            // now, under the lock, so that a sender destroyed in the meantime in another thread is skipped.
            if (removed && c->sender && c->sender != this) {
                auto &sd = Access::d(c->sender);
                if (!sd.guard) {
                    sd.guard = std::make_shared<QtPrivate::PointerData>();
                    sd.guard->obj = c->sender;
                }
                lostReceivers.push_back({sd.guard, c});
            }
        }
    }
    // Qt calls disconnectNotify() for these connections as well. isSignalConnected() already reports the new
    // state, because the connections are unlinked. The call is made in the thread that destroys the receiver.
    for (const auto &lost : lostReceivers) {
        if (QObject *sender = lost.first->obj.load())
            Access::disconnectNotify(sender, lost.second->signal);
    }
    lostReceivers.clear();
    dead.clear();

    QtPrivate::ThreadData *ownTd = QtPrivate::objectThreadData(this);
    QtPrivate::killTimers(ownTd, this);
    ownTd->dispatcher.removePosted(this, 0);

    // Each child detaches itself from d.children in its own destructor.
    while (!d.children.empty())
        delete d.children.back();

    if (d.parent) {
        removeChild(Access::d(d.parent).children, this);
        if (!Access::d(d.parent).deleting) {
            QChildEvent e(QEvent::ChildRemoved, this);
            QCoreApplication::sendEvent(d.parent, &e);
        }
    }
    QtPrivate::releaseObjectThread(this);
}

/*!
    Returns the parent object, or \c nullptr if the object has none.

    \sa setParent(), children()
*/
QObject *QObject::parent() const { return d_ptr->parent; }

/*!
    Returns the list of child objects, in the order they were added.

    \sa parent(), findChildren()
*/
const QObjectList &QObject::children() const { return d_ptr->children; }

/*!
    Returns the object's name, which is empty by default.

    \sa setObjectName()
*/
QString QObject::objectName() const { return d_ptr->objectName; }

/*!
    Sets the object's name to \a name.

    \sa objectName(), findChild()
*/
void QObject::setObjectName(const QString &name) {
    if (d_ptr->objectName == name)
        return;
    d_ptr->objectName = name;
    objectNameChanged(name);
}

/*!
    Makes \a parent the parent of this object, removing it from its previous
    parent. A \c nullptr \a parent makes it a top-level object. Does nothing
    if \a parent is this object or one of its descendants.

    The previous parent receives a \c ChildRemoved event and the new one a
    \c ChildAdded event; see childEvent().

    \sa parent(), children()
*/
void QObject::setParent(QObject *parent) {
    auto &d = *d_ptr;
    if (d.parent == parent)
        return;
    for (QObject *a = parent; a; a = Access::d(a).parent) {
        if (a == this)
            return;
    }
    if (parent && QtPrivate::objectThreadData(parent) != QtPrivate::objectThreadData(this)) {
        qWarning("QObject::setParent: Cannot set parent, new parent is in a different thread");
        return;
    }
    if (QObject *old = d.parent) {
        removeChild(Access::d(old).children, this);
        d.parent = nullptr;
        if (!Access::d(old).deleting) {
            QChildEvent e(QEvent::ChildRemoved, this);
            QCoreApplication::sendEvent(old, &e);
        }
    }
    d.parent = parent;
    if (parent) {
        Access::d(parent).children.push_back(this);
        QChildEvent e(QEvent::ChildAdded, this);
        QCoreApplication::sendEvent(parent, &e);
    }
}

/*!
    Returns \c true if signals emitted by this object are blocked; otherwise
    returns \c false. Signals are not blocked by default.

    \sa blockSignals()
*/
bool QObject::signalsBlocked() const noexcept { return d_ptr->blocked; }

/*!
    If \a block is \c true, signals emitted by this object are blocked and no
    connected slot is called. If \a block is \c false, blocking is lifted.
    Returns the previous value of signalsBlocked().

    \note Unlike in Qt, destroyed() is also suppressed while signals are
    blocked.

    \sa signalsBlocked(), QSignalBlocker
*/
bool QObject::blockSignals(bool block) noexcept {
    const bool previous = d_ptr->blocked;
    d_ptr->blocked = block;
    return previous;
}

/*!
    Starts a timer that fires every \a intervalMs milliseconds and returns
    its identifier, or 0 if \a intervalMs is negative. The object receives a
    QTimerEvent in timerEvent() each time the timer fires, until killTimer()
    is called or the object is destroyed. An interval of 0 fires whenever the
    event loop is idle.

    \sa killTimer(), timerEvent(), QTimer
*/
int QObject::startTimer(int intervalMs) {
    if (intervalMs < 0)
        return 0;
    return startTimer(std::chrono::milliseconds(intervalMs));
}

/*!
    \overload
    Starts a timer that fires every \a interval and returns its identifier,
    or 0 if \a interval is negative.
*/
int QObject::startTimer(std::chrono::milliseconds interval) {
    if (interval.count() < 0)
        return 0;
    auto *td = QtPrivate::objectThreadData(this);
    if (td != QtPrivate::ThreadData::current()) {
        qWarning("QObject::startTimer: Timers cannot be started from another thread");
        return 0;
    }
    return QtPrivate::startTimer(td, this, interval);
}

/*!
    Stops the timer with the identifier \a id, as returned by startTimer().

    \sa startTimer()
*/
void QObject::killTimer(int id) {
    auto *td = QtPrivate::objectThreadData(this);
    if (td != QtPrivate::ThreadData::current()) {
        qWarning("QObject::killTimer: Timers cannot be stopped from another thread");
        return;
    }
    QtPrivate::killTimer(td, id);
}

/*!
    Returns the object that emitted the signal that is currently invoking a
    slot, or \c nullptr when no slot is being invoked from a signal.

    The value is meaningful only while a slot runs because of a signal, and
    is tracked per thread.
*/
QObject *QObject::sender() const { return g_sender; }

/*!
    Schedules this object for deletion. The object is deleted when control
    returns to the event loop, so it is safe to call from a slot connected
    to one of its own signals.

    \sa QCoreApplication::postEvent()
*/
void QObject::deleteLater() { QCoreApplication::postEvent(this, new QEvent(QEvent::DeferredDelete)); }

/*!
    Receives \a event, an event sent to the object, and returns \c true if
    it was recognised and handled; otherwise returns \c false.

    The base implementation dispatches \c QEvent::Timer events to
    timerEvent(), child events to childEvent(), runs queued slot invocations,
    and passes events of type \c QEvent::User and above to customEvent().

    \sa timerEvent(), childEvent(), customEvent()
*/
bool QObject::event(QEvent *e) {
    switch (e->type()) {
    case QEvent::Timer:
        timerEvent(static_cast<QTimerEvent *>(e));
        return true;
    case QEvent::ChildAdded:
    case QEvent::ChildPolished:
    case QEvent::ChildRemoved:
        childEvent(static_cast<QChildEvent *>(e));
        return true;
    case QEvent::MetaCall:
        static_cast<QMetaCallEvent *>(e)->place();
        return true;
    default:
        if (e->type() >= QEvent::User) {
            customEvent(e);
            return true;
        }
        return false;
    }
}

/*!
    Called when a timer started with startTimer() fires. \a event identifies
    the timer through QTimerEvent::timerId(). The base implementation does
    nothing; reimplement it to handle timers.

    \sa startTimer(), event()
*/
void QObject::timerEvent(QTimerEvent *) {}

/*!
    Called for events of type \c QEvent::User and above that are sent to the
    object. The base implementation does nothing; reimplement it to handle
    custom events delivered as \a event.

    \sa event(), QEvent::registerEventType()
*/
void QObject::customEvent(QEvent *) {}

/*!
    Called when a child is added to or removed from this object, with the
    details in \a event. A \c ChildAdded event arrives while the child is
    still being constructed, and a \c ChildRemoved event for a destroyed
    child while it is being destroyed, so use only the QObject part of
    QChildEvent::child() then. The base implementation does nothing.

    \sa setParent(), event()
*/
void QObject::childEvent(QChildEvent *event) { (void)event; }

/*!
    Called when something connects to \a signal of this object, after the
    connection was made, in the thread that connected. Reimplement it to
    start costly work only once somebody listens. The base implementation
    does nothing.

    \a signal is invalid for a signal of a class that \c ntmoc did not
    process.

    \sa disconnectNotify(), isSignalConnected()
*/
void QObject::connectNotify(const QMetaMethod &signal) { (void)signal; }

/*!
    Called when a connection from \a signal of this object is removed by a
    disconnect call or after a \c Qt::SingleShotConnection was used, in the
    thread that removed it. It is also called when the receiver (or the context
    object) of a connection is destroyed, in the thread that destroys it, and
    isSignalConnected() then already reports the new state. It is not called
    when the sender itself is destroyed. The base implementation does
    nothing.

    \sa connectNotify()
*/
void QObject::disconnectNotify(const QMetaMethod &signal) { (void)signal; }

/*!
    Returns the method index of the signal that invoked the slot that is
    running, as QMetaMethod::methodIndex() gives it, or -1 when no slot is
    being invoked from a signal or \c ntmoc did not see the signal.

    \sa sender()
*/
int QObject::senderSignalIndex() const {
    if (!g_sender || !g_signal)
        return -1;
    const QMetaMethod m = Access::signalMethod(g_sender, *g_signal);
    return m.isValid() ? m.methodIndex() : -1;
}

/*!
    Returns the number of connections from \a signal of this object, named
    with the \c SIGNAL() macro, or 0 if the object has no such signal.

    \code
    if (receivers(SIGNAL(valueChanged(int))) > 0)
        computeExpensiveValue();
    \endcode

    \sa isSignalConnected()
*/
int QObject::receivers(const char *signal) const {
    if (!signal || signal[0] != '2')
        return 0;
    const QMetaObject *mo = metaObject();
    const int index = mo->indexOfSignal(NtMeta::normalizeSignature(signal + 1).c_str());
    if (index < 0)
        return 0;
    const QMetaMethod m = mo->method(index);
    if (!m.data().signalId)
        return 0;
    const QtPrivate::SignalId id = m.data().signalId();
    return Access::connectionCount(this, &id);
}

/*!
    Returns \c true if at least one connection from \a signal of this object
    exists; otherwise returns \c false.

    \code
    static const QMetaMethod changed = QMetaMethod::fromSignal(&Sensor::valueChanged);
    if (isSignalConnected(changed))
        emit valueChanged(read());
    \endcode

    \sa receivers(), connectNotify()
*/
bool QObject::isSignalConnected(const QMetaMethod &signal) const {
    if (!signal.isValid() || signal.methodType() != QMetaMethod::Signal || !signal.data().signalId)
        return false;
    const QtPrivate::SignalId id = signal.data().signalId();
    return Access::connectionCount(this, &id) > 0;
}

/*!
    Returns \c true if the object is a widget (it inherits QWidget);
    otherwise returns \c false.

    \sa isWindowType()
*/
bool QObject::isWidgetType() const { return inherits("QWidget"); }

/*!
    Returns \c true if the object is a window (it inherits QWindow);
    otherwise returns \c false.

    \sa isWidgetType()
*/
bool QObject::isWindowType() const { return inherits("QWindow"); }

/*!
    Returns \c true if the object is a Qt Quick item; Nt has no Qt Quick, so
    this always returns \c false.
*/
bool QObject::isQuickItemType() const { return false; }

namespace {
QByteArray describe(const QObject *o) {
    return QByteArray(o->metaObject()->className()) + "::" + o->objectName().toUtf8();
}

void dumpTree(const QObject *o, int depth) {
    qDebug("%s%s", QByteArray(depth * 4, ' ').constData(), describe(o).constData());
    for (const QObject *child : o->children())
        dumpTree(child, depth + 1);
}

QByteArray signalName(const QObject *sender, const QtPrivate::SignalId &id) {
    const QMetaMethod m = Access::signalMethod(sender, id);
    return m.isValid() ? m.methodSignature() : QByteArray("<signal unknown to ntmoc>");
}
} // namespace

/*!
    Writes the tree of this object and its descendants to the debug output,
    one object per line as \c{ClassName::objectName}, indented by depth.
    Use it while debugging.

    \sa dumpObjectInfo()
*/
void QObject::dumpObjectTree() const { dumpTree(this, 0); }

/*!
    Writes the connections of this object to the debug output: those from
    its signals (\c{SIGNALS OUT}) and those to it (\c{SIGNALS IN}). Use it
    while debugging.

    \sa dumpObjectTree()
*/
void QObject::dumpObjectInfo() const {
    std::vector<ConnPtr> out;
    std::vector<ConnPtr> in;
    {
        std::lock_guard<std::mutex> lk(signalSlotLock());
        out = d_ptr->outgoing.entries;
        in = d_ptr->incoming.entries;
    }
    qDebug("OBJECT %s", describe(this).constData());
    qDebug("  SIGNALS OUT");
    if (out.empty())
        qDebug("        <None>");
    for (const ConnPtr &c : out) {
        if (!c || !c->alive)
            continue;
        const QByteArray target = c->receiver ? describe(c->receiver) : QByteArray("<functor>");
        qDebug("        signal: %s", signalName(this, c->signal).constData());
        qDebug("          --> %s %s", target.constData(), c->method.empty() ? "<slot>" : c->method.c_str());
    }
    qDebug("  SIGNALS IN");
    if (in.empty())
        qDebug("        <None>");
    for (const ConnPtr &c : in) {
        if (!c || !c->alive || !c->sender)
            continue;
        qDebug("          <-- %s %s", describe(c->sender).constData(), signalName(c->sender, c->signal).constData());
    }
}

QMetaObject::Connection QObject::connectImpl(const QObject *sender, const QtPrivate::SignalId &id, QObject *receiver,
                                             std::function<void(void *const *)> invoke, Qt::ConnectionType type,
                                             const QtPrivate::SignalId *slot, const std::string *method) {
    if (!sender)
        return {};
    const int flags = static_cast<int>(type);
    auto *s = const_cast<QObject *>(sender);
    auto c = std::make_shared<ConnectionData>();
    c->sender = s;
    c->receiver = receiver;
    c->signal = id;
    c->invoke = std::move(invoke);
    c->type = static_cast<Qt::ConnectionType>(flags & ~(Qt::UniqueConnection | Qt::SingleShotConnection));
    c->singleShot = (flags & Qt::SingleShotConnection) != 0;
    if (slot) {
        c->slot = *slot;
        c->hasSlot = true;
    }
    if (method)
        c->method = *method;
    {
        std::lock_guard<std::mutex> lk(signalSlotLock());
        if ((flags & Qt::UniqueConnection) && (slot || method)) {
            for (const ConnPtr &other : Access::d(s).outgoing.entries) {
                if (!other || !other->alive || !(other->signal == id) || other->receiver != receiver)
                    continue;
                if ((slot && other->hasSlot && other->slot == *slot) || (method && other->method == *method))
                    return {};
            }
        }
        Access::d(s).outgoing.add(c, &ConnectionData::senderIndex);
        if (receiver)
            Access::d(receiver).incoming.add(c, &ConnectionData::receiverIndex);
    }
    Access::connectNotify(s, id);
    QMetaObject::Connection handle;
    handle.d = c;
    return handle;
}

/*!
    \overload
    Removes the connection \a connection and returns \c true if it was
    connected; otherwise returns \c false.

    \sa connect()
*/
bool QObject::disconnect(const QMetaObject::Connection &connection) {
    auto c = connection.d.lock();
    if (!c)
        return false;
    std::vector<ConnPtr> dead;
    {
        std::lock_guard<std::mutex> lk(signalSlotLock());
        if (!c->alive)
            return false;
        unlinkConn(c, dead);
    }
    notifyDisconnected(dead);
    return true;
}

bool QObject::disconnectImpl(const QObject *sender, const QtPrivate::SignalId *id,
                             const QObject *receiver) {
    return QtPrivate::disconnectConnections(sender, id, receiver, nullptr);
}

void QObject::activateImpl(QObject *sender, const QtPrivate::SignalId &id, void *const *argv,
                           const QtPrivate::ArgCloner &clone) {
    auto &d = Access::d(sender);
    if (d.blocked)
        return;

    // Slots may connect, disconnect or delete objects, and other threads may do the same, so
    // work on a snapshot.
    std::vector<ConnPtr> snapshot;
    {
        std::lock_guard<std::mutex> lk(signalSlotLock());
        for (const ConnPtr &c : d.outgoing.entries) {
            if (c && c->signal == id)
                snapshot.push_back(c);
        }
    }
    for (const ConnPtr &c : snapshot) {
        QObject *target = c->receiver ? c->receiver : sender;
        std::shared_ptr<QtPrivate::BlockingLatch> latch;
        bool direct = false;
        {
            // Posting under the lock keeps the receiver alive: its destructor unlinks the
            // connection first and discards the posted events afterwards.
            std::lock_guard<std::mutex> lk(signalSlotLock());
            if (!c->alive)
                continue;
            if (c->singleShot) {
                if (c->fired)
                    continue;
                c->fired = true;
            }
            // The receiver's thread is compared with the emitting thread at emission time.
            const bool crossThread =
                c->receiver && QtPrivate::objectThreadData(c->receiver) != QtPrivate::ThreadData::current();
            if (c->type == Qt::QueuedConnection || (c->type == Qt::AutoConnection && crossThread)) {
                QtPrivate::postToObject(target, new QMetaCallEvent(c, clone(argv)));
            } else if (c->type == Qt::BlockingQueuedConnection && crossThread) {
                latch = std::make_shared<QtPrivate::BlockingLatch>();
                QtPrivate::postToObject(target, new QMetaCallEvent(c, clone(argv), latch));
            } else {
                direct = true;
            }
        }
        if (latch) {
            latch->wait();
        } else if (direct) {
            {
                SenderScope scope(sender, &c->signal);
                c->invoke(argv);
            }
            if (c->singleShot)
                QtPrivate::finishSingleShot(c);
        }
    }
}

#include "moc_qobject.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
