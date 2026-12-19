// MIT License - see LICENSE
//
// The private parts of Nt Remote Objects.
//
// Nodes talk to each other with a protocol of Nt's own, not that of Qt Remote Objects. Every packet is framed as
//
//     quint32 size     (of what follows)
//     quint16 type     (PacketType)
//     payload          (QDataStream, version Qt_6_0)
//
// A client node opens a connection to a host node and sends Handshake; the host answers with Handshake and the list of
// the sources it has (ObjectList), and later ObjectAdded and ObjectRemoved as sources come and go. A replica asks for
// its source with AddObject; the host answers with InitObject, which carries the source's interface (ApiDefinition)
// and the values of its properties, and from then on sends PropertyChange and SignalEmitted to the connections that
// asked. A replica calls a slot or writes a property with InvokeMethod; when the replica wants the result, the host
// answers with InvokeReply. Ping and Pong keep a connection alive when the node has a heartbeat interval.
//
// Properties and methods are numbered in the order of the source's interface. Values travel as QVariant; enumerations
// travel as integers, since the enum types of a source and its replicas are different C++ types.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qdatastream.h>
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qset.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtNetwork/qlocalserver.h>
#include <QtNetwork/qtcpserver.h>
#include <QtRemoteObjects/qremoteobjectnode.h>
#include <QtRemoteObjects/qremoteobjectpendingcall.h>
#include <QtRemoteObjects/qremoteobjectreplica.h>

#include <functional>
#include <memory>
#include <vector>

class QRemoteObjectRegistrySource;

namespace QtRemoteObjectsPrivate {

constexpr quint32 kProtocolMagic = 0x4e74524fu; // "NtRO"
constexpr quint32 kProtocolVersion = 1;
// The largest packet a node accepts; a larger size means a corrupt or hostile stream.
constexpr quint32 kMaxPacketSize = 64u * 1024u * 1024u;

enum PacketType : quint16 {
    Handshake = 1,
    ObjectList,
    ObjectAdded,
    ObjectRemoved,
    AddObject,
    RemoveObject,
    InitObject,
    PropertyChange,
    InvokeMethod,
    InvokeReply,
    SignalEmitted,
    Ping,
    Pong
};

// A source as a host lists it.
struct ObjectEntry {
    QString name;
    QString typeName;
    QByteArray signature;
};

struct ApiProperty {
    QByteArray name;
    QByteArray typeName;
    bool writable = false;
    bool constant = false;
    bool isEnum = false;
    int notifyIndex = -1; // index into ApiDefinition::methods
};

struct ApiMethod {
    QByteArray signature; // normalized
    QByteArray returnType;
    QList<QByteArray> parameterNames;
    QList<bool> parameterIsEnum;
    bool isSignal = false;
};

// The interface of a source: what a replica can read, call and connect to.
struct ApiDefinition {
    QString typeName;
    QByteArray signature;
    bool declaredSignature = false; // the signature is the class's QCLASSINFO_REMOTEOBJECT_SIGNATURE
    QList<ApiProperty> properties;
    QList<ApiMethod> methods;
};

QDataStream &operator<<(QDataStream &s, const ObjectEntry &e);
QDataStream &operator>>(QDataStream &s, ObjectEntry &e);
QDataStream &operator<<(QDataStream &s, const ApiDefinition &d);
QDataStream &operator>>(QDataStream &s, ApiDefinition &d);

// The value as it goes on the wire: enumerations become qint64.
QVariant toWire(const QVariant &value);
// The value received from the wire, as a value of `type` where it can be converted.
QVariant fromWire(const QVariant &value, QMetaType type);
// The type name of a property or parameter without its scopes: Switch::Mode and SwitchReplica::Mode are both Mode.
QByteArray unscopedTypeName(const QByteArray &typeName);
// The types of the parameters of a normalized signature, name(int,QString).
QList<QByteArray> signatureParameterTypes(const QByteArray &signature);
// The class in the chain of `mo` that declares the class information `name`, or nullptr.
const QMetaObject *classDeclaring(const QMetaObject *mo, const char *name);
// Registers the types that the registry sends.
void registerTypes();

// The interface of a source object, and how its properties and methods map to those of the object.
struct SourceApi {
    ApiDefinition definition;
    QList<int> objectProperties; // property index in the object's meta-object, by ApiDefinition::properties
    QList<int> objectMethods;    // method index in the object's meta-object, by ApiDefinition::methods
    bool valid = false;
};

// Reads the interface that `api` describes from the meta-object of `object`.
SourceApi buildSourceApi(const QMetaObject *objectMeta, const QMetaObject *api);

// One connection, over any QIODevice, that reads and writes framed packets. It is a QObject so that the callbacks
// it connects to the device stop when it is destroyed.
class Connection : public QObject {
public:
    Connection(QIODevice *device, bool ownsDevice);
    ~Connection() override;

    void send(PacketType type, const QByteArray &payload = QByteArray());
    QIODevice *device() const { return m_device; }
    bool isOpen() const;
    void abort();

    // Called with each packet, with a stream positioned at its payload.
    std::function<void(PacketType, QDataStream &)> onPacket;
    // Called once, when the device closes or fails.
    std::function<void()> onClosed;

private:
    void readPackets();
    void closed();

    QIODevice *m_device;
    bool m_ownsDevice;
    bool m_closed = false;
    QByteArray m_buffer;
};

QByteArray encode(const std::function<void(QDataStream &)> &writer);

} // namespace QtRemoteObjectsPrivate

struct QRemoteObjectPendingCallData {
    QVariant value;
    QRemoteObjectPendingCall::Error error = QRemoteObjectPendingCall::NoError;
    bool finished = false;
    std::vector<std::function<void()>> onFinished;

    void finish(const QVariant &result, QRemoteObjectPendingCall::Error e);
};

class QRemoteObjectReplicaPrivate {
public:
    explicit QRemoteObjectReplicaPrivate(QRemoteObjectReplica *replica) : q(replica) {}
    ~QRemoteObjectReplicaPrivate();

    static QRemoteObjectReplicaPrivate *get(QRemoteObjectReplica *replica);

    // The first property and method of the replica's interface in its meta-object.
    static int propertyBase();
    static int methodBase();

    void setState(QRemoteObjectReplica::State newState);
    void initialize(const QtRemoteObjectsPrivate::ApiDefinition &definition, const QVariantList &values);
    void propertyChanged(int sourceIndex, const QVariant &value);
    void signalEmitted(int sourceIndex, const QVariantList &args);
    void sourceLost();
    // The source's index of the replica's property or method; -1 if the source has none.
    int sourceIndex(QMetaObject::Call call, int index) const;
    void dynamicMetacall(QMetaObject::Call call, int index, void **argv);
    void emitPropertyNotify(int replicaProperty);
    void restorePersisted();

    QRemoteObjectReplica *q;
    QPointer<QRemoteObjectNode> node;
    QString name;
    QRemoteObjectReplica::State state = QRemoteObjectReplica::Uninitialized;
    bool dynamic = false;
    bool everValid = false;
    QVariantList properties;
    const QMetaObject *dynamicMeta = nullptr;
    QtRemoteObjectsPrivate::ApiDefinition definition;
    QList<int> propertyToSource; // by replica property, from propertyBase()
    QList<int> methodToSource;   // by replica method, from methodBase()
    QHash<int, int> sourceToProperty;
    QHash<int, int> sourceToMethod;
};

class QRemoteObjectNodePrivate {
public:
    struct ClientConnection {
        QUrl url; // empty for a connection that addClientSideConnection() added
        std::unique_ptr<QtRemoteObjectsPrivate::Connection> connection;
        bool ready = false;
        bool pingPending = false;
        QHash<QString, QtRemoteObjectsPrivate::ObjectEntry> objects;
        QSet<QString> subscribed;
    };
    struct PendingCall {
        ClientConnection *client;
        std::shared_ptr<QRemoteObjectPendingCallData> data;
    };

    explicit QRemoteObjectNodePrivate(QRemoteObjectNode *node) : q(node) {}
    virtual ~QRemoteObjectNodePrivate();

    bool connectToUrl(const QUrl &url);
    void openClient(ClientConnection *client);
    void attachClient(ClientConnection *client, QIODevice *device, bool owns);
    void clientPacket(ClientConnection *client, QtRemoteObjectsPrivate::PacketType type, QDataStream &in);
    void clientClosed(ClientConnection *client);
    void objectAvailable(ClientConnection *client, const QString &name);
    void objectGone(ClientConnection *client, const QString &name);

    void addReplica(QRemoteObjectReplicaPrivate *replica);
    void removeReplica(QRemoteObjectReplicaPrivate *replica);
    void subscribe(const QString &name);
    QList<QRemoteObjectReplicaPrivate *> replicasNamed(const QString &name) const;
    std::shared_ptr<QRemoteObjectPendingCallData> invoke(QRemoteObjectReplicaPrivate *replica, QMetaObject::Call call,
                                                         int sourceIndex, const QVariantList &args, bool wantReply);

    void registryChanged();
    void heartbeat();
    void scheduleRetry();
    void setError(QRemoteObjectNode::ErrorCode code);

    QRemoteObjectNode *q;
    QString name;
    QUrl registryUrl;
    QRemoteObjectRegistry *registry = nullptr;
    QPointer<QRemoteObjectAbstractPersistedStore> store;
    int heartbeatInterval = 0;
    int heartbeatTimer = 0;
    int retryTimer = 0;
    QRemoteObjectNode::ErrorCode lastError = QRemoteObjectNode::NoError;
    std::vector<std::unique_ptr<ClientConnection>> clients;
    QHash<QString, ClientConnection *> subscriptions; // the connection each replicated name is read from
    QHash<QString, QList<QRemoteObjectReplicaPrivate *>> replicas;
    QHash<qint32, PendingCall> pendingCalls;
    qint32 nextSerial = 1;
};

class QRemoteObjectHostBasePrivate : public QRemoteObjectNodePrivate {
public:
    struct ServerConnection;
    struct Source {
        QString name;
        QPointer<QObject> object;
        QtRemoteObjectsPrivate::SourceApi api;
        QHash<int, QList<int>> notifyToProperties; // API method index of a notify signal -> API properties
        std::vector<QMetaObject::Connection> connections;
        QSet<ServerConnection *> subscribers;
    };
    struct ServerConnection {
        std::unique_ptr<QtRemoteObjectsPrivate::Connection> connection;
        bool ready = false;
    };

    explicit QRemoteObjectHostBasePrivate(QRemoteObjectNode *node) : QRemoteObjectNodePrivate(node) {}
    ~QRemoteObjectHostBasePrivate() override;

    bool listen(const QUrl &url);
    void stopListening();
    void acceptConnection(QIODevice *device, bool owns);
    void serverPacket(ServerConnection *server, QtRemoteObjectsPrivate::PacketType type, QDataStream &in);
    void serverClosed(ServerConnection *server);
    void sendInit(ServerConnection *server, Source *source);
    void sourceSignal(Source *source, int apiMethod, void *const *argv);
    void invokeOnSource(ServerConnection *server, Source *source, int call, int index, const QVariantList &args,
                        qint32 serial);
    void broadcast(QtRemoteObjectsPrivate::PacketType type, const QByteArray &payload);
    bool enable(QObject *object, const QMetaObject *api, const QString &name);
    bool disable(QObject *object);
    void registerAll();
    QUrl effectiveHostUrl() const;

    QUrl hostUrl;
    std::unique_ptr<QTcpServer> tcpServer;
    std::unique_ptr<QLocalServer> localServer;
    QHash<QString, std::shared_ptr<Source>> sources;
    std::vector<std::unique_ptr<ServerConnection>> servers;
    QRemoteObjectRegistrySource *registrySource = nullptr;
    ServerConnection *currentInvoker = nullptr;
};

// The source of the registry that a QRemoteObjectRegistryHost hosts. Its interface matches QRemoteObjectRegistry.
class QRemoteObjectRegistrySource : public QObject {
    Q_OBJECT
    Q_CLASSINFO(QCLASSINFO_REMOTEOBJECT_TYPE, "Registry")
    Q_PROPERTY(QRemoteObjectSourceLocations sourceLocations READ sourceLocations NOTIFY sourceLocationsChanged)
public:
    explicit QRemoteObjectRegistrySource(QRemoteObjectHostBasePrivate *host, QObject *parent = nullptr);
    ~QRemoteObjectRegistrySource() override;

    QRemoteObjectSourceLocations sourceLocations() const { return m_locations; }
    // Removes the sources that the given connection added.
    void removeAddedBy(const void *connection);

Q_SIGNALS:
    void remoteObjectAdded(const QRemoteObjectSourceLocation &entry);
    void remoteObjectRemoved(const QRemoteObjectSourceLocation &entry);
    void sourceLocationsChanged();

public Q_SLOTS:
    void addSource(const QRemoteObjectSourceLocation &entry);
    void removeSource(const QRemoteObjectSourceLocation &entry);

private:
    QRemoteObjectHostBasePrivate *m_host;
    QRemoteObjectSourceLocations m_locations;
    QHash<QString, const void *> m_addedBy;
};
