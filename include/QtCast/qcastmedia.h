// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qurl.h>

#include <memory>

namespace QtCast {

class Device;

struct MediaMetadata {
    QString title;
    QString subtitle;
    QUrl image;
};

class MediaControllerPrivate;

class MediaController : public QObject {
    Q_OBJECT
    Q_PROPERTY(PlayerState playerState READ playerState NOTIFY playerStateChanged)
    Q_PROPERTY(double duration READ duration NOTIFY statusChanged)

public:
    enum PlayerState { Idle, Buffering, Playing, Paused };
    Q_ENUM(PlayerState)
    enum IdleReason { NoReason, Finished, Cancelled, Interrupted, Failed };
    Q_ENUM(IdleReason)

    static constexpr const char *defaultReceiverAppId = "CC1AD845";

    explicit MediaController(Device *device, QObject *parent = nullptr);
    ~MediaController() override;

    Device *device() const;
    QString appId() const;
    void setAppId(const QString &appId);

    void load(const QUrl &url, const QString &contentType, const MediaMetadata &metadata = MediaMetadata(),
              bool autoplay = true, double startSeconds = 0, bool live = false);
    void play();
    void pause();
    void stop();
    void seek(double seconds);
    void requestStatus();

    PlayerState playerState() const;
    IdleReason idleReason() const;
    double position() const;
    double duration() const;
    QUrl source() const;
    int mediaSessionId() const;

Q_SIGNALS:
    void playerStateChanged(QtCast::MediaController::PlayerState state);
    void statusChanged();
    void errorOccurred(const QString &message);

private:
    friend class MediaControllerPrivate;
    std::unique_ptr<MediaControllerPrivate> d;
};

} // namespace QtCast
