// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtGui/qimage.h>

#include <cstddef>

// The image file formats behind QImage::load() and QImage::save(). Each reader returns a null image
// if the data is not a valid file of its format; each writer returns false if it cannot write.
namespace NtImageCodecs {

// The largest image that is read: its pixels take 256 MiB.
constexpr std::size_t kMaxPixels = (256u << 20) / 4;

// The format of the image in `data`, from its first bytes: "png", "jpeg" or "bmp", or null.
const char *formatOf(const uchar *data, std::size_t size);
// The image in `data` in whatever supported format it is, or a null image.
QImage decodeAny(const uchar *data, std::size_t size);
// The writer's name for the format named `name` ("png", "bmp", "jpg" or "jpeg", in any case): "png", "bmp" or
// "jpeg", or null if there is no writer for it in this build.
const char *writableFormat(const QByteArray &name);
// Writes `image` in the format named `name` to `out`; any QImage format is converted first. Returns false if the image
// is null, the format has no writer or the writer fails.
bool encode(const QImage &image, const QByteArray &name, int quality, QByteArray *out);

// Vector images (SVG). Nt GUI cannot depend on Nt SVG, so Nt SVG installs the renderer when the program starts, as it
// does the one QIcon uses; without Nt SVG there is none and SVG data is not an image.
// Draws the vector image `data` into an image of exactly `size`, or of the document's own size if `size` is empty;
// a null image if `data` is not a valid vector image.
using VectorImageRenderer = QImage (*)(const QByteArray &data, const QSize &size);
void setVectorImageRenderer(VectorImageRenderer renderer);
// True if a vector image renderer is installed.
bool hasVectorImageRenderer();
// True if `data` starts like an SVG document: "<svg" within its first 4 KiB, after any XML declaration and comments.
bool looksLikeSvg(const uchar *data, std::size_t size);
// The vector image `data` drawn as setVectorImageRenderer() says; a null image if there is no renderer.
QImage renderVectorImage(const QByteArray &data, const QSize &size);

// One image of a file that holds several, such as a frame of an animated GIF or a page of a TIFF file.
struct Frame {
    QImage image;
    int delay = 0; // milliseconds to show it before the next, for animations; 0 otherwise
};

// A file format. Readers return a null image if the data is not a valid file of the format; writers return false if
// they cannot write. A writer gets the image as Format_RGB32, Format_ARGB32 or Format_ARGB32_Premultiplied.
struct Codec {
    const char *name;     // the canonical name, in lower case: "png"
    const char *aliases;  // other names, separated by spaces: "jpg", or ""
    const char *mimeType; // "image/png"
    // True if `data` starts like a file of the format. Null for formats with no reliable signature (TGA, WBMP),
    // which are read only when the name or the file suffix asks for them.
    bool (*probe)(const uchar *data, std::size_t size);
    QImage (*read)(const uchar *data, std::size_t size); // null: no reader
    // All the images of the file and, for animations, how many times to loop (-1 forever, 0 once). Null if the
    // format holds one image.
    bool (*readFrames)(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount);
    bool (*write)(const QImage &image, QByteArray *out, int quality); // null: no writer
    bool (*canRead)();                                                // null: always, when there is a reader
    bool (*canWrite)();                                               // null: always, when there is a writer
};

// Every format, in the order their signatures are tried.
const QList<const Codec *> &codecs();
// The format named `name` (its name or an alias, in any case), or null.
const Codec *codecForName(const QByteArray &name);
// The format whose signature `data` starts with, or null.
const Codec *codecForData(const uchar *data, std::size_t size);
// The format to read `data` with: by its signature, or else the one named `hint` (a format name or a file suffix) if
// that format has no signature; null if neither gives a readable format.
const Codec *codecToRead(const uchar *data, std::size_t size, const QByteArray &hint);
// The image in `data`, found as codecToRead() does, or a null image.
QImage decode(const uchar *data, std::size_t size, const QByteArray &hint);

// Little helpers for the readers.
inline quint16 le16(const uchar *p) { return static_cast<quint16>(p[0] | (p[1] << 8)); }
inline quint32 le32(const uchar *p) {
    return static_cast<quint32>(p[0]) | (static_cast<quint32>(p[1]) << 8) | (static_cast<quint32>(p[2]) << 16) |
           (static_cast<quint32>(p[3]) << 24);
}
inline quint16 be16(const uchar *p) { return static_cast<quint16>((p[0] << 8) | p[1]); }
inline quint32 be32(const uchar *p) {
    return (static_cast<quint32>(p[0]) << 24) | (static_cast<quint32>(p[1]) << 16) | (static_cast<quint32>(p[2]) << 8) |
           static_cast<quint32>(p[3]);
}
// True if an image of `width` x `height` may be read: both positive and at most kMaxPixels pixels.
inline bool sizeAllowed(qint64 width, qint64 height) {
    return width > 0 && height > 0 && width <= 0x7fffffff && height <= 0x7fffffff &&
           static_cast<quint64>(width) <= kMaxPixels / static_cast<quint64>(height);
}

QImage readPng(const uchar *data, std::size_t size);
bool writePng(const QImage &image, QByteArray *out, int quality);

QImage readBmp(const uchar *data, std::size_t size);
bool writeBmp(const QImage &image, QByteArray *out);

QImage readJpeg(const uchar *data, std::size_t size);
// Whether readJpeg() can decode: with libjpeg, or on Android when its image decoder is there (Android 11 on).
bool canReadJpeg();
bool writeJpeg(const QImage &image, QByteArray *out, int quality);

// Qt GUI's other formats.
bool probeGif(const uchar *data, std::size_t size);
QImage readGif(const uchar *data, std::size_t size);
bool readGifFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount);

bool probeIco(const uchar *data, std::size_t size);
bool probeCur(const uchar *data, std::size_t size);
QImage readIco(const uchar *data, std::size_t size); // also reads CUR
bool readIcoFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount);
bool writeIco(const QImage &image, QByteArray *out, int quality);

bool probePbm(const uchar *data, std::size_t size); // P1, P4
bool probePgm(const uchar *data, std::size_t size); // P2, P5
bool probePpm(const uchar *data, std::size_t size); // P3, P6
QImage readPnm(const uchar *data, std::size_t size);
bool writePbm(const QImage &image, QByteArray *out, int quality);
bool writePgm(const QImage &image, QByteArray *out, int quality);
bool writePpm(const QImage &image, QByteArray *out, int quality);

bool probeXbm(const uchar *data, std::size_t size);
QImage readXbm(const uchar *data, std::size_t size);
bool writeXbm(const QImage &image, QByteArray *out, int quality);

bool probeXpm(const uchar *data, std::size_t size);
QImage readXpm(const uchar *data, std::size_t size);
bool writeXpm(const QImage &image, QByteArray *out, int quality);

// Qt Image Formats.
QImage readTga(const uchar *data, std::size_t size);

QImage readWbmp(const uchar *data, std::size_t size);
bool writeWbmp(const QImage &image, QByteArray *out, int quality);

bool probeTiff(const uchar *data, std::size_t size);
QImage readTiff(const uchar *data, std::size_t size);
bool readTiffFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount);
bool writeTiff(const QImage &image, QByteArray *out, int quality);

bool probeIcns(const uchar *data, std::size_t size);
QImage readIcns(const uchar *data, std::size_t size);
bool readIcnsFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount);
bool writeIcns(const QImage &image, QByteArray *out, int quality);

bool probeWebp(const uchar *data, std::size_t size);
QImage readWebp(const uchar *data, std::size_t size);
bool readWebpFrames(const uchar *data, std::size_t size, QList<Frame> *frames, int *loopCount);
bool writeWebp(const QImage &image, QByteArray *out, int quality);
// Whether WebP can be read and written: with libwebp.
bool canReadWebp();

} // namespace NtImageCodecs
