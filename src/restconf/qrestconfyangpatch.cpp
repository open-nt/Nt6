// MIT License - see LICENSE
#include "qrestconfprotocol_p.h"

#include <QtRestconf/qrestconfyangpatch.h>

#include <QtCore/qjsonarray.h>
#include <QtYang/qyangcontext.h>

/*!
    \class QRestconfYangPatch
    \inmodule NtRestconf
    \since 6.6
    \brief The QRestconfYangPatch class is a list of edits that a server carries out all together or not at all.

    A YANG Patch (RFC 8072) changes several resources in one request, and can delete and move nodes, which the plain
    QRestconfClient::patch() of data cannot. The server carries out the edits in order; if one fails, nothing changes:

    \code
    QRestconfYangPatch patch;
    patch.remove("/interface=eth1");
    patch.merge("/interface=eth0", {{"ietf-interfaces:interface", QJsonArray{
        QJsonObject{{"name", "eth0"}, {"enabled", true}}}}});
    client->patch(QRestconfRequest("ietf-interfaces:interfaces"), patch);
    \endcode

    The target of an edit is a path relative to the resource of the request; \c / is the resource itself. Keys are
    percent-encoded as in QRestconfRequest. A value is an object whose one member is the target. Servers that have it
    list the capability \c urn:ietf:params:restconf:capability:yang-patch:1.0.

    \differences
    This class is part of Nt only; Qt has no RESTCONF support.
    \enddifferences

    \sa QRestconfClient::patch()
*/

/*!
    \fn QRestconfYangPatch::QRestconfYangPatch(const QString &patchId)

    Constructs a patch without edits. \a patchId is a name for it, which the server repeats in its answer and its log.
*/

/*!
    \fn QString QRestconfYangPatch::patchId() const

    Returns the name of the patch.
*/

/*!
    \fn QString QRestconfYangPatch::comment() const

    Returns the comment on the patch.

    \sa setComment()
*/

/*!
    \fn void QRestconfYangPatch::setComment(const QString &comment)

    Sets the comment on the patch, for people, to \a comment.

    \sa comment()
*/

/*!
    \fn bool QRestconfYangPatch::isEmpty() const

    Returns \c true if the patch has no edits; otherwise returns \c false.
*/

void QRestconfYangPatch::add(const char *operation, const QString &target, const QJsonObject &value) {
    Edit edit;
    edit.operation = QString::fromLatin1(operation);
    edit.target = target.startsWith(QLatin1Char('/')) ? target : QLatin1Char('/') + target;
    edit.value = value;
    m_edits.append(edit);
}

void QRestconfYangPatch::place(QtRestconf::Insert where, const QString &point) {
    Edit &edit = m_edits.last();
    edit.where = where == QtRestconf::Insert::First    ? QStringLiteral("first")
                 : where == QtRestconf::Insert::Before ? QStringLiteral("before")
                 : where == QtRestconf::Insert::After  ? QStringLiteral("after")
                                                       : QStringLiteral("last");
    if (where == QtRestconf::Insert::Before || where == QtRestconf::Insert::After)
        edit.point = point.startsWith(QLatin1Char('/')) ? point : QLatin1Char('/') + point;
}

/*!
    Adds an edit that creates \a target with \a value, and fails if it exists.
*/
void QRestconfYangPatch::create(const QString &target, const QJsonObject &value) { add("create", target, value); }

/*!
    Adds an edit that merges \a value into \a target, which is created if it does not exist.
*/
void QRestconfYangPatch::merge(const QString &target, const QJsonObject &value) { add("merge", target, value); }

/*!
    Adds an edit that creates \a target or replaces it with \a value.
*/
void QRestconfYangPatch::replace(const QString &target, const QJsonObject &value) { add("replace", target, value); }

/*!
    Adds an edit that deletes \a target, and fails if it does not exist.

    \sa remove()
*/
void QRestconfYangPatch::deleteResource(const QString &target) { add("delete", target, QJsonObject()); }

/*!
    Adds an edit that deletes \a target if it exists.

    \sa deleteResource()
*/
void QRestconfYangPatch::remove(const QString &target) { add("remove", target, QJsonObject()); }

/*!
    Adds an edit that creates \a target, an entry of a list ordered by the user, with \a value. It goes to \a where,
    next to the entry \a point if that is QtRestconf::Insert::Before or QtRestconf::Insert::After.

    \sa move()
*/
void QRestconfYangPatch::insert(const QString &target, const QJsonObject &value, QtRestconf::Insert where,
                                const QString &point) {
    add("insert", target, value);
    place(where, point);
}

/*!
    Adds an edit that moves \a target, an entry of a list ordered by the user, to \a where, next to the entry \a point
    if that is QtRestconf::Insert::Before or QtRestconf::Insert::After.

    \sa insert()
*/
void QRestconfYangPatch::move(const QString &target, QtRestconf::Insert where, const QString &point) {
    add("move", target, QJsonObject());
    place(where, point);
}

/*!
    Returns the body of the request in JSON.

    \sa toXml()
*/
QJsonObject QRestconfYangPatch::toJson() const {
    QJsonArray edits;
    for (const Edit &edit : m_edits) {
        QJsonObject object{{QLatin1String("edit-id"), QStringLiteral("edit%1").arg(edits.size() + 1)},
                           {QLatin1String("operation"), edit.operation},
                           {QLatin1String("target"), edit.target}};
        if (!edit.where.isEmpty())
            object.insert(QLatin1String("where"), edit.where);
        if (!edit.point.isEmpty())
            object.insert(QLatin1String("point"), edit.point);
        if (!edit.value.isEmpty())
            object.insert(QLatin1String("value"), edit.value);
        edits.append(object);
    }
    QJsonObject patch{{QLatin1String("patch-id"), m_id}, {QLatin1String("edit"), edits}};
    if (!m_comment.isEmpty())
        patch.insert(QLatin1String("comment"), m_comment);
    return QJsonObject{{QLatin1String("ietf-yang-patch:yang-patch"), patch}};
}

/*!
    Returns the body of the request in XML, for a request to the resource at \a path. The values are converted with
    \a schema. Returns a null byte array and stores why in \a errorString, if it is not null, when one does not fit it.

    \sa toJson()
*/
QByteArray QRestconfYangPatch::toXml(const QYangContext &schema, const QString &path, QString *errorString) const {
    const auto element = [](const char *name, const QString &text) {
        return text.isEmpty() ? QByteArray()
                              : '<' + QByteArray(name) + '>' + text.toHtmlEscaped().toUtf8() + "</" + name + '>';
    };
    QByteArray xml = "<yang-patch xmlns=\"urn:ietf:params:xml:ns:yang:ietf-yang-patch\">" + element("patch-id", m_id) +
                     element("comment", m_comment);
    int number = 0;
    for (const Edit &edit : m_edits) {
        xml += "<edit>" + element("edit-id", QStringLiteral("edit%1").arg(++number)) +
               element("operation", edit.operation) + element("target", edit.target) + element("point", edit.point) +
               element("where", edit.where);
        if (!edit.value.isEmpty()) {
            QString reason;
            const QString whole = edit.target == QLatin1String("/") ? path : path + edit.target;
            const QByteArray value = schema.toXml(edit.value, QtRestconfPrivate::parentPath(whole), &reason);
            if (!reason.isEmpty()) {
                if (errorString)
                    *errorString = reason;
                return QByteArray();
            }
            xml += "<value>" + value + "</value>";
        }
        xml += "</edit>";
    }
    if (errorString)
        errorString->clear();
    return xml + "</yang-patch>";
}
