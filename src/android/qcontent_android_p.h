// MIT License - see LICENSE
#pragma once

#include <QtCore/qiodevice.h>
#include <QtCore/qstring.h>

namespace QtAndroidPrivate {

// Whether `path` is a content: URI, such as the document picker answers with.
inline bool isContentUri(const QString &path) { return path.startsWith(QLatin1String("content:")); }

// Opens the content: URI `uri` through the ContentResolver of the application, for reading and writing as `mode` says.
// Returns a descriptor that the caller owns, or -1 with the reason in `error`.
int openContentUri(const QString &uri, QIODevice::OpenMode mode, QString *error);

} // namespace QtAndroidPrivate
