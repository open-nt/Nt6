// MIT License - see LICENSE
#include <QtCore/QCoreApplication>
#include <QtCore/QString>

QString legacyText() {
    return QCoreApplication::translate("Legacy", "Through qt_create_translation");
}
