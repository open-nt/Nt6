// MIT License - see LICENSE
#pragma once

#include <QtStateMachine/qabstractstate.h>

class QFinalState : public QAbstractState {
    Q_OBJECT
public:
    explicit QFinalState(QState *parent = nullptr);
    ~QFinalState() override;

protected:
    void onEntry(QEvent *event) override;
    void onExit(QEvent *event) override;

    bool event(QEvent *e) override;
};
