// MIT License - see LICENSE
#pragma once

#include "qquickimage_p.h"

#include <QtCore/qbuffer.h>
#include <QtCore/qpointer.h>

class QMovie;

// AnimatedImage: an Image that plays the frames of an animated GIF or WebP file.
class QQuickAnimatedImage : public QQuickImage {
    Q_OBJECT
    Q_PROPERTY(bool playing READ isPlaying WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(bool paused READ isPaused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(int currentFrame READ currentFrame WRITE setCurrentFrame NOTIFY frameChanged)
    Q_PROPERTY(int frameCount READ frameCount NOTIFY frameCountChanged)
    Q_PROPERTY(qreal speed READ speed WRITE setSpeed NOTIFY speedChanged)

public:
    explicit QQuickAnimatedImage(QQuickItem *parent = nullptr);
    ~QQuickAnimatedImage() override;

    bool isPlaying() const { return m_playing; }
    void setPlaying(bool playing);
    bool isPaused() const { return m_paused; }
    void setPaused(bool paused);
    int currentFrame() const;
    void setCurrentFrame(int frame);
    int frameCount() const { return m_frameCount; }
    qreal speed() const { return m_speed; }
    void setSpeed(qreal speed);

signals:
    void playingChanged() { emitSignal(&QQuickAnimatedImage::playingChanged); }
    void pausedChanged() { emitSignal(&QQuickAnimatedImage::pausedChanged); }
    void frameChanged() { emitSignal(&QQuickAnimatedImage::frameChanged); }
    void currentFrameChanged() { emitSignal(&QQuickAnimatedImage::currentFrameChanged); }
    void frameCountChanged() { emitSignal(&QQuickAnimatedImage::frameCountChanged); }
    void speedChanged() { emitSignal(&QQuickAnimatedImage::speedChanged); }

protected:
    void reload() override;

private:
    // Plays or holds the movie as playing and paused say.
    void updatePlayState();
    void showMovieFrame();

    QMovie *m_movie = nullptr;
    QBuffer m_buffer;
    int m_frameCount = 0;
    int m_pendingFrame = -1;
    qreal m_speed = 1;
    bool m_playing = true;
    bool m_paused = false;
};
