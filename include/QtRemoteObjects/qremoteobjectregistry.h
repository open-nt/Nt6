// MIT License - see LICENSE
#pragma once

#include <QtRemoteObjects/qremoteobjectreplica.h>

class QRemoteObjectRegistry : public QRemoteObjectReplica {
    Q_OBJECT
    Q_CLASSINFO(QCLASSINFO_REMOTEOBJECT_TYPE, "Registry")
    Q_PROPERTY(QRemoteObjectSourceLocations sourceLocations READ sourceLocations STORED false)
public:
    ~QRemoteObjectRegistry() override;

    QRemoteObjectSourceLocations sourceLocations() const;

Q_SIGNALS:
    void remoteObjectAdded(const QRemoteObjectSourceLocation &entry);
    void remoteObjectRemoved(const QRemoteObjectSourceLocation &entry);

protected Q_SLOTS:
    void addSource(const QRemoteObjectSourceLocation &entry);
    void removeSource(const QRemoteObjectSourceLocation &entry);

private:
    explicit QRemoteObjectRegistry(QRemoteObjectNode *node, const QString &name = QString());
    void initialize() override;
    friend class QRemoteObjectNode;
    friend class QRemoteObjectNodePrivate;
    friend class QRemoteObjectHostBasePrivate;
};
