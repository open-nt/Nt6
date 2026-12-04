// MIT License - see LICENSE
#include "qwindowscontext_p.h"

#include <QtCore/qmimedata.h>

#include <cstring>

namespace {

// OpenClipboard() fails while another program has the clipboard open, which it does only briefly.
bool openClipboard(HWND owner) {
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (::OpenClipboard(owner))
            return true;
        ::Sleep(5);
    }
    return false;
}

} // namespace

QWindowsClipboard::QWindowsClipboard(HWND owner) : m_owner(owner) {}

QWindowsClipboard::~QWindowsClipboard() = default;

bool QWindowsClipboard::ownsMode(QClipboard::Mode mode) const {
    return mode == QClipboard::Clipboard && m_ownSequence != 0 && m_ownSequence == ::GetClipboardSequenceNumber();
}

QMimeData *QWindowsClipboard::mimeData(QClipboard::Mode mode) {
    if (mode != QClipboard::Clipboard)
        return nullptr;
    if (ownsMode(mode))
        return QPlatformClipboard::mimeData(mode);
    m_foreign = std::make_unique<QMimeData>();
    if (!::IsClipboardFormatAvailable(CF_UNICODETEXT) || !openClipboard(m_owner))
        return m_foreign.get();
    if (const HANDLE data = ::GetClipboardData(CF_UNICODETEXT)) {
        if (const auto *text = static_cast<const char16_t *>(::GlobalLock(data))) {
            // Lines end with CR LF on the clipboard of Windows, and with LF in the application.
            m_foreign->setText(
                QString::fromUtf16(text).replace(QString::fromLatin1("\r\n"), QString::fromLatin1("\n")));
            ::GlobalUnlock(data);
        }
    }
    ::CloseClipboard();
    return m_foreign.get();
}

void QWindowsClipboard::setMimeData(QMimeData *data, QClipboard::Mode mode) {
    if (mode != QClipboard::Clipboard) {
        delete data;
        return;
    }
    if (openClipboard(m_owner)) {
        ::EmptyClipboard();
        if (data && data->hasText()) {
            QString text = data->text();
            text.replace(QString::fromLatin1("\r\n"), QString::fromLatin1("\n"));
            text.replace(QString::fromLatin1("\n"), QString::fromLatin1("\r\n"));
            const auto bytes = static_cast<std::size_t>(text.size() + 1) * sizeof(char16_t);
            if (const HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, bytes)) {
                if (void *target = ::GlobalLock(memory)) {
                    std::memcpy(target, text.utf16(), bytes);
                    ::GlobalUnlock(memory);
                    // The clipboard owns the memory once it has taken it.
                    if (!::SetClipboardData(CF_UNICODETEXT, memory))
                        ::GlobalFree(memory);
                } else {
                    ::GlobalFree(memory);
                }
            }
        }
        ::CloseClipboard();
        m_ownSequence = ::GetClipboardSequenceNumber();
    } else {
        qWarning("Nt GUI (windows): the clipboard is in use by another program");
        m_ownSequence = 0;
    }
    // Keeps the data, with all its formats, and announces the change.
    QPlatformClipboard::setMimeData(data, mode);
}
