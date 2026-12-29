// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtRestconf/qrestconferror.h>

// What RESTCONF (RFC 8040) puts in HTTP messages, apart from the messages themselves.
namespace QtRestconfPrivate {

// The errors of an ietf-restconf:errors body (7.1) or of the status of a YANG Patch (RFC 8072), in JSON or XML; empty if
// `body` is something else.
QList<QRestconfError> parseErrors(const QByteArray &body);

// The path without its last segment.
QString parentPath(const QString &path);

// The href of the "restconf" link in the host metadata `xrd` (3.1); null if it has none.
QString restconfLink(const QByteArray &xrd);

// Splits a text/event-stream (server-sent events) into the data of its events.
class EventParser {
public:
    static constexpr qsizetype MaximumEventSize = 16 * 1024 * 1024;

    // Takes the next bytes and returns the data of the events that they complete.
    QList<QByteArray> feed(const QByteArray &bytes);
    // An event was larger than MaximumEventSize; feed() returns nothing more.
    bool overflowed() const { return m_overflowed; }

private:
    void endLine(QList<QByteArray> *events);

    QByteArray m_line;
    QByteArray m_data;
    bool m_hasData = false;
    bool m_skipLineFeed = false; // the last byte was a carriage return, which ended a line
    bool m_overflowed = false;
};

} // namespace QtRestconfPrivate
