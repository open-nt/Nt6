// MIT License - see LICENSE
#pragma once

#include <QtRemoteObjects/qremoteobjectreplica.h>

class QRemoteObjectDynamicReplica : public QRemoteObjectReplica {
    Q_OBJECT
public:
    ~QRemoteObjectDynamicReplica() override;

    const QMetaObject *metaObject() const override;

private:
    explicit QRemoteObjectDynamicReplica(QRemoteObjectNode *node, const QString &name);
    QRemoteObjectDynamicReplica();
    friend class QRemoteObjectNode;
    friend class QRemoteObjectNodePrivate;
    friend class QRemoteObjectReplicaPrivate;
};
