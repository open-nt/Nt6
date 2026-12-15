// MIT License - see LICENSE
#include <QCoreApplication>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    const QString text = QCoreApplication::translate("main", "Inventory starts");
    return text.isEmpty();
}
