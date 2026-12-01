// MIT License - see LICENSE
#include <windows.h>

#include <bcrypt.h>
#include <winioctl.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>

#include "ntposix_windows_p.h"

namespace {

std::wstring wide(const char *utf8) {
    const int n = ::MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    if (n <= 0)
        return std::wstring();
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out.data(), n);
    out.resize(static_cast<std::size_t>(n) - 1);
    return out;
}

std::string narrow(const wchar_t *text) {
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0)
        return std::string();
    std::string out(static_cast<std::size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), n, nullptr, nullptr);
    out.resize(static_cast<std::size_t>(n) - 1);
    return out;
}

// Sets errno from the last error of Win32 and returns -1.
int failed() {
    switch (::GetLastError()) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_INVALID_NAME:
    case ERROR_BAD_NETPATH:
        errno = ENOENT;
        break;
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
    case ERROR_PRIVILEGE_NOT_HELD:
        errno = EACCES;
        break;
    case ERROR_ALREADY_EXISTS:
    case ERROR_FILE_EXISTS:
        errno = EEXIST;
        break;
    case ERROR_NOT_SAME_DEVICE:
        errno = EXDEV;
        break;
    case ERROR_DISK_FULL:
        errno = ENOSPC;
        break;
    case ERROR_WRITE_PROTECT:
        errno = EROFS;
        break;
    case ERROR_DIR_NOT_EMPTY:
        errno = ENOTEMPTY;
        break;
    default:
        errno = EIO;
        break;
    }
    return -1;
}

class Handle {
public:
    explicit Handle(HANDLE h) : m_handle(h) {}
    ~Handle() {
        if (valid())
            ::CloseHandle(m_handle);
    }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    bool valid() const { return m_handle != nullptr && m_handle != INVALID_HANDLE_VALUE; }
    HANDLE get() const { return m_handle; }

private:
    HANDLE m_handle;
};

// A handle that reads or writes the attributes of a file or directory. It follows links unless `flags` has
// FILE_FLAG_OPEN_REPARSE_POINT.
HANDLE openAttributes(const wchar_t *path, DWORD access, DWORD flags = 0) {
    return ::CreateFileW(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                         FILE_FLAG_BACKUP_SEMANTICS | flags, nullptr);
}

// Seconds and nanoseconds since 1970 from the 100 ns ticks since 1601 of a FILETIME, and back.
constexpr long long kEpochTicks = 116444736000000000LL;
constexpr long long kTicksPerSecond = 10000000LL;

struct timespec toTimespec(const FILETIME &t) {
    const long long ticks =
        static_cast<long long>((static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime) -
        kEpochTicks;
    long long seconds = ticks / kTicksPerSecond;
    long long rest = ticks % kTicksPerSecond;
    if (rest < 0) {
        rest += kTicksPerSecond;
        --seconds;
    }
    struct timespec out = {};
    out.tv_sec = static_cast<time_t>(seconds);
    out.tv_nsec = static_cast<long>(rest * 100);
    return out;
}

FILETIME toFileTime(const struct timespec &t) {
    const auto ticks = static_cast<unsigned long long>(static_cast<long long>(t.tv_sec) * kTicksPerSecond +
                                                       t.tv_nsec / 100 + kEpochTicks);
    FILETIME out;
    out.dwLowDateTime = static_cast<DWORD>(ticks & 0xFFFFFFFFu);
    out.dwHighDateTime = static_cast<DWORD>(ticks >> 32);
    return out;
}

bool isSymlink(const wchar_t *path) {
    const DWORD attributes = ::GetFileAttributesW(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
    WIN32_FIND_DATAW data;
    const HANDLE find = ::FindFirstFileW(path, &data);
    if (find == INVALID_HANDLE_VALUE)
        return false;
    ::FindClose(find);
    return data.dwReserved0 == IO_REPARSE_TAG_SYMLINK || data.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT;
}

int statHandle(HANDLE h, struct stat *st) {
    *st = {};
    const DWORD type = ::GetFileType(h);
    if (type != FILE_TYPE_DISK) {
        st->st_mode = (type == FILE_TYPE_PIPE ? 0x1000u : static_cast<unsigned>(S_IFCHR)) | 0666u;
        return 0;
    }
    BY_HANDLE_FILE_INFORMATION info;
    if (!::GetFileInformationByHandle(h, &info))
        return failed();
    const bool dir = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    unsigned mode = dir ? static_cast<unsigned>(S_IFDIR) | 0777u : static_cast<unsigned>(S_IFREG) | 0666u;
    // The read-only attribute of a directory does not stop files from being made in it.
    if (!dir && (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY))
        mode &= ~0222u;
    st->st_mode = mode;
    st->st_dev = info.dwVolumeSerialNumber;
    st->st_ino = (static_cast<std::uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
    st->st_size = static_cast<long long>((static_cast<unsigned long long>(info.nFileSizeHigh) << 32) |
                                         info.nFileSizeLow);
    st->st_atim = toTimespec(info.ftLastAccessTime);
    st->st_mtim = toTimespec(info.ftLastWriteTime);
    st->st_ctim = st->st_mtim;
    return 0;
}

std::wstring finalPath(HANDLE h) {
    std::wstring buffer(32768, L'\0');
    const DWORD n = ::GetFinalPathNameByHandleW(h, buffer.data(), static_cast<DWORD>(buffer.size()), 0);
    if (n == 0 || n >= buffer.size())
        return std::wstring();
    buffer.resize(n);
    if (buffer.rfind(L"\\\\?\\UNC\\", 0) == 0)
        buffer = L"\\\\" + buffer.substr(8);
    else if (buffer.rfind(L"\\\\?\\", 0) == 0)
        buffer.erase(0, 4);
    for (wchar_t &c : buffer)
        if (c == L'\\')
            c = L'/';
    return buffer;
}

// Replaces the XXXXXX before the last `suffixLength` characters with random ones and calls `create` until it makes a
// name that is free.
template <typename Create>
int createUnique(char *pattern, int suffixLength, Create create) {
    const std::size_t length = std::strlen(pattern);
    const auto suffix = static_cast<std::size_t>(suffixLength < 0 ? 0 : suffixLength);
    if (length < suffix + 6 || std::memcmp(pattern + length - suffix - 6, "XXXXXX", 6) != 0) {
        errno = EINVAL;
        return -1;
    }
    char *x = pattern + length - suffix - 6;
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    for (int attempt = 0; attempt < 100; ++attempt) {
        unsigned char random[6];
        if (::BCryptGenRandom(nullptr, random, sizeof random, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
            errno = EIO;
            return -1;
        }
        // Capitals and digits only: file names are not case sensitive.
        for (int i = 0; i < 6; ++i)
            x[i] = alphabet[random[i] % 36];
        const int result = create(pattern);
        if (result >= 0 || errno != EEXIST)
            return result;
    }
    return -1;
}

} // namespace

int nt_stat(const char *path, struct stat *st) {
    const Handle h(openAttributes(wide(path).c_str(), FILE_READ_ATTRIBUTES));
    return h.valid() ? statHandle(h.get(), st) : failed();
}

int lstat(const char *path, struct stat *st) {
    const std::wstring name = wide(path);
    if (!isSymlink(name.c_str()))
        return nt_stat(path, st);
    const Handle h(openAttributes(name.c_str(), FILE_READ_ATTRIBUTES, FILE_FLAG_OPEN_REPARSE_POINT));
    if (!h.valid() || statHandle(h.get(), st) != 0)
        return failed();
    st->st_mode = static_cast<unsigned>(S_IFLNK) | 0777u;
    return 0;
}

int fstat(int fd, struct stat *st) {
    const auto h = reinterpret_cast<HANDLE>(::_get_osfhandle(fd));
    if (h == INVALID_HANDLE_VALUE) {
        errno = EBADF;
        return -1;
    }
    return statHandle(h, st);
}

int mkdir(const char *path, int) { return ::_wmkdir(wide(path).c_str()); }

int symlink(const char *target, const char *linkPath) {
    std::wstring to = wide(target);
    for (wchar_t &c : to)
        if (c == L'/')
            c = L'\\';
    const std::wstring from = wide(linkPath);
    // A link to a directory has to say so. A relative target is relative to the directory of the link.
    const std::size_t slash = from.find_last_of(L"/\\");
    const bool absolute = to.size() > 1 && (to[1] == L':' || to[0] == L'\\');
    const std::wstring seen = absolute || slash == std::wstring::npos ? to : from.substr(0, slash + 1) + to;
    const DWORD attributes = ::GetFileAttributesW(seen.c_str());
    DWORD flags = 0x2; // SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE: works in developer mode
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY))
        flags |= SYMBOLIC_LINK_FLAG_DIRECTORY;
    return ::CreateSymbolicLinkW(from.c_str(), to.c_str(), flags) ? 0 : failed();
}

int link(const char *existing, const char *newName) {
    return ::CreateHardLinkW(wide(newName).c_str(), wide(existing).c_str(), nullptr) ? 0 : failed();
}

ssize_t readlink(const char *path, char *buffer, std::size_t size) {
    const std::wstring name = wide(path);
    if (!isSymlink(name.c_str())) {
        errno = EINVAL;
        return -1;
    }
    const Handle h(openAttributes(name.c_str(), FILE_READ_ATTRIBUTES));
    if (!h.valid())
        return failed();
    const std::string target = narrow(finalPath(h.get()).c_str());
    const std::size_t n = target.size() < size ? target.size() : size;
    std::memcpy(buffer, target.data(), n);
    return static_cast<ssize_t>(n);
}

char *realpath(const char *path, char *resolved) {
    const Handle h(openAttributes(wide(path).c_str(), FILE_READ_ATTRIBUTES));
    if (!h.valid()) {
        failed();
        return nullptr;
    }
    const std::string full = narrow(finalPath(h.get()).c_str());
    if (full.empty() || full.size() >= PATH_MAX) {
        errno = ENAMETOOLONG;
        return nullptr;
    }
    std::memcpy(resolved, full.c_str(), full.size() + 1);
    return resolved;
}

int nt_replace(const char *from, const char *to) {
    return ::MoveFileExW(wide(from).c_str(), wide(to).c_str(), MOVEFILE_REPLACE_EXISTING) ? 0 : failed();
}

int fsync(int fd) {
    const auto h = reinterpret_cast<HANDLE>(::_get_osfhandle(fd));
    if (h == INVALID_HANDLE_VALUE) {
        errno = EBADF;
        return -1;
    }
    if (::GetFileType(h) != FILE_TYPE_DISK) {
        errno = EINVAL;
        return -1;
    }
    return ::FlushFileBuffers(h) ? 0 : failed();
}

// Permissions are the read-only attribute alone, which a temporary file that is being written does not have.
int fchmod(int, int) { return 0; }

int gethostname(char *name, std::size_t size) {
    wchar_t buffer[256];
    DWORD length = 256;
    if (!::GetComputerNameExW(ComputerNameDnsHostname, buffer, &length))
        return failed();
    const std::string host = narrow(buffer);
    if (host.size() + 1 > size) {
        errno = ENAMETOOLONG;
        return -1;
    }
    std::memcpy(name, host.c_str(), host.size() + 1);
    return 0;
}

int mkostemps(char *pattern, int suffixLength, int flags) {
    return createUnique(pattern, suffixLength, [flags](const char *name) {
        return ::_wopen(wide(name).c_str(), _O_RDWR | _O_CREAT | _O_EXCL | _O_BINARY | flags, _S_IREAD | _S_IWRITE);
    });
}

int mkostemp(char *pattern, int flags) { return mkostemps(pattern, 0, flags); }

char *mkdtemp(char *pattern) {
    const int r = createUnique(pattern, 0, [](const char *name) { return ::_wmkdir(wide(name).c_str()); });
    return r == 0 ? pattern : nullptr;
}

struct tm *localtime_r(const time_t *time, struct tm *result) {
    return ::localtime_s(result, time) == 0 ? result : nullptr;
}

long nt_gmtoff(const time_t *time) {
    struct tm local = {};
    // The C runtime has no local time before 1970; such a time gets the offset 0.
    if (!localtime_r(time, &local))
        return 0;
    return static_cast<long>(::_mkgmtime(&local) - *time);
}

int futimens(int fd, const struct timespec times[2]) {
    const auto h = reinterpret_cast<HANDLE>(::_get_osfhandle(fd));
    if (h == INVALID_HANDLE_VALUE) {
        errno = EBADF;
        return -1;
    }
    FILETIME access;
    FILETIME modification;
    const bool hasAccess = times[0].tv_nsec != UTIME_OMIT;
    const bool hasModification = times[1].tv_nsec != UTIME_OMIT;
    if (hasAccess)
        access = toFileTime(times[0]);
    if (hasModification)
        modification = toFileTime(times[1]);
    return ::SetFileTime(h, nullptr, hasAccess ? &access : nullptr, hasModification ? &modification : nullptr)
               ? 0
               : failed();
}

int utimensat(int, const char *path, const struct timespec times[2], int) {
    const Handle h(openAttributes(wide(path).c_str(), FILE_WRITE_ATTRIBUTES));
    if (!h.valid())
        return failed();
    FILETIME access;
    FILETIME modification;
    const bool hasAccess = times[0].tv_nsec != UTIME_OMIT;
    const bool hasModification = times[1].tv_nsec != UTIME_OMIT;
    if (hasAccess)
        access = toFileTime(times[0]);
    if (hasModification)
        modification = toFileTime(times[1]);
    return ::SetFileTime(h.get(), nullptr, hasAccess ? &access : nullptr, hasModification ? &modification : nullptr)
               ? 0
               : failed();
}

long sysconf(int name) {
    if (name != _SC_PAGESIZE) {
        errno = EINVAL;
        return -1;
    }
    SYSTEM_INFO info;
    ::GetSystemInfo(&info);
    return static_cast<long>(info.dwAllocationGranularity);
}

void *mmap(void *, std::size_t length, int protection, int flags, int fd, long long offset) {
    const auto file = reinterpret_cast<HANDLE>(::_get_osfhandle(fd));
    if (file == INVALID_HANDLE_VALUE) {
        errno = EBADF;
        return MAP_FAILED;
    }
    const bool write = (protection & PROT_WRITE) != 0;
    const bool copy = flags == MAP_PRIVATE;
    const DWORD pageProtection = copy ? PAGE_WRITECOPY : write ? PAGE_READWRITE : PAGE_READONLY;
    const Handle mapping(::CreateFileMappingW(file, nullptr, pageProtection, 0, 0, nullptr));
    if (!mapping.valid()) {
        failed();
        return MAP_FAILED;
    }
    const DWORD access = copy ? FILE_MAP_COPY : write ? FILE_MAP_WRITE : FILE_MAP_READ;
    const auto at = static_cast<unsigned long long>(offset);
    // The view keeps the mapping alive after its handle is closed.
    void *view = ::MapViewOfFile(mapping.get(), access, static_cast<DWORD>(at >> 32),
                                 static_cast<DWORD>(at & 0xFFFFFFFFu), length);
    if (!view) {
        failed();
        return MAP_FAILED;
    }
    return view;
}

int munmap(void *address, std::size_t) { return ::UnmapViewOfFile(address) ? 0 : failed(); }

int uname(struct utsname *name) {
    *name = {};
    std::snprintf(name->sysname, sizeof name->sysname, "WINNT");
    gethostname(name->nodename, sizeof name->nodename);
    // GetVersionEx() reports the version that the manifest declares; RtlGetVersion() reports the one that runs.
    using GetVersion = LONG(WINAPI *)(OSVERSIONINFOW *);
    OSVERSIONINFOW version = {};
    version.dwOSVersionInfoSize = sizeof version;
    if (const HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll")) {
        const auto get =
            reinterpret_cast<GetVersion>(reinterpret_cast<void *>(::GetProcAddress(ntdll, "RtlGetVersion")));
        if (get)
            get(&version);
    }
    std::snprintf(name->release, sizeof name->release, "%lu.%lu.%lu", version.dwMajorVersion, version.dwMinorVersion,
                  version.dwBuildNumber);
    std::snprintf(name->version, sizeof name->version, "%lu", version.dwBuildNumber);
    SYSTEM_INFO system;
    ::GetNativeSystemInfo(&system);
    const char *machine = system.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64   ? "x86_64"
                          : system.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64 ? "arm64"
                                                                                          : "i386";
    std::snprintf(name->machine, sizeof name->machine, "%s", machine);
    return 0;
}
