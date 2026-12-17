// MIT License - see LICENSE
#pragma once

// What the C library of macOS names differently from Linux, for the sources of Nt that are written against POSIX and
// Linux. CMake includes this header before every source of the libraries that need it (see the NT_MACOS part of
// CMakeLists.txt), so that the sources keep no #ifdef for it.

// The times of struct stat are st_atimespec and the others on macOS; POSIX 2008 names them st_atim.
#define st_atim st_atimespec
#define st_mtim st_mtimespec
#define st_ctim st_ctimespec

// macOS names the limit of a host name only in <sys/param.h> (MAXHOSTNAMELEN).
#ifndef HOST_NAME_MAX
#define HOST_NAME_MAX 255
#endif
