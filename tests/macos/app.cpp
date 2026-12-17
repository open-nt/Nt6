// MIT License - see LICENSE
//
// A small app bundle, "Nt Hello.app", that the macOS workflow packs into a .dmg with ntmacdeployqt. Given
// --self-test it shows its window, checks that it was drawn and quits, printing PASS.
#include <QtWidgets>
#include <cstdio>
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    QWidget w;
    w.setWindowTitle("Nt Hello");
    auto *layout = new QVBoxLayout(&w);
    auto *label = new QLabel("Hello from Nt on macOS");
    layout->addWidget(label);
    auto *button = new QPushButton("Quit");
    layout->addWidget(button);
    QObject::connect(button, &QPushButton::clicked, &app, &QApplication::quit);
    w.resize(320, 120);
    w.show();
    if (app.arguments().contains("--self-test")) {
        QTimer::singleShot(500, [&] {
            const QImage shot = w.grab().toImage();
            const bool drawn = !shot.isNull() && shot.width() > 0 && label->isVisible();
            std::printf("platform %s: %s\n", qPrintable(QGuiApplication::platformName()), drawn ? "PASS" : "FAIL");
            std::fflush(stdout);
            app.exit(drawn ? 0 : 1);
        });
    }
    return app.exec();
}
