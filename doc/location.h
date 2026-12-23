// MIT License - see LICENSE
//
// Overview page about Nt Location for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-location.html
    \title Using Nt Location
    \ingroup guides
    \brief How to find addresses, calculate routes and show them on a map, in QML or in a Widgets application.

    Nt Location is the C++ and QML API of Qt Location, with OpenStreetMap as its built-in provider, and
    a map widget of its own for Widgets applications. Link with \c Nt::Location for geocoding and
    routing, and with \c Nt::LocationWidgets for the map:

    \code
    find_package(Nt6 REQUIRED)
    add_executable(planner main.cpp)
    target_link_libraries(planner PRIVATE Nt::LocationWidgets)   # brings Nt::Location
    \endcode

    \section1 Providers

    A QGeoServiceProvider is created by name. The \c osm provider is compiled in: it geocodes with
    Nominatim and routes with OSRM. Give it a User-Agent that names your application, as the
    public servers of OpenStreetMap require, and point it at servers of your own for anything more
    than light use, or to work on a closed network:

    \code
    QVariantMap parameters;
    parameters["osm.useragent"] = "AstuteMission/2.1";
    parameters["osm.geocoding.host"] = "http://nominatim.local:8080";
    parameters["osm.routing.host"] = "http://osrm.local:5000/route/v1/driving/";
    QGeoServiceProvider provider("osm", parameters);
    \endcode

    Qt loads providers as plugins. Nt has no plugins: a library or the application adds a provider
    with QGeoServiceProvider::registerServiceProvider() and a QGeoServiceProviderFactory that makes
    its engines.

    \section1 Geocoding

    QGeoCodingManager::geocode() finds the locations of an address, given as text or as a
    QGeoAddress, optionally inside an area; reverseGeocode() finds the address at a coordinate.
    Each returns a QGeoCodeReply that emits \c finished():

    \code
    QGeoCodeReply *reply = provider.geocodingManager()->geocode("Oxley Road, Graceville");
    connect(reply, &QGeoCodeReply::finished, this, [reply] {
        for (const QGeoLocation &location : reply->locations())
            qDebug() << location.address().text() << location.coordinate();
        reply->deleteLater();
    });
    \endcode

    \section1 Routing

    A QGeoRouteRequest names the waypoints and the travel mode. Each QGeoRoute has its distance,
    travel time and path, one leg between each pair of waypoints (routeLegs()), and a chain of
    QGeoRouteSegment objects whose QGeoManeuver gives the turn instructions:

    \code
    QGeoRouteRequest request(QGeoCoordinate(-27.52, 152.98), QGeoCoordinate(-27.47, 153.02));
    QGeoRouteReply *reply = provider.routingManager()->calculateRoute(request);
    connect(reply, &QGeoRouteReply::finished, this, [this, reply] {
        if (!reply->routes().isEmpty()) {
            const QGeoRoute route = reply->routes().first();
            for (QGeoRouteSegment s = route.firstRouteSegment(); s.isValid(); s = s.nextRouteSegment())
                qDebug() << s.maneuver().instructionText();
            map->addRoute(route, QColor(0, 120, 215), 5);
        }
        reply->deleteLater();
    });
    \endcode

    \section1 Maps in QML

    \c{import QtLocation} has the Map type of Qt Location, the items drawn on it, and the models that
    geocode and route through a Plugin. A target that links \c Nt::Location and \c Nt::Quick gets the
    module, as one that links Qt's does:

    \code
    import QtQuick
    import QtPositioning
    import QtLocation

    PositionSource { id: gps; nmeaSource: "socket://localhost:10110"; active: true }

    MapView {
        id: view
        anchors.fill: parent
        map.plugin: Plugin {
            name: "osm"
            PluginParameter { name: "osm.useragent"; value: "AstuteMission/2.1" }
            PluginParameter { name: "osm.mapping.offline.directory"; value: "/opt/maps/brisbane" }
        }
        map.center: QtPositioning.coordinate(-27.47, 153.02)
        map.zoomLevel: 13

        MapQuickItem {
            parent: view.map
            coordinate: gps.position.coordinate
            anchorPoint.x: 6
            anchorPoint.y: 6
            sourceItem: Rectangle { width: 12; height: 12; radius: 6; color: "red" }
        }
    }
    \endcode

    Map draws the same tiles as QGeoMapWidget, with the parameters of Qt's osm plugin:
    \c osm.mapping.custom.host (a URL with \c %z, \c %x and \c %y, or the address of a server whose
    tiles are at \c{<z>/<x>/<y>.png}), \c osm.mapping.offline.directory, \c osm.mapping.cache.directory,
    \c osm.useragent and \c osm.mapping.copyright, and the Nt-only \c nt.mapping.network, which
    \c false keeps off the network. The plugin \c itemsoverlay draws no tiles, only the items.

    MapQuickItem places any item at a coordinate; MapCircle, MapRectangle, MapPolyline, MapPolygon
    and MapRoute draw shapes and routes; fitViewportToMapItems() and fitViewportToGeoShape() frame
    them. Map itself does not respond to input, as in Qt 6: MapView pans when dragged and zooms with
    the wheel and a double click. GeocodeModel and RouteModel ask the Plugin's provider, and
    RouteModel's routes go straight into a MapRoute:

    \code
    RouteModel {
        id: routes
        plugin: Plugin { name: "osm" }
        autoUpdate: true
        query: RouteQuery {
            waypoints: [ QtPositioning.coordinate(-27.52, 152.98), QtPositioning.coordinate(-27.47, 153.02) ]
        }
        onStatusChanged: if (status === RouteModel.Ready) drawn.route = get(0)
    }
    MapRoute { id: drawn; parent: view.map; line.width: 5; line.color: "#0078d7" }
    \endcode

    \section1 The Map Widget

    Qt Location draws maps only in QML. QGeoMapWidget of Nt Location Widgets draws one in a Widgets
    application, from square Web Mercator tiles numbered \c{{z}/{x}/{y}}, as OpenStreetMap and most
    tile servers serve them. It looks for each tile in an offline directory, then a disk cache,
    and only then on the tile server, so a vehicle without a network can use tiles that were
    prepared beforehand:

    \code
    auto *map = new QGeoMapWidget;
    map->setOfflineDirectory("/opt/maps/brisbane");
    map->setTileUrlTemplate("http://tiles.local/{z}/{x}/{y}.png");
    map->setCopyrightText("© OpenStreetMap contributors");
    map->setCenter(QGeoCoordinate(-27.47, 153.02));
    map->setZoomLevel(13);
    const int vehicle = map->addMarker(QGeoCoordinate(-27.47, 153.02), Qt::red, "Callsign 1");
    connect(map, &QGeoMapWidget::clicked, this, [](const QGeoCoordinate &c) { qDebug() << c; });
    \endcode

    Markers, lines (QGeoPath), polygons with holes (QGeoPolygon), circles and routes are drawn on
    top, and moved or hidden by the number their add function returns. The user pans by dragging
    and zooms with the wheel, a double click or the keyboard.

    \section1 Differences from Qt Location

    There is no place manager (QPlaceManager) and no navigation, in C++ or QML. Providers are
    registered in code instead of loaded as plugins; \c osm is the only built-in one, and the only
    one whose maps Map draws. Map draws with QPainter, with no rotation (bearing), tilt, field of view
    or map types to choose from, and MapView has no pinch zoom. There is no MapItemView,
    MapItemGroup or MapCopyrightNotice; the copyright of the tiles is drawn in a corner of the map.
    Maps in Widgets applications are drawn by QGeoMapWidget, which Qt does not have.
*/
