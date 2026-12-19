// MIT License - see LICENSE
//
// Overview page about Nt Remote Objects for the NDoc documentation. This file holds only a documentation comment and
// is not part of the library.

/*!
    \page nt-remoteobjects.html
    \title Using Nt Remote Objects
    \ingroup guides
    \brief Sharing live objects between programs: sources, replicas, the registry and \c ntrepc.

    Nt Remote Objects is Qt Remote Objects for Nt. One program shares a QObject, the \e source; another program
    acquires a \e replica of it, a local QObject with the same properties, signals and slots. The replica's
    properties follow the source's, the source's signals are emitted by the replica, and the replica's slots run on
    the source. Programs connect over TCP, over local sockets, or over any QIODevice they open themselves.

    \section1 Building

    \code
    find_package(Nt6 REQUIRED COMPONENTS RemoteObjects)   # or find_package(Qt6 COMPONENTS RemoteObjects)

    qt_add_repc_sources(lamp_server lamp.rep)             # rep_lamp_source.h
    qt_add_repc_replicas(lamp_client lamp.rep)            # rep_lamp_replica.h
    target_link_libraries(lamp_server PRIVATE Qt6::RemoteObjects)
    \endcode

    \c qt_add_repc_merged() writes both kinds of class into \c rep_<name>_merged.h, for a program that is both. The
    functions are also there as \c nt_add_repc_sources(), \c nt_add_repc_replicas() and \c nt_add_repc_merged(),
    and \c ntrepc runs by hand:

    \code
    ntrepc -o replica lamp.rep rep_lamp_replica.h
    \endcode

    \section1 The Interface

    A \c .rep file declares what a source shares:

    \code
    #include <QtCore/QString>

    POD Reading(int sensor, double value)

    class Lamp
    {
        ENUM Colour {Red, Green = 4, Blue}
        PROP(int brightness = 50 READWRITE)
        PROP(QString label = "lamp")
        PROP(Colour colour = Green READONLY)
        PROP(Reading last READONLY)
        SLOT(void toggle())
        SLOT(int add(int a, int b))
        SIGNAL(blinked(int times))
    }
    \endcode

    For each class \c ntrepc writes:

    \table
    \header \li Class \li What it is
    \row \li \c LampSource \li An abstract QObject with the properties, signals and slots; derive from it to
         implement the slots and keep the properties yourself.
    \row \li \c LampSimpleSource \li A \c LampSource that keeps the properties in members and emits their notify
         signals; derive from it to implement the slots.
    \row \li \c LampSourceAPI \li The interface alone, for \c{enableRemoting<LampSourceAPI>(object)} with an object
         that has the same properties and methods without deriving from \c LampSource.
    \row \li \c LampReplica \li The replica, a QRemoteObjectReplica.
    \endtable

    The modifiers of \c PROP are those of Qt's \c repc. \c READPUSH, the default, makes the property read-only in
    the replica, which has a \c pushLabel() slot to set it on the source. \c READWRITE lets the replica write it,
    \c READONLY gives the replica no way to change it, and \c CONSTANT has no notify signal. \c PERSISTED keeps the
    value in the node's QRemoteObjectAbstractPersistedStore, so that a replica starts with the last value it saw. A
    slot that returns a value returns a QRemoteObjectPendingReply in the replica. A \c POD becomes a value class
    with its stream operators, which travels in properties, signals and slots.

    \section1 Sharing a Source

    \code
    class Lamp : public LampSimpleSource {
    public:
        void toggle() override { setBrightness(brightness() ? 0 : 50); }
        int add(int a, int b) override { return a + b; }
    };

    QRemoteObjectHost host(QUrl(QStringLiteral("tcp://0.0.0.0:9999")));
    Lamp lamp;
    host.enableRemoting(&lamp);         // shared as "Lamp", the type of the class
    \endcode

    Any QObject can be shared, generated or not. A plain object shares every property, signal and public slot of
    its class above QObject, under the name given to enableRemoting() or its object name.

    \section1 Acquiring a Replica

    \code
    QRemoteObjectNode node;
    node.connectToNode(QUrl(QStringLiteral("tcp://192.168.1.20:9999")));
    LampReplica *lamp = node.acquire<LampReplica>();
    QObject::connect(lamp, &LampReplica::brightnessChanged, [](int b) { qDebug() << "brightness" << b; });
    QObject::connect(lamp, &QRemoteObjectReplica::initialized, [lamp] {
        lamp->setBrightness(80);
        QRemoteObjectPendingReply<int> sum = lamp->add(2, 3);
        sum.waitForFinished();
        qDebug() << sum.returnValue();
    });
    \endcode

    A replica starts in the QRemoteObjectReplica::Default state with the defaults of the \c .rep file, becomes
    \c Valid once it has its source's values, and goes to \c Suspect when the connection or the source is lost; the
    node opens a lost connection again, and the replica becomes valid again with it. A replica whose interface
    differs from the source's goes to \c SignatureMismatch.

    Without a \c .rep file, QRemoteObjectNode::acquireDynamic() gives a QRemoteObjectDynamicReplica, whose
    meta-object is built from the source's interface when the replica is initialized:

    \code
    QRemoteObjectDynamicReplica *r = node.acquireDynamic(QStringLiteral("Lamp"));
    QObject::connect(r, &QRemoteObjectReplica::initialized, [r] {
        qDebug() << r->property("label");
        QMetaObject::invokeMethod(r, "toggle");
    });
    \endcode

    \section1 Addresses and Transports

    \table
    \header \li Address \li Transport
    \row \li \c{tcp://host:port} \li TCP. A host with port 0 listens on a port that the system chooses, which
         QRemoteObjectHostBase::hostUrl() then gives.
    \row \li \c{local:name} \li A local socket (QLocalServer and QLocalSocket).
    \row \li Any QIODevice \li QRemoteObjectHostBase::addHostSideConnection() on one side and
         QRemoteObjectNode::addClientSideConnection() on the other: a serial port, a TLS socket, a pipe.
    \endtable

    QRemoteObjectNode::setHeartbeatInterval() makes a node notice a host that stopped answering.

    \section1 The Registry

    A QRemoteObjectRegistryHost keeps the list of the sources of all the hosts that know its address, so that
    nodes find a source by its name alone:

    \code
    QRemoteObjectRegistryHost registry(QUrl(QStringLiteral("tcp://10.0.0.1:5800")));

    // In each program that shares:
    QRemoteObjectHost host(QUrl(QStringLiteral("tcp://10.0.0.7:0")), QUrl(QStringLiteral("tcp://10.0.0.1:5800")));

    // In each program that acquires:
    QRemoteObjectNode node(QUrl(QStringLiteral("tcp://10.0.0.1:5800")));
    LampReplica *lamp = node.acquire<LampReplica>();      // found through the registry
    \endcode

    A source leaves the registry when its host disables it or goes away. QRemoteObjectNode::instances() lists
    the sources of a type, and QRemoteObjectNode::remoteObjectAdded() announces new ones.

    \section1 Differences from Qt Remote Objects

    \list
    \li Nodes speak a protocol of Nt's own: an Nt node does not talk to one built with Qt.
    \li There are no model replicas (\c MODEL, QAbstractItemModelReplica), child replicas (\c CLASS), enumerations
        at the top level of a \c .rep file, \c USE_ENUM, \c FLAG, \c proxy(), \c reverseProxy() or QML types.
    \li \c{localabstract:} addresses are local sockets in the file system.
    \li Calls made on a replica that is not valid are dropped with a warning.
    \endlist

    \sa QRemoteObjectNode, QRemoteObjectHost, QRemoteObjectRegistryHost, QRemoteObjectReplica,
        QRemoteObjectDynamicReplica, QRemoteObjectPendingReply
*/
