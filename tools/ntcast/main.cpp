// MIT License - see LICENSE
//
// ntcast: a quick test of Cast devices from the command line, with Nt Cast.
//
//   ntcast list [seconds]                     the devices that answer
//   ntcast status <device>                    volume and running applications
//   ntcast testcard <device> [--hold]         SMPTE colour bars on the screen, served from this computer
//   ntcast card <file.png>                    writes the colour bars to a file
//   ntcast play <device> <url> [type]         plays a URL with the Default Media Receiver
//   ntcast stop <device>                      stops what runs on the device
//   ntcast volume <device> <0..1>             sets the volume
//
// <device> is an address, or a name or id as `ntcast list` shows it.
#include "testcard.h"

#include <QtCast/QtCast>
#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qtimer.h>
#include <QtGui/qguiapplication.h>
#include <QtNetwork/qtcpsocket.h>

#include <cstdio>
#include <functional>

namespace {

int usage() {
    std::fprintf(stderr, "usage: ntcast list [seconds]\n"
                         "       ntcast status <device>\n"
                         "       ntcast testcard <device> [--hold]\n"
                         "       ntcast card <file.png>\n"
                         "       ntcast play <device> <url> [content-type]\n"
                         "       ntcast stop <device>\n"
                         "       ntcast volume <device> <0..1>\n"
                         "<device> is an address, or a name or id that `ntcast list` shows.\n");
    return 2;
}

void print(const QtCast::DeviceInfo &d) {
    std::printf("%-28s %-24s %-15s %s%s%s\n", qPrintable(d.name), qPrintable(d.model), qPrintable(d.address.toString()),
                qPrintable(d.id), d.statusText.isEmpty() ? "" : "  ", qPrintable(d.statusText));
    std::fflush(stdout);
}

// Finds `which` (an address, a name or an id) and hands it on, or fails after a while.
void resolve(const QString &which, const std::function<void(const QtCast::DeviceInfo &)> &found) {
    const QHostAddress address(which);
    if (!address.isNull()) {
        QtCast::DeviceInfo info;
        info.address = address;
        info.name = which;
        found(info);
        return;
    }
    auto *discovery = new QtCast::Discovery(qApp);
    QObject::connect(discovery, &QtCast::Discovery::deviceFound, discovery, [=](const QtCast::DeviceInfo &d) {
        if (d.name.compare(which, Qt::CaseInsensitive) != 0 && d.id.compare(which, Qt::CaseInsensitive) != 0)
            return;
        discovery->stop();
        discovery->deleteLater();
        found(d);
    });
    discovery->start();
    QTimer::singleShot(8000, discovery, [which] {
        std::fprintf(stderr, "ntcast: no device called %s answered\n", qPrintable(which));
        QCoreApplication::exit(1);
    });
}

// Connects to `info` and runs `then` once the device has sent its status.
QtCast::Device *connectTo(const QtCast::DeviceInfo &info, const std::function<void(QtCast::Device *)> &then) {
    auto *device = new QtCast::Device(qApp);
    QObject::connect(device, &QtCast::Device::errorOccurred, device, [](QtCast::Device::Error, const QString &m) {
        std::fprintf(stderr, "ntcast: %s\n", qPrintable(m));
        QCoreApplication::exit(1);
    });
    auto once = std::make_shared<bool>(false);
    QObject::connect(device, &QtCast::Device::connected, device, [device, then, once] {
        if (!*once) {
            *once = true;
            then(device);
        }
    });
    device->connectToDevice(info);
    return device;
}

void quitSoon(QtCast::Device *device, int milliseconds = 300) {
    QTimer::singleShot(milliseconds, device, [device] {
        device->disconnectFromDevice();
        QCoreApplication::quit();
    });
}

// The address of this computer that `device` reaches it on.
QHostAddress localAddressFor(const QtCast::DeviceInfo &device) {
    QTcpSocket probe;
    probe.connectToHost(device.address, device.port);
    if (!probe.waitForConnected(5000))
        return QHostAddress();
    const QHostAddress local = probe.localAddress();
    probe.abort();
    return local;
}

void testCard(const QtCast::DeviceInfo &info, bool hold) {
    const QHostAddress local = localAddressFor(info);
    if (local.isNull()) {
        std::fprintf(stderr, "ntcast: cannot reach %s\n", qPrintable(info.address.toString()));
        QCoreApplication::exit(1);
        return;
    }
    auto *server = new NtCastTool::FileServer(NtCastTool::png(NtCastTool::smpteBars()), "image/png", qApp);
    if (!server->listen(QHostAddress(QHostAddress::Any))) {
        std::fprintf(stderr, "ntcast: cannot serve the card: %s\n", qPrintable(server->errorString()));
        QCoreApplication::exit(1);
        return;
    }
    const QUrl url(QStringLiteral("http://%1:%2/smpte-bars.png").arg(local.toString()).arg(server->serverPort()));
    std::printf("serving %s\n", qPrintable(url.toString()));
    connectTo(info, [=](QtCast::Device *device) {
        auto *player = new QtCast::MediaController(device, device);
        QObject::connect(player, &QtCast::MediaController::errorOccurred, player, [](const QString &m) {
            std::fprintf(stderr, "ntcast: %s\n", qPrintable(m));
            QCoreApplication::exit(1);
        });
        QObject::connect(player, &QtCast::MediaController::playerStateChanged, player,
                         [=](QtCast::MediaController::PlayerState state) {
                             // The Default Media Receiver reports a picture it shows as paused.
                             if (state != QtCast::MediaController::Paused && state != QtCast::MediaController::Playing)
                                 return;
                             std::printf("%s shows the test card (fetched %d time%s)\n", qPrintable(info.name),
                                         server->fetches(), server->fetches() == 1 ? "" : "s");
                             std::fflush(stdout);
                             if (!hold)
                                 quitSoon(device, 2000);
                             else
                                 std::printf("serving until stopped (Ctrl+C)\n");
                         });
        QtCast::MediaMetadata about;
        about.title = QStringLiteral("SMPTE colour bars (ntcast)");
        player->load(url, QStringLiteral("image/png"), about);
    });
}

} // namespace

int main(int argc, char *argv[]) {
    // A QGuiApplication for QPainter on the test card; nothing is shown, so no display is needed.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    const QString command = args.value(0);
    if (command == QLatin1String("list")) {
        const int seconds = args.size() > 1 ? args.at(1).toInt() : 5;
        QtCast::Discovery discovery;
        QObject::connect(&discovery, &QtCast::Discovery::deviceFound, &discovery, print);
        discovery.start();
        QTimer::singleShot(std::max(seconds, 1) * 1000, &app, &QCoreApplication::quit);
        return app.exec();
    }
    if (command == QLatin1String("card") && args.size() == 2) {
        QFile file(args.at(1));
        if (!file.open(QIODevice::WriteOnly) || file.write(NtCastTool::png(NtCastTool::smpteBars())) <= 0) {
            std::fprintf(stderr, "ntcast: cannot write %s\n", qPrintable(args.at(1)));
            return 1;
        }
        return 0;
    }
    if (args.size() < 2)
        return usage();
    const QString which = args.at(1);
    if (command == QLatin1String("status")) {
        resolve(which, [](const QtCast::DeviceInfo &info) {
            connectTo(info, [info](QtCast::Device *device) {
                std::printf("%s: volume %.2f%s\n", qPrintable(info.name), device->volume(),
                            device->isMuted() ? ", muted" : "");
                for (const QtCast::Application &a : device->applications())
                    std::printf("  %s (%s) %s\n", qPrintable(a.displayName), qPrintable(a.appId),
                                qPrintable(a.statusText));
                quitSoon(device);
            });
        });
    } else if (command == QLatin1String("testcard")) {
        const bool hold = args.contains(QLatin1String("--hold"));
        resolve(which, [hold](const QtCast::DeviceInfo &info) { testCard(info, hold); });
    } else if (command == QLatin1String("play") && args.size() >= 3) {
        const QUrl url(args.at(2));
        const QString type = args.value(3, QStringLiteral("video/mp4"));
        resolve(which, [url, type](const QtCast::DeviceInfo &info) {
            connectTo(info, [url, type](QtCast::Device *device) {
                auto *player = new QtCast::MediaController(device, device);
                QObject::connect(player, &QtCast::MediaController::errorOccurred, player, [](const QString &m) {
                    std::fprintf(stderr, "ntcast: %s\n", qPrintable(m));
                    QCoreApplication::exit(1);
                });
                QObject::connect(player, &QtCast::MediaController::playerStateChanged, player,
                                 [device](QtCast::MediaController::PlayerState state) {
                                     if (state == QtCast::MediaController::Playing ||
                                         state == QtCast::MediaController::Paused) {
                                         std::printf("playing\n");
                                         quitSoon(device);
                                     }
                                 });
                player->load(url, type);
            });
        });
    } else if (command == QLatin1String("stop")) {
        resolve(which, [](const QtCast::DeviceInfo &info) {
            connectTo(info, [](QtCast::Device *device) {
                device->stopApplication();
                quitSoon(device, 1000);
            });
        });
    } else if (command == QLatin1String("volume") && args.size() == 3) {
        bool ok = false;
        const double level = args.at(2).toDouble(&ok);
        if (!ok)
            return usage();
        resolve(which, [level](const QtCast::DeviceInfo &info) {
            connectTo(info, [level](QtCast::Device *device) {
                device->setVolume(level);
                quitSoon(device, 1000);
            });
        });
    } else {
        return usage();
    }
    return app.exec();
}
