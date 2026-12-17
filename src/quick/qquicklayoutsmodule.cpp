// MIT License - see LICENSE
// Registers the QtQuick.Layouts module with every QML engine.
#include "qqmlengine_p.h"
#include "qquicklayouts_p.h"

#include <QtQml/qqml.h>

namespace {

const char *const layoutsUri = "QtQuick.Layouts";

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                qmlRegisterModule(layoutsUri, 1, 15);
                qmlRegisterUncreatableType<QQuickLayout>(layoutsUri, 1, 0, "Layout",
                                                         QStringLiteral("Layout is only for attached properties"));
                qmlRegisterType<QQuickRowLayout>(layoutsUri, 1, 0, "RowLayout");
                qmlRegisterType<QQuickColumnLayout>(layoutsUri, 1, 0, "ColumnLayout");
                qmlRegisterType<QQuickGridLayout>(layoutsUri, 1, 0, "GridLayout");
                qmlRegisterType<QQuickStackLayout>(layoutsUri, 1, 0, "StackLayout");
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_layouts_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_layouts_qml_types = 1;        // NOLINT(readability-identifier-naming)
