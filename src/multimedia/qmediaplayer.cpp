// MIT License - see LICENSE
#include <QtMultimedia/qaudiooutput.h>
#include <QtMultimedia/qvideosink.h>
#include <QtMultimedia/qaudiosink.h>
#include <QtMultimedia/qmediaformat.h>
#include <QtMultimedia/qmediaplayer.h>

#include "qwavedecoder_p.h"
#ifdef NT_HAVE_FFMPEG
#include "qmediaplayer_ffmpeg_p.h"
#endif

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qfile.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

#include <algorithm>

using QtMultimediaPrivate::WaveInfo;
using QtMultimediaPrivate::WaveReader;

class QMediaPlayerPrivate {
public:
    explicit QMediaPlayerPrivate(QMediaPlayer *owner) : q(owner) {
        timer.setInterval(50);
        QObject::connect(&timer, &QTimer::timeout, q, [this] { tick(); });
    }

    ~QMediaPlayerPrivate() { teardown(); }

    QIODevice *media() const { return file ? static_cast<QIODevice *>(file.get()) : sourceDevice.data(); }

    void setState(QMediaPlayer::PlaybackState s) {
        if (state == s)
            return;
        const bool wasPlaying = state == QMediaPlayer::PlayingState;
        state = s;
        emit q->playbackStateChanged(s);
        if (wasPlaying != (s == QMediaPlayer::PlayingState))
            emit q->playingChanged(s == QMediaPlayer::PlayingState);
    }

    void setStatus(QMediaPlayer::MediaStatus s) {
        if (status == s)
            return;
        status = s;
        emit q->mediaStatusChanged(s);
    }

    void setError(QMediaPlayer::Error e, const QString &message) {
        error = e;
        errorString = message;
        emit q->errorChanged();
        if (e != QMediaPlayer::NoError)
            emit q->errorOccurred(e, message);
    }

    void setPositionValue(qint64 ms) {
        if (ms == position)
            return;
        position = ms;
        emit q->positionChanged(ms);
    }

    // Stops the sink or the clock, throwing away what is queued.
    void teardown() {
        timer.stop();
        if (QAudioSink *s = sink.release()) {
            QObject::disconnect(s, nullptr, q, nullptr);
            s->reset();
            s->deleteLater(); // this may be inside the sink's own signal
        }
        rateReader.reset();
        reader.reset();
        clockRunning = false;
#ifdef NT_HAVE_FFMPEG
        if (engine)
            engine->stop();
#endif
    }

    bool usesEngine() const {
#ifdef NT_HAVE_FFMPEG
        return engine != nullptr;
#else
        return false;
#endif
    }

    qint64 durationMs() const {
#ifdef NT_HAVE_FFMPEG
        if (engine)
            return engine->durationMs();
#endif
        return info.durationMs();
    }

    bool hasVideo() const {
#ifdef NT_HAVE_FFMPEG
        return engine && engine->hasVideo();
#else
        return false;
#endif
    }

    bool hasAudio() const {
#ifdef NT_HAVE_FFMPEG
        if (engine)
            return engine->hasAudio();
#endif
        return loaded;
    }

    // The sink that frames go to: the video output itself, or the sink it keeps as a child (QVideoWidget,
    // QGraphicsVideoItem).
    QVideoSink *resolvedSink() const {
        QObject *out = videoOutput.data();
        if (!out)
            return nullptr;
        if (auto *videoSink = qobject_cast<QVideoSink *>(out))
            return videoSink;
        return out->findChild<QVideoSink *>(QString(), Qt::FindDirectChildrenOnly);
    }

    // Sends the video output an empty frame when playback ends or stops, as Qt does: a VideoOutput clears, or
    // keeps the last frame if its endOfStreamPolicy asks for that.
    void clearVideoOutput() const {
        QVideoSink *videoSink = resolvedSink();
        if (videoSink && videoSink->videoFrame().isValid())
            videoSink->setVideoFrame(QVideoFrame());
    }

    // The rate playback runs at: the requested one, within what sounds useful.
    double effectiveRate() const { return std::clamp(double(rate), 0.125, 8.0); }

    // True when the device the sink pulls from has nothing more.
    bool sourceAtEnd() const { return rateReader ? rateReader->atEnd() : reader && reader->atEnd(); }

    void unload() {
        teardown();
        const bool hadAudio = hasAudio();
        const bool hadVideo = hasVideo();
        const qint64 oldDuration = durationMs();
        const bool wasSeekable = seekable;
        const bool hadMetaData = loaded;
        loaded = false;
        seekable = false;
        info = WaveInfo();
#ifdef NT_HAVE_FFMPEG
        engine.reset();
#endif
        file.reset();
        sourceDevice = nullptr;
        position = 0;
        setState(QMediaPlayer::StoppedState);
        if (oldDuration != 0)
            emit q->durationChanged(0);
        if (hadAudio)
            emit q->hasAudioChanged(false);
        if (hadVideo)
            emit q->hasVideoChanged(false);
        if (hadMetaData)
            emit q->bufferProgressChanged(0.0f);
        if (wasSeekable)
            emit q->seekableChanged(false);
        if (hadMetaData)
            emit q->metaDataChanged();
    }

    void load() {
        setStatus(QMediaPlayer::LoadingMedia);
        QIODevice *device = media();
        QString message;
        if (!device || !device->isReadable()) {
            setStatus(QMediaPlayer::InvalidMedia);
            setError(QMediaPlayer::ResourceError, QStringLiteral("the media cannot be read"));
            return;
        }
        if (!QtMultimediaPrivate::parseWave(device, &info, &message)) {
            info = WaveInfo();
#ifdef NT_HAVE_FFMPEG
            // Not WAV: FFmpeg reads it from the start.
            QString ffmpegMessage;
            if (!device->isSequential() && device->seek(0))
                engine = QtMultimediaPrivate::MediaEngine::open(device, source.fileName(), &ffmpegMessage);
            if (engine) {
                engine->setVideoSink(resolvedSink());
            } else {
                setStatus(QMediaPlayer::InvalidMedia);
                setError(QMediaPlayer::FormatError, ffmpegMessage.isEmpty() ? message : ffmpegMessage);
                return;
            }
#else
            setStatus(QMediaPlayer::InvalidMedia);
            setError(QMediaPlayer::FormatError, message);
            return;
#endif
        }
        loaded = true;
#ifdef NT_HAVE_FFMPEG
        seekable = engine ? engine->isSeekable() : !device->isSequential();
#else
        seekable = !device->isSequential();
#endif
        if (error != QMediaPlayer::NoError)
            setError(QMediaPlayer::NoError, QString());
        emit q->durationChanged(durationMs());
        if (hasAudio())
            emit q->hasAudioChanged(true);
        if (hasVideo())
            emit q->hasVideoChanged(true);
        emit q->bufferProgressChanged(1.0f);
        if (seekable)
            emit q->seekableChanged(true);
        emit q->metaDataChanged();
        setStatus(QMediaPlayer::LoadedMedia);
    }

    qint64 framesToMs(qint64 frames) const { return frames * 1000 / std::max(info.format.sampleRate(), 1); }
    qint64 msToFrames(qint64 ms) const { return ms * info.format.sampleRate() / 1000; }

    // The frames played since playback started at startFrame, counting loops.
    qint64 playedFrames() const {
        if (sink)
            return qint64(double(sink->processedUSecs()) * playingRate * info.format.sampleRate() / 1000000.0);
        if (clockRunning || clockAccumulated > 0) {
            const qint64 ms = clockAccumulated + (clockRunning ? clock.elapsed() : 0);
            return qint64(double(msToFrames(ms)) * playingRate);
        }
        return 0;
    }

    // The frames that the loops still to play hold, from startFrame; -1 for ever.
    qint64 framesToPlay() const {
        if (loops == QMediaPlayer::Infinite)
            return -1;
        return std::max<qint64>(info.frames * loops - startFrame, 0);
    }

    qint64 livePosition() const {
#ifdef NT_HAVE_FFMPEG
        if (engine)
            return engine->position();
#endif
        if (info.frames <= 0)
            return 0;
        const qint64 total = startFrame + playedFrames();
        if (loops != QMediaPlayer::Once)
            return framesToMs(total % info.frames);
        return framesToMs(std::min(total, info.frames));
    }

    bool startPlayback(qint64 ms) {
        teardown();
#ifdef NT_HAVE_FFMPEG
        if (engine) {
            const QAudioDevice device = output ? output->device() : QAudioDevice();
            const qreal volume = output && !output->isMuted() ? qreal(output->volume()) : 0.0;
            engine->start(ms, loops == QMediaPlayer::Infinite ? -1 : loops, effectiveRate(), device, volume, q);
            timer.start();
            return true;
        }
#endif
        startFrame = std::clamp<qint64>(msToFrames(ms), 0, info.frames);
        clockAccumulated = 0;
        playingRate = effectiveRate();
        if (output) {
            if (seekable && !media()->seek(info.dataOffset))
                return false;
            reader = std::make_unique<WaveReader>(media(), info);
            reader->seekFrame(startFrame);
            reader->setLoops(loops == QMediaPlayer::Infinite ? -1 : loops);
            sink = std::make_unique<QAudioSink>(output->device(), info.format);
            applyVolume();
            QObject::connect(sink.get(), &QAudioSink::stateChanged, q, [this](QtAudio::State s) { sinkState(s); });
            if (playingRate != 1.0)
                rateReader = std::make_unique<QtMultimediaPrivate::RateReader>(reader.get(), info.format, playingRate);
            sink->start(rateReader ? static_cast<QIODevice *>(rateReader.get()) : reader.get());
            if (sink->state() == QtAudio::StoppedState) {
                teardown();
                setError(QMediaPlayer::ResourceError, QStringLiteral("the audio device cannot be opened"));
                return false;
            }
        } else {
            clock.start();
            clockRunning = true;
        }
        timer.start();
        return true;
    }

    void applyVolume() {
#ifdef NT_HAVE_FFMPEG
        if (engine && output)
            engine->setVolume(output->isMuted() ? 0.0 : qreal(output->volume()));
#endif
        if (sink && output)
            sink->setVolume(output->isMuted() ? 0.0 : qreal(output->volume()));
    }

    void sinkState(QtAudio::State s) {
        if (!sink)
            return;
        if (s == QtAudio::IdleState && sink->error() == QtAudio::NoError && sourceAtEnd()) {
            // Not from inside the sink's signal, which may come from inside start().
            QTimer::singleShot(0, q, [this, which = QPointer<QAudioSink>(sink.get())] {
                if (which && which == sink.get() && sink->state() == QtAudio::IdleState && sourceAtEnd())
                    endOfMedia();
            });
        } else if (s == QtAudio::StoppedState && sink->error() != QtAudio::NoError) {
            teardown();
            setState(QMediaPlayer::StoppedState);
            setError(QMediaPlayer::ResourceError, QStringLiteral("the audio device failed"));
        }
    }

    void endOfMedia() {
        if (QAudioSink *s = sink.release()) {
            QObject::disconnect(s, nullptr, q, nullptr);
            s->stop(); // lets the device play out its last samples
            s->deleteLater();
        }
        teardown();
        setPositionValue(durationMs());
        clearVideoOutput();
        setState(QMediaPlayer::StoppedState);
        setStatus(QMediaPlayer::EndOfMedia);
    }

    void tick() {
        if (state != QMediaPlayer::PlayingState)
            return;
#ifdef NT_HAVE_FFMPEG
        if (engine && engine->atEnd()) {
            endOfMedia();
            return;
        }
#endif
        if (!usesEngine() && !sink) {
            const qint64 toPlay = framesToPlay();
            if (toPlay >= 0 && playedFrames() >= toPlay) {
                endOfMedia();
                return;
            }
        }
        setPositionValue(livePosition());
    }

    // Restarts playback at, or where it is, after the output or the rate changed.
    void restart(qint64 at = -1) {
        if (state == QMediaPlayer::StoppedState)
            return;
        const bool paused = state == QMediaPlayer::PausedState;
        if (at < 0)
            at = paused ? position : livePosition();
        if (!startPlayback(at)) {
            setState(QMediaPlayer::StoppedState);
            return;
        }
        if (paused) {
            pausePlayback();
            setPositionValue(at);
        }
    }

    void pausePlayback() {
#ifdef NT_HAVE_FFMPEG
        if (engine)
            engine->pause();
#endif
        if (sink)
            sink->suspend();
        if (clockRunning) {
            clockAccumulated += clock.elapsed();
            clockRunning = false;
        }
        timer.stop();
        // The worker may finish one more write after suspend(), so hold the position from here.
        setPositionValue(livePosition());
    }

    void resumePlayback() {
        if (usesEngine()) {
#ifdef NT_HAVE_FFMPEG
            engine->resume();
#endif
        } else if (sink) {
            sink->resume();
        } else {
            clock.start();
            clockRunning = true;
        }
        timer.start();
    }

    QMediaPlayer *q;
    QUrl source;
    QPointer<QIODevice> sourceDevice;
    std::unique_ptr<QFile> file;
    WaveInfo info;
    bool loaded = false;
    bool seekable = false;
    QPointer<QAudioOutput> output;
    QPointer<QObject> videoOutput;
    QMediaPlayer::PlaybackState state = QMediaPlayer::StoppedState;
    QMediaPlayer::MediaStatus status = QMediaPlayer::NoMedia;
    QMediaPlayer::Error error = QMediaPlayer::NoError;
    QString errorString;
    qint64 position = 0;
    qreal rate = 1.0;
    int loops = QMediaPlayer::Once;
    qint64 startFrame = 0;
    std::unique_ptr<WaveReader> reader;
    std::unique_ptr<QtMultimediaPrivate::RateReader> rateReader;
    double playingRate = 1.0;
    std::unique_ptr<QAudioSink> sink;
    QElapsedTimer clock;
    bool clockRunning = false;
    qint64 clockAccumulated = 0;
    QTimer timer;
#ifdef NT_HAVE_FFMPEG
    std::unique_ptr<QtMultimediaPrivate::MediaEngine> engine;
#endif
};

/*!
    \class QMediaPlayer
    \inmodule NtMultimedia
    \brief The QMediaPlayer class plays audio and video files.

    Set a source and an audio output, then play():

    \code
    auto *player = new QMediaPlayer(qApp);
    auto *output = new QAudioOutput(qApp);
    output->setVolume(0.5f);
    player->setAudioOutput(output);
    QObject::connect(player, &QMediaPlayer::positionChanged, [player](qint64 position) {
        std::printf("\r%lld / %lld ms", static_cast<long long>(position), static_cast<long long>(player->duration()));
        std::fflush(stdout);
    });
    QObject::connect(player, &QMediaPlayer::mediaStatusChanged, [](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia)
            QCoreApplication::quit();
    });
    player->setSource(QUrl::fromLocalFile(file));
    player->play();
    \endcode

    The player reads the file as it plays, so long files take little memory. position() moves
    while it plays, and positionChanged() reports it about every 50 ms. At the end the playback
    state becomes StoppedState and the media status EndOfMedia, unless setLoops() asked for more.

    Without an audio output the player plays silently: the position still moves in real time.

    Set a QVideoSink, QVideoWidget or QGraphicsVideoItem with setVideoOutput() to show the video.

    \differences
    What can be played depends on how Nt was built. With FFmpeg (\c{-DNT_MULTIMEDIA_FFMPEG}, on by default
    where FFmpeg's development files are found), the player plays what FFmpeg decodes: video goes to the video
    output's QVideoSink, and audio is resampled to the audio output's device. On Linux video is decoded with
    VA-API where the GPU can decode it, and the frames are copied back to memory as \c Format_NV12; otherwise it
    is decoded in software as \c Format_YUV420P. Any VA-API failure, at the start or while playing, falls back to
    software. The environment variable \c NT_MEDIA_HWDECODE chooses: \c auto (the default) or \c vaapi try
    VA-API (\c vaapi warns when it cannot be used), \c none decodes in software; \c NT_MEDIA_VAAPI_DEVICE names
    the device (the first \c{/dev/dri/renderD*} by default). The \c nt.multimedia logging category says which
    decoder plays each source. The audio output is the clock that frames are shown by; without an audio output, or when its
    device cannot be opened, the picture plays by the wall clock and nothing is heard. Late frames are dropped.
    Without FFmpeg (and on Android) only WAV files play: 8, 16, 24 or 32-bit integer samples or 32 or 64-bit
    floating point samples, up to 8 channels; other formats give FormatError and hasVideo() is always \c false.
    WAV files are played by Nt itself in both builds. The playback rate changes the pitch with the speed, as a
    tape does. setLoops() takes effect at the next play() or seek. There are no tracks, subtitles,
    \c bufferedTimeRange() or \c setActiveAudioTrack(). Local files, resources
    (\c{qrc:/} or \c{:/}) and devices given to setSourceDevice() can be played, not network URLs or streams;
    FFmpeg reads only devices that are not sequential.
    \enddifferences

    \sa QAudioOutput, QSoundEffect
*/

/*!
    \enum QMediaPlayer::PlaybackState

    \value StoppedState Not playing; play() starts from the position, or from the beginning after
        the end.
    \value PlayingState Playing.
    \value PausedState Paused; play() goes on from where it paused.
*/

/*!
    \enum QMediaPlayer::MediaStatus

    \value NoMedia No source is set.
    \value LoadingMedia The source is being loaded.
    \value LoadedMedia The source is loaded and the player is stopped.
    \value StalledMedia Playback stalled waiting for data. Nt does not report this.
    \value BufferingMedia Data is being buffered while playback goes on. Nt does not report this.
    \value BufferedMedia The source is playing or paused.
    \value EndOfMedia Playback reached the end.
    \value InvalidMedia The source cannot be played; see error().
*/

/*!
    \enum QMediaPlayer::Error

    \value NoError Nothing went wrong.
    \value ResourceError The source or the audio device could not be opened.
    \value FormatError The source is not in a format the player can play.
    \value NetworkError A network error. Nt does not report this.
    \value AccessDeniedError Access to the source was denied. Nt does not report this.
*/

/*!
    \enum QMediaPlayer::Loops

    \value Infinite Play until stop() is called.
    \value Once Play once, the default.
*/

/*!
    Constructs a player with the given \a parent.
*/
QMediaPlayer::QMediaPlayer(QObject *parent) : QObject(parent), d(std::make_unique<QMediaPlayerPrivate>(this)) {}

/*!
    Destroys the player, stopping it.
*/
QMediaPlayer::~QMediaPlayer() = default;

/*!
    Returns the source being played, or an empty URL.
*/
QUrl QMediaPlayer::source() const { return d->source; }

/*!
    Returns the device given to setSourceDevice(), or \c nullptr.
*/
const QIODevice *QMediaPlayer::sourceDevice() const { return d->file ? nullptr : d->sourceDevice.data(); }

/*!
    Returns the audio output, or \c nullptr.
*/
QAudioOutput *QMediaPlayer::audioOutput() const { return d->output.data(); }

/*!
    Plays through \a output, which sets the device and volume. The player does not take ownership.
    With \c nullptr the player plays silently.
*/
void QMediaPlayer::setAudioOutput(QAudioOutput *output) {
    if (output == d->output)
        return;
    if (d->output)
        disconnect(d->output.data(), nullptr, this, nullptr);
    d->output = output;
    if (output) {
        connect(output, &QAudioOutput::volumeChanged, this, [this](float) { d->applyVolume(); });
        connect(output, &QAudioOutput::mutedChanged, this, [this](bool) { d->applyVolume(); });
        connect(output, &QAudioOutput::deviceChanged, this, [this] { d->restart(); });
        connect(output, &QObject::destroyed, this, [this] {
            d->output = nullptr; // the QAudioOutput part is already gone
            d->restart();
        });
    }
    d->restart();
    emit audioOutputChanged();
}

/*!
    Returns the object set with setVideoOutput(), or \c nullptr.
*/
QObject *QMediaPlayer::videoOutput() const { return d->videoOutput.data(); }

/*!
    Shows the video on \a output: a QVideoSink, or an object that keeps one as a direct child, such as
    QVideoWidget and QGraphicsVideoItem. The player does not take ownership, and stops writing to the sink when
    it is destroyed. With \c nullptr the video is not shown.
*/
void QMediaPlayer::setVideoOutput(QObject *output) {
    if (output == d->videoOutput)
        return;
    d->videoOutput = output;
#ifdef NT_HAVE_FFMPEG
    if (d->engine)
        d->engine->setVideoSink(d->resolvedSink());
#endif
    emit videoOutputChanged();
}

/*!
    Makes \a sink the video output; the same as setVideoOutput() with a QVideoSink.

    \sa videoSink()
*/
void QMediaPlayer::setVideoSink(QVideoSink *sink) { setVideoOutput(sink); }

/*!
    Returns the sink the video goes to: the video output if it is a QVideoSink, the sink of a QVideoWidget or
    QGraphicsVideoItem, or \c nullptr.
*/
QVideoSink *QMediaPlayer::videoSink() const { return d->resolvedSink(); }

/*!
    Returns whether the player is stopped, playing or paused.
*/
QMediaPlayer::PlaybackState QMediaPlayer::playbackState() const { return d->state; }

/*!
    Returns the status of the source.
*/
QMediaPlayer::MediaStatus QMediaPlayer::mediaStatus() const { return d->status; }

/*!
    Returns the length of the source in milliseconds, or 0 if none is loaded.
*/
qint64 QMediaPlayer::duration() const { return d->durationMs(); }

/*!
    Returns the playback position in milliseconds.
*/
qint64 QMediaPlayer::position() const { return d->state == PlayingState ? d->livePosition() : d->position; }

/*!
    Returns \c true if the source has audio; otherwise returns \c false.
*/
bool QMediaPlayer::hasAudio() const { return d->hasAudio(); }

/*!
    Returns \c true if the source has video; otherwise returns \c false. Only a build of Nt with FFmpeg plays
    video.
*/
bool QMediaPlayer::hasVideo() const { return d->hasVideo(); }

/*!
    Returns 1.0 when a source is loaded, since the player reads it as it plays, and 0.0 otherwise.
*/
float QMediaPlayer::bufferProgress() const { return d->loaded ? 1.0f : 0.0f; }

/*!
    Returns \c true if setPosition() can move in the source; otherwise returns \c false.
*/
bool QMediaPlayer::isSeekable() const { return d->seekable; }

/*!
    Returns \c true while the player plays; otherwise returns \c false.
*/
bool QMediaPlayer::isPlaying() const { return d->state == PlayingState; }

/*!
    Returns the playback rate.
*/
qreal QMediaPlayer::playbackRate() const { return d->rate; }

/*!
    Returns how many times the source plays, or Infinite.
*/
int QMediaPlayer::loops() const { return d->loops; }

/*!
    Sets how many times the source plays to \a loops, or Infinite to play until stop(). 0 is
    ignored. It takes effect at the next play().
*/
void QMediaPlayer::setLoops(int loops) {
    if (loops == 0 || loops < Infinite || loops == d->loops)
        return;
    d->loops = loops;
    emit loopsChanged();
}

/*!
    Returns the last error.
*/
QMediaPlayer::Error QMediaPlayer::error() const { return d->error; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString QMediaPlayer::errorString() const { return d->errorString; }

/*!
    Returns \c true: the player is always available.
*/
bool QMediaPlayer::isAvailable() const { return true; }

/*!
    Returns the metadata of the source: the text tags of a WAV file's \c LIST/INFO chunk, and its
    duration, file format, audio codec and audio bit rate. It is empty when no source is loaded.
*/
QMediaMetaData QMediaPlayer::metaData() const {
    if (!d->loaded)
        return QMediaMetaData();
#ifdef NT_HAVE_FFMPEG
    if (d->engine)
        return d->engine->metaData();
#endif
    QMediaMetaData data = d->info.metaData;
    data.insert(QMediaMetaData::Duration, duration());
    data.insert(QMediaMetaData::FileFormat, QVariant::fromValue(QMediaFormat::Wave));
    data.insert(QMediaMetaData::AudioCodec, QVariant::fromValue(QMediaFormat::AudioCodec::Wave));
    data.insert(QMediaMetaData::AudioBitRate, d->info.format.sampleRate() * d->info.sourceBytesPerFrame() * 8);
    return data;
}

/*!
    Starts or resumes playing. After the end, playing starts again from the beginning.
*/
void QMediaPlayer::play() {
    if (!d->loaded || d->state == PlayingState)
        return;
    if (d->state == PausedState) {
        d->resumePlayback();
        d->setState(PlayingState);
        return;
    }
    qint64 from = d->position;
    if (d->status == EndOfMedia || from >= duration())
        from = 0;
    if (!d->startPlayback(from))
        return;
    d->setPositionValue(from);
    d->setStatus(BufferedMedia);
    d->setState(PlayingState);
}

/*!
    Pauses playing. A stopped player becomes paused at its position.
*/
void QMediaPlayer::pause() {
    if (!d->loaded || d->state == PausedState)
        return;
    qint64 at = -1;
    if (d->state == StoppedState) {
        at = d->status == EndOfMedia ? 0 : d->position;
        if (!d->startPlayback(at))
            return;
        d->setStatus(BufferedMedia);
    }
    d->pausePlayback();
    if (at >= 0)
        d->setPositionValue(at);
    d->setState(PausedState);
}

/*!
    Stops playing and goes back to the beginning. The video output receives an empty frame, as it does at the
    end of the media.
*/
void QMediaPlayer::stop() {
    if (d->state == StoppedState && d->position == 0)
        return;
    d->teardown();
    d->setPositionValue(0);
    d->clearVideoOutput();
    d->setState(StoppedState);
    if (d->loaded)
        d->setStatus(LoadedMedia);
}

/*!
    Moves the playback position to \a position milliseconds, if the source is seekable.
*/
void QMediaPlayer::setPosition(qint64 position) {
    if (!d->loaded || !d->seekable)
        return;
    position = std::clamp<qint64>(position, 0, duration());
    if (d->state == StoppedState) {
        if (d->status == EndOfMedia)
            d->setStatus(LoadedMedia);
        d->setPositionValue(position);
        return;
    }
    const bool paused = d->state == PausedState;
    if (!d->startPlayback(position)) {
        d->setState(StoppedState);
        return;
    }
    if (paused)
        d->pausePlayback();
    d->setPositionValue(position);
}

/*!
    Sets the playback rate to \a rate: 2.0 plays twice as fast, 0.5 half as fast. The pitch changes
    with the speed. Playback runs at rates from 0.125 to 8.0; other rates, zero and negative ones
    among them, are stored but played at the nearest of those.
*/
void QMediaPlayer::setPlaybackRate(qreal rate) {
    if (rate == d->rate)
        return;
    const qint64 at = position();
    d->rate = rate;
    d->restart(at);
    emit playbackRateChanged(rate);
}

/*!
    Sets the source to the WAV file at \a source and loads it, stopping what is playing. An empty
    URL unloads the source.

    \sa mediaStatus(), error()
*/
void QMediaPlayer::setSource(const QUrl &source) {
    d->unload();
    d->source = source;
    emit sourceChanged(source);
    if (source.isEmpty()) {
        d->setStatus(NoMedia);
        return;
    }
    QString fileName;
    if (source.isLocalFile())
        fileName = source.toLocalFile();
    else if (source.scheme() == QLatin1String("qrc"))
        fileName = QLatin1Char(':') + source.path();
    else if (source.scheme().isEmpty())
        fileName = source.path();
    if (fileName.isEmpty()) {
        d->setStatus(InvalidMedia);
        d->setError(ResourceError, QStringLiteral("only local files and resources can be played"));
        return;
    }
    d->file = std::make_unique<QFile>(fileName);
    if (!d->file->open(QIODevice::ReadOnly)) {
        d->file.reset();
        d->setStatus(InvalidMedia);
        d->setError(ResourceError, QStringLiteral("cannot open %1").arg(fileName));
        return;
    }
    d->load();
}

/*!
    Plays the WAV data that \a device reads, stopping what is playing. \a sourceUrl names it for
    source(). The device must be open for reading and stay valid while the player uses it; it can
    be seeked only if it is not sequential.
*/
void QMediaPlayer::setSourceDevice(QIODevice *device, const QUrl &sourceUrl) {
    d->unload();
    d->source = sourceUrl;
    d->sourceDevice = device;
    emit sourceChanged(sourceUrl);
    if (!device) {
        d->setStatus(NoMedia);
        return;
    }
    d->load();
}

#include "moc_qmediaplayer.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
