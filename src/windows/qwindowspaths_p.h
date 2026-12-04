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

} // namespace QtPrivate
