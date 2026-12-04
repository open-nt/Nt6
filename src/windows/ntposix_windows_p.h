// MIT License - see LICENSE
#pragma once

// The POSIX functions and types that Nt Core uses and that Windows (MinGW-w64) lacks or does differently. A source
// file includes this after every other header, because `stat` is renamed below.
//
// The functions of the C runtime that take narrow paths (open(), unlink(), opendir(), ...) are used as they are:
// the application manifest (cmake/windows/nt.manifest) makes UTF-8 their encoding. What is declared here works on
// the wide Win32 API, so it takes UTF-8 with or without the manifest.

#include <cstddef>
#include <cstdint>
#include <ctime>

#include <dirent.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <limits.h>
#include <process.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#undef stat
#undef fstat

// stat() with what the one of the C runtime has not: the identity of the file (st_dev, st_ino), links, and times
// finer than a second. As in POSIX the structure and the function have the same name.
struct nt_stat {
    std::uint64_t st_dev = 0;
    std::uint64_t st_ino = 0;
    unsigned st_mode = 0;
    unsigned st_uid = 0;
    unsigned st_gid = 0;
    long long st_size = 0;
    struct timespec st_atim = {};
    struct timespec st_mtim = {};
    struct timespec st_ctim = {};
};
// The function hides the constructor of the structure, as stat() does elsewhere; that is what is wanted.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
int nt_stat(const char *path, struct nt_stat *st);
#pragma GCC diagnostic pop
int lstat(const char *path, struct nt_stat *st);
int fstat(int fd, struct nt_stat *st);
#define stat nt_stat

#ifndef S_IFLNK
#define S_IFLNK 0xA000
#endif
#ifndef S_ISLNK
#define S_ISLNK(m) (((m) & S_IFMT) == S_IFLNK)
#endif
#ifndef S_IRGRP
#define S_IRGRP 0040
#define S_IWGRP 0020
#define S_IXGRP 0010
#define S_IROTH 0004
#define S_IWOTH 0002
#define S_IXOTH 0001
#endif
#ifndef S_IRUSR
#define S_IRUSR 0400
#define S_IWUSR 0200
#define S_IXUSR 0100
#endif

// Every descriptor that Nt opens is binary (the C runtime defaults to text) and is not inherited.
#ifndef O_CLOEXEC
#define O_CLOEXEC (_O_BINARY | _O_NOINHERIT)
#endif

#ifndef R_OK
#define R_OK 4
#define W_OK 2
#define F_OK 0
#endif
// access() of the C runtime fails for the execute bit: Windows has none, so it is left out of the test.
#ifndef X_OK
#define X_OK 0
#endif

#ifndef HOST_NAME_MAX
#define HOST_NAME_MAX 255
#endif

int mkdir(const char *path, int mode);
int symlink(const char *target, const char *linkPath);
int link(const char *existing, const char *newName);
// The target of a symbolic link, resolved to an absolute path; fails with EINVAL for anything else.
ssize_t readlink(const char *path, char *buffer, std::size_t size);
// The absolute path of an existing file, with `/` separators, links resolved. `resolved` has PATH_MAX bytes.
char *realpath(const char *path, char *resolved);
// rename() that replaces an existing destination, as POSIX does.
int nt_replace(const char *from, const char *to);
int fsync(int fd);
int fchmod(int fd, int mode);
int gethostname(char *name, std::size_t size);
int mkostemps(char *pattern, int suffixLength, int flags);
int mkostemp(char *pattern, int flags);
char *mkdtemp(char *pattern);
struct tm *localtime_r(const time_t *time, struct tm *result);
// How far local time is ahead of UTC at `time`, in seconds; what tm_gmtoff holds elsewhere.
long nt_gmtoff(const time_t *time);

#ifndef UTIME_OMIT
#define UTIME_OMIT ((1L << 30) - 2L)
#endif
#ifndef AT_FDCWD
#define AT_FDCWD (-100)
#endif
int futimens(int fd, const struct timespec times[2]);
int utimensat(int directory, const char *path, const struct timespec times[2], int flags);

#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_FAILED (reinterpret_cast<void *>(-1))
#define _SC_PAGESIZE 30
long sysconf(int name); // _SC_PAGESIZE only: the granularity that the offset of mmap() is a multiple of
void *mmap(void *address, std::size_t length, int protection, int flags, int fd, long long offset);
int munmap(void *address, std::size_t length);

struct utsname {
    char sysname[65];
    char nodename[256];
    char release[65];
    char version[65];
    char machine[65];
};
int uname(struct utsname *name);
