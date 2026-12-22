// MIT License - see LICENSE
// Registers the QtPositioning QML module with every QML engine: PositionSource, Position, SatelliteSource,
// PluginParameter, Address, Location, the QtPositioning singleton, and the value types (coordinate and the shapes).
#include "qdeclarativepositioning_p.h"
#include "qgeovaluetypes_p.h"
#include "qqmlengine_p.h"

#include <QtQml/qqml.h>

namespace {

void registerTypes() {
    QtPositioningQuickPrivate::registerPositioningValueTypes();
    const char *uri = "QtPositioning";
    qmlRegisterModule(uri, 6, 10);
    qmlRegisterType<QDeclarativePositionSource>(uri, 6, 0, "PositionSource");
    qmlRegisterUncreatableType<QDeclarativePosition>(uri, 6, 0, "Position",
                                                     QStringLiteral("Position is read from a PositionSource"));
    qmlRegisterType<QDeclarativeSatelliteSource>(uri, 6, 5, "SatelliteSource");
    qmlRegisterType<QDeclarativePluginParameter>(uri, 6, 0, "PluginParameter");
    qmlRegisterType<QDeclarativeGeoAddress>(uri, 6, 0, "Address");
    qmlRegisterType<QDeclarativeGeoLocation>(uri, 6, 0, "Location");
    qmlRegisterSingletonType<QQuickPositioning>(uri, 6, 0, "QtPositioning", [](QQmlEngine *, QJSEngine *) {
        return static_cast<QObject *>(new QQuickPositioning);
    });
}

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *data) {
            static const bool registered = [] {
                registerTypes();
                return true;
            }();
            (void)registered;
            QtPositioningQuickPrivate::installValueHooks(data->rt);
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_positioning_qml_types; // NOLINT(readability-identifier-naming)
int nt_positioning_qml_types = 1;        // NOLINT(readability-identifier-naming)
