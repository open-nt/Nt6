// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qpointer.h>
#include <QtStateMachine/qabstractstate.h>

class QAbstractTransition;

class QHistoryState : public QAbstractState {
    Q_OBJECT
    Q_PROPERTY(QAbstractState *defaultState READ defaultState WRITE setDefaultState NOTIFY defaultStateChanged)
    Q_PROPERTY(QAbstractTransition *defaultTransition READ defaultTransition WRITE setDefaultTransition NOTIFY
                   defaultTransitionChanged)
    Q_PROPERTY(HistoryType historyType READ historyType WRITE setHistoryType NOTIFY historyTypeChanged)
public:
    enum HistoryType { ShallowHistory, DeepHistory };
    Q_ENUM(HistoryType)

    explicit QHistoryState(QState *parent = nullptr);
    explicit QHistoryState(HistoryType type, QState *parent = nullptr);
    ~QHistoryState() override;

    QAbstractTransition *defaultTransition() const;
    void setDefaultTransition(QAbstractTransition *transition);

    QAbstractState *defaultState() const;
    void setDefaultState(QAbstractState *state);

    HistoryType historyType() const;
    void setHistoryType(HistoryType type);

signals:
    /*!
        \since 5.4

        This signal is emitted when the default state of the history state changes.

        \sa defaultState()
    */
    void defaultStateChanged() { emitSignal(&QHistoryState::defaultStateChanged); }
    /*!
        \since 5.6

        This signal is emitted when the default transition of the history state changes.

        \sa defaultTransition()
    */
    void defaultTransitionChanged() { emitSignal(&QHistoryState::defaultTransitionChanged); }
    /*!
        \since 5.4

        This signal is emitted when the type of history changes.

        \sa historyType()
    */
    void historyTypeChanged() { emitSignal(&QHistoryState::historyTypeChanged); }

protected:
    void onEntry(QEvent *event) override;
    void onExit(QEvent *event) override;

    bool event(QEvent *e) override;

private:
    friend class QStateMachinePrivate;

    HistoryType m_historyType = ShallowHistory;
    QPointer<QAbstractTransition> m_defaultTransition;
    QList<QPointer<QAbstractState>> m_history;
    bool m_hasHistory = false;
};
