// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtCore/qvariant.h>
#include <QtStateMachine/qabstractstate.h>
#include <QtStateMachine/qsignaltransition.h>

class QAbstractTransition;

class QState : public QAbstractState {
    Q_OBJECT
    Q_PROPERTY(QAbstractState *initialState READ initialState WRITE setInitialState NOTIFY initialStateChanged)
    Q_PROPERTY(QAbstractState *errorState READ errorState WRITE setErrorState NOTIFY errorStateChanged)
    Q_PROPERTY(ChildMode childMode READ childMode WRITE setChildMode NOTIFY childModeChanged)
public:
    enum ChildMode { ExclusiveStates, ParallelStates };
    Q_ENUM(ChildMode)
    enum RestorePolicy { DontRestoreProperties, RestoreProperties };
    Q_ENUM(RestorePolicy)

    explicit QState(QState *parent = nullptr);
    explicit QState(ChildMode childMode, QState *parent = nullptr);
    ~QState() override;

    QAbstractState *errorState() const;
    void setErrorState(QAbstractState *state);

    void addTransition(QAbstractTransition *transition);
    QSignalTransition *addTransition(const QObject *sender, const char *signal, QAbstractState *target);
    /*!
        \since 5.5

        Adds a transition triggered by the signal \a signalFunction of \a sender, given as a pointer to a member
        function, with \a target as its target state, and returns the new transition, or \c nullptr if it
        could not be added.

        \code
        s1->addTransition(button, &QPushButton::clicked, s2);
        \endcode
    */
    template <typename Sender, typename SignalClass, typename... Args>
    QSignalTransition *addTransition(const Sender *sender, void (SignalClass::*signalFunction)(Args...),
                                     QAbstractState *target) {
        if (!sender) {
            warnNullSender();
            return nullptr;
        }
        auto *transition = new QSignalTransition(sender, signalFunction);
        transition->setTargetState(target);
        return adoptTransition(transition) ? transition : nullptr;
    }
    QAbstractTransition *addTransition(QAbstractState *target);
    void removeTransition(QAbstractTransition *transition);
    QList<QAbstractTransition *> transitions() const;

    QAbstractState *initialState() const;
    void setInitialState(QAbstractState *state);

    ChildMode childMode() const;
    void setChildMode(ChildMode mode);

    void assignProperty(QObject *object, const char *name, const QVariant &value);

signals:
    /*!
        This signal is emitted when a final child state of this state is entered, or, for a state with
        parallel children, when every child has reached a final state.

        \sa QFinalState
    */
    void finished() { emitSignal(&QState::finished); }
    /*!
        This signal is emitted when every property assigned with assignProperty() has reached its value,
        at once for properties that are set directly and when the last animation ends for animated ones.

        \sa assignProperty(), QAbstractTransition::addAnimation()
    */
    void propertiesAssigned() { emitSignal(&QState::propertiesAssigned); }
    /*!
        \since 5.4

        This signal is emitted when the child mode of the state changes.

        \sa childMode()
    */
    void childModeChanged() { emitSignal(&QState::childModeChanged); }
    /*!
        \since 5.4

        This signal is emitted when the initial state of the state changes.

        \sa initialState()
    */
    void initialStateChanged() { emitSignal(&QState::initialStateChanged); }
    /*!
        \since 5.4

        This signal is emitted when the error state of the state changes.

        \sa errorState()
    */
    void errorStateChanged() { emitSignal(&QState::errorStateChanged); }

protected:
    void onEntry(QEvent *event) override;
    void onExit(QEvent *event) override;

    bool event(QEvent *e) override;

private:
    friend class QStateMachinePrivate;
    friend class QStateMachine;
    struct Assignment {
        QPointer<QObject> object;
        QByteArray name;
        QVariant value;
    };

    bool adoptTransition(QAbstractTransition *transition);
    static void warnNullSender();

    QPointer<QAbstractState> m_initialState;
    QPointer<QAbstractState> m_errorState;
    ChildMode m_childMode = ExclusiveStates;
    QList<Assignment> m_assignments;
};
