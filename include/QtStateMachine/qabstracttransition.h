// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>

class QAbstractAnimation;
class QAbstractState;
class QState;
class QStateMachine;
class QStateMachinePrivate;

class QAbstractTransition : public QObject {
    Q_OBJECT
    Q_PROPERTY(QState *sourceState READ sourceState)
    Q_PROPERTY(QAbstractState *targetState READ targetState WRITE setTargetState NOTIFY targetStateChanged)
    Q_PROPERTY(QList<QAbstractState *> targetStates READ targetStates WRITE setTargetStates NOTIFY targetStatesChanged)
    Q_PROPERTY(TransitionType transitionType READ transitionType WRITE setTransitionType)
public:
    enum TransitionType { ExternalTransition, InternalTransition };
    Q_ENUM(TransitionType)

    explicit QAbstractTransition(QState *sourceState = nullptr);
    ~QAbstractTransition() override;

    QState *sourceState() const;
    QAbstractState *targetState() const;
    void setTargetState(QAbstractState *target);
    QList<QAbstractState *> targetStates() const;
    void setTargetStates(const QList<QAbstractState *> &targets);

    TransitionType transitionType() const;
    void setTransitionType(TransitionType type);

    QStateMachine *machine() const;

    void addAnimation(QAbstractAnimation *animation);
    void removeAnimation(QAbstractAnimation *animation);
    QList<QAbstractAnimation *> animations() const;

signals:
    /*!
        This signal is emitted when the transition has been triggered, after onTransition() has been called.

        \sa onTransition()
    */
    void triggered() { emitSignal(&QAbstractTransition::triggered); }
    /*!
        \since 5.4

        This signal is emitted when the target state of the transition changes.

        \sa targetState()
    */
    void targetStateChanged() { emitSignal(&QAbstractTransition::targetStateChanged); }
    /*!
        \since 5.4

        This signal is emitted when the target states of the transition change.

        \sa targetStates()
    */
    void targetStatesChanged() { emitSignal(&QAbstractTransition::targetStatesChanged); }

protected:
    /*!
        Returns \c true if the transition should trigger on \a event, which is \c nullptr when the state
        machine looks for eventless transitions; otherwise returns \c false. Reimplement it to say which
        events the transition handles.

        \sa onTransition()
    */
    virtual bool eventTest(QEvent *event) = 0;
    /*!
        This function is called when the transition is taken, with the \a event that triggered it (or
        \c nullptr for an eventless transition), after the source state has been exited and before the
        target states are entered.

        \sa eventTest(), triggered()
    */
    virtual void onTransition(QEvent *event) = 0;

    bool event(QEvent *e) override;

private:
    friend class QStateMachinePrivate;

    QList<QPointer<QAbstractState>> m_targets;
    QList<QPointer<QAbstractAnimation>> m_animations;
    TransitionType m_transitionType = ExternalTransition;
};
