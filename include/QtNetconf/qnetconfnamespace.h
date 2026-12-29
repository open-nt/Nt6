// MIT License - see LICENSE
#pragma once

#include <QtCore/qtmetamacros.h>

/*!
    \namespace QtNetconf
    \inmodule NtNetconf
    \since 6.6
    \brief The QtNetconf namespace holds the enums of Nt Netconf.

    \differences
    This namespace is part of Nt only; Qt has no NETCONF support.
    \enddifferences

    \sa QNetconfClient
*/
namespace QtNetconf {
Q_NAMESPACE

/*!
    \enum QtNetconf::State

    This enum holds the states of a session.

    \value Unconnected There is no session.
    \value Connecting The connection is being made, or the server's greeting has not arrived.
    \value Connected Requests can be sent.
    \value Closing The end of the session was asked for.
*/
enum class State { Unconnected, Connecting, Connected, Closing };
Q_ENUM_NS(State)

/*!
    \enum QtNetconf::Error

    This enum says why a session or a request failed.

    \value NoError It did not fail.
    \value ConnectionError The connection could not be made, the login failed, or the connection was lost.
    \value TimeoutError The server did not answer in time.
    \value ProtocolError The server sent something that NETCONF does not allow.
    \value RequestError The request was not sent: there is no session, or its XML is not well formed.
    \value ServerError The server refused the request. QNetconfReply::errors() says why.
    \value OperationCanceledError The request was abandoned with QNetconfReply::abort().
*/
enum class Error {
    NoError,
    ConnectionError,
    TimeoutError,
    ProtocolError,
    RequestError,
    ServerError,
    OperationCanceledError
};
Q_ENUM_NS(Error)

/*!
    \enum QtNetconf::Datastore

    This enum names the configurations that a device can hold.

    \value Running The configuration that is in use.
    \value Candidate A configuration being prepared, which QNetconfClient::commit() puts to use. Servers with the
           capability \c :candidate have it.
    \value Startup The configuration for the next start. Servers with the capability \c :startup have it.
*/
enum class Datastore { Running, Candidate, Startup };
Q_ENUM_NS(Datastore)

/*!
    \enum QtNetconf::DefaultOperation

    This enum says what QNetconfClient::editConfig() does with nodes that have no \c operation attribute.

    \value Merge They are merged into the configuration.
    \value Replace They replace the whole configuration.
    \value None They only lead to nodes that have an operation.
*/
enum class DefaultOperation { Merge, Replace, None };
Q_ENUM_NS(DefaultOperation)

/*!
    \enum QtNetconf::ErrorOption

    This enum says what QNetconfClient::editConfig() does when a part of the edit fails.

    \value StopOnError It stops at the first error. What was changed stays.
    \value ContinueOnError It goes on with the rest.
    \value RollbackOnError It undoes everything. Servers with the capability \c :rollback-on-error can do it.
*/
enum class ErrorOption { StopOnError, ContinueOnError, RollbackOnError };
Q_ENUM_NS(ErrorOption)

} // namespace QtNetconf
