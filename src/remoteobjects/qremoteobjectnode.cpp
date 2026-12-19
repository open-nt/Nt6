// MIT License - see LICENSE
#include "qremoteobjectnode_p.h"

#include <QtCore/qcoreevent.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qhostaddress.h>
#include <QtNetwork/qlocalserver.h>
#include <QtNetwork/qlocalsocket.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>
#include <QtRemoteObjects/qremoteobjectdynamicreplica.h>
#include <QtRemoteObjects/qremoteobjectregistry.h>

#include <algorithm>

using namespace QtRemoteObjectsPrivate;

/*!
    \module NtRemoteObjects
    \title Nt Remote Objects C++ Classes
    \brief Classes for sharing live objects between programs.
    \cmaketarget Nt::RemoteObjects

    Nt Remote Objects has the API of Qt Remote Objects. A QRemoteObjectHost shares QObjects as sources; a
    QRemoteObjectNode acquires replicas of them, which follow their properties, emit their signals and pass their
    slot calls back. Replica and source classes are generated from \c .rep files by \c ntrepc (with
    \c qt_add_repc_replicas() and friends), and QRemoteObjectDynamicReplica needs no \c .rep file at all. Nodes find
    each other by address or through a QRemoteObjectRegistryHost.

    See \l{Using Nt Remote Objects} for a walk through.
*/

namespace {

// How long a node waits before it opens a lost connection again.
constexpr int kRetryInterval = 250;

bool isLocalScheme(const QString &scheme) {
    return scheme == QLatin1String("local") || scheme == QLatin1String("localabstract");
}

bool isValidNodeUrl(const QUrl &url) {
    if (!url.isValid())
        return false;
    if (url.scheme() == QLatin1String("tcp"))
        return !url.host().isEmpty() && url.port() >= 0;
    if (isLocalScheme(url.scheme()))
        return !url.path().isEmpty() || !url.host().isEmpty();
    return false;
}

QString localName(const QUrl &url) { return url.path().isEmpty() ? url.host() : url.path(); }

QHostAddress hostAddress(const QString &host) {
    if (host.isEmpty() || host == QLatin1String("0.0.0.0"))
        return QHostAddress(QHostAddress::Any);
    if (host == QLatin1String("localhost"))
        return QHostAddress(QHostAddress::LocalHost);
    return QHostAddress(host);
}

QByteArray handshakePayload() {
    return encode([](QDataStream &out) { out << kProtocolMagic << kProtocolVersion; });
}

bool readHandshake(QDataStream &in) {
    quint32 magic = 0;
    quint32 version = 0;
    in >> magic >> version;
    return in.status() == QDataStream::Ok && magic == kProtocolMagic && version == kProtocolVersion;
}

QVariantList toWireList(const QVariantList &values) {
    QVariantList wire;
    wire.reserve(values.size());
    for (const QVariant &v : values)
        wire.append(toWire(v));
    return wire;
}

} // namespace

/*!
    \class QRemoteObjectAbstractPersistedStore
    \inmodule NtRemoteObjects
    \since 5.11
    \brief The QRemoteObjectAbstractPersistedStore class is the interface of a store that keeps the
    values of the \c PERSISTED properties of replicas between runs.

    Give a store to a node with QRemoteObjectNode::setPersistedStore(). A replica whose \c .rep
    file marks properties \c PERSISTED restores their values from the store when it is given a
    node, and saves them when it is destroyed, so that it starts with the last values it saw even
    before its source is there.

    \differences
    None.
    \enddifferences

    \sa QRemoteObjectNode::setPersistedStore()
*/

/*!
    Constructs a store with the given \a parent.
*/
QRemoteObjectAbstractPersistedStore::QRemoteObjectAbstractPersistedStore(QObject *parent) : QObject(parent) {}

/*!
    Destroys the store.
*/
QRemoteObjectAbstractPersistedStore::~QRemoteObjectAbstractPersistedStore() = default;

/*!
    \fn void QRemoteObjectAbstractPersistedStore::saveProperties(const QString &repName, const QByteArray &repSig, const QVariantList &values)

    Saves the \a values of the persisted properties of the replica type \a repName whose
    interface has the signature \a repSig.
*/

/*!
    \fn QVariantList QRemoteObjectAbstractPersistedStore::restoreProperties(const QString &repName, const QByteArray &repSig)

    Returns the values that saveProperties() saved for the replica type \a repName with the
    signature \a repSig, or an empty list.
*/

QRemoteObjectNodePrivate::~QRemoteObjectNodePrivate() = default;

QRemoteObjectHostBasePrivate::~QRemoteObjectHostBasePrivate() {
    for (auto it = sources.begin(); it != sources.end(); ++it) {
        for (const QMetaObject::Connection &c : it.value()->connections)
            QObject::disconnect(c);
    }
    sources.clear();
    servers.clear();
    stopListening();
}

void QRemoteObjectNodePrivate::setError(QRemoteObjectNode::ErrorCode code) {
    lastError = code;
    emit q->error(code);
}

bool QRemoteObjectNodePrivate::connectToUrl(const QUrl &url) {
    if (!isValidNodeUrl(url)) {
        qWarning("QRemoteObjectNode::connectToNode: invalid address %s", qPrintable(url.toString()));
        setError(QRemoteObjectNode::HostUrlInvalid);
        return false;
    }
    for (const auto &client : clients) {
        if (client->url == url)
            return false;
    }
    clients.push_back(std::make_unique<ClientConnection>());
    ClientConnection *client = clients.back().get();
    client->url = url;
    openClient(client);
    return true;
}

void QRemoteObjectNodePrivate::openClient(ClientConnection *client) {
    if (isLocalScheme(client->url.scheme())) {
        auto *socket = new QLocalSocket;
        attachClient(client, socket, true);
        Connection *connection = client->connection.get();
        QObject::connect(socket, &QLocalSocket::connected, connection,
                         [connection] { connection->send(Handshake, handshakePayload()); });
        socket->connectToServer(localName(client->url));
    } else {
        auto *socket = new QTcpSocket;
        attachClient(client, socket, true);
        Connection *connection = client->connection.get();
        QObject::connect(socket, &QTcpSocket::connected, connection,
                         [connection] { connection->send(Handshake, handshakePayload()); });
        socket->connectToHost(client->url.host(), static_cast<quint16>(client->url.port()));
    }
}

void QRemoteObjectNodePrivate::attachClient(ClientConnection *client, QIODevice *device, bool owns) {
    client->connection = std::make_unique<Connection>(device, owns);
    client->ready = false;
    client->pingPending = false;
    client->connection->onPacket = [this, client](PacketType type, QDataStream &in) { clientPacket(client, type, in); };
    client->connection->onClosed = [this, client] { clientClosed(client); };
}

void QRemoteObjectNodePrivate::clientPacket(ClientConnection *client, PacketType type, QDataStream &in) {
    switch (type) {
    case Handshake:
        if (!readHandshake(in)) {
            qWarning("QRemoteObjectNode: the node at %s speaks another protocol", qPrintable(client->url.toString()));
            setError(QRemoteObjectNode::ProtocolMismatch);
            client->connection->abort();
            return;
        }
        client->ready = true;
        break;
    case ObjectList: {
        QList<ObjectEntry> entries;
        in >> entries;
        client->objects.clear();
        for (const ObjectEntry &e : entries)
            client->objects.insert(e.name, e);
        for (const ObjectEntry &e : entries)
            objectAvailable(client, e.name);
        break;
    }
    case ObjectAdded: {
        ObjectEntry e;
        in >> e;
        client->objects.insert(e.name, e);
        objectAvailable(client, e.name);
        break;
    }
    case ObjectRemoved: {
        QString objectName;
        in >> objectName;
        client->objects.remove(objectName);
        objectGone(client, objectName);
        break;
    }
    case InitObject: {
        QString objectName;
        ApiDefinition def;
        QVariantList values;
        in >> objectName >> def >> values;
        if (in.status() != QDataStream::Ok || subscriptions.value(objectName) != client)
            return;
        for (QRemoteObjectReplicaPrivate *r : replicasNamed(objectName))
            r->initialize(def, values);
        break;
    }
    case PropertyChange: {
        QString objectName;
        qint32 index = -1;
        QVariant value;
        in >> objectName >> index >> value;
        if (in.status() != QDataStream::Ok || subscriptions.value(objectName) != client)
            return;
        for (QRemoteObjectReplicaPrivate *r : replicasNamed(objectName))
            r->propertyChanged(index, value);
        break;
    }
    case SignalEmitted: {
        QString objectName;
        qint32 index = -1;
        QVariantList args;
        in >> objectName >> index >> args;
        if (in.status() != QDataStream::Ok || subscriptions.value(objectName) != client)
            return;
        for (QRemoteObjectReplicaPrivate *r : replicasNamed(objectName))
            r->signalEmitted(index, args);
        break;
    }
    case InvokeReply: {
        QString objectName;
        qint32 serial = 0;
        QVariant value;
        bool ok = false;
        in >> objectName >> serial >> value >> ok;
        const auto it = pendingCalls.find(serial);
        if (it == pendingCalls.end() || it->client != client)
            return;
        std::shared_ptr<QRemoteObjectPendingCallData> data = it->data;
        pendingCalls.erase(it);
        data->finish(value, ok && in.status() == QDataStream::Ok ? QRemoteObjectPendingCall::NoError
                                                                 : QRemoteObjectPendingCall::InvalidMessage);
        break;
    }
    case Pong:
        client->pingPending = false;
        break;
    default:
        break;
    }
}

void QRemoteObjectNodePrivate::clientClosed(ClientConnection *client) {
    client->ready = false;
    client->pingPending = false;
    client->objects.clear();
    const QSet<QString> lost = client->subscribed;
    client->subscribed.clear();
    for (const QString &objectName : lost) {
        subscriptions.remove(objectName);
        for (QRemoteObjectReplicaPrivate *r : replicasNamed(objectName))
            r->sourceLost();
    }
    for (auto it = pendingCalls.begin(); it != pendingCalls.end();) {
        if (it->client == client) {
            std::shared_ptr<QRemoteObjectPendingCallData> data = it->data;
            it = pendingCalls.erase(it);
            data->finish(QVariant(), QRemoteObjectPendingCall::InvalidMessage);
        } else {
            ++it;
        }
    }
    // The connection is inside one of its own callbacks: it goes once control is back in the event loop.
    if (client->connection)
        client->connection.release()->deleteLater();
    if (client->url.isEmpty()) {
        const auto it =
            std::find_if(clients.begin(), clients.end(), [client](const auto &c) { return c.get() == client; });
        if (it != clients.end())
            clients.erase(it);
    } else {
        scheduleRetry();
    }
    for (const QString &objectName : lost)
        subscribe(objectName);
}

void QRemoteObjectNodePrivate::scheduleRetry() {
    if (!retryTimer)
        retryTimer = q->startTimer(kRetryInterval);
}

void QRemoteObjectNodePrivate::objectAvailable(ClientConnection *client, const QString &objectName) {
    if (!client->ready || !replicas.contains(objectName) || subscriptions.contains(objectName))
        return;
    subscriptions.insert(objectName, client);
    client->subscribed.insert(objectName);
    client->connection->send(AddObject, encode([&](QDataStream &out) { out << objectName; }));
}

void QRemoteObjectNodePrivate::objectGone(ClientConnection *client, const QString &objectName) {
    if (subscriptions.value(objectName) != client)
        return;
    subscriptions.remove(objectName);
    client->subscribed.remove(objectName);
    for (QRemoteObjectReplicaPrivate *r : replicasNamed(objectName))
        r->sourceLost();
    subscribe(objectName);
}

void QRemoteObjectNodePrivate::subscribe(const QString &objectName) {
    if (subscriptions.contains(objectName) || !replicas.contains(objectName))
        return;
    for (const auto &client : clients) {
        if (client->ready && client->objects.contains(objectName)) {
            objectAvailable(client.get(), objectName);
            return;
        }
    }
    // Not on a node this one is connected to: the registry may know where it is.
    if (registry && registry->isReplicaValid()) {
        const QRemoteObjectSourceLocations locations = registry->sourceLocations();
        const auto it = locations.constFind(objectName);
        if (it != locations.constEnd()) {
            const bool known =
                std::any_of(clients.begin(), clients.end(), [&](const auto &c) { return c->url == it->hostUrl; });
            if (!known)
                connectToUrl(it->hostUrl);
        }
    }
}

QList<QRemoteObjectReplicaPrivate *> QRemoteObjectNodePrivate::replicasNamed(const QString &objectName) const {
    return replicas.value(objectName);
}

void QRemoteObjectNodePrivate::addReplica(QRemoteObjectReplicaPrivate *replica) {
    replicas[replica->name].append(replica);
    if (ClientConnection *client = subscriptions.value(replica->name)) {
        // Ask again, so that the host sends the source's state for the new replica.
        client->connection->send(AddObject, encode([&](QDataStream &out) { out << replica->name; }));
        return;
    }
    subscribe(replica->name);
}

void QRemoteObjectNodePrivate::removeReplica(QRemoteObjectReplicaPrivate *replica) {
    const auto it = replicas.find(replica->name);
    if (it != replicas.end()) {
        it->removeAll(replica);
        if (!it->isEmpty())
            return;
        replicas.erase(it);
    }
    ClientConnection *client = subscriptions.take(replica->name);
    if (!client)
        return;
    client->subscribed.remove(replica->name);
    if (client->connection)
        client->connection->send(RemoveObject, encode([&](QDataStream &out) { out << replica->name; }));
}

std::shared_ptr<QRemoteObjectPendingCallData> QRemoteObjectNodePrivate::invoke(QRemoteObjectReplicaPrivate *replica,
                                                                               QMetaObject::Call call, int sourceIndex,
                                                                               const QVariantList &args,
                                                                               bool wantReply) {
    auto data = std::make_shared<QRemoteObjectPendingCallData>();
    ClientConnection *client = subscriptions.value(replica->name);
    if (!client || !client->connection || replica->state != QRemoteObjectReplica::Valid) {
        qWarning("QRemoteObjectReplica: %s is not connected to its source; the call is dropped",
                 qPrintable(replica->name));
        data->finish(QVariant(), QRemoteObjectPendingCall::InvalidMessage);
        return data;
    }
    const qint32 serial = wantReply ? nextSerial++ : -1;
    if (nextSerial <= 0)
        nextSerial = 1;
    client->connection->send(InvokeMethod, encode([&](QDataStream &out) {
                                 out << replica->name << static_cast<qint32>(call) << static_cast<qint32>(sourceIndex)
                                     << toWireList(args) << serial;
                             }));
    if (wantReply)
        pendingCalls.insert(serial, PendingCall{client, data});
    else
        data->finish(QVariant(), QRemoteObjectPendingCall::NoError);
    return data;
}

void QRemoteObjectNodePrivate::registryChanged() {
    const QList<QString> names = replicas.keys();
    for (const QString &objectName : names)
        subscribe(objectName);
}

void QRemoteObjectNodePrivate::heartbeat() {
    std::vector<ClientConnection *> snapshot;
    snapshot.reserve(clients.size());
    for (const auto &client : clients)
        snapshot.push_back(client.get());
    for (ClientConnection *client : snapshot) {
        const bool alive =
            std::any_of(clients.begin(), clients.end(), [client](const auto &c) { return c.get() == client; });
        if (!alive || !client->ready || !client->connection)
            continue;
        if (client->pingPending) {
            // No answer within a whole interval: the connection is dead.
            client->connection->abort();
            continue;
        }
        client->pingPending = true;
        client->connection->send(Ping);
    }
}

/*!
    \class QRemoteObjectNode
    \inmodule NtRemoteObjects
    \since 5.9
    \brief The QRemoteObjectNode class is a node of a network of remote objects: it connects to
    host nodes and gives replicas of the objects they share.

    A host node (QRemoteObjectHost) shares objects, its sources, with enableRemoting(). A node
    connects to a host with connectToNode(), or finds the hosts through a registry
    (setRegistryUrl()), and acquires a replica of a source by its name. A replica is a local
    copy that follows the source: it has the source's properties, emits its signals and passes
    calls of its slots to the source.

    \code
    QRemoteObjectNode node;
    node.connectToNode(QUrl(QStringLiteral("tcp://127.0.0.1:9999")));
    auto *lamp = node.acquire<LampReplica>();               // generated by ntrepc from lamp.rep
    QObject::connect(lamp, &LampReplica::brightnessChanged, [](int b) { qDebug() << b; });
    \endcode

    Addresses are URLs: \c{tcp://host:port} for TCP, and \c{local:name} for a local socket. Any
    other transport works through addClientSideConnection() and
    QRemoteObjectHostBase::addHostSideConnection(), which take an open QIODevice.

    \differences
    Nodes speak a protocol of Nt's own, so an Nt node cannot talk to a node built with Qt.
    \c{localabstract:} addresses are local sockets in the file system, as \c{local:} ones.
    There is no \c acquireModel() and no \c registerExternalSchema(). A node can only connect
    to a given address once.
    \enddifferences

    \sa QRemoteObjectHost, QRemoteObjectReplica, {Using Nt Remote Objects}
*/

/*!
    \enum QRemoteObjectNode::ErrorCode

    The errors that a node reports with error() and lastError().

    \value NoError No error.
    \value RegistryNotAcquired The node has no registry.
    \value RegistryAlreadyHosted A registry is already hosted at the address.
    \value NodeIsNoServer The node is not a host node.
    \value ServerAlreadyCreated The host node already listens.
    \value UnintendedRegistryHosting The host address is the registry's.
    \value OperationNotValidOnClientNode The operation needs a host node.
    \value SourceNotRegistered The object is not a source of this node.
    \value MissingObjectName The object has no name to share it under.
    \value HostUrlInvalid The address is not one that a node can use.
    \value ProtocolMismatch The other node speaks another protocol.
    \value ListenFailed The host node could not listen at its address.
    \value SocketAccessError The socket could not be opened.
*/

/*!
    Constructs a node with the given \a parent. Connect it to a host with connectToNode() or to a
    registry with setRegistryUrl().
*/
QRemoteObjectNode::QRemoteObjectNode(QObject *parent)
    : QObject(parent), d_ptr(std::make_unique<QRemoteObjectNodePrivate>(this)) {
    registerTypes();
}

/*!
    Constructs a node with the given \a parent that finds hosts through the registry at
    \a registryAddress.
*/
QRemoteObjectNode::QRemoteObjectNode(const QUrl &registryAddress, QObject *parent) : QRemoteObjectNode(parent) {
    setRegistryUrl(registryAddress);
}

/*!
    \internal
    Constructs the node of a host, whose private part \a d also holds the sources, with the given \a parent.
*/
QRemoteObjectNode::QRemoteObjectNode(std::unique_ptr<QRemoteObjectNodePrivate> d, QObject *parent)
    : QObject(parent), d_ptr(std::move(d)) {
    registerTypes();
}

/*!
    Destroys the node and closes its connections. The replicas it gave stay, but no longer
    follow their sources.
*/
QRemoteObjectNode::~QRemoteObjectNode() {
    delete d_ptr->registry;
    d_ptr->registry = nullptr;
    for (const QList<QRemoteObjectReplicaPrivate *> &list : std::as_const(d_ptr->replicas)) {
        for (QRemoteObjectReplicaPrivate *r : list)
            r->node = nullptr;
    }
    d_ptr->replicas.clear();
    d_ptr->pendingCalls.clear();
    d_ptr->clients.clear();
}

/*!
    Connects the node to the host node at \a address, a URL such as \c{tcp://127.0.0.1:9999} or
    \c{local:switch}, and returns \c true if the address is one a node can use. The connection is
    made in the background, and made again whenever it is lost. Replicas of the sources of that
    host become valid once it is up.

    Returns \c false if the address is invalid or the node is already connected to it.

    \sa addClientSideConnection()
*/
bool QRemoteObjectNode::connectToNode(const QUrl &address) { return d_ptr->connectToUrl(address); }

/*!
    Connects the node to a host node over \a ioDevice, an open device of any kind whose other end
    the host gave to QRemoteObjectHostBase::addHostSideConnection(). The node does not take
    ownership of the device and does not open it again when it closes.
*/
void QRemoteObjectNode::addClientSideConnection(QIODevice *ioDevice) {
    if (!ioDevice || !ioDevice->isOpen()) {
        qWarning("QRemoteObjectNode::addClientSideConnection: the device is not open");
        return;
    }
    d_ptr->clients.push_back(std::make_unique<QRemoteObjectNodePrivate::ClientConnection>());
    QRemoteObjectNodePrivate::ClientConnection *client = d_ptr->clients.back().get();
    d_ptr->attachClient(client, ioDevice, false);
    client->connection->send(Handshake, handshakePayload());
}

/*!
    Sets the name of the node, which names it in debugging output, to \a name.
*/
void QRemoteObjectNode::setName(const QString &name) {
    d_ptr->name = name;
    setObjectName(name);
}

/*!
    \fn template <class ObjectType> ObjectType *QRemoteObjectNode::acquire()

    Returns a new replica of the class \c ObjectType, a replica class that \c ntrepc generated,
    for the source whose name is the type of the class (its \c QCLASSINFO_REMOTEOBJECT_TYPE).
    The caller owns the replica.
*/

/*!
    \fn template <class ObjectType> ObjectType *QRemoteObjectNode::acquire(const QString &name)

    Returns a new replica of the class \c ObjectType for the source called \a name. The caller
    owns the replica, which starts in the QRemoteObjectReplica::Default state and becomes valid
    once its source is found.
*/

/*!
    \fn template <class T> QStringList QRemoteObjectNode::instances() const

    Returns the names of the sources of the type of the replica class \c T that the node knows.
*/

/*!
    Returns the names of the sources of the type \a typeName that the node knows, from the hosts
    it is connected to and from its registry.
*/
QStringList QRemoteObjectNode::instances(QStringView typeName) const {
    QStringList names;
    const QString type = typeName.toString();
    if (d_ptr->registry) {
        const QRemoteObjectSourceLocations locations = d_ptr->registry->sourceLocations();
        for (auto it = locations.constBegin(); it != locations.constEnd(); ++it) {
            if (it->typeName == type && !names.contains(it.key()))
                names.append(it.key());
        }
    }
    for (const auto &client : d_ptr->clients) {
        for (const ObjectEntry &e : client->objects) {
            if (e.typeName == type && !names.contains(e.name))
                names.append(e.name);
        }
    }
    names.sort();
    return names;
}

/*!
    Returns a new replica of the source called \a name whose properties, signals and slots are
    those of the source, known only once it is valid. Use the meta-object of the replica, or
    \c SIGNAL() and \c SLOT() with the source's signatures, to work with it. The caller owns the
    replica.

    \code
    QRemoteObjectDynamicReplica *r = node.acquireDynamic(QStringLiteral("Lamp"));
    QObject::connect(r, &QRemoteObjectReplica::initialized, [r] {
        qDebug() << r->property("brightness");
    });
    \endcode
*/
QRemoteObjectDynamicReplica *QRemoteObjectNode::acquireDynamic(const QString &name) {
    return new QRemoteObjectDynamicReplica(this, name);
}

/*!
    Returns the address of the registry, or an empty URL.
*/
QUrl QRemoteObjectNode::registryUrl() const { return d_ptr->registryUrl; }

/*!
    Connects the node to the registry at \a registryAddress, through which it finds the hosts of
    the sources it acquires. Returns \c false if the node has a registry already or the address
    is invalid.
*/
bool QRemoteObjectNode::setRegistryUrl(const QUrl &registryAddress) {
    if (d_ptr->registry) {
        d_ptr->setError(RegistryAlreadyHosted);
        return false;
    }
    if (!d_ptr->connectToUrl(registryAddress))
        return false;
    d_ptr->registryUrl = registryAddress;
    d_ptr->registry = new QRemoteObjectRegistry(this, QStringLiteral("Registry"));
    QRemoteObjectNodePrivate *d = d_ptr.get();
    connect(d->registry, &QRemoteObjectRegistry::remoteObjectAdded, this,
            [this, d](const QRemoteObjectSourceLocation &entry) {
                emit remoteObjectAdded(entry);
                d->registryChanged();
            });
    connect(d->registry, &QRemoteObjectRegistry::remoteObjectRemoved, this,
            [this](const QRemoteObjectSourceLocation &entry) { emit remoteObjectRemoved(entry); });
    auto *host = dynamic_cast<QRemoteObjectHostBasePrivate *>(d);
    connect(d->registry, &QRemoteObjectReplica::stateChanged, this,
            [d, host](QRemoteObjectReplica::State state, QRemoteObjectReplica::State) {
                if (state != QRemoteObjectReplica::Valid)
                    return;
                if (host)
                    host->registerAll();
                d->registryChanged();
            });
    return true;
}

/*!
    Waits up to \a timeout milliseconds for the registry to be acquired, running the event loop,
    and returns \c true if it is. Returns \c false at once if the node has no registry.
*/
bool QRemoteObjectNode::waitForRegistry(int timeout) {
    if (!d_ptr->registry) {
        qWarning("QRemoteObjectNode::waitForRegistry: the node has no registry");
        d_ptr->setError(RegistryNotAcquired);
        return false;
    }
    return d_ptr->registry->waitForSource(timeout);
}

/*!
    Returns the replica of the registry, or \c nullptr if the node has none.
*/
const QRemoteObjectRegistry *QRemoteObjectNode::registry() const { return d_ptr->registry; }

/*!
    Returns the store of the persisted properties, or \c nullptr.
*/
QRemoteObjectAbstractPersistedStore *QRemoteObjectNode::persistedStore() const { return d_ptr->store; }

/*!
    Sets the store in which replicas keep their \c PERSISTED properties to \a persistedStore. The
    node does not take ownership of it.
*/
void QRemoteObjectNode::setPersistedStore(QRemoteObjectAbstractPersistedStore *persistedStore) {
    d_ptr->store = persistedStore;
}

/*!
    Returns the interval, in milliseconds, at which the node checks its connections; 0 means
    never.
*/
int QRemoteObjectNode::heartbeatInterval() const { return d_ptr->heartbeatInterval; }

/*!
    Makes the node check each connection every \a interval milliseconds: a connection whose host
    has not answered within an interval is closed and made again, and its replicas go to
    QRemoteObjectReplica::Suspect meanwhile. 0 turns the check off.
*/
void QRemoteObjectNode::setHeartbeatInterval(int interval) {
    if (interval < 0)
        interval = 0;
    if (interval == d_ptr->heartbeatInterval)
        return;
    d_ptr->heartbeatInterval = interval;
    if (d_ptr->heartbeatTimer) {
        killTimer(d_ptr->heartbeatTimer);
        d_ptr->heartbeatTimer = 0;
    }
    if (interval > 0)
        d_ptr->heartbeatTimer = startTimer(interval);
    emit heartbeatIntervalChanged(interval);
}

/*!
    Returns the last error that the node reported.
*/
QRemoteObjectNode::ErrorCode QRemoteObjectNode::lastError() const { return d_ptr->lastError; }

/*!
    \reimp
*/
void QRemoteObjectNode::timerEvent(QTimerEvent *event) {
    if (event->timerId() == d_ptr->heartbeatTimer) {
        d_ptr->heartbeat();
        return;
    }
    if (event->timerId() == d_ptr->retryTimer) {
        bool waiting = false;
        for (const auto &client : d_ptr->clients) {
            if (!client->url.isEmpty() && !client->connection) {
                d_ptr->openClient(client.get());
                waiting = true;
            }
        }
        if (!waiting) {
            killTimer(d_ptr->retryTimer);
            d_ptr->retryTimer = 0;
        }
        return;
    }
    QObject::timerEvent(event);
}

/*!
    \fn void QRemoteObjectNode::remoteObjectAdded(const QRemoteObjectSourceLocation &entry)

    This signal is emitted when the registry learns of a new source, \a entry.
*/

/*!
    \fn void QRemoteObjectNode::remoteObjectRemoved(const QRemoteObjectSourceLocation &entry)

    This signal is emitted when the source \a entry leaves the registry.
*/

/*!
    \fn void QRemoteObjectNode::error(QRemoteObjectNode::ErrorCode errorCode)

    This signal is emitted with \a errorCode when the node fails.
*/

/*!
    \fn void QRemoteObjectNode::heartbeatIntervalChanged(int heartbeatInterval)

    This signal is emitted when the heartbeat interval changes to \a heartbeatInterval.
*/

// ---------------------------------------------------------------------------------------------------------------
// Hosts

bool QRemoteObjectHostBasePrivate::listen(const QUrl &url) {
    if (!isValidNodeUrl(url)) {
        qWarning("QRemoteObjectHost: invalid address %s", qPrintable(url.toString()));
        setError(QRemoteObjectNode::HostUrlInvalid);
        return false;
    }
    if (tcpServer || localServer) {
        setError(QRemoteObjectNode::ServerAlreadyCreated);
        return false;
    }
    if (isLocalScheme(url.scheme())) {
        localServer = std::make_unique<QLocalServer>();
        const QString serverName = localName(url);
        if (!localServer->listen(serverName)) {
            // A socket left behind by a host that crashed.
            QLocalServer::removeServer(serverName);
            if (!localServer->listen(serverName)) {
                qWarning("QRemoteObjectHost: cannot listen at %s: %s", qPrintable(url.toString()),
                         qPrintable(localServer->errorString()));
                localServer.reset();
                setError(QRemoteObjectNode::ListenFailed);
                return false;
            }
        }
        QLocalServer *server = localServer.get();
        QObject::connect(server, &QLocalServer::newConnection, q, [this, server] {
            while (QLocalSocket *socket = server->nextPendingConnection()) {
                socket->setParent(nullptr);
                acceptConnection(socket, true);
            }
        });
    } else {
        tcpServer = std::make_unique<QTcpServer>();
        if (!tcpServer->listen(hostAddress(url.host()), static_cast<quint16>(url.port()))) {
            qWarning("QRemoteObjectHost: cannot listen at %s: %s", qPrintable(url.toString()),
                     qPrintable(tcpServer->errorString()));
            tcpServer.reset();
            setError(QRemoteObjectNode::ListenFailed);
            return false;
        }
        QTcpServer *server = tcpServer.get();
        QObject::connect(server, &QTcpServer::newConnection, q, [this, server] {
            while (QTcpSocket *socket = server->nextPendingConnection()) {
                socket->setParent(nullptr);
                acceptConnection(socket, true);
            }
        });
    }
    hostUrl = url;
    return true;
}

void QRemoteObjectHostBasePrivate::stopListening() {
    tcpServer.reset();
    localServer.reset();
}

QUrl QRemoteObjectHostBasePrivate::effectiveHostUrl() const {
    QUrl url = hostUrl;
    if (tcpServer && url.port() == 0)
        url.setPort(tcpServer->serverPort());
    return url;
}

void QRemoteObjectHostBasePrivate::acceptConnection(QIODevice *device, bool owns) {
    servers.push_back(std::make_unique<ServerConnection>());
    ServerConnection *server = servers.back().get();
    server->connection = std::make_unique<Connection>(device, owns);
    server->connection->onPacket = [this, server](PacketType type, QDataStream &in) { serverPacket(server, type, in); };
    server->connection->onClosed = [this, server] { serverClosed(server); };
}

void QRemoteObjectHostBasePrivate::serverPacket(ServerConnection *server, PacketType type, QDataStream &in) {
    switch (type) {
    case Handshake: {
        if (!readHandshake(in)) {
            qWarning("QRemoteObjectHost: a node that speaks another protocol connected");
            setError(QRemoteObjectNode::ProtocolMismatch);
            server->connection->abort();
            return;
        }
        server->ready = true;
        server->connection->send(Handshake, handshakePayload());
        QList<ObjectEntry> entries;
        for (auto it = sources.constBegin(); it != sources.constEnd(); ++it)
            entries.append(
                ObjectEntry{it.key(), it.value()->api.definition.typeName, it.value()->api.definition.signature});
        server->connection->send(ObjectList, encode([&](QDataStream &out) { out << entries; }));
        break;
    }
    case AddObject: {
        QString objectName;
        in >> objectName;
        const std::shared_ptr<Source> source = sources.value(objectName);
        if (!source) {
            server->connection->send(ObjectRemoved, encode([&](QDataStream &out) { out << objectName; }));
            return;
        }
        source->subscribers.insert(server);
        sendInit(server, source.get());
        break;
    }
    case RemoveObject: {
        QString objectName;
        in >> objectName;
        if (const std::shared_ptr<Source> source = sources.value(objectName))
            source->subscribers.remove(server);
        break;
    }
    case InvokeMethod: {
        QString objectName;
        qint32 call = 0;
        qint32 index = -1;
        QVariantList args;
        qint32 serial = -1;
        in >> objectName >> call >> index >> args >> serial;
        if (in.status() != QDataStream::Ok)
            return;
        const std::shared_ptr<Source> source = sources.value(objectName);
        if (!source) {
            if (serial >= 0) {
                server->connection->send(
                    InvokeReply, encode([&](QDataStream &out) { out << objectName << serial << QVariant() << false; }));
            }
            return;
        }
        invokeOnSource(server, source.get(), call, index, args, serial);
        break;
    }
    case Ping:
        server->connection->send(Pong);
        break;
    default:
        break;
    }
}

void QRemoteObjectHostBasePrivate::serverClosed(ServerConnection *server) {
    for (auto it = sources.begin(); it != sources.end(); ++it)
        it.value()->subscribers.remove(server);
    if (currentInvoker == server)
        currentInvoker = nullptr;
    if (registrySource)
        registrySource->removeAddedBy(server);
    if (server->connection)
        server->connection.release()->deleteLater();
    const auto it = std::find_if(servers.begin(), servers.end(), [server](const auto &s) { return s.get() == server; });
    if (it != servers.end())
        servers.erase(it);
}

void QRemoteObjectHostBasePrivate::sendInit(ServerConnection *server, Source *source) {
    QObject *object = source->object;
    if (!object)
        return;
    const QMetaObject *mo = object->metaObject();
    QVariantList values;
    for (int index : source->api.objectProperties)
        values.append(toWire(mo->property(index).read(object)));
    server->connection->send(
        InitObject, encode([&](QDataStream &out) { out << source->name << source->api.definition << values; }));
}

void QRemoteObjectHostBasePrivate::sourceSignal(Source *source, int apiMethod, void *const *argv) {
    QObject *object = source->object;
    if (!object || source->subscribers.isEmpty())
        return;
    const QMetaObject *mo = object->metaObject();
    const auto notify = source->notifyToProperties.constFind(apiMethod);
    if (notify != source->notifyToProperties.constEnd()) {
        for (int property : *notify) {
            const QVariant value = toWire(mo->property(source->api.objectProperties.at(property)).read(object));
            const QByteArray payload =
                encode([&](QDataStream &out) { out << source->name << static_cast<qint32>(property) << value; });
            for (ServerConnection *server : source->subscribers)
                server->connection->send(PropertyChange, payload);
        }
        return;
    }
    const QMetaMethod method = mo->method(source->api.objectMethods.at(apiMethod));
    QVariantList args;
    for (int i = 0; i < method.parameterCount(); ++i) {
        const QMetaType type = method.parameterMetaType(i);
        args.append(type.isValid() ? toWire(QVariant(type, argv[i])) : QVariant());
    }
    const QByteArray payload =
        encode([&](QDataStream &out) { out << source->name << static_cast<qint32>(apiMethod) << args; });
    for (ServerConnection *server : source->subscribers)
        server->connection->send(SignalEmitted, payload);
}

void QRemoteObjectHostBasePrivate::invokeOnSource(ServerConnection *server, Source *source, int call, int index,
                                                  const QVariantList &args, qint32 serial) {
    QObject *object = source->object;
    bool ok = false;
    QVariant result;
    if (object && call == QMetaObject::WriteProperty && index >= 0 && index < source->api.objectProperties.size() &&
        source->api.definition.properties.at(index).writable) {
        const QMetaProperty property = object->metaObject()->property(source->api.objectProperties.at(index));
        ok = property.write(object, fromWire(args.value(0), property.metaType()));
    } else if (object && call == QMetaObject::InvokeMetaMethod && index >= 0 &&
               index < source->api.objectMethods.size() && !source->api.definition.methods.at(index).isSignal) {
        const QMetaMethod method = object->metaObject()->method(source->api.objectMethods.at(index));
        const int count = method.parameterCount();
        if (count <= 10 && args.size() >= count) {
            QVariantList values;
            values.reserve(count);
            for (int i = 0; i < count; ++i) {
                const QMetaType type = method.parameterMetaType(i);
                QVariant v = fromWire(args.at(i), type);
                if (type.isValid() && type.id() != QMetaType::QVariant && v.metaType() != type)
                    v = QVariant(type);
                values.append(v);
            }
            const QMetaType returnType = method.returnMetaType();
            if (returnType.isValid() && returnType.id() != QMetaType::Void)
                result = QVariant(returnType);
            void *argv[11] = {nullptr};
            argv[0] = result.isValid() ? result.data() : nullptr;
            for (int i = 0; i < count; ++i) {
                QVariant &v = values[i];
                argv[i + 1] =
                    method.parameterMetaType(i).id() == QMetaType::QVariant ? static_cast<void *>(&v) : v.data();
            }
            currentInvoker = server;
            method.enclosingMetaObject()->d.static_metacall(object, QMetaObject::InvokeMetaMethod,
                                                            method.relativeMethodIndex(), argv);
            currentInvoker = nullptr;
            ok = true;
        }
    }
    if (serial < 0)
        return;
    // The call may have closed the connection or removed the source.
    const bool open =
        std::any_of(servers.begin(), servers.end(), [server](const auto &s) { return s.get() == server; });
    if (!open || !server->connection)
        return;
    const QString objectName = source->name;
    server->connection->send(InvokeReply,
                             encode([&](QDataStream &out) { out << objectName << serial << toWire(result) << ok; }));
}

void QRemoteObjectHostBasePrivate::broadcast(PacketType type, const QByteArray &payload) {
    for (const auto &server : servers) {
        if (server->ready && server->connection)
            server->connection->send(type, payload);
    }
}

bool QRemoteObjectHostBasePrivate::enable(QObject *object, const QMetaObject *api, const QString &requestedName) {
    if (!object || !api)
        return false;
    QString objectName = requestedName;
    if (objectName.isEmpty()) {
        const int info = api->indexOfClassInfo(QCLASSINFO_REMOTEOBJECT_TYPE);
        if (info >= 0)
            objectName = QString::fromLatin1(api->classInfo(info).value());
    }
    if (objectName.isEmpty())
        objectName = object->objectName();
    if (objectName.isEmpty()) {
        qWarning("QRemoteObjectHostBase::enableRemoting: the object has no name");
        setError(QRemoteObjectNode::MissingObjectName);
        return false;
    }
    if (sources.contains(objectName)) {
        qWarning("QRemoteObjectHostBase::enableRemoting: a source called %s exists already", qPrintable(objectName));
        return false;
    }
    auto source = std::make_shared<Source>();
    source->name = objectName;
    source->object = object;
    source->api = buildSourceApi(object->metaObject(), api);
    if (!source->api.valid)
        return false;
    const ApiDefinition &def = source->api.definition;
    for (int p = 0; p < def.properties.size(); ++p) {
        if (def.properties.at(p).notifyIndex >= 0)
            source->notifyToProperties[def.properties.at(p).notifyIndex].append(p);
    }
    Source *raw = source.get();
    const QMetaObject *mo = object->metaObject();
    for (int m = 0; m < def.methods.size(); ++m) {
        if (!def.methods.at(m).isSignal)
            continue;
        const QMetaMethod signal = mo->method(source->api.objectMethods.at(m));
        source->connections.push_back(QtPrivate::Access::connectFunction(
            object, signal, q, [this, raw, m](void *const *argv) { sourceSignal(raw, m, argv); }));
    }
    source->connections.push_back(
        QObject::connect(object, &QObject::destroyed, q, [this, object] { disable(object); }));
    sources.insert(objectName, source);
    broadcast(ObjectAdded,
              encode([&](QDataStream &out) { out << ObjectEntry{objectName, def.typeName, def.signature}; }));
    if (objectName != QLatin1String("Registry")) {
        const QRemoteObjectSourceLocation location(objectName,
                                                   QRemoteObjectSourceLocationInfo(def.typeName, effectiveHostUrl()));
        if (registrySource)
            registrySource->addSource(location);
        else if (registry && registry->isReplicaValid())
            registry->addSource(location);
    }
    return true;
}

bool QRemoteObjectHostBasePrivate::disable(QObject *object) {
    // An object that is being destroyed may already read as null through its guarded pointer.
    QStringList names;
    for (auto it = sources.constBegin(); it != sources.constEnd(); ++it) {
        if (it.value()->object == object || !it.value()->object)
            names.append(it.key());
    }
    if (names.isEmpty()) {
        setError(QRemoteObjectNode::SourceNotRegistered);
        return false;
    }
    for (const QString &objectName : names) {
        const std::shared_ptr<Source> source = sources.take(objectName);
        for (const QMetaObject::Connection &c : source->connections)
            QObject::disconnect(c);
        broadcast(ObjectRemoved, encode([&](QDataStream &out) { out << objectName; }));
        if (objectName != QLatin1String("Registry")) {
            const QRemoteObjectSourceLocation location(
                objectName, QRemoteObjectSourceLocationInfo(source->api.definition.typeName, effectiveHostUrl()));
            if (registrySource)
                registrySource->removeSource(location);
            else if (registry && registry->isReplicaValid())
                registry->removeSource(location);
        }
    }
    return true;
}

void QRemoteObjectHostBasePrivate::registerAll() {
    if (registrySource || !registry || !registry->isReplicaValid())
        return;
    for (auto it = sources.constBegin(); it != sources.constEnd(); ++it) {
        registry->addSource(QRemoteObjectSourceLocation(
            it.key(), QRemoteObjectSourceLocationInfo(it.value()->api.definition.typeName, effectiveHostUrl())));
    }
}

/*!
    \class QRemoteObjectHostBase
    \inmodule NtRemoteObjects
    \since 5.9
    \brief The QRemoteObjectHostBase class is the base of the nodes that share objects:
    QRemoteObjectHost and QRemoteObjectRegistryHost.

    enableRemoting() shares an object as a source under a name, and disableRemoting() stops.
    The interface of a source is that of the class that \c ntrepc generated from a \c .rep file
    when the object derives from one; for any other object it is every property, signal and
    public slot of its class above QObject.

    \differences
    There is no remoting of models (\c{enableRemoting(QAbstractItemModel *, ...)}), and no
    \c proxy() or \c reverseProxy(). \c AllowExternalRegistration is accepted and has no effect.
    \enddifferences

    \sa QRemoteObjectNode, QRemoteObjectHost
*/

/*!
    \enum QRemoteObjectHostBase::AllowedSchemas

    The address schemes that setHostUrl() accepts.

    \value BuiltInSchemasOnly Only \c tcp and \c local.
    \value AllowExternalRegistration Also schemes registered by the application; Nt has none, so
    this is the same as \c BuiltInSchemasOnly.
*/

/*!
    Constructs a host node with the given \a parent.
*/
QRemoteObjectHostBase::QRemoteObjectHostBase(QObject *parent)
    : QRemoteObjectNode(std::make_unique<QRemoteObjectHostBasePrivate>(this), parent) {}

/*!
    Destroys the host node, stops sharing its sources and closes its connections.
*/
QRemoteObjectHostBase::~QRemoteObjectHostBase() {
    QRemoteObjectHostBasePrivate *d = hostD();
    for (auto it = d->sources.begin(); it != d->sources.end(); ++it) {
        for (const QMetaObject::Connection &c : it.value()->connections)
            QObject::disconnect(c);
    }
    d->sources.clear();
    d->servers.clear();
    d->stopListening();
    delete d->registrySource;
    d->registrySource = nullptr;
}

/*!
    \internal
    Returns the private part of the host node.
*/
QRemoteObjectHostBasePrivate *QRemoteObjectHostBase::hostD() const {
    return static_cast<QRemoteObjectHostBasePrivate *>(d_ptr.get());
}

/*!
    \reimp
*/
void QRemoteObjectHostBase::setName(const QString &name) { QRemoteObjectNode::setName(name); }

/*!
    \fn template <template <typename> class ApiDefinition, typename ObjectType> bool QRemoteObjectHostBase::enableRemoting(ObjectType *object)

    Shares \a object with the interface \c ApiDefinition, the \c{<Name>SourceAPI} template that
    \c ntrepc generated, under the name of the type. The object need not derive from the
    generated source class: it only needs the properties, signals and slots of the interface.
*/

/*!
    Shares \a object as a source called \a name, and returns \c true if it is shared. With no
    \a name the object is shared under its \c QCLASSINFO_REMOTEOBJECT_TYPE or its object name.
    The source stops being shared when the object is destroyed.

    \sa disableRemoting()
*/
bool QRemoteObjectHostBase::enableRemoting(QObject *object, const QString &name) {
    if (!object)
        return false;
    return hostD()->enable(object, object->metaObject(), name);
}

bool QRemoteObjectHostBase::enableRemotingApi(QObject *object, const QMetaObject *api, const QString &name) {
    return hostD()->enable(object, api, name);
}

/*!
    Stops sharing \a remoteObject. Its replicas go to QRemoteObjectReplica::Suspect. Returns
    \c false if it was not shared by this node.
*/
bool QRemoteObjectHostBase::disableRemoting(QObject *remoteObject) { return hostD()->disable(remoteObject); }

/*!
    Serves a node over \a ioDevice, an open device of any kind whose other end the node gave to
    QRemoteObjectNode::addClientSideConnection(). The host does not take ownership of the device.
*/
void QRemoteObjectHostBase::addHostSideConnection(QIODevice *ioDevice) {
    if (!ioDevice || !ioDevice->isOpen()) {
        qWarning("QRemoteObjectHostBase::addHostSideConnection: the device is not open");
        return;
    }
    hostD()->acceptConnection(ioDevice, false);
}

/*!
    Returns the address at which the node listens. For a \c tcp address with port 0 it has the
    port that the system chose.
*/
QUrl QRemoteObjectHostBase::hostUrl() const { return hostD()->effectiveHostUrl(); }

/*!
    Makes the node listen at \a hostAddress and returns \c true if it does. \a allowedSchemas is
    for source compatibility. A node listens at one address only.
*/
bool QRemoteObjectHostBase::setHostUrl(const QUrl &hostAddress, AllowedSchemas allowedSchemas) {
    Q_UNUSED(allowedSchemas);
    return hostD()->listen(hostAddress);
}

/*!
    \class QRemoteObjectHost
    \inmodule NtRemoteObjects
    \since 5.9
    \brief The QRemoteObjectHost class is a node that shares objects with other nodes.

    \code
    QRemoteObjectHost host(QUrl(QStringLiteral("tcp://127.0.0.1:9999")));
    LampSimpleSource lamp;                       // generated by ntrepc from lamp.rep
    host.enableRemoting(&lamp);
    \endcode

    With a registry address the host lists its sources in the registry, so that nodes find them
    by name without knowing the host's address.

    \differences
    There is no \c setLocalServerOptions().
    \enddifferences

    \sa QRemoteObjectNode, QRemoteObjectRegistryHost
*/

/*!
    Constructs a host node with the given \a parent. Give it an address with setHostUrl().
*/
QRemoteObjectHost::QRemoteObjectHost(QObject *parent) : QRemoteObjectHostBase(parent) {}

/*!
    Constructs a host node with the given \a parent that listens at \a address and, if
    \a registryAddress is not empty, lists its sources in the registry there. \a allowedSchemas
    is for source compatibility.
*/
QRemoteObjectHost::QRemoteObjectHost(const QUrl &address, const QUrl &registryAddress, AllowedSchemas allowedSchemas,
                                     QObject *parent)
    : QRemoteObjectHostBase(parent) {
    if (!address.isEmpty())
        QRemoteObjectHost::setHostUrl(address, allowedSchemas);
    if (!registryAddress.isEmpty())
        setRegistryUrl(registryAddress);
}

/*!
    Constructs a host node with the given \a parent that listens at \a address.
*/
QRemoteObjectHost::QRemoteObjectHost(const QUrl &address, QObject *parent)
    : QRemoteObjectHost(address, QUrl(), BuiltInSchemasOnly, parent) {}

/*!
    Destroys the host node.
*/
QRemoteObjectHost::~QRemoteObjectHost() = default;

/*!
    \reimp
*/
QUrl QRemoteObjectHost::hostUrl() const { return QRemoteObjectHostBase::hostUrl(); }

/*!
    \reimp
*/
bool QRemoteObjectHost::setHostUrl(const QUrl &hostAddress, AllowedSchemas allowedSchemas) {
    const bool ok = QRemoteObjectHostBase::setHostUrl(hostAddress, allowedSchemas);
    if (ok)
        emit hostUrlChanged();
    return ok;
}

/*!
    \fn void QRemoteObjectHost::hostUrlChanged()

    This signal is emitted when the node starts listening at a new address.
*/

/*!
    \class QRemoteObjectRegistryHost
    \inmodule NtRemoteObjects
    \since 5.9
    \brief The QRemoteObjectRegistryHost class is a node that hosts the registry, through which
    other nodes find the sources of all the hosts.

    Hosts created with the registry's address list their sources in it, and nodes created with
    it find the host of a source when they acquire it. A source leaves the registry when its host
    disables it or disconnects.

    \code
    QRemoteObjectRegistryHost registry(QUrl(QStringLiteral("local:registry")));
    QRemoteObjectHost host(QUrl(QStringLiteral("local:lamps")), QUrl(QStringLiteral("local:registry")));
    QRemoteObjectNode node(QUrl(QStringLiteral("local:registry")));
    \endcode

    The registry host can share sources of its own as well.

    \differences
    None beyond those of QRemoteObjectHostBase.
    \enddifferences

    \sa QRemoteObjectRegistry
*/

/*!
    Constructs a registry host with the given \a parent that listens at \a registryAddress, if it
    is not empty.
*/
QRemoteObjectRegistryHost::QRemoteObjectRegistryHost(const QUrl &registryAddress, QObject *parent)
    : QRemoteObjectHostBase(parent) {
    if (!registryAddress.isEmpty())
        QRemoteObjectRegistryHost::setRegistryUrl(registryAddress);
}

/*!
    Destroys the registry host.
*/
QRemoteObjectRegistryHost::~QRemoteObjectRegistryHost() = default;

/*!
    Makes the node listen at \a registryUrl and host the registry there. Returns \c false if it
    hosts a registry already or cannot listen.
*/
bool QRemoteObjectRegistryHost::setRegistryUrl(const QUrl &registryUrl) {
    QRemoteObjectHostBasePrivate *d = hostD();
    if (d->registrySource) {
        d->setError(RegistryAlreadyHosted);
        return false;
    }
    if (!d->tcpServer && !d->localServer && !d->listen(registryUrl))
        return false;
    d->registrySource = new QRemoteObjectRegistrySource(d);
    d->enable(d->registrySource, &QRemoteObjectRegistrySource::staticMetaObject, QStringLiteral("Registry"));
    for (auto it = d->sources.constBegin(); it != d->sources.constEnd(); ++it) {
        if (it.key() != QLatin1String("Registry")) {
            d->registrySource->addSource(QRemoteObjectSourceLocation(
                it.key(), QRemoteObjectSourceLocationInfo(it.value()->api.definition.typeName, d->effectiveHostUrl())));
        }
    }
    // The node's own registry replica reads the registry through a connection to itself.
    return QRemoteObjectNode::setRegistryUrl(d->effectiveHostUrl());
}

// ---------------------------------------------------------------------------------------------------------------
// The registry's source

QRemoteObjectRegistrySource::QRemoteObjectRegistrySource(QRemoteObjectHostBasePrivate *host, QObject *parent)
    : QObject(parent), m_host(host) {}

QRemoteObjectRegistrySource::~QRemoteObjectRegistrySource() = default;

void QRemoteObjectRegistrySource::addSource(const QRemoteObjectSourceLocation &entry) {
    const auto it = m_locations.constFind(entry.first);
    if (it != m_locations.constEnd() && *it == entry.second)
        return;
    if (it != m_locations.constEnd())
        removeSource(QRemoteObjectSourceLocation(entry.first, *it));
    m_locations.insert(entry.first, entry.second);
    m_addedBy.insert(entry.first, m_host->currentInvoker);
    emit sourceLocationsChanged();
    emit remoteObjectAdded(entry);
}

void QRemoteObjectRegistrySource::removeSource(const QRemoteObjectSourceLocation &entry) {
    const auto it = m_locations.find(entry.first);
    if (it == m_locations.end() || *it != entry.second)
        return;
    m_locations.erase(it);
    m_addedBy.remove(entry.first);
    emit sourceLocationsChanged();
    emit remoteObjectRemoved(entry);
}

void QRemoteObjectRegistrySource::removeAddedBy(const void *connection) {
    QList<QRemoteObjectSourceLocation> gone;
    for (auto it = m_addedBy.constBegin(); it != m_addedBy.constEnd(); ++it) {
        if (it.value() == connection)
            gone.append(QRemoteObjectSourceLocation(it.key(), m_locations.value(it.key())));
    }
    for (const QRemoteObjectSourceLocation &entry : gone)
        removeSource(entry);
}

#include "moc_qremoteobjectnode.cpp"   // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qremoteobjectnode_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
