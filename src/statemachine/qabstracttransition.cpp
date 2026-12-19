// MIT License - see LICENSE
#include "qstatemachine_p.h"

/*!
    \class QAbstractTransition
    \inmodule NtStateMachine
    \since 4.6
    \brief The QAbstractTransition class is the base class of transitions between QAbstractState objects.

    A transition belongs to its source state, which is its parent. While the source state is active, the
    machine asks eventTest() whether the transition accepts each event; when it does, the machine exits the
    states the transition leaves, calls onTransition(), emits triggered() and enters the target states. A
    transition without targets only runs onTransition(); nothing is exited or entered.

    Subclass it to make transitions for events of your own:

    \code
    class KeyTransition : public QAbstractTransition {
    public:
        explicit KeyTransition(int key) : m_key(key) {}
    protected:
        bool eventTest(QEvent *e) override {
            return e && e->type() == KeyEvent::type() && static_cast<KeyEvent *>(e)->key() == m_key;
        }
        void onTransition(QEvent *) override {}
    private:
        int m_key;
    };
    \endcode

    \differences
    None.
    \enddifferences

    \sa QSignalTransition, QEventTransition, QState::addTransition()
*/

/*!
    \enum QAbstractTransition::TransitionType
    \since 5.5

    This enum says whether a transition whose targets are all descendants of its source state exits the
    source state.

    \value ExternalTransition The source state is exited and entered again.
    \value InternalTransition The source state stays active, when it has exclusive children.
*/

/*!
    Constructs a transition with the source state \a sourceState.
*/
QAbstractTransition::QAbstractTransition(QState *sourceState) : QObject(sourceState) {}

/*!
    Destroys the transition.
*/
QAbstractTransition::~QAbstractTransition() = default;

/*!
    Returns the source state of the transition: its parent, if that is a QState.
*/
QState *QAbstractTransition::sourceState() const { return qobject_cast<QState *>(parent()); }

/*!
    Returns the target state of the transition, the first of targetStates().
*/
QAbstractState *QAbstractTransition::targetState() const {
    for (const QPointer<QAbstractState> &t : m_targets)
        if (t)
            return t.data();
    return nullptr;
}

/*!
    Sets the target state of the transition to \a target, or makes it a transition without targets if
    \a target is \c nullptr.

    \sa targetState()
*/
void QAbstractTransition::setTargetState(QAbstractState *target) {
    if (targetState() == target && (target || m_targets.isEmpty()))
        return;
    setTargetStates(target ? QList<QAbstractState *>{target} : QList<QAbstractState *>());
}

/*!
    Returns the target states of the transition.
*/
QList<QAbstractState *> QAbstractTransition::targetStates() const {
    QList<QAbstractState *> result;
    for (const QPointer<QAbstractState> &t : m_targets)
        if (t)
            result.append(t.data());
    return result;
}

/*!
    Sets the target states of the transition to \a targets.

    \sa targetStates()
*/
void QAbstractTransition::setTargetStates(const QList<QAbstractState *> &targets) {
    QList<QPointer<QAbstractState>> list;
    for (QAbstractState *t : targets) {
        if (!t) {
            qWarning("QAbstractTransition::setTargetStates: target state(s) cannot be null");
            return;
        }
        list.append(t);
    }
    if (list == m_targets)
        return;
    const bool firstChanged =
        (m_targets.isEmpty() ? nullptr : m_targets.first().data()) != (list.isEmpty() ? nullptr : list.first().data());
    m_targets = list;
    if (firstChanged)
        emit targetStateChanged();
    emit targetStatesChanged();
}

/*!
    Returns \c true if the transition is external or internal. The default is ExternalTransition; otherwise returns
    \c false.
*/
QAbstractTransition::TransitionType QAbstractTransition::transitionType() const { return m_transitionType; }

/*!
    Sets the type of the transition to \a type.

    \sa transitionType()
*/
void QAbstractTransition::setTransitionType(TransitionType type) { m_transitionType = type; }

/*!
    Returns the machine of the transition's source state, or \c nullptr.
*/
QStateMachine *QAbstractTransition::machine() const {
    QState *source = sourceState();
    if (!source)
        return nullptr;
    if (auto *m = qobject_cast<QStateMachine *>(source))
        return m;
    return source->machine();
}

/*!
    Adds \a animation to the transition: when the transition is taken and an entered state sets a property
    that \a animation, or a QPropertyAnimation inside it, targets, the property is animated to its new value.

    \sa removeAnimation(), QStateMachine::addDefaultAnimation()
*/
void QAbstractTransition::addAnimation(QAbstractAnimation *animation) {
    if (!animation) {
        qWarning("QAbstractTransition::addAnimation: cannot add null animation");
        return;
    }
    m_animations.append(animation);
}

/*!
    Removes \a animation from the transition.
*/
void QAbstractTransition::removeAnimation(QAbstractAnimation *animation) {
    if (!animation) {
        qWarning("QAbstractTransition::removeAnimation: cannot remove null animation");
        return;
    }
    m_animations.removeAll(QPointer<QAbstractAnimation>(animation));
}

/*!
    Returns the animations of the transition.
*/
QList<QAbstractAnimation *> QAbstractTransition::animations() const {
    QList<QAbstractAnimation *> result;
    for (const QPointer<QAbstractAnimation> &a : m_animations)
        if (a)
            result.append(a.data());
    return result;
}

/*!
    \reimp
*/
bool QAbstractTransition::event(QEvent *e) { return QObject::event(e); }

#include "moc_qabstracttransition.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
