// MIT License - see LICENSE
#pragma once

#include <QtCore/qcoreevent.h>
#include <QtCore/qlist.h>
#include <QtCore/qset.h>
#include <QtCore/qvariant.h>
#include <QtStateMachine/qstate.h>

#include <chrono>
#include <memory>

class QAbstractAnimation;
class QStateMachinePrivate;

class QStateMachine : public QState {
    Q_OBJECT
    Q_PROPERTY(QString errorString READ errorString)
    Q_PROPERTY(QState::RestorePolicy globalRestorePolicy READ globalRestorePolicy WRITE setGlobalRestorePolicy)
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool animated READ isAnimated WRITE setAnimated)
public:
    class SignalEvent : public QEvent {
    public:
        SignalEvent(QObject *sender, int signalIndex, const QList<QVariant> &arguments);
        ~SignalEvent() override;
        QEvent *clone() const override;

        /*!
            Returns the object that emitted the signal.
        */
        inline QObject *sender() const { return m_sender; }
        /*!
            Returns the index of the signal in the meta-object of sender(), or -1 for a signal of a class
            that ntmoc did not see.
        */
        inline int signalIndex() const { return m_signalIndex; }
        /*!
            Returns the arguments that the signal was emitted with.
        */
        inline QList<QVariant> arguments() const { return m_arguments; }

    private:
        friend class QStateMachinePrivate;
        friend class QSignalTransition;
        QObject *m_sender;
        int m_signalIndex;
        QList<QVariant> m_arguments;
        bool m_byId = false;
        QtPrivate::SignalId m_signalId;
    };

    class WrappedEvent : public QEvent {
    public:
        WrappedEvent(QObject *object, QEvent *event);
        ~WrappedEvent() override;
        QEvent *clone() const override;

        /*!
            Returns the object that the event was sent to.
        */
        inline QObject *object() const { return m_object; }
        /*!
            Returns a copy of the event that was sent; the wrapper owns it.
        */
        inline QEvent *event() const { return m_event; }

    private:
        QObject *m_object;
        QEvent *m_event;
    };

    enum EventPriority { NormalPriority, HighPriority };
    Q_ENUM(EventPriority)

    enum Error {
        NoError,
        NoInitialStateError,
        NoDefaultStateInHistoryStateError,
        NoCommonAncestorForTransitionError,
        StateMachineChildModeSetToParallelError
    };
    Q_ENUM(Error)

    explicit QStateMachine(QObject *parent = nullptr);
    explicit QStateMachine(QState::ChildMode childMode, QObject *parent = nullptr);
    ~QStateMachine() override;

    void addState(QAbstractState *state);
    void removeState(QAbstractState *state);

    Error error() const;
    QString errorString() const;
    void clearError();

    bool isRunning() const;

    bool isAnimated() const;
    void setAnimated(bool enabled);

    void addDefaultAnimation(QAbstractAnimation *animation);
    QList<QAbstractAnimation *> defaultAnimations() const;
    void removeDefaultAnimation(QAbstractAnimation *animation);

    QState::RestorePolicy globalRestorePolicy() const;
    void setGlobalRestorePolicy(QState::RestorePolicy restorePolicy);

    void postEvent(QEvent *event, EventPriority priority = NormalPriority);
    int postDelayedEvent(QEvent *event, int delay);
    int postDelayedEvent(QEvent *event, std::chrono::milliseconds delay);
    bool cancelDelayedEvent(int id);

    QSet<QAbstractState *> configuration() const;

    bool eventFilter(QObject *watched, QEvent *event) override;

public slots:
    void start();
    void stop();
    void setRunning(bool running);

signals:
    /*!
        This signal is emitted when the state machine has entered its initial state.

        \sa start(), stopped()
    */
    void started() { emitSignal(&QStateMachine::started); }
    /*!
        This signal is emitted when the state machine has stopped after a call to stop(). It is not emitted
        when the machine stops because it reached a top-level final state; finished() is emitted then.

        \sa stop(), started()
    */
    void stopped() { emitSignal(&QStateMachine::stopped); }
    /*!
        \since 5.4

        This signal is emitted when the running property changes, with the new value in \a running.

        \sa isRunning()
    */
    void runningChanged(bool running) { emitSignal(&QStateMachine::runningChanged, running); }

protected:
    void onEntry(QEvent *event) override;
    void onExit(QEvent *event) override;

    virtual void beginSelectTransitions(QEvent *event);
    virtual void endSelectTransitions(QEvent *event);
    virtual void beginMicrostep(QEvent *event);
    virtual void endMicrostep(QEvent *event);

    bool event(QEvent *e) override;
    void timerEvent(QTimerEvent *event) override;

private:
    friend class QStateMachinePrivate;
    friend class QSignalTransition;
    friend class QEventTransition;
    friend class QState;
    friend class QScxmlStateMachine;
    friend class QScxmlStateMachinePrivate;

    std::unique_ptr<QStateMachinePrivate> d;
};
