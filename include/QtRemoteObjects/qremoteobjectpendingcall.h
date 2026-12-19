// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

#include <memory>

struct QRemoteObjectPendingCallData;

class QRemoteObjectPendingCall {
public:
    enum Error { NoError, InvalidMessage };

    QRemoteObjectPendingCall();
    QRemoteObjectPendingCall(const QRemoteObjectPendingCall &other);
    QRemoteObjectPendingCall &operator=(const QRemoteObjectPendingCall &other);
    ~QRemoteObjectPendingCall();

    QVariant returnValue() const;
    Error error() const;
    bool isFinished() const;
    bool waitForFinished(int timeout = 30000);

    static QRemoteObjectPendingCall fromCompletedCall(const QVariant &returnValue);

protected:
    explicit QRemoteObjectPendingCall(std::shared_ptr<QRemoteObjectPendingCallData> data);
    /*!
        \internal
    */
    std::shared_ptr<QRemoteObjectPendingCallData> d;

private:
    friend class QRemoteObjectPendingCallWatcher;
    friend class QRemoteObjectReplica;
    friend class QRemoteObjectReplicaPrivate;
    friend class QRemoteObjectNodePrivate;
};

template <typename T> class QRemoteObjectPendingReply : public QRemoteObjectPendingCall {
public:
    using Type = T;

    QRemoteObjectPendingReply() = default;
    QRemoteObjectPendingReply(const QRemoteObjectPendingReply &other) = default;
    explicit QRemoteObjectPendingReply(const QRemoteObjectPendingCall &call) : QRemoteObjectPendingCall(call) {}
    QRemoteObjectPendingReply &operator=(const QRemoteObjectPendingReply &other) = default;
    QRemoteObjectPendingReply &operator=(const QRemoteObjectPendingCall &call) {
        QRemoteObjectPendingCall::operator=(call);
        return *this;
    }

    T returnValue() const { return QRemoteObjectPendingCall::returnValue().template value<T>(); }
};

class QRemoteObjectPendingCallWatcher : public QObject, public QRemoteObjectPendingCall {
    Q_OBJECT
public:
    explicit QRemoteObjectPendingCallWatcher(const QRemoteObjectPendingCall &call, QObject *parent = nullptr);
    ~QRemoteObjectPendingCallWatcher() override;

    bool isFinished() const;
    void waitForFinished();

Q_SIGNALS:
    void finished(QRemoteObjectPendingCallWatcher *self);

private:
    void notify();
    std::shared_ptr<bool> m_alive;
};
