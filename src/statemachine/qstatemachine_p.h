// MIT License - see LICENSE
#pragma once

// The state machine algorithm of Nt State Machine. It follows the algorithm of the W3C SCXML recommendation
// (appendix D, "Algorithm for SCXML Interpretation"): eventless transitions first, then the internal queue, then
// the external queue, with exit sets, entry sets, history and the removal of conflicting transitions as written
// there. Property assignments, their restoration and their animations are those of Qt's QStateMachine.

#include <QAbstractAnimation>
#include <QAbstractState>
#include <QAbstractTransition>
#include <QFinalState>
#include <QHash>
#include <QHistoryState>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QSignalTransition>
#include <QState>
#include <QStateMachine>

#include <atomic>
#include <functional>
#include <mutex>

class QEventTransition;

// The transition that QState::addTransition(QAbstractState *) makes.
QAbstractTransition *qt_newUnconditionalTransition(QAbstractState *target);

class QStateMachinePrivate {
public:
    explicit QStateMachinePrivate(QStateMachine *q);
    ~QStateMachinePrivate();

    static QStateMachinePrivate *get(QStateMachine *machine) { return machine ? machine->d.get() : nullptr; }

    enum State { NotRunning, Starting, Running };
    enum ProcessingMode { DirectProcessing, QueuedProcessing };

    // A transition as the algorithm sees it: a QAbstractTransition, or one that the machine makes up (the
    // initial transition, the transition to an error state, the default transition of a history state).
    struct Transition {
        QAbstractTransition *transition = nullptr;
        QState *source = nullptr;
        QList<QAbstractState *> targets;
        bool internal = false;
        QState *domain = nullptr; // set for the transitions that the machine makes up
    };

    struct Assignment {
        QPointer<QObject> object;
        QByteArray name;
        QVariant value;
        bool explicitlySet = true; // false for a property that is restored
        void write() const;
    };

    struct Restorable {
        QAbstractState *state = nullptr;
        QPointer<QObject> object;
        QByteArray name;
        QVariant value;
    };

    struct AnimationInfo {
        QAbstractState *state = nullptr;
        QAbstractAnimation *topLevel = nullptr;
        Assignment assignment;
        bool resetEndValue = false;
    };

    struct SignalRegistration {
        QPointer<QObject> sender;
        int signalIndex = -1;
        bool byId = false;
        QtPrivate::SignalId signalId;
        QMetaObject::Connection connection;
        int refs = 0;
    };

    // Tree helpers. The machine is the root; a nested machine is an atomic state of its parent machine.
    QList<QAbstractState *> childStates(const QState *state) const;
    static QList<QHistoryState *> historyStates(const QState *state);
    static QList<QAbstractTransition *> transitions(const QState *state);
    bool isAtomic(const QAbstractState *state) const;
    bool isCompound(const QAbstractState *state) const;
    bool isParallel(const QAbstractState *state) const;
    static bool isFinal(const QAbstractState *state);
    QState *parentOf(const QAbstractState *state) const;
    QList<QState *> properAncestors(const QAbstractState *state, const QState *upTo) const;
    bool isDescendant(const QAbstractState *state, const QAbstractState *ancestor) const;
    bool belongsToMachine(const QAbstractState *state) const;
    QList<int> documentPath(const QAbstractState *state) const;
    void sortEntryOrder(QList<QAbstractState *> &states) const;
    void sortExitOrder(QList<QAbstractState *> &states) const;
    bool isInFinalState(const QAbstractState *state) const;

    // The algorithm.
    void start();
    void processEvents(ProcessingMode mode);
    void scheduleProcessing();
    void processQueuedEvents();
    QList<Transition> selectTransitions(QEvent *event);
    void removeConflictingTransitions(QList<Transition> &enabled);
    void microstep(QEvent *event, const QList<Transition> &enabled);
    QList<QAbstractState *> computeExitSet(const QList<Transition> &transitions) const;
    QList<QAbstractState *> computeEntrySet(const QList<Transition> &transitions,
                                            QSet<QAbstractState *> &statesForDefaultEntry);
    void addDescendantStatesToEnter(QAbstractState *state, QList<QAbstractState *> &statesToEnter,
                                    QSet<QAbstractState *> &statesForDefaultEntry);
    void addAncestorStatesToEnter(QAbstractState *state, QState *ancestor, QList<QAbstractState *> &statesToEnter,
                                  QSet<QAbstractState *> &statesForDefaultEntry);
    QList<QAbstractState *> effectiveTargetStates(const Transition &transition) const;
    QState *transitionDomain(const Transition &transition) const;
    QState *findLCCA(const QList<QAbstractState *> &states) const;
    void recordHistory(const QList<QAbstractState *> &exitSet);
    void exitStates(QEvent *event, const QList<QAbstractState *> &exitSet,
                    const QHash<QAbstractState *, QList<Assignment>> &assignments);
    void executeTransitionContent(QEvent *event, const QList<Transition> &enabled);
    void enterStates(QEvent *event, const QList<QAbstractState *> &entrySet,
                     QHash<QAbstractState *, QList<Assignment>> &assignments,
                     const QList<QAbstractAnimation *> &selectedAnimations, const QList<Restorable> &exitedRestorables,
                     const QList<QAbstractState *> &exitSet);
    void exitInterpreter();
    void finish();
    void stopNow();
    static Transition fromTransition(QAbstractTransition *transition);

    // Errors.
    void setError(QStateMachine::Error error, QAbstractState *context);
    void handleError();

    // Event queues.
    void postInternalEvent(QEvent *event);
    void postExternalEvent(QEvent *event);
    QEvent *dequeueInternalEvent();
    QEvent *dequeueExternalEvent();
    void clearQueues();
    void cancelAllDelayedEvents();

    // Transitions that need connections or event filters while their source state is active.
    void registerTransitions(QAbstractState *state);
    void unregisterTransitions(QAbstractState *state);
    void registerTransition(QAbstractTransition *transition);
    void unregisterTransition(QAbstractTransition *transition);
    void unregisterAllTransitions();
    void registerSignalTransition(QSignalTransition *transition);
    void unregisterSignalTransition(QSignalTransition *transition);
    void registerEventTransition(QEventTransition *transition);
    void unregisterEventTransition(QEventTransition *transition);
    void handleTransitionSignal(QObject *sender, int signalIndex, bool byId, const QtPrivate::SignalId &id,
                                const QList<QVariant> &arguments);
    bool isActive(const QAbstractState *state) const;
    void maybeRegister(QAbstractTransition *transition);

    // Property restoration and animations.
    QHash<QAbstractState *, QList<Assignment>> computePropertyAssignments(const QList<QAbstractState *> &entrySet,
                                                                          QList<Restorable> &pending) const;
    QList<Restorable> computePendingRestorables(const QList<QAbstractState *> &exitSet) const;
    bool hasRestorable(const QAbstractState *state, const QObject *object, const QByteArray &name) const;
    QList<QAbstractAnimation *> selectAnimations(const QList<Transition> &enabled) const;
    QList<Assignment> initializeAnimations(QAbstractState *state, const QList<QAbstractAnimation *> &animations,
                                           const QList<Assignment> &assignments);
    void stopAnimations(QAbstractState *state, const QHash<QAbstractState *, QList<Assignment>> &assignments);
    void animationFinished(QAbstractAnimation *topLevel);

    QStateMachine *q;
    State runState = NotRunning;
    bool stopRequested = false;
    bool processing = false;
    std::atomic<bool> processingScheduled{false};
    bool finished = false;
    QStateMachine::Error error = QStateMachine::NoError;
    QString errorString;
    QAbstractState *errorContext = nullptr;
    bool animated = true;
    QState::RestorePolicy restorePolicy = QState::DontRestoreProperties;
    QList<QPointer<QAbstractAnimation>> defaultAnimations;
    QSet<QAbstractState *> configuration;

    std::mutex queueMutex;
    QList<QEvent *> internalQueue;
    QList<QEvent *> externalQueue;

    struct DelayedEvent {
        QEvent *event = nullptr;
        int timerId = 0;
    };
    std::mutex delayedMutex;
    QHash<int, DelayedEvent> delayedEvents;
    QHash<int, int> delayedIdForTimer;
    int nextDelayedId = 1;

    QList<SignalRegistration> signalRegistrations;
    QHash<QObject *, QHash<int, int>> eventFilters;

    QList<Restorable> restorables;
    QHash<QAbstractAnimation *, AnimationInfo> animationInfo;
    QHash<QAbstractState *, QList<QAbstractAnimation *>> animationsForState;
    QHash<QAbstractAnimation *, QMetaObject::Connection> animationConnections;

    // Called when the machine has processed every queued event and waits for more (used by Nt SCXML).
    std::function<void()> stableStateHook;
};
