// MIT License - see LICENSE
#pragma once

#include <QtCore/qdatastream.h>
#include <QtCore/qhash.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qpair.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>

// The name of the class information that holds the type of a remote object, as ntrepc writes it into the source and
// replica classes it generates: Q_CLASSINFO(QCLASSINFO_REMOTEOBJECT_TYPE, "Switch").
#define QCLASSINFO_REMOTEOBJECT_TYPE "RemoteObject Type"

// The name of the class information that holds the signature of a remote object's interface, a hash of its
// properties, signals and slots that ntrepc computes. A replica whose signature differs from that of the source goes
// to QRemoteObjectReplica::SignatureMismatch.
#define QCLASSINFO_REMOTEOBJECT_SIGNATURE "RemoteObject Signature"

/*!
    \class QRemoteObjectSourceLocationInfo
    \inmodule NtRemoteObjects
    \brief The QRemoteObjectSourceLocationInfo class tells where a source object is hosted: its
    type and the address of its host node.
    \since 5.9

    The registry (QRemoteObjectRegistry) keeps one for each source that a host node has made
    available, under the source's name.

    \differences
    None.
    \enddifferences

    \sa QRemoteObjectRegistry
*/
struct QRemoteObjectSourceLocationInfo {
    /*!
        Constructs an empty location.
    */
    QRemoteObjectSourceLocationInfo() = default;
    /*!
        Constructs the location of a source of the type \a typeName_ on the host node at \a hostUrl_.
    */
    QRemoteObjectSourceLocationInfo(const QString &typeName_, const QUrl &hostUrl_)
        : typeName(typeName_), hostUrl(hostUrl_) {}

    /*!
        Returns \c true if \a other has the same type name and host address.
    */
    bool operator==(const QRemoteObjectSourceLocationInfo &other) const {
        return other.typeName == typeName && other.hostUrl == hostUrl;
    }
    /*!
        Returns \c true if \a other differs in its type name or host address.
    */
    bool operator!=(const QRemoteObjectSourceLocationInfo &other) const { return !(*this == other); }

    /*!
        \variable QRemoteObjectSourceLocationInfo::typeName
        The type of the source, the \c QCLASSINFO_REMOTEOBJECT_TYPE of its class or its class name.
    */
    QString typeName;
    /*!
        \variable QRemoteObjectSourceLocationInfo::hostUrl
        The address of the node that hosts the source.
    */
    QUrl hostUrl;
};

// The name of a source and where it is hosted.
using QRemoteObjectSourceLocation = QPair<QString, QRemoteObjectSourceLocationInfo>;

// The locations of sources, by their names.
using QRemoteObjectSourceLocations = QHash<QString, QRemoteObjectSourceLocationInfo>;

// Writes the location info to the stream.
QDataStream &operator<<(QDataStream &stream, const QRemoteObjectSourceLocationInfo &info);
// Reads the location info from the stream.
QDataStream &operator>>(QDataStream &stream, QRemoteObjectSourceLocationInfo &info);
// Writes the name and location to the stream.
QDataStream &operator<<(QDataStream &stream, const QRemoteObjectSourceLocation &location);
// Reads the name and location from the stream.
QDataStream &operator>>(QDataStream &stream, QRemoteObjectSourceLocation &location);

// The meta-type system leaves std::pair without stream operators; this one has them, so that it travels in a QVariant.
namespace QtPrivate {
template <> struct HasStreamOut<QRemoteObjectSourceLocation> : std::true_type {};
template <> struct HasStreamIn<QRemoteObjectSourceLocation> : std::true_type {};
} // namespace QtPrivate

/*!
    \namespace QtRemoteObjects
    \inmodule NtRemoteObjects
    \brief The QtRemoteObjects namespace holds the enumerations of Nt Remote Objects.

    \differences
    Only \c InitialAction is there; the functions that Qt keeps there for generated code are
    not needed by \c ntrepc's output.
    \enddifferences
*/
namespace QtRemoteObjects {

/*!
    \enum QtRemoteObjects::InitialAction

    How a model replica fetches its data. Nt has no model replicas yet, so this is only for
    source compatibility.

    \value FetchRootSize Fetch the size of the root first.
    \value PrefetchData Fetch the data up front.
*/
enum InitialAction { FetchRootSize, PrefetchData };

} // namespace QtRemoteObjects
