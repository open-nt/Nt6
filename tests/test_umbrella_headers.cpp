// MIT License - see LICENSE
//
// The module headers bring in those of the modules they build on, as Qt's do: <QtSvgWidgets> alone is enough for
// classes of Qt Core, Qt GUI, Qt Widgets and Qt SVG, and <QtNetwork> for those of Qt Core.
#include <QtNetwork>
#include <QtSvgWidgets>

#include <cstdio>

int main() {
    int failures = 0;
    const auto check = [&failures](bool ok, const char *what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    };
    check(QThread::idealThreadCount() > 0, "Qt Core through <QtSvgWidgets>");
    check(QCryptographicHash::hash("a", QCryptographicHash::Md5).size() == 16, "QCryptographicHash");
    check(QColor(Qt::red).red() == 255, "Qt GUI through <QtSvgWidgets>");
    check(QSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed).horizontalPolicy() == QSizePolicy::Expanding,
          "Qt Widgets through <QtSvgWidgets>");
    check(!QSvgRenderer().isValid(), "Qt SVG through <QtSvgWidgets>");
    check(QHostAddress(QStringLiteral("127.0.0.1")).toIPv4Address() == 0x7f000001u, "Qt Network");
    if (failures == 0)
        std::puts("all umbrella header tests passed");
    return failures == 0 ? 0 : 1;
}
