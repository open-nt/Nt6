// MIT License - see LICENSE
#pragma once

// What Nt Core asks Windows about processes, and for random bytes. Declared without <windows.h>, so that the sources
// that use it stay free of its macros.

#include <QtCore/qstring.h>

#include <cstddef>

namespace QtPrivate {

// The path of the executable of this process, with `/` separators; empty if Windows does not say.
QString executablePath();
// The same for the process `pid`; empty if it cannot be asked.
QString processPath(qint64 pid);
bool processExists(qint64 pid);
// Fills `out` with `size` (at most 2^31) bytes of the system's random number generator.
bool windowsRandom(void *out, std::size_t size);

// The folders of the user that Windows knows, which the user may have moved.
enum class KnownFolder { Desktop, Documents, Music, Videos, Pictures, Downloads, Public, Templates };
// The path of `folder` with `/` separators; empty if Windows does not say.
QString knownFolder(KnownFolder folder);
// Moves the file or directory at the absolute `path` to the Recycle Bin, without asking the user.
bool moveToRecycleBin(const QString &path);

// LoadLibrary(), GetProcAddress() and FreeLibrary(). `*error` gets the message of Windows when loading fails.
void *loadLibrary(const QString &path, QString *error);
void *librarySymbol(void *library, const char *symbol);
bool freeLibrary(void *library);

} // namespace QtPrivate
