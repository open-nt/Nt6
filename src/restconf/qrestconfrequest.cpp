// MIT License - see LICENSE
#include <QtRestconf/qrestconferror.h>
#include <QtRestconf/qrestconfrequest.h>

#include <QtCore/qurl.h>

/*!
    \class QRestconfRequest
    \inmodule NtRestconf
    \since 6.6
    \brief The QRestconfRequest class names a data resource of a RESTCONF server, with the options of a request to it.

    The path is what follows \c{{+restconf}/data/} in the resource's URL (RFC 8040, section 3.5.3). Each node is
    named as in the YANG module; the first one, and each that belongs to another module than its parent, has the
    name of its module in front. An entry of a list has its keys after an equals sign. Reserved characters in keys
    must be percent-encoded, which listEntry() does:

    \code
    QRestconfRequest request("ietf-interfaces:interfaces/" + QRestconfRequest::listEntry("interface", {"ge-0/0/1"}));
    request.setContent(QtRestconf::Content::NonConfig);
    request.setFields("oper-status;statistics/in-octets");
    \endcode

    An empty path names the whole datastore.

    The content, depth, fields and defaults apply to GET, the place of a new list entry to POST and PUT, and the
    entity tags to every method. Options that do not apply to a method are not sent.

    \differences
    This class is part of Nt only; Qt has no RESTCONF support.
    \enddifferences

    \sa QRestconfClient
*/

/*!
    \fn QRestconfRequest::QRestconfRequest()

    Constructs a request for the whole datastore.
*/

/*!
    \fn QRestconfRequest::QRestconfRequest(const QString &path)

    Constructs a request for the data resource at \a path.
*/

/*!
    Returns the path segment of the entry with the key values \a keys in \a list, such as \c{interface=ge-0%2F0%2F1}.
    The keys go in the order of the list's \c key statement and are percent-encoded. For an entry of a leaf-list,
    \a keys is its value.
*/
QString QRestconfRequest::listEntry(const QString &list, const QStringList &keys) {
    QStringList encoded;
    for (const QString &key : keys)
        encoded.append(QString::fromLatin1(QUrl::toPercentEncoding(key)));
    return list + QLatin1Char('=') + encoded.join(QLatin1Char(','));
}

/*!
    \fn QString QRestconfRequest::path() const

    Returns the path of the data resource.

    \sa setPath()
*/

/*!
    \fn void QRestconfRequest::setPath(const QString &path)

    Sets the path of the data resource to \a path. A slash at its start makes no difference.

    \sa path(), listEntry()
*/

/*!
    \fn QString QRestconfRequest::datastore() const

    Returns the datastore that the resource is in; empty, the default, for the unified one.

    \sa setDatastore()
*/

/*!
    \fn void QRestconfRequest::setDatastore(const QString &datastore)

    Makes the request use \a datastore, an identity such as \c ietf-datastores:operational or
    \c ietf-datastores:running, instead of the datastore that joins configuration and state. Servers with the network
    management datastore architecture have it (RFC 8527).

    \sa datastore()
*/

/*!
    \fn QtRestconf::Content QRestconfRequest::content() const

    Returns which data a GET request returns. The default is QtRestconf::Content::All.

    \sa setContent()
*/

/*!
    \fn void QRestconfRequest::setContent(QtRestconf::Content content)

    Sets which data a GET request returns to \a content: configuration, state or both.

    \sa content()
*/

/*!
    \fn int QRestconfRequest::depth() const

    Returns how many levels of nodes a GET request returns, or 0, the default, for all.

    \sa setDepth()
*/

/*!
    Sets how many levels of nodes a GET request returns to \a depth, from 1, the resource alone, to 65535; 0 means
    all levels. Values outside that range are brought into it.

    \sa depth()
*/
void QRestconfRequest::setDepth(int depth) { m_depth = qBound(0, depth, 65535); }

/*!
    \fn QString QRestconfRequest::fields() const

    Returns the nodes to which a GET request is limited; empty, the default, for all.

    \sa setFields()
*/

/*!
    \fn void QRestconfRequest::setFields(const QString &fields)

    Limits a GET request to the nodes in \a fields, an expression of RFC 8040, section 4.8.3: paths separated by
    semicolons, with the children of a node in parentheses, such as \c{name;statistics(in-octets;out-octets)}.

    \sa fields()
*/

/*!
    \fn QtRestconf::WithDefaults QRestconfRequest::withDefaults() const

    Returns how a GET request reports default values.

    \sa setWithDefaults()
*/

/*!
    \fn void QRestconfRequest::setWithDefaults(QtRestconf::WithDefaults mode)

    Sets how a GET request reports leaves that have their default value to \a mode.

    \sa withDefaults()
*/

/*!
    \fn QtRestconf::Insert QRestconfRequest::insert() const

    Returns where POST and PUT requests put a new entry of a list ordered by the user.

    \sa setInsert(), insertPoint()
*/

/*!
    \fn QString QRestconfRequest::insertPoint() const

    Returns the path of the entry that a new entry goes before or after.

    \sa setInsert(), insert()
*/

/*!
    Makes POST and PUT requests put a new entry of a list ordered by the user at \a insert. For
    QtRestconf::Insert::Before and QtRestconf::Insert::After, \a point is the path of the entry it goes next to, in
    the form that setPath() takes.

    \sa insert(), insertPoint()
*/
void QRestconfRequest::setInsert(QtRestconf::Insert insert, const QString &point) {
    m_insert = insert;
    m_insertPoint = point;
}

/*!
    \fn QByteArray QRestconfRequest::ifMatch() const

    Returns the entity tag that the resource must have.

    \sa setIfMatch()
*/

/*!
    \fn void QRestconfRequest::setIfMatch(const QByteArray &entityTag)

    Makes the server carry out the request only if the resource still has the tag \a entityTag, which
    QRestconfReply::entityTag() returned with its quotes. If another client has changed the resource since, the
    request fails with the status 412.

    \sa ifMatch()
*/

/*!
    \fn QByteArray QRestconfRequest::ifNoneMatch() const

    Returns the entity tag that the resource must not have.

    \sa setIfNoneMatch()
*/

/*!
    \fn void QRestconfRequest::setIfNoneMatch(const QByteArray &entityTag)

    Makes the server carry out the request only if the resource does not have the tag \a entityTag. A GET request
    for a resource that has not changed then succeeds with the status 304 and no data. With \c * as the tag, a PUT
    request creates the resource but does not replace it.

    \sa ifNoneMatch()
*/

/*!
    \class QRestconfError
    \inmodule NtRestconf
    \since 6.6
    \brief The QRestconfError class is one error that a RESTCONF server reports.

    A server that refuses a request says why in a list of errors (RFC 8040, section 7.1), which
    QRestconfReply::errors() returns.

    \differences
    This class is part of Nt only; Qt has no RESTCONF support.
    \enddifferences

    \sa QRestconfReply::errors()
*/

/*!
    \fn QRestconfError::QRestconfError()

    Constructs an error with no content.
*/

/*!
    Constructs an error from \a error, an entry of the \c error list of \c ietf-restconf:errors.
*/
QRestconfError::QRestconfError(const QJsonObject &error)
    : m_type(error.value(QLatin1String("error-type")).toString()),
      m_tag(error.value(QLatin1String("error-tag")).toString()),
      m_appTag(error.value(QLatin1String("error-app-tag")).toString()),
      m_path(error.value(QLatin1String("error-path")).toString()),
      m_message(error.value(QLatin1String("error-message")).toString()),
      m_info(error.value(QLatin1String("error-info")).toObject()) {}

/*!
    \fn QString QRestconfError::type() const

    Returns the layer where the error occurred: \c transport, \c rpc, \c protocol or \c application.
*/

/*!
    \fn QString QRestconfError::tag() const

    Returns what kind of error it is, such as \c invalid-value, \c data-exists or \c access-denied.
*/

/*!
    \fn QString QRestconfError::appTag() const

    Returns the error tag that the application or the YANG module defines, if there is one.
*/

/*!
    \fn QString QRestconfError::path() const

    Returns the YANG instance identifier of the node at fault, if the server names one.
*/

/*!
    \fn QString QRestconfError::message() const

    Returns the message for people, if there is one.
*/

/*!
    \fn QJsonObject QRestconfError::info() const

    Returns further data about the error, if there is any.
*/
