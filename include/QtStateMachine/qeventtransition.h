// MIT License - see LICENSE
#pragma once

#include <QtCore/qcoreevent.h>
#include <QtStateMachine/qabstracttransition.h>

class QEventTransition : public QAbstractTransition {
    Q_OBJECT
    Q_PROPERTY(QObject *eventSource READ eventSource WRITE setEventSource)
    Q_PROPERTY(QEvent::Type eventType READ eventType WRITE setEventType)
public:
    explicit QEventTransition(QState *sourceState = nullptr);
    QEventTransition(QObject *object, QEvent::Type type, QState *sourceState = nullptr);
    ~QEventTransition() override;

    QObject *eventSource() const;
    void setEventSource(QObject *object);

    QEvent::Type eventType() const;
    void setEventType(QEvent::Type type);

protected:
    bool eventTest(QEvent *event) override;
    void onTransition(QEvent *event) override;

    bool event(QEvent *e) override;

private:
    friend class QStateMachinePrivate;

    QPointer<QObject> m_object;
    QEvent::Type m_eventType = QEvent::None;
    QStateMachine *m_registeredWith = nullptr;
    QObject *m_registeredObject = nullptr;
    QEvent::Type m_registeredType = QEvent::None;
};
