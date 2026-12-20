// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qmap.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>

namespace QtOAuthPrivate {

// The parameters as application/x-www-form-urlencoded text: name=value&..., both percent-encoded.
QByteArray encodeParameters(const QMultiMap<QString, QVariant> &parameters);
// `url` with `parameters` added to its query.
QUrl withParameters(const QUrl &url, const QMultiMap<QString, QVariant> &parameters);
// The values of form-encoded text, such as a query; a name that repeats keeps its last value.
QVariantMap decodeParameters(const QByteArray &text);
// The values of an answer of a token endpoint: JSON, or form-encoded text.
QVariantMap parseAnswer(const QByteArray &body, const QByteArray &contentType);

} // namespace QtOAuthPrivate
