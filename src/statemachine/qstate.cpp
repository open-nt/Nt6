// MIT License - see LICENSE
#include "qstatemachine_p.h"

/*!
    \class QState
    \inmodule NtStateMachine
    \since 4.6
    \brief The QState class provides a general-purpose state for QStateMachine.

    A QState can have child states. Its child mode says how they are entered: with ExclusiveStates (the
    default) one child is active at a time, starting with the initialState(); with ParallelStates every child
    is active. A state without children is atomic.

    A state has transitions, which the machine considers while the state is active:

    \code
    auto *idle = new QState(&machine);
    auto *busy = new QState(&machine);
    idle->addTransition(job, &Job::started, busy);
    busy->addTransition(job, &Job::done, idle);
    busy->assignProperty(spinner, "visible", true);
    idle->assignProperty(spinner, "visible", false);
    \endcode

    \differences
    The restore policy is the machine's global one (QStateMachine::setGlobalRestorePolicy()); there is no
    policy per state, as in Qt 6.
    \enddifferences

    \sa QStateMachine, QAbstractTransition, QFinalState
*/

/*!
    \enum QState::ChildMode

    This enum says how the children of a state are entered.

    \value ExclusiveStates One child is active at a time.
    \value ParallelStates All children are active together.
*/

/*!
    \enum QState::RestorePolicy

    This enum says what happens to a property that a state set once no active state sets it.

    \value DontRestoreProperties The property keeps its value.
    \value RestoreProperties The property goes back to the value it had before a state set it.
*/

/*!
    Constructs a state with the parent state \a parent.
*/
QState::QState(QState *parent) : QAbstractState(parent) {}

/*!
    Constructs a state with the child mode \a childMode and the parent state \a parent.
*/
QState::QState(ChildMode childMode, QState *parent) : QAbstractState(parent), m_childMode(childMode) {}

/*!
    Destroys the state.
*/
QState::~QState() = default;

/*!
    Returns the state the machine enters when an error occurs in this state or a descendant that has no error state
    of its own.
*/
QAbstractState *QState::errorState() const { return m_errorState.data(); }

/*!
    Sets the error state of this state to \a state.

    \sa errorState()
*/
void QState::setErrorState(QAbstractState *state) {
    if (state && qobject_cast<QStateMachine *>(state)) {
        qWarning("QStateMachine::setErrorState: root state cannot be error state");
        return;
    }
    if (state && machine() && state->machine() != machine() && state != this) {
        qWarning("QState::setErrorState: error state cannot belong to a different state machine");
        return;
    }
    if (m_errorState == state)
        return;
    m_errorState = state;
    emit errorStateChanged();
}

void QState::warnNullSender() { qWarning("QState::addTransition: sender cannot be null"); }

bool QState::adoptTransition(QAbstractTransition *transition) {
    QStateMachine *m = qobject_cast<QStateMachine *>(this) ? static_cast<QStateMachine *>(this) : machine();
    for (QAbstractState *target : transition->targetStates()) {
        QStateMachine *targetMachine = target->machine();
        if (target == m)
            targetMachine = m;
        if (m && targetMachine && targetMachine != m) {
            qWarning("QState::addTransition: cannot add transition to a state in a different state machine");
            delete transition;
            return false;
        }
    }
    transition->setParent(this);
    if (QStateMachinePrivate *d = QStateMachinePrivate::get(m))
        d->maybeRegister(transition);
    return true;
}

/*!
    Adds \a transition to this state, which becomes its source state and its parent. The transition's targets
    must belong to the same machine.

    \sa removeTransition(), transitions()
*/
void QState::addTransition(QAbstractTransition *transition) {
    if (!transition) {
        qWarning("QState::addTransition: cannot add null transition");
        return;
    }
    if (transition->sourceState() == this)
        return;
    adoptTransition(transition);
}

/*!
    Adds a transition triggered by \a signal of \a sender, given as \c SIGNAL() writes it, with \a target as
    its target state, and returns it, or \c nullptr if \a sender has no such signal.

    \sa QSignalTransition
*/
QSignalTransition *QState::addTransition(const QObject *sender, const char *signal, QAbstractState *target) {
    if (!sender) {
        warnNullSender();
        return nullptr;
    }
    if (!signal) {
        qWarning("QState::addTransition: signal cannot be null");
        return nullptr;
    }
    const char *name = signal[0] == '2' ? signal + 1 : signal;
    const QByteArray normalized = QMetaObject::normalizedSignature(name);
    if (sender->metaObject()->indexOfSignal(normalized.constData()) < 0) {
        qWarning("QState::addTransition: no such signal %s::%s", sender->metaObject()->className(),
                 normalized.constData());
        return nullptr;
    }
    auto *transition = new QSignalTransition(sender, signal);
    transition->setTargetState(target);
    return adoptTransition(transition) ? transition : nullptr;
}

/*!
    Adds a transition to \a target that needs no event: it is taken as soon as this state is active. Returns
    the transition.
*/
QAbstractTransition *QState::addTransition(QAbstractState *target) {
    if (!target) {
        qWarning("QState::addTransition: cannot add transition to null state");
        return nullptr;
    }
    QAbstractTransition *transition = qt_newUnconditionalTransition(target);
    return adoptTransition(transition) ? transition : nullptr;
}

/*!
    Removes \a transition from this state. The transition is not deleted; its parent becomes \c nullptr.

    \sa addTransition()
*/
void QState::removeTransition(QAbstractTransition *transition) {
    if (!transition) {
        qWarning("QState::removeTransition: cannot remove null transition");
        return;
    }
    if (transition->sourceState() != this) {
        qWarning("QState::removeTransition: transition %p's source state (%p) is different from this state (%p)",
                 static_cast<void *>(transition), static_cast<void *>(transition->sourceState()),
                 static_cast<void *>(this));
        return;
    }
    QStateMachine *m = qobject_cast<QStateMachine *>(this) ? static_cast<QStateMachine *>(this) : machine();
    if (QStateMachinePrivate *d = QStateMachinePrivate::get(m))
        d->unregisterTransition(transition);
    transition->setParent(nullptr);
}

/*!
    \since 4.7

    Returns the transitions of this state, in the order they were added.
*/
QList<QAbstractTransition *> QState::transitions() const { return QStateMachinePrivate::transitions(this); }

/*!
    Returns the child state entered when this state is entered, if its child mode is ExclusiveStates.
*/
QAbstractState *QState::initialState() const { return m_initialState.data(); }

/*!
    Sets the initial state of this state to \a state, which must be a child of this state.

    \sa initialState()
*/
void QState::setInitialState(QAbstractState *state) {
    if (m_childMode == ParallelStates && state) {
        qWarning("QState::setInitialState: ignoring attempt to set initial state of parallel state group %p",
                 static_cast<void *>(this));
        return;
    }
    if (state && state->parentState() != this) {
        qWarning("QState::setInitialState: state %p is not a child of this state (%p)", static_cast<void *>(state),
                 static_cast<void *>(this));
        return;
    }
    if (m_initialState == state)
        return;
    m_initialState = state;
    emit initialStateChanged();
}

/*!
    Returns how the children of the state are entered. The default is ExclusiveStates.
*/
QState::ChildMode QState::childMode() const { return m_childMode; }

/*!
    Sets the child mode of this state to \a mode.

    \sa childMode()
*/
void QState::setChildMode(ChildMode mode) {
    if (mode == ParallelStates && m_initialState) {
        qWarning("QState::setChildMode: setting the child-mode of state %p to parallel removes the initial state",
                 static_cast<void *>(this));
        m_initialState = nullptr;
        emit initialStateChanged();
    }
    if (m_childMode == mode)
        return;
    m_childMode = mode;
    emit childModeChanged();
}

/*!
    Makes this state set the property \a name of \a object to \a value when it is entered. A later call for
    the same property replaces the value.

    \sa propertiesAssigned(), QStateMachine::globalRestorePolicy()()
*/
void QState::assignProperty(QObject *object, const char *name, const QVariant &value) {
    if (!object) {
        qWarning("QState::assignProperty: cannot assign property '%s' of null object", name);
        return;
    }
    for (Assignment &a : m_assignments) {
        if (a.object == object && a.name == name) {
            a.value = value;
            return;
        }
    }
    m_assignments.append({object, QByteArray(name), value});
}

/*!
    \reimp
*/
void QState::onEntry(QEvent *event) { (void)event; }

/*!
    \reimp
*/
void QState::onExit(QEvent *event) { (void)event; }

/*!
    \reimp
*/
bool QState::event(QEvent *e) { return QAbstractState::event(e); }

#include "moc_qstate.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
