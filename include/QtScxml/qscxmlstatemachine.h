// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtScxml/qscxmldatamodel.h>
#include <QtScxml/qscxmlerror.h>
#include <QtScxml/qscxmlevent.h>
#include <QtStateMachine/qabstractstate.h>

#include <memory>
#include <type_traits>
#include <utility>

class QIODevice;
class QScxmlStateMachinePrivate;

namespace QtPrivate {
// The sender of the connections that QScxmlStateMachine::connectToEvent() makes; one for each event specification.
class ScxmlEventRelay : public QObject {
public:
    explicit ScxmlEventRelay(QObject *parent) : QObject(parent) {}
    void occurred(const QScxmlEvent &event) { emitSignal(&ScxmlEventRelay::occurred, event); }
};
} // namespace QtPrivate

class QScxmlStateMachine : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool initialized READ isInitialized NOTIFY initializedChanged)
    Q_PROPERTY(QScxmlDataModel *dataModel READ dataModel WRITE setDataModel NOTIFY dataModelChanged)
    Q_PROPERTY(QVariantMap initialValues READ initialValues WRITE setInitialValues NOTIFY initialValuesChanged)
    Q_PROPERTY(bool invoked READ isInvoked CONSTANT)
    Q_PROPERTY(QString sessionId READ sessionId CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
public:
    ~QScxmlStateMachine() override;

    static QScxmlStateMachine *fromFile(const QString &fileName);
    static QScxmlStateMachine *fromData(QIODevice *data, const QString &fileName = QString());
    QList<QScxmlError> parseErrors() const;

    QString sessionId() const;
    bool isInvoked() const;
    bool isInitialized() const;

    void setDataModel(QScxmlDataModel *model);
    QScxmlDataModel *dataModel() const;

    bool isRunning() const;
    void setRunning(bool running);

    QVariantMap initialValues();
    void setInitialValues(const QVariantMap &initialValues);

    QString name() const;
    Q_INVOKABLE QStringList stateNames(bool compress = true) const;
    Q_INVOKABLE QStringList activeStateNames(bool compress = true) const;
    Q_INVOKABLE bool isActive(const QString &scxmlStateName) const;

    QMetaObject::Connection connectToState(const QString &scxmlStateName, const QObject *receiver, const char *method,
                                           Qt::ConnectionType type = Qt::AutoConnection);
    /*!
        \since 5.8

        Connects the activity of the state \a scxmlStateName to \a method of \a receiver, a member function or
        a functor that takes a \c bool: \c true when the state becomes active and \c false when it stops being
        active. \a type is the type of the connection. Returns the connection, which is invalid if there is no such
        state.

        \code
        machine->connectToState(QStringLiteral("red"), lamp, &Lamp::setRed);
        \endcode
    */
    template <typename Receiver, typename Method,
              typename = std::enable_if_t<!std::is_convertible_v<Method, const char *>>>
    QMetaObject::Connection connectToState(const QString &scxmlStateName, const Receiver *receiver, Method &&method,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        QAbstractState *state = stateObject(scxmlStateName);
        if (!state)
            return QMetaObject::Connection();
        return QObject::connect(state, &QAbstractState::activeChanged, receiver, std::forward<Method>(method), type);
    }
    /*!
        \since 5.8

        Connects the activity of the state \a scxmlStateName to \a functor, which takes a \c bool, in the context
        of this machine, with the connection \a type.
    */
    template <typename Functor, typename = std::enable_if_t<!std::is_convertible_v<Functor, const QObject *>>>
    QMetaObject::Connection connectToState(const QString &scxmlStateName, Functor &&functor,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        return connectToState(scxmlStateName, this, std::forward<Functor>(functor), type);
    }

    QMetaObject::Connection connectToEvent(const QString &scxmlEventSpec, const QObject *receiver, const char *method,
                                           Qt::ConnectionType type = Qt::AutoConnection);
    /*!
        \since 5.8

        Connects the events that match \a scxmlEventSpec and that the machine sends with
        \c{<send type="qt:signal">} to \a method of \a receiver, a member function or a functor that takes a
        \c{const QScxmlEvent &}, with the connection \a type. Returns the connection.
    */
    template <typename Receiver, typename Method,
              typename = std::enable_if_t<!std::is_convertible_v<Method, const char *>>>
    QMetaObject::Connection connectToEvent(const QString &scxmlEventSpec, const Receiver *receiver, Method &&method,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        return QObject::connect(eventRelay(scxmlEventSpec), &QtPrivate::ScxmlEventRelay::occurred, receiver,
                                std::forward<Method>(method), type);
    }
    /*!
        \since 5.8

        Connects the events that match \a scxmlEventSpec to \a functor, which takes a \c{const QScxmlEvent &},
        in the context of this machine, with the connection \a type.
    */
    template <typename Functor, typename = std::enable_if_t<!std::is_convertible_v<Functor, const QObject *>>>
    QMetaObject::Connection connectToEvent(const QString &scxmlEventSpec, Functor &&functor,
                                           Qt::ConnectionType type = Qt::AutoConnection) {
        return connectToEvent(scxmlEventSpec, this, std::forward<Functor>(functor), type);
    }

    Q_INVOKABLE void submitEvent(QScxmlEvent *event);
    Q_INVOKABLE void submitEvent(const QString &eventName);
    Q_INVOKABLE void submitEvent(const QString &eventName, const QVariant &data);
    Q_INVOKABLE void cancelDelayedEvent(const QString &sendId);

    Q_INVOKABLE bool isDispatchableTarget(const QString &target) const;

    Q_INVOKABLE bool init();

public slots:
    void start();
    void stop();

signals:
    /*!
        \since 5.10

        This signal is emitted when the running property changes, with the new value in \a running.

        \sa start(), stop()
    */
    void runningChanged(bool running) { emitSignal(&QScxmlStateMachine::runningChanged, running); }
    /*!
        This signal is emitted by the \c{<log>} element, with its \a label and the value of its expression in
        \a msg.
    */
    void log(const QString &label, const QString &msg) { emitSignal(&QScxmlStateMachine::log, label, msg); }
    /*!
        This signal is emitted when the machine has handled every event it had and waits for the next one.
    */
    void reachedStableState() { emitSignal(&QScxmlStateMachine::reachedStableState); }
    /*!
        This signal is emitted when the machine reaches a top-level final state.

        \sa isRunning()
    */
    void finished() { emitSignal(&QScxmlStateMachine::finished); }
    /*!
        \since 5.11

        This signal is emitted when the data model changes, with the new one in \a model.
    */
    void dataModelChanged(QScxmlDataModel *model) { emitSignal(&QScxmlStateMachine::dataModelChanged, model); }
    /*!
        \since 5.11

        This signal is emitted when the initial values change, with the new ones in \a initialValues.
    */
    void initialValuesChanged(const QVariantMap &initialValues) {
        emitSignal(&QScxmlStateMachine::initialValuesChanged, initialValues);
    }
    /*!
        \since 5.11

        This signal is emitted when the machine has been initialized, with \a initialized \c true.

        \sa init()
    */
    void initializedChanged(bool initialized) { emitSignal(&QScxmlStateMachine::initializedChanged, initialized); }

private:
    friend class QScxmlStateMachinePrivate;
    explicit QScxmlStateMachine(QObject *parent = nullptr);
    QAbstractState *stateObject(const QString &scxmlStateName) const;
    QtPrivate::ScxmlEventRelay *eventRelay(const QString &scxmlEventSpec);

    std::unique_ptr<QScxmlStateMachinePrivate> d;
};
