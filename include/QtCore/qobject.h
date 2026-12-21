// MIT License - see LICENSE
#pragma once

#include <QtCore/qcoreevent.h>
#include <QtCore/qglobal.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qnamespace.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

class QChildEvent;
class QObject;
class QRegularExpression;
class QThread;
using QObjectList = QList<QObject *>;

namespace QtPrivate {

struct ConnectionData;
struct ObjectData;

// Shared with QPointer; obj is reset to null when the object dies.
struct PointerData {
    std::atomic<QObject *> obj{nullptr};
};

// True if the object name of `o` matches `re` (a partial match is enough). Used by findChildren().
bool objectNameMatches(const QObject *o, const QRegularExpression &re);

struct Access {
    static ObjectData &d(const QObject *o);
    static std::shared_ptr<PointerData> guard(const QObject *o);
    // Runs `function` in the emitting thread with the signal's arguments, whatever their types;
    // argv[i] points to argument i. Used by modules that relay signals they know only at run time.
    static QMetaObject::Connection connectFunction(const QObject *sender, const QMetaMethod &signal, QObject *context,
                                                   std::function<void(void *const *)> function);
    // The meta-method of the signal `id` of `sender`, or an invalid one if ntmoc did not see it.
    static QMetaMethod signalMethod(const QObject *sender, const SignalId &id);
    // Calls QObject::connectNotify() or disconnectNotify() of `sender` for the signal `id`.
    static void connectNotify(QObject *sender, const SignalId &id);
    static void disconnectNotify(QObject *sender, const SignalId &id);
    // The number of connections from `sender`, from the signal `id` only if it is not null.
    static int connectionCount(const QObject *sender, const SignalId *id);
};

// Argument copy kept alive for queued deliveries.
struct QueuedArgs {
    std::shared_ptr<void> storage;
    std::vector<void *> argv;
};
using ArgCloner = std::function<QueuedArgs(void *const *)>;

template <typename... A>
struct TypeList {};

template <typename... A, std::size_t... I>
QueuedArgs cloneArgsImpl(TypeList<A...>, void *const *argv, std::index_sequence<I...>) {
    using Tup = std::tuple<std::decay_t<A>...>;
    (void)argv;
    auto tup = std::make_shared<Tup>(*static_cast<const std::decay_t<A> *>(argv[I])...);
    QueuedArgs q;
    q.argv = std::vector<void *>{static_cast<void *>(&std::get<I>(*tup))...};
    q.storage = std::move(tup);
    return q;
}

template <typename... A>
struct Cloner {
    static QueuedArgs clone(void *const *argv) {
        return cloneArgsImpl(TypeList<A...>{}, argv, std::index_sequence_for<A...>{});
    }
};

template <typename Func, typename Recv, typename... A>
struct IsSlotInvocable
    : std::conditional_t<std::is_member_function_pointer_v<Func>,
                         std::is_invocable<Func, Recv *, A...>,
                         std::is_invocable<Func, A...>> {};

// How a slot receives a signal argument of the type T: as a reference to the object that the signal was
// emitted with, which the slot may change if the signal declares a non-const reference (T &).
template <typename T>
using SlotArg = std::conditional_t<std::is_lvalue_reference_v<T> && !std::is_const_v<std::remove_reference_t<T>>,
                                   std::decay_t<T> &, const std::decay_t<T> &>;

template <typename Func, typename Recv, typename Tuple, std::size_t... I>
constexpr bool prefixInvocable(std::index_sequence<I...>) {
    return IsSlotInvocable<Func, Recv, SlotArg<std::tuple_element_t<I, Tuple>>...>::value;
}

// Largest N such that the slot accepts the first N signal arguments; -1 if none.
template <typename Func, typename Recv, typename Tuple, std::size_t N = std::tuple_size_v<Tuple>>
constexpr std::size_t slotArity() {
    if constexpr (prefixInvocable<Func, Recv, Tuple>(std::make_index_sequence<N>{}))
        return N;
    else if constexpr (N == 0)
        return static_cast<std::size_t>(-1);
    else
        return slotArity<Func, Recv, Tuple, N - 1>();
}

template <typename Func, typename Recv, typename... A>
void callSlot(Func &f, Recv *r, A &&...a) {
    if constexpr (std::is_member_function_pointer_v<Func>) {
        std::invoke(f, r, std::forward<A>(a)...);
    } else {
        (void)r;
        std::invoke(f, std::forward<A>(a)...);
    }
}

template <typename Tuple, typename Callable, std::size_t... I>
void invokePrefix(Callable &&c, void *const *argv, std::index_sequence<I...>) {
    (void)argv;
    c(*static_cast<std::remove_reference_t<SlotArg<std::tuple_element_t<I, Tuple>>> *>(argv[I])...);
}

} // namespace QtPrivate

class QObject {
    Q_OBJECT
    Q_PROPERTY(QString objectName READ objectName WRITE setObjectName NOTIFY objectNameChanged)
public:
    explicit QObject(QObject *parent = nullptr);
    virtual ~QObject();
    Q_DISABLE_COPY(QObject)

    virtual const QMetaObject *metaObject() const;
    bool inherits(const char *className) const;

    QVariant property(const char *name) const;
    bool setProperty(const char *name, const QVariant &value);
    QList<QByteArray> dynamicPropertyNames() const;

    QObject *parent() const;
    void setParent(QObject *parent);
    const QObjectList &children() const;

    QString objectName() const;
    void setObjectName(const QString &name);

    bool isWidgetType() const;
    bool isWindowType() const;
    bool isQuickItemType() const;

    void dumpObjectTree() const;
    void dumpObjectInfo() const;

    /*!
        Returns the first child of this object that can be cast to \c T and,
        if \a name is not empty, has that object name; otherwise returns
        \c nullptr. \c T must be a pointer type. Direct children are tried
        first, then descendants if \a options includes
        \c Qt::FindChildrenRecursively (the default).

        \sa findChildren(), children()
    */
    template <typename T>
    T findChild(const QString &name, Qt::FindChildOptions options = Qt::FindChildrenRecursively) const {
        for (QObject *c : children())
            if (T t = dynamic_cast<T>(c); t && (name.isEmpty() || c->objectName() == name))
                return t;
        if (options.testFlag(Qt::FindChildrenRecursively))
            for (QObject *c : children())
                if (T t = c->findChild<T>(name, options))
                    return t;
        return nullptr;
    }
    /*!
        \overload
        \since 6.7

        Returns the first child of this object that can be cast to \c T, whatever its name; \a options says whether
        descendants are searched.
    */
    template <typename T> T findChild(Qt::FindChildOptions options = Qt::FindChildrenRecursively) const {
        return findChild<T>(QString(), options);
    }
    /*!
        Returns all children of this object that can be cast to \c T and, if
        \a name is not empty, have that object name. \c T must be a pointer
        type. Descendants are included if \a options contains
        \c Qt::FindChildrenRecursively (the default).

        \sa findChild(), children()
    */
    template <typename T>
    QList<T> findChildren(const QString &name, Qt::FindChildOptions options = Qt::FindChildrenRecursively) const {
        QList<T> r;
        for (QObject *c : children()) {
            if (!c)
                continue;
            if (T t = dynamic_cast<T>(c); t && (name.isEmpty() || c->objectName() == name))
                r.append(t);
            if (options.testFlag(Qt::FindChildrenRecursively))
                r.append(c->findChildren<T>(name, options));
        }
        return r;
    }
    /*!
        \overload
        \since 5.0

        Returns all children of this object that can be cast to \c T and whose object names match the regular
        expression \a re (a partial match is enough, as with QRegularExpression::match()). \c T must be a pointer
        type. Descendants are included if \a options contains \c Qt::FindChildrenRecursively (the default).

        \sa findChild(), children()
    */
    template <typename T>
    QList<T> findChildren(const QRegularExpression &re,
                          Qt::FindChildOptions options = Qt::FindChildrenRecursively) const {
        QList<T> r;
        for (QObject *c : children()) {
            if (!c)
                continue;
            if (T t = dynamic_cast<T>(c); t && QtPrivate::objectNameMatches(c, re))
                r.append(t);
            if (options.testFlag(Qt::FindChildrenRecursively))
                r.append(c->findChildren<T>(re, options));
        }
        return r;
    }
    /*!
        \overload
        \since 6.3

        Returns all children of this object that can be cast to \c T, whatever their names; \a options says whether
        descendants are included.
    */
    template <typename T> QList<T> findChildren(Qt::FindChildOptions options = Qt::FindChildrenRecursively) const {
        return findChildren<T>(QString(), options);
    }

    bool signalsBlocked() const noexcept;
    bool blockSignals(bool block) noexcept;

    QThread *thread() const;
    void moveToThread(QThread *targetThread);

    int startTimer(int intervalMs);
    int startTimer(std::chrono::milliseconds interval);
    void killTimer(int id);

    // Valid only while a slot is being invoked by a signal.
    QObject *sender() const;

    virtual bool event(QEvent *event);
    virtual bool eventFilter(QObject *watched, QEvent *event);
    void installEventFilter(QObject *filterObj);
    void removeEventFilter(QObject *obj);

    /*!
        Connects \a signal of \a sender to \a slot and returns a handle to the
        connection. \a slot is a member function of \a receiver, or any
        callable invoked in the context of \a receiver; it may accept fewer
        arguments than the signal provides. The connection is removed when
        either \a sender or \a receiver is destroyed.

        \a type selects direct or queued delivery. Returns an invalid
        connection if \a sender is \c nullptr.

        \sa disconnect(), sender(), {Signals and Slots}
    */
    // connect(sender, &Sender::signal, receiver, &Receiver::slot)
    // connect(sender, &Sender::signal, context, functor)
    template <typename SenderT, typename SignalClass, typename... SArgs, typename RecvT,
              typename Func>
    static QMetaObject::Connection connect(const SenderT *sender,
                                           void (SignalClass::*signal)(SArgs...),
                                           const RecvT *receiver, Func &&slot,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        return connectHelper(sender, signal, const_cast<RecvT *>(receiver),
                             std::forward<Func>(slot), type);
    }

    /*!
        \overload
        Connects \a signal of \a sender to the callable \a slot, which has no
        receiver object. \a type selects direct or queued delivery.
    */
    // connect(sender, &Sender::signal, functor)
    template <typename SenderT, typename SignalClass, typename... SArgs, typename Func>
    static QMetaObject::Connection connect(const SenderT *sender,
                                           void (SignalClass::*signal)(SArgs...), Func &&slot,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        return connectHelper(sender, signal, static_cast<QObject *>(nullptr),
                             std::forward<Func>(slot), type);
    }

    // A sender held in a smart pointer that converts to a pointer to the sender, such as QPointer: as in Qt, where
    // the type of the sender is taken from the signal, so the pointer converts.
    /*!
        \overload
        \since 6.3

        Connects \a signal of the object \a sender points to, a smart pointer such as QPointer, to \a slot in the
        context of \a receiver, with the connection \a type.
    */
    template <typename SenderT, typename SignalClass, typename... SArgs, typename RecvT, typename Func,
              typename = std::enable_if_t<!std::is_pointer_v<SenderT> && !std::is_null_pointer_v<SenderT> &&
                                          std::is_convertible_v<const SenderT &, const SignalClass *>>>
    static QMetaObject::Connection connect(const SenderT &sender, void (SignalClass::*signal)(SArgs...),
                                           const RecvT *receiver, Func &&slot,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        return connect(static_cast<const SignalClass *>(sender), signal, receiver, std::forward<Func>(slot), type);
    }
    /*!
        \overload
        \since 6.3

        Connects \a signal of the object \a sender points to, a smart pointer such as QPointer, to the functor
        \a slot, with the connection \a type.
    */
    template <typename SenderT, typename SignalClass, typename... SArgs, typename Func,
              typename = std::enable_if_t<!std::is_pointer_v<SenderT> && !std::is_null_pointer_v<SenderT> &&
                                          std::is_convertible_v<const SenderT &, const SignalClass *>>>
    static QMetaObject::Connection connect(const SenderT &sender, void (SignalClass::*signal)(SArgs...), Func &&slot,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        return connect(static_cast<const SignalClass *>(sender), signal, std::forward<Func>(slot), type);
    }

    static bool disconnect(const QMetaObject::Connection &connection);

    /*!
        Disconnects \a signal of \a sender from \a receiver, or from all
        receivers if \a receiver is \c nullptr. Returns \c true if any
        connection was removed; otherwise returns \c false. The last
        parameter is unused and exists for compatibility.

        \sa connect()
    */
    template <typename SenderT, typename SignalClass, typename... SArgs>
    static bool disconnect(const SenderT *sender, void (SignalClass::*signal)(SArgs...),
                           const QObject *receiver = nullptr, std::nullptr_t = nullptr) {
        const QtPrivate::SignalId id = QtPrivate::SignalId::of(signal);
        return disconnectImpl(sender, &id, receiver);
    }
    /*!
        \overload

        Disconnects \a signal of \a sender from the member function \a slot of \a receiver. Nt does not tell the
        slots of one receiver apart: every connection from \a signal to \a receiver is removed.
    */
    template <typename SenderT, typename SignalClass, typename... SArgs, typename ReceiverT, typename SlotClass,
              typename SlotReturn, typename... RArgs>
    static bool disconnect(const SenderT *sender, void (SignalClass::*signal)(SArgs...), const ReceiverT *receiver,
                           SlotReturn (SlotClass::*slot)(RArgs...)) {
        (void)slot;
        const QtPrivate::SignalId id = QtPrivate::SignalId::of(signal);
        return disconnectImpl(sender, &id, receiver);
    }

    static QMetaObject::Connection connect(const QObject *sender, const char *signal, const QObject *receiver,
                                           const char *member, Qt::ConnectionType type = Qt::AutoConnection);
    static QMetaObject::Connection connect(const QObject *sender, const QMetaMethod &signal, const QObject *receiver,
                                           const QMetaMethod &method, Qt::ConnectionType type = Qt::AutoConnection);
    /*!
        \overload
        Connects \a signal of \a sender to \a method of this object. This is the same as
        \c{connect(sender, signal, this, method, type)}.
    */
    QMetaObject::Connection connect(const QObject *sender, const char *signal, const char *method,
                                    Qt::ConnectionType type = Qt::AutoConnection) const {
        return connect(sender, signal, this, method, type);
    }

    static bool disconnect(const QObject *sender, const char *signal, const QObject *receiver, const char *member);
    static bool disconnect(const QObject *sender, const QMetaMethod &signal, const QObject *receiver,
                           const QMetaMethod &method);
    bool disconnect(const char *signal = nullptr, const QObject *receiver = nullptr,
                    const char *member = nullptr) const;
    bool disconnect(const QObject *receiver, const char *member = nullptr) const;

public slots:
    void deleteLater();

signals:
    /*!
        This signal is emitted immediately before the object \a obj is
        destroyed, from the destructor of QObject. Connected slots run while
        the derived part of the object is already gone.

        \note Unlike in Qt, it is not emitted while signals are blocked.

        \sa deleteLater()
    */
    void destroyed(QObject *obj = nullptr) { emitSignal(&QObject::destroyed, obj); }

    /*!
        This signal is emitted after the object name has changed, with the new
        name as \a objectName.

        \sa setObjectName()
    */
    void objectNameChanged(const QString &objectName) { emitSignal(&QObject::objectNameChanged, objectName); }

protected:
    virtual void timerEvent(QTimerEvent *event);
    virtual void childEvent(QChildEvent *event);
    virtual void customEvent(QEvent *event);
    virtual void connectNotify(const QMetaMethod &signal);
    virtual void disconnectNotify(const QMetaMethod &signal);

    int senderSignalIndex() const;
    int receivers(const char *signal) const;
    bool isSignalConnected(const QMetaMethod &signal) const;

    /*!
        Emits \a signal with \a args to every connected slot. This stands in
        for the body that \c ntmoc generates; call it from each signal
        function.

        \sa connect()
    */
    // Stand-in for the body moc would generate: call it from each signal.
    template <typename Obj, typename... Args>
    void emitSignal(void (Obj::*signal)(Args...), const std::decay_t<Args> &...args) {
        void *argv[] = {const_cast<void *>(static_cast<const void *>(std::addressof(args)))...,
                        nullptr};
        activateImpl(this, QtPrivate::SignalId::of(signal), argv,
                     &QtPrivate::Cloner<Args...>::clone);
    }

private:
    friend struct QtPrivate::Access;
    friend struct QMetaObject;

    template <typename SenderT, typename SignalClass, typename... SArgs, typename RecvT,
              typename Func>
    static QMetaObject::Connection connectHelper(const SenderT *sender,
                                                 void (SignalClass::*signal)(SArgs...),
                                                 RecvT *receiver, Func &&slot,
                                                 Qt::ConnectionType type) {
        static_assert(std::is_base_of_v<QObject, SenderT> &&
                          std::is_base_of_v<SignalClass, SenderT>,
                      "sender must be a QObject that has this signal");
        static_assert(std::is_base_of_v<QObject, RecvT>, "receiver must be a QObject");
        using F = std::decay_t<Func>;
        using Args = std::tuple<SArgs...>;
        constexpr std::size_t N = QtPrivate::slotArity<F, RecvT, Args>();
        static_assert(N != static_cast<std::size_t>(-1),
                      "slot arguments are not compatible with the signal");

        if constexpr (!std::is_copy_constructible_v<F>) {
            // A move-only functor, such as a lambda that owns a std::unique_ptr: std::function needs a copyable
            // one, so the connection shares it.
            auto holder = std::make_shared<F>(std::forward<Func>(slot));
            auto invoke = [holder, receiver](void *const *argv) {
                QtPrivate::invokePrefix<Args>([&](auto &...a) { QtPrivate::callSlot(*holder, receiver, a...); }, argv,
                                              std::make_index_sequence<N>{});
            };
            return connectImpl(sender, QtPrivate::SignalId::of(signal), receiver,
                               std::function<void(void *const *)>(std::move(invoke)), type);
        } else {
            auto invoke = [f = F(std::forward<Func>(slot)), receiver](void *const *argv) mutable {
                QtPrivate::invokePrefix<Args>([&](auto &...a) { QtPrivate::callSlot(f, receiver, a...); }, argv,
                                              std::make_index_sequence<N>{});
            };
            if constexpr (std::is_member_function_pointer_v<F>) {
                const QtPrivate::SignalId slotId = QtPrivate::SignalId::of(slot);
                return connectImpl(sender, QtPrivate::SignalId::of(signal), receiver,
                                   std::function<void(void *const *)>(std::move(invoke)), type, &slotId);
            } else {
                return connectImpl(sender, QtPrivate::SignalId::of(signal), receiver,
                                   std::function<void(void *const *)>(std::move(invoke)), type);
            }
        }
    }

    static QMetaObject::Connection connectImpl(const QObject *sender, const QtPrivate::SignalId &id, QObject *receiver,
                                               std::function<void(void *const *)> invoke, Qt::ConnectionType type,
                                               const QtPrivate::SignalId *slot = nullptr,
                                               const std::string *method = nullptr);
    static QMetaObject::Connection connectFunction(const QObject *sender, const QMetaMethod &signal, QObject *context,
                                                   std::function<void(void *const *)> function);
    static bool disconnectImpl(const QObject *sender, const QtPrivate::SignalId *id,
                               const QObject *receiver);
    static void activateImpl(QObject *sender, const QtPrivate::SignalId &id, void *const *argv,
                             const QtPrivate::ArgCloner &clone);

    std::unique_ptr<QtPrivate::ObjectData> d_ptr;
};

// QSignalBlocker, which Qt declares here.
#include <QtCore/qscopeguard.h> // NOLINT(misc-header-include-cycle): it includes this header for QObject
