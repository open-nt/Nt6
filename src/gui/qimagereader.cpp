// MIT License - see LICENSE
#include <QtGui/qimagereader.h>

#include "qimagecodecs_p.h"

#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qiodevice.h>

#include <algorithm>

/*!
    \class QImageReader
    \brief The QImageReader class reads an image from a file or a device, with its format and size known first.

    A reader opens the file or device once and keeps what it read, so the format, the size and the image itself can
    be asked for in any order:

    \code
    QImageReader reader(":/images/map.png");
    if (reader.canRead()) {
        const QSize size = reader.size();
        QImage image = reader.read();
    }
    \endcode

    A file of several images, such as an animated GIF or WebP, a TIFF file of several pages or an icon file of
    several sizes, is read one image per read(); imageCount(), nextImageDelay() and loopCount() describe the sequence.

    \differences
    The reader decodes the whole file the first time size() or imageFormat() is called, as Nt's codecs have no
    header-only path. There is no \c setClipRect(), \c setScaledClipRect(), \c setBackgroundColor(),
    \c setQuality(), \c setDecideFormatFromContent(), \c currentImageRect(), text keys, \c subType() or
    \c transformation(); scaledSize() scales the decoded image with QImage::scaled() (an SVG document is drawn again
    at that size instead), and autoTransform() is remembered but has no EXIF data to act on. The formats are those of
    QImage::load(), and SVG when the program links Nt SVG (\c Nt::Svg), which draws it; compressed SVG (\c .svgz) is
    not read. There are no image plugins: the formats are built into Nt GUI.
    \enddifferences

    \sa QImage::load()
*/

/*!
    \enum QImageReader::ImageReaderError

    Why the last read() failed.

    \value UnknownError Something else, or nothing has gone wrong yet.
    \value FileNotFoundError The file could not be opened.
    \value DeviceError The device could not be read.
    \value UnsupportedFormatError The data is not in a format the reader knows.
    \value InvalidDataError The data is in a known format but is damaged.
*/

struct QImageReader::Data {
    QIODevice *device = nullptr;
    std::unique_ptr<QFile> file; // when the reader opened the file itself
    QString fileName;
    QByteArray format;
    QSize scaledSize;
    bool autoTransform = false;
    bool loaded = false;
    bool vector = false; // an SVG document, drawn by Nt SVG at the size asked for
    QList<NtImageCodecs::Frame> frames; // every image of the file; image is the first
    int loop = 0;                       // loopCount() of an animation
    int next = 0;                       // the image read() returns next
    int current = 0;                    // the image last read, or 0
    QByteArray bytes;
    QImage image;
    ImageReaderError error = UnknownError;
    QString errorString;

    void reset() {
        loaded = false;
        vector = false;
        bytes.clear();
        image = QImage();
        frames.clear();
        loop = 0;
        next = 0;
        current = 0;
        error = UnknownError;
        errorString.clear();
    }

    // Reads the device and decodes it, once.
    bool load() {
        if (loaded)
            return !image.isNull();
        loaded = true;
        if (!device && !fileName.isEmpty()) {
            file = std::make_unique<QFile>(fileName);
            if (!file->open(QIODevice::ReadOnly)) {
                error = FileNotFoundError;
                errorString = QString::fromLatin1("Cannot open ") + fileName;
                file.reset();
                return false;
            }
            device = file.get();
        }
        if (!device || !device->isReadable()) {
            error = DeviceError;
            errorString = QString::fromLatin1("The device is not readable");
            return false;
        }
        bytes = device->readAll();
        const auto *data = reinterpret_cast<const uchar *>(bytes.constData());
        const auto size = static_cast<std::size_t>(bytes.size());
        const NtImageCodecs::Codec *codec =
            NtImageCodecs::codecToRead(data, size, format.isEmpty() ? QFileInfo(fileName).suffix().toLatin1() : format);
        if (!codec && NtImageCodecs::hasVectorImageRenderer() && NtImageCodecs::looksLikeSvg(data, size)) {
            vector = true;
            if (format.isEmpty())
                format = "svg";
            image = NtImageCodecs::renderVectorImage(bytes, QSize());
            if (image.isNull()) {
                error = InvalidDataError;
                errorString = QString::fromLatin1("Unable to read image data");
                return false;
            }
            frames.append(NtImageCodecs::Frame{image, 0});
            return true;
        }
        if (!codec) {
            error = UnsupportedFormatError;
            errorString = QString::fromLatin1("Unsupported image format");
            return false;
        }
        format = codec->name;
        if (!codec->readFrames || !codec->readFrames(data, size, &frames, &loop) || frames.isEmpty()) {
            frames.clear();
            loop = 0;
            image = codec->read(data, size);
            if (!image.isNull())
                frames.append(NtImageCodecs::Frame{image, 0});
        } else {
            image = frames.constFirst().image;
        }
        if (image.isNull()) {
            error = InvalidDataError;
            errorString = QString::fromLatin1("Unable to read image data");
            return false;
        }
        return true;
    }
};

/*!
    Constructs a reader with no device or file name.
*/
QImageReader::QImageReader() : d(std::make_unique<Data>()) {}

/*!
    Constructs a reader for \a device, which must be open for reading. The data decides the format when it has a
    signature; \a format names the format of data without one, such as TGA.
*/
QImageReader::QImageReader(QIODevice *device, const QByteArray &format) : QImageReader() {
    d->device = device;
    d->format = format.toLower();
}

/*!
    Constructs a reader for the file \a fileName (a resource path works too), with \a format as in the device
    constructor. The file is opened on the first read.
*/
QImageReader::QImageReader(const QString &fileName, const QByteArray &format) : QImageReader() {
    d->fileName = fileName;
    d->format = format.toLower();
}

/*!
    Destroys the reader, closing a file it opened itself.
*/
QImageReader::~QImageReader() = default;

/*!
    Sets the format the reader expects to \a format. The data decides what is read when it has a signature; the
    formats without one, TGA and WBMP, are read when \a format, or else the suffix of the file, names them.
*/
void QImageReader::setFormat(const QByteArray &format) { d->format = format.toLower(); }

/*!
    Returns the format of the image: the one sniffed from the data, such as \c "png", once the data has been read, or
    else the one set with setFormat(), or empty if the data is not an image the reader knows.
*/
QByteArray QImageReader::format() const {
    if (d->format.isEmpty())
        d->load();
    return d->format;
}

/*!
    Sets the device to read from to \a device, which must be open for reading, and forgets the file name and anything
    read so far.
*/
void QImageReader::setDevice(QIODevice *device) {
    d->file.reset();
    d->fileName.clear();
    d->device = device;
    d->reset();
}

/*!
    Returns the device the reader reads from, or \c nullptr if none was set and no file has been opened yet.
*/
QIODevice *QImageReader::device() const { return d->device; }

/*!
    Sets the file to read to \a fileName and forgets the device and anything read so far.
*/
void QImageReader::setFileName(const QString &fileName) {
    d->file.reset();
    d->device = nullptr;
    d->fileName = fileName;
    d->reset();
}

/*!
    Returns the file name set with setFileName() or the constructor, or an empty string.
*/
QString QImageReader::fileName() const { return d->fileName; }

/*!
    Returns the size of the image, or an invalid size if it cannot be read.
*/
QSize QImageReader::size() const { return d->load() ? d->image.size() : QSize(); }

/*!
    Returns the QImage::Format the image is decoded to, or QImage::Format_Invalid if it cannot be read.
*/
QImage::Format QImageReader::imageFormat() const { return d->load() ? d->image.format() : QImage::Format_Invalid; }

/*!
    Sets the size that read() scales the image to, to \a size. An invalid size, the default, leaves the image as it is.
*/
void QImageReader::setScaledSize(const QSize &size) { d->scaledSize = size; }

/*!
    Returns the size set with setScaledSize().
*/
QSize QImageReader::scaledSize() const { return d->scaledSize; }

/*!
    Sets whether read() applies the orientation stored in the image to \a enabled. Nt reads no orientation data,
    so the value is only remembered.
*/
void QImageReader::setAutoTransform(bool enabled) { d->autoTransform = enabled; }

/*!
    Returns the value set with setAutoTransform(); \c false by default.
*/
bool QImageReader::autoTransform() const { return d->autoTransform; }

/*!
    Returns \c true if the data is an image the reader can decode.
*/
bool QImageReader::canRead() const { return d->load(); }

/*!
    Returns \c true if the image is an animation, such as an animated GIF or WebP file, of more than one frame.

    \sa loopCount(), nextImageDelay()
*/
bool QImageReader::supportsAnimation() const {
    if (!d->load())
        return false;
    return d->frames.size() > 1 && d->format != "tiff" && d->format != "ico" && d->format != "cur" &&
           d->format != "icns";
}

/*!
    Returns the number of images in the file: the frames of an animation, the pages of a TIFF file or the sizes of an
    icon file; 1 for a file of one image, and 0 if it cannot be read.
*/
int QImageReader::imageCount() const { return d->load() ? static_cast<int>(d->frames.size()) : 0; }

/*!
    Returns the number of the image last read, from 0; 0 before the first read(), and -1 if the file cannot be read.
*/
int QImageReader::currentImageNumber() const { return d->load() ? d->current : -1; }

/*!
    Makes the next read() skip one image, and returns \c false if there is none left to skip to.
*/
bool QImageReader::jumpToNextImage() {
    if (!d->load() || d->next + 1 >= d->frames.size())
        return false;
    ++d->next;
    return true;
}

/*!
    Makes the next read() return the image numbered \a imageNumber, from 0, and returns \c false if there is no such
    image.
*/
bool QImageReader::jumpToImage(int imageNumber) {
    if (!d->load() || imageNumber < 0 || imageNumber >= d->frames.size())
        return false;
    d->next = imageNumber;
    d->current = imageNumber;
    return true;
}

/*!
    Returns how many times an animation plays: -1 for forever, 0 for once; 0 for an image that is not an animation.
*/
int QImageReader::loopCount() const { return d->load() ? d->loop : 0; }

/*!
    Returns how many milliseconds the next image of an animation is shown for, or 0 if the image is not an animation.
*/
int QImageReader::nextImageDelay() const {
    if (!d->load() || d->frames.isEmpty())
        return 0;
    // Before the first read(), the delay of the first frame; after it, of the frame last read.
    const qsizetype index = d->next == 0 ? 0 : std::min<qsizetype>(d->current, d->frames.size() - 1);
    return d->frames.at(index).delay;
}

/*!
    Reads the image and returns it, scaled to scaledSize() if that is valid, or a null image if it cannot be read;
    error() then says why.

    In a file of several images, each call reads the next, and a call after the last returns a null image. A file of
    one image gives it to every call.
*/
QImage QImageReader::read() {
    if (!d->load())
        return QImage();
    // A vector image is drawn again at the scaled size, so it stays sharp.
    if (d->vector && d->scaledSize.isValid() && !d->scaledSize.isEmpty() && d->scaledSize != d->image.size())
        return NtImageCodecs::renderVectorImage(d->bytes, d->scaledSize);
    QImage image = d->image;
    if (d->frames.size() > 1) {
        if (d->next >= d->frames.size()) {
            d->error = UnknownError;
            d->errorString = QString::fromLatin1("No more images");
            return QImage();
        }
        d->current = d->next++;
        image = d->frames.at(d->current).image;
    }
    if (d->scaledSize.isValid() && d->scaledSize != image.size())
        return image.scaled(d->scaledSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return image;
}

/*!
    \overload

    Reads the image into \a image and returns \c true if it succeeded.
*/
bool QImageReader::read(QImage *image) {
    const QImage result = read();
    if (image)
        *image = result;
    return !result.isNull();
}

/*!
    Returns why the last read failed, or UnknownError if it did not.
*/
QImageReader::ImageReaderError QImageReader::error() const { return d->error; }

/*!
    Returns a sentence about the last error, or an empty string.
*/
QString QImageReader::errorString() const { return d->errorString; }

/*!
    Returns the format of the image in the file \a fileName, sniffed from its first bytes, or an empty array if the
    file cannot be opened or is not an image the reader knows.
*/
QByteArray QImageReader::imageFormat(const QString &fileName) {
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
        return QByteArray();
    return imageFormat(&file);
}

/*!
    \overload

    Returns the format of the image that \a device holds, from the bytes at its current position, which is left where
    it was if the device supports seeking.
*/
QByteArray QImageReader::imageFormat(QIODevice *device) {
    if (!device || !device->isReadable())
        return QByteArray();
    const QByteArray head = device->peek(4096);
    const auto *data = reinterpret_cast<const uchar *>(head.constData());
    const char *sniffed = NtImageCodecs::formatOf(data, static_cast<std::size_t>(head.size()));
    if (!sniffed && NtImageCodecs::hasVectorImageRenderer() &&
        NtImageCodecs::looksLikeSvg(data, static_cast<std::size_t>(head.size())))
        return QByteArray("svg");
    return sniffed ? QByteArray(sniffed) : QByteArray();
}

/*!
    Returns the formats the reader can decode, as lower-case names, in alphabetical order: \c "bmp", \c "cur",
    \c "dib", \c "gif", \c "icns", \c "ico", \c "pbm", \c "pgm", \c "png", \c "pnm", \c "ppm", \c "tga",
    \c "tif", \c "tiff", \c "wbmp", \c "xbm" and \c "xpm"; \c "jpeg" and \c "jpg" when Nt GUI is built with libjpeg,
    on Windows, where the Windows Imaging Component reads them, or on Android 11 and later, where the system's image decoder reads JPEG; \c "webp" when the system has libwebp;
    and \c "svg" when the program links Nt SVG.
*/
QList<QByteArray> QImageReader::supportedImageFormats() {
    QList<QByteArray> formats;
    for (const NtImageCodecs::Codec *codec : NtImageCodecs::codecs()) {
        if (!codec->read || (codec->canRead && !codec->canRead()))
            continue;
        formats.append(QByteArray(codec->name));
        for (const QByteArray &alias : QByteArray(codec->aliases).split(' ')) {
            if (!alias.isEmpty())
                formats.append(alias);
        }
    }
    if (NtImageCodecs::hasVectorImageRenderer())
        formats.append(QByteArray("svg"));
    std::sort(formats.begin(), formats.end());
    return formats;
}

/*!
    Returns the MIME types of the formats in supportedImageFormats(), such as \c "image/png", in alphabetical order.
*/
QList<QByteArray> QImageReader::supportedMimeTypes() {
    QList<QByteArray> types;
    for (const NtImageCodecs::Codec *codec : NtImageCodecs::codecs()) {
        if (codec->read && (!codec->canRead || codec->canRead()) && !types.contains(QByteArray(codec->mimeType)))
            types.append(QByteArray(codec->mimeType));
    }
    if (NtImageCodecs::hasVectorImageRenderer())
        types.append(QByteArray("image/svg+xml"));
    std::sort(types.begin(), types.end());
    return types;
}
