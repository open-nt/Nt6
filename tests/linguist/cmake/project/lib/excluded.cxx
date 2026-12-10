// MIT License - see LICENSE
#include <QtCore/QCoreApplication>
#include <QtCore/QString>

QString excludedText() {
    return QCoreApplication::translate("Helper", "Left out by a pattern");
}
