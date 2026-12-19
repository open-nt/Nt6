// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>
#include <QtRemoteObjects/qremoteobjectpendingcall.h>
#include <QtRemoteObjects/qtremoteobjectglobal.h>

#include <memory>

class QRemoteObjectNode;
class QRemoteObjectReplicaPrivate;

class QRemoteObjectReplica : public QObject {
    Q_OBJECT
    Q_PROPERTY(QRemoteObjectNode *node READ node WRITE setNode)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
public:
    enum State { Uninitialized, Default, Valid, Suspect, SignatureMismatch };
    Q_ENUM(State)

    ~QRemoteObjectReplica() override;

    bool isReplicaValid() const;
    bool waitForSource(int timeout = 30000);
    bool isInitialized() const;
    State state() const;
    QRemoteObjectNode *node() const;
    virtual void setNode(QRemoteObjectNode *node);

Q_SIGNALS:
    void initialized();
    void notified();
    void stateChanged(QRemoteObjectReplica::State state, QRemoteObjectReplica::State oldState);

protected:
    enum ConstructorType { DefaultConstructor, ConstructWithNode };

    explicit QRemoteObjectReplica(ConstructorType t = DefaultConstructor);

    virtual void initialize();
    void initializeNode(QRemoteObjectNode *node, const QString &name = QString());
    QVariantList retrieveProperties(const QString &repName, const QByteArray &repSig) const;
    void persistProperties(const QString &repName, const QByteArray &repSig, const QVariantList &props) const;
    void setProperties(QVariantList &&properties);
    void setChild(int i, const QVariant &value);
    QVariant propAsVariant(int i) const;
    void send(QMetaObject::Call call, int index, const QVariantList &args);
    QRemoteObjectPendingCall sendWithReply(QMetaObject::Call call, int index, const QVariantList &args);

private:
    friend class QRemoteObjectNode;
    friend class QRemoteObjectNodePrivate;
    friend class QRemoteObjectReplicaPrivate;
    friend class QRemoteObjectDynamicReplica;
    friend class QRemoteObjectRegistry;
    std::unique_ptr<QRemoteObjectReplicaPrivate> d_ptr;
};
