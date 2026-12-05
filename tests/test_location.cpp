// MIT License - see LICENSE
//
// Nt Location: the value classes of routing, polyline decoding, a provider registered by the application, and the
// OpenStreetMap provider (Nominatim geocoding and OSRM routing) against a mock HTTP server on the loopback interface;
// and QGeoMapWidget with tiles from an offline directory and from a mock tile server, coordinates both ways, items,
// clicks, panning and zooming.
#include <QtCore>
#include <QtGui>
#include <QtLocation>
#include <QtLocationWidgets>
#include <QtNetwork>
#include <QtPositioning>
#include <QtWidgets>

#include "qgeoosm_p.h"

#include <cmath>
#include <cstdio>
#include <functional>

static int g_failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                                                \
            ++g_failures;                                                                                              \
        }                                                                                                              \
    } while (0)

namespace {

bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

bool waitFor(const std::function<bool()> &done, int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!done()) {
        if (timer.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return true;
}

// Google's encoded polyline algorithm, to make OSRM geometries for the mock server.
QByteArray encodePolyline(const QList<QGeoCoordinate> &path, int precision) {
    const double factor = std::pow(10.0, precision);
    QByteArray out;
    qint64 lastLat = 0, lastLon = 0;
    const auto put = [&out](qint64 value) {
        quint64 v = value < 0 ? ~(static_cast<quint64>(value) << 1) : static_cast<quint64>(value) << 1;
        while (v >= 0x20) {
            out.append(static_cast<char>((0x20 | (v & 0x1f)) + 63));
            v >>= 5;
        }
        out.append(static_cast<char>(v + 63));
    };
    for (const QGeoCoordinate &c : path) {
        const qint64 lat = std::llround(c.latitude() * factor);
        const qint64 lon = std::llround(c.longitude() * factor);
        put(lat - lastLat);
        put(lon - lastLon);
        lastLat = lat;
        lastLon = lon;
    }
    return out;
}

// A small HTTP/1.1 server: each request is answered by the handler from its path and query, then closed.
struct Response {
    int status = 200;
    QByteArray contentType = "application/json";
    QByteArray body;
};

class MockServer : public QObject {
public:
    std::function<Response(const QUrl &)> handler;
    QList<QUrl> requests;
    QList<QByteArray> userAgents;

    MockServer() {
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
                    const QList<QByteArray> first = lines.value(0).trimmed().split(' ');
                    QByteArray agent;
                    for (const QByteArray &line : lines) {
                        if (line.toLower().startsWith("user-agent:"))
                            agent = line.mid(11).trimmed();
                    }
                    const QUrl url(QStringLiteral("http://127.0.0.1") + QString::fromLatin1(first.value(1)));
                    requests.append(url);
                    userAgents.append(agent);
                    const Response r = handler ? handler(url) : Response{404, "text/plain", "no"};
                    QByteArray out = "HTTP/1.1 " + QByteArray::number(r.status) +
                                     " X\r\nContent-Type: " + r.contentType +
                                     "\r\nContent-Length: " + QByteArray::number(r.body.size()) +
                                     "\r\nConnection: close\r\n\r\n" + r.body;
                    socket->write(out);
                    socket->disconnectFromHost();
                    buffer->clear();
                });
                connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    QString url(const QString &path = QString()) const {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(m_server.serverPort()).arg(path);
    }

private:
    QTcpServer m_server;
};

QByteArray png(const QColor &color, int size = 256) {
    QImage image(size, size, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

// ---------------------------------------------------------------------------------------------------------------

void testValues() {
    QGeoManeuver maneuver;
    CHECK(!maneuver.isValid());
    maneuver.setInstructionText(QStringLiteral("Turn left"));
    maneuver.setDirection(QGeoManeuver::DirectionLeft);
    maneuver.setPosition(QGeoCoordinate(-27.47, 153.02));
    CHECK(maneuver.isValid());
    QGeoManeuver copy = maneuver;
    copy.setInstructionText(QStringLiteral("Turn right"));
    CHECK(maneuver.instructionText() == QStringLiteral("Turn left")); // implicitly shared
    CHECK(copy != maneuver);

    QGeoRouteSegment a, b;
    CHECK(!a.isValid());
    a.setDistance(100);
    b.setDistance(50);
    QGeoRouteSegment alias = a;
    a.setNextRouteSegment(b);
    CHECK(alias.nextRouteSegment().distance() == 50); // explicitly shared
    CHECK(a.isValid());

    QGeoRouteRequest request(QGeoCoordinate(-27.47, 153.02), QGeoCoordinate(-27.50, 153.00));
    CHECK(request.waypoints().size() == 2);
    CHECK(request.travelModes() == QGeoRouteRequest::CarTravel);
    request.setTravelModes(QGeoRouteRequest::PedestrianTravel);
    request.setFeatureWeight(QGeoRouteRequest::TollFeature, QGeoRouteRequest::AvoidFeatureWeight);
    CHECK(request.featureWeight(QGeoRouteRequest::TollFeature) == QGeoRouteRequest::AvoidFeatureWeight);
    CHECK(request.featureTypes().contains(QGeoRouteRequest::TollFeature));

    QGeoRoute route;
    route.setDistance(150);
    route.setFirstRouteSegment(a);
    QGeoRoute leg;
    leg.setDistance(150);
    route.setRouteLegs({leg});
    CHECK(route.routeLegs().size() == 1);
    CHECK(route.routeLegs().first().legIndex() == 0);
    CHECK(route.routeLegs().first().overallRoute() == route);
    CHECK(route.segmentsCount() == 2);
    CHECK(route.segments().size() == 2);
}

void testPolyline() {
    // The example of Google's documentation, at precision 5.
    const QList<QGeoCoordinate> path = QtLocationPrivate::decodePolyline("_p~iF~ps|U_ulLnnqC_mqNvxq`@", 5);
    CHECK(path.size() == 3);
    CHECK(near(path.value(0).latitude(), 38.5, 1e-9) && near(path.value(0).longitude(), -120.2, 1e-9));
    CHECK(near(path.value(1).latitude(), 40.7, 1e-9) && near(path.value(1).longitude(), -120.95, 1e-9));
    CHECK(near(path.value(2).latitude(), 43.252, 1e-9) && near(path.value(2).longitude(), -126.453, 1e-9));
    const QList<QGeoCoordinate> brisbane = {QGeoCoordinate(-27.469771, 153.025124),
                                            QGeoCoordinate(-27.476512, 153.010211)};
    const QList<QGeoCoordinate> back = QtLocationPrivate::decodePolyline(encodePolyline(brisbane, 6), 6);
    CHECK(back.size() == 2);
    CHECK(near(back.value(1).latitude(), -27.476512, 1e-7) && near(back.value(1).longitude(), 153.010211, 1e-7));
    CHECK(QtLocationPrivate::decodePolyline("", 6).isEmpty());
    CHECK(QtLocationPrivate::decodePolyline("_p~i", 5).size() <= 1); // truncated input does not crash
}

// A provider of the application's own, registered by name.
class EchoGeocodingEngine : public QGeoCodingManagerEngine {
public:
    explicit EchoGeocodingEngine(const QVariantMap &parameters) : QGeoCodingManagerEngine(parameters) {}
    using QGeoCodingManagerEngine::geocode;
    QGeoCodeReply *geocode(const QString &address, int limit, int offset, const QGeoShape &bounds) override {
        Q_UNUSED(limit);
        Q_UNUSED(offset);
        Q_UNUSED(bounds);
        auto *reply = new Reply(this);
        QGeoLocation location;
        QGeoAddress a;
        a.setText(address);
        location.setAddress(a);
        location.setCoordinate(QGeoCoordinate(1, 2));
        reply->add(location);
        QTimer::singleShot(0, this, [this, reply] {
            reply->done();
            emit finished(reply);
        });
        return reply;
    }

private:
    class Reply : public QGeoCodeReply {
    public:
        explicit Reply(QObject *parent) : QGeoCodeReply(parent) {}
        void add(const QGeoLocation &l) { addLocation(l); }
        void done() { setFinished(true); }
    };
};

class EchoFactory : public QGeoServiceProviderFactory {
public:
    QGeoCodingManagerEngine *createGeocodingManagerEngine(const QVariantMap &parameters,
                                                          QGeoServiceProvider::Error *error,
                                                          QString *errorString) const override {
        Q_UNUSED(errorString);
        *error = QGeoServiceProvider::NoError;
        return new EchoGeocodingEngine(parameters);
    }
};

void testRegistry() {
    CHECK(QGeoServiceProvider::availableServiceProviders().contains(QStringLiteral("osm")));
    QGeoServiceProvider missing(QStringLiteral("no-such-provider"));
    CHECK(missing.error() == QGeoServiceProvider::NotSupportedError);
    CHECK(!missing.errorString().isEmpty());
    CHECK(missing.geocodingManager() == nullptr);

    QGeoServiceProvider::registerServiceProvider(QStringLiteral("echo"), std::make_shared<EchoFactory>(),
                                                 QGeoServiceProvider::OnlineGeocodingFeature,
                                                 QGeoServiceProvider::NoRoutingFeatures);
    CHECK(QGeoServiceProvider::availableServiceProviders().contains(QStringLiteral("echo")));
    QGeoServiceProvider echo(QStringLiteral("echo"));
    CHECK(echo.error() == QGeoServiceProvider::NoError);
    CHECK(echo.geocodingFeatures() == QGeoServiceProvider::OnlineGeocodingFeature);
    QGeoCodingManager *manager = echo.geocodingManager();
    CHECK(manager != nullptr);
    if (!manager)
        return;
    CHECK(manager->managerName() == QStringLiteral("echo"));
    // The factory has no routing engine.
    CHECK(echo.routingManager() == nullptr);
    CHECK(echo.routingError() == QGeoServiceProvider::NotSupportedError);
    int finished = 0;
    QObject::connect(manager, &QGeoCodingManager::finished, [&finished](QGeoCodeReply *) { ++finished; });
    QGeoCodeReply *reply = manager->geocode(QStringLiteral("Graceville"));
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(finished == 1);
    CHECK(reply->locations().size() == 1);
    CHECK(reply->locations().value(0).address().text() == QStringLiteral("Graceville"));
    // Reverse geocoding falls back to the engine's default, which is unsupported.
    QGeoCodeReply *reverse = manager->reverseGeocode(QGeoCoordinate(1, 2));
    CHECK(waitFor([reverse] { return reverse->isFinished(); }));
    CHECK(reverse->error() == QGeoCodeReply::UnsupportedOptionError);
    delete reply;
    delete reverse;
}

void testOsmGeocoding() {
    MockServer server;
    server.handler = [](const QUrl &url) {
        const QUrlQuery q(url);
        if (url.path() == QStringLiteral("/search")) {
            if (q.queryItemValue(QStringLiteral("q")) == QStringLiteral("broken"))
                return Response{200, "application/json", "[{"};
            if (q.queryItemValue(QStringLiteral("q")) == QStringLiteral("down"))
                return Response{503, "text/plain", "busy"};
            QByteArray body = "[";
            for (int i = 0; i < 4; ++i) {
                if (i)
                    body += ',';
                body += R"({"osm_id":)" + QByteArray::number(1000 + i) +
                        R"(,"osm_type":"way","type":"road","lat":"-27.5)" + QByteArray::number(i) +
                        R"(","lon":"152.98","display_name":"Oxley Road )" + QByteArray::number(i) +
                        R"(, Graceville","boundingbox":["-27.53","-27.50","152.97","152.99"],)"
                        R"("address":{"road":"Oxley Road","suburb":"Graceville","city":"Brisbane",)"
                        R"("state":"Queensland","postcode":"4075","country":"Australia","country_code":"au"}})";
            }
            body += "]";
            return Response{200, "application/json", body};
        }
        if (url.path() == QStringLiteral("/reverse")) {
            if (q.queryItemValue(QStringLiteral("lat")).startsWith(QLatin1String("-40")))
                return Response{200, "application/json", R"({"error":"Unable to geocode"})"};
            return Response{200, "application/json",
                            R"({"osm_id":7,"osm_type":"node","type":"house","lat":"-27.52","lon":"152.98",)"
                            R"("display_name":"12 Oxley Road, Graceville",)"
                            R"("address":{"house_number":"12","road":"Oxley Road","suburb":"Graceville",)"
                            R"("city":"Brisbane","state":"Queensland","postcode":"4075","country":"Australia",)"
                            R"("country_code":"au"}})"};
        }
        return Response{404, "text/plain", "no"};
    };
    QVariantMap parameters;
    parameters.insert(QStringLiteral("osm.useragent"), QStringLiteral("NtLocationTest/1.0"));
    parameters.insert(QStringLiteral("osm.geocoding.host"), server.url());
    QGeoServiceProvider provider(QStringLiteral("osm"), parameters);
    CHECK(provider.error() == QGeoServiceProvider::NoError);
    CHECK(provider.geocodingFeatures().testFlag(QGeoServiceProvider::ReverseGeocodingFeature));
    QGeoCodingManager *manager = provider.geocodingManager();
    CHECK(manager != nullptr);
    if (!manager)
        return;

    QGeoCodeReply *reply = manager->geocode(QStringLiteral("Oxley Road Graceville"), 2, 1);
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(reply->error() == QGeoCodeReply::NoError);
    CHECK(reply->locations().size() == 2);
    if (reply->locations().size() == 2) {
        const QGeoLocation first = reply->locations().first();
        CHECK(first.address().text() == QStringLiteral("Oxley Road 1, Graceville")); // the first was skipped
        CHECK(first.address().street() == QStringLiteral("Oxley Road"));
        CHECK(first.address().district() == QStringLiteral("Graceville"));
        CHECK(first.address().city() == QStringLiteral("Brisbane"));
        CHECK(first.address().countryCode() == QStringLiteral("AU"));
        CHECK(near(first.coordinate().latitude(), -27.51, 1e-9));
        CHECK(first.boundingShape().type() == QGeoShape::RectangleType);
        CHECK(first.extendedAttributes().value(QStringLiteral("osm_id")).toInt() == 1001);
    }
    CHECK(reply->viewport().isValid());
    CHECK(!server.requests.isEmpty());
    if (!server.requests.isEmpty()) {
        const QUrlQuery q(server.requests.last());
        CHECK(q.queryItemValue(QStringLiteral("format")) == QStringLiteral("json"));
        CHECK(q.queryItemValue(QStringLiteral("limit")) == QStringLiteral("3"));
        CHECK(server.userAgents.last() == "NtLocationTest/1.0");
    }
    delete reply;

    // A structured address goes as fields, and bounds as a viewbox.
    QGeoAddress address;
    address.setStreet(QStringLiteral("Oxley Road"));
    address.setCity(QStringLiteral("Brisbane"));
    reply = manager->geocode(address, QGeoRectangle(QGeoCoordinate(-27.4, 152.9), QGeoCoordinate(-27.6, 153.1)));
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    if (!server.requests.isEmpty()) {
        const QUrlQuery q(server.requests.last());
        CHECK(q.queryItemValue(QStringLiteral("street")) == QStringLiteral("Oxley Road"));
        CHECK(q.queryItemValue(QStringLiteral("city")) == QStringLiteral("Brisbane"));
        CHECK(q.hasQueryItem(QStringLiteral("viewbox")));
        CHECK(q.queryItemValue(QStringLiteral("bounded")) == QStringLiteral("1"));
    }
    delete reply;

    reply = manager->reverseGeocode(QGeoCoordinate(-27.52, 152.98));
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(reply->locations().size() == 1);
    if (!reply->locations().isEmpty()) {
        CHECK(reply->locations().first().address().streetNumber() == QStringLiteral("12"));
        CHECK(reply->locations().first().address().postalCode() == QStringLiteral("4075"));
    }
    delete reply;

    // Nothing there: no locations and no error.
    reply = manager->reverseGeocode(QGeoCoordinate(-40.0, 160.0));
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(reply->error() == QGeoCodeReply::NoError);
    CHECK(reply->locations().isEmpty());
    delete reply;

    // Errors reach the reply and the manager.
    int managerErrors = 0;
    QObject::connect(manager, &QGeoCodingManager::errorOccurred,
                     [&managerErrors](QGeoCodeReply *, QGeoCodeReply::Error, const QString &) { ++managerErrors; });
    reply = manager->geocode(QStringLiteral("broken"));
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(reply->error() == QGeoCodeReply::ParseError);
    delete reply;
    reply = manager->geocode(QStringLiteral("down"));
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(reply->error() == QGeoCodeReply::CommunicationError);
    CHECK(managerErrors == 2);
    delete reply;
}

void testOsmRouting() {
    const QList<QGeoCoordinate> step1 = {QGeoCoordinate(-27.5200, 152.9800), QGeoCoordinate(-27.5150, 152.9850)};
    const QList<QGeoCoordinate> step2 = {QGeoCoordinate(-27.5150, 152.9850), QGeoCoordinate(-27.5100, 152.9850)};
    const QList<QGeoCoordinate> step3 = {QGeoCoordinate(-27.5100, 152.9850)};
    const QList<QGeoCoordinate> whole = {step1.at(0), step1.at(1), step2.at(1)};
    MockServer server;
    server.handler = [&](const QUrl &url) {
        if (url.path().contains(QLatin1String("999")))
            return Response{400, "application/json", R"({"code":"InvalidQuery","message":"Query string malformed"})"};
        const QByteArray body =
            R"({"code":"Ok","routes":[{"distance":1200.5,"duration":180.4,"geometry":")" + encodePolyline(whole, 6) +
            R"(","legs":[{"distance":1200.5,"duration":180.4,"steps":[)"
            R"({"distance":700,"duration":100,"name":"Oxley Road","geometry":")" +
            encodePolyline(step1, 6) +
            R"(","maneuver":{"type":"depart","bearing_after":45,"location":[152.98,-27.52]}},)"
            R"({"distance":500.5,"duration":80.4,"name":"Honour Avenue","geometry":")" +
            encodePolyline(step2, 6) +
            R"(","maneuver":{"type":"turn","modifier":"left","location":[152.985,-27.515]}},)"
            R"({"distance":0,"duration":0,"name":"Honour Avenue","geometry":")" +
            encodePolyline(step3, 6) + R"(","maneuver":{"type":"arrive","location":[152.985,-27.51]}}]}]}]})";
        return Response{200, "application/json", body};
    };
    QVariantMap parameters;
    parameters.insert(QStringLiteral("osm.useragent"), QStringLiteral("NtLocationTest/1.0"));
    parameters.insert(QStringLiteral("osm.routing.host"), server.url(QStringLiteral("/route/v1/driving/")));
    QGeoServiceProvider provider(QStringLiteral("osm"), parameters);
    QGeoRoutingManager *manager = provider.routingManager();
    CHECK(manager != nullptr);
    if (!manager)
        return;
    CHECK(manager->supportedTravelModes().testFlag(QGeoRouteRequest::CarTravel));

    QGeoRouteRequest request(QGeoCoordinate(-27.52, 152.98), QGeoCoordinate(-27.51, 152.985));
    QGeoRouteReply *reply = manager->calculateRoute(request);
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(reply->error() == QGeoRouteReply::NoError);
    CHECK(reply->routes().size() == 1);
    if (!reply->routes().isEmpty()) {
        const QGeoRoute route = reply->routes().first();
        CHECK(near(route.distance(), 1200.5, 1e-9));
        CHECK(route.travelTime() == 180);
        CHECK(route.path().size() == 3);
        CHECK(route.bounds().isValid());
        CHECK(route.routeLegs().size() == 1);
        CHECK(route.segmentsCount() == 3);
        const QGeoRouteSegment first = route.firstRouteSegment();
        CHECK(first.maneuver().instructionText() == QStringLiteral("Head northeast on Oxley Road"));
        const QGeoRouteSegment second = first.nextRouteSegment();
        CHECK(second.maneuver().instructionText() == QStringLiteral("Turn left onto Honour Avenue"));
        CHECK(second.maneuver().direction() == QGeoManeuver::DirectionLeft);
        const QGeoRouteSegment last = second.nextRouteSegment();
        CHECK(last.isLegLastSegment());
        CHECK(last.maneuver().instructionText() == QStringLiteral("You have arrived at your destination"));
        CHECK(last.maneuver().waypoint().isValid());
    }
    if (!server.requests.isEmpty()) {
        const QUrl sent = server.requests.last();
        CHECK(sent.path() == QStringLiteral("/route/v1/driving/152.9800000,-27.5200000;152.9850000,-27.5100000"));
        const QUrlQuery q(sent);
        CHECK(q.queryItemValue(QStringLiteral("geometries")) == QStringLiteral("polyline6"));
        CHECK(q.queryItemValue(QStringLiteral("steps")) == QStringLiteral("true"));
    }
    delete reply;

    // Walking goes to the foot profile.
    request.setTravelModes(QGeoRouteRequest::PedestrianTravel);
    reply = manager->calculateRoute(request);
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    if (!server.requests.isEmpty())
        CHECK(server.requests.last().path().startsWith(QLatin1String("/route/v1/foot/")));
    delete reply;

    // An error of OSRM.
    QGeoRouteRequest bad(QGeoCoordinate(-27.52, 152.98), QGeoCoordinate(-27.51, 152.999));
    reply = manager->calculateRoute(bad);
    CHECK(waitFor([reply] { return reply->isFinished(); }));
    CHECK(reply->error() != QGeoRouteReply::NoError);
    CHECK(!reply->errorString().isEmpty());
    delete reply;
}

// ---------------------------------------------------------------------------------------------------------------

QColor pixel(QGeoMapWidget &map, int x, int y) {
    const QImage image = map.grab().toImage();
    return image.pixelColor(x, y);
}

void testMapGeometry() {
    QGeoMapWidget map;
    map.setNetworkEnabled(false);
    map.resize(512, 512);
    map.setZoomLevel(1);
    map.setCenter(QGeoCoordinate(0, 0));
    CHECK(map.zoomLevel() == 1.0);
    // At zoom 1 the world is 512 pixels across, so the widget shows all of it.
    const QPointF middle = map.fromCoordinate(QGeoCoordinate(0, 0));
    CHECK(near(middle.x(), 256, 1e-6) && near(middle.y(), 256, 1e-6));
    const QPointF east = map.fromCoordinate(QGeoCoordinate(0, 90));
    CHECK(near(east.x(), 384, 1e-6));
    const QGeoCoordinate back = map.toCoordinate(QPointF(100, 300));
    const QPointF again = map.fromCoordinate(back);
    CHECK(near(again.x(), 100, 1e-6) && near(again.y(), 300, 1e-6));
    CHECK(!map.toCoordinate(QPointF(-5, 10)).isValid());
    CHECK(map.toCoordinate(QPointF(-5, 10), false).isValid());

    map.setZoomLevel(10);
    map.setCenter(QGeoCoordinate(-27.5, 153.0));
    CHECK(std::isnan(map.fromCoordinate(QGeoCoordinate(51.5, 0)).x())); // London is off screen
    for (const QPointF &p : {QPointF(0, 0), QPointF(511, 511), QPointF(123.5, 456.25)}) {
        const QPointF q = map.fromCoordinate(map.toCoordinate(p), false);
        CHECK(near(q.x(), p.x(), 1e-6) && near(q.y(), p.y(), 1e-6));
    }
    // Across the 180th meridian, the nearer copy of the world.
    map.setCenter(QGeoCoordinate(0, 179.9));
    const QPointF fiji = map.fromCoordinate(QGeoCoordinate(0, -179.9), false);
    CHECK(fiji.x() > 256 && fiji.x() < 512);

    // Limits.
    map.setZoomLevel(40);
    CHECK(map.zoomLevel() == map.maximumZoomLevel());
    map.setMinimumZoomLevel(3);
    map.setZoomLevel(1);
    CHECK(map.zoomLevel() == 3);
    map.setCenter(QGeoCoordinate(89, 0));
    CHECK(map.center().latitude() < 85.06);

    // Panning moves the centre by pixels.
    map.setZoomLevel(5);
    map.setCenter(QGeoCoordinate(0, 0));
    const QGeoCoordinate expected = map.toCoordinate(QPointF(256 + 100, 256));
    map.pan(100, 0);
    CHECK(near(map.center().longitude(), expected.longitude(), 1e-9));

    // Fitting a shape.
    const QGeoRectangle box(QGeoCoordinate(-27.40, 152.90), QGeoCoordinate(-27.60, 153.10));
    map.fitViewportToGeoShape(box, QMargins());
    CHECK(near(map.center().latitude(), -27.5, 0.01) && near(map.center().longitude(), 153.0, 1e-6));
    const QPointF tl = map.fromCoordinate(box.topLeft(), false);
    const QPointF br = map.fromCoordinate(box.bottomRight(), false);
    CHECK(tl.x() >= -0.5 && br.x() <= 512.5 && tl.y() >= -0.5 && br.y() <= 512.5);
    CHECK(br.x() - tl.x() > 500 || br.y() - tl.y() > 500); // fills one direction
    CHECK(map.visibleRegion().contains(QGeoCoordinate(-27.5, 153.0)));
    // Across the 180th meridian.
    map.fitViewportToGeoShape(QGeoRectangle(QGeoCoordinate(-15, 175), QGeoCoordinate(-20, -175)));
    CHECK(near(std::fabs(map.center().longitude()), 180, 0.01));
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
    MockServer server;
    server.handler = [](const QUrl &url) {
        if (url.path() == QStringLiteral("/tiles/1/1/1.png"))
            return Response{200, "image/png", png(QColor(255, 0, 255))};
        return Response{404, "text/plain", "none"};
    };

    QGeoMapWidget map;
    map.resize(512, 512);
    map.setOfflineDirectory(offline.path());
    map.setCacheDirectory(cache.path());
    map.setUserAgent(QStringLiteral("NtMapTest/1.0"));
    map.setTileUrlTemplate(server.url(QStringLiteral("/tiles/{z}/{x}/{y}.png")));
    map.setCopyrightText(QString());
    map.setScaleBarVisible(false);
    map.setZoomLevel(1);
    map.setCenter(QGeoCoordinate(0, 0));
    int loaded = 0;
    QObject::connect(&map, &QGeoMapWidget::tilesLoaded, [&loaded] { ++loaded; });

    (void)map.grab(); // starts the requests
    CHECK(map.pendingTileCount() == 1);
    CHECK(waitFor([&loaded] { return loaded > 0; }));
    CHECK(map.pendingTileCount() == 0);
    CHECK(server.requests.size() == 1);
    CHECK(server.userAgents.value(0) == "NtMapTest/1.0");
    CHECK(pixel(map, 100, 100) == QColor(Qt::red));
    CHECK(pixel(map, 100, 400) == QColor(Qt::green));
    CHECK(pixel(map, 400, 100) == QColor(Qt::blue));
    CHECK(pixel(map, 400, 400) == QColor(255, 0, 255));
    CHECK(QFile::exists(cache.path() + QStringLiteral("/1/1/1.png")));

    // From the cache without a network, after the memory is cleared.
    map.setNetworkEnabled(false);
    map.clearTileCache();
    CHECK(pixel(map, 400, 400) == QColor(255, 0, 255));
    CHECK(server.requests.size() == 1);

    // A missing tile at level 2 is drawn from its parent at level 1, scaled up.
    map.setZoomLevel(2);
    map.setCenter(QGeoCoordinate(0, 0));
    CHECK(pixel(map, 256 - 20, 256 - 20) == QColor(Qt::red));
    CHECK(pixel(map, 256 + 20, 256 + 20) == QColor(255, 0, 255));
}

void testMapItems() {
    QGeoMapWidget map;
    map.setNetworkEnabled(false);
    map.setCopyrightText(QString());
    map.setScaleBarVisible(false);
    map.resize(400, 400);
    map.setZoomLevel(12);
    map.setCenter(QGeoCoordinate(-27.5, 153.0));

    const int marker = map.addMarker(QGeoCoordinate(-27.5, 153.0), Qt::red, QStringLiteral("HQ"));
    QGeoPolygon area({QGeoCoordinate(-27.48, 153.03), QGeoCoordinate(-27.48, 153.06), QGeoCoordinate(-27.51, 153.06),
                      QGeoCoordinate(-27.51, 153.03)});
    const int polygon = map.addPolygon(area, Qt::black, QColor(0, 0, 255), 0);
    const int line = map.addPolyline(QGeoPath({QGeoCoordinate(-27.53, 152.95), QGeoCoordinate(-27.53, 152.99)}),
                                     QColor(0, 200, 0), 6);
    const int circle = map.addCircle(QGeoCircle(QGeoCoordinate(-27.47, 152.96), 500), Qt::black, Qt::yellow, 0);
    CHECK(map.items() == QList<int>({marker, polygon, line, circle}));

    const QPointF m = map.fromCoordinate(QGeoCoordinate(-27.5, 153.0));
    CHECK(pixel(map, static_cast<int>(m.x()), static_cast<int>(m.y())) == QColor(Qt::red));
    const QPointF inside = map.fromCoordinate(QGeoCoordinate(-27.495, 153.045));
    CHECK(pixel(map, static_cast<int>(inside.x()), static_cast<int>(inside.y())) == QColor(0, 0, 255));
    const QPointF onLine = map.fromCoordinate(QGeoCoordinate(-27.53, 152.97));
    CHECK(pixel(map, static_cast<int>(onLine.x()), static_cast<int>(onLine.y())) == QColor(0, 200, 0));
    const QPointF inCircle = map.fromCoordinate(QGeoCoordinate(-27.47, 152.96));
    CHECK(pixel(map, static_cast<int>(inCircle.x()), static_cast<int>(inCircle.y())) == QColor(Qt::yellow));

    CHECK(map.itemAt(m) == marker);
    CHECK(map.itemAt(inside) == polygon);
    CHECK(map.itemAt(onLine) == line);
    CHECK(map.itemAt(inCircle) == circle);
    CHECK(map.itemAt(map.fromCoordinate(QGeoCoordinate(-27.45, 153.05))) == 0);

    // Moving and hiding.
    CHECK(map.setItemCoordinate(marker, QGeoCoordinate(-27.49, 152.99)));
    CHECK(!map.setItemCoordinate(polygon, QGeoCoordinate(0, 0)));
    CHECK(map.itemAt(m) == 0);
    CHECK(map.setItemVisible(polygon, false));
    CHECK(map.itemAt(inside) == 0);
    CHECK(pixel(map, static_cast<int>(inside.x()), static_cast<int>(inside.y())) != QColor(0, 0, 255));
    CHECK(!map.setItemShape(line, QGeoCircle(QGeoCoordinate(0, 0), 5)));
    CHECK(map.setItemShape(circle, QGeoCircle(QGeoCoordinate(-27.47, 152.96), 50)));

    // A route.
    QGeoRoute route;
    route.setPath({QGeoCoordinate(-27.52, 153.00), QGeoCoordinate(-27.52, 153.02)});
    const int routeItem = map.addRoute(route, QColor(200, 0, 200), 8);
    const QPointF onRoute = map.fromCoordinate(QGeoCoordinate(-27.52, 153.01));
    CHECK(map.itemAt(onRoute) == routeItem);

    CHECK(map.removeItem(line));
    CHECK(!map.removeItem(line));
    CHECK(map.items().size() == 4);
    map.clearItems();
    CHECK(map.items().isEmpty());
}

void testMapInput() {
    QGeoMapWidget map;
    map.setNetworkEnabled(false);
    map.resize(400, 400);
    map.setZoomLevel(10);
    map.setCenter(QGeoCoordinate(-27.5, 153.0));
    const int marker = map.addMarker(QGeoCoordinate(-27.5, 153.0), Qt::red);

    QList<QGeoCoordinate> clicks;
    QList<int> itemClicks;
    QObject::connect(&map, &QGeoMapWidget::clicked, [&clicks](const QGeoCoordinate &c) { clicks.append(c); });
    QObject::connect(&map, &QGeoMapWidget::itemClicked, [&itemClicks](int id) { itemClicks.append(id); });
    const auto click = [&map](QPointF p) {
        QMouseEvent press(QEvent::MouseButtonPress, p, p, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&map, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, p, p, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&map, &release);
    };
    click(QPointF(200, 200));
    CHECK(itemClicks == QList<int>({marker}));
    CHECK(clicks.size() == 1);
    CHECK(near(clicks.value(0).latitude(), -27.5, 1e-6));
    click(QPointF(50, 50));
    CHECK(itemClicks.size() == 1);
    CHECK(clicks.size() == 2);

    // Dragging pans, and is not a click.
    const QGeoCoordinate before = map.center();
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(200, 200), QPointF(200, 200), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&map, &press);
    QMouseEvent move(QEvent::MouseMove, QPointF(250, 200), QPointF(250, 200), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QCoreApplication::sendEvent(&map, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(250, 200), QPointF(250, 200), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(&map, &release);
    CHECK(clicks.size() == 2);
    CHECK(map.center().longitude() < before.longitude()); // the map moved right, so the view moved west
    CHECK(near(map.center().latitude(), before.latitude(), 1e-9));

    // The wheel zooms about the pointer: the coordinate under it stays put.
    const QPointF pointer(100, 300);
    const QGeoCoordinate under = map.toCoordinate(pointer);
    QWheelEvent wheel(pointer, pointer, QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                      false);
    QCoreApplication::sendEvent(&map, &wheel);
    CHECK(near(map.zoomLevel(), 10.5, 1e-9));
    const QPointF after = map.fromCoordinate(under);
    CHECK(near(after.x(), pointer.x(), 0.5) && near(after.y(), pointer.y(), 0.5));

    // Keys.
    QKeyEvent plus(QEvent::KeyPress, Qt::Key_Plus, Qt::NoModifier, QStringLiteral("+"));
    QCoreApplication::sendEvent(&map, &plus);
    CHECK(near(map.zoomLevel(), 11, 1e-9));
    const double lon = map.center().longitude();
    QKeyEvent right(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
    QCoreApplication::sendEvent(&map, &right);
    CHECK(map.center().longitude() > lon);

    // Not interactive: no panning or zooming, but clicks still arrive.
    map.setInteractive(false);
    QCoreApplication::sendEvent(&map, &plus);
    CHECK(near(map.zoomLevel(), 11, 1e-9));
    click(QPointF(10, 10));
    CHECK(clicks.size() == 3);
}

} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    testValues();
    testPolyline();
    testRegistry();
    testOsmGeocoding();
    testOsmRouting();
    testMapGeometry();
    testMapTiles();
    testMapItems();
    testMapInput();
    if (g_failures == 0)
        std::printf("All Nt Location tests passed.\n");
    return g_failures == 0 ? 0 : 1;
}
