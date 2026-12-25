// MIT License - see LICENSE
#include <QtGui/qimage.h>
#include <QtGui/qpaintengine.h>

#include "qimagecodecs_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qiodevice.h>

#include <atomic>
#include <cctype>
#include <cstring>

namespace NtImageCodecs {

namespace {

bool probePng(const uchar *data, std::size_t size) {
    return size >= 8 && data[0] == 0x89 && std::memcmp(data + 1, "PNG", 3) == 0;
}
bool probeJpeg(const uchar *data, std::size_t size) {
    return size >= 3 && data[0] == 0xff && data[1] == 0xd8 && data[2] == 0xff;
}
bool probeBmp(const uchar *data, std::size_t size) { return size >= 2 && data[0] == 'B' && data[1] == 'M'; }
bool writeBmpWithQuality(const QImage &image, QByteArray *out, int) { return writeBmp(image, out); }
bool canWritePng() {
#ifdef NT_HAVE_ZLIB
    return true;
#else
    return false;
#endif
}
bool canWriteJpeg() {
#if defined(NT_HAVE_JPEG) || defined(NT_HAVE_WIC_JPEG)
    return true;
#else
    return false;
#endif
}
bool canReadPng() { return canWritePng(); }

// The formats, in the order their signatures are tried: the common ones first, and those whose signature is text
// (XPM, PNM, and XBM, the loosest) last.
const Codec kCodecs[] = {
    {"png", "", "image/png", probePng, readPng, nullptr, writePng, canReadPng, canWritePng},
    {"jpeg", "jpg", "image/jpeg", probeJpeg, readJpeg, nullptr, writeJpeg, canReadJpeg, canWriteJpeg},
    {"bmp", "dib", "image/bmp", probeBmp, readBmp, nullptr, writeBmpWithQuality, nullptr, nullptr},
    {"gif", "", "image/gif", probeGif, readGif, readGifFrames, nullptr, nullptr, nullptr},
    {"webp", "", "image/webp", probeWebp, readWebp, readWebpFrames, writeWebp, canReadWebp, canReadWebp},
    {"tiff", "tif", "image/tiff", probeTiff, readTiff, readTiffFrames, writeTiff, nullptr, nullptr},
    {"ico", "", "image/vnd.microsoft.icon", probeIco, readIco, readIcoFrames, writeIco, nullptr, nullptr},
    {"cur", "", "image/x-win-bitmap", probeCur, readIco, readIcoFrames, nullptr, nullptr, nullptr},
    {"icns", "", "image/x-icns", probeIcns, readIcns, readIcnsFrames, writeIcns, canReadPng, canWritePng},
    {"xpm", "", "image/x-xpixmap", probeXpm, readXpm, nullptr, writeXpm, nullptr, nullptr},
    {"pbm", "", "image/x-portable-bitmap", probePbm, readPnm, nullptr, writePbm, nullptr, nullptr},
    {"pgm", "", "image/x-portable-graymap", probePgm, readPnm, nullptr, writePgm, nullptr, nullptr},
    {"ppm", "pnm", "image/x-portable-pixmap", probePpm, readPnm, nullptr, writePpm, nullptr, nullptr},
    {"xbm", "", "image/x-xbitmap", probeXbm, readXbm, nullptr, writeXbm, nullptr, nullptr},
    {"tga", "", "image/x-tga", nullptr, readTga, nullptr, nullptr, nullptr, nullptr},
    {"wbmp", "", "image/vnd.wap.wbmp", nullptr, readWbmp, nullptr, writeWbmp, nullptr, nullptr},
};

bool readable(const Codec *codec) { return codec->read && (!codec->canRead || codec->canRead()); }

} // namespace

const QList<const Codec *> &codecs() {
    static const QList<const Codec *> list = [] {
        QList<const Codec *> l;
        for (const Codec &codec : kCodecs)
            l.append(&codec);
        return l;
    }();
    return list;
}

const Codec *codecForName(const QByteArray &name) {
    const QByteArray lower = name.trimmed().toLower();
    if (lower.isEmpty())
        return nullptr;
    for (const Codec *codec : codecs()) {
        if (lower == codec->name)
            return codec;
        const QList<QByteArray> aliases = QByteArray(codec->aliases).split(' ');
        if (aliases.contains(lower))
            return codec;
    }
    return nullptr;
}

const Codec *codecForData(const uchar *data, std::size_t size) {
    for (const Codec *codec : codecs()) {
        if (codec->probe && codec->probe(data, size))
            return codec;
    }
    return nullptr;
}

const Codec *codecToRead(const uchar *data, std::size_t size, const QByteArray &hint) {
    if (const Codec *codec = codecForData(data, size))
        return readable(codec) ? codec : nullptr;
    // A format with a signature is not read from data without it, whatever the name says.
    const Codec *named = codecForName(hint);
    return named && !named->probe && readable(named) ? named : nullptr;
}

QImage decode(const uchar *data, std::size_t size, const QByteArray &hint) {
    const Codec *codec = codecToRead(data, size, hint);
    return codec ? codec->read(data, size) : QImage();
}

} // namespace NtImageCodecs

namespace {

// The format to read a file with when the caller names none: its suffix.
QByteArray suffixOf(const QString &fileName) { return QFileInfo(fileName).suffix().toLatin1(); }

bool encode(const QImage &source, const NtImageCodecs::Codec *codec, int quality, QByteArray *out) {
    if (!codec || !codec->write || (codec->canWrite && !codec->canWrite()))
        return false;
    // The writers read the ARGB formats; the others are converted first.
    const QImage::Format f = source.format();
    const bool native =
        f == QImage::Format_RGB32 || f == QImage::Format_ARGB32 || f == QImage::Format_ARGB32_Premultiplied;
    const QImage image =
        native ? source
               : source.convertToFormat(source.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    return codec->write(image, out, quality);
}

} // namespace

const char *NtImageCodecs::formatOf(const uchar *data, std::size_t size) {
    const Codec *codec = codecForData(data, size);
    return codec ? codec->name : nullptr;
}

QImage NtImageCodecs::decodeAny(const uchar *data, std::size_t size) { return decode(data, size, QByteArray()); }

namespace {
std::atomic<NtImageCodecs::VectorImageRenderer> g_vectorRenderer{nullptr};
} // namespace

void NtImageCodecs::setVectorImageRenderer(VectorImageRenderer renderer) { g_vectorRenderer.store(renderer); }

bool NtImageCodecs::hasVectorImageRenderer() { return g_vectorRenderer.load() != nullptr; }

bool NtImageCodecs::looksLikeSvg(const uchar *data, std::size_t size) {
    const std::size_t n = size < 4096 ? size : 4096;
    const char *text = reinterpret_cast<const char *>(data);
    for (std::size_t i = 0; i + 4 <= n; ++i) {
        if (text[i] != '<')
            continue;
        // The element may carry a namespace prefix: <prefix:svg ...>.
        std::size_t j = i + 1;
        while (j < n && (std::isalnum(static_cast<unsigned char>(text[j])) || text[j] == '_' || text[j] == '-' ||
                         text[j] == '.'))
            ++j;
        if (j > i + 1 && j < n && text[j] == ':')
            ++j;
        else
            j = i + 1;
        if (j + 3 > n || std::memcmp(text + j, "svg", 3) != 0)
            continue;
        const std::size_t end = j + 3;
        if (end == n || text[end] == ' ' || text[end] == '>' || text[end] == '\n' || text[end] == '\r' ||
            text[end] == '\t')
            return true;
    }
    return false;
}

QImage NtImageCodecs::renderVectorImage(const QByteArray &data, const QSize &size) {
    const VectorImageRenderer renderer = g_vectorRenderer.load();
    return renderer ? renderer(data, size) : QImage();
}

const char *NtImageCodecs::writableFormat(const QByteArray &name) {
    const Codec *codec = codecForName(name);
    return codec && codec->write && (!codec->canWrite || codec->canWrite()) ? codec->name : nullptr;
}

bool NtImageCodecs::encode(const QImage &image, const QByteArray &name, int quality, QByteArray *out) {
    return !image.isNull() && ::encode(image, codecForName(name), quality, out);
}

/*!
    Constructs an image from the file \a fileName. If the file cannot be read or is not an image that Nt knows, the
    image is null. The \a format names the format of a file that has no signature, as load() says.

    \sa load(), isNull()
*/
QImage::QImage(const QString &fileName, const char *format) { load(fileName, format); }

namespace {

// The image in `data`, of the format its signature gives, else the one `hint` names; an SVG document is drawn at its
// own size when the program links Nt SVG.
QImage loadImage(QByteArrayView data, const QByteArray &hint) {
    const auto *bytes = reinterpret_cast<const uchar *>(data.constData());
    const auto size = static_cast<std::size_t>(data.size());
    QImage image = NtImageCodecs::decode(bytes, size, hint);
    if (image.isNull() && NtImageCodecs::looksLikeSvg(bytes, size))
        image = NtImageCodecs::renderVectorImage(data.toByteArray(), QSize());
    return image;
}

} // namespace

/*!
    Loads the image in the file \a fileName and returns \c true if it succeeded; otherwise returns \c false and leaves
    the image null.

    The format is found from the contents of the file. The formats without a signature, TGA and WBMP, are read when
    \a format names them or, if \a format is \c nullptr, when the suffix of the file does.
    QImageReader::supportedImageFormats() lists the formats: PNG, BMP, GIF, ICO, CUR, PBM, PGM, PPM, XBM and XPM, as in Qt GUI; TIFF, ICNS, TGA and WBMP, as
    in Qt Image Formats; JPEG when Nt GUI is built with libjpeg and WebP when the system has libwebp; and SVG (drawn at
    the document's own size) when the program links Nt SVG.

    PNG files of every color type, bit depth and interlacing load, with transparency. JPEG files, including
    progressive and CMYK ones, load as opaque images. A file of several images, such as an animated GIF or a TIFF file
    of several pages, gives its first; QImageReader reads the others. Images without transparency load as
    Format_RGB32 and the others as Format_ARGB32.

    \sa save(), loadFromData()
*/
bool QImage::load(const QString &fileName, const char *format) {
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        *this = QImage();
        return false;
    }
    *this = loadImage(QByteArrayView(file.readAll()), format ? QByteArray(format) : suffixOf(fileName));
    return !isNull();
}

/*!
    \overload

    Loads the image from \a device, which must be open for reading, and reads it to its end. The \a format names the
    format of data that has no signature.
*/
bool QImage::load(QIODevice *device, const char *format) {
    if (!device || !device->isReadable()) {
        *this = QImage();
        return false;
    }
    const QByteArray bytes = device->readAll();
    return loadFromData(QByteArrayView(bytes), format);
}

/*!
    Loads the image from the \a len bytes at \a data and returns \c true if it succeeded. The \a format names the
    format of data that has no signature, as in load().
*/
bool QImage::loadFromData(const uchar *data, int len, const char *format) {
    return loadFromData(QByteArrayView(reinterpret_cast<const char *>(data), len), format);
}

/*!
    \overload

    Loads the image from \a data, of the \a format when the data has no signature.
*/
bool QImage::loadFromData(QByteArrayView data, const char *format) {
    *this = loadImage(data, format ? QByteArray(format) : QByteArray());
    return !isNull();
}

/*!
    Returns an image loaded from the \a size bytes at \a data, or a null image if they are not a supported image. The
    \a format names the format of data that has no signature.

    \sa loadFromData()
*/
QImage QImage::fromData(const uchar *data, int size, const char *format) {
    QImage image;
    image.loadFromData(data, size, format);
    return image;
}

/*!
    \overload

    Returns an image loaded from \a data.
*/
QImage QImage::fromData(QByteArrayView data, const char *format) {
    QImage image;
    image.loadFromData(data, format);
    return image;
}

/*!
    Saves the image to the file \a fileName and returns \c true if it succeeded. The \a format names the format, in
    any case, such as \c "PNG" or \c "jpg"; if it is \c nullptr, the suffix of the file name decides.
    QImageWriter::supportedImageFormats() lists the formats: BMP, ICO, PBM, PGM, PPM, XBM, XPM, TIFF and WBMP; PNG and
    ICNS when Nt GUI is built with zlib; JPEG when it is built with libjpeg; and WebP when the system has libwebp.

    The \a quality is between 0 and 100, or -1 for the default. For JPEG and WebP, 100 is the best quality and the
    largest file, and WebP is lossless at 100. For PNG, 0 is the strongest compression and 100 stores the pixels
    without it. The other formats ignore it.

    PNG, ICO, ICNS, TIFF, WebP and XPM files keep the alpha channel; the others drop it.

    \sa load()
*/
bool QImage::save(const QString &fileName, const char *format, int quality) const {
    const NtImageCodecs::Codec *codec = NtImageCodecs::codecForName(format ? QByteArray(format) : suffixOf(fileName));
    QByteArray bytes;
    if (isNull() || !encode(*this, codec, quality, &bytes))
        return false;
    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    return file.write(bytes) == bytes.size();
}

/*!
    \overload

    Writes the image to \a device, which must be open for writing. The \a format must be given.
*/
bool QImage::save(QIODevice *device, const char *format, int quality) const {
    if (!device || !device->isWritable() || !format)
        return false;
    QByteArray bytes;
    if (isNull() || !encode(*this, NtImageCodecs::codecForName(QByteArray(format)), quality, &bytes))
        return false;
    return device->write(bytes) == bytes.size();
}
