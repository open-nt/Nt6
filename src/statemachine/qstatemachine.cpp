// MIT License - see LICENSE
#include "qstatemachine_p.h"

#include <QAnimationGroup>
#include <QCoreApplication>
#include <QEventTransition>
#include <QPropertyAnimation>
#include <QThread>
#include <QTimerEvent>

#include <algorithm>
#include <memory>
#include <utility>

/*!
    \module NtStateMachine
    \title Nt State Machine C++ Classes
    \brief Hierarchical finite state machines.
    \cmaketarget Nt::StateMachine

    Nt State Machine has the classes of Qt's State Machine framework: QStateMachine runs a tree of QState,
    QFinalState and QHistoryState objects, moved by QSignalTransition, QEventTransition and transitions of your
    own, with the algorithm of the W3C SCXML recommendation.

    See \l{Using Nt State Machine and Nt SCXML} for a walk through.
*/

namespace {

// The event that asks the machine to process its queues from the event loop.
QEvent::Type processEventType() {
    static const auto type = static_cast<QEvent::Type>(QEvent::registerEventType());
    return type;
}

// The event that starts the machine from the event loop.
QEvent::Type startEventType() {
    static const auto type = static_cast<QEvent::Type>(QEvent::registerEventType());
    return type;
}

// The event that arms the timer of a delayed event posted from another thread.
class ArmDelayedEvent : public QEvent {
public:
    ArmDelayedEvent(int delayedId, int delayMs) : QEvent(type()), id(delayedId), delay(delayMs) {}
    static QEvent::Type type() {
        static const auto t = static_cast<QEvent::Type>(QEvent::registerEventType());
        return t;
    }
    int id;
    int delay;
};

// The transition of QState::addTransition(QAbstractState *): taken as soon as its source state is active.
class UnconditionalTransition : public QAbstractTransition {
public:
    explicit UnconditionalTransition(QAbstractState *target) { setTargetState(target); }

protected:
    bool eventTest(QEvent *) override { return true; }
    void onTransition(QEvent *) override {}
};

template <typename T> bool containsPointer(const QList<T *> &list, const T *item) {
    return std::find(list.cbegin(), list.cend(), item) != list.cend();
}

QAbstractAnimation *topLevelAnimation(QAbstractAnimation *animation) {
    while (animation && animation->group())
        animation = animation->group();
    return animation;
}

// The property animations of `animation`, itself or inside its groups.
void collectPropertyAnimations(QAbstractAnimation *animation, QList<QPropertyAnimation *> &out) {
    if (auto *property = qobject_cast<QPropertyAnimation *>(animation)) {
        out.append(property);
    } else if (auto *group = qobject_cast<QAnimationGroup *>(animation)) {
        for (int i = 0; i < group->animationCount(); ++i)
            collectPropertyAnimations(group->animationAt(i), out);
    }
}

} // namespace

// QState::addTransition(QAbstractState *) creates one of these; the class lives here, next to its users.
QAbstractTransition *qt_newUnconditionalTransition(QAbstractState *target) {
    return new UnconditionalTransition(target);
}

void QStateMachinePrivate::Assignment::write() const {
    if (object)
        object->setProperty(name.constData(), value);
}

QStateMachinePrivate::QStateMachinePrivate(QStateMachine *machine) : q(machine) {}

QStateMachinePrivate::~QStateMachinePrivate() {
    clearQueues();
    std::lock_guard<std::mutex> lock(delayedMutex);
    for (const DelayedEvent &delayed : std::as_const(delayedEvents))
        delete delayed.event;
    delayedEvents.clear();
}

// ---------------------------------------------------------------------------------------------------------------
// The tree

QList<QAbstractState *> QStateMachinePrivate::childStates(const QState *state) const {
    QList<QAbstractState *> result;
    if (!state)
        return result;
    for (QObject *child : state->children()) {
        auto *s = qobject_cast<QAbstractState *>(child);
        if (s && !qobject_cast<QHistoryState *>(s))
            result.append(s);
    }
    return result;
}

QList<QHistoryState *> QStateMachinePrivate::historyStates(const QState *state) {
    QList<QHistoryState *> result;
    if (!state)
        return result;
    for (QObject *child : state->children())
        if (auto *h = qobject_cast<QHistoryState *>(child))
            result.append(h);
    return result;
}

QList<QAbstractTransition *> QStateMachinePrivate::transitions(const QState *state) {
    QList<QAbstractTransition *> result;
    if (!state)
        return result;
    for (QObject *child : state->children())
        if (auto *t = qobject_cast<QAbstractTransition *>(child))
            result.append(t);
    return result;
}

bool QStateMachinePrivate::isAtomic(const QAbstractState *state) const {
    const auto *s = qobject_cast<const QState *>(state);
    if (!s)
        return !qobject_cast<const QHistoryState *>(state);
    if (s != q && qobject_cast<const QStateMachine *>(s))
        return true; // a nested machine runs its own states
    return childStates(s).isEmpty();
}

bool QStateMachinePrivate::isCompound(const QAbstractState *state) const {
    const auto *s = qobject_cast<const QState *>(state);
    return s && !isAtomic(s) && s->childMode() == QState::ExclusiveStates;
}

bool QStateMachinePrivate::isParallel(const QAbstractState *state) const {
    const auto *s = qobject_cast<const QState *>(state);
    return s && !isAtomic(s) && s->childMode() == QState::ParallelStates;
}

bool QStateMachinePrivate::isFinal(const QAbstractState *state) { return qobject_cast<const QFinalState *>(state); }

QState *QStateMachinePrivate::parentOf(const QAbstractState *state) const {
    if (!state || state == q)
        return nullptr;
    return qobject_cast<QState *>(state->parent());
}

QList<QState *> QStateMachinePrivate::properAncestors(const QAbstractState *state, const QState *upTo) const {
    QList<QState *> result;
    for (QState *p = parentOf(state); p && p != upTo; p = parentOf(p))
        result.append(p);
    return result;
}

bool QStateMachinePrivate::isDescendant(const QAbstractState *state, const QAbstractState *ancestor) const {
    if (!state || !ancestor || state == ancestor)
        return false;
    for (QState *p = parentOf(state); p; p = parentOf(p))
        if (p == ancestor)
            return true;
    return false;
}

bool QStateMachinePrivate::belongsToMachine(const QAbstractState *state) const {
    return state == q || isDescendant(state, q);
}

QList<int> QStateMachinePrivate::documentPath(const QAbstractState *state) const {
    QList<int> path;
    for (const QAbstractState *s = state; s && s != q;) {
        const QObject *parent = s->parent();
        if (!parent)
            break;
        path.prepend(static_cast<int>(parent->children().indexOf(const_cast<QAbstractState *>(s))));
        s = qobject_cast<const QAbstractState *>(parent);
    }
    return path;
}

void QStateMachinePrivate::sortEntryOrder(QList<QAbstractState *> &states) const {
    QHash<QAbstractState *, QList<int>> paths;
    for (QAbstractState *s : std::as_const(states))
        paths.insert(s, documentPath(s));
    std::stable_sort(states.begin(), states.end(), [&paths](QAbstractState *a, QAbstractState *b) {
        const QList<int> &pa = paths[a];
        const QList<int> &pb = paths[b];
        return std::lexicographical_compare(pa.cbegin(), pa.cend(), pb.cbegin(), pb.cend());
    });
}

void QStateMachinePrivate::sortExitOrder(QList<QAbstractState *> &states) const {
    sortEntryOrder(states);
    std::reverse(states.begin(), states.end());
}

bool QStateMachinePrivate::isInFinalState(const QAbstractState *state) const {
    if (isCompound(state)) {
        for (QAbstractState *child : childStates(static_cast<const QState *>(state)))
            if (isFinal(child) && configuration.contains(child))
                return true;
        return false;
    }
    if (isParallel(state)) {
        const QList<QAbstractState *> children = childStates(static_cast<const QState *>(state));
        return std::all_of(children.cbegin(), children.cend(),
                           [this](QAbstractState *child) { return isInFinalState(child); });
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------
// Starting, processing and stopping

void QStateMachinePrivate::start() {
    if (runState != Starting)
        return;
    // States left active by stop() become inactive. Events posted while the machine was starting are kept.
    QPointer<QStateMachine> guard(q);
    const QSet<QAbstractState *> previous = std::exchange(configuration, {});
    for (QAbstractState *s : previous) {
        s->setActive(false);
        if (!guard)
            return;
    }
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        qDeleteAll(internalQueue);
        internalQueue.clear();
    }
    for (QHistoryState *h : q->findChildren<QHistoryState *>()) {
        h->m_history.clear();
        h->m_hasHistory = false;
    }
    error = QStateMachine::NoError;
    errorString.clear();
    finished = false;
    stopRequested = false;

    if (q->childMode() == QState::ParallelStates) {
        runState = NotRunning;
        clearQueues();
        setError(QStateMachine::StateMachineChildModeSetToParallelError, q);
        qWarning("QStateMachine::start: the child mode of the machine is ParallelStates. Refusing to start.");
        return;
    }
    QAbstractState *initial = q->initialState();
    if (!initial || !isDescendant(initial, q)) {
        runState = NotRunning;
        clearQueues();
        setError(QStateMachine::NoInitialStateError, q);
        qWarning("QStateMachine::start: No initial state set for machine. Refusing to start.");
        return;
    }

    runState = Running;
    registerTransitions(q);
    Transition initialTransition;
    initialTransition.source = q;
    initialTransition.targets = {initial};
    initialTransition.domain = q;
    processing = true;
    q->beginMicrostep(nullptr);
    microstep(nullptr, {initialTransition});
    q->endMicrostep(nullptr);
    processing = false;
    emit q->started();
    emit q->runningChanged(true);
    handleError();
    processQueuedEvents();
}

void QStateMachinePrivate::processEvents(ProcessingMode mode) {
    if (runState != Running)
        return;
    if (mode == DirectProcessing && !processing && QThread::currentThread() == q->thread()) {
        processQueuedEvents();
        return;
    }
    scheduleProcessing();
}

void QStateMachinePrivate::scheduleProcessing() {
    bool expected = false;
    if (processingScheduled.compare_exchange_strong(expected, true))
        QCoreApplication::postEvent(q, new QEvent(processEventType()));
}

void QStateMachinePrivate::processQueuedEvents() {
    if (processing)
        return; // the loop that is running picks up what was queued
    processing = true;
    QPointer<QStateMachine> guard(q);
    while (guard && runState == Running && !stopRequested && !finished) {
        QList<Transition> enabled = selectTransitions(nullptr);
        std::unique_ptr<QEvent> event;
        if (enabled.isEmpty()) {
            event.reset(dequeueInternalEvent());
            if (!event)
                event.reset(dequeueExternalEvent());
            if (!event)
                break;
            enabled = selectTransitions(event.get());
        }
        if (!guard)
            return;
        if (!enabled.isEmpty()) {
            q->beginMicrostep(event.get());
            microstep(event.get(), enabled);
            if (!guard)
                return;
            q->endMicrostep(event.get());
        }
        handleError();
    }
    if (!guard)
        return;
    processing = false;
    if (finished && runState == Running) {
        finish();
        return;
    }
    if (stopRequested && runState == Running) {
        stopNow();
        return;
    }
    if (runState == Running && stableStateHook)
        stableStateHook();
}

void QStateMachinePrivate::finish() {
    runState = NotRunning;
    finished = false;
    cancelAllDelayedEvents();
    unregisterAllTransitions();
    clearQueues();
    QPointer<QStateMachine> guard(q);
    emit q->finished();
    if (!guard)
        return;
    emit q->runningChanged(false);
    if (guard)
        exitInterpreter();
}

void QStateMachinePrivate::stopNow() {
    runState = NotRunning;
    stopRequested = false;
    cancelAllDelayedEvents();
    unregisterAllTransitions();
    clearQueues();
    QPointer<QStateMachine> guard(q);
    emit q->stopped();
    if (guard)
        emit q->runningChanged(false);
}

// When the machine reaches a top-level final state it exits every state that is still active, as an SCXML
// interpreter does when it ends.
void QStateMachinePrivate::exitInterpreter() {
    QList<QAbstractState *> statesToExit(configuration.cbegin(), configuration.cend());
    sortExitOrder(statesToExit);
    for (QAbstractState *s : std::as_const(statesToExit)) {
        stopAnimations(s, {});
        s->onExit(nullptr);
        emit s->exited();
        configuration.remove(s);
        s->setActive(false);
    }
    restorables.clear();
}

// ---------------------------------------------------------------------------------------------------------------
// Selecting transitions

QStateMachinePrivate::Transition QStateMachinePrivate::fromTransition(QAbstractTransition *transition) {
    Transition t;
    t.transition = transition;
    t.source = transition->sourceState();
    for (const QPointer<QAbstractState> &target : std::as_const(transition->m_targets))
        if (target)
            t.targets.append(target.data());
    t.internal = transition->transitionType() == QAbstractTransition::InternalTransition;
    return t;
}

QList<QStateMachinePrivate::Transition> QStateMachinePrivate::selectTransitions(QEvent *event) {
    q->beginSelectTransitions(event);
    QList<Transition> enabled;
    QList<QAbstractTransition *> seen;
    QList<QAbstractState *> atomicStates;
    for (QAbstractState *s : std::as_const(configuration))
        if (isAtomic(s))
            atomicStates.append(s);
    sortEntryOrder(atomicStates);
    for (QAbstractState *atomic : std::as_const(atomicStates)) {
        QList<QState *> chain;
        if (auto *s = qobject_cast<QState *>(atomic))
            chain.append(s);
        chain.append(properAncestors(atomic, nullptr));
        bool found = false;
        for (QState *s : std::as_const(chain)) {
            for (QAbstractTransition *t : transitions(s)) {
                if (!t->eventTest(event))
                    continue;
                if (!containsPointer(seen, t)) {
                    seen.append(t);
                    enabled.append(fromTransition(t));
                }
                found = true;
                break;
            }
            if (found)
                break;
        }
    }
    removeConflictingTransitions(enabled);
    q->endSelectTransitions(event);
    return enabled;
}

void QStateMachinePrivate::removeConflictingTransitions(QList<Transition> &enabled) {
    QList<Transition> filtered;
    for (const Transition &t1 : std::as_const(enabled)) {
        bool preempted = false;
        QList<int> toRemove;
        const QList<QAbstractState *> exit1 = computeExitSet({t1});
        for (int i = 0; i < filtered.size(); ++i) {
            const QList<QAbstractState *> exit2 = computeExitSet({filtered.at(i)});
            const bool intersect = std::any_of(exit1.cbegin(), exit1.cend(),
                                               [&exit2](QAbstractState *s) { return containsPointer(exit2, s); });
            if (!intersect)
                continue;
            if (isDescendant(t1.source, filtered.at(i).source)) {
                toRemove.append(i);
            } else {
                preempted = true;
                break;
            }
        }
        if (preempted)
            continue;
        for (auto it = toRemove.crbegin(); it != toRemove.crend(); ++it)
            filtered.removeAt(*it);
        filtered.append(t1);
    }
    enabled = filtered;
}

// ---------------------------------------------------------------------------------------------------------------
// Exit and entry sets

QList<QAbstractState *> QStateMachinePrivate::effectiveTargetStates(const Transition &transition) const {
    QList<QAbstractState *> result;
    for (QAbstractState *s : transition.targets) {
        if (auto *h = qobject_cast<QHistoryState *>(s)) {
            if (h->m_hasHistory) {
                for (const QPointer<QAbstractState> &r : std::as_const(h->m_history))
                    if (r && !containsPointer(result, r.data()))
                        result.append(r.data());
            } else if (QAbstractTransition *def = h->defaultTransition(); def && !def->targetStates().isEmpty()) {
                Transition d = fromTransition(def);
                for (QAbstractState *r : effectiveTargetStates(d))
                    if (!containsPointer(result, r))
                        result.append(r);
            } else if (!containsPointer(result, s)) {
                result.append(s); // no history and no default: entering it reports the error
            }
        } else if (!containsPointer(result, s)) {
            result.append(s);
        }
    }
    return result;
}

QState *QStateMachinePrivate::findLCCA(const QList<QAbstractState *> &states) const {
    if (states.isEmpty())
        return nullptr;
    if (states.first() == q)
        return std::all_of(states.cbegin() + 1, states.cend(),
                           [this](QAbstractState *s) { return belongsToMachine(s); })
                   ? q
                   : nullptr;
    for (QState *anc : properAncestors(states.first(), nullptr)) {
        if (anc != q && !isCompound(anc))
            continue;
        if (std::all_of(states.cbegin() + 1, states.cend(),
                        [this, anc](QAbstractState *s) { return isDescendant(s, anc); }))
            return anc;
    }
    return nullptr;
}

QState *QStateMachinePrivate::transitionDomain(const Transition &transition) const {
    if (transition.domain)
        return transition.domain;
    const QList<QAbstractState *> targets = effectiveTargetStates(transition);
    if (targets.isEmpty())
        return nullptr;
    if (transition.internal && isCompound(transition.source) &&
        std::all_of(targets.cbegin(), targets.cend(),
                    [this, &transition](QAbstractState *s) { return isDescendant(s, transition.source); }))
        return transition.source;
    QList<QAbstractState *> states{transition.source};
    states.append(targets);
    return findLCCA(states);
}

QList<QAbstractState *> QStateMachinePrivate::computeExitSet(const QList<Transition> &transitions) const {
    QList<QAbstractState *> statesToExit;
    for (const Transition &t : transitions) {
        if (t.targets.isEmpty())
            continue;
        QState *domain = transitionDomain(t);
        if (!domain)
            continue;
        for (QAbstractState *s : std::as_const(configuration))
            if (isDescendant(s, domain) && !containsPointer(statesToExit, s))
                statesToExit.append(s);
    }
    sortExitOrder(statesToExit);
    return statesToExit;
}

QList<QAbstractState *> QStateMachinePrivate::computeEntrySet(const QList<Transition> &transitions,
                                                              QSet<QAbstractState *> &statesForDefaultEntry) {
    QList<QAbstractState *> statesToEnter;
    for (const Transition &t : transitions) {
        if (t.targets.isEmpty())
            continue;
        QState *domain = transitionDomain(t);
        if (!domain) {
            setError(QStateMachine::NoCommonAncestorForTransitionError, t.source);
            continue;
        }
        for (QAbstractState *s : t.targets)
            addDescendantStatesToEnter(s, statesToEnter, statesForDefaultEntry);
        for (QAbstractState *s : effectiveTargetStates(t))
            addAncestorStatesToEnter(s, domain, statesToEnter, statesForDefaultEntry);
    }
    sortEntryOrder(statesToEnter);
    return statesToEnter;
}

void QStateMachinePrivate::addDescendantStatesToEnter(QAbstractState *state, QList<QAbstractState *> &statesToEnter,
                                                      QSet<QAbstractState *> &statesForDefaultEntry) {
    if (!state)
        return;
    if (auto *h = qobject_cast<QHistoryState *>(state)) {
        QList<QAbstractState *> targets;
        if (h->m_hasHistory) {
            for (const QPointer<QAbstractState> &r : std::as_const(h->m_history))
                if (r)
                    targets.append(r.data());
        } else if (QAbstractTransition *def = h->defaultTransition()) {
            for (const QPointer<QAbstractState> &r : std::as_const(def->m_targets))
                if (r)
                    targets.append(r.data());
        }
        if (targets.isEmpty() && !h->m_hasHistory) {
            setError(QStateMachine::NoDefaultStateInHistoryStateError, h);
            return;
        }
        for (QAbstractState *s : std::as_const(targets))
            addDescendantStatesToEnter(s, statesToEnter, statesForDefaultEntry);
        for (QAbstractState *s : std::as_const(targets))
            addAncestorStatesToEnter(s, parentOf(h), statesToEnter, statesForDefaultEntry);
        return;
    }
    if (!containsPointer(statesToEnter, state))
        statesToEnter.append(state);
    auto *s = qobject_cast<QState *>(state);
    if (s && isCompound(s)) {
        statesForDefaultEntry.insert(s);
        QAbstractState *initial = s->initialState();
        if (!initial || parentOf(initial) != s) {
            // A history state may be the initial state; anything else must be a child.
            if (!initial || !qobject_cast<QHistoryState *>(initial) || parentOf(initial) != s) {
                setError(QStateMachine::NoInitialStateError, s);
                return;
            }
        }
        addDescendantStatesToEnter(initial, statesToEnter, statesForDefaultEntry);
        if (!qobject_cast<QHistoryState *>(initial))
            addAncestorStatesToEnter(initial, s, statesToEnter, statesForDefaultEntry);
    } else if (s && isParallel(s)) {
        for (QAbstractState *child : childStates(s)) {
            const bool covered =
                std::any_of(statesToEnter.cbegin(), statesToEnter.cend(), [this, child](QAbstractState *entered) {
                    return entered == child || isDescendant(entered, child);
                });
            if (!covered)
                addDescendantStatesToEnter(child, statesToEnter, statesForDefaultEntry);
        }
    }
}

void QStateMachinePrivate::addAncestorStatesToEnter(QAbstractState *state, QState *ancestor,
                                                    QList<QAbstractState *> &statesToEnter,
                                                    QSet<QAbstractState *> &statesForDefaultEntry) {
    for (QState *anc : properAncestors(state, ancestor)) {
        if (!containsPointer(statesToEnter, static_cast<QAbstractState *>(anc)))
            statesToEnter.append(anc);
        if (isParallel(anc)) {
            for (QAbstractState *child : childStates(anc)) {
                const bool covered =
                    std::any_of(statesToEnter.cbegin(), statesToEnter.cend(), [this, child](QAbstractState *entered) {
                        return entered == child || isDescendant(entered, child);
                    });
                if (!covered)
                    addDescendantStatesToEnter(child, statesToEnter, statesForDefaultEntry);
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The microstep

void QStateMachinePrivate::recordHistory(const QList<QAbstractState *> &exitSet) {
    for (QAbstractState *s : exitSet) {
        auto *state = qobject_cast<QState *>(s);
        if (!state)
            continue;
        for (QHistoryState *h : historyStates(state)) {
            QList<QAbstractState *> recorded;
            for (QAbstractState *s0 : std::as_const(configuration)) {
                if (h->historyType() == QHistoryState::DeepHistory) {
                    if (isAtomic(s0) && isDescendant(s0, state))
                        recorded.append(s0);
                } else if (parentOf(s0) == state) {
                    recorded.append(s0);
                }
            }
            sortEntryOrder(recorded);
            h->m_history.clear();
            for (QAbstractState *r : std::as_const(recorded))
                h->m_history.append(r);
            h->m_hasHistory = true;
        }
    }
}

void QStateMachinePrivate::microstep(QEvent *event, const QList<Transition> &enabled) {
    const QList<QAbstractState *> exitSet = computeExitSet(enabled);
    recordHistory(exitSet);
    QSet<QAbstractState *> statesForDefaultEntry;
    const QList<QAbstractState *> entrySet = computeEntrySet(enabled, statesForDefaultEntry);

    // Properties: what the exited states set and nobody else keeps is restored, as an assignment of the first
    // entered state, so that it can be animated too.
    QList<Restorable> pending = computePendingRestorables(exitSet);
    QHash<QAbstractState *, QList<Assignment>> assignments = computePropertyAssignments(entrySet, pending);
    QList<Assignment> restored;
    for (const Restorable &r : std::as_const(pending)) {
        Assignment a;
        a.object = r.object;
        a.name = r.name;
        a.value = r.value;
        a.explicitlySet = false;
        restored.append(a);
    }
    QList<Restorable> exitedRestorables;
    for (auto it = restorables.begin(); it != restorables.end();) {
        if (containsPointer(exitSet, it->state)) {
            exitedRestorables.append(*it);
            it = restorables.erase(it);
        } else {
            ++it;
        }
    }

    QPointer<QStateMachine> guard(q);
    exitStates(event, exitSet, assignments);
    if (!guard)
        return;
    if (!restored.isEmpty()) {
        if (entrySet.isEmpty()) {
            for (const Assignment &a : std::as_const(restored))
                a.write();
        } else {
            assignments[entrySet.first()].append(restored);
        }
    }
    executeTransitionContent(event, enabled);
    if (!guard)
        return;
    enterStates(event, entrySet, assignments, selectAnimations(enabled), exitedRestorables, exitSet);
}

void QStateMachinePrivate::exitStates(QEvent *event, const QList<QAbstractState *> &exitSet,
                                      const QHash<QAbstractState *, QList<Assignment>> &assignments) {
    QPointer<QStateMachine> guard(q);
    for (QAbstractState *s : exitSet) {
        stopAnimations(s, assignments);
        s->onExit(event);
        if (!guard)
            return;
        emit s->exited();
        if (!guard)
            return;
        configuration.remove(s);
        unregisterTransitions(s);
        s->setActive(false);
        if (!guard)
            return;
    }
}

void QStateMachinePrivate::executeTransitionContent(QEvent *event, const QList<Transition> &enabled) {
    QPointer<QStateMachine> guard(q);
    for (const Transition &t : enabled) {
        if (!t.transition)
            continue;
        QPointer<QAbstractTransition> transition(t.transition);
        transition->onTransition(event);
        if (!guard)
            return;
        if (transition)
            emit transition->triggered();
        if (!guard)
            return;
    }
}

void QStateMachinePrivate::enterStates(QEvent *event, const QList<QAbstractState *> &entrySet,
                                       QHash<QAbstractState *, QList<Assignment>> &assignments,
                                       const QList<QAbstractAnimation *> &selectedAnimations,
                                       const QList<Restorable> &exitedRestorables,
                                       const QList<QAbstractState *> &exitSet) {
    (void)exitSet;
    QPointer<QStateMachine> guard(q);
    for (QAbstractState *s : entrySet) {
        configuration.insert(s);
        registerTransitions(s);

        QList<Assignment> immediate = assignments.value(s);
        if (animated && !immediate.isEmpty())
            immediate = initializeAnimations(s, selectedAnimations, immediate);
        const QList<Assignment> stateAssignments = assignments.value(s);
        for (const Assignment &a : stateAssignments) {
            if (restorePolicy != QState::RestoreProperties || !a.object)
                continue;
            auto matches = [&a](const Restorable &r) { return r.object == a.object && r.name == a.name; };
            if (a.explicitlySet) {
                if (hasRestorable(s, a.object, a.name))
                    continue;
                // Keep the value saved by a state that is being left, or else the value the property has now.
                Restorable r;
                r.state = s;
                r.object = a.object;
                r.name = a.name;
                auto saved = std::find_if(exitedRestorables.cbegin(), exitedRestorables.cend(), matches);
                if (saved != exitedRestorables.cend()) {
                    r.value = saved->value;
                } else {
                    auto active = std::find_if(restorables.cbegin(), restorables.cend(), matches);
                    r.value = active != restorables.cend() ? active->value : a.object->property(a.name.constData());
                }
                restorables.append(r);
            } else {
                restorables.erase(std::remove_if(restorables.begin(), restorables.end(), matches), restorables.end());
            }
        }
        for (const Assignment &a : std::as_const(immediate))
            a.write();

        s->onEntry(event);
        if (!guard)
            return;
        emit s->entered();
        if (!guard)
            return;
        s->setActive(true);
        if (!guard)
            return;

        if (isFinal(s)) {
            QState *parent = parentOf(s);
            if (parent == q) {
                finished = true;
            } else if (parent) {
                emit parent->finished();
                if (!guard)
                    return;
                QState *grandParent = parentOf(parent);
                if (grandParent && isParallel(grandParent) && isInFinalState(grandParent)) {
                    if (grandParent == q)
                        finished = true;
                    else
                        emit grandParent->finished();
                    if (!guard)
                        return;
                }
            }
        }
    }
    for (QAbstractState *s : entrySet) {
        auto *state = qobject_cast<QState *>(s);
        if (state && configuration.contains(s) && animationsForState.value(s).isEmpty())
            emit state->propertiesAssigned();
        if (!guard)
            return;
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Properties and animations

QList<QStateMachinePrivate::Restorable>
QStateMachinePrivate::computePendingRestorables(const QList<QAbstractState *> &exitSet) const {
    QList<Restorable> pending;
    for (const Restorable &r : restorables) {
        if (!containsPointer(exitSet, r.state) || !r.object)
            continue;
        const bool keptByOther = std::any_of(restorables.cbegin(), restorables.cend(), [&](const Restorable &o) {
            return o.object == r.object && o.name == r.name && !containsPointer(exitSet, o.state);
        });
        const bool alreadyPending = std::any_of(pending.cbegin(), pending.cend(), [&](const Restorable &o) {
            return o.object == r.object && o.name == r.name;
        });
        if (!keptByOther && !alreadyPending)
            pending.append(r);
    }
    return pending;
}

QHash<QAbstractState *, QList<QStateMachinePrivate::Assignment>>
QStateMachinePrivate::computePropertyAssignments(const QList<QAbstractState *> &entrySet,
                                                 QList<Restorable> &pending) const {
    QHash<QAbstractState *, QList<Assignment>> result;
    for (QAbstractState *s : entrySet) {
        auto *state = qobject_cast<QState *>(s);
        if (!state)
            continue;
        for (const QState::Assignment &qa : std::as_const(state->m_assignments)) {
            if (!qa.object)
                continue;
            pending.erase(
                std::remove_if(pending.begin(), pending.end(),
                               [&qa](const Restorable &r) { return r.object == qa.object && r.name == qa.name; }),
                pending.end());
            Assignment a;
            a.object = qa.object;
            a.name = qa.name;
            a.value = qa.value;
            result[s].append(a);
        }
    }
    return result;
}

bool QStateMachinePrivate::hasRestorable(const QAbstractState *state, const QObject *object,
                                         const QByteArray &name) const {
    return std::any_of(restorables.cbegin(), restorables.cend(),
                       [&](const Restorable &r) { return r.state == state && r.object == object && r.name == name; });
}

QList<QAbstractAnimation *> QStateMachinePrivate::selectAnimations(const QList<Transition> &enabled) const {
    QList<QAbstractAnimation *> result;
    if (!animated)
        return result;
    for (const Transition &t : enabled) {
        if (!t.transition)
            continue;
        for (QAbstractAnimation *a : t.transition->animations())
            if (!containsPointer(result, a))
                result.append(a);
    }
    for (const QPointer<QAbstractAnimation> &a : defaultAnimations)
        if (a && !containsPointer(result, a.data()))
            result.append(a.data());
    return result;
}

QList<QStateMachinePrivate::Assignment>
QStateMachinePrivate::initializeAnimations(QAbstractState *state, const QList<QAbstractAnimation *> &animations,
                                           const QList<Assignment> &assignments) {
    QList<Assignment> immediate;
    QList<QAbstractAnimation *> toStart;
    for (const Assignment &a : assignments) {
        QPropertyAnimation *match = nullptr;
        for (QAbstractAnimation *animation : animations) {
            QList<QPropertyAnimation *> candidates;
            collectPropertyAnimations(animation, candidates);
            for (QPropertyAnimation *p : std::as_const(candidates)) {
                if (p->targetObject() == a.object.data() && p->propertyName() == a.name && !animationInfo.contains(p)) {
                    match = p;
                    break;
                }
            }
            if (match)
                break;
        }
        if (!match) {
            immediate.append(a);
            continue;
        }
        AnimationInfo info;
        info.state = state;
        info.topLevel = topLevelAnimation(match);
        info.assignment = a;
        info.resetEndValue = !match->endValue().isValid();
        match->setEndValue(a.value);
        animationInfo.insert(match, info);
        animationsForState[state].append(match);
        if (!containsPointer(toStart, info.topLevel))
            toStart.append(info.topLevel);
    }
    for (QAbstractAnimation *top : std::as_const(toStart)) {
        if (!animationConnections.contains(top)) {
            QPointer<QAbstractAnimation> guarded(top);
            animationConnections.insert(top, QObject::connect(top, &QAbstractAnimation::finished, q, [this, guarded] {
                                            if (guarded)
                                                animationFinished(guarded.data());
                                        }));
        }
        if (top->state() != QAbstractAnimation::Stopped)
            top->stop();
        top->start();
    }
    return immediate;
}

void QStateMachinePrivate::stopAnimations(QAbstractState *state,
                                          const QHash<QAbstractState *, QList<Assignment>> &assignments) {
    const QList<QAbstractAnimation *> animations = animationsForState.take(state);
    for (QAbstractAnimation *animation : animations) {
        const AnimationInfo info = animationInfo.take(animation);
        if (info.topLevel) {
            QObject::disconnect(animationConnections.take(info.topLevel));
            info.topLevel->stop();
        }
        if (info.resetEndValue)
            if (auto *variant = qobject_cast<QVariantAnimation *>(animation))
                variant->setEndValue(QVariant());
        // A property that no entered state sets gets the value it was heading for.
        bool assignedAgain = false;
        for (auto it = assignments.cbegin(); it != assignments.cend() && !assignedAgain; ++it)
            for (const Assignment &a : it.value())
                if (a.object == info.assignment.object && a.name == info.assignment.name)
                    assignedAgain = true;
        if (!assignedAgain)
            info.assignment.write();
    }
}

void QStateMachinePrivate::animationFinished(QAbstractAnimation *topLevel) {
    QObject::disconnect(animationConnections.take(topLevel));
    QList<QAbstractAnimation *> done;
    for (auto it = animationInfo.cbegin(); it != animationInfo.cend(); ++it)
        if (it.value().topLevel == topLevel)
            done.append(it.key());
    QList<QState *> completed;
    for (QAbstractAnimation *animation : std::as_const(done)) {
        const AnimationInfo info = animationInfo.take(animation);
        if (info.resetEndValue)
            if (auto *variant = qobject_cast<QVariantAnimation *>(animation))
                variant->setEndValue(QVariant());
        QList<QAbstractAnimation *> &list = animationsForState[info.state];
        list.removeAll(animation);
        if (list.isEmpty()) {
            animationsForState.remove(info.state);
            if (auto *s = qobject_cast<QState *>(info.state); s && !completed.contains(s))
                completed.append(s);
        }
    }
    QPointer<QStateMachine> guard(q);
    for (QState *s : std::as_const(completed)) {
        emit s->propertiesAssigned();
        if (!guard)
            return;
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Errors

void QStateMachinePrivate::setError(QStateMachine::Error code, QAbstractState *context) {
    error = code;
    errorContext = context;
    const QString name = context ? context->objectName() : QString();
    switch (code) {
    case QStateMachine::NoError:
        errorString.clear();
        break;
    case QStateMachine::NoInitialStateError:
        errorString = QStringLiteral("Missing initial state in compound state '%1'").arg(name);
        break;
    case QStateMachine::NoDefaultStateInHistoryStateError:
        errorString = QStringLiteral("Missing default state in history state '%1'").arg(name);
        break;
    case QStateMachine::NoCommonAncestorForTransitionError:
        errorString =
            QStringLiteral("No common ancestor for targets and source of transition from state '%1'").arg(name);
        break;
    case QStateMachine::StateMachineChildModeSetToParallelError:
        errorString = QStringLiteral("Child mode of state machine '%1' is not 'ExclusiveStates'.").arg(name);
        break;
    }
}

void QStateMachinePrivate::handleError() {
    if (!errorContext || runState != Running)
        return;
    QAbstractState *context = errorContext;
    errorContext = nullptr;
    QAbstractState *errorState = nullptr;
    for (QAbstractState *s = context; s; s = parentOf(s)) {
        if (auto *st = qobject_cast<QState *>(s); st && st->errorState() && belongsToMachine(st->errorState())) {
            errorState = st->errorState();
            break;
        }
        if (s == q)
            break;
    }
    if (!errorState || errorState == context) {
        qWarning("Unrecoverable error detected in running state machine: %s", qPrintable(errorString));
        stopRequested = true;
        if (!processing)
            stopNow();
        return;
    }
    Transition t;
    t.source = q;
    t.targets = {errorState};
    t.domain = q;
    processing = true;
    q->beginMicrostep(nullptr);
    microstep(nullptr, {t});
    q->endMicrostep(nullptr);
    processing = false;
}

// ---------------------------------------------------------------------------------------------------------------
// Queues

void QStateMachinePrivate::postInternalEvent(QEvent *event) {
    std::lock_guard<std::mutex> lock(queueMutex);
    internalQueue.append(event);
}

void QStateMachinePrivate::postExternalEvent(QEvent *event) {
    std::lock_guard<std::mutex> lock(queueMutex);
    externalQueue.append(event);
}

QEvent *QStateMachinePrivate::dequeueInternalEvent() {
    std::lock_guard<std::mutex> lock(queueMutex);
    return internalQueue.isEmpty() ? nullptr : internalQueue.takeFirst();
}

QEvent *QStateMachinePrivate::dequeueExternalEvent() {
    std::lock_guard<std::mutex> lock(queueMutex);
    return externalQueue.isEmpty() ? nullptr : externalQueue.takeFirst();
}

void QStateMachinePrivate::clearQueues() {
    QList<QEvent *> doomed;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        doomed = internalQueue + externalQueue;
        internalQueue.clear();
        externalQueue.clear();
    }
    qDeleteAll(doomed);
}

void QStateMachinePrivate::cancelAllDelayedEvents() {
    QHash<int, DelayedEvent> doomed;
    {
        std::lock_guard<std::mutex> lock(delayedMutex);
        doomed.swap(delayedEvents);
        delayedIdForTimer.clear();
    }
    for (const DelayedEvent &delayed : std::as_const(doomed)) {
        if (delayed.timerId)
            q->killTimer(delayed.timerId);
        delete delayed.event;
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Registering transitions

bool QStateMachinePrivate::isActive(const QAbstractState *state) const {
    if (state == q)
        return this->runState == Running;
    return configuration.contains(const_cast<QAbstractState *>(state));
}

void QStateMachinePrivate::registerTransitions(QAbstractState *state) {
    auto *s = qobject_cast<QState *>(state);
    if (!s)
        return;
    for (QAbstractTransition *t : transitions(s))
        registerTransition(t);
}

void QStateMachinePrivate::unregisterTransitions(QAbstractState *state) {
    auto *s = qobject_cast<QState *>(state);
    if (!s)
        return;
    for (QAbstractTransition *t : transitions(s))
        unregisterTransition(t);
}

void QStateMachinePrivate::registerTransition(QAbstractTransition *transition) {
    if (auto *signal = qobject_cast<QSignalTransition *>(transition))
        registerSignalTransition(signal);
    else if (auto *event = qobject_cast<QEventTransition *>(transition))
        registerEventTransition(event);
}

void QStateMachinePrivate::unregisterTransition(QAbstractTransition *transition) {
    if (auto *signal = qobject_cast<QSignalTransition *>(transition))
        unregisterSignalTransition(signal);
    else if (auto *event = qobject_cast<QEventTransition *>(transition))
        unregisterEventTransition(event);
}

void QStateMachinePrivate::unregisterAllTransitions() {
    unregisterTransitions(q);
    for (QAbstractState *s : std::as_const(configuration))
        unregisterTransitions(s);
}

void QStateMachinePrivate::maybeRegister(QAbstractTransition *transition) {
    QState *source = transition->sourceState();
    if (runState == Running && source && isActive(source))
        registerTransition(transition);
}

void QStateMachinePrivate::registerSignalTransition(QSignalTransition *transition) {
    if (transition->m_registeredWith == q)
        return;
    if (transition->m_registeredWith)
        unregisterSignalTransition(transition);
    QObject *sender = transition->m_sender.data();
    if (!sender)
        return;
    const bool byId = transition->m_signalIndex < 0 && static_cast<bool>(transition->m_connector);
    if (!byId && transition->m_signalIndex < 0)
        return;
    for (SignalRegistration &r : signalRegistrations) {
        if (r.sender == sender && r.byId == byId &&
            (byId ? r.signalId == transition->m_signalId : r.signalIndex == transition->m_signalIndex)) {
            ++r.refs;
            transition->m_registeredWith = q;
            return;
        }
    }
    SignalRegistration r;
    r.sender = sender;
    r.byId = byId;
    r.signalIndex = transition->m_signalIndex;
    r.signalId = transition->m_signalId;
    r.refs = 1;
    QPointer<QObject> guardedSender(sender);
    if (byId) {
        const QtPrivate::SignalId id = transition->m_signalId;
        r.connection = transition->m_connector(q, [this, guardedSender, id](const QList<QVariant> &arguments) {
            handleTransitionSignal(guardedSender.data(), -1, true, id, arguments);
        });
    } else {
        const QMetaMethod method = sender->metaObject()->method(transition->m_signalIndex);
        std::vector<QMetaType> types;
        types.reserve(static_cast<std::size_t>(std::max(0, method.parameterCount())));
        for (int i = 0; i < method.parameterCount(); ++i)
            types.push_back(method.parameterMetaType(i));
        const int index = transition->m_signalIndex;
        r.connection = QtPrivate::Access::connectFunction(
            sender, method, q, [this, guardedSender, index, types](void *const *argv) {
                QList<QVariant> arguments;
                for (std::size_t i = 0; i < types.size(); ++i)
                    arguments.append(types[i].isValid() ? QVariant(types[i], argv[i]) : QVariant());
                handleTransitionSignal(guardedSender.data(), index, false, QtPrivate::SignalId(), arguments);
            });
    }
    if (!r.connection)
        return;
    signalRegistrations.append(r);
    transition->m_registeredWith = q;
}

void QStateMachinePrivate::unregisterSignalTransition(QSignalTransition *transition) {
    if (transition->m_registeredWith != q)
        return;
    transition->m_registeredWith = nullptr;
    const bool byId = transition->m_signalIndex < 0 && static_cast<bool>(transition->m_connector);
    for (int i = 0; i < signalRegistrations.size(); ++i) {
        SignalRegistration &r = signalRegistrations[i];
        if (r.sender != transition->m_sender || r.byId != byId)
            continue;
        if (byId ? !(r.signalId == transition->m_signalId) : r.signalIndex != transition->m_signalIndex)
            continue;
        if (--r.refs == 0) {
            QObject::disconnect(r.connection);
            signalRegistrations.removeAt(i);
        }
        return;
    }
}

void QStateMachinePrivate::handleTransitionSignal(QObject *sender, int signalIndex, bool byId,
                                                  const QtPrivate::SignalId &id, const QList<QVariant> &arguments) {
    auto *event = new QStateMachine::SignalEvent(sender, signalIndex, arguments);
    event->m_byId = byId;
    event->m_signalId = id;
    postInternalEvent(event);
    processEvents(DirectProcessing);
}

void QStateMachinePrivate::registerEventTransition(QEventTransition *transition) {
    if (transition->m_registeredWith == q)
        return;
    if (transition->m_registeredWith)
        unregisterEventTransition(transition);
    QObject *object = transition->m_object.data();
    if (!object || transition->m_eventType == QEvent::None)
        return;
    QHash<int, int> &types = eventFilters[object];
    if (types.isEmpty())
        object->installEventFilter(q);
    ++types[static_cast<int>(transition->m_eventType)];
    transition->m_registeredWith = q;
    transition->m_registeredObject = object;
    transition->m_registeredType = transition->m_eventType;
}

void QStateMachinePrivate::unregisterEventTransition(QEventTransition *transition) {
    if (transition->m_registeredWith != q)
        return;
    transition->m_registeredWith = nullptr;
    QObject *object = transition->m_registeredObject;
    transition->m_registeredObject = nullptr;
    auto it = eventFilters.find(object);
    if (it == eventFilters.end())
        return;
    const int type = static_cast<int>(transition->m_registeredType);
    if (--(*it)[type] <= 0)
        it->remove(type);
    if (it->isEmpty()) {
        eventFilters.erase(it);
        if (transition->m_object == object && object)
            object->removeEventFilter(q);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// QStateMachine

/*!
    \class QStateMachine
    \inmodule NtStateMachine
    \since 4.6
    \brief The QStateMachine class provides a hierarchical finite state machine.

    A state machine is a tree of states: QState, QFinalState and QHistoryState objects whose parent is the
    machine or another state. Transitions (QSignalTransition, QEventTransition or a subclass of
    QAbstractTransition of your own) take the machine from state to state. The machine starts in its
    initial state; start() enters it from the event loop:

    \code
    QStateMachine machine;
    auto *off = new QState(&machine);
    auto *on = new QState(&machine);
    off->addTransition(button, &QPushButton::clicked, on);
    on->addTransition(button, &QPushButton::clicked, off);
    on->assignProperty(lamp, "lit", true);
    off->assignProperty(lamp, "lit", false);
    machine.setInitialState(off);
    machine.start();
    \endcode

    The machine follows the algorithm of the W3C SCXML recommendation: when an event arrives it selects the
    transitions of the active states that accept it, the innermost first, removes those that conflict,
    exits the states that the transitions leave, runs the transitions and enters their targets. After each
    step it takes the transitions that need no event (those whose eventTest() accepts \c nullptr, such as
    the one QState::addTransition(QAbstractState *) makes) before it takes the next event. Events posted
    with HighPriority, and the events of signal and event transitions, go before those posted with
    NormalPriority.

    A state can set properties of objects when it is entered, with QState::assignProperty(). With the
    RestoreProperties policy (setGlobalRestorePolicy()) a property goes back to its earlier value when no
    active state sets it any more. When the machine is animated (the default) and a QPropertyAnimation of
    the transition, or a default animation, animates the property, the machine animates it to its new value
    instead of setting it at once; QState::propertiesAssigned() is emitted when the values have been reached.

    The signal transitions of a state are connected while the state is active, and the machine is an event
    filter of the objects that its active event transitions watch. A signal of the machine's thread is
    handled at once, inside the emission; one of another thread is handled in the machine's thread.

    \differences
    When the machine reaches a top-level final state it emits finished() and runningChanged(), then exits
    the states that are still active, as an SCXML interpreter does, so configuration() is empty afterwards.
    The error state of a state is entered by a transition from the machine itself, which exits every active
    state. There are no \c QKeyEventTransition and \c QMouseEventTransition classes and no QML types.
    postEvent() and postDelayedEvent() may be called from any thread.
    \enddifferences

    \sa QState, QAbstractTransition, QScxmlStateMachine
*/

/*!
    \class QStateMachine::SignalEvent
    \inmodule NtStateMachine
    \since 4.6
    \brief The SignalEvent class represents the emission of a signal for a QSignalTransition.

    The machine posts one when a signal that a signal transition of an active state watches is emitted. Its
    type is \c QEvent::StateMachineSignal.

    \differences
    A signal of a class that ntmoc did not see has the index -1.
    \enddifferences

    \sa QSignalTransition::onTransition()
*/

/*!
    Constructs an event for the signal with the index \a signalIndex of \a sender, emitted with
    \a arguments.
*/
QStateMachine::SignalEvent::SignalEvent(QObject *sender, int signalIndex, const QList<QVariant> &arguments)
    : QEvent(QEvent::StateMachineSignal), m_sender(sender), m_signalIndex(signalIndex), m_arguments(arguments) {}

/*!
    Destroys the event.
*/
QStateMachine::SignalEvent::~SignalEvent() = default;

/*!
    \reimp
*/
QEvent *QStateMachine::SignalEvent::clone() const { return new SignalEvent(*this); }

/*!
    \class QStateMachine::WrappedEvent
    \inmodule NtStateMachine
    \since 4.6
    \brief The WrappedEvent class carries an event that was sent to an object for a QEventTransition.

    The machine posts one when an object that an event transition of an active state watches gets an event of
    the transition's type. Its type is \c QEvent::StateMachineWrapped.

    \differences
    The wrapped event is a copy, made with QEvent::clone().
    \enddifferences

    \sa QEventTransition::onTransition()
*/

/*!
    Constructs a wrapper for \a event, sent to \a object. The wrapper takes ownership of \a event.
*/
QStateMachine::WrappedEvent::WrappedEvent(QObject *object, QEvent *event)
    : QEvent(QEvent::StateMachineWrapped), m_object(object), m_event(event) {}

/*!
    Destroys the wrapper and the event it carries.
*/
QStateMachine::WrappedEvent::~WrappedEvent() { delete m_event; }

/*!
    \reimp
*/
QEvent *QStateMachine::WrappedEvent::clone() const {
    return new WrappedEvent(m_object, m_event ? m_event->clone() : nullptr);
}

/*!
    \enum QStateMachine::EventPriority

    This enum says where postEvent() queues an event.

    \value NormalPriority The event goes into the external queue, after the events already there.
    \value HighPriority The event goes into the internal queue, which is emptied before the external one.
*/

/*!
    \enum QStateMachine::Error

    This enum describes the errors the machine can run into.

    \value NoError No error has occurred.
    \value NoInitialStateError A compound state, or the machine, has no initial state.
    \value NoDefaultStateInHistoryStateError A history state without history has no default state.
    \value NoCommonAncestorForTransitionError The source and targets of a transition are not in the same machine.
    \value StateMachineChildModeSetToParallelError The child mode of the machine is ParallelStates.
*/

/*!
    Constructs a state machine with the given \a parent.
*/
QStateMachine::QStateMachine(QObject *parent)
    : QState(QState::ExclusiveStates, nullptr), d(std::make_unique<QStateMachinePrivate>(this)) {
    setParent(parent);
}

/*!
    \since 5.0

    Constructs a state machine with the child mode \a childMode and the given \a parent. A machine whose
    child mode is ParallelStates does not start.
*/
QStateMachine::QStateMachine(QState::ChildMode childMode, QObject *parent)
    : QState(childMode, nullptr), d(std::make_unique<QStateMachinePrivate>(this)) {
    setParent(parent);
}

/*!
    Destroys the state machine. Its states and transitions are its children and are destroyed with it.
*/
QStateMachine::~QStateMachine() {
    d->runState = QStateMachinePrivate::NotRunning;
    for (auto it = d->animationConnections.cbegin(); it != d->animationConnections.cend(); ++it)
        QObject::disconnect(it.value());
    d->animationConnections.clear();
    d->unregisterAllTransitions();
    for (const QStateMachinePrivate::SignalRegistration &r : std::as_const(d->signalRegistrations))
        QObject::disconnect(r.connection);
    d->signalRegistrations.clear();
    for (auto it = d->eventFilters.cbegin(); it != d->eventFilters.cend(); ++it)
        if (it.key())
            it.key()->removeEventFilter(this);
    d->eventFilters.clear();
    d->cancelAllDelayedEvents();
    // Destroy the states and transitions while the machine can still answer them.
    QList<QPointer<QObject>> doomed;
    for (QObject *child : children())
        doomed.append(child);
    for (const QPointer<QObject> &child : std::as_const(doomed))
        delete child.data();
}

/*!
    Adds \a state to the top level of the machine by making the machine its parent. A state of another
    machine is moved; a state that already belongs to this machine is left where it is.

    \sa removeState(), QState::setInitialState()
*/
void QStateMachine::addState(QAbstractState *state) {
    if (!state) {
        qWarning("QStateMachine::addState: cannot add null state");
        return;
    }
    if (d->belongsToMachine(state)) {
        qWarning("QStateMachine::addState: state has already been added to this machine");
        return;
    }
    state->setParent(this);
}

/*!
    Removes \a state from the machine. The state is not deleted; its parent becomes \c nullptr.

    \sa addState()
*/
void QStateMachine::removeState(QAbstractState *state) {
    if (!state) {
        qWarning("QStateMachine::removeState: cannot remove null state");
        return;
    }
    if (state->machine() != this) {
        qWarning("QStateMachine::removeState: state %p's machine (%p) is different from this machine (%p)",
                 static_cast<void *>(state), static_cast<void *>(state->machine()), static_cast<void *>(this));
        return;
    }
    state->setParent(nullptr);
}

/*!
    Returns the last error that occurred.

    \sa errorString(), clearError()
*/
QStateMachine::Error QStateMachine::error() const { return d->error; }

/*!
    Returns the text of the last error, or an empty string.
*/
QString QStateMachine::errorString() const { return d->errorString; }

/*!
    Clears the error and its text.

    \sa error()
*/
void QStateMachine::clearError() {
    d->error = NoError;
    d->errorString.clear();
    d->errorContext = nullptr;
}

/*!
    \since 5.4

    Returns \c true if the machine is running.

    \sa start(), stop()
*/
bool QStateMachine::isRunning() const { return d->runState == QStateMachinePrivate::Running; }

/*!
    Returns \c true if property assignments are animated.
*/
bool QStateMachine::isAnimated() const { return d->animated; }

/*!
    Sets whether property assignments are animated to \a enabled.
*/
void QStateMachine::setAnimated(bool enabled) { d->animated = enabled; }

/*!
    Adds \a animation as a default animation: it animates the properties it targets when a state sets them
    and the transition has no animation of its own for them.

    \sa removeDefaultAnimation(), QAbstractTransition::addAnimation()
*/
void QStateMachine::addDefaultAnimation(QAbstractAnimation *animation) {
    if (!animation) {
        qWarning("QStateMachine::addDefaultAnimation: cannot add null animation");
        return;
    }
    d->defaultAnimations.append(animation);
}

/*!
    Returns the default animations.
*/
QList<QAbstractAnimation *> QStateMachine::defaultAnimations() const {
    QList<QAbstractAnimation *> result;
    for (const QPointer<QAbstractAnimation> &a : std::as_const(d->defaultAnimations))
        if (a)
            result.append(a.data());
    return result;
}

/*!
    Removes \a animation from the default animations.
*/
void QStateMachine::removeDefaultAnimation(QAbstractAnimation *animation) {
    d->defaultAnimations.removeAll(QPointer<QAbstractAnimation>(animation));
}

/*!
    Returns \c true if properties go back to their earlier values when no active state sets them. The default is
    QState::DontRestoreProperties; otherwise returns \c false.
*/
QState::RestorePolicy QStateMachine::globalRestorePolicy() const { return d->restorePolicy; }

/*!
    Sets the restore policy of the machine to \a restorePolicy.

    \sa globalRestorePolicy()
*/
void QStateMachine::setGlobalRestorePolicy(QState::RestorePolicy restorePolicy) { d->restorePolicy = restorePolicy; }

/*!
    Posts \a event to the machine, with \a priority. The machine takes ownership of the event and handles it
    from the event loop. An event posted after start() but before the machine has started is handled once it
    has; one posted to a machine that is not running is deleted, with a warning. This function may be called
    from any thread.

    \sa postDelayedEvent()
*/
void QStateMachine::postEvent(QEvent *event, EventPriority priority) {
    if (!event) {
        qWarning("QStateMachine::postEvent: cannot post null event");
        return;
    }
    if (d->runState == QStateMachinePrivate::NotRunning) {
        qWarning("QStateMachine::postEvent: cannot post event when the state machine is not running");
        delete event;
        return;
    }
    if (priority == HighPriority)
        d->postInternalEvent(event);
    else
        d->postExternalEvent(event);
    d->processEvents(QStateMachinePrivate::QueuedProcessing);
}

/*!
    Posts \a event to the machine after \a delay milliseconds and returns an identifier for cancelDelayedEvent(),
    or -1 if the machine is not running or \a delay is negative (the event is then deleted). The machine takes
    ownership of the event. This function may be called from any thread.

    \sa postEvent(), cancelDelayedEvent()
*/
int QStateMachine::postDelayedEvent(QEvent *event, int delay) {
    if (!event) {
        qWarning("QStateMachine::postDelayedEvent: cannot post null event");
        return -1;
    }
    if (delay < 0) {
        qWarning("QStateMachine::postDelayedEvent: delay cannot be negative");
        delete event;
        return -1;
    }
    if (d->runState != QStateMachinePrivate::Running) {
        qWarning("QStateMachine::postDelayedEvent: cannot post event when the state machine is not running");
        delete event;
        return -1;
    }
    std::lock_guard<std::mutex> lock(d->delayedMutex);
    const int id = d->nextDelayedId++;
    QStateMachinePrivate::DelayedEvent delayed;
    delayed.event = event;
    if (QThread::currentThread() == thread()) {
        delayed.timerId = startTimer(delay);
        d->delayedIdForTimer.insert(delayed.timerId, id);
    } else {
        QCoreApplication::postEvent(this, new ArmDelayedEvent(id, delay));
    }
    d->delayedEvents.insert(id, delayed);
    return id;
}

/*!
    \overload
    \since 6.0

    Posts \a event after \a delay.
*/
int QStateMachine::postDelayedEvent(QEvent *event, std::chrono::milliseconds delay) {
    return postDelayedEvent(event, static_cast<int>(delay.count()));
}

/*!
    Cancels the delayed event with the identifier \a id, returned by postDelayedEvent(), and deletes it.
    Returns \c true if the event was still waiting.
*/
bool QStateMachine::cancelDelayedEvent(int id) {
    QStateMachinePrivate::DelayedEvent delayed;
    {
        std::lock_guard<std::mutex> lock(d->delayedMutex);
        auto it = d->delayedEvents.find(id);
        if (it == d->delayedEvents.end())
            return false;
        delayed = it.value();
        d->delayedEvents.erase(it);
        if (delayed.timerId)
            d->delayedIdForTimer.remove(delayed.timerId);
    }
    if (delayed.timerId) {
        if (QThread::currentThread() == thread())
            killTimer(delayed.timerId);
        else
            QMetaObject::invokeMethod(
                this, [this, timer = delayed.timerId] { killTimer(timer); }, Qt::QueuedConnection);
    }
    delete delayed.event;
    return true;
}

/*!
    Returns the states that are active: the atomic states the machine is in and all their ancestors below the
    machine.

    \sa QAbstractState::active
*/
QSet<QAbstractState *> QStateMachine::configuration() const { return d->configuration; }

/*!
    \reimp

    Wraps the events that the active event transitions watch and handles them; the event goes on to
    \a watched unchanged.
*/
bool QStateMachine::eventFilter(QObject *watched, QEvent *event) {
    auto it = d->eventFilters.constFind(watched);
    if (it != d->eventFilters.cend() && it->value(static_cast<int>(event->type())) > 0) {
        d->postInternalEvent(new WrappedEvent(watched, event->clone()));
        d->processEvents(QStateMachinePrivate::DirectProcessing);
    }
    return QState::eventFilter(watched, event);
}

/*!
    Starts the machine: from the event loop, it enters its initial state and emits started(). A machine
    without an initial state, or whose child mode is ParallelStates, does not start; error() says why.

    \sa stop(), started(), isRunning()
*/
void QStateMachine::start() {
    switch (d->runState) {
    case QStateMachinePrivate::NotRunning:
        d->runState = QStateMachinePrivate::Starting;
        QCoreApplication::postEvent(this, new QEvent(startEventType()));
        break;
    case QStateMachinePrivate::Starting:
    case QStateMachinePrivate::Running:
        qWarning("QStateMachine::start(): already running");
        break;
    }
}

/*!
    Stops the machine from the event loop and emits stopped(). The active states stay as they are; pending
    and delayed events are deleted.

    \sa start(), stopped()
*/
void QStateMachine::stop() {
    switch (d->runState) {
    case QStateMachinePrivate::NotRunning:
        break;
    case QStateMachinePrivate::Starting:
    case QStateMachinePrivate::Running:
        d->stopRequested = true;
        d->scheduleProcessing();
        break;
    }
}

/*!
    \since 5.4

    Starts the machine if \a running is \c true and stops it otherwise.

    \sa start(), stop()
*/
void QStateMachine::setRunning(bool running) {
    if (running)
        start();
    else
        stop();
}

/*!
    \reimp

    A machine that is a state of another machine is started when the state is entered, with \a event.
*/
void QStateMachine::onEntry(QEvent *event) {
    start();
    QState::onEntry(event);
}

/*!
    \reimp

    A machine that is a state of another machine is stopped when the state is exited, with \a event.
*/
void QStateMachine::onExit(QEvent *event) {
    stop();
    QState::onExit(event);
}

/*!
    This function is called when the machine starts to look for the transitions that \a event enables
    (\c nullptr for eventless transitions). The default implementation does nothing.

    \sa endSelectTransitions()
*/
void QStateMachine::beginSelectTransitions(QEvent *event) { (void)event; }

/*!
    This function is called when the machine has selected the transitions that \a event enables. The default
    implementation does nothing.

    \sa beginSelectTransitions()
*/
void QStateMachine::endSelectTransitions(QEvent *event) { (void)event; }

/*!
    This function is called before the machine takes a step for \a event (\c nullptr for the initial step and
    eventless transitions). The default implementation does nothing.

    \sa endMicrostep()
*/
void QStateMachine::beginMicrostep(QEvent *event) { (void)event; }

/*!
    This function is called after the machine has taken a step for \a event. The default implementation does
    nothing.

    \sa beginMicrostep()
*/
void QStateMachine::endMicrostep(QEvent *event) { (void)event; }

/*!
    \reimp
*/
bool QStateMachine::event(QEvent *e) {
    if (e->type() == startEventType()) {
        d->start();
        return true;
    }
    if (e->type() == processEventType()) {
        d->processingScheduled = false;
        if (d->stopRequested && d->runState == QStateMachinePrivate::Starting) {
            d->runState = QStateMachinePrivate::NotRunning;
            d->stopRequested = false;
            return true;
        }
        if (d->stopRequested && d->runState == QStateMachinePrivate::Running && !d->processing) {
            d->stopNow();
            return true;
        }
        d->processQueuedEvents();
        return true;
    }
    if (e->type() == ArmDelayedEvent::type()) {
        auto *arm = static_cast<ArmDelayedEvent *>(e);
        std::lock_guard<std::mutex> lock(d->delayedMutex);
        auto it = d->delayedEvents.find(arm->id);
        if (it != d->delayedEvents.end() && !it->timerId) {
            it->timerId = startTimer(arm->delay);
            d->delayedIdForTimer.insert(it->timerId, arm->id);
        }
        return true;
    }
    return QState::event(e);
}

/*!
    \reimp

    Posts the delayed event whose timer \a event has fired.
*/
void QStateMachine::timerEvent(QTimerEvent *event) {
    QEvent *delayed = nullptr;
    {
        std::lock_guard<std::mutex> lock(d->delayedMutex);
        auto it = d->delayedIdForTimer.find(event->timerId());
        if (it == d->delayedIdForTimer.end()) {
            QState::timerEvent(event);
            return;
        }
        const int id = it.value();
        d->delayedIdForTimer.erase(it);
        delayed = d->delayedEvents.take(id).event;
    }
    killTimer(event->timerId());
    if (!delayed)
        return;
    if (d->runState != QStateMachinePrivate::Running) {
        delete delayed;
        return;
    }
    d->postExternalEvent(delayed);
    d->processEvents(QStateMachinePrivate::DirectProcessing);
}

#include "moc_qstatemachine.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
