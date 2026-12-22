// MIT License - see LICENSE
//
// Tests for the QtLocation QML module on the offscreen platform: Map with tiles from an offline directory, a disk
// cache and a tile server played by the test; the map items drawn where their coordinates are; MapView panned with
// the mouse and zoomed with the wheel; and GeocodeModel, RouteModel and MapRoute against a provider of the test's
// own. The test links Nt Location and Nt Quick only: the QML modules come with them.
#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qbuffer.h>
#include <QtCore/qdir.h>
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qeventloop.h>
#include <QtCore/qfile.h>
#include <QtCore/qtemporarydir.h>
#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qimage.h>
#include <QtLocation/qgeocodereply.h>
#include <QtLocation/qgeocodingmanagerengine.h>
#include <QtLocation/qgeoroute.h>
#include <QtLocation/qgeoroutereply.h>
#include <QtLocation/qgeorouterequest.h>
#include <QtLocation/qgeoroutesegment.h>
#include <QtLocation/qgeoroutingmanagerengine.h>
#include <QtLocation/qgeoserviceprovider.h>
#include <QtLocation/qgeoserviceproviderfactory.h>
#include <QtNetwork/qtcpserver.h>
#include <QtNetwork/qtcpsocket.h>
#include <QtQml/qjsvalue.h>
#include <QtQml/qqmlcomponent.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickview.h>

#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

void spinEvents(int msecs) {
    QEventLoop loop;
    QTimer::singleShot(msecs, &loop, &QEventLoop::quit);
    loop.exec();
}

template <typename F> bool waitFor(F cond, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!cond() && timer.elapsed() < timeoutMs)
        spinEvents(5);
    return cond();
}

bool near(double a, double b, double tolerance) {
    const bool ok = std::fabs(a - b) <= tolerance;
    if (!ok)
        std::printf("  %.9f is not %.9f\n", a, b);
    return ok;
}

bool sameColor(QColor c, QColor expected, int tolerance = 10) {
    const bool ok = std::abs(c.red() - expected.red()) <= tolerance &&
                    std::abs(c.green() - expected.green()) <= tolerance &&
                    std::abs(c.blue() - expected.blue()) <= tolerance;
    if (!ok)
        std::printf("  pixel is %d,%d,%d, expected %d,%d,%d\n", c.red(), c.green(), c.blue(), expected.red(),
                    expected.green(), expected.blue());
    return ok;
}

// A small HTTP/1.1 server: each request is answered by the handler from its path, then closed.
class TileServer : public QObject {
public:
    std::function<QByteArray(const QString &path)> handler;
    QStringList requests;
    QList<QByteArray> userAgents;

    TileServer() {
        CHECK(m_server.listen(QHostAddress::LocalHost, 0));
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                connect(socket, &QIODevice::readyRead, socket, [this, socket, buffer] {
                    buffer->append(socket->readAll());
                    const qsizetype end = buffer->indexOf("\r\n\r\n");
                    if (end < 0)
                        return;
                    const QList<QByteArray> lines = buffer->left(end).split('\n');
                    const QString path = QString::fromLatin1(lines.value(0).trimmed().split(' ').value(1));
                    QByteArray agent;
                    for (const QByteArray &line : lines) {
                        if (line.toLower().startsWith("user-agent:"))
                            agent = line.mid(11).trimmed();
                    }
                    requests.append(path);
                    userAgents.append(agent);
                    const QByteArray body = handler ? handler(path) : QByteArray();
                    const QByteArray status = body.isEmpty() ? "404 Not Found" : "200 OK";
                    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: image/png\r\nContent-Length: " +
                                  QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                    buffer->clear();
                });
                connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    QString url(const QString &path) const {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path);
    }

private:
    QTcpServer m_server;
};

QByteArray png(const QColor &color) {
    QImage image(256, 256, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

// A view of 512 x 512 with the scene `body` in an Item that fills it.
struct Scene {
    QQuickView view;
    QQuickItem *root = nullptr;

    explicit Scene(const QByteArray &body) {
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.resize(512, 512);
        QQmlComponent component(view.engine());
        const QByteArray source = "import QtQuick\nimport QtPositioning\nimport QtLocation\nItem {\nwidth: 512; "
                                  "height: 512\n" +
                                  body + "\n}\n";
        component.setData(source, QUrl(QStringLiteral("file:///location.qml")));
        root = qobject_cast<QQuickItem *>(component.create());
        if (!root) {
            std::printf("  %s\n", component.errorString().toUtf8().constData());
            return;
        }
        root->setParentItem(view.contentItem());
        root->setSize(QSizeF(512, 512));
        view.show();
    }
    ~Scene() { delete root; }
    Scene(const Scene &) = delete;
    Scene &operator=(const Scene &) = delete;

    QImage grab() { return view.grabWindow(); }
    QObject *child(const char *name) const {
        return root ? root->findChild<QObject *>(QString::fromLatin1(name)) : nullptr;
    }
    void mouse(QEvent::Type type, QPointF pos) {
        const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, pos, pos, button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(&view, &event);
    }
};

QPointF screenOf(QObject *map, double latitude, double longitude) {
    QPointF p;
    QMetaObject::invokeMethod(map, "fromCoordinate", Q_RETURN_ARG(QPointF, p),
                              Q_ARG(QGeoCoordinate, QGeoCoordinate(latitude, longitude)), Q_ARG(bool, false));
    return p;
}

QColor pixelAt(const QImage &image, QPointF p) {
    return image.pixelColor(static_cast<int>(std::lround(p.x())), static_cast<int>(std::lround(p.y())));
}

void testMapTiles() {
    QTemporaryDir offline;
    QTemporaryDir cache;
    CHECK(offline.isValid() && cache.isValid());
    // Level 1 offline: the four tiles in different colours, except tile 1/1/1, which comes from the server.
    const QColor colours[2][2] = {{Qt::red, Qt::green}, {Qt::blue, Qt::yellow}};
    for (int x = 0; x < 2; ++x) {
        for (int y = 0; y < 2; ++y) {
            if (x == 1 && y == 1)
                continue;
            QDir().mkpath(offline.path() + QStringLiteral("/1/%1").arg(x));
            QImage image(256, 256, QImage::Format_RGB32);
            image.fill(colours[x][y]);
            CHECK(image.save(offline.path() + QStringLiteral("/1/%1/%2.png").arg(x).arg(y)));
        }
    }
    TileServer server;
    server.handler = [](const QString &path) {
        return path == QStringLiteral("/tiles/1/1/1.png") ? png(QColor(255, 0, 255)) : QByteArray();
    };
    const QByteArray body = R"(
    Map {
        id: map
        objectName: "map"
        anchors.fill: parent
        zoomLevel: 1
        center: QtPositioning.coordinate(0, 0)
        copyrightsVisible: false
        plugin: Plugin {
            name: "osm"
            PluginParameter { name: "osm.mapping.custom.host"; value: ")" +
                            server.url(QStringLiteral("/tiles/%z/%x/%y.png")).toUtf8() + R"(" }
            PluginParameter { name: "osm.mapping.offline.directory"; value: ")" +
                            offline.path().toUtf8() + R"(" }
            PluginParameter { name: "osm.mapping.cache.directory"; value: ")" +
                            cache.path().toUtf8() + R"(" }
            PluginParameter { name: "osm.useragent"; value: "NtQmlMapTest/1.0" }
        }
        property int loaded: 0
        onTilesLoaded: loaded++
    }
    )";
    Scene scene(body);
    QObject *map = scene.child("map");
    CHECK(map);
    if (!map)
        return;
    CHECK(map->property("mapReady").toBool());
    (void)scene.grab(); // draws the map, which asks for its tiles
    CHECK(waitFor([&] { return map->property("loaded").toInt() > 0; }));
    CHECK(map->property("pendingTiles").toInt() == 0);
    CHECK(server.requests == QStringList{QStringLiteral("/tiles/1/1/1.png")});
    CHECK(server.userAgents.value(0) == "NtQmlMapTest/1.0");
    QImage image = scene.grab();
    CHECK(sameColor(image.pixelColor(100, 100), Qt::red));
    CHECK(sameColor(image.pixelColor(100, 400), Qt::green));
    CHECK(sameColor(image.pixelColor(400, 100), Qt::blue));
    CHECK(sameColor(image.pixelColor(400, 400), QColor(255, 0, 255)));
    CHECK(QFile::exists(cache.path() + QStringLiteral("/1/1/1.png")));

    // From the cache, after the memory is cleared: the server is not asked again.
    QMetaObject::invokeMethod(map, "clearData");
    image = scene.grab();
    CHECK(sameColor(image.pixelColor(400, 400), QColor(255, 0, 255)));
    CHECK(server.requests.size() == 1);

    // A missing tile at level 2 is drawn from its parent at level 1, scaled up.
    map->setProperty("zoomLevel", 2);
    image = scene.grab();
    CHECK(sameColor(image.pixelColor(256 - 20, 256 - 20), Qt::red));
    CHECK(sameColor(image.pixelColor(256 + 20, 256 + 20), QColor(255, 0, 255)));

    // A plugin that Nt does not draw maps with gives an error.
    Scene other(R"(Map { objectName: "map"; anchors.fill: parent; plugin: Plugin { name: "no-such-plugin" } })");
    QObject *broken = other.child("map");
    CHECK(broken && !broken->property("mapReady").toBool());
    CHECK(broken && broken->property("error").toInt() == QGeoServiceProvider::NotSupportedError);
}

void testMapItems() {
    Scene scene(R"(
    Map {
        id: map
        objectName: "map"
        anchors.fill: parent
        color: "white"
        copyrightsVisible: false
        zoomLevel: 12
        center: QtPositioning.coordinate(-27.5, 153.0)
        plugin: Plugin { name: "itemsoverlay" }
        MapCircle {
            objectName: "circle"
            center: QtPositioning.coordinate(-27.47, 152.96)
            radius: 500
            color: "yellow"
        }
        MapRectangle {
            topLeft: QtPositioning.coordinate(-27.48, 153.03)
            bottomRight: QtPositioning.coordinate(-27.51, 153.06)
            color: "blue"
            border.width: 0
        }
        MapPolyline {
            objectName: "line"
            line.width: 8
            line.color: "#00c800"
            path: [ { latitude: -27.53, longitude: 152.95 }, { latitude: -27.53, longitude: 152.99 } ]
        }
        MapPolygon {
            color: "black"
            border.width: 0
            path: [ QtPositioning.coordinate(-27.45, 153.03), QtPositioning.coordinate(-27.45, 153.06),
                    QtPositioning.coordinate(-27.47, 153.045) ]
        }
        MapQuickItem {
            objectName: "marker"
            coordinate: QtPositioning.coordinate(-27.5, 153.0)
            anchorPoint.x: 5
            anchorPoint.y: 5
            sourceItem: Rectangle { width: 10; height: 10; color: "red" }
        }
    }
    property MapCircle extra: MapCircle {
        center: QtPositioning.coordinate(-27.55, 153.05)
        radius: 300
        color: "#ff8000"
    }
    property int itemCount: map.mapItems.length
    )");
    QObject *map = scene.child("map");
    CHECK(map);
    if (!map || !scene.root)
        return;
    CHECK(scene.root->property("itemCount").toInt() == 5);
    QImage image = scene.grab();
    CHECK(sameColor(pixelAt(image, screenOf(map, -27.47, 152.96)), Qt::yellow));
    CHECK(sameColor(pixelAt(image, screenOf(map, -27.495, 153.045)), Qt::blue));
    CHECK(sameColor(pixelAt(image, screenOf(map, -27.53, 152.97)), QColor(0, 200, 0)));
    CHECK(sameColor(pixelAt(image, screenOf(map, -27.455, 153.045)), Qt::black));
    CHECK(sameColor(pixelAt(image, screenOf(map, -27.5, 153.0)), Qt::red));
    CHECK(sameColor(image.pixelColor(5, 5), Qt::white));
    // The polyline's item covers its line, not the map.
    auto *line = qobject_cast<QQuickItem *>(scene.child("line"));
    CHECK(line && line->width() < 200 && line->height() < 20);

    // Moving the map moves the items with it.
    QMetaObject::invokeMethod(map, "pan", Q_ARG(int, 50), Q_ARG(int, 0));
    image = scene.grab();
    CHECK(sameColor(pixelAt(image, screenOf(map, -27.5, 153.0)), Qt::red));
    CHECK(near(screenOf(map, -27.5, 153.0).x(), 256 - 50, 0.5));

    // A coordinate and its point, both ways.
    QGeoCoordinate back;
    QMetaObject::invokeMethod(map, "toCoordinate", Q_RETURN_ARG(QGeoCoordinate, back),
                              Q_ARG(QPointF, screenOf(map, -27.52, 153.01)), Q_ARG(bool, true));
    CHECK(near(back.latitude(), -27.52, 1e-6) && near(back.longitude(), 153.01, 1e-6));

    // Items added and taken off from a script.
    QObject *extra = scene.root->property("extra").value<QObject *>();
    QJSValue add = scene.view.engine()->evaluate(QStringLiteral("(function(map, item) { map.addMapItem(item) })"));
    add.call({scene.view.engine()->newQObject(map), scene.view.engine()->newQObject(extra)});
    CHECK(scene.root->property("itemCount").toInt() == 6);
    image = scene.grab();
    CHECK(sameColor(pixelAt(image, screenOf(map, -27.55, 153.05)), QColor(255, 128, 0)));
    QJSValue remove =
        scene.view.engine()->evaluate(QStringLiteral("(function(map, item) { map.removeMapItem(item) })"));
    remove.call({scene.view.engine()->newQObject(map), scene.view.engine()->newQObject(extra)});
    CHECK(scene.root->property("itemCount").toInt() == 5);

    // Fitting the view to the items puts all of them on screen.
    map->setProperty("zoomLevel", 5);
    QMetaObject::invokeMethod(map, "fitViewportToMapItems");
    const double zoom = map->property("zoomLevel").toDouble();
    if (!(zoom > 11 && zoom < 14))
        std::printf("  zoom %f\n", zoom);
    CHECK(zoom > 11 && zoom < 14);
    for (const auto &c : {std::pair{-27.47, 152.96}, std::pair{-27.51, 153.06}, std::pair{-27.53, 152.95}}) {
        const QPointF p = screenOf(map, c.first, c.second);
        CHECK(p.x() >= 0 && p.x() <= 512 && p.y() >= 0 && p.y() <= 512);
    }
    QMetaObject::invokeMethod(map, "clearMapItems");
    CHECK(scene.root->property("itemCount").toInt() == 0);
}

void testMapView() {
    Scene scene(R"(
    MapView {
        id: view
        objectName: "view"
        anchors.fill: parent
        map.plugin: Plugin { name: "itemsoverlay" }
        map.zoomLevel: 10
        map.center: QtPositioning.coordinate(-27.5, 153.0)
        MapCircle {
            parent: view.map
            center: QtPositioning.coordinate(-27.5, 153.0)
            radius: 100
        }
    }
    property int itemCount: view.map.mapItems.length
    property real longitude: view.map.center.longitude
    property real zoom: view.map.zoomLevel
    )");
    QObject *view = scene.child("view");
    CHECK(view && scene.root);
    if (!view || !scene.root)
        return;
    auto *map = view->property("map").value<QQuickItem *>();
    CHECK(map && map->width() == 512);
    CHECK(near(scene.root->property("zoom").toDouble(), 10, 1e-9));
    CHECK(scene.root->property("itemCount").toInt() == 1); // an item whose parent is the view's map
    const double before = scene.root->property("longitude").toDouble();
    scene.mouse(QEvent::MouseButtonPress, QPointF(200, 200));
    scene.mouse(QEvent::MouseMove, QPointF(250, 200));
    scene.mouse(QEvent::MouseMove, QPointF(300, 200));
    scene.mouse(QEvent::MouseButtonRelease, QPointF(300, 200));
    const double after = scene.root->property("longitude").toDouble();
    // Dragging right by 100 pixels moves the map right, so the centre goes west by 100 pixels' worth.
    CHECK(near(before - after, 100.0 / (256.0 * 1024.0) * 360.0, 1e-6));

    QWheelEvent wheel(QPointF(256, 256), QPointF(256, 256), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&scene.view, &wheel);
    CHECK(near(scene.root->property("zoom").toDouble(), 10.5, 1e-9));
    view->setProperty("maximumZoomLevel", 10.25);
    CHECK(near(scene.root->property("zoom").toDouble(), 10.25, 1e-9));
}

// A provider of the test's own: every text geocodes to (1, 2), every coordinate reverse-geocodes to "Here", and
// every route goes straight through its waypoints.
class TestGeocoding : public QGeoCodingManagerEngine {
public:
    explicit TestGeocoding(const QVariantMap &parameters) : QGeoCodingManagerEngine(parameters) {}
    using QGeoCodingManagerEngine::geocode;
    QGeoCodeReply *geocode(const QString &text, int, int, const QGeoShape &) override {
        QGeoAddress address;
        address.setText(text);
        address.setCity(text);
        QGeoLocation location;
        location.setAddress(address);
        location.setCoordinate(QGeoCoordinate(1, 2));
        return reply({location});
    }
    QGeoCodeReply *reverseGeocode(const QGeoCoordinate &coordinate, const QGeoShape &) override {
        QGeoAddress address;
        address.setText(QStringLiteral("Here"));
        QGeoLocation location;
        location.setAddress(address);
        location.setCoordinate(coordinate);
        return reply({location, location});
    }

private:
    class Reply : public QGeoCodeReply {
    public:
        explicit Reply(QObject *parent) : QGeoCodeReply(parent) {}
        void finish(const QList<QGeoLocation> &locations) {
            setLocations(locations);
            setFinished(true);
        }
    };
    QGeoCodeReply *reply(const QList<QGeoLocation> &locations) {
        auto *r = new Reply(this);
        QTimer::singleShot(0, r, [r, locations] { r->finish(locations); });
        return r;
    }
};

class TestRouting : public QGeoRoutingManagerEngine {
public:
    explicit TestRouting(const QVariantMap &parameters) : QGeoRoutingManagerEngine(parameters) {}
    QGeoRouteReply *calculateRoute(const QGeoRouteRequest &request) override {
        auto *r = new Reply(request, this);
        QTimer::singleShot(0, r, [r, request] {
            QGeoManeuver maneuver;
            maneuver.setInstructionText(QStringLiteral("Turn left"));
            maneuver.setDirection(QGeoManeuver::DirectionLeft);
            maneuver.setPosition(request.waypoints().value(0));
            QGeoRouteSegment segment;
            segment.setDistance(1234);
            segment.setTravelTime(60);
            segment.setPath(request.waypoints());
            segment.setManeuver(maneuver);
            QGeoRoute route;
            route.setDistance(1234);
            route.setTravelTime(60);
            route.setPath(request.waypoints());
            route.setFirstRouteSegment(segment);
            r->finish({route});
        });
        return r;
    }

private:
    class Reply : public QGeoRouteReply {
    public:
        Reply(const QGeoRouteRequest &request, QObject *parent) : QGeoRouteReply(request, parent) {}
        void finish(const QList<QGeoRoute> &routes) {
            setRoutes(routes);
            setFinished(true);
        }
    };
};

class TestFactory : public QGeoServiceProviderFactory {
public:
    QGeoCodingManagerEngine *createGeocodingManagerEngine(const QVariantMap &parameters,
                                                          QGeoServiceProvider::Error *error, QString *) const override {
        *error = QGeoServiceProvider::NoError;
        return new TestGeocoding(parameters);
    }
    QGeoRoutingManagerEngine *createRoutingManagerEngine(const QVariantMap &parameters,
                                                         QGeoServiceProvider::Error *error, QString *) const override {
        *error = QGeoServiceProvider::NoError;
        return new TestRouting(parameters);
    }
};

void testModels() {
    QGeoServiceProvider::registerServiceProvider(QStringLiteral("test-geo"), std::make_shared<TestFactory>(),
                                                 QGeoServiceProvider::OnlineGeocodingFeature |
                                                     QGeoServiceProvider::ReverseGeocodingFeature,
                                                 QGeoServiceProvider::OnlineRoutingFeature);
    Scene scene(R"(
    Plugin { id: geo; objectName: "plugin"; name: "test-geo" }
    GeocodeModel { id: places; objectName: "places"; plugin: geo; query: "Graceville"; autoUpdate: true }
    GeocodeModel { id: reverse; objectName: "reverse"; plugin: geo; query: QtPositioning.coordinate(-27.5, 153.0) }
    GeocodeModel { id: orphan; objectName: "orphan" }
    RouteModel {
        id: routes
        objectName: "routes"
        plugin: geo
        autoUpdate: true
        query: RouteQuery {
            id: routeQuery
            waypoints: [ QtPositioning.coordinate(-27.5, 153.0), QtPositioning.coordinate(-27.52, 153.02) ]
            travelModes: RouteQuery.PedestrianTravel
        }
    }
    Map {
        id: map
        anchors.fill: parent
        plugin: Plugin { name: "itemsoverlay" }
        zoomLevel: 13
        center: QtPositioning.coordinate(-27.51, 153.01)
        MapRoute { id: shown; objectName: "shown"; line.width: 4; line.color: "red" }
    }
    property bool routing: geo.isAttached && geo.supportsRouting()
    property bool reverseGeocoding: geo.isAttached && geo.supportsGeocoding(Plugin.ReverseGeocodingFeature)
    property bool mapping: geo.isAttached && geo.supportsMapping()
    property string city: places.count > 0 ? places.get(0).address.city : ""
    property real placeLongitude: places.count > 0 ? places.get(0).coordinate.longitude : 0
    property int reverseCount: reverse.count
    property real distance: routes.count > 0 ? routes.get(0).distance : 0
    property int segments: routes.count > 0 ? routes.get(0).segments.length : 0
    property string instruction: routes.count > 0 ? routes.get(0).segments[0].maneuver.instructionText : ""
    property int pathPoints: routes.count > 0 ? routes.get(0).path.length : 0
    property bool showRoute: false
    onShowRouteChanged: shown.route = routes.get(0)
    )");
    QObject *places = scene.child("places");
    QObject *routes = scene.child("routes");
    CHECK(places && routes && scene.root);
    if (!places || !routes || !scene.root)
        return;
    CHECK(scene.root->property("routing").toBool());
    CHECK(scene.root->property("reverseGeocoding").toBool());
    CHECK(!scene.root->property("mapping").toBool());
    CHECK(places->property("status").toInt() == 2); // Loading
    CHECK(waitFor([&] { return places->property("status").toInt() == 1; }));
    CHECK(places->property("count").toInt() == 1);
    CHECK(scene.root->property("city").toString() == QStringLiteral("Graceville"));
    CHECK(near(scene.root->property("placeLongitude").toDouble(), 2, 1e-9));

    // Without autoUpdate, nothing is asked until update().
    QObject *reverse = scene.child("reverse");
    CHECK(reverse && reverse->property("status").toInt() == 0);
    QMetaObject::invokeMethod(reverse, "update");
    CHECK(waitFor([&] { return scene.root->property("reverseCount").toInt() == 2; }));
    QMetaObject::invokeMethod(reverse, "reset");
    CHECK(scene.root->property("reverseCount").toInt() == 0 && reverse->property("status").toInt() == 0);

    // A model without a plugin reports an error.
    QObject *orphan = scene.child("orphan");
    QMetaObject::invokeMethod(orphan, "update");
    CHECK(orphan->property("status").toInt() == 3);
    CHECK(orphan->property("error").toInt() == 1); // EngineNotSetError

    CHECK(waitFor([&] { return routes->property("status").toInt() == 1; }));
    CHECK(routes->property("count").toInt() == 1);
    CHECK(near(scene.root->property("distance").toDouble(), 1234, 1e-9));
    CHECK(scene.root->property("segments").toInt() == 1);
    CHECK(scene.root->property("instruction").toString() == QStringLiteral("Turn left"));
    CHECK(scene.root->property("pathPoints").toInt() == 2);
    auto *model = qobject_cast<QAbstractItemModel *>(routes);
    CHECK(model && model->roleNames().values().contains("routeData"));
    if (model) {
        const QVariant data = model->data(model->index(0, 0), model->roleNames().key("routeData"));
        CHECK(near(data.value<QGeoRoute>().distance(), 1234, 1e-9));
    }

    // The route drawn on the map.
    scene.root->setProperty("showRoute", true);
    QObject *shown = scene.child("shown");
    CHECK(shown && shown->property("path").value<QList<QGeoCoordinate>>().size() == 2);
    QImage image = scene.grab();
    QObject *mapObject = shown ? shown->parent() : nullptr;
    if (mapObject) {
        const QPointF a = screenOf(mapObject, -27.5, 153.0);
        const QPointF b = screenOf(mapObject, -27.52, 153.02);
        CHECK(sameColor(pixelAt(image, (a + b) / 2.0), Qt::red));
    }

    // Changing the query asks again.
    QObject *query = routes->property("query").value<QObject *>();
    CHECK(query);
    if (query) {
        QMetaObject::invokeMethod(query, "addWaypoint", Q_ARG(QGeoCoordinate, QGeoCoordinate(-27.53, 153.03)));
        CHECK(routes->property("status").toInt() == 2);
        CHECK(waitFor([&] { return routes->property("status").toInt() == 1; }));
        if (model)
            CHECK(
                model->data(model->index(0, 0), model->roleNames().key("routeData")).value<QGeoRoute>().path().size() ==
                3);
        CHECK(query->property("travelModes").toInt() == QGeoRouteRequest::PedestrianTravel);
    }
}

} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    testMapTiles();
    testMapItems();
    testMapView();
    testModels();
    if (g_failures == 0)
        std::printf("All location QML tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
