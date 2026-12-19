// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtRemoteObjects/qtremoteobjectglobal.h>

#include <functional>
#include <memory>

class QIODevice;
class QRemoteObjectReplica;
class QRemoteObjectDynamicReplica;
class QRemoteObjectRegistry;
class QRemoteObjectNodePrivate;
class QRemoteObjectHostBasePrivate;

class QRemoteObjectAbstractPersistedStore : public QObject {
    Q_OBJECT
public:
    explicit QRemoteObjectAbstractPersistedStore(QObject *parent = nullptr);
    ~QRemoteObjectAbstractPersistedStore() override;

    virtual void saveProperties(const QString &repName, const QByteArray &repSig, const QVariantList &values) = 0;
    virtual QVariantList restoreProperties(const QString &repName, const QByteArray &repSig) = 0;
};

class QRemoteObjectNode : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl registryUrl READ registryUrl WRITE setRegistryUrl)
    Q_PROPERTY(QRemoteObjectAbstractPersistedStore *persistedStore READ persistedStore WRITE setPersistedStore)
    Q_PROPERTY(int heartbeatInterval READ heartbeatInterval WRITE setHeartbeatInterval NOTIFY heartbeatIntervalChanged)
public:
    enum ErrorCode {
        NoError,
        RegistryNotAcquired,
        RegistryAlreadyHosted,
        NodeIsNoServer,
        ServerAlreadyCreated,
        UnintendedRegistryHosting,
        OperationNotValidOnClientNode,
        SourceNotRegistered,
        MissingObjectName,
        HostUrlInvalid,
        ProtocolMismatch,
        ListenFailed,
        SocketAccessError
    };
    Q_ENUM(ErrorCode)

    explicit QRemoteObjectNode(QObject *parent = nullptr);
    explicit QRemoteObjectNode(const QUrl &registryAddress, QObject *parent = nullptr);
    ~QRemoteObjectNode() override;

    Q_INVOKABLE bool connectToNode(const QUrl &address);
    void addClientSideConnection(QIODevice *ioDevice);
    virtual void setName(const QString &name);

    template <class ObjectType> ObjectType *acquire() { return acquire<ObjectType>(typeNameOf<ObjectType>()); }
    template <class ObjectType> ObjectType *acquire(const QString &name) {
        auto *replica = new ObjectType(this, name);
        return replica;
    }
    template <class T> QStringList instances() const { return instances(QStringView(typeNameOf<T>())); }
    QStringList instances(QStringView typeName) const;

    QRemoteObjectDynamicReplica *acquireDynamic(const QString &name);

    QUrl registryUrl() const;
    virtual bool setRegistryUrl(const QUrl &registryAddress);
    bool waitForRegistry(int timeout = 30000);
    const QRemoteObjectRegistry *registry() const;

    QRemoteObjectAbstractPersistedStore *persistedStore() const;
    void setPersistedStore(QRemoteObjectAbstractPersistedStore *persistedStore);

    int heartbeatInterval() const;
    void setHeartbeatInterval(int interval);

    ErrorCode lastError() const;

Q_SIGNALS:
    void remoteObjectAdded(const QRemoteObjectSourceLocation &entry);
    void remoteObjectRemoved(const QRemoteObjectSourceLocation &entry);
    void error(QRemoteObjectNode::ErrorCode errorCode);
    void heartbeatIntervalChanged(int heartbeatInterval);

protected:
    void timerEvent(QTimerEvent *event) override;

private:
    template <class T> static QString typeNameOf() {
        const QMetaObject *mo = &T::staticMetaObject;
        const int index = mo->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_TYPE);
        return index < 0 ? QString::fromLatin1(mo->className()) : QString::fromLatin1(mo->classInfo(index).value());
    }

    friend class QRemoteObjectReplica;
    friend class QRemoteObjectReplicaPrivate;
    friend class QRemoteObjectHostBase;
    friend class QRemoteObjectNodePrivate;
    friend class QRemoteObjectHostBasePrivate;

protected:
    // The node of a host: its private part also holds the sources.
    QRemoteObjectNode(std::unique_ptr<QRemoteObjectNodePrivate> d, QObject *parent);
    /*!
        \internal
    */
    std::unique_ptr<QRemoteObjectNodePrivate> d_ptr;
};

class QRemoteObjectHostBase : public QRemoteObjectNode {
    Q_OBJECT
public:
    enum AllowedSchemas { BuiltInSchemasOnly, AllowExternalRegistration };
    Q_ENUM(AllowedSchemas)

    ~QRemoteObjectHostBase() override;

    void setName(const QString &name) override;

    template <template <typename> class ApiDefinition, typename ObjectType> bool enableRemoting(ObjectType *object) {
        using Api = ApiDefinition<ObjectType>;
        return enableRemotingApi(object, &Api::apiMetaObject(), QString::fromLatin1(Api::name()));
    }
    Q_INVOKABLE bool enableRemoting(QObject *object, const QString &name = QString());
    Q_INVOKABLE bool disableRemoting(QObject *remoteObject);
    void addHostSideConnection(QIODevice *ioDevice);

    virtual QUrl hostUrl() const;
    virtual bool setHostUrl(const QUrl &hostAddress, AllowedSchemas allowedSchemas = BuiltInSchemasOnly);

protected:
    explicit QRemoteObjectHostBase(QObject *parent = nullptr);

    QRemoteObjectHostBasePrivate *hostD() const;

private:
    bool enableRemotingApi(QObject *object, const QMetaObject *api, const QString &name);
    friend class QRemoteObjectNodePrivate;
};

class QRemoteObjectHost : public QRemoteObjectHostBase {
    Q_OBJECT
public:
    explicit QRemoteObjectHost(QObject *parent = nullptr);
    QRemoteObjectHost(const QUrl &address, const QUrl &registryAddress = QUrl(),
                      AllowedSchemas allowedSchemas = BuiltInSchemasOnly, QObject *parent = nullptr);
    QRemoteObjectHost(const QUrl &address, QObject *parent);
    ~QRemoteObjectHost() override;

    QUrl hostUrl() const override;
    bool setHostUrl(const QUrl &hostAddress, AllowedSchemas allowedSchemas = BuiltInSchemasOnly) override;

Q_SIGNALS:
    void hostUrlChanged();
};

class QRemoteObjectRegistryHost : public QRemoteObjectHostBase {
    Q_OBJECT
public:
    explicit QRemoteObjectRegistryHost(const QUrl &registryAddress = QUrl(), QObject *parent = nullptr);
    ~QRemoteObjectRegistryHost() override;

    bool setRegistryUrl(const QUrl &registryUrl) override;
};
