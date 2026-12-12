// MIT License - see LICENSE
//
// Overview page about Nt Location for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-location.html
    \title Using Nt Location
    \ingroup guides
    \brief How to find addresses, calculate routes and show them on a map in a Widgets application.

    Nt Location is the C++ API of Qt Location, with OpenStreetMap as its built-in provider, and a
    map widget of its own for Widgets applications. Link with \c Nt::Location for geocoding and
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

    There is no place manager (QPlaceManager), no navigation, and no QML. Providers are registered
    in code instead of loaded as plugins; \c osm is the only built-in one. Maps are drawn by
    QGeoMapWidget, which Qt does not have.
*/
