// MIT License - see LICENSE
#include <QtCast/qcastmedia.h>

#include <QtCast/qcastdevice.h>

#include "qcastmessage_p.h"

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qpointer.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace QtCast {

class MediaControllerPrivate {
public:
    explicit MediaControllerPrivate(MediaController *owner, Device *on) : q(owner), device(on) {}

    struct Load {
        QUrl url;
        QString contentType;
        MediaMetadata metadata;
        bool autoplay = true;
        double start = 0;
        bool live = false;
    };

    QString transport() const { return device ? device->application(appId).transportId : QString(); }
    void deviceStatus();
    void message(const QString &source, const QString &nameSpace, const QJsonObject &payload);
    void mediaStatus(const QJsonArray &list);
    void sendLoad(const QString &transportId);
    void command(const char *type, const QJsonObject &extra = QJsonObject());
    void reset();

    MediaController *q;
    QPointer<Device> device;
    QString appId = QLatin1String(MediaController::defaultReceiverAppId);
    std::optional<Load> pending;
    bool launching = false;
    int lastRequest = 0;
    int session = 0;
    MediaController::PlayerState playerState = MediaController::Idle;
    MediaController::IdleReason idleReason = MediaController::NoReason;
    double currentTime = 0;
    double rate = 1;
    double duration = 0;
    QUrl source;
    QElapsedTimer since; // since currentTime was reported
};

/*!
    \class QtCast::MediaMetadata
    \inmodule NtCast
    \since 6.1
    \brief The MediaMetadata struct holds what a receiver shows about the media it plays.
*/

/*!
    \variable QtCast::MediaMetadata::title
    The title, shown large.
*/

/*!
    \variable QtCast::MediaMetadata::subtitle
    The line under the title, such as the artist.
*/

/*!
    \variable QtCast::MediaMetadata::image
    A picture to show while it plays, such as the cover of an album.
*/

/*!
    \class QtCast::MediaController
    \inmodule NtCast
    \since 6.1
    \brief The MediaController class plays media on a Cast device.

    A MediaController plays a URL on a Device with a receiver application, the Default Media Receiver unless
    setAppId() says otherwise. load() launches the receiver if it does not run, opens a connection to it and asks it
    to load the media; the device fetches the media itself, so the URL must be one that the device can reach:

    \code
    QtCast::Device device;
    QtCast::MediaController player(&device);
    QObject::connect(&device, &QtCast::Device::connected, [&player] {
        QtCast::MediaMetadata about;
        about.title = QStringLiteral("Big Buck Bunny");
        player.load(QUrl(QStringLiteral("https://example.com/bbb.mp4")), QStringLiteral("video/mp4"), about);
    });
    QObject::connect(&player, &QtCast::MediaController::playerStateChanged, [](auto state) {
        qDebug() << state;
    });
    device.connectToDevice(info);
    \endcode

    The receiver reports each change with a status, after which statusChanged() is emitted, and
    playerStateChanged() if the state changed. position() goes on counting between two reports.

    \differences
    Nt only: Qt has no Cast module. There are no queues, tracks, text tracks or per-stream volume.
    \enddifferences

    \sa QtCast::Device, {Using Nt Cast}
*/

/*!
    \enum QtCast::MediaController::PlayerState

    \value Idle Nothing is loaded, or it has ended; idleReason() says why.
    \value Buffering The receiver is waiting for media to arrive.
    \value Playing The media is playing.
    \value Paused The media is paused.
*/

/*!
    \enum QtCast::MediaController::IdleReason

    \value NoReason The player is not idle, or the receiver gave no reason.
    \value Finished The media played to its end.
    \value Cancelled stop() stopped it.
    \value Interrupted Other media took its place.
    \value Failed The media could not be played.
*/

/*!
    \variable QtCast::MediaController::defaultReceiverAppId
    The identifier of the Default Media Receiver, \c CC1AD845, which plays audio, video and pictures that a URL
    points to.
*/

/*!
    Constructs a controller of the media on \a device, with the given \a parent.
*/
MediaController::MediaController(Device *device, QObject *parent)
    : QObject(parent), d(std::make_unique<MediaControllerPrivate>(this, device)) {
    if (!device)
        return;
    connect(device, &Device::statusChanged, this, [this] { d->deviceStatus(); });
    connect(device, &Device::messageReceived, this,
            [this](const QString &source, const QString &nameSpace, const QJsonObject &payload) {
                d->message(source, nameSpace, payload);
            });
    connect(device, &Device::errorOccurred, this, [this](Device::Error error, const QString &message) {
        if (error == Device::LaunchError && d->launching) {
            d->launching = false;
            d->pending.reset();
            emit errorOccurred(message);
        }
    });
    connect(device, &Device::disconnected, this, [this] { d->reset(); });
}

/*!
    Destroys the controller. What plays goes on playing.
*/
MediaController::~MediaController() = default;

/*!
    Returns the device the media plays on.
*/
Device *MediaController::device() const { return d->device; }

/*!
    Returns the receiver application that plays the media.
*/
QString MediaController::appId() const { return d->appId; }

/*!
    Sets the receiver application that plays the media to \a appId: a styled or custom receiver registered with
    Google, which takes the messages of the media namespace as the Default Media Receiver does.
*/
void MediaController::setAppId(const QString &appId) {
    d->appId = appId.isEmpty() ? QLatin1String(defaultReceiverAppId) : appId;
}

/*!
    Loads the media at \a url, of the MIME type \a contentType, with \a metadata to show, and plays it from
    \a startSeconds if \a autoplay is \c true. \a live marks a live stream, which has no duration.

    If the receiver application does not run, it is launched first, in place of the application that runs.
*/
void MediaController::load(const QUrl &url, const QString &contentType, const MediaMetadata &metadata, bool autoplay,
                           double startSeconds, bool live) {
    if (!d->device)
        return;
    MediaControllerPrivate::Load load;
    load.url = url;
    load.contentType = contentType;
    load.metadata = metadata;
    load.autoplay = autoplay;
    load.start = std::isfinite(startSeconds) ? std::max(startSeconds, 0.0) : 0.0;
    load.live = live;
    d->pending = load;
    const QString transport = d->transport();
    if (!transport.isEmpty()) {
        d->sendLoad(transport);
        return;
    }
    d->launching = true;
    d->device->launch(d->appId);
}

/*!
    Plays the media that is loaded, if it is paused.
*/
void MediaController::play() { d->command("PLAY"); }

/*!
    Pauses the media.
*/
void MediaController::pause() { d->command("PAUSE"); }

/*!
    Stops the media; the receiver goes idle with the reason Cancelled. The receiver application goes on running.
*/
void MediaController::stop() { d->command("STOP"); }

/*!
    Goes to \a seconds into the media.
*/
void MediaController::seek(double seconds) {
    if (!std::isfinite(seconds))
        return;
    d->command("SEEK", {{QStringLiteral("currentTime"), std::max(seconds, 0.0)}});
}

/*!
    Asks the receiver for the status of the media; statusChanged() follows.
*/
void MediaController::requestStatus() {
    const QString transport = d->transport();
    if (transport.isEmpty() || !d->device)
        return;
    d->device->connectToTransport(transport);
    d->device->sendMessage(
        transport, QLatin1String(Private::mediaNamespace),
        {{QStringLiteral("type"), QStringLiteral("GET_STATUS")}, {QStringLiteral("requestId"), ++d->lastRequest}});
}

/*!
    Returns the state of the player.
*/
MediaController::PlayerState MediaController::playerState() const { return d->playerState; }

/*!
    Returns why the player is idle, or NoReason.
*/
MediaController::IdleReason MediaController::idleReason() const { return d->idleReason; }

/*!
    Returns how far into the media the player is, in seconds: the time of the last report, and while it plays, the
    time since then.
*/
double MediaController::position() const {
    double at = d->currentTime;
    if (d->playerState == Playing && d->since.isValid())
        at += static_cast<double>(d->since.elapsed()) / 1000.0 * d->rate;
    if (d->duration > 0)
        at = std::min(at, d->duration);
    return at;
}

/*!
    Returns the length of the media in seconds, or 0 if it is not known or the media is live.
*/
double MediaController::duration() const { return d->duration; }

/*!
    Returns the URL of the media that is loaded.
*/
QUrl MediaController::source() const { return d->source; }

/*!
    Returns the receiver's number for the media that is loaded, or 0 if nothing is.
*/
int MediaController::mediaSessionId() const { return d->session; }

/*!
    \fn void QtCast::MediaController::playerStateChanged(QtCast::MediaController::PlayerState state)

    This signal is emitted when the player's state changes to \a state.
*/

/*!
    \fn void QtCast::MediaController::statusChanged()

    This signal is emitted when the receiver reports the status of the media.
*/

/*!
    \fn void QtCast::MediaController::errorOccurred(const QString &message)

    This signal is emitted when the receiver cannot load or play the media, or cannot be launched, with a
    \a message that says why.
*/

void MediaControllerPrivate::deviceStatus() {
    const QString transportId = transport();
    if (transportId.isEmpty()) {
        if (!launching && (session != 0 || playerState != MediaController::Idle))
            reset(); // the receiver application is gone
        return;
    }
    device->connectToTransport(transportId);
    if (pending && launching) {
        launching = false;
        sendLoad(transportId);
    } else if (session == 0 && !pending && !launching) {
        q->requestStatus(); // it runs already: what does it play?
    }
}

void MediaControllerPrivate::message(const QString &from, const QString &nameSpace, const QJsonObject &payload) {
    if (nameSpace != QLatin1String(Private::mediaNamespace) || from != transport())
        return;
    const QString type = payload.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("MEDIA_STATUS")) {
        mediaStatus(payload.value(QStringLiteral("status")).toArray());
    } else if (type == QLatin1String("LOAD_FAILED") || type == QLatin1String("LOAD_CANCELLED") ||
               type == QLatin1String("INVALID_REQUEST") || type == QLatin1String("INVALID_PLAYER_STATE")) {
        const QString reason = payload.value(QStringLiteral("reason")).toString();
        QString text = type.toLower().replace(QLatin1Char('_'), QLatin1Char(' '));
        if (!reason.isEmpty())
            text += QStringLiteral(": ") + reason.toLower().replace(QLatin1Char('_'), QLatin1Char(' '));
        emit q->errorOccurred(text);
    }
}

void MediaControllerPrivate::mediaStatus(const QJsonArray &list) {
    const MediaController::PlayerState was = playerState;
    if (list.isEmpty()) {
        session = 0;
        playerState = MediaController::Idle;
    } else {
        QJsonObject status = list.first().toObject();
        for (const QJsonValue &value : list)
            if (value.toObject().value(QStringLiteral("mediaSessionId")).toInt() == session)
                status = value.toObject();
        session = status.value(QStringLiteral("mediaSessionId")).toInt();
        const QString state = status.value(QStringLiteral("playerState")).toString();
        playerState = state == QLatin1String("PLAYING")     ? MediaController::Playing
                      : state == QLatin1String("PAUSED")    ? MediaController::Paused
                      : state == QLatin1String("BUFFERING") ? MediaController::Buffering
                                                            : MediaController::Idle;
        const QString reason = status.value(QStringLiteral("idleReason")).toString();
        idleReason = playerState != MediaController::Idle     ? MediaController::NoReason
                     : reason == QLatin1String("FINISHED")    ? MediaController::Finished
                     : reason == QLatin1String("CANCELLED")   ? MediaController::Cancelled
                     : reason == QLatin1String("INTERRUPTED") ? MediaController::Interrupted
                     : reason == QLatin1String("ERROR")       ? MediaController::Failed
                                                              : MediaController::NoReason;
        if (status.contains(QStringLiteral("currentTime"))) {
            currentTime = status.value(QStringLiteral("currentTime")).toDouble();
            since.start();
        }
        if (status.contains(QStringLiteral("playbackRate")))
            rate = status.value(QStringLiteral("playbackRate")).toDouble(1);
        const QJsonObject media = status.value(QStringLiteral("media")).toObject();
        if (!media.isEmpty()) {
            duration = std::max(media.value(QStringLiteral("duration")).toDouble(), 0.0);
            source = QUrl(media.value(QStringLiteral("contentId")).toString());
        }
        if (playerState == MediaController::Idle && idleReason != MediaController::NoReason)
            session = 0; // that media is over
    }
    emit q->statusChanged();
    if (playerState != was)
        emit q->playerStateChanged(playerState);
}

void MediaControllerPrivate::sendLoad(const QString &transportId) {
    if (!pending || !device)
        return;
    const Load load = *pending;
    pending.reset();
    device->connectToTransport(transportId);
    QJsonObject metadata{{QStringLiteral("metadataType"), 0}};
    if (!load.metadata.title.isEmpty())
        metadata.insert(QStringLiteral("title"), load.metadata.title);
    if (!load.metadata.subtitle.isEmpty())
        metadata.insert(QStringLiteral("subtitle"), load.metadata.subtitle);
    if (load.metadata.image.isValid())
        metadata.insert(QStringLiteral("images"),
                        QJsonArray{QJsonObject{{QStringLiteral("url"), load.metadata.image.toString()}}});
    const QJsonObject media{
        {QStringLiteral("contentId"), load.url.toString()},
        {QStringLiteral("contentType"), load.contentType},
        {QStringLiteral("streamType"), load.live ? QStringLiteral("LIVE") : QStringLiteral("BUFFERED")},
        {QStringLiteral("metadata"), metadata}};
    device->sendMessage(transportId, QLatin1String(Private::mediaNamespace),
                        {{QStringLiteral("type"), QStringLiteral("LOAD")},
                         {QStringLiteral("requestId"), ++lastRequest},
                         {QStringLiteral("media"), media},
                         {QStringLiteral("autoplay"), load.autoplay},
                         {QStringLiteral("currentTime"), load.start}});
}

void MediaControllerPrivate::command(const char *type, const QJsonObject &extra) {
    const QString transportId = transport();
    if (transportId.isEmpty() || session == 0 || !device)
        return;
    QJsonObject payload = extra;
    payload.insert(QStringLiteral("type"), QLatin1String(type));
    payload.insert(QStringLiteral("requestId"), ++lastRequest);
    payload.insert(QStringLiteral("mediaSessionId"), session);
    device->sendMessage(transportId, QLatin1String(Private::mediaNamespace), payload);
}

void MediaControllerPrivate::reset() {
    pending.reset();
    launching = false;
    session = 0;
    currentTime = 0;
    duration = 0;
    idleReason = MediaController::NoReason;
    source.clear();
    if (playerState != MediaController::Idle) {
        playerState = MediaController::Idle;
        emit q->statusChanged();
        emit q->playerStateChanged(playerState);
    }
}

} // namespace QtCast

#include "moc_qcastmedia.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
