// MIT License - see LICENSE
//
// Nt widgets on a board's own display and touch screen. Each widget reports on the console what it was given, so
// that a first run on hardware shows whether touches land where they are drawn.
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSlider>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>
#include <QtGui/QScreen>

#include <cstdio>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    const QScreen *screen = QGuiApplication::primaryScreen();
    std::printf("Nt GUI demo on the %s platform, screen %dx%d at %.2fx\n", qPrintable(QGuiApplication::platformName()),
                screen ? screen->geometry().width() : 0, screen ? screen->geometry().height() : 0,
                screen ? screen->devicePixelRatio() : 0.0);

    QWidget window;
    auto *layout = new QVBoxLayout(&window);
    auto *title = new QLabel(QStringLiteral("Nt on Zephyr"));
    QFont big = title->font();
    big.setPointSizeF(big.pointSizeF() * 1.6);
    big.setBold(true);
    title->setFont(big);
    layout->addWidget(title);

    auto *button = new QPushButton(QStringLiteral("Tap me"));
    int taps = 0;
    QObject::connect(button, &QPushButton::clicked, [button, &taps] {
        ++taps;
        button->setText(QStringLiteral("Tapped %1 times").arg(taps));
        std::printf("button tapped (%d)\n", taps);
    });
    layout->addWidget(button);

    auto *slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 100);
    auto *value = new QLabel(QStringLiteral("0"));
    QObject::connect(slider, &QSlider::valueChanged, [value](int v) {
        value->setNum(v);
        std::printf("slider %d\n", v);
    });
    layout->addWidget(slider);
    layout->addWidget(value);

    auto *check = new QCheckBox(QStringLiteral("A check box"));
    QObject::connect(check, &QCheckBox::toggled, [](bool on) { std::printf("check box %s\n", on ? "on" : "off"); });
    layout->addWidget(check);

    auto *field = new QLineEdit;
    field->setPlaceholderText(QStringLiteral("Typed text, from a USB keyboard"));
    QObject::connect(field, &QLineEdit::textChanged,
                     [](const QString &text) { std::printf("text \"%s\"\n", qPrintable(text)); });
    layout->addWidget(field);

    auto *dialog = new QPushButton(QStringLiteral("Show a dialog"));
    QObject::connect(dialog, &QPushButton::clicked, &window, [&window] {
        const auto answer = QMessageBox::question(&window, QStringLiteral("Nt on Zephyr"),
                                                  QStringLiteral("Does the dialog sit in the middle of the screen?"));
        std::printf("dialog answered %s\n", answer == QMessageBox::Yes ? "yes" : "no");
    });
    layout->addWidget(dialog);
    layout->addStretch();

    window.show();
    return app.exec();
}
