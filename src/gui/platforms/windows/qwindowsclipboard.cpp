// MIT License - see LICENSE
//
// The clipboard of Windows. What the application sets is written to it at once, in the formats that other programs
// know: text (CF_UNICODETEXT), HTML ("HTML Format"), a list of files (CF_HDROP) and an image ("PNG", CF_DIBV5 and
// CF_DIB). Every other format goes on it under its MIME type, which another Nt program reads back. What another
// program put there is read when the application asks for it, format by format (QWindowsForeignMimeData).
#include "qwindowscontext_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qmimedata.h>
#include <QtCore/qurl.h>
#include <QtGui/qimage.h>

#include <cstring>
#include <utility>
#include <vector>

#include <shlobj.h> // DROPFILES

namespace {

const char kText[] = "text/plain";
const char kHtml[] = "text/html";
const char kUris[] = "text/uri-list";
const char kImage[] = "application/x-qt-image";
const char kPng[] = "image/png";

// OpenClipboard() fails while another program has the clipboard open, which it does only briefly.
bool openClipboard(HWND owner) {
    for (int attempt = 0; attempt < 10; ++attempt) {
        if (::OpenClipboard(owner))
            return true;
        ::Sleep(5);
    }
    return false;
}

// Closes the clipboard at the end of a scope.
class ClipboardLock {
public:
    explicit ClipboardLock(HWND owner) : m_open(openClipboard(owner)) {}
    ~ClipboardLock() {
        if (m_open)
            ::CloseClipboard();
    }
    ClipboardLock(const ClipboardLock &) = delete;
    ClipboardLock &operator=(const ClipboardLock &) = delete;
    explicit operator bool() const { return m_open; }

private:
    bool m_open;
};

UINT htmlFormat() {
    static const UINT format = ::RegisterClipboardFormatW(L"HTML Format");
    return format;
}

// The format that browsers, office programs and image editors use for an image with transparency.
UINT pngFormat() {
    static const UINT format = ::RegisterClipboardFormatW(L"PNG");
    return format;
}

UINT registeredFormat(const QString &name) {
    return ::RegisterClipboardFormatW(reinterpret_cast<const wchar_t *>(name.utf16()));
}

QString formatName(UINT format) {
    wchar_t name[256];
    const int length = ::GetClipboardFormatNameW(format, name, 256);
    return length > 0 ? QString::fromUtf16(reinterpret_cast<const char16_t *>(name), length) : QString();
}

// A format that is on the clipboard under its MIME type. The ones with a format of Windows are not read this way:
// other programs use the same names with other encodings (UTF-16 for "text/html", for one).
bool isPassThroughName(const QString &name) {
    return name.contains(QLatin1Char('/')) && name != QLatin1String(kText) && name != QLatin1String(kHtml) &&
           name != QLatin1String(kPng) && name != QLatin1String(kImage);
}

// Gives `bytes` to the clipboard, which has to be open and owns the memory once it has taken it.
bool putBytes(UINT format, const void *bytes, std::size_t size) {
    const HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, size ? size : 1);
    if (!memory)
        return false;
    void *target = ::GlobalLock(memory);
    if (!target) {
        ::GlobalFree(memory);
        return false;
    }
    if (size)
        std::memcpy(target, bytes, size);
    ::GlobalUnlock(memory);
    if (!::SetClipboardData(format, memory)) {
        ::GlobalFree(memory);
        return false;
    }
    return true;
}

bool putBytes(UINT format, const QByteArray &bytes) {
    return putBytes(format, bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

// The bytes of `format` on the clipboard, which has to be open.
QByteArray takeBytes(UINT format) {
    QByteArray bytes;
    if (const HANDLE handle = ::GetClipboardData(format)) {
        if (const void *source = ::GlobalLock(handle)) {
            bytes = QByteArray(static_cast<const char *>(source), static_cast<qsizetype>(::GlobalSize(handle)));
            ::GlobalUnlock(handle);
        }
    }
    return bytes;
}

// ---------------------------------------------------------------------------------------------------------- text

void putText(QString text) {
    // Lines end with CR LF on the clipboard of Windows, and with LF in the application.
    text.replace(QString::fromLatin1("\r\n"), QString::fromLatin1("\n"));
    text.replace(QString::fromLatin1("\n"), QString::fromLatin1("\r\n"));
    putBytes(CF_UNICODETEXT, text.utf16(), static_cast<std::size_t>(text.size() + 1) * sizeof(char16_t));
}

QString takeText() {
    const QByteArray bytes = takeBytes(CF_UNICODETEXT);
    const auto *text = reinterpret_cast<const char16_t *>(bytes.constData());
    const qsizetype capacity = bytes.size() / qsizetype(sizeof(char16_t));
    qsizetype length = 0;
    while (length < capacity && text[length] != 0)
        ++length;
    return QString::fromUtf16(text, length).replace(QString::fromLatin1("\r\n"), QString::fromLatin1("\n"));
}

// ---------------------------------------------------------------------------------------------------------- HTML

// Where `tag` (such as "<body") starts in `html`, without regard to case; -1 if it is not there.
qsizetype findTag(const QByteArray &html, const char *tag, qsizetype from = 0) {
    return html.toLower().indexOf(tag, from);
}

// The "HTML Format" of Windows: a header of byte offsets into the UTF-8 text that follows it, where the part that
// was copied is between two comments.
QByteArray toHtmlFormat(const QByteArray &html) {
    static const char startMark[] = "<!--StartFragment-->";
    static const char endMark[] = "<!--EndFragment-->";
    QByteArray document;
    if (html.contains(startMark) && html.contains(endMark)) {
        document = html;
    } else {
        // A whole document keeps its head: the fragment is what is in its body.
        const qsizetype body = findTag(html, "<body");
        const qsizetype bodyEnd = body < 0 ? -1 : html.indexOf('>', body);
        const qsizetype bodyClose = bodyEnd < 0 ? -1 : findTag(html, "</body", bodyEnd);
        if (bodyClose >= 0) {
            document = html.left(bodyEnd + 1) + startMark + html.mid(bodyEnd + 1, bodyClose - bodyEnd - 1) + endMark +
                       html.mid(bodyClose);
        } else {
            document = QByteArray("<html><body>\r\n") + startMark + html + endMark + "\r\n</body></html>";
        }
    }
    // The numbers have a fixed width, so that the length of the header does not depend on them.
    static const char header[] = "Version:0.9\r\nStartHTML:%1\r\nEndHTML:%2\r\nStartFragment:%3\r\nEndFragment:%4\r\n";
    const auto number = [](qsizetype value) { return QByteArray::number(value).rightJustified(10, '0'); };
    const qsizetype headerSize = qsizetype(sizeof header) - 1 + 4 * (10 - 2);
    const qsizetype fragment = headerSize + document.indexOf(startMark) + qsizetype(sizeof startMark) - 1;
    const qsizetype fragmentEnd = headerSize + document.lastIndexOf(endMark);
    QByteArray result(header);
    result.replace("%1", number(headerSize));
    result.replace("%2", number(headerSize + document.size()));
    result.replace("%3", number(fragment));
    result.replace("%4", number(fragmentEnd));
    return result + document;
}

// The number after `key` in the header of an "HTML Format"; -1 if it is not there.
qsizetype htmlOffset(const QByteArray &data, const char *key) {
    const qsizetype at = data.indexOf(key);
    if (at < 0)
        return -1;
    qsizetype i = at + qsizetype(std::strlen(key));
    if (i < data.size() && data.at(i) == '-')
        return -1;
    qsizetype value = 0;
    bool digits = false;
    for (; i < data.size() && data.at(i) >= '0' && data.at(i) <= '9'; ++i, digits = true)
        value = value * 10 + (data.at(i) - '0');
    return digits ? value : -1;
}

// The part that was copied, out of an "HTML Format".
QByteArray fromHtmlFormat(QByteArray data) {
    const qsizetype terminator = data.indexOf('\0');
    if (terminator >= 0)
        data.truncate(terminator);
    qsizetype start = htmlOffset(data, "StartFragment:");
    qsizetype end = htmlOffset(data, "EndFragment:");
    if (start < 0 || end < start || end > data.size()) {
        start = htmlOffset(data, "StartHTML:");
        end = htmlOffset(data, "EndHTML:");
    }
    if (start < 0 || end < start || end > data.size())
        return QByteArray();
    return data.mid(start, end - start);
}

// --------------------------------------------------------------------------------------------------------- files

// The local files of a text/uri-list as a CF_HDROP: a DROPFILES and the paths, each ended by a zero, and one more
// zero after the last. Empty if the list names no local file.
QByteArray toDropFiles(const QList<QUrl> &urls) {
    std::u16string paths;
    for (const QUrl &url : urls) {
        if (!url.isLocalFile())
            continue;
        const QString path = url.toLocalFile().replace(QLatin1Char('/'), QLatin1Char('\\'));
        if (path.isEmpty())
            continue;
        paths.append(reinterpret_cast<const char16_t *>(path.utf16()), static_cast<std::size_t>(path.size()));
        paths.push_back(u'\0');
    }
    if (paths.empty())
        return QByteArray();
    paths.push_back(u'\0');
    DROPFILES header = {};
    header.pFiles = sizeof header;
    header.fWide = TRUE;
    QByteArray result(reinterpret_cast<const char *>(&header), qsizetype(sizeof header));
    result.append(reinterpret_cast<const char *>(paths.data()), qsizetype(paths.size() * sizeof(char16_t)));
    return result;
}

// The files of a CF_HDROP as the lines of a text/uri-list.
QByteArray fromDropFiles(const QByteArray &data) {
    QByteArray list;
    if (data.size() < qsizetype(sizeof(DROPFILES)))
        return list;
    DROPFILES header;
    std::memcpy(&header, data.constData(), sizeof header);
    if (header.pFiles < sizeof header || qsizetype(header.pFiles) >= data.size())
        return list;
    const char *at = data.constData() + header.pFiles;
    const char *const end = data.constData() + data.size();
    while (at < end) {
        QString path;
        if (header.fWide) {
            const auto *text = reinterpret_cast<const char16_t *>(at);
            qsizetype length = 0;
            while (at + (length + 1) * 2 <= end && text[length] != 0)
                ++length;
            path = QString::fromUtf16(text, length);
            at += (length + 1) * 2;
        } else {
            // The paths are in the code page of the system.
            qsizetype length = 0;
            while (at + length < end && at[length] != 0)
                ++length;
            std::vector<wchar_t> wide(static_cast<std::size_t>(length) + 1);
            const int converted =
                length ? ::MultiByteToWideChar(CP_ACP, 0, at, int(length), wide.data(), int(length)) : 0;
            path = QString::fromUtf16(reinterpret_cast<const char16_t *>(wide.data()), converted);
            at += length + 1;
        }
        if (path.isEmpty())
            break; // the zero after the last path
        list.append(QUrl::fromLocalFile(path).toEncoded());
        list.append("\r\n");
    }
    return list;
}

// -------------------------------------------------------------------------------------------------------- images

const DWORD kRedMask = 0x00ff0000, kGreenMask = 0x0000ff00, kBlueMask = 0x000000ff, kAlphaMask = 0xff000000;

// The image that `data` holds: the QImage that was set, or else the first encoded image.
QImage imageOf(const QMimeData *data) {
    if (data->hasImage()) {
        const QVariant value = data->imageData();
        if (value.canConvert<QImage>()) {
            const QImage image = value.value<QImage>();
            if (!image.isNull())
                return image;
        }
    }
    for (const char *type : {"image/png", "image/bmp", "image/jpeg"}) {
        const QByteArray bytes = data->data(QString::fromLatin1(type));
        if (!bytes.isEmpty()) {
            const QImage image = QImage::fromData(bytes);
            if (!image.isNull())
                return image;
        }
    }
    return QImage();
}

// The rows of `image` (ARGB32) from the bottom up, as a device-independent bitmap has them. With `opaque`, what
// shows through is white, for the programs that take no notice of the alpha of a CF_DIB.
void appendRows(QByteArray &target, const QImage &image, bool opaque) {
    const int width = image.width();
    std::vector<DWORD> row(static_cast<std::size_t>(width));
    for (int y = image.height() - 1; y >= 0; --y) {
        std::memcpy(row.data(), image.constScanLine(y), row.size() * sizeof(DWORD));
        if (opaque) {
            for (DWORD &pixel : row) {
                const DWORD alpha = pixel >> 24;
                if (alpha != 255) {
                    const auto over = [alpha](DWORD channel) {
                        return (channel * alpha + 255 * (255 - alpha) + 127) / 255;
                    };
                    pixel = (over((pixel >> 16) & 255) << 16) | (over((pixel >> 8) & 255) << 8) | over(pixel & 255);
                }
                pixel |= kAlphaMask;
            }
        }
        target.append(reinterpret_cast<const char *>(row.data()), qsizetype(row.size() * sizeof(DWORD)));
    }
}

// Puts `image` on the open clipboard. Windows makes a CF_BITMAP from the CF_DIB for the programs that ask for one.
void putImage(const QImage &source, const QByteArray &png) {
    const QImage image = source.convertToFormat(QImage::Format_ARGB32);
    if (image.isNull())
        return;
    const bool alpha = source.hasAlphaChannel();
    QByteArray encoded = png;
    if (encoded.isEmpty()) {
        QBuffer buffer(&encoded);
        if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG"))
            encoded.clear();
    }
    if (!encoded.isEmpty())
        putBytes(pngFormat(), encoded);
    const DWORD pixelBytes = DWORD(image.width()) * DWORD(image.height()) * 4;
    if (alpha) {
        BITMAPV5HEADER header = {};
        header.bV5Size = sizeof header;
        header.bV5Width = image.width();
        header.bV5Height = image.height();
        header.bV5Planes = 1;
        header.bV5BitCount = 32;
        header.bV5Compression = BI_BITFIELDS;
        header.bV5SizeImage = pixelBytes;
        header.bV5RedMask = kRedMask;
        header.bV5GreenMask = kGreenMask;
        header.bV5BlueMask = kBlueMask;
        header.bV5AlphaMask = kAlphaMask;
        header.bV5CSType = 0x73524742; // LCS_sRGB, the characters 'sRGB'
        header.bV5Intent = LCS_GM_IMAGES;
        QByteArray dib(reinterpret_cast<const char *>(&header), qsizetype(sizeof header));
        appendRows(dib, image, false);
        putBytes(CF_DIBV5, dib);
    }
    BITMAPINFOHEADER header = {};
    header.biSize = sizeof header;
    header.biWidth = image.width();
    header.biHeight = image.height();
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    header.biSizeImage = pixelBytes;
    QByteArray dib(reinterpret_cast<const char *>(&header), qsizetype(sizeof header));
    appendRows(dib, image, true);
    putBytes(CF_DIB, dib);
}

// The image of a CF_DIBV5 that has an alpha channel in the usual layout; null for any other bitmap.
QImage imageFromDibV5(const QByteArray &data) {
    if (data.size() < qsizetype(sizeof(BITMAPV5HEADER)))
        return QImage();
    BITMAPV5HEADER header;
    std::memcpy(&header, data.constData(), sizeof header);
    const bool masks = header.bV5RedMask == kRedMask && header.bV5GreenMask == kGreenMask &&
                       header.bV5BlueMask == kBlueMask && header.bV5AlphaMask == kAlphaMask;
    if (header.bV5Size != sizeof header || header.bV5BitCount != 32 || header.bV5Planes != 1 || !masks ||
        (header.bV5Compression != BI_BITFIELDS && header.bV5Compression != BI_RGB) || header.bV5Width <= 0 ||
        header.bV5Height == 0 || header.bV5Width > 32767 || header.bV5Height > 32767 || header.bV5Height < -32767)
        return QImage();
    const int width = header.bV5Width;
    const int height = header.bV5Height < 0 ? -header.bV5Height : header.bV5Height;
    const qsizetype stride = qsizetype(width) * 4;
    const qsizetype offset = qsizetype(header.bV5Size) + qsizetype(header.bV5ClrUsed) * 4;
    if (offset + stride * height > data.size())
        return QImage();
    QImage image(width, height, QImage::Format_ARGB32);
    if (image.isNull())
        return image;
    for (int y = 0; y < height; ++y) {
        const int sourceRow = header.bV5Height < 0 ? y : height - 1 - y;
        std::memcpy(image.scanLine(y), data.constData() + offset + stride * sourceRow,
                    static_cast<std::size_t>(stride));
    }
    return image;
}

// The image of the CF_BITMAP, which Windows makes from whichever bitmap format is on the clipboard: GDI then reads
// every depth, palette and compression for us. Such a bitmap says nothing reliable about transparency.
QImage imageFromBitmap(HBITMAP bitmap) {
    BITMAP info = {};
    if (!bitmap || !::GetObjectW(bitmap, sizeof info, &info) || info.bmWidth <= 0 || info.bmHeight <= 0)
        return QImage();
    QImage image(info.bmWidth, info.bmHeight, QImage::Format_RGB32);
    if (image.isNull())
        return image;
    BITMAPINFO request = {};
    request.bmiHeader.biSize = sizeof request.bmiHeader;
    request.bmiHeader.biWidth = info.bmWidth;
    request.bmiHeader.biHeight = -info.bmHeight; // from the top down, as a QImage is
    request.bmiHeader.biPlanes = 1;
    request.bmiHeader.biBitCount = 32;
    request.bmiHeader.biCompression = BI_RGB;
    std::vector<DWORD> pixels(static_cast<std::size_t>(info.bmWidth) * static_cast<std::size_t>(info.bmHeight));
    const HDC dc = ::GetDC(nullptr);
    const int rows = ::GetDIBits(dc, bitmap, 0, UINT(info.bmHeight), pixels.data(), &request, DIB_RGB_COLORS);
    ::ReleaseDC(nullptr, dc);
    if (rows != info.bmHeight)
        return QImage();
    for (DWORD &pixel : pixels)
        pixel |= kAlphaMask;
    const std::size_t stride = static_cast<std::size_t>(info.bmWidth) * sizeof(DWORD);
    for (int y = 0; y < info.bmHeight; ++y)
        std::memcpy(image.scanLine(y),
                    pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(info.bmWidth), stride);
    return image;
}

// The image on the open clipboard. `formats` are the formats in the order of the clipboard, in which the ones
// that the other program set come before the ones that Windows converts from them.
QImage takeImage(const std::vector<UINT> &formats) {
    if (::IsClipboardFormatAvailable(pngFormat())) {
        const QImage image = QImage::fromData(takeBytes(pngFormat()), "PNG");
        if (!image.isNull())
            return image;
    }
    // A CF_DIBV5 that Windows made from another bitmap has no alpha worth reading, and its pixels do not always
    // start where its header says; only one that the program set itself is read directly.
    for (const UINT format : formats) {
        if (format == CF_DIBV5) {
            const QImage image = imageFromDibV5(takeBytes(CF_DIBV5));
            if (!image.isNull())
                return image;
        }
        if (format == CF_DIBV5 || format == CF_DIB || format == CF_BITMAP)
            break;
    }
    return imageFromBitmap(static_cast<HBITMAP>(::GetClipboardData(CF_BITMAP)));
}

bool hasBitmap() {
    return ::IsClipboardFormatAvailable(CF_DIB) || ::IsClipboardFormatAvailable(CF_DIBV5) ||
           ::IsClipboardFormatAvailable(CF_BITMAP) || ::IsClipboardFormatAvailable(pngFormat());
}

// ----------------------------------------------------------------------------------- data of another program

// What another program put on the clipboard. Nothing is copied when the clipboard changes: a format is read from
// the clipboard of Windows when the application asks for it, and kept until the clipboard changes again.
class QWindowsForeignMimeData : public QMimeData {
public:
    explicit QWindowsForeignMimeData(HWND owner) : m_owner(owner) {}

    bool hasFormat(const QString &mimeType) const override {
        if (mimeType == QLatin1String(kText))
            return ::IsClipboardFormatAvailable(CF_UNICODETEXT);
        if (mimeType == QLatin1String(kHtml))
            return ::IsClipboardFormatAvailable(htmlFormat());
        if (mimeType == QLatin1String(kImage))
            return hasBitmap();
        if (mimeType == QLatin1String(kPng))
            return ::IsClipboardFormatAvailable(pngFormat());
        if (mimeType == QLatin1String(kUris) && ::IsClipboardFormatAvailable(CF_HDROP))
            return true;
        return isPassThroughName(mimeType) && ::IsClipboardFormatAvailable(registeredFormat(mimeType));
    }

    QStringList formats() const override {
        QStringList result;
        const auto add = [&result](const char *name) {
            const QString format = QString::fromLatin1(name);
            if (!result.contains(format))
                result.append(format);
        };
        for (const UINT format : clipboardFormats()) {
            if (format == CF_UNICODETEXT || format == CF_TEXT || format == CF_OEMTEXT) {
                add(kText);
            } else if (format == htmlFormat()) {
                add(kHtml);
            } else if (format == CF_HDROP) {
                add(kUris);
            } else if (format == pngFormat()) {
                add(kImage);
                add(kPng);
            } else if (format == CF_DIB || format == CF_DIBV5 || format == CF_BITMAP) {
                add(kImage);
            } else if (format >= 0xC000) { // a format with a name
                const QString name = formatName(format);
                if (isPassThroughName(name) && !result.contains(name))
                    result.append(name);
            }
        }
        return result;
    }

protected:
    QVariant retrieveData(const QString &mimeType, QMetaType) const override {
        const DWORD sequence = ::GetClipboardSequenceNumber();
        if (sequence != m_sequence) {
            m_cache.clear();
            m_sequence = sequence;
        }
        for (const auto &entry : m_cache)
            if (entry.first == mimeType)
                return entry.second;
        if (!hasFormat(mimeType))
            return QVariant();
        QVariant value;
        {
            const ClipboardLock lock(m_owner);
            if (!lock)
                return QVariant();
            if (mimeType == QLatin1String(kText)) {
                value = takeText().toUtf8();
            } else if (mimeType == QLatin1String(kHtml)) {
                value = fromHtmlFormat(takeBytes(htmlFormat()));
            } else if (mimeType == QLatin1String(kImage)) {
                std::vector<UINT> formats;
                for (UINT format = ::EnumClipboardFormats(0); format; format = ::EnumClipboardFormats(format))
                    formats.push_back(format);
                const QImage image = takeImage(formats);
                if (!image.isNull())
                    value = QVariant::fromValue(image);
            } else if (mimeType == QLatin1String(kPng)) {
                value = takeBytes(pngFormat());
            } else if (mimeType == QLatin1String(kUris) && ::IsClipboardFormatAvailable(CF_HDROP)) {
                value = fromDropFiles(takeBytes(CF_HDROP));
            } else {
                value = takeBytes(registeredFormat(mimeType));
            }
        }
        m_cache.emplace_back(mimeType, value);
        return value;
    }

private:
    std::vector<UINT> clipboardFormats() const {
        std::vector<UINT> formats;
        const ClipboardLock lock(m_owner);
        if (lock) {
            for (UINT format = ::EnumClipboardFormats(0); format; format = ::EnumClipboardFormats(format))
                formats.push_back(format);
        }
        return formats;
    }

    HWND m_owner;
    mutable DWORD m_sequence = 0;
    mutable std::vector<std::pair<QString, QVariant>> m_cache;
};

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
    // One object for all that other programs copy: it reads the clipboard when it is asked, so what the application
    // holds on to shows the clipboard as it is now.
    if (!m_foreign)
        m_foreign = std::make_unique<QWindowsForeignMimeData>(m_owner);
    return m_foreign.get();
}

void QWindowsClipboard::setMimeData(QMimeData *data, QClipboard::Mode mode) {
    if (mode != QClipboard::Clipboard) {
        delete data;
        return;
    }
    if (openClipboard(m_owner)) {
        ::EmptyClipboard();
        if (data) {
            if (data->hasFormat(QString::fromLatin1(kText)))
                putText(data->text());
            if (data->hasHtml())
                putBytes(htmlFormat(), toHtmlFormat(data->html().toUtf8()));
            if (data->hasUrls()) {
                const QByteArray files = toDropFiles(data->urls());
                if (!files.isEmpty())
                    putBytes(CF_HDROP, files);
            }
            const QImage image = imageOf(data);
            if (!image.isNull())
                putImage(image, data->data(QString::fromLatin1(kPng)));
            // The rest, and the URL list with the URLs that are not files, for other Nt programs.
            for (const QString &format : data->formats()) {
                if (isPassThroughName(format))
                    putBytes(registeredFormat(format), data->data(format));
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
