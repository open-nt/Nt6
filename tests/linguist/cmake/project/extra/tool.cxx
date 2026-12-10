// MIT License - see LICENSE
#include <QtCore/QCoreApplication>
#include <cstdio>

int main() {
    std::puts(qPrintable(QCoreApplication::translate("Tool", "Not collected")));
}
