// MIT License - see LICENSE
//
// The FFmpeg part of QMediaPlayer, built when Nt is configured with FFmpeg (NT_HAVE_FFMPEG). FFmpeg is linked
// dynamically; nothing of it shows in this header.
//
// A MediaEngine holds one opened source. start() begins playing at a position: a worker thread demuxes and decodes,
// putting video frames in a short queue and audio samples, already in the output device's format, in a ring that a
// QAudioSink reads on the player's thread. A timer on the player's thread shows each frame on the video sink when
// the clock reaches it: the audio sink's progress when there is audio to play, otherwise the wall clock. Only the
// player's thread touches the video sink, through a QPointer, so a sink that is destroyed is never written to.
#pragma once

#include <QtCore/qglobal.h>
#include <QtCore/qstring.h>
#include <QtMultimedia/qaudiodevice.h>
#include <QtMultimedia/qmediametadata.h>

#include <memory>

class QIODevice;
class QObject;
class QVideoSink;

namespace QtMultimediaPrivate {

class MediaEnginePrivate;

class MediaEngine {
public:
    ~MediaEngine();
    MediaEngine(const MediaEngine &) = delete;
    MediaEngine &operator=(const MediaEngine &) = delete;

    // Opens the media that device reads; name is a hint for the format. device must stay valid and open while
    // the engine lives. Returns nullptr and sets error if FFmpeg cannot play it.
    static std::unique_ptr<MediaEngine> open(QIODevice *device, const QString &name, QString *error);

    qint64 durationMs() const;
    bool hasVideo() const;
    bool hasAudio() const;
    bool isSeekable() const;
    QMediaMetaData metaData() const;

    // Starts playing at ms, loops times (-1 for ever), at rate. Audio goes to audioDevice unless it is null, in
    // which case, or when the device cannot be opened, the position follows the wall clock and nothing is heard.
    // The timers run on context's thread, which must be the caller's.
    void start(qint64 ms, int loops, double rate, const QAudioDevice &audioDevice, qreal volume, QObject *context);
    // Stops playing; nothing runs afterwards until start().
    void stop();
    void pause();
    void resume();
    bool isRunning() const;
    // True once the media and every loop have been played out.
    bool atEnd() const;
    // The position in the media, in milliseconds.
    qint64 position() const;
    void setVolume(qreal volume);
    void setVideoSink(QVideoSink *sink);

private:
    MediaEngine();
    std::unique_ptr<MediaEnginePrivate> d;
};

} // namespace QtMultimediaPrivate
