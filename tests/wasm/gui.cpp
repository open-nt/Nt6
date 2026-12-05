// MIT License - see LICENSE
//
// The wasm platform of Nt GUI in a browser: a window drawn with QPainter, with text from the fonts that Nt GUI embeds.
// Open the page (see CMakeLists.txt); once the checks pass, the window's title, which is the page's, reads
// "Nt wasm: PASS".
#include <QtCore>
#include <QtGui>

#include <cstdio>

namespace {

class Window : public QRasterWindow {
public:
    int paints = 0;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(QRect(0, 0, width(), height()), QColor(181, 72, 31));
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(255, 210, 63));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(width() * 0.75, height() * 0.4), 60, 60);
        QFont font;
        font.setPixelSize(28);
        p.setFont(font);
        p.setPen(Qt::white);
        p.drawText(QRect(0, 0, width(), height()), Qt::AlignCenter, QStringLiteral("Hello from Nt on the web"));
        ++paints;
    }
};

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    Window window;
    window.resize(640, 360);
    window.show();
    QTimer::singleShot(300, &window, [&window] {
        QStringList problems;
        if (QGuiApplication::platformName() != QLatin1String("wasm"))
            problems << QStringLiteral("platform %1").arg(QGuiApplication::platformName());
        if (!window.isExposed())
            problems << QStringLiteral("not exposed");
        if (window.paints == 0)
            problems << QStringLiteral("not painted");
        if (!QFontDatabase::families().contains(QStringLiteral("Noto Sans")))
            problems << QStringLiteral("no Noto Sans");
        QFont font;
        font.setPixelSize(28);
        if (QFontMetrics(font).horizontalAdvance(QStringLiteral("Kelly")) <= 0)
            problems << QStringLiteral("text has no width");
        const QString verdict =
            problems.isEmpty() ? QStringLiteral("PASS") : QStringLiteral("FAIL ") + problems.join(QStringLiteral(", "));
        std::printf("Nt wasm: %s\n", qPrintable(verdict));
        window.setTitle(QStringLiteral("Nt wasm: ") + verdict);
    });
    return app.exec();
}
