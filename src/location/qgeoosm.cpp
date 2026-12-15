// MIT License - see LICENSE
//
// The "osm" provider: Nominatim (https://nominatim.org/release-docs/latest/api/) for geocoding and OSRM
// (http://project-osrm.org/docs/v5.24.0/api/) for routing.
#include "qgeoosm_p.h"

#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qurl.h>
#include <QtCore/qurlquery.h>
#include <QtLocation/qgeocodereply.h>
#include <QtLocation/qgeocodingmanagerengine.h>
#include <QtLocation/qgeoroutereply.h>
#include <QtLocation/qgeoroutingmanagerengine.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>
#include <QtPositioning/qgeorectangle.h>

#include <cmath>

namespace QtLocationPrivate {

QList<QGeoCoordinate> decodePolyline(const QByteArray &encoded, int precision) {
    QList<QGeoCoordinate> out;
    const double factor = std::pow(10.0, precision);
    qint64 lat = 0;
    qint64 lon = 0;
    qsizetype i = 0;
    const auto next = [&](qint64 *value) {
        qint64 result = 0;
        int shift = 0;
        while (i < encoded.size() && shift < 60) {
            const int b = static_cast<unsigned char>(encoded.at(i++)) - 63;
            result |= static_cast<qint64>(b & 0x1f) << shift;
            shift += 5;
            if (b < 0x20) {
                *value += (result & 1) ? ~(result >> 1) : (result >> 1);
                return true;
            }
        }
        return false;
    };
    while (i < encoded.size()) {
        if (!next(&lat) || !next(&lon))
            break;
        out.append(QGeoCoordinate(static_cast<double>(lat) / factor, static_cast<double>(lon) / factor));
    }
    return out;
}

namespace {

QString userAgent(const QVariantMap &parameters) {
    const QString agent = parameters.value(QStringLiteral("osm.useragent")).toString();
    return agent.isEmpty() ? QStringLiteral("Nt Location based application") : agent;
}

QNetworkRequest makeRequest(const QUrl &url, const QString &agent, const QLocale &locale) {
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", agent.toUtf8());
    request.setRawHeader("Accept-Language", locale.name().replace(QLatin1Char('_'), QLatin1Char('-')).toUtf8());
    return request;
}

// Reads the body of a finished network reply, or describes why there is none.
bool readReply(QNetworkReply *reply, QByteArray *body, QString *error) {
    *body = reply->readAll();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() != QNetworkReply::NoError && body->isEmpty()) {
        *error = reply->errorString();
        return false;
    }
    // An error page that is not JSON (OSRM and Nominatim explain their errors in JSON, which is read further on).
    const QByteArray start = body->trimmed().left(1);
    if (status >= 400 && start != "{" && start != "[") {
        *error = QStringLiteral("HTTP status %1").arg(status);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Geocoding

class OsmGeocodeReply : public QGeoCodeReply {
public:
    OsmGeocodeReply(QNetworkReply *network, bool reverse, bool extended, qsizetype limit, qsizetype offset,
                    QObject *parent)
        : QGeoCodeReply(parent), m_network(network), m_reverse(reverse), m_extended(extended) {
        setLimit(limit);
        setOffset(offset);
        QObject::connect(network, &QNetworkReply::finished, this, [this] { networkFinished(); });
    }
    ~OsmGeocodeReply() override {
        if (m_network)
            m_network->deleteLater();
    }
    void abort() override {
        if (m_network)
            m_network->abort();
        QGeoCodeReply::abort();
    }
    std::function<void(QGeoCodeReply *, bool)> notify;

private:
    void networkFinished() {
        if (!m_network || isFinished())
            return;
        QByteArray body;
        QString error;
        const bool ok = readReply(m_network, &body, &error);
        m_network->deleteLater();
        m_network = nullptr;
        if (!ok) {
            setError(CommunicationError, error);
            if (notify)
                notify(this, false);
            return;
        }
        QJsonParseError parseError;
        const QJsonDocument json = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            setError(ParseError,
                     QStringLiteral("The answer of Nominatim is not JSON: %1").arg(parseError.errorString()));
            if (notify)
                notify(this, false);
            return;
        }
        QJsonArray results;
        if (m_reverse) {
            const QJsonObject object = json.object();
            if (object.contains(QStringLiteral("error"))) {
                // Nothing at that coordinate, such as at sea: no locations, but no error either.
                setFinished(true);
                if (notify)
                    notify(this, true);
                return;
            }
            results.append(object);
        } else {
            results = json.array();
        }
        QGeoRectangle viewport;
        qsizetype skip = m_reverse ? 0 : offset();
        for (const QJsonValue value : results) {
            if (skip > 0) {
                --skip;
                continue;
            }
            if (limit() >= 0 && locations().size() >= limit())
                break;
            const QJsonObject r = value.toObject();
            QGeoLocation location;
            location.setCoordinate(QGeoCoordinate(r.value(QStringLiteral("lat")).toString().toDouble(),
                                                  r.value(QStringLiteral("lon")).toString().toDouble()));
            const QJsonArray box = r.value(QStringLiteral("boundingbox")).toArray();
            if (box.size() == 4) {
                // south, north, west, east
                const QGeoRectangle bounds(
                    QGeoCoordinate(box.at(1).toString().toDouble(), box.at(2).toString().toDouble()),
                    QGeoCoordinate(box.at(0).toString().toDouble(), box.at(3).toString().toDouble()));
                location.setBoundingShape(bounds);
                viewport = viewport.isValid() ? viewport.united(bounds) : bounds;
            }
            const QJsonObject a = r.value(QStringLiteral("address")).toObject();
            const auto field = [&a](std::initializer_list<const char *> keys) {
                for (const char *key : keys) {
                    const QString v = a.value(QLatin1String(key)).toString();
                    if (!v.isEmpty())
                        return v;
                }
                return QString();
            };
            QGeoAddress address;
            address.setText(r.value(QStringLiteral("display_name")).toString());
            address.setStreetNumber(field({"house_number"}));
            address.setStreet(field({"road", "pedestrian", "footway", "path", "cycleway"}));
            address.setDistrict(field({"suburb", "city_district", "district", "neighbourhood", "quarter"}));
            address.setCity(field({"city", "town", "village", "hamlet", "municipality"}));
            address.setCounty(field({"county"}));
            address.setState(field({"state", "region", "territory"}));
            address.setPostalCode(field({"postcode"}));
            address.setCountry(field({"country"}));
            address.setCountryCode(field({"country_code"}).toUpper());
            location.setAddress(address);
            QVariantMap extended;
            extended.insert(QStringLiteral("osm_id"), r.value(QStringLiteral("osm_id")).toVariant());
            extended.insert(QStringLiteral("osm_type"), r.value(QStringLiteral("osm_type")).toString());
            extended.insert(QStringLiteral("type"), r.value(QStringLiteral("type")).toString());
            if (m_extended)
                extended.insert(QStringLiteral("nominatim"), r.toVariantMap());
            location.setExtendedAttributes(extended);
            addLocation(location);
        }
        if (viewport.isValid())
            setViewport(viewport);
        setFinished(true);
        if (notify)
            notify(this, true);
    }

    QPointer<QNetworkReply> m_network;
    bool m_reverse;
    bool m_extended;
};

class OsmGeocodingEngine : public QGeoCodingManagerEngine {
public:
    explicit OsmGeocodingEngine(const QVariantMap &parameters) : QGeoCodingManagerEngine(parameters) {
        m_agent = userAgent(parameters);
        m_host = parameters
                     .value(QStringLiteral("osm.geocoding.host"), QStringLiteral("https://nominatim.openstreetmap.org"))
                     .toString();
        while (m_host.endsWith(QLatin1Char('/')))
            m_host.chop(1);
        m_extended = parameters.value(QStringLiteral("osm.geocoding.include_extended_data")).toBool();
        m_network = new QNetworkAccessManager(this);
    }

    QGeoCodeReply *geocode(const QGeoAddress &address, const QGeoShape &bounds) override {
        QUrlQuery query;
        const auto add = [&query](const char *key, const QString &value) {
            if (!value.isEmpty())
                query.addQueryItem(QLatin1String(key), value);
        };
        if (address.isTextGenerated()) {
            add("street", (address.streetNumber() + QLatin1Char(' ') + address.street()).trimmed());
            add("city", address.city());
            add("county", address.county());
            add("state", address.state());
            add("country", address.country());
            add("postalcode", address.postalCode());
        } else {
            add("q", address.text());
        }
        return search(query, -1, 0, bounds);
    }

    QGeoCodeReply *geocode(const QString &address, int limit, int offset, const QGeoShape &bounds) override {
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("q"), address);
        return search(query, limit, offset, bounds);
    }

    QGeoCodeReply *reverseGeocode(const QGeoCoordinate &coordinate, const QGeoShape &bounds) override {
        Q_UNUSED(bounds);
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
        query.addQueryItem(QStringLiteral("addressdetails"), QStringLiteral("1"));
        query.addQueryItem(QStringLiteral("zoom"), QStringLiteral("18"));
        query.addQueryItem(QStringLiteral("lat"), QString::number(coordinate.latitude(), 'f', 7));
        query.addQueryItem(QStringLiteral("lon"), QString::number(coordinate.longitude(), 'f', 7));
        QUrl url(m_host + QStringLiteral("/reverse"));
        url.setQuery(query);
        return start(url, true, -1, 0);
    }

private:
    QGeoCodeReply *search(QUrlQuery query, int limit, int offset, const QGeoShape &bounds) {
        query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
        query.addQueryItem(QStringLiteral("addressdetails"), QStringLiteral("1"));
        // Nominatim has no offset: ask for the results to skip as well, and drop them.
        const int wanted = limit < 0 ? 10 : limit + std::max(0, offset);
        query.addQueryItem(QStringLiteral("limit"), QString::number(std::min(wanted, 50)));
        if (bounds.isValid()) {
            const QGeoRectangle box = bounds.boundingGeoRectangle();
            query.addQueryItem(QStringLiteral("viewbox"), QStringLiteral("%1,%2,%3,%4")
                                                              .arg(box.topLeft().longitude())
                                                              .arg(box.topLeft().latitude())
                                                              .arg(box.bottomRight().longitude())
                                                              .arg(box.bottomRight().latitude()));
            query.addQueryItem(QStringLiteral("bounded"), QStringLiteral("1"));
        }
        QUrl url(m_host + QStringLiteral("/search"));
        url.setQuery(query);
        return start(url, false, limit, offset);
    }

    QGeoCodeReply *start(const QUrl &url, bool reverse, int limit, int offset) {
        QNetworkReply *network = m_network->get(makeRequest(url, m_agent, locale()));
        auto *reply = new OsmGeocodeReply(network, reverse, m_extended, limit, offset, this);
        reply->notify = [this](QGeoCodeReply *r, bool ok) {
            if (!ok)
                emit errorOccurred(r, r->error(), r->errorString());
            emit finished(r);
        };
        return reply;
    }

    QNetworkAccessManager *m_network;
    QString m_agent;
    QString m_host;
    bool m_extended = false;
};

// ---------------------------------------------------------------------------------------------------------------
// Routing

QGeoManeuver::InstructionDirection directionOf(const QString &type, const QString &modifier) {
    const bool bear = type == QLatin1String("fork") || type == QLatin1String("merge");
    if (modifier == QLatin1String("uturn"))
        return QGeoManeuver::DirectionUTurnLeft;
    if (modifier == QLatin1String("sharp right"))
        return QGeoManeuver::DirectionHardRight;
    if (modifier == QLatin1String("right"))
        return QGeoManeuver::DirectionRight;
    if (modifier == QLatin1String("slight right"))
        return bear ? QGeoManeuver::DirectionBearRight : QGeoManeuver::DirectionLightRight;
    if (modifier == QLatin1String("straight"))
        return QGeoManeuver::DirectionForward;
    if (modifier == QLatin1String("slight left"))
        return bear ? QGeoManeuver::DirectionBearLeft : QGeoManeuver::DirectionLightLeft;
    if (modifier == QLatin1String("left"))
        return QGeoManeuver::DirectionLeft;
    if (modifier == QLatin1String("sharp left"))
        return QGeoManeuver::DirectionHardLeft;
    return type == QLatin1String("arrive") ? QGeoManeuver::NoDirection : QGeoManeuver::DirectionForward;
}

QString compass(double bearing) {
    static const char *const names[] = {"north", "northeast", "east", "southeast",
                                        "south", "southwest", "west", "northwest"};
    const int index = static_cast<int>(std::lround(std::fmod(bearing + 360.0, 360.0) / 45.0)) % 8;
    return QLatin1String(names[index]);
}

QString ordinal(int n) {
    static const char *const words[] = {"first", "second",  "third",  "fourth", "fifth",
                                        "sixth", "seventh", "eighth", "ninth",  "tenth"};
    if (n >= 1 && n <= 10)
        return QLatin1String(words[n - 1]);
    return QString::number(n) + QStringLiteral("th");
}

// An instruction in English from the maneuver of an OSRM step.
QString instructionOf(const QJsonObject &step) {
    const QJsonObject maneuver = step.value(QStringLiteral("maneuver")).toObject();
    const QString type = maneuver.value(QStringLiteral("type")).toString();
    QString modifier = maneuver.value(QStringLiteral("modifier")).toString();
    const QString name = step.value(QStringLiteral("name")).toString();
    const QString onto = name.isEmpty() ? QString() : QStringLiteral(" onto ") + name;
    const QString turn = modifier == QLatin1String("straight") ? QStringLiteral("Continue straight")
                         : modifier == QLatin1String("uturn")  ? QStringLiteral("Make a U-turn")
                         : modifier.isEmpty()                  ? QStringLiteral("Continue")
                                                               : QStringLiteral("Turn ") + modifier;
    if (type == QLatin1String("depart"))
        return QStringLiteral("Head %1").arg(compass(maneuver.value(QStringLiteral("bearing_after")).toDouble())) +
               (name.isEmpty() ? QString() : QStringLiteral(" on ") + name);
    if (type == QLatin1String("arrive"))
        return QStringLiteral("You have arrived at your destination") +
               (modifier == QLatin1String("left") || modifier == QLatin1String("right")
                    ? QStringLiteral(", on the ") + modifier
                    : QString());
    if (type == QLatin1String("roundabout") || type == QLatin1String("rotary")) {
        const int exit = maneuver.value(QStringLiteral("exit")).toInt();
        return exit > 0 ? QStringLiteral("Enter the roundabout and take the %1 exit").arg(ordinal(exit)) + onto
                        : QStringLiteral("Enter the roundabout") + onto;
    }
    if (type == QLatin1String("exit roundabout") || type == QLatin1String("exit rotary"))
        return QStringLiteral("Exit the roundabout") + onto;
    if (type == QLatin1String("new name") || type == QLatin1String("continue"))
        return (modifier.isEmpty() || modifier == QLatin1String("straight") ? QStringLiteral("Continue") : turn) + onto;
    if (type == QLatin1String("merge"))
        return QStringLiteral("Merge") + (modifier.isEmpty() ? QString() : QLatin1Char(' ') + modifier) + onto;
    if (type == QLatin1String("on ramp"))
        return QStringLiteral("Take the ramp") +
               (modifier.isEmpty() ? QString() : QStringLiteral(" on the ") + modifier) + onto;
    if (type == QLatin1String("off ramp"))
        return QStringLiteral("Take the exit") +
               (modifier.isEmpty() ? QString() : QStringLiteral(" on the ") + modifier) + onto;
    if (type == QLatin1String("fork"))
        return QStringLiteral("Keep ") +
               (modifier.contains(QLatin1String("left")) ? QStringLiteral("left") : QStringLiteral("right")) +
               QStringLiteral(" at the fork") + onto;
    if (type == QLatin1String("end of road"))
        return turn + QStringLiteral(" at the end of the road") + onto;
    return turn + onto;
}

class OsmRouteReply : public QGeoRouteReply {
public:
    OsmRouteReply(QNetworkReply *network, const QGeoRouteRequest &request, QObject *parent)
        : QGeoRouteReply(request, parent), m_network(network) {
        QObject::connect(network, &QNetworkReply::finished, this, [this] { networkFinished(); });
    }
    ~OsmRouteReply() override {
        if (m_network)
            m_network->deleteLater();
    }
    void abort() override {
        if (m_network)
            m_network->abort();
        QGeoRouteReply::abort();
    }
    std::function<void(QGeoRouteReply *, bool)> notify;

private:
    void fail(Error error, const QString &text) {
        setError(error, text);
        if (notify)
            notify(this, false);
    }

    void networkFinished() {
        if (!m_network || isFinished())
            return;
        QByteArray body;
        QString error;
        const bool ok = readReply(m_network, &body, &error);
        m_network->deleteLater();
        m_network = nullptr;
        if (!ok)
            return fail(CommunicationError, error);
        QJsonParseError parseError;
        const QJsonObject json = QJsonDocument::fromJson(body, &parseError).object();
        if (parseError.error != QJsonParseError::NoError)
            return fail(ParseError, QStringLiteral("The answer of OSRM is not JSON: %1").arg(parseError.errorString()));
        const QString code = json.value(QStringLiteral("code")).toString();
        if (code != QLatin1String("Ok")) {
            const QString message = json.value(QStringLiteral("message")).toString();
            return fail(code == QLatin1String("InvalidOptions") || code == QLatin1String("InvalidQuery")
                            ? UnsupportedOptionError
                            : UnknownError,
                        message.isEmpty() ? code : message);
        }
        const QGeoRouteRequest req = request();
        const QList<QGeoCoordinate> waypoints = req.waypoints();
        QList<QGeoRoute> routes;
        int index = 0;
        for (const QJsonValue routeValue : json.value(QStringLiteral("routes")).toArray()) {
            const QJsonObject r = routeValue.toObject();
            QGeoRoute route;
            route.setRouteId(QString::number(index++));
            route.setRequest(req);
            route.setDistance(r.value(QStringLiteral("distance")).toDouble());
            route.setTravelTime(static_cast<int>(std::lround(r.value(QStringLiteral("duration")).toDouble())));
            const QGeoRouteRequest::TravelModes modes = req.travelModes();
            route.setTravelMode(modes.testFlag(QGeoRouteRequest::PedestrianTravel)
                                    ? QGeoRouteRequest::PedestrianTravel
                                    : (modes.testFlag(QGeoRouteRequest::BicycleTravel) ? QGeoRouteRequest::BicycleTravel
                                                                                       : QGeoRouteRequest::CarTravel));
            const QList<QGeoCoordinate> path =
                decodePolyline(r.value(QStringLiteral("geometry")).toString().toLatin1(), 6);
            route.setPath(path);
            if (!path.isEmpty())
                route.setBounds(QGeoRectangle(path));
            QList<QGeoRoute> legs;
            QGeoRouteSegment first;
            QGeoRouteSegment previous;
            bool havePrevious = false;
            const QJsonArray legArray = r.value(QStringLiteral("legs")).toArray();
            for (qsizetype l = 0; l < legArray.size(); ++l) {
                const QJsonObject legJson = legArray.at(l).toObject();
                QGeoRoute leg;
                leg.setRequest(req);
                leg.setDistance(legJson.value(QStringLiteral("distance")).toDouble());
                leg.setTravelTime(static_cast<int>(std::lround(legJson.value(QStringLiteral("duration")).toDouble())));
                leg.setTravelMode(route.travelMode());
                QList<QGeoCoordinate> legPath;
                QGeoRouteSegment legFirst;
                const QJsonArray steps = legJson.value(QStringLiteral("steps")).toArray();
                for (qsizetype s = 0; s < steps.size(); ++s) {
                    const QJsonObject step = steps.at(s).toObject();
                    const QJsonObject m = step.value(QStringLiteral("maneuver")).toObject();
                    const QJsonArray location = m.value(QStringLiteral("location")).toArray();
                    const QList<QGeoCoordinate> stepPath =
                        decodePolyline(step.value(QStringLiteral("geometry")).toString().toLatin1(), 6);
                    for (const QGeoCoordinate &c : stepPath) {
                        if (legPath.isEmpty() || legPath.last() != c)
                            legPath.append(c);
                    }
                    QGeoManeuver maneuver;
                    if (location.size() == 2)
                        maneuver.setPosition(QGeoCoordinate(location.at(1).toDouble(), location.at(0).toDouble()));
                    maneuver.setInstructionText(instructionOf(step));
                    maneuver.setDirection(directionOf(m.value(QStringLiteral("type")).toString(),
                                                      m.value(QStringLiteral("modifier")).toString()));
                    maneuver.setTimeToNextInstruction(
                        static_cast<int>(std::lround(step.value(QStringLiteral("duration")).toDouble())));
                    maneuver.setDistanceToNextInstruction(step.value(QStringLiteral("distance")).toDouble());
                    QVariantMap attributes;
                    attributes.insert(QStringLiteral("road"), step.value(QStringLiteral("name")).toString());
                    attributes.insert(QStringLiteral("type"), m.value(QStringLiteral("type")).toString());
                    attributes.insert(QStringLiteral("modifier"), m.value(QStringLiteral("modifier")).toString());
                    maneuver.setExtendedAttributes(attributes);
                    const bool arrive = m.value(QStringLiteral("type")).toString() == QLatin1String("arrive");
                    if (arrive && l + 1 < waypoints.size())
                        maneuver.setWaypoint(waypoints.at(l + 1));
                    QGeoRouteSegment segment;
                    segment.setPath(stepPath);
                    segment.setDistance(step.value(QStringLiteral("distance")).toDouble());
                    segment.setTravelTime(
                        static_cast<int>(std::lround(step.value(QStringLiteral("duration")).toDouble())));
                    segment.setManeuver(maneuver);
                    segment.setLegLastSegment(s + 1 == steps.size());
                    if (havePrevious)
                        previous.setNextRouteSegment(segment);
                    else
                        first = segment;
                    if (!legFirst.isValid())
                        legFirst = segment;
                    previous = segment;
                    havePrevious = true;
                }
                leg.setPath(legPath);
                if (!legPath.isEmpty())
                    leg.setBounds(QGeoRectangle(legPath));
                leg.setFirstRouteSegment(legFirst);
                legs.append(leg);
            }
            route.setFirstRouteSegment(first);
            route.setRouteLegs(legs);
            routes.append(route);
        }
        setRoutes(routes);
        setFinished(true);
        if (notify)
            notify(this, true);
    }

    QPointer<QNetworkReply> m_network;
};

class OsmRoutingEngine : public QGeoRoutingManagerEngine {
public:
    explicit OsmRoutingEngine(const QVariantMap &parameters) : QGeoRoutingManagerEngine(parameters) {
        m_agent = userAgent(parameters);
        m_host = parameters
                     .value(QStringLiteral("osm.routing.host"),
                            QStringLiteral("https://router.project-osrm.org/route/v1/driving/"))
                     .toString();
        if (!m_host.endsWith(QLatin1Char('/')))
            m_host += QLatin1Char('/');
        m_network = new QNetworkAccessManager(this);
        setSupportedTravelModes(QGeoRouteRequest::CarTravel | QGeoRouteRequest::PedestrianTravel |
                                QGeoRouteRequest::BicycleTravel);
        setSupportedFeatureTypes(QGeoRouteRequest::NoFeature);
        setSupportedFeatureWeights(QGeoRouteRequest::NeutralFeatureWeight);
        setSupportedRouteOptimizations(QGeoRouteRequest::FastestRoute);
        setSupportedSegmentDetails(QGeoRouteRequest::BasicSegmentData);
        setSupportedManeuverDetails(QGeoRouteRequest::BasicManeuvers);
    }

    QGeoRouteReply *calculateRoute(const QGeoRouteRequest &request) override {
        const QList<QGeoCoordinate> waypoints = request.waypoints();
        if (waypoints.size() < 2) {
            auto *reply = new QGeoRouteReply(QGeoRouteReply::UnsupportedOptionError,
                                             QStringLiteral("A route needs at least two waypoints."), this);
            return reply;
        }
        QString host = m_host;
        const QGeoRouteRequest::TravelModes modes = request.travelModes();
        if (host.endsWith(QLatin1String("/driving/"))) {
            if (modes.testFlag(QGeoRouteRequest::PedestrianTravel) && !modes.testFlag(QGeoRouteRequest::CarTravel))
                host.replace(host.size() - 9, 9, QStringLiteral("/foot/"));
            else if (modes.testFlag(QGeoRouteRequest::BicycleTravel) && !modes.testFlag(QGeoRouteRequest::CarTravel))
                host.replace(host.size() - 9, 9, QStringLiteral("/bike/"));
        }
        QStringList points;
        for (const QGeoCoordinate &c : waypoints)
            points << QStringLiteral("%1,%2").arg(QString::number(c.longitude(), 'f', 7),
                                                  QString::number(c.latitude(), 'f', 7));
        QUrl url(host + points.join(QLatin1Char(';')));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("overview"), QStringLiteral("full"));
        query.addQueryItem(QStringLiteral("steps"), QStringLiteral("true"));
        query.addQueryItem(QStringLiteral("geometries"), QStringLiteral("polyline6"));
        query.addQueryItem(QStringLiteral("alternatives"),
                           request.numberAlternativeRoutes() > 0 ? QStringLiteral("true") : QStringLiteral("false"));
        url.setQuery(query);
        QNetworkReply *network = m_network->get(makeRequest(url, m_agent, locale()));
        auto *reply = new OsmRouteReply(network, request, this);
        reply->notify = [this](QGeoRouteReply *r, bool ok) {
            if (!ok)
                emit errorOccurred(r, r->error(), r->errorString());
            emit finished(r);
        };
        return reply;
    }

private:
    QNetworkAccessManager *m_network;
    QString m_agent;
    QString m_host;
};

} // namespace

QGeoCodingManagerEngine *OsmFactory::createGeocodingManagerEngine(const QVariantMap &parameters,
                                                                  QGeoServiceProvider::Error *error,
                                                                  QString *errorString) const {
    if (error)
        *error = QGeoServiceProvider::NoError;
    if (errorString)
        errorString->clear();
    return new OsmGeocodingEngine(parameters);
}

QGeoRoutingManagerEngine *OsmFactory::createRoutingManagerEngine(const QVariantMap &parameters,
                                                                 QGeoServiceProvider::Error *error,
                                                                 QString *errorString) const {
    if (error)
        *error = QGeoServiceProvider::NoError;
    if (errorString)
        errorString->clear();
    return new OsmRoutingEngine(parameters);
}

} // namespace QtLocationPrivate
