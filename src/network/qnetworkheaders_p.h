// MIT License - see LICENSE
#pragma once

// Helpers that the classes of Nt Network share for HTTP headers and dates. They are defined in
// qnetworkaccessmanager.cpp.

#include <QtCore/qbytearray.h>
#include <QtCore/qdatetime.h>
#include <QtCore/qlist.h>
#include <QtCore/qvariant.h>
#include <QtNetwork/qnetworkrequest.h>

#include <utility>

namespace QtPrivate {

// The name of a known header as HTTP writes it, such as "Content-Type".
QByteArray networkHeaderName(QNetworkRequest::KnownHeaders header);
// The bytes of a known header for a value of the type that QNetworkRequest::header() returns.
QByteArray networkHeaderBytes(QNetworkRequest::KnownHeaders header, const QVariant &value);
// The value of a known header, typed as QNetworkRequest::header() types it.
QVariant networkHeaderValue(QNetworkRequest::KnownHeaders header, const QByteArray &raw);
// An HTTP date (IMF-fixdate), and the parser for the three forms that RFC 9110 accepts.
QByteArray networkHttpDate(const QDateTime &dateTime);
QDateTime networkParseHttpDate(const QByteArray &text);
// Case-insensitive comparison of header names.
bool networkSameHeaderName(const QByteArray &a, const QByteArray &b);

} // namespace QtPrivate
