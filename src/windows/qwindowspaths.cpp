// MIT License - see LICENSE
#include <windows.h>

#include <bcrypt.h>

#include "qwindowspaths_p.h"

#include <string>

namespace QtPrivate {

namespace {

QString fromWindowsPath(const wchar_t *path, DWORD length) {
    QString out = QString::fromUtf16(reinterpret_cast<const char16_t *>(path), static_cast<qsizetype>(length));
    return out.replace(QChar(u'\\'), QChar(u'/'));
}

} // namespace

QString executablePath() {
    std::wstring buffer(32768, L'\0');
    const DWORD n = ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    return n > 0 && n < buffer.size() ? fromWindowsPath(buffer.data(), n) : QString();
}

QString processPath(qint64 pid) {
    const HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!process)
        return QString();
    std::wstring buffer(32768, L'\0');
    auto n = static_cast<DWORD>(buffer.size());
    const bool ok = ::QueryFullProcessImageNameW(process, 0, buffer.data(), &n) != 0;
    ::CloseHandle(process);
    return ok ? fromWindowsPath(buffer.data(), n) : QString();
}

bool processExists(qint64 pid) {
    const HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    // A process that may not be opened is there.
    if (!process)
        return ::GetLastError() == ERROR_ACCESS_DENIED;
    DWORD code = 0;
    const bool running = !::GetExitCodeProcess(process, &code) || code == STILL_ACTIVE;
    ::CloseHandle(process);
    return running;
}

bool windowsRandom(void *out, std::size_t size) {
    return ::BCryptGenRandom(nullptr, static_cast<unsigned char *>(out), static_cast<ULONG>(size),
                             BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

} // namespace QtPrivate
