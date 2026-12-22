// MIT License - see LICENSE
// Registers the QtLocation QML module with every QML engine: Plugin, Map, MapView, the map items, GeocodeModel,
// RouteModel and RouteQuery, and the value types route, routeSegment and routeManeuver.
#include "qdeclarativelocation_p.h"
#include "qgeovaluetypes_p.h"
#include "qqmlengine_p.h"

#include <QtLocation/qgeomaneuver.h>
#include <QtLocation/qgeoroute.h>
#include <QtLocation/qgeoroutesegment.h>
#include <QtQml/qqml.h>

namespace {

using namespace QtPositioningQuickPrivate;

ValueType routeType() {
    using R = QGeoRoute;
    ValueType t;
    t.type = QMetaType::fromType<R>();
    t.name = QStringLiteral("route");
    t.fields.push_back(readOnly("routeId", &R::routeId));
    t.fields.push_back(readOnly("bounds", &R::bounds));
    t.fields.push_back(readOnly("travelTime", &R::travelTime));
    t.fields.push_back(readOnly("distance", &R::distance));
    t.fields.push_back(readWrite("path", &R::path, &R::setPath));
    t.fields.push_back(readOnly("segments", &R::segments));
    t.fields.push_back(getter<R>("segmentsCount", [](const R &r) { return static_cast<int>(r.segmentsCount()); }));
    t.fields.push_back(getter<R>("travelMode", [](const R &r) { return static_cast<int>(r.travelMode()); }));
    t.fields.push_back(readOnly("extendedAttributes", &R::extendedAttributes));
    t.fields.push_back(readOnly("legIndex", &R::legIndex));
    t.fields.push_back(readOnly("routeLegs", &R::routeLegs));
    t.methods.push_back(method<R>("toString", 0, [](Runtime &, R &r, const Values &) {
        return Value::string(QStringLiteral("QGeoRoute(%1 m, %2 s, %3 points)")
                                 .arg(r.distance())
                                 .arg(r.travelTime())
                                 .arg(r.path().size()));
    }));
    return t;
}

ValueType segmentType() {
    using S = QGeoRouteSegment;
    ValueType t;
    t.type = QMetaType::fromType<S>();
    t.name = QStringLiteral("routeSegment");
    t.fields.push_back(readOnly("travelTime", &S::travelTime));
    t.fields.push_back(readOnly("distance", &S::distance));
    t.fields.push_back(readOnly("path", &S::path));
    t.fields.push_back(readOnly("maneuver", &S::maneuver));
    t.fields.push_back(readOnly("isLegLastSegment", &S::isLegLastSegment));
    return t;
}

ValueType maneuverType() {
    using M = QGeoManeuver;
    ValueType t;
    t.type = QMetaType::fromType<M>();
    t.name = QStringLiteral("routeManeuver");
    t.fields.push_back(readOnly("valid", &M::isValid));
    t.fields.push_back(readOnly("position", &M::position));
    t.fields.push_back(readOnly("instructionText", &M::instructionText));
    t.fields.push_back(getter<M>("direction", [](const M &m) { return static_cast<int>(m.direction()); }));
    t.fields.push_back(readOnly("timeToNextInstruction", &M::timeToNextInstruction));
    t.fields.push_back(readOnly("distanceToNextInstruction", &M::distanceToNextInstruction));
    t.fields.push_back(readOnly("waypoint", &M::waypoint));
    t.fields.push_back(getter<M>("waypointValid", [](const M &m) { return m.waypoint().isValid(); }));
    t.fields.push_back(readOnly("extendedAttributes", &M::extendedAttributes));
    return t;
}

void registerTypes() {
    registerValueType(routeType());
    registerValueType(segmentType());
    registerValueType(maneuverType());
    registerListType<QGeoRoute>();
    registerListType<QGeoRouteSegment>();

    const char *uri = "QtLocation";
    qmlRegisterModule(uri, 6, 10);
    qmlRegisterType<QDeclarativeGeoServiceProvider>(uri, 6, 0, "Plugin");
    qmlRegisterType<QDeclarativePluginParameter>(uri, 6, 0, "PluginParameter");
    qmlRegisterType<QDeclarativeGeoMap>(uri, 6, 0, "Map");
    qmlRegisterType<QDeclarativeGeoMapView>(uri, 6, 5, "MapView");
    qmlRegisterType<QDeclarativeGeoMapQuickItem>(uri, 6, 0, "MapQuickItem");
    qmlRegisterType<QDeclarativeCircleMapItem>(uri, 6, 0, "MapCircle");
    qmlRegisterType<QDeclarativeRectangleMapItem>(uri, 6, 0, "MapRectangle");
    qmlRegisterType<QDeclarativePolylineMapItem>(uri, 6, 0, "MapPolyline");
    qmlRegisterType<QDeclarativePolygonMapItem>(uri, 6, 0, "MapPolygon");
    qmlRegisterType<QDeclarativeRouteMapItem>(uri, 6, 0, "MapRoute");
    qmlRegisterUncreatableType<QDeclarativeGeoMapItemBase>(uri, 6, 0, "GeoMapItemBase",
                                                           QStringLiteral("GeoMapItemBase is abstract"));
    qmlRegisterAnonymousType<QDeclarativeMapLineProperties>(uri, 6);
    qmlRegisterType<QDeclarativeGeocodeModel>(uri, 6, 0, "GeocodeModel");
    qmlRegisterType<QDeclarativeGeoRouteModel>(uri, 6, 0, "RouteModel");
    qmlRegisterType<QDeclarativeGeoRouteQuery>(uri, 6, 0, "RouteQuery");
}

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                registerTypes();
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_location_qml_types; // NOLINT(readability-identifier-naming)
int nt_location_qml_types = 1;        // NOLINT(readability-identifier-naming)
