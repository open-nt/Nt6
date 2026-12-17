// MIT License - see LICENSE
//
// The wayland platform end to end, with no display server: this program is both sides. Run plainly, it is a
// compositor (Nt Wayland Compositor, on its own socket in a temporary XDG_RUNTIME_DIR) that starts itself again
// with --client. The client is an ordinary Nt GUI program on the wayland platform: it shows windows painted with
// QPainter and prints every event that reaches them, one line each. The compositor checks the pixels the client
// commits, sends it input, configures and closes it, and reads the client's lines to see what arrived.
#include <QtGui>
#include <QtWaylandCompositor/QtWaylandCompositor>

#include <cstdio>
#include <cstdlib>
#include <functional>

#include <unistd.h>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

constexpr int kWidth = 64;
constexpr int kHeight = 48;

void say(const QString &line) {
    std::printf("%s\n", line.toUtf8().constData());
    std::fflush(stdout);
}

// The client's windows: one color each, and every event they get printed.
class Window : public QRasterWindow {
public:
    Window(const QString &name, QColor color) : m_name(name), m_color(color) {}

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(QRect(QPoint(0, 0), size()), m_color);
    }
    void resizeEvent(QResizeEvent *e) override {
        say(QStringLiteral("%1 resize %2 %3").arg(m_name).arg(e->size().width()).arg(e->size().height()));
    }
    void mousePressEvent(QMouseEvent *e) override {
        say(QStringLiteral("%1 press %2 %3 %4")
                .arg(m_name)
                .arg(e->position().x())
                .arg(e->position().y())
                .arg(static_cast<int>(e->button())));
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        say(QStringLiteral("%1 release %2 %3").arg(m_name).arg(e->position().x()).arg(e->position().y()));
    }
    void wheelEvent(QWheelEvent *e) override {
        say(QStringLiteral("%1 wheel %2").arg(m_name).arg(e->angleDelta().y()));
    }
    void keyPressEvent(QKeyEvent *e) override {
        say(QStringLiteral("%1 key %2 %3 %4")
                .arg(m_name)
                .arg(e->key())
                .arg(static_cast<int>(e->modifiers()))
                .arg(e->text().isEmpty() ? QStringLiteral("-") : e->text()));
        if (e->key() == Qt::Key_P)
            emitPopup();
    }
    void keyReleaseEvent(QKeyEvent *e) override { say(QStringLiteral("%1 keyrelease %2").arg(m_name).arg(e->key())); }
    void touchEvent(QTouchEvent *e) override {
        const char *type = e->type() == QEvent::TouchBegin    ? "begin"
                           : e->type() == QEvent::TouchUpdate ? "update"
                           : e->type() == QEvent::TouchEnd    ? "end"
                                                              : "cancel";
        QString line = QStringLiteral("%1 touch %2 %3").arg(m_name, QLatin1String(type)).arg(e->points().size());
        for (const QEventPoint &p : e->points())
            line += QStringLiteral(" %1,%2").arg(p.position().x()).arg(p.position().y());
        say(line);
        e->accept();
    }
    void focusInEvent(QFocusEvent *) override { say(m_name + QStringLiteral(" focusin")); }
    void focusOutEvent(QFocusEvent *) override { say(m_name + QStringLiteral(" focusout")); }
    void closeEvent(QCloseEvent *e) override {
        say(m_name + QStringLiteral(" close"));
        e->accept();
        if (m_name == QLatin1String("main"))
            QCoreApplication::quit();
    }

public:
    std::function<void()> emitPopup = [] {};

private:
    QString m_name;
    QColor m_color;
};

int runClient(int argc, char **argv) {
    QGuiApplication::setDesktopFileName(QStringLiteral("org.open-nt.wayland-test"));
    QGuiApplication app(argc, argv);
    say(QStringLiteral("platform ") + QGuiApplication::platformName());
    if (QCoreApplication::arguments().contains(QStringLiteral("--probe")))
        return 0;
    QScreen *screen = QGuiApplication::primaryScreen();
    say(QStringLiteral("screen %1 %2").arg(screen->geometry().width()).arg(screen->geometry().height()));

    Window main(QStringLiteral("main"), Qt::red);
    main.setTitle(QStringLiteral("Nt wayland test"));
    main.resize(kWidth, kHeight);
    Window popup(QStringLiteral("popup"), Qt::green);
    popup.setFlags(Qt::Popup);
    popup.setTransientParent(&main);
    main.emitPopup = [&] {
        popup.setGeometry(QRect(main.geometry().topLeft() + QPoint(10, 12), QSize(30, 20)));
        popup.show();
    };
    main.show();
    return app.exec();
}

// The client's output, a line at a time.
class ClientOutput {
public:
    explicit ClientOutput(QProcess &process) : m_process(process) {}

    // Waits for a line that starts with \a prefix, and returns it; the lines before it are kept for has().
    QString waitForLine(const QString &prefix, int timeout = 5000) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeout) {
            readLines();
            for (int i = m_next; i < m_lines.size(); ++i) {
                if (m_lines[i].startsWith(prefix)) {
                    m_next = i + 1;
                    return m_lines[i];
                }
            }
            QCoreApplication::processEvents();
            usleep(1000);
        }
        std::printf("no line starting with \"%s\"; the client said:\n", prefix.toUtf8().constData());
        for (const QString &line : m_lines)
            std::printf("  %s\n", line.toUtf8().constData());
        return QString();
    }

private:
    void readLines() {
        while (m_process.canReadLine())
            m_lines.append(QString::fromUtf8(m_process.readLine()).trimmed());
    }

    QProcess &m_process;
    QStringList m_lines;
    int m_next = 0;
};

bool waitFor(const std::function<bool()> &condition, int timeout = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeout) {
        QCoreApplication::processEvents();
        usleep(1000);
    }
    QCoreApplication::processEvents();
    return condition();
}

QRgb pixelOf(QWaylandSurface *surface, int x, int y) {
    const QImage image = surface->currentBuffer().image();
    return image.isNull() ? 0 : image.pixel(x, y);
}

QProcessEnvironment clientEnvironment(const QString &runtimeDir, const QString &socket) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("XDG_RUNTIME_DIR"), runtimeDir);
    env.insert(QStringLiteral("WAYLAND_DISPLAY"), socket);
    env.remove(QStringLiteral("DISPLAY"));
    env.remove(QStringLiteral("QT_QPA_PLATFORM"));
    return env;
}

// With no compositor at the socket, the wayland platform fails and the next platform of the list takes over.
void testFallback(const QString &runtimeDir) {
    QProcess client;
    QProcessEnvironment env = clientEnvironment(runtimeDir, QStringLiteral("no-such-socket"));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("wayland;offscreen"));
    client.setProcessEnvironment(env);
    client.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--client"), QStringLiteral("--probe")});
    CHECK(client.waitForFinished(10000));
    CHECK(client.exitCode() == 0);
    CHECK(QString::fromUtf8(client.readAllStandardOutput()).trimmed() == QLatin1String("platform offscreen"));
}

void testClient(const QString &runtimeDir) {
    QWaylandCompositor compositor;
    compositor.setSocketName("nt-gui-test-0");
    QWaylandOutput output(&compositor, nullptr);
    output.addMode(QWaylandOutputMode(QSize(800, 600), 60000), true);
    QWaylandXdgShell shell(&compositor);
    QWaylandXdgToplevel *toplevel = nullptr;
    QWaylandXdgSurface *xdgSurface = nullptr;
    QObject::connect(&shell, &QWaylandXdgShell::toplevelCreated, [&](QWaylandXdgToplevel *t, QWaylandXdgSurface *x) {
        toplevel = t;
        xdgSurface = x;
    });
    QWaylandXdgPopup *popup = nullptr;
    QWaylandXdgSurface *popupSurface = nullptr;
    QObject::connect(&shell, &QWaylandXdgShell::popupCreated, [&](QWaylandXdgPopup *p, QWaylandXdgSurface *x) {
        popup = p;
        popupSurface = x;
    });
    compositor.create();
    CHECK(compositor.isCreated());

    // No QT_QPA_PLATFORM and no DISPLAY: WAYLAND_DISPLAY alone makes wayland the default.
    QProcess client;
    client.setProcessEnvironment(clientEnvironment(runtimeDir, QStringLiteral("nt-gui-test-0")));
    client.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    client.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--client")});
    CHECK(client.waitForStarted());
    ClientOutput out(client);
    CHECK(out.waitForLine(QStringLiteral("platform")) == QLatin1String("platform wayland"));
    CHECK(out.waitForLine(QStringLiteral("screen")) == QLatin1String("screen 800 600"));

    // The toplevel, with its title and the application's id; it draws once configured.
    CHECK(waitFor([&] { return toplevel != nullptr; }));
    if (!toplevel) {
        client.kill();
        return;
    }
    QWaylandSurface *surface = xdgSurface->surface();
    CHECK(waitFor([&] { return toplevel->title() == QLatin1String("Nt wayland test"); }));
    CHECK(toplevel->appId() == QLatin1String("org.open-nt.wayland-test"));
    toplevel->sendConfigure(QSize(0, 0), QList<QWaylandXdgToplevel::State>{QWaylandXdgToplevel::ActivatedState});
    CHECK(waitFor([&] { return surface->hasContent(); }));
    CHECK(surface->bufferSize() == QSize(kWidth, kHeight));
    CHECK(pixelOf(surface, 0, 0) == qRgb(255, 0, 0));
    CHECK(pixelOf(surface, kWidth - 1, kHeight - 1) == qRgb(255, 0, 0));

    // Keys: the focus first, then a letter, a shifted digit and a release.
    QWaylandSeat *seat = compositor.defaultSeat();
    CHECK(seat->setKeyboardFocus(surface));
    CHECK(!out.waitForLine(QStringLiteral("main focusin")).isEmpty());
    seat->sendKeyEvent(Qt::Key_A, true);
    seat->sendKeyEvent(Qt::Key_A, false);
    CHECK(out.waitForLine(QStringLiteral("main key ")) == QStringLiteral("main key %1 0 a").arg(Qt::Key_A));
    CHECK(out.waitForLine(QStringLiteral("main keyrelease")) == QStringLiteral("main keyrelease %1").arg(Qt::Key_A));
    seat->sendKeyEvent(Qt::Key_Shift, true);
    seat->sendKeyEvent(Qt::Key_1, true);
    seat->sendKeyEvent(Qt::Key_1, false);
    seat->sendKeyEvent(Qt::Key_Shift, false);
    CHECK(out.waitForLine(QStringLiteral("main key ")) ==
          QStringLiteral("main key %1 0 -").arg(Qt::Key_Shift)); // a modifier's press lacks its own modifier
    CHECK(out.waitForLine(QStringLiteral("main key ")) ==
          QStringLiteral("main key %1 %2 !").arg(Qt::Key_Exclam).arg(static_cast<int>(Qt::ShiftModifier)));

    // The pointer: a click where it entered, then a wheel notch.
    QWaylandView view;
    view.setSurface(surface);
    seat->sendMouseMoveEvent(&view, QPointF(10, 20));
    seat->sendMousePressEvent(Qt::LeftButton);
    seat->sendMouseReleaseEvent(Qt::LeftButton);
    CHECK(out.waitForLine(QStringLiteral("main press")) ==
          QStringLiteral("main press 10 20 %1").arg(static_cast<int>(Qt::LeftButton)));
    CHECK(out.waitForLine(QStringLiteral("main release")) == QLatin1String("main release 10 20"));
    seat->sendMouseWheelEvent(Qt::Vertical, 120);
    CHECK(out.waitForLine(QStringLiteral("main wheel")) == QLatin1String("main wheel 120"));

    // Touch: two fingers down in one frame, one moves, both lift.
    seat->sendTouchPointPressed(surface, 0, QPointF(5, 6));
    seat->sendTouchPointPressed(surface, 1, QPointF(30, 40));
    seat->sendTouchFrameEvent(surface->client());
    CHECK(out.waitForLine(QStringLiteral("main touch")) == QLatin1String("main touch begin 2 5,6 30,40"));
    seat->sendTouchPointMoved(surface, 1, QPointF(31, 41));
    seat->sendTouchFrameEvent(surface->client());
    CHECK(out.waitForLine(QStringLiteral("main touch")) == QLatin1String("main touch update 2 5,6 31,41"));
    seat->sendTouchPointReleased(surface, 0, QPointF(5, 6));
    seat->sendTouchPointReleased(surface, 1, QPointF(31, 41));
    seat->sendTouchFrameEvent(surface->client());
    CHECK(out.waitForLine(QStringLiteral("main touch")) == QLatin1String("main touch end 2 5,6 31,41"));

    // The compositor resizes the window: a new buffer of the new size.
    toplevel->sendConfigure(QSize(100, 80), QList<QWaylandXdgToplevel::State>{QWaylandXdgToplevel::ActivatedState});
    CHECK(out.waitForLine(QStringLiteral("main resize 100")) == QLatin1String("main resize 100 80"));
    CHECK(waitFor([&] { return surface->bufferSize() == QSize(100, 80); }));
    CHECK(waitFor([&] { return pixelOf(surface, 99, 79) == qRgb(255, 0, 0); }));

    // A popup, placed against the window it belongs to; the compositor dismisses it.
    seat->sendKeyEvent(Qt::Key_P, true);
    seat->sendKeyEvent(Qt::Key_P, false);
    CHECK(waitFor([&] { return popup != nullptr; }));
    if (popup) {
        CHECK(popup->parentXdgSurface() == xdgSurface);
        CHECK(popup->unconstrainedPosition() == QPoint(10, 12));
        CHECK(popup->positionerSize() == QSize(30, 20));
        popup->sendConfigure(QRect(10, 12, 30, 20));
        QWaylandSurface *popupWl = popupSurface->surface();
        CHECK(waitFor([&] { return popupWl->hasContent(); }));
        CHECK(popupWl->bufferSize() == QSize(30, 20));
        CHECK(pixelOf(popupWl, 15, 10) == qRgb(0, 255, 0));
        popup->sendPopupDone();
        CHECK(!out.waitForLine(QStringLiteral("popup close")).isEmpty());
    }

    // The compositor asks the window to close; the client quits.
    toplevel->sendClose();
    CHECK(!out.waitForLine(QStringLiteral("main close")).isEmpty());
    CHECK(waitFor([&] { return client.state() == QProcess::NotRunning; }));
    CHECK(client.exitStatus() == QProcess::NormalExit && client.exitCode() == 0);
    if (client.state() != QProcess::NotRunning)
        client.kill();
}

} // namespace

int main(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--client") == 0)
            return runClient(argc, argv);
    }

    QCoreApplication app(argc, argv);
    QTemporaryDir runtimeDir;
    CHECK(runtimeDir.isValid());
    qputenv("XDG_RUNTIME_DIR", runtimeDir.path().toUtf8());

    testFallback(runtimeDir.path());
    testClient(runtimeDir.path());

    if (g_failures == 0)
        std::printf("All wayland platform tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
