// MIT License - see LICENSE
//
// Nt GUI and Nt Widgets on macOS: a window with widgets, its text, the clipboard and the events of a click and a key,
// on the platform that QT_QPA_PLATFORM names (cocoa when it names none). Run it on a Mac (see CMakeLists.txt); it
// prints PASS and writes what the window showed to window.png.
#include <QtWidgets>
#include <QClipboard>
#include <QProcess>
#include <QScreen>
#include <QtTest>
#include <cstdio>
static int bad = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);                                                           \
            ++bad;                                                                                                     \
        }                                                                                                              \
    } while (0)

static void pump(int ms) {
    QEventLoop l;
    QTimer::singleShot(ms, &l, &QEventLoop::quit);
    l.exec();
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    std::printf("platform: %s\n", qPrintable(QGuiApplication::platformName()));
    QScreen *s = QGuiApplication::primaryScreen();
    CHECK(s && s->geometry().width() > 0);
    if (s)
        std::printf("screen: %dx%d at %g dpi, ratio %g\n", s->geometry().width(), s->geometry().height(),
                    s->logicalDotsPerInch(), s->devicePixelRatio());
    QWidget w;
    w.setWindowTitle("Nt on macOS \xe2\x80\x94 \xc3\xa9");
    auto *layout = new QVBoxLayout(&w);
    auto *label = new QLabel("Hello from Nt Widgets on macOS");
    auto *edit = new QLineEdit;
    auto *button = new QPushButton("Press me");
    layout->addWidget(label);
    layout->addWidget(edit);
    layout->addWidget(button);
    int clicks = 0;
    QObject::connect(button, &QPushButton::clicked, [&] { ++clicks; });
    w.resize(360, 160);
    w.show();
    pump(300);
    CHECK(w.isVisible());
    CHECK(w.windowHandle() && w.windowHandle()->isExposed());
    CHECK(QFontMetrics(label->font()).horizontalAdvance(label->text()) > 50);

    QTest::mouseClick(button, Qt::LeftButton);
    CHECK(clicks == 1);
    edit->setFocus();
    QTest::keyClicks(edit, "abc");
    CHECK(edit->text() == "abc");

    QGuiApplication::clipboard()->setText("from Nt");
    CHECK(QGuiApplication::clipboard()->text() == "from Nt");

    const QImage shot = w.grab().toImage();
    CHECK(!shot.isNull());
    // Something other than the background was drawn: the text of the label, the frame of the line edit.
    if (!shot.isNull()) {
        const QRgb bg = shot.pixel(1, 1);
        int other = 0;
        for (int y = 0; y < shot.height(); y += 2)
            for (int x = 0; x < shot.width(); x += 2)
                other += shot.pixel(x, y) != bg;
        CHECK(other > 100);
        shot.save("window.png");
    }
    // What macOS itself shows of the window, to look at in the artifacts of CI (the runner may show only the
    // desktop if the terminal may not record the screen).
    if (QGuiApplication::platformName() == QLatin1String("cocoa")) {
        const QRect frame = w.frameGeometry();
        QProcess::execute("/usr/sbin/screencapture",
                          {"-x", "-R",
                           QString("%1,%2,%3,%4").arg(frame.x()).arg(frame.y()).arg(frame.width()).arg(frame.height()),
                           "screen.png"});
    }
    w.close();
    pump(100);
    std::printf(bad ? "FAILED %d\n" : "PASS\n", bad);
    return bad ? 1 : 0;
}
