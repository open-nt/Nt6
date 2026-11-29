// MIT License - see LICENSE
#include <QtCast/qcastdevice.h>

#include "qcastmessage_p.h"

#include <QtCore/qjsonarray.h>
#include <QtCore/qtimer.h>
#include <QtNetwork/qsslsocket.h>

#include <algorithm>
#include <cmath>

namespace QtCast {

namespace {
constexpr int heartbeatInterval = 5000;
// A device that sends nothing at all for this long, not even a reply to a ping, is gone.
constexpr int silenceLimit = 15000;
constexpr int connectTimeout = 10000;
const QString platformReceiver = QStringLiteral("receiver-0");
} // namespace

class DevicePrivate {
public:
    explicit DevicePrivate(Device *owner) : q(owner) {
        heartbeat.setInterval(heartbeatInterval);
        QObject::connect(&heartbeat, &QTimer::timeout, q, [this] { beat(); });
        silence.setSingleShot(true);
        QObject::connect(&silence, &QTimer::timeout, q, [this] {
            fail(state == Device::Connecting ? Device::ConnectionError : Device::TimeoutError,
                 state == Device::Connecting ? QStringLiteral("the device did not answer")
                                             : QStringLiteral("the device stopped answering"));
        });
    }

    void open(const QString &host, quint16 port);
    void close(bool tellDevice);
    void fail(Device::Error error, const QString &message);
    void setState(Device::State next);
    void send(const QString &destination, const char *nameSpace, const QJsonObject &payload);
    void send(const QString &destination, const QString &nameSpace, const QJsonObject &payload);
    void readSocket();
    void handle(const Private::Message &message);
    void receiverStatus(const QJsonObject &status);
    void beat();
    int nextRequest() { return ++lastRequest; }

    Device *q;
    QSslSocket *socket = nullptr;
    Private::Reader reader;
    QTimer heartbeat;
    QTimer silence;
    Device::State state = Device::Disconnected;
    Device::Error error = Device::NoError;
    QString errorString;
    DeviceInfo info;
    QString sender = QStringLiteral("sender-nt");
    QStringList transports; // the virtual connections opened to applications
    int lastRequest = 0;
    QHash<int, QString> launches; // request id -> the app id it launches
    double volume = 0;
    bool muted = false;
    bool haveStatus = false;
    QList<Application> applications;
};

/*!
    \class QtCast::Application
    \inmodule NtCast
    \since 6.1
    \brief The Application struct describes an application that runs on a Cast device.

    Device::applications() lists them as the device reports them.
*/

/*!
    \variable QtCast::Application::appId
    The identifier of the application, such as \c CC1AD845 for the Default Media Receiver.
*/

/*!
    \variable QtCast::Application::displayName
    The name of the application, such as "Default Media Receiver".
*/

/*!
    \variable QtCast::Application::sessionId
    The session of the running application, which Device::stopApplication() stops.
*/

/*!
    \variable QtCast::Application::transportId
    The destination of the application's messages, which Device::connectToTransport() opens.
*/

/*!
    \variable QtCast::Application::statusText
    What the application says it is doing.
*/

/*!
    \variable QtCast::Application::namespaces
    The namespaces of the messages the application takes, such as \c urn:x-cast:com.google.cast.media.
*/

/*!
    \class QtCast::Device
    \inmodule NtCast
    \since 6.1
    \brief The Device class is a connection to one Cast device.

    A Device connects over TLS, keeps the connection alive, and follows what the device reports: its volume, whether
    it is muted, and the applications that run on it. It can change the volume, launch and stop applications, and
    exchange messages with them; MediaController builds on it to play media.

    \code
    QtCast::Device device;
    QObject::connect(&device, &QtCast::Device::connected, [&device] {
        device.setVolume(0.3);
    });
    QObject::connect(&device, &QtCast::Device::statusChanged, [&device] {
        for (const QtCast::Application &app : device.applications())
            qDebug() << app.displayName << app.statusText;
    });
    device.connectToDevice(info); // from Discovery::deviceFound()
    \endcode

    The state goes from Disconnected to Connecting, and to Connected, with connected(), when the device has sent
    its first status. A device that stops answering for 15 seconds is dropped with TimeoutError.

    \section1 Security

    Cast devices present certificates that they sign themselves, so the connection is encrypted but the device is
    not checked: a Device connects to whatever answers at the address. The Cast protocol's own device
    authentication, which proves that a device was made by Google, is not done.

    \differences
    Nt only: Qt has no Cast module. Devices are not authenticated.
    \enddifferences

    \sa QtCast::Discovery, QtCast::MediaController, {Using Nt Cast}
*/

/*!
    \enum QtCast::Device::State

    \value Disconnected There is no connection.
    \value Connecting The connection is being made, or the device has not sent its status yet.
    \value Connected The device has sent its status; its volume and applications are known.
*/

/*!
    \enum QtCast::Device::Error

    \value NoError Nothing went wrong.
    \value ConnectionError The connection could not be made, or was lost.
    \value TimeoutError The device stopped answering.
    \value ProtocolError The device sent something that is not a Cast message.
    \value LaunchError The device could not launch an application.
*/

/*!
    Constructs a device connection with the given \a parent. It is not connected.
*/
Device::Device(QObject *parent) : QObject(parent), d(std::make_unique<DevicePrivate>(this)) {}

/*!
    Destroys the connection, closing it.
*/
Device::~Device() {
    blockSignals(true); // nothing is told of a connection that goes with its object
    d->close(true);
}

/*!
    Connects to \a device, as found by Discovery. A connection that is open is closed first.

    \sa connectToHost(), disconnectFromDevice()
*/
void Device::connectToDevice(const DeviceInfo &device) {
    d->close(true);
    d->info = device;
    d->open(device.address.toString(), device.port);
}

/*!
    Connects to the device at \a hostName and \a port.
*/
void Device::connectToHost(const QString &hostName, quint16 port) {
    d->close(true);
    d->info = DeviceInfo();
    d->info.address = QHostAddress(hostName);
    d->info.port = port;
    d->open(hostName, port);
}

/*!
    Closes the connection, telling the device first. The applications that run on it go on running.
*/
void Device::disconnectFromDevice() { d->close(true); }

/*!
    Returns the state of the connection.
*/
Device::State Device::state() const { return d->state; }

/*!
    Returns the device this connection is to, as it was given to connectToDevice() or connectToHost().
*/
DeviceInfo Device::deviceInfo() const { return d->info; }

/*!
    Returns the last error, or NoError.
*/
Device::Error Device::error() const { return d->error; }

/*!
    Returns a description of the last error, or an empty string.
*/
QString Device::errorString() const { return d->errorString; }

/*!
    Returns the volume of the device, from 0 to 1.
*/
double Device::volume() const { return d->volume; }

/*!
    Returns \c true if the device is muted; otherwise returns \c false.
*/
bool Device::isMuted() const { return d->muted; }

/*!
    Returns the applications that run on the device.
*/
QList<Application> Device::applications() const { return d->applications; }

/*!
    Returns the running application whose identifier is \a appId, or one with an empty sessionId if it does not run.
*/
Application Device::application(const QString &appId) const {
    for (const Application &app : d->applications)
        if (app.appId == appId)
            return app;
    return Application();
}

/*!
    Sets the volume of the device to \a level, from 0 to 1. statusChanged() follows when the device has done it.
*/
void Device::setVolume(double level) {
    if (!std::isfinite(level))
        return;
    QJsonObject volume{{QStringLiteral("level"), std::clamp(level, 0.0, 1.0)}};
    d->send(platformReceiver, Private::receiverNamespace,
            {{QStringLiteral("type"), QStringLiteral("SET_VOLUME")},
             {QStringLiteral("requestId"), d->nextRequest()},
             {QStringLiteral("volume"), volume}});
}

/*!
    Mutes the device if \a muted is \c true, or unmutes it.
*/
void Device::setMuted(bool muted) {
    QJsonObject volume{{QStringLiteral("muted"), muted}};
    d->send(platformReceiver, Private::receiverNamespace,
            {{QStringLiteral("type"), QStringLiteral("SET_VOLUME")},
             {QStringLiteral("requestId"), d->nextRequest()},
             {QStringLiteral("volume"), volume}});
}

/*!
    Launches the application \a appId, in place of the one that runs. statusChanged() follows when it runs, or
    errorOccurred() with LaunchError if the device cannot launch it.
*/
void Device::launch(const QString &appId) {
    const int request = d->nextRequest();
    d->launches.insert(request, appId);
    d->send(platformReceiver, Private::receiverNamespace,
            {{QStringLiteral("type"), QStringLiteral("LAUNCH")},
             {QStringLiteral("requestId"), request},
             {QStringLiteral("appId"), appId}});
}

/*!
    Stops the application whose session is \a sessionId, or every application that runs if it is empty.
*/
void Device::stopApplication(const QString &sessionId) {
    QStringList sessions;
    if (!sessionId.isEmpty())
        sessions.append(sessionId);
    else
        for (const Application &app : d->applications)
            sessions.append(app.sessionId);
    for (const QString &session : sessions)
        d->send(platformReceiver, Private::receiverNamespace,
                {{QStringLiteral("type"), QStringLiteral("STOP")},
                 {QStringLiteral("requestId"), d->nextRequest()},
                 {QStringLiteral("sessionId"), session}});
}

/*!
    Asks the device for its status; statusChanged() follows. The device also reports every change by itself.
*/
void Device::requestStatus() {
    d->send(platformReceiver, Private::receiverNamespace,
            {{QStringLiteral("type"), QStringLiteral("GET_STATUS")}, {QStringLiteral("requestId"), d->nextRequest()}});
}

/*!
    Returns the name this side gives itself in its messages, the source of every message it sends.
*/
QString Device::senderId() const { return d->sender; }

/*!
    Opens a virtual connection to the application whose transportId is \a transportId, which it needs before it
    takes messages. Opening one that is open does nothing. MediaController does this itself.

    \sa sendMessage(), QtCast::Application::transportId
*/
void Device::connectToTransport(const QString &transportId) {
    if (transportId.isEmpty() || d->transports.contains(transportId))
        return;
    d->transports.append(transportId);
    d->send(transportId, Private::connectionNamespace, {{QStringLiteral("type"), QStringLiteral("CONNECT")}});
}

/*!
    Sends \a payload as JSON in \a nameSpace to \a destination, an application's transportId or \c receiver-0 for
    the device itself. Messages of a custom receiver application go this way; what it sends back comes with
    messageReceived().
*/
void Device::sendMessage(const QString &destination, const QString &nameSpace, const QJsonObject &payload) {
    d->send(destination, nameSpace, payload);
}

/*!
    \fn void QtCast::Device::stateChanged(QtCast::Device::State state)

    This signal is emitted when the connection's state changes to \a state.
*/

/*!
    \fn void QtCast::Device::connected()

    This signal is emitted when the device has sent its first status.
*/

/*!
    \fn void QtCast::Device::disconnected()

    This signal is emitted when the connection is closed, from either side.
*/

/*!
    \fn void QtCast::Device::statusChanged()

    This signal is emitted when the device reports its status: its volume, whether it is muted, or the applications
    that run on it.
*/

/*!
    \fn void QtCast::Device::messageReceived(const QString &source, const QString &nameSpace, const QJsonObject &payload)

    This signal is emitted for each JSON message that comes from \a source in \a nameSpace, with its \a payload,
    except the heartbeat's.
*/

/*!
    \fn void QtCast::Device::errorOccurred(QtCast::Device::Error error, const QString &message)

    This signal is emitted when \a error occurs, with a \a message that describes it.
*/

void DevicePrivate::open(const QString &host, quint16 port) {
    error = Device::NoError;
    errorString.clear();
    socket = new QSslSocket(q);
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    QObject::connect(socket, &QSslSocket::encrypted, q, [this] {
        send(platformReceiver, Private::connectionNamespace, {{QStringLiteral("type"), QStringLiteral("CONNECT")}});
        q->requestStatus();
        heartbeat.start();
    });
    QObject::connect(socket, &QSslSocket::readyRead, q, [this] { readSocket(); });
    QObject::connect(socket, &QSslSocket::disconnected, q, [this] {
        if (state != Device::Disconnected)
            fail(Device::ConnectionError, QStringLiteral("the device closed the connection"));
    });
    QObject::connect(socket, &QAbstractSocket::errorOccurred, q, [this](QAbstractSocket::SocketError) {
        if (state != Device::Disconnected && socket)
            fail(Device::ConnectionError, socket->errorString());
    });
    setState(Device::Connecting);
    silence.start(connectTimeout);
    socket->connectToHostEncrypted(host, port);
}

void DevicePrivate::close(bool tellDevice) {
    heartbeat.stop();
    silence.stop();
    if (socket) {
        QSslSocket *going = socket;
        socket = nullptr;
        QObject::disconnect(going, nullptr, q, nullptr);
        if (tellDevice && going->isEncrypted()) {
            for (const QString &transport : std::as_const(transports))
                going->write(
                    Private::frame(Private::jsonMessage(sender, transport, QLatin1String(Private::connectionNamespace),
                                                        {{QStringLiteral("type"), QStringLiteral("CLOSE")}})));
            going->write(Private::frame(Private::jsonMessage(sender, platformReceiver,
                                                             QLatin1String(Private::connectionNamespace),
                                                             {{QStringLiteral("type"), QStringLiteral("CLOSE")}})));
            going->flush();
        }
        going->disconnectFromHost();
        going->deleteLater();
    }
    reader = Private::Reader();
    transports.clear();
    launches.clear();
    const bool hadStatus = haveStatus || !applications.isEmpty();
    haveStatus = false;
    applications.clear();
    setState(Device::Disconnected);
    if (hadStatus)
        emit q->statusChanged();
}

void DevicePrivate::fail(Device::Error e, const QString &message) {
    close(false);
    error = e;
    errorString = message;
    emit q->errorOccurred(e, message);
}

void DevicePrivate::setState(Device::State next) {
    if (next == state)
        return;
    const Device::State was = state;
    state = next;
    emit q->stateChanged(next);
    if (next == Device::Connected)
        emit q->connected();
    else if (next == Device::Disconnected && was != Device::Disconnected)
        emit q->disconnected();
}

void DevicePrivate::send(const QString &destination, const char *nameSpace, const QJsonObject &payload) {
    send(destination, QLatin1String(nameSpace), payload);
}

void DevicePrivate::send(const QString &destination, const QString &nameSpace, const QJsonObject &payload) {
    if (!socket || !socket->isEncrypted())
        return;
    socket->write(Private::frame(Private::jsonMessage(sender, destination, nameSpace, payload)));
}

void DevicePrivate::readSocket() {
    if (!socket)
        return;
    reader.append(socket->readAll());
    for (;;) {
        bool broken = false;
        const std::optional<Private::Message> message = reader.next(&broken);
        if (broken) {
            fail(Device::ProtocolError, QStringLiteral("the device sent something that is not a Cast message"));
            return;
        }
        if (!message)
            return;
        silence.start(silenceLimit);
        handle(*message);
        if (!socket) // a handler closed the connection
            return;
    }
}

void DevicePrivate::handle(const Private::Message &message) {
    const QJsonObject payload = message.json();
    const QString type = payload.value(QStringLiteral("type")).toString();
    if (message.nameSpace == QLatin1String(Private::heartbeatNamespace)) {
        if (type == QLatin1String("PING"))
            send(message.source, Private::heartbeatNamespace, {{QStringLiteral("type"), QStringLiteral("PONG")}});
        return;
    }
    if (message.nameSpace == QLatin1String(Private::connectionNamespace) && type == QLatin1String("CLOSE")) {
        if (message.source == platformReceiver) {
            fail(Device::ConnectionError, QStringLiteral("the device closed the connection"));
            return;
        }
        transports.removeAll(message.source); // the application went away
    } else if (message.nameSpace == QLatin1String(Private::receiverNamespace)) {
        const int request = payload.value(QStringLiteral("requestId")).toInt();
        if (type == QLatin1String("RECEIVER_STATUS")) {
            launches.remove(request);
            receiverStatus(payload.value(QStringLiteral("status")).toObject());
        } else if (type == QLatin1String("LAUNCH_ERROR")) {
            const QString appId = launches.take(request);
            const QString reason = payload.value(QStringLiteral("reason")).toString();
            emit q->errorOccurred(Device::LaunchError,
                                  QStringLiteral("cannot launch %1: %2")
                                      .arg(appId, reason.isEmpty() ? QStringLiteral("no reason given") : reason));
        }
    }
    emit q->messageReceived(message.source, message.nameSpace, payload);
}

void DevicePrivate::receiverStatus(const QJsonObject &status) {
    const QJsonObject volumeObject = status.value(QStringLiteral("volume")).toObject();
    if (volumeObject.contains(QStringLiteral("level")))
        volume = volumeObject.value(QStringLiteral("level")).toDouble();
    if (volumeObject.contains(QStringLiteral("muted")))
        muted = volumeObject.value(QStringLiteral("muted")).toBool();
    QList<Application> apps;
    const QJsonArray list = status.value(QStringLiteral("applications")).toArray();
    for (const QJsonValue &value : list) {
        const QJsonObject object = value.toObject();
        Application app;
        app.appId = object.value(QStringLiteral("appId")).toString();
        app.displayName = object.value(QStringLiteral("displayName")).toString();
        app.sessionId = object.value(QStringLiteral("sessionId")).toString();
        app.transportId = object.value(QStringLiteral("transportId")).toString();
        app.statusText = object.value(QStringLiteral("statusText")).toString();
        const QJsonArray namespaces = object.value(QStringLiteral("namespaces")).toArray();
        for (const QJsonValue &ns : namespaces)
            app.namespaces.append(ns.toObject().value(QStringLiteral("name")).toString());
        apps.append(app);
    }
    // A virtual connection to an application that is gone goes with it.
    transports.erase(std::remove_if(transports.begin(), transports.end(),
                                    [&apps](const QString &transport) {
                                        return std::none_of(apps.cbegin(), apps.cend(), [&](const Application &app) {
                                            return app.transportId == transport;
                                        });
                                    }),
                     transports.end());
    applications = apps;
    haveStatus = true;
    setState(Device::Connected);
    emit q->statusChanged();
}

void DevicePrivate::beat() {
    send(platformReceiver, Private::heartbeatNamespace, {{QStringLiteral("type"), QStringLiteral("PING")}});
}

} // namespace QtCast

#include "moc_qcastdevice.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
