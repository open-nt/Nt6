// MIT License - see LICENSE
#include <QtGui/qmovie.h>

#include <QtCore/qiodevice.h>
#include <QtGui/qpainter.h>

#include <algorithm>

/*!
    \class QMovie
    \brief The QMovie class plays an animated image, such as an animated GIF or WebP file.

    A movie reads its frames with QImageReader and shows them one after the other, each for the time the file gives
    it, as many times as the file asks. Show it in a QLabel with QLabel::setMovie(), or draw currentPixmap() whenever
    updated() is emitted:

    \code
    auto *movie = new QMovie(":/animations/spinner.gif", QByteArray(), this);
    label->setMovie(movie);
    movie->start();
    \endcode

    A file of one image is a movie of one frame. setSpeed() plays faster or slower; setPaused() holds the current
    frame.

    \differences
    The frames are decoded when the movie is first started or asked about, and all are kept, whatever cacheMode()
    says. Frames are always whole: updated() gives the rectangle of the whole frame.
    \enddifferences

    \sa QImageReader, QLabel::setMovie()
*/

/*!
    \enum QMovie::MovieState
    The state of a movie.
    \value NotRunning The movie is not playing: it has not started, has been stopped or has finished.
    \value Paused The movie holds its current frame.
    \value Running The movie is playing.
*/

/*!
    \enum QMovie::CacheMode
    Whether the movie keeps its frames.
    \value CacheNone Frames are not kept. Nt keeps them anyway.
    \value CacheAll Every frame is kept, so the movie can jump to any frame.
*/

/*!
    Constructs a movie with the given \a parent and nothing to play.
*/
QMovie::QMovie(QObject *parent) : QObject(parent) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &QMovie::advance);
}

/*!
    Constructs a movie with the given \a parent that plays the image in \a device, which must be open for reading. The
    \a format names the format when the data has no signature.
*/
QMovie::QMovie(QIODevice *device, const QByteArray &format, QObject *parent) : QMovie(parent) {
    m_device = device;
    m_format = format;
}

/*!
    Constructs a movie with the given \a parent that plays the file \a fileName, a resource path or a file. The
    \a format names the format when the data has no signature.
*/
QMovie::QMovie(const QString &fileName, const QByteArray &format, QObject *parent) : QMovie(parent) {
    m_fileName = fileName;
    m_format = format;
}

/*!
    Destroys the movie.
*/
QMovie::~QMovie() = default;

/*!
    Returns the formats a movie can play: those of QImageReader::supportedImageFormats().
*/
QList<QByteArray> QMovie::supportedFormats() { return QImageReader::supportedImageFormats(); }

/*!
    Sets the device to play to \a device, which must be open for reading, and stops the movie.
*/
void QMovie::setDevice(QIODevice *device) {
    stop();
    m_device = device;
    m_fileName.clear();
    unload();
}

/*!
    Returns the device the movie plays, or \c nullptr if it plays a file or nothing.
*/
QIODevice *QMovie::device() const { return m_device; }

/*!
    Sets the file to play to \a fileName and stops the movie.
*/
void QMovie::setFileName(const QString &fileName) {
    stop();
    m_fileName = fileName;
    m_device = nullptr;
    unload();
}

/*!
    Returns the file the movie plays, or an empty string.
*/
QString QMovie::fileName() const { return m_fileName; }

/*!
    Sets the format of the data to \a format, for data without a signature.
*/
void QMovie::setFormat(const QByteArray &format) { m_format = format; }

/*!
    Returns the format of the movie: the one found in the data once it has been read, else the one set.
*/
QByteArray QMovie::format() const { return m_format; }

/*!
    Sets the color the frames are drawn on to \a color. An invalid color, the default, keeps their transparency.
*/
void QMovie::setBackgroundColor(const QColor &color) {
    m_background = color;
    unload();
}

/*!
    Returns the color the frames are drawn on, or an invalid color.
*/
QColor QMovie::backgroundColor() const { return m_background; }

/*!
    Returns the state of the movie.
*/
QMovie::MovieState QMovie::state() const { return m_state; }

/*!
    Returns the rectangle of the current frame, or an empty rectangle before the first.
*/
QRect QMovie::frameRect() const { return m_image.isNull() ? QRect() : QRect(QPoint(0, 0), m_image.size()); }

/*!
    Returns the current frame, or a null image before the first.
*/
QImage QMovie::currentImage() const { return m_image; }

/*!
    Returns the current frame as a pixmap, or a null pixmap before the first.
*/
QPixmap QMovie::currentPixmap() const { return QPixmap::fromImage(m_image); }

/*!
    Returns \c true if the movie has something it can play.
*/
bool QMovie::isValid() const { return load(); }

/*!
    Returns why the movie could not be read, or QImageReader::UnknownError if it could.
*/
QImageReader::ImageReaderError QMovie::lastError() const { return m_error; }

/*!
    Returns a sentence about why the movie could not be read, or an empty string.
*/
QString QMovie::lastErrorString() const { return m_errorString; }

/*!
    Shows the frame numbered \a frameNumber, from 0, and returns \c true; returns \c false if there is no such frame.
*/
bool QMovie::jumpToFrame(int frameNumber) {
    if (!load() || frameNumber < 0 || frameNumber >= m_frames.size())
        return false;
    showFrame(frameNumber);
    if (m_state == Running)
        scheduleNext();
    return true;
}

/*!
    Returns how many times the movie loops before it finishes: -1 for forever, 0 to play once.
*/
int QMovie::loopCount() const { return load() ? m_loopCount : 0; }

/*!
    Returns the number of frames, or 0 if the movie cannot be read.
*/
int QMovie::frameCount() const { return load() ? static_cast<int>(m_frames.size()) : 0; }

/*!
    Returns how many milliseconds the current frame is shown for, at the speed of the movie.
*/
int QMovie::nextFrameDelay() const {
    if (m_current < 0 || m_current >= m_delays.size())
        return 0;
    return m_delays.at(m_current) * 100 / std::max(1, m_speed);
}

/*!
    Returns the number of the current frame, from 0, or -1 before the first.
*/
int QMovie::currentFrameNumber() const { return m_current; }

/*!
    Returns the speed of the movie, in percent of the speed the file gives; 100 by default.
*/
int QMovie::speed() const { return m_speed; }

/*!
    Sets the speed of the movie to \a percentSpeed percent of the speed the file gives: 200 plays twice as fast.
*/
void QMovie::setSpeed(int percentSpeed) { m_speed = std::max(1, percentSpeed); }

/*!
    Returns the size the frames are scaled to, or an invalid size if they are not scaled.
*/
QSize QMovie::scaledSize() { return m_scaledSize; }

/*!
    Sets the size the frames are scaled to, to \a size. An invalid size leaves them as they are.
*/
void QMovie::setScaledSize(const QSize &size) {
    m_scaledSize = size;
    unload();
}

/*!
    Returns the cache mode set with setCacheMode().
*/
QMovie::CacheMode QMovie::cacheMode() const { return m_cacheMode; }

/*!
    Sets the cache mode to \a mode. Nt keeps every frame whatever the mode.
*/
void QMovie::setCacheMode(CacheMode mode) { m_cacheMode = mode; }

/*!
    Starts the movie from its first frame, or does nothing if it is already running. A paused movie goes on from its
    current frame. If the file cannot be read, error() is emitted.
*/
void QMovie::start() {
    if (m_state == Running)
        return;
    if (m_state == Paused) {
        setPaused(false);
        return;
    }
    if (!load()) {
        emit error(m_error);
        return;
    }
    m_loopsDone = 0;
    showFrame(0);
    setState(Running);
    emit started();
    scheduleNext();
}

/*!
    Shows the next frame, and returns \c false if the movie has none to show.
*/
bool QMovie::jumpToNextFrame() {
    if (!load() || m_frames.isEmpty())
        return false;
    if (m_current + 1 >= m_frames.size())
        return false;
    showFrame(m_current + 1);
    return true;
}

/*!
    Pauses the movie if \a paused is \c true, holding its current frame, and goes on playing if it is \c false.
*/
void QMovie::setPaused(bool paused) {
    if (paused && m_state == Running) {
        m_timer.stop();
        setState(Paused);
    } else if (!paused && m_state == Paused) {
        setState(Running);
        scheduleNext();
    }
}

/*!
    Stops the movie. The current frame stays; start() plays from the first frame again.
*/
void QMovie::stop() {
    m_timer.stop();
    if (m_state != NotRunning)
        setState(NotRunning);
}

bool QMovie::load() const {
    if (m_loaded)
        return m_valid;
    m_loaded = true;
    QImageReader reader;
    if (m_device)
        reader.setDevice(m_device);
    else
        reader.setFileName(m_fileName);
    reader.setFormat(m_format);
    if (m_scaledSize.isValid())
        reader.setScaledSize(m_scaledSize);
    const int count = reader.imageCount();
    m_loopCount = reader.loopCount();
    for (int i = 0; i < count; ++i) {
        QImage frame = reader.read();
        if (frame.isNull())
            break;
        if (m_background.isValid()) {
            QImage onColor(frame.size(), QImage::Format_RGB32);
            onColor.fill(m_background);
            QPainter painter(&onColor);
            painter.drawImage(0, 0, frame);
            painter.end();
            frame = onColor;
        }
        m_frames.append(frame);
        m_delays.append(reader.nextImageDelay());
    }
    m_error = reader.error();
    m_errorString = reader.errorString();
    m_valid = !m_frames.isEmpty();
    if (m_valid) {
        m_format = reader.format();
        m_error = QImageReader::UnknownError;
        m_errorString.clear();
    }
    return m_valid;
}

void QMovie::unload() {
    m_loaded = false;
    m_valid = false;
    m_frames.clear();
    m_delays.clear();
    m_current = -1;
}

void QMovie::setState(MovieState state) {
    m_state = state;
    emit stateChanged(state);
}

void QMovie::showFrame(int frameNumber) {
    const QSize before = m_image.size();
    m_current = frameNumber;
    m_image = m_frames.at(frameNumber);
    if (m_image.size() != before)
        emit resized(m_image.size());
    emit updated(frameRect());
    emit frameChanged(frameNumber);
}

void QMovie::scheduleNext() {
    // A frame with no delay of its own is shown for a tenth of a second, as browsers do.
    const int delay = m_delays.value(m_current) > 0 ? m_delays.value(m_current) : 100;
    m_timer.start(std::max(1, delay * 100 / m_speed));
}

void QMovie::advance() {
    if (m_state != Running)
        return;
    if (m_current + 1 < m_frames.size()) {
        showFrame(m_current + 1);
        scheduleNext();
        return;
    }
    // The end of a loop: once more, or finished.
    ++m_loopsDone;
    if (m_frames.size() > 1 && (m_loopCount < 0 || m_loopsDone <= m_loopCount)) {
        showFrame(0);
        scheduleNext();
        return;
    }
    setState(NotRunning);
    emit finished();
}

#include "moc_qmovie.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
