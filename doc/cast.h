// MIT License - see LICENSE
//
// Overview page about Nt Cast for the NDoc documentation. This file holds only a documentation comment and is not
// part of the library.

/*!
    \page nt-cast.html
    \title Using Nt Cast
    \ingroup guides
    \brief Finding Cast devices on the local network and playing media on them.

    Nt Cast is a sender for Google Cast devices: Chromecasts, Google and Nest speakers and displays, and televisions
    with Cast built in. It finds them on the local network, connects to them, follows their volume and the
    applications that run on them, and plays media on them with the Default Media Receiver or a receiver
    application of your own. It needs only Nt Network, built with TLS (Nt Cast is left out of a build without
    OpenSSL), and runs headless. Link with \c Nt::Cast. Qt has no Cast module; the classes are in the \c QtCast
    namespace.

    \section1 A Quick Test

    The \c ntcast tool, installed with the other tools, tries a device from the command line. \c{ntcast testcard}
    puts SMPTE colour bars on its screen, served over HTTP from the computer it runs on, which shows at once that
    the device is found, takes a connection, launches the Default Media Receiver and can fetch from the computer:

    \code
    $ ntcast list
    Living Room TV               Chromecast Ultra         192.168.1.118   168667f0719b2984b7c6a236b04b9071
    $ ntcast testcard "Living Room TV"
    serving http://192.168.1.222:40211/smpte-bars.png
    Living Room TV shows the test card (fetched 1 time)
    \endcode

    \c{ntcast status}, \c{play}, \c{stop} and \c{volume} do the rest of what this page shows; \c{--hold} keeps the
    card served until the tool is stopped, and \c{ntcast card bars.png} writes the card to a file.

    \section1 Finding Devices

    QtCast::Discovery asks for devices with multicast DNS and reports each one that answers:

    \code
    QtCast::Discovery discovery;
    QObject::connect(&discovery, &QtCast::Discovery::deviceFound, [](const QtCast::DeviceInfo &device) {
        qDebug() << device.name << device.model << device.address;   // "Living Room TV" "Chromecast Ultra" ...
    });
    QObject::connect(&discovery, &QtCast::Discovery::deviceLost, [](const QString &id) {
        qDebug() << "gone" << id;
    });
    discovery.start();
    \endcode

    A device is known by its QtCast::DeviceInfo::id, which stays the same when its name or address changes.
    deviceChanged() reports a new name or address, and the status text a device announces, such as the name of
    the application it runs.

    \section1 Connecting

    A QtCast::Device is a connection to one device. It is Connected once the device has sent its status, after
    which its volume and its applications are known, and kept up to date as the device reports changes:

    \code
    QtCast::Device device;
    QObject::connect(&device, &QtCast::Device::connected, [&device] {
        qDebug() << "volume" << device.volume() << "muted" << device.isMuted();
    });
    QObject::connect(&device, &QtCast::Device::statusChanged, [&device] {
        for (const QtCast::Application &app : device.applications())
            qDebug() << app.displayName << app.statusText;
    });
    QObject::connect(&device, &QtCast::Device::errorOccurred, [](QtCast::Device::Error, const QString &message) {
        qWarning() << message;
    });
    device.connectToDevice(info);   // or device.connectToHost("192.168.1.118")
    device.setVolume(0.3);
    \endcode

    \section1 Playing Media

    QtCast::MediaController plays a URL. The device fetches the media itself, so the URL must be one that the
    device can reach, such as a file served on the local network or on the internet. load() launches the Default
    Media Receiver if it does not run:

    \code
    QtCast::MediaController player(&device);
    QtCast::MediaMetadata about;
    about.title = QStringLiteral("Sintel");
    about.image = QUrl(QStringLiteral("https://example.com/sintel.jpg"));
    player.load(QUrl(QStringLiteral("https://example.com/sintel.mp4")), QStringLiteral("video/mp4"), about);

    QObject::connect(&player, &QtCast::MediaController::playerStateChanged, [&player](auto state) {
        if (state == QtCast::MediaController::Playing)
            qDebug() << "playing," << player.duration() << "seconds";
    });
    // Later:
    player.pause();
    player.seek(60);
    player.play();
    \endcode

    The Default Media Receiver plays the audio, video and picture formats of the Cast platform, among them MP4
    (H.264 and AAC), WebM, MP3, HLS and DASH. A live stream is loaded with \c live set, and has no duration.

    \section1 Your Own Receiver

    A receiver application registered with Google is launched with QtCast::Device::launch(). Its messages go with
    QtCast::Device::sendMessage() to its transport, once QtCast::Device::connectToTransport() has opened it, and
    what it sends back comes with messageReceived():

    \code
    const QString myApp = QStringLiteral("ABCD1234");
    const QString myNamespace = QStringLiteral("urn:x-cast:com.example.game");
    device.launch(myApp);
    QObject::connect(&device, &QtCast::Device::statusChanged, [&] {
        const QtCast::Application app = device.application(myApp);
        if (app.transportId.isEmpty())
            return;
        device.connectToTransport(app.transportId);
        device.sendMessage(app.transportId, myNamespace, {{"move", "left"}});
    });
    QObject::connect(&device, &QtCast::Device::messageReceived,
                     [&](const QString &, const QString &nameSpace, const QJsonObject &payload) {
                         if (nameSpace == myNamespace)
                             qDebug() << payload;
                     });
    \endcode

    \section1 Security

    The connection to a device is encrypted with TLS, but the device's certificate, which it signs itself, is not
    checked, and the Cast protocol's device authentication is not done: Nt Cast talks to whatever answers at the
    address. Use it on networks you trust.

    \section1 What Is Missing

    Nt Cast is a sender only; receivers are web applications that run on the device. There are no media queues,
    text tracks or per-stream volume, no IPv6 discovery, and no casting of the screen or of a local file without a
    server for it.
*/
