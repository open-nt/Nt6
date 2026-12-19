// MIT License - see LICENSE
// Registers the QtQuick.Dialogs module with every QML engine.
#include "qqmlengine_p.h"
#include "qquickdialogs_p.h"

#include <QtQml/qqml.h>

namespace {

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                const char *uri = "QtQuick.Dialogs";
                qmlRegisterModule(uri, 6, 9);
                qmlRegisterUncreatableType<QQuickAbstractDialog>(uri, 6, 0, "AbstractDialog",
                                                                 QStringLiteral("AbstractDialog is a base type"));
                qmlRegisterType<QQuickMessageDialog>(uri, 6, 0, "MessageDialog");
                qmlRegisterType<QQuickColorDialog>(uri, 6, 0, "ColorDialog");
                qmlRegisterType<QQuickFontDialog>(uri, 6, 0, "FontDialog");
                qmlRegisterType<QQuickFileDialog>(uri, 6, 0, "FileDialog");
                qmlRegisterType<QQuickFolderDialog>(uri, 6, 0, "FolderDialog");
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_dialogs_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_dialogs_qml_types = 1;        // NOLINT(readability-identifier-naming)
