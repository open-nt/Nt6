// MIT License - see LICENSE
//
// The value classes of routing: QGeoManeuver and QGeoRouteRequest are implicitly shared; QGeoRoute and
// QGeoRouteSegment are explicitly shared, as in Qt, so that a segment and the next one it refers to, and a route and
// its legs, stay linked when they are copied.
#include <QtLocation/qgeoroute.h>

#include <QtLocation/qgeomaneuver.h>
#include <QtLocation/qgeorouterequest.h>
#include <QtLocation/qgeoroutesegment.h>

#include <map>

// ---------------------------------------------------------------------------------------------------------------
// QGeoManeuver

struct QGeoManeuver::Data {
    bool valid = false;
    QGeoCoordinate position;
    QString instructionText;
    InstructionDirection direction = NoDirection;
    int timeToNextInstruction = 0;
    qreal distanceToNextInstruction = 0.0;
    QGeoCoordinate waypoint;
    QVariantMap extendedAttributes;
};

/*!
    \class QGeoManeuver
    \inmodule NtLocation
    \brief The QGeoManeuver class represents what to do at the start of a route segment: an
    instruction, a direction and a position.

    \differences
    None.
    \enddifferences

    \sa QGeoRouteSegment
*/

/*!
    \enum QGeoManeuver::InstructionDirection

    This enum describes the change of direction of a maneuver.

    \value NoDirection No direction, such as at the destination.
    \value DirectionForward Continue straight on.
    \value DirectionBearRight Bear right.
    \value DirectionLightRight Turn slightly right.
    \value DirectionRight Turn right.
    \value DirectionHardRight Turn sharply right.
    \value DirectionUTurnRight Make a U-turn to the right.
    \value DirectionUTurnLeft Make a U-turn to the left.
    \value DirectionHardLeft Turn sharply left.
    \value DirectionLeft Turn left.
    \value DirectionLightLeft Turn slightly left.
    \value DirectionBearLeft Bear left.
*/

/*!
    Constructs an invalid maneuver.
*/
QGeoManeuver::QGeoManeuver() : d(std::make_shared<Data>()) {}

/*!
    Constructs a copy of \a other.
*/
QGeoManeuver::QGeoManeuver(const QGeoManeuver &other) noexcept = default;

/*!
    Constructs a maneuver by moving \a other.
*/
QGeoManeuver::QGeoManeuver(QGeoManeuver &&other) noexcept : d(std::move(other.d)) {
    other.d = std::make_shared<Data>();
}

/*!
    Destroys the maneuver.
*/
QGeoManeuver::~QGeoManeuver() = default;

/*!
    Assigns \a other to this maneuver and returns a reference to it.
*/
QGeoManeuver &QGeoManeuver::operator=(const QGeoManeuver &other) = default;

/*!
    Moves \a other into this maneuver and returns a reference to it.
*/
QGeoManeuver &QGeoManeuver::operator=(QGeoManeuver &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    \fn void QGeoManeuver::swap(QGeoManeuver &other)

    Swaps this maneuver with \a other.
*/

QGeoManeuver::Data &QGeoManeuver::detach() {
    if (d.use_count() > 1)
        d = std::make_shared<Data>(*d);
    d->valid = true;
    return *d;
}

bool QGeoManeuver::equals(const QGeoManeuver &o) const {
    const Data &a = *d, &b = *o.d;
    return a.valid == b.valid && a.position == b.position && a.instructionText == b.instructionText &&
           a.direction == b.direction && a.timeToNextInstruction == b.timeToNextInstruction &&
           a.distanceToNextInstruction == b.distanceToNextInstruction && a.waypoint == b.waypoint &&
           a.extendedAttributes == b.extendedAttributes;
}

/*!
    Returns \c true once anything of the maneuver has been set.
*/
bool QGeoManeuver::isValid() const { return d->valid; }

/*!
    Sets the position of the maneuver to \a position.
*/
void QGeoManeuver::setPosition(const QGeoCoordinate &position) { detach().position = position; }

/*!
    Returns the position of the maneuver.
*/
QGeoCoordinate QGeoManeuver::position() const { return d->position; }

/*!
    Sets the instruction to \a instructionText, such as "Turn left onto Queen Street".
*/
void QGeoManeuver::setInstructionText(const QString &instructionText) { detach().instructionText = instructionText; }

/*!
    Returns the instruction of the maneuver.
*/
QString QGeoManeuver::instructionText() const { return d->instructionText; }

/*!
    Sets the change of direction to \a direction.
*/
void QGeoManeuver::setDirection(InstructionDirection direction) { detach().direction = direction; }

/*!
    Returns the change of direction.
*/
QGeoManeuver::InstructionDirection QGeoManeuver::direction() const { return d->direction; }

/*!
    Sets the time to the next maneuver to \a secs seconds.
*/
void QGeoManeuver::setTimeToNextInstruction(int secs) { detach().timeToNextInstruction = secs; }

/*!
    Returns the time to the next maneuver in seconds.
*/
int QGeoManeuver::timeToNextInstruction() const { return d->timeToNextInstruction; }

/*!
    Sets the distance to the next maneuver to \a distance metres.
*/
void QGeoManeuver::setDistanceToNextInstruction(qreal distance) { detach().distanceToNextInstruction = distance; }

/*!
    Returns the distance to the next maneuver in metres.
*/
qreal QGeoManeuver::distanceToNextInstruction() const { return d->distanceToNextInstruction; }

/*!
    Sets the waypoint that the maneuver reaches to \a coordinate.
*/
void QGeoManeuver::setWaypoint(const QGeoCoordinate &coordinate) { detach().waypoint = coordinate; }

/*!
    Returns the waypoint that the maneuver reaches, or an invalid coordinate.
*/
QGeoCoordinate QGeoManeuver::waypoint() const { return d->waypoint; }

/*!
    Sets attributes of the provider to \a extendedAttributes.
*/
void QGeoManeuver::setExtendedAttributes(const QVariantMap &extendedAttributes) {
    detach().extendedAttributes = extendedAttributes;
}

/*!
    Returns attributes of the provider, such as the name of the road.
*/
QVariantMap QGeoManeuver::extendedAttributes() const { return d->extendedAttributes; }

// ---------------------------------------------------------------------------------------------------------------
// QGeoRouteSegment

struct QGeoRouteSegment::Data {
    bool valid = false;
    bool legLast = false;
    int travelTime = 0;
    qreal distance = 0.0;
    QList<QGeoCoordinate> path;
    QGeoManeuver maneuver;
    std::shared_ptr<Data> next;
};

/*!
    \class QGeoRouteSegment
    \inmodule NtLocation
    \brief The QGeoRouteSegment class represents a piece of a route, from one maneuver to the next.

    Segments form a list: QGeoRoute::firstRouteSegment() is the first, and nextRouteSegment() leads
    to the others until an invalid one.

    \code
    for (QGeoRouteSegment s = route.firstRouteSegment(); s.isValid(); s = s.nextRouteSegment())
        qDebug() << s.maneuver().instructionText() << s.distance();
    \endcode

    QGeoRouteSegment is explicitly shared: a copy refers to the same segment.

    \differences
    None.
    \enddifferences
*/

/*!
    Constructs an invalid segment.
*/
QGeoRouteSegment::QGeoRouteSegment() : d(std::make_shared<Data>()) {}

QGeoRouteSegment::QGeoRouteSegment(std::shared_ptr<Data> data) : d(data ? std::move(data) : std::make_shared<Data>()) {}

/*!
    Constructs a segment that refers to the same segment as \a other.
*/
QGeoRouteSegment::QGeoRouteSegment(const QGeoRouteSegment &other) noexcept = default;

/*!
    Constructs a segment by moving \a other.
*/
QGeoRouteSegment::QGeoRouteSegment(QGeoRouteSegment &&other) noexcept : d(std::move(other.d)) {
    other.d = std::make_shared<Data>();
}

/*!
    Destroys the segment.
*/
QGeoRouteSegment::~QGeoRouteSegment() = default;

/*!
    Makes this segment refer to the segment of \a other and returns a reference to it.
*/
QGeoRouteSegment &QGeoRouteSegment::operator=(const QGeoRouteSegment &other) = default;

/*!
    Moves \a other into this segment and returns a reference to it.
*/
QGeoRouteSegment &QGeoRouteSegment::operator=(QGeoRouteSegment &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    \fn void QGeoRouteSegment::swap(QGeoRouteSegment &other)

    Swaps this segment with \a other.
*/

bool QGeoRouteSegment::equals(const QGeoRouteSegment &o) const {
    if (d == o.d)
        return true;
    const Data &a = *d, &b = *o.d;
    return a.valid == b.valid && a.legLast == b.legLast && a.travelTime == b.travelTime && a.distance == b.distance &&
           a.path == b.path && a.maneuver == b.maneuver;
}

/*!
    Returns \c true once anything of the segment has been set.
*/
bool QGeoRouteSegment::isValid() const { return d->valid; }

/*!
    Returns \c true if the segment is the last of its leg of the route.
*/
bool QGeoRouteSegment::isLegLastSegment() const { return d->legLast; }

/*!
    Sets whether the segment is the last of its leg to \a lastSegment.
*/
void QGeoRouteSegment::setLegLastSegment(bool lastSegment) {
    d->valid = true;
    d->legLast = lastSegment;
}

/*!
    Sets the segment that follows this one to \a routeSegment.
*/
void QGeoRouteSegment::setNextRouteSegment(const QGeoRouteSegment &routeSegment) {
    d->valid = true;
    d->next = routeSegment.d;
}

/*!
    Returns the segment that follows this one, or an invalid segment.
*/
QGeoRouteSegment QGeoRouteSegment::nextRouteSegment() const { return QGeoRouteSegment(d->next); }

/*!
    Sets the time that the segment takes to \a secs seconds.
*/
void QGeoRouteSegment::setTravelTime(int secs) {
    d->valid = true;
    d->travelTime = secs;
}

/*!
    Returns the time that the segment takes, in seconds.
*/
int QGeoRouteSegment::travelTime() const { return d->travelTime; }

/*!
    Sets the length of the segment to \a distance metres.
*/
void QGeoRouteSegment::setDistance(qreal distance) {
    d->valid = true;
    d->distance = distance;
}

/*!
    Returns the length of the segment in metres.
*/
qreal QGeoRouteSegment::distance() const { return d->distance; }

/*!
    Sets the geometry of the segment to \a path.
*/
void QGeoRouteSegment::setPath(const QList<QGeoCoordinate> &path) {
    d->valid = true;
    d->path = path;
}

/*!
    Returns the geometry of the segment.
*/
QList<QGeoCoordinate> QGeoRouteSegment::path() const { return d->path; }

/*!
    Sets the maneuver at the start of the segment to \a maneuver.
*/
void QGeoRouteSegment::setManeuver(const QGeoManeuver &maneuver) {
    d->valid = true;
    d->maneuver = maneuver;
}

/*!
    Returns the maneuver at the start of the segment.
*/
QGeoManeuver QGeoRouteSegment::maneuver() const { return d->maneuver; }

// ---------------------------------------------------------------------------------------------------------------
// QGeoRouteRequest

struct QGeoRouteRequest::Data {
    QList<QGeoCoordinate> waypoints;
    QList<QGeoRectangle> excludeAreas;
    int alternatives = 0;
    TravelModes travelModes = CarTravel;
    std::map<FeatureType, FeatureWeight> weights;
    RouteOptimizations optimization = FastestRoute;
    SegmentDetail segmentDetail = BasicSegmentData;
    ManeuverDetail maneuverDetail = BasicManeuvers;
    QDateTime departureTime;
};

/*!
    \class QGeoRouteRequest
    \inmodule NtLocation
    \brief The QGeoRouteRequest class holds what a route is asked for: waypoints, travel mode,
    features to avoid or prefer, and how much detail.

    \code
    QGeoRouteRequest request(QGeoCoordinate(-27.47, 153.02), QGeoCoordinate(-27.95, 153.40));
    request.setTravelModes(QGeoRouteRequest::CarTravel);
    request.setFeatureWeight(QGeoRouteRequest::TollFeature, QGeoRouteRequest::AvoidFeatureWeight);
    routingManager->calculateRoute(request);
    \endcode

    \differences
    None.
    \enddifferences

    \sa QGeoRoutingManager
*/

/*!
    \enum QGeoRouteRequest::TravelMode

    This enum describes how the route is travelled. TravelModes is a QFlags of them.

    \value CarTravel By car.
    \value PedestrianTravel On foot.
    \value BicycleTravel By bicycle.
    \value PublicTransitTravel By public transport.
    \value TruckTravel By truck.
*/

/*!
    \enum QGeoRouteRequest::FeatureType

    This enum describes features of a route that can be weighted. FeatureTypes is a QFlags of them.

    \value NoFeature No feature.
    \value TollFeature Toll roads.
    \value HighwayFeature Highways.
    \value PublicTransitFeature Public transport.
    \value FerryFeature Ferries.
    \value TunnelFeature Tunnels.
    \value DirtRoadFeature Unsealed roads.
    \value ParksFeature Parks.
    \value MotorPoolLaneFeature Lanes for vehicles with several people.
    \value TrafficFeature Traffic conditions.
*/

/*!
    \enum QGeoRouteRequest::FeatureWeight

    This enum describes how a feature is weighted. FeatureWeights is a QFlags of them.

    \value NeutralFeatureWeight No preference.
    \value PreferFeatureWeight Use the feature where possible.
    \value RequireFeatureWeight Only routes with the feature.
    \value AvoidFeatureWeight Avoid the feature where possible.
    \value DisallowFeatureWeight Only routes without the feature.
*/

/*!
    \enum QGeoRouteRequest::RouteOptimization

    This enum describes what the route is optimized for. RouteOptimizations is a QFlags of them.

    \value ShortestRoute The shortest distance.
    \value FastestRoute The shortest time.
    \value MostEconomicRoute The lowest cost.
    \value MostScenicRoute The most scenic.
*/

/*!
    \enum QGeoRouteRequest::SegmentDetail

    This enum describes how much detail the segments have. SegmentDetails is a QFlags of them.

    \value NoSegmentData No segments.
    \value BasicSegmentData Segments with their paths.
*/

/*!
    \enum QGeoRouteRequest::ManeuverDetail

    This enum describes how much detail the maneuvers have. ManeuverDetails is a QFlags of them.

    \value NoManeuvers No maneuvers.
    \value BasicManeuvers Maneuvers with their instructions.
*/

/*!
    Constructs a request for a route through \a waypoints.
*/
QGeoRouteRequest::QGeoRouteRequest(const QList<QGeoCoordinate> &waypoints) : d(std::make_shared<Data>()) {
    d->waypoints = waypoints;
}

/*!
    Constructs a request for a route from \a origin to \a destination.
*/
QGeoRouteRequest::QGeoRouteRequest(const QGeoCoordinate &origin, const QGeoCoordinate &destination)
    : d(std::make_shared<Data>()) {
    d->waypoints = {origin, destination};
}

/*!
    Constructs a copy of \a other.
*/
QGeoRouteRequest::QGeoRouteRequest(const QGeoRouteRequest &other) noexcept = default;

/*!
    Constructs a request by moving \a other.
*/
QGeoRouteRequest::QGeoRouteRequest(QGeoRouteRequest &&other) noexcept : d(std::move(other.d)) {
    other.d = std::make_shared<Data>();
}

/*!
    Destroys the request.
*/
QGeoRouteRequest::~QGeoRouteRequest() = default;

/*!
    Assigns \a other to this request and returns a reference to it.
*/
QGeoRouteRequest &QGeoRouteRequest::operator=(const QGeoRouteRequest &other) = default;

/*!
    Moves \a other into this request and returns a reference to it.
*/
QGeoRouteRequest &QGeoRouteRequest::operator=(QGeoRouteRequest &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    \fn void QGeoRouteRequest::swap(QGeoRouteRequest &other)

    Swaps this request with \a other.
*/

QGeoRouteRequest::Data &QGeoRouteRequest::detach() {
    if (d.use_count() > 1)
        d = std::make_shared<Data>(*d);
    return *d;
}

bool QGeoRouteRequest::equals(const QGeoRouteRequest &o) const {
    const Data &a = *d, &b = *o.d;
    return a.waypoints == b.waypoints && a.excludeAreas == b.excludeAreas && a.alternatives == b.alternatives &&
           a.travelModes == b.travelModes && a.weights == b.weights && a.optimization == b.optimization &&
           a.segmentDetail == b.segmentDetail && a.maneuverDetail == b.maneuverDetail &&
           a.departureTime == b.departureTime;
}

/*!
    Sets the waypoints of the route to \a waypoints: the origin, any stops, and the destination.
*/
void QGeoRouteRequest::setWaypoints(const QList<QGeoCoordinate> &waypoints) { detach().waypoints = waypoints; }

/*!
    Returns the waypoints of the route.
*/
QList<QGeoCoordinate> QGeoRouteRequest::waypoints() const { return d->waypoints; }

/*!
    Sets the areas the route must avoid to \a areas.
*/
void QGeoRouteRequest::setExcludeAreas(const QList<QGeoRectangle> &areas) { detach().excludeAreas = areas; }

/*!
    Returns the areas the route must avoid.
*/
QList<QGeoRectangle> QGeoRouteRequest::excludeAreas() const { return d->excludeAreas; }

/*!
    Sets the number of alternative routes asked for to \a alternatives.
*/
void QGeoRouteRequest::setNumberAlternativeRoutes(int alternatives) {
    detach().alternatives = alternatives < 0 ? 0 : alternatives;
}

/*!
    Returns the number of alternative routes asked for.
*/
int QGeoRouteRequest::numberAlternativeRoutes() const { return d->alternatives; }

/*!
    Sets how the route is travelled to \a travelModes.
*/
void QGeoRouteRequest::setTravelModes(TravelModes travelModes) { detach().travelModes = travelModes; }

/*!
    Returns how the route is travelled.
*/
QGeoRouteRequest::TravelModes QGeoRouteRequest::travelModes() const { return d->travelModes; }

/*!
    Weights \a featureType with \a featureWeight. NeutralFeatureWeight removes the weight.
*/
void QGeoRouteRequest::setFeatureWeight(FeatureType featureType, FeatureWeight featureWeight) {
    if (featureType == NoFeature)
        return;
    Data &data = detach();
    if (featureWeight == NeutralFeatureWeight)
        data.weights.erase(featureType);
    else
        data.weights[featureType] = featureWeight;
}

/*!
    Returns the weight of \a featureType.
*/
QGeoRouteRequest::FeatureWeight QGeoRouteRequest::featureWeight(FeatureType featureType) const {
    const auto it = d->weights.find(featureType);
    return it == d->weights.end() ? NeutralFeatureWeight : it->second;
}

/*!
    Returns the feature types that have a weight.
*/
QList<QGeoRouteRequest::FeatureType> QGeoRouteRequest::featureTypes() const {
    QList<FeatureType> out;
    for (const auto &entry : d->weights)
        out.append(entry.first);
    return out;
}

/*!
    Sets what the route is optimized for to \a optimization.
*/
void QGeoRouteRequest::setRouteOptimization(RouteOptimizations optimization) { detach().optimization = optimization; }

/*!
    Returns what the route is optimized for.
*/
QGeoRouteRequest::RouteOptimizations QGeoRouteRequest::routeOptimization() const { return d->optimization; }

/*!
    Sets how much detail the segments have to \a segmentDetail.
*/
void QGeoRouteRequest::setSegmentDetail(SegmentDetail segmentDetail) { detach().segmentDetail = segmentDetail; }

/*!
    Returns how much detail the segments have.
*/
QGeoRouteRequest::SegmentDetail QGeoRouteRequest::segmentDetail() const { return d->segmentDetail; }

/*!
    Sets how much detail the maneuvers have to \a maneuverDetail.
*/
void QGeoRouteRequest::setManeuverDetail(ManeuverDetail maneuverDetail) { detach().maneuverDetail = maneuverDetail; }

/*!
    Returns how much detail the maneuvers have.
*/
QGeoRouteRequest::ManeuverDetail QGeoRouteRequest::maneuverDetail() const { return d->maneuverDetail; }

/*!
    Sets the time of departure to \a departureTime.
*/
void QGeoRouteRequest::setDepartureTime(const QDateTime &departureTime) { detach().departureTime = departureTime; }

/*!
    Returns the time of departure, or an invalid time for now.
*/
QDateTime QGeoRouteRequest::departureTime() const { return d->departureTime; }

// ---------------------------------------------------------------------------------------------------------------
// QGeoRoute

struct QGeoRoute::Data {
    QString routeId;
    QGeoRouteRequest request;
    QGeoRectangle bounds;
    QGeoRouteSegment first;
    int travelTime = 0;
    qreal distance = 0.0;
    QGeoRouteRequest::TravelMode travelMode = QGeoRouteRequest::CarTravel;
    QList<QGeoCoordinate> path;
    QList<QGeoRoute> legs;
    QVariantMap extendedAttributes;
    int legIndex = 0;
    std::weak_ptr<Data> overall;
};

/*!
    \class QGeoRoute
    \inmodule NtLocation
    \brief The QGeoRoute class represents a route between waypoints: its path, distance, time,
    segments and legs.

    A route from QGeoRouteReply::routes() has a path() to draw, a distance() in metres and a
    travelTime() in seconds, segments with maneuvers, and one leg per stretch between two waypoints
    in routeLegs(). A leg is itself a QGeoRoute, with legIndex() and overallRoute().

    QGeoRoute is explicitly shared: a copy refers to the same route.

    \differences
    None.
    \enddifferences

    \sa QGeoRoutingManager, QGeoRouteSegment
*/

/*!
    Constructs an empty route.
*/
QGeoRoute::QGeoRoute() : d(std::make_shared<Data>()) {}

QGeoRoute::QGeoRoute(std::shared_ptr<Data> data) : d(data ? std::move(data) : std::make_shared<Data>()) {}

/*!
    Constructs a route that refers to the same route as \a other.
*/
QGeoRoute::QGeoRoute(const QGeoRoute &other) noexcept = default;

/*!
    Constructs a route by moving \a other.
*/
QGeoRoute::QGeoRoute(QGeoRoute &&other) noexcept : d(std::move(other.d)) { other.d = std::make_shared<Data>(); }

/*!
    Destroys the route.
*/
QGeoRoute::~QGeoRoute() = default;

/*!
    Makes this route refer to the route of \a other and returns a reference to it.
*/
QGeoRoute &QGeoRoute::operator=(const QGeoRoute &other) = default;

/*!
    Moves \a other into this route and returns a reference to it.
*/
QGeoRoute &QGeoRoute::operator=(QGeoRoute &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    \fn void QGeoRoute::swap(QGeoRoute &other)

    Swaps this route with \a other.
*/

bool QGeoRoute::equals(const QGeoRoute &o) const {
    if (d == o.d)
        return true;
    const Data &a = *d, &b = *o.d;
    return a.routeId == b.routeId && a.request == b.request && a.bounds == b.bounds && a.first == b.first &&
           a.travelTime == b.travelTime && a.distance == b.distance && a.travelMode == b.travelMode &&
           a.path == b.path && a.legs == b.legs && a.extendedAttributes == b.extendedAttributes &&
           a.legIndex == b.legIndex;
}

/*!
    Sets the identifier of the route to \a id.
*/
void QGeoRoute::setRouteId(const QString &id) { d->routeId = id; }

/*!
    Returns the identifier that the provider gave the route.
*/
QString QGeoRoute::routeId() const { return d->routeId; }

/*!
    Sets the request that the route answers to \a request.
*/
void QGeoRoute::setRequest(const QGeoRouteRequest &request) { d->request = request; }

/*!
    Returns the request that the route answers.
*/
QGeoRouteRequest QGeoRoute::request() const { return d->request; }

/*!
    Sets the bounds of the route to \a bounds.
*/
void QGeoRoute::setBounds(const QGeoRectangle &bounds) { d->bounds = bounds; }

/*!
    Returns the rectangle that holds the path of the route.
*/
QGeoRectangle QGeoRoute::bounds() const { return d->bounds; }

/*!
    Sets the first segment of the route to \a routeSegment.
*/
void QGeoRoute::setFirstRouteSegment(const QGeoRouteSegment &routeSegment) { d->first = routeSegment; }

/*!
    Returns the first segment of the route.
*/
QGeoRouteSegment QGeoRoute::firstRouteSegment() const { return d->first; }

/*!
    Returns the number of segments of the route.
*/
qsizetype QGeoRoute::segmentsCount() const { return segments().size(); }

/*!
    Returns the segments of the route in order.
*/
QList<QGeoRouteSegment> QGeoRoute::segments() const {
    QList<QGeoRouteSegment> out;
    for (QGeoRouteSegment s = d->first; s.isValid() && out.size() < 1000000; s = s.nextRouteSegment())
        out.append(s);
    return out;
}

/*!
    Sets the time that the route takes to \a secs seconds.
*/
void QGeoRoute::setTravelTime(int secs) { d->travelTime = secs; }

/*!
    Returns the time that the route takes, in seconds.
*/
int QGeoRoute::travelTime() const { return d->travelTime; }

/*!
    Sets the length of the route to \a distance metres.
*/
void QGeoRoute::setDistance(qreal distance) { d->distance = distance; }

/*!
    Returns the length of the route in metres.
*/
qreal QGeoRoute::distance() const { return d->distance; }

/*!
    Sets how the route is travelled to \a mode.
*/
void QGeoRoute::setTravelMode(QGeoRouteRequest::TravelMode mode) { d->travelMode = mode; }

/*!
    Returns how the route is travelled.
*/
QGeoRouteRequest::TravelMode QGeoRoute::travelMode() const { return d->travelMode; }

/*!
    Sets the geometry of the route to \a path.
*/
void QGeoRoute::setPath(const QList<QGeoCoordinate> &path) { d->path = path; }

/*!
    Returns the geometry of the route.
*/
QList<QGeoCoordinate> QGeoRoute::path() const { return d->path; }

/*!
    Sets the legs of the route to \a legs; each becomes a leg of this route.
*/
void QGeoRoute::setRouteLegs(const QList<QGeoRoute> &legs) {
    d->legs = legs;
    for (qsizetype i = 0; i < legs.size(); ++i) {
        legs.at(i).d->legIndex = static_cast<int>(i);
        legs.at(i).d->overall = d;
    }
}

/*!
    Returns the legs of the route: one per stretch between two waypoints.
*/
QList<QGeoRoute> QGeoRoute::routeLegs() const { return d->legs; }

/*!
    Sets attributes of the provider to \a extendedAttributes.
*/
void QGeoRoute::setExtendedAttributes(const QVariantMap &extendedAttributes) {
    d->extendedAttributes = extendedAttributes;
}

/*!
    Returns attributes of the provider.
*/
QVariantMap QGeoRoute::extendedAttributes() const { return d->extendedAttributes; }

/*!
    Sets the index of this leg in its overall route to \a idx.
*/
void QGeoRoute::setLegIndex(int idx) { d->legIndex = idx; }

/*!
    Returns the index of this leg in its overall route, or 0.
*/
int QGeoRoute::legIndex() const { return d->legIndex; }

/*!
    Sets the route that this leg belongs to to \a route.
*/
void QGeoRoute::setOverallRoute(const QGeoRoute &route) { d->overall = route.d; }

/*!
    Returns the route that this leg belongs to, or an empty route.
*/
QGeoRoute QGeoRoute::overallRoute() const { return QGeoRoute(d->overall.lock()); }

#include "moc_qgeomaneuver.cpp"     // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qgeoroute.cpp"        // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qgeoroutesegment.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
