// MIT License - see LICENSE
#pragma once

#include <QtCore/qtmetamacros.h>

/*!
    \namespace QtRestconf
    \inmodule NtRestconf
    \since 6.6
    \brief The QtRestconf namespace holds the enums of Nt Restconf.

    \differences
    This namespace is part of Nt only; Qt has no RESTCONF support.
    \enddifferences

    \sa QRestconfClient, QRestconfRequest
*/
namespace QtRestconf {
Q_NAMESPACE

/*!
    \enum QtRestconf::Error

    This enum says why a request or an event stream failed.

    \value NoError It did not fail.
    \value TransportError There is no complete answer: the connection, TLS or a redirect failed, or the time ran out.
           QRestconfReply::networkError() says which.
    \value ServerError The server refused the request. The status code and QRestconfReply::errors() say why.
    \value InvalidResponseError The server answered with something that RESTCONF does not allow, or that does not fit
           the schema.
    \value OperationCanceledError The request was aborted.
    \value InvalidRequestError The request was not sent, since its data cannot be converted to XML: it does not fit
           the schema, or there is none.
*/
enum class Error {
    NoError,
    TransportError,
    ServerError,
    InvalidResponseError,
    OperationCanceledError,
    InvalidRequestError
};
Q_ENUM_NS(Error)

/*!
    \enum QtRestconf::Encoding

    This enum names the forms in which data travels.

    \value Json JSON (RFC 7951). This is the default.
    \value Xml XML.

    \sa QRestconfClient::setEncoding()
*/
enum class Encoding { Json, Xml };
Q_ENUM_NS(Encoding)

/*!
    \enum QtRestconf::Content

    This enum selects which data a GET request returns (the \c content query parameter).

    \value All Configuration and state. This is the default.
    \value Config Configuration only.
    \value NonConfig State only.
*/
enum class Content { All, Config, NonConfig };
Q_ENUM_NS(Content)

/*!
    \enum QtRestconf::WithDefaults

    This enum selects how a GET request reports leaves that have their default value (the \c with-defaults query
    parameter, RFC 6243). A server that does not support the mode refuses the request.

    \value ServerDefault As the server likes; the parameter is not sent. This is the default.
    \value ReportAll All leaves are reported.
    \value Trim Leaves with their default value are left out.
    \value Explicit Leaves that a client set are reported, even to their default value.
    \value ReportAllTagged All leaves are reported, and those with their default value are marked.
*/
enum class WithDefaults { ServerDefault, ReportAll, Trim, Explicit, ReportAllTagged };
Q_ENUM_NS(WithDefaults)

/*!
    \enum QtRestconf::Insert

    This enum says where POST and PUT requests put a new entry of a list that is ordered by the user (the
    \c insert query parameter).

    \value Last At the end. This is the default.
    \value First At the start.
    \value Before Before the entry named by QRestconfRequest::insertPoint().
    \value After After the entry named by QRestconfRequest::insertPoint().
*/
enum class Insert { Last, First, Before, After };
Q_ENUM_NS(Insert)

} // namespace QtRestconf
