// MIT License - see LICENSE
#include "qyangdata_p.h"

#include <QtYang/qyangcontext.h>

#include <algorithm>

using namespace QtYangPrivate;

/*!
    \module NtYang
    \title Nt Yang C++ Classes
    \brief YANG modules (RFC 7950): checking data against them, and converting it between JSON and XML.
    \cmaketarget Nt::Yang

    Nt Yang reads the YANG modules that describe the configuration and state of network devices. With them,
    QYangContext checks instance data and converts between its two encodings, JSON (RFC 7951) and XML. Nt Restconf and
    Nt Netconf use it to talk JSON to an application and XML to a device.

    \code
    find_package(Nt6 REQUIRED COMPONENTS Yang)
    target_link_libraries(app PRIVATE Nt::Yang)
    \endcode

    See \l{Using Nt Yang} for an introduction.
*/

/*!
    \class QYangError
    \inmodule NtYang
    \since 6.6
    \brief The QYangError class says what is wrong with a node of YANG instance data.

    \differences
    This class is part of Nt only; Qt has no YANG support.
    \enddifferences

    \sa QYangContext::validate()
*/

/*!
    \fn QYangError::QYangError()

    Constructs an error with no content.
*/

/*!
    \fn QYangError::QYangError(const QString &path, const QString &message)

    Constructs an error at \a path with the text \a message.
*/

/*!
    \fn QString QYangError::path() const

    Returns the path of the node in the style of RESTCONF, such as
    \c{/ietf-interfaces:interfaces/interface=eth0/enabled}. Keys are shown as they are, not percent-encoded.
*/

/*!
    \fn QString QYangError::message() const

    Returns what is wrong with the node.
*/

/*!
    Returns the path and the message in one line.
*/
QString QYangError::toString() const {
    return m_path.isEmpty() ? m_message : QStringLiteral("%1: %2").arg(m_path, m_message);
}

/*!
    \class QYangContext
    \inmodule NtYang
    \since 6.6
    \brief The QYangContext class holds a set of YANG modules, and checks and converts data that they describe.

    Load the modules, from files with loadModule() or from text with addModule(), and use the context. Modules that a
    module imports or includes are found in the searchPaths():

    \code
    QYangContext yang;
    yang.addSearchPath("/usr/share/yang");
    if (!yang.loadModule("ietf-interfaces") || !yang.loadModule("iana-if-type"))
        qWarning() << yang.errorString();

    const QList<QYangError> errors = yang.validate(data, QYangContext::ConfigOnly);
    for (const QYangError &error : errors)
        qWarning() << error.toString();
    \endcode

    Data is YANG instance data in JSON (RFC 7951): members at the top have the name of their module in front, and
    64-bit numbers are strings. Annotations (RFC 7952), members that begin with \c @, become attributes in XML. In
    this way data for NETCONF can delete a node: \c{"@": {"ietf-netconf:operation": "delete"}}.

    The functions take the \e path of the node that the data is in, in the style of RESTCONF; keys in it are ignored.
    Without a path the data begins at the top of the datastore. The parameters of an operation are in the members
    \c input and \c output at the path of the operation.

    \section1 What is not checked

    Conditions in XPath are not evaluated: \c must, \c when, and whether the target of a \c leafref or an
    instance identifier exists. A node with a \c when is never reported as missing. The server checks these.
    Patterns that use Unicode blocks or the subtraction of character classes are skipped. A context holds one
    revision of each module.

    All functions are reentrant; a context must be used by one thread at a time.

    \differences
    This class is part of Nt only; Qt has no YANG support.
    \enddifferences

    \sa QYangNode, {Using Nt Yang}, QRestconfClient::setSchema()
*/

/*!
    \enum QYangContext::ValidationOption

    This enum says what validate() expects of the data.

    \value FullData The data is all there is below its path.
    \value PartialData The data is a part, such as an edit: mandatory nodes and entries may be missing. Keys of lists
           may not.
    \value ConfigOnly State nodes are errors.
*/

/*!
    Constructs a context without modules.
*/
QYangContext::QYangContext() : d(std::make_unique<Schema>()) {}

/*!
    Destroys the context.
*/
QYangContext::~QYangContext() = default;

/*!
    Returns the directories where modules are looked for.

    \sa addSearchPath()
*/
QStringList QYangContext::searchPaths() const { return d->searchPaths; }

/*!
    Adds \a directory to the directories where modules are looked for. A module is in the file \c name.yang or
    \c name@revision.yang.

    \sa searchPaths()
*/
void QYangContext::addSearchPath(const QString &directory) { d->searchPaths.append(directory); }

/*!
    Says that the server supports the \a features of \a module and no others. Nodes that depend on another feature do
    not exist then. All features of a module are supported unless this is called for it.
*/
void QYangContext::setFeatures(const QString &module, const QStringList &features) {
    d->features.insert(module, features);
    d->resolved = false;
}

/*!
    Loads the module \a name from the search paths, in \a revision, a date such as \c 2018-02-20, or in the newest
    revision there is if it is empty. It replaces a module of this name that was loaded before. Returns \c true if
    the module was found and is well formed; otherwise returns \c false and sets errorString(). The modules that it
    imports are loaded later, by resolve().

    \sa addModule()
*/
bool QYangContext::loadModule(const QString &name, const QString &revision) { return d->load(name, revision); }

/*!
    Adds the module or submodule whose text is \a yang, such as QNetconfClient::getSchema() receives from a device.
    Returns \c true if it is well formed; otherwise returns \c false and sets errorString().

    \sa loadModule()
*/
bool QYangContext::addModule(const QByteArray &yang) { return d->add(QString::fromUtf8(yang)); }

/*!
    Loads the modules that the loaded ones need, and builds the schema. Returns \c false and sets errorString() if a
    module is missing or refers to something that does not exist. The other functions call this when it is needed.
*/
bool QYangContext::resolve() const { return d->resolve(); }

/*!
    Returns what went wrong when a module was last loaded or the schema was built.
*/
QString QYangContext::errorString() const { return d->error; }

/*!
    Returns the names of the modules, without submodules.
*/
QStringList QYangContext::modules() const {
    QStringList names;
    for (const auto &entry : d->units) {
        if (entry.second->name == entry.second->module)
            names.append(entry.first);
    }
    return names;
}

/*!
    Returns the names of the modules and submodules that the loaded ones import or include and that are not loaded.
    resolve() looks for them in the searchPaths(). QNetconfSchemaLoader gets them from a device.
*/
QStringList QYangContext::missingModules() const {
    QStringList names = d->missing().keys();
    names.sort();
    return names;
}

/*!
    Returns the newest revision that \a module lists, or an empty string.
*/
QString QYangContext::revision(const QString &module) const {
    const auto it = d->units.find(module);
    return it == d->units.end() ? QString() : it->second->revision;
}

/*!
    Returns the XML namespace of \a module, or an empty string if it is not loaded.
*/
QString QYangContext::namespaceUri(const QString &module) const {
    const auto it = d->units.find(module);
    return it == d->units.end() ? QString() : it->second->namespaceUri;
}

/*!
    Returns \c true if the schema has a node at \a path, such as \c{ietf-interfaces:interfaces/interface/mtu};
    otherwise returns \c false.
*/
bool QYangContext::contains(const QString &path) const { return d->resolve() && d->nodeAt(path); }

/*!
    Returns the schema node at \a path, or the root, whose children are the top level nodes of all modules, if it is
    empty. The node is not valid if there is none or the schema cannot be built.
*/
QYangNode QYangContext::node(const QString &path) const {
    const Node *found = d->resolve() ? d->nodeAt(path) : nullptr;
    return found ? QYangNode(std::shared_ptr<const Node>(d->root, found)) : QYangNode();
}

/*!
    Returns the identities that \a node, whose type is QYangNode::IdentityRef, can have, as \c{module:name}.
*/
QStringList QYangContext::identities(const QYangNode &node) const {
    QStringList names;
    if (node.valueType() != QYangNode::IdentityRef || !d->resolve())
        return names;
    for (auto it = d->identities.constBegin(); it != d->identities.constEnd(); ++it) {
        const QStringList &bases = node.d->type->identities;
        if (std::all_of(bases.begin(), bases.end(), [&](const QString &base) { return d->isDerived(it.key(), base); }))
            names.append(it.key());
    }
    names.sort();
    return names;
}

/*!
    Returns the leaf whose values \a node, whose type is QYangNode::LeafRef, refers to. If that one refers to another,
    this is the last of them. The result is not valid if the path of the type cannot be followed.
*/
QYangNode QYangContext::leafrefTarget(const QYangNode &node) const {
    // The types of a node of an earlier schema refer to modules that may be gone.
    if (node.valueType() != QYangNode::LeafRef || !d->resolve() || !d->nodeAt(node.path()) ||
        node.d.get() != d->nodeAt(node.path()))
        return QYangNode();
    const Node *target = node.d.get();
    return d->follow(&target, target->type) ? QYangNode(std::shared_ptr<const Node>(d->root, target)) : QYangNode();
}

/*!
    Checks \a data, which is in the node at \a path, and returns what is wrong with it; an empty list if it is
    valid. \a options says what the data is.
*/
QList<QYangError> QYangContext::validate(const QJsonObject &data, ValidationOptions options,
                                         const QString &path) const {
    if (!d->resolve())
        return {QYangError(QString(), d->error)};
    const Node *parent = d->nodeAt(path);
    if (!parent)
        return {QYangError(path, QStringLiteral("there is no such node in the schema"))};
    JsonWalker walker(*d, options, nullptr);
    walker.walk(parent, data, path);
    return walker.errors;
}

/*!
    Converts \a data, which is in the node at \a path, from JSON to XML. Returns the elements without a root element
    around them, one for each member and each entry of a list. Returns a null byte array and stores why in
    \a errorString, if it is not null, when \a data does not fit the schema. Mandatory nodes may be missing.

    \sa fromXml()
*/
QByteArray QYangContext::toXml(const QJsonObject &data, const QString &path, QString *errorString) const {
    QString reason;
    QString xml = QLatin1String("");
    if (!d->resolve()) {
        reason = d->error;
    } else if (const Node *parent = d->nodeAt(path)) {
        JsonWalker walker(*d, PartialData, &xml);
        walker.walk(parent, data, path);
        if (!walker.errors.isEmpty())
            reason = walker.errors.first().toString();
    } else {
        reason = QStringLiteral("%1: there is no such node in the schema").arg(path);
    }
    if (errorString)
        *errorString = reason;
    return reason.isEmpty() ? xml.toUtf8() : QByteArray();
}

/*!
    Converts \a xml, the elements in the node at \a path, to JSON. The elements \c data and \c config of NETCONF
    around them are dropped. The elements in \c anyxml, and those in \c anydata that no loaded module has, become
    strings, objects and arrays by their shape, since XML does not tell their types. Returns an empty object and stores
    why in \a errorString, if it is not null, when \a xml is not well formed or does not fit the schema.

    \sa toXml()
*/
QJsonObject QYangContext::fromXml(const QByteArray &xml, const QString &path, QString *errorString) const {
    QString reason;
    QJsonObject result;
    std::vector<Element> elements;
    if (!d->resolve()) {
        reason = d->error;
    } else if (const Node *parent = d->nodeAt(path)) {
        if (parseElements(xml, &elements, &reason)) {
            XmlWalker walker(*d);
            result = walker.walk(parent, elements, path, QString());
            reason = walker.error;
        }
    } else {
        reason = QStringLiteral("%1: there is no such node in the schema").arg(path);
    }
    if (errorString)
        *errorString = reason;
    return reason.isEmpty() ? result : QJsonObject();
}
