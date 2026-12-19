// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>

class QState;
class QStateMachine;
class QStateMachinePrivate;

class QAbstractState : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
public:
    ~QAbstractState() override;

    QState *parentState() const;
    QStateMachine *machine() const;
    bool active() const;

signals:
    /*!
        This signal is emitted when the state has been entered, after onEntry() has been called.

        \sa exited(), onEntry()
    */
    void entered() { emitSignal(&QAbstractState::entered); }
    /*!
        This signal is emitted when the state has been exited, after onExit() has been called.

        \sa entered(), onExit()
    */
    void exited() { emitSignal(&QAbstractState::exited); }
    /*!
        \since 5.4

        This signal is emitted when the active property changes, with the new value in \a active: \c true
        after entered(), \c false after exited().

        \sa active()
    */
    void activeChanged(bool active) { emitSignal(&QAbstractState::activeChanged, active); }

protected:
    explicit QAbstractState(QState *parent = nullptr);

    /*!
        This function is called when the state is entered, with the \a event that caused it, or \c nullptr
        when no event did (the initial entry, or an eventless transition). Reimplement it to do
        something when the state is entered.

        \sa onExit(), entered()
    */
    virtual void onEntry(QEvent *event) = 0;
    /*!
        This function is called when the state is exited, with the \a event that caused it, or \c nullptr.
        Reimplement it to do something when the state is exited.

        \sa onEntry(), exited()
    */
    virtual void onExit(QEvent *event) = 0;

    bool event(QEvent *e) override;

private:
    friend class QStateMachinePrivate;
    void setActive(bool active);

    bool m_active = false;
};
