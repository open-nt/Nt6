// MIT License - see LICENSE
#include <windows.h>

#include <bcrypt.h>
#include <initguid.h>
#include <knownfolders.h>
#include <shellapi.h>
#include <shlobj.h>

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

QString knownFolder(KnownFolder folder) {
    const KNOWNFOLDERID *id = nullptr;
    switch (folder) {
    case KnownFolder::Desktop:
        id = &FOLDERID_Desktop;
        break;
    case KnownFolder::Documents:
        id = &FOLDERID_Documents;
        break;
    case KnownFolder::Music:
        id = &FOLDERID_Music;
        break;
    case KnownFolder::Videos:
        id = &FOLDERID_Videos;
        break;
    case KnownFolder::Pictures:
        id = &FOLDERID_Pictures;
        break;
    case KnownFolder::Downloads:
        id = &FOLDERID_Downloads;
        break;
    case KnownFolder::Public:
        id = &FOLDERID_Public;
        break;
    case KnownFolder::Templates:
        id = &FOLDERID_Templates;
        break;
    }
    PWSTR path = nullptr;
    QString out;
    if (id && SUCCEEDED(::SHGetKnownFolderPath(*id, KF_FLAG_DONT_VERIFY, nullptr, &path)) && path)
        out = fromWindowsPath(path, static_cast<DWORD>(::lstrlenW(path)));
    ::CoTaskMemFree(path);
    return out;
}

bool moveToRecycleBin(const QString &path) {
    // The list of files ends with an empty name, so the one name is followed by two zeros.
    std::wstring from = QString(path).replace(QChar(u'/'), QChar(u'\\')).toStdWString();
    from.push_back(L'\0');
    SHFILEOPSTRUCTW operation{};
    operation.wFunc = FO_DELETE;
    operation.pFrom = from.c_str();
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    return ::SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
}

void *loadLibrary(const QString &path, QString *error) {
    const std::wstring name = QString(path).replace(QChar(u'/'), QChar(u'\\')).toStdWString();
    const HMODULE module = ::LoadLibraryW(name.c_str());
    if (!module && error) {
        const DWORD code = ::GetLastError();
        wchar_t text[512];
        const DWORD n = ::FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0,
                                         text, 512, nullptr);
        *error = n ? QString::fromUtf16(reinterpret_cast<const char16_t *>(text), static_cast<qsizetype>(n)).trimmed()
                   : QString("error %1").arg(static_cast<qulonglong>(code));
    }
    return module;
}

void *librarySymbol(void *library, const char *symbol) {
    return reinterpret_cast<void *>(::GetProcAddress(static_cast<HMODULE>(library), symbol));
}

bool freeLibrary(void *library) { return ::FreeLibrary(static_cast<HMODULE>(library)) != 0; }

} // namespace QtPrivate
