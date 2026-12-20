// MIT License - see LICENSE
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qimagereader.h>
#include <QtGui/qpixmap.h>

class QIODevice;

class QMovie : public QObject {
    Q_OBJECT
    Q_PROPERTY(int speed READ speed WRITE setSpeed)
    Q_PROPERTY(CacheMode cacheMode READ cacheMode WRITE setCacheMode)
public:
    enum MovieState { NotRunning, Paused, Running };
    Q_ENUM(MovieState)
    enum CacheMode { CacheNone, CacheAll };
    Q_ENUM(CacheMode)

    explicit QMovie(QObject *parent = nullptr);
    explicit QMovie(QIODevice *device, const QByteArray &format = QByteArray(), QObject *parent = nullptr);
    explicit QMovie(const QString &fileName, const QByteArray &format = QByteArray(), QObject *parent = nullptr);
    ~QMovie() override;

    static QList<QByteArray> supportedFormats();

    void setDevice(QIODevice *device);
    QIODevice *device() const;
    void setFileName(const QString &fileName);
    QString fileName() const;
    void setFormat(const QByteArray &format);
    QByteArray format() const;
    void setBackgroundColor(const QColor &color);
    QColor backgroundColor() const;

    MovieState state() const;
    QRect frameRect() const;
    QImage currentImage() const;
    QPixmap currentPixmap() const;
    bool isValid() const;
    QImageReader::ImageReaderError lastError() const;
    QString lastErrorString() const;

    bool jumpToFrame(int frameNumber);
    int loopCount() const;
    int frameCount() const;
    int nextFrameDelay() const;
    int currentFrameNumber() const;
    int speed() const;
    QSize scaledSize();
    void setScaledSize(const QSize &size);
    CacheMode cacheMode() const;
    void setCacheMode(CacheMode mode);

public slots:
    void start();
    bool jumpToNextFrame();
    void setPaused(bool paused);
    void stop();
    void setSpeed(int percentSpeed);

signals:
    /*!
        This signal is emitted when start() starts the movie.
    */
    void started() { emitSignal(&QMovie::started); }
    /*!
        This signal is emitted when the frame changes to one of another size, \a size.
    */
    void resized(const QSize &size) { emitSignal(&QMovie::resized, size); }
    /*!
        This signal is emitted when the current frame changes; \a rect is the part of the frame to draw again.
    */
    void updated(const QRect &rect) { emitSignal(&QMovie::updated, rect); }
    /*!
        This signal is emitted when the state of the movie changes to \a state.
    */
    void stateChanged(QMovie::MovieState state) { emitSignal(&QMovie::stateChanged, state); }
    /*!
        This signal is emitted when the file cannot be read, with the reader's \a error.
    */
    void error(QImageReader::ImageReaderError error) { emitSignal(&QMovie::error, error); }
    /*!
        This signal is emitted when the movie has played its last loop.
    */
    void finished() { emitSignal(&QMovie::finished); }
    /*!
        This signal is emitted when the current frame changes to \a frameNumber.
    */
    void frameChanged(int frameNumber) { emitSignal(&QMovie::frameChanged, frameNumber); }

private:
    bool load() const;
    void unload();
    void setState(MovieState state);
    void showFrame(int frameNumber);
    void scheduleNext();
    void advance();

    QIODevice *m_device = nullptr;
    QString m_fileName;
    mutable QByteArray m_format;
    QColor m_background;
    QSize m_scaledSize;
    CacheMode m_cacheMode = CacheNone;
    int m_speed = 100;
    MovieState m_state = NotRunning;
    mutable bool m_loaded = false;
    mutable bool m_valid = false;
    mutable QList<QImage> m_frames;
    mutable QList<int> m_delays;
    mutable int m_loopCount = 0;
    int m_loopsDone = 0;
    int m_current = -1;
    QImage m_image;
    mutable QImageReader::ImageReaderError m_error = QImageReader::UnknownError;
    mutable QString m_errorString;
    QTimer m_timer;
};
