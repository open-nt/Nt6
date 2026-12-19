// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qvariant.h>
#include <QtStateMachine/qabstracttransition.h>

#include <functional>
#include <type_traits>

class QSignalTransition : public QAbstractTransition {
    Q_OBJECT
    Q_PROPERTY(QObject *senderObject READ senderObject WRITE setSenderObject NOTIFY senderObjectChanged)
    Q_PROPERTY(QByteArray signal READ signal WRITE setSignal NOTIFY signalChanged)
public:
    explicit QSignalTransition(QState *sourceState = nullptr);
    QSignalTransition(const QObject *sender, const char *signal, QState *sourceState = nullptr);
    /*!
        \since 5.7

        Constructs a transition for the signal \a signalFunction of \a sender, given as a pointer to a member
        function, with the source state \a sourceState.

        \code
        auto *t = new QSignalTransition(button, &QPushButton::clicked, s1);
        t->setTargetState(s2);
        \endcode
    */
    template <typename Sender, typename SignalClass, typename... Args>
    QSignalTransition(const Sender *sender, void (SignalClass::*signalFunction)(Args...), QState *sourceState = nullptr)
        : QSignalTransition(sourceState) {
        setSignalFunction(sender, signalFunction);
    }
    ~QSignalTransition() override;

    QObject *senderObject() const;
    void setSenderObject(const QObject *sender);

    QByteArray signal() const;
    void setSignal(const QByteArray &signal);

signals:
    /*!
        \since 5.4

        This signal is emitted when the sender object of the transition changes.

        \sa senderObject()
    */
    void senderObjectChanged() { emitSignal(&QSignalTransition::senderObjectChanged); }
    /*!
        \since 5.4

        This signal is emitted when the signal of the transition changes.

        \sa signal()
    */
    void signalChanged() { emitSignal(&QSignalTransition::signalChanged); }

protected:
    bool eventTest(QEvent *event) override;
    void onTransition(QEvent *event) override;

    bool event(QEvent *e) override;

private:
    friend class QStateMachinePrivate;
    using Relay = std::function<void(const QList<QVariant> &)>;
    using Connector = std::function<QMetaObject::Connection(QObject *context, Relay relay)>;

    template <typename Sender, typename SignalClass, typename... Args>
    void setSignalFunction(const Sender *sender, void (SignalClass::*signalFunction)(Args...)) {
        const QMetaMethod method = QMetaMethod::fromSignal(signalFunction);
        if (method.isValid()) {
            m_sender = const_cast<Sender *>(sender);
            m_signal = method.methodSignature();
            updateSignalIndex();
            return;
        }
        // A sender that ntmoc did not see: connect to the member function itself.
        const SignalClass *typed = sender;
        m_sender = const_cast<Sender *>(sender);
        m_signal.clear();
        m_signalIndex = -1;
        m_signalId = QtPrivate::SignalId::of(signalFunction);
        m_connector = [typed, signalFunction](QObject *context, Relay relay) {
            return QObject::connect(
                typed, signalFunction, context,
                [relay](const std::decay_t<Args> &...args) { relay(QList<QVariant>{QVariant::fromValue(args)...}); },
                Qt::DirectConnection);
        };
    }
    void updateSignalIndex();

    QPointer<QObject> m_sender;
    QByteArray m_signal;
    int m_signalIndex = -1;
    QtPrivate::SignalId m_signalId;
    Connector m_connector;
    QStateMachine *m_registeredWith = nullptr;
};
