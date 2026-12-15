// MIT License - see LICENSE
//
// The geocoding and routing managers, which a QGeoServiceProvider creates, and the engines behind them, which
// providers implement.
#include <QtLocation/qgeocodingmanager.h>
#include <QtLocation/qgeocodingmanagerengine.h>
#include <QtLocation/qgeoroutingmanager.h>
#include <QtLocation/qgeoroutingmanagerengine.h>

// ---------------------------------------------------------------------------------------------------------------
// QGeoCodingManagerEngine

struct QGeoCodingManagerEngine::Data {
    QString name;
    int version = -1;
    QLocale locale;
    QVariantMap parameters;
};

/*!
    \class QGeoCodingManagerEngine
    \inmodule NtLocation
    \brief The QGeoCodingManagerEngine class is the base of the geocoding engines of service
    providers.

    A provider implements geocode() and reverseGeocode(), returning replies that it finishes later,
    and emits finished() or errorOccurred() for them. QGeoCodingManager calls the engine for
    applications. The default implementations return a reply that has finished with
    QGeoCodeReply::UnsupportedOptionError.

    \differences
    Engines are created by factories registered with
    QGeoServiceProvider::registerServiceProvider(), not by plugins.
    \enddifferences

    \sa QGeoServiceProviderFactory
*/

/*!
    Constructs an engine with the provider's \a parameters and the given \a parent.
*/
QGeoCodingManagerEngine::QGeoCodingManagerEngine(const QVariantMap &parameters, QObject *parent)
    : QObject(parent), d(std::make_unique<Data>()) {
    d->parameters = parameters;
}

/*!
    Destroys the engine.
*/
QGeoCodingManagerEngine::~QGeoCodingManagerEngine() = default;

/*!
    Returns the name of the provider of the engine.
*/
QString QGeoCodingManagerEngine::managerName() const { return d->name; }

/*!
    Returns the version of the provider of the engine.
*/
int QGeoCodingManagerEngine::managerVersion() const { return d->version; }

void QGeoCodingManagerEngine::setManagerName(const QString &managerName) { d->name = managerName; }

void QGeoCodingManagerEngine::setManagerVersion(int managerVersion) { d->version = managerVersion; }

/*!
    Starts geocoding \a address within \a bounds and returns the reply.
*/
QGeoCodeReply *QGeoCodingManagerEngine::geocode(const QGeoAddress &address, const QGeoShape &bounds) {
    Q_UNUSED(address);
    Q_UNUSED(bounds);
    return new QGeoCodeReply(QGeoCodeReply::UnsupportedOptionError,
                             QStringLiteral("Geocoding is not supported by this service provider."), this);
}

/*!
    \overload

    Starts geocoding the free-form \a address within \a bounds, returning at most \a limit locations
    (-1 for no limit) after skipping \a offset, and returns the reply.
*/
QGeoCodeReply *QGeoCodingManagerEngine::geocode(const QString &address, int limit, int offset,
                                                const QGeoShape &bounds) {
    Q_UNUSED(address);
    Q_UNUSED(limit);
    Q_UNUSED(offset);
    Q_UNUSED(bounds);
    return new QGeoCodeReply(QGeoCodeReply::UnsupportedOptionError,
                             QStringLiteral("Geocoding is not supported by this service provider."), this);
}

/*!
    Starts finding the address of \a coordinate, preferring results within \a bounds, and returns
    the reply.
*/
QGeoCodeReply *QGeoCodingManagerEngine::reverseGeocode(const QGeoCoordinate &coordinate, const QGeoShape &bounds) {
    Q_UNUSED(coordinate);
    Q_UNUSED(bounds);
    return new QGeoCodeReply(QGeoCodeReply::UnsupportedOptionError,
                             QStringLiteral("Reverse geocoding is not supported by this service provider."), this);
}

/*!
    Sets the locale of the results to \a locale.
*/
void QGeoCodingManagerEngine::setLocale(const QLocale &locale) { d->locale = locale; }

/*!
    Returns the locale of the results.
*/
QLocale QGeoCodingManagerEngine::locale() const { return d->locale; }

/*!
    \fn void QGeoCodingManagerEngine::finished(QGeoCodeReply *reply)

    This signal is emitted when \a reply has finished.
*/

/*!
    \fn void QGeoCodingManagerEngine::errorOccurred(QGeoCodeReply *reply, QGeoCodeReply::Error error, const QString &errorString)

    This signal is emitted when \a reply failed with \a error, described by \a errorString.
*/

// ---------------------------------------------------------------------------------------------------------------
// QGeoCodingManager

/*!
    \class QGeoCodingManager
    \inmodule NtLocation
    \brief The QGeoCodingManager class finds the coordinates of addresses and the addresses of
    coordinates.

    Get one from QGeoServiceProvider::geocodingManager(); the provider owns it.

    \code
    QGeoServiceProvider provider(QStringLiteral("osm"),
                                 {{QStringLiteral("osm.useragent"), QStringLiteral("MyApp/1.0")}});
    QGeoCodingManager *geocoder = provider.geocodingManager();
    QGeoCodeReply *reply = geocoder->reverseGeocode(QGeoCoordinate(-27.4689, 153.0235));
    \endcode

    \differences
    None.
    \enddifferences

    \sa QGeoServiceProvider, QGeoCodeReply
*/

QGeoCodingManager::QGeoCodingManager(QGeoCodingManagerEngine *engine, QObject *parent)
    : QObject(parent), m_engine(engine) {
    m_engine->setParent(this);
    connect(m_engine, &QGeoCodingManagerEngine::finished, this, &QGeoCodingManager::finished);
    connect(m_engine, &QGeoCodingManagerEngine::errorOccurred, this, &QGeoCodingManager::errorOccurred);
}

/*!
    Destroys the manager and its engine.
*/
QGeoCodingManager::~QGeoCodingManager() = default;

/*!
    Returns the name of the provider.
*/
QString QGeoCodingManager::managerName() const { return m_engine->managerName(); }

/*!
    Returns the version of the provider.
*/
int QGeoCodingManager::managerVersion() const { return m_engine->managerVersion(); }

/*!
    Starts finding the locations of \a address, preferring results within \a bounds, and returns the
    reply, which the caller deletes.
*/
QGeoCodeReply *QGeoCodingManager::geocode(const QGeoAddress &address, const QGeoShape &bounds) {
    return m_engine->geocode(address, bounds);
}

/*!
    \overload

    Starts finding the locations that match \a searchString, such as "Queen Street, Brisbane",
    preferring results within \a bounds, returning at most \a limit (-1 for no limit) after skipping
    \a offset.
*/
QGeoCodeReply *QGeoCodingManager::geocode(const QString &searchString, int limit, int offset, const QGeoShape &bounds) {
    return m_engine->geocode(searchString, limit, offset, bounds);
}

/*!
    Starts finding the address of \a coordinate, preferring results within \a bounds, and returns the
    reply, which the caller deletes.
*/
QGeoCodeReply *QGeoCodingManager::reverseGeocode(const QGeoCoordinate &coordinate, const QGeoShape &bounds) {
    return m_engine->reverseGeocode(coordinate, bounds);
}

/*!
    Sets the language of the results to that of \a locale.
*/
void QGeoCodingManager::setLocale(const QLocale &locale) { m_engine->setLocale(locale); }

/*!
    Returns the locale of the results.
*/
QLocale QGeoCodingManager::locale() const { return m_engine->locale(); }

/*!
    \fn void QGeoCodingManager::finished(QGeoCodeReply *reply)

    This signal is emitted when \a reply has finished, together with QGeoCodeReply::finished().
*/

/*!
    \fn void QGeoCodingManager::errorOccurred(QGeoCodeReply *reply, QGeoCodeReply::Error error, const QString &errorString)

    This signal is emitted when \a reply failed with \a error, described by \a errorString.
*/

// ---------------------------------------------------------------------------------------------------------------
// QGeoRoutingManagerEngine

struct QGeoRoutingManagerEngine::Data {
    QString name;
    int version = -1;
    QLocale locale;
    QLocale::MeasurementSystem measurement = QLocale::MetricSystem;
    QVariantMap parameters;
    QGeoRouteRequest::TravelModes travelModes;
    QGeoRouteRequest::FeatureTypes featureTypes;
    QGeoRouteRequest::FeatureWeights featureWeights;
    QGeoRouteRequest::RouteOptimizations optimizations;
    QGeoRouteRequest::SegmentDetails segmentDetails;
    QGeoRouteRequest::ManeuverDetails maneuverDetails;
};

/*!
    \class QGeoRoutingManagerEngine
    \inmodule NtLocation
    \brief The QGeoRoutingManagerEngine class is the base of the routing engines of service
    providers.

    A provider implements calculateRoute(), and updateRoute() if it can, declares what it supports
    with the protected setters, and emits finished() or errorOccurred() for its replies.

    \differences
    Engines are created by factories registered with
    QGeoServiceProvider::registerServiceProvider(), not by plugins.
    \enddifferences

    \sa QGeoServiceProviderFactory
*/

/*!
    Constructs an engine with the provider's \a parameters and the given \a parent.
*/
QGeoRoutingManagerEngine::QGeoRoutingManagerEngine(const QVariantMap &parameters, QObject *parent)
    : QObject(parent), d(std::make_unique<Data>()) {
    d->parameters = parameters;
    d->measurement = d->locale.measurementSystem();
}

/*!
    Destroys the engine.
*/
QGeoRoutingManagerEngine::~QGeoRoutingManagerEngine() = default;

/*!
    Returns the name of the provider of the engine.
*/
QString QGeoRoutingManagerEngine::managerName() const { return d->name; }

/*!
    Returns the version of the provider of the engine.
*/
int QGeoRoutingManagerEngine::managerVersion() const { return d->version; }

void QGeoRoutingManagerEngine::setManagerName(const QString &managerName) { d->name = managerName; }

void QGeoRoutingManagerEngine::setManagerVersion(int managerVersion) { d->version = managerVersion; }

/*!
    \fn QGeoRouteReply *QGeoRoutingManagerEngine::calculateRoute(const QGeoRouteRequest &request)

    Starts calculating routes for \a request and returns the reply.
*/

/*!
    Starts updating \a route from the current \a position and returns the reply. The default returns
    a reply that has finished with QGeoRouteReply::UnsupportedOptionError.
*/
QGeoRouteReply *QGeoRoutingManagerEngine::updateRoute(const QGeoRoute &route, const QGeoCoordinate &position) {
    Q_UNUSED(route);
    Q_UNUSED(position);
    return new QGeoRouteReply(QGeoRouteReply::UnsupportedOptionError,
                              QStringLiteral("Route updates are not supported by this service provider."), this);
}

/*!
    Returns the travel modes that the engine supports.
*/
QGeoRouteRequest::TravelModes QGeoRoutingManagerEngine::supportedTravelModes() const { return d->travelModes; }

/*!
    Returns the feature types that the engine can weight.
*/
QGeoRouteRequest::FeatureTypes QGeoRoutingManagerEngine::supportedFeatureTypes() const { return d->featureTypes; }

/*!
    Returns the feature weights that the engine supports.
*/
QGeoRouteRequest::FeatureWeights QGeoRoutingManagerEngine::supportedFeatureWeights() const { return d->featureWeights; }

/*!
    Returns the optimizations that the engine supports.
*/
QGeoRouteRequest::RouteOptimizations QGeoRoutingManagerEngine::supportedRouteOptimizations() const {
    return d->optimizations;
}

/*!
    Returns the segment details that the engine supports.
*/
QGeoRouteRequest::SegmentDetails QGeoRoutingManagerEngine::supportedSegmentDetails() const { return d->segmentDetails; }

/*!
    Returns the maneuver details that the engine supports.
*/
QGeoRouteRequest::ManeuverDetails QGeoRoutingManagerEngine::supportedManeuverDetails() const {
    return d->maneuverDetails;
}

/*!
    Sets the language of instructions to that of \a locale.
*/
void QGeoRoutingManagerEngine::setLocale(const QLocale &locale) { d->locale = locale; }

/*!
    Returns the locale of instructions.
*/
QLocale QGeoRoutingManagerEngine::locale() const { return d->locale; }

/*!
    Sets the units of distances in instructions to those of \a system.
*/
void QGeoRoutingManagerEngine::setMeasurementSystem(QLocale::MeasurementSystem system) { d->measurement = system; }

/*!
    Returns the units of distances in instructions.
*/
QLocale::MeasurementSystem QGeoRoutingManagerEngine::measurementSystem() const { return d->measurement; }

/*!
    Declares the travel modes that the engine supports as \a travelModes.
*/
void QGeoRoutingManagerEngine::setSupportedTravelModes(QGeoRouteRequest::TravelModes travelModes) {
    d->travelModes = travelModes;
}

/*!
    Declares the feature types that the engine can weight as \a featureTypes.
*/
void QGeoRoutingManagerEngine::setSupportedFeatureTypes(QGeoRouteRequest::FeatureTypes featureTypes) {
    d->featureTypes = featureTypes;
}

/*!
    Declares the feature weights that the engine supports as \a featureWeights.
*/
void QGeoRoutingManagerEngine::setSupportedFeatureWeights(QGeoRouteRequest::FeatureWeights featureWeights) {
    d->featureWeights = featureWeights;
}

/*!
    Declares the optimizations that the engine supports as \a optimizations.
*/
void QGeoRoutingManagerEngine::setSupportedRouteOptimizations(QGeoRouteRequest::RouteOptimizations optimizations) {
    d->optimizations = optimizations;
}

/*!
    Declares the segment details that the engine supports as \a segmentDetails.
*/
void QGeoRoutingManagerEngine::setSupportedSegmentDetails(QGeoRouteRequest::SegmentDetails segmentDetails) {
    d->segmentDetails = segmentDetails;
}

/*!
    Declares the maneuver details that the engine supports as \a maneuverDetails.
*/
void QGeoRoutingManagerEngine::setSupportedManeuverDetails(QGeoRouteRequest::ManeuverDetails maneuverDetails) {
    d->maneuverDetails = maneuverDetails;
}

/*!
    \fn void QGeoRoutingManagerEngine::finished(QGeoRouteReply *reply)

    This signal is emitted when \a reply has finished.
*/

/*!
    \fn void QGeoRoutingManagerEngine::errorOccurred(QGeoRouteReply *reply, QGeoRouteReply::Error error, const QString &errorString)

    This signal is emitted when \a reply failed with \a error, described by \a errorString.
*/

// ---------------------------------------------------------------------------------------------------------------
// QGeoRoutingManager

/*!
    \class QGeoRoutingManager
    \inmodule NtLocation
    \brief The QGeoRoutingManager class calculates routes between waypoints.

    Get one from QGeoServiceProvider::routingManager(); the provider owns it.

    \code
    QGeoRoutingManager *router = provider.routingManager();
    QGeoRouteReply *reply = router->calculateRoute(
        QGeoRouteRequest(QGeoCoordinate(-27.4698, 153.0251), QGeoCoordinate(-27.5598, 153.0814)));
    \endcode

    \differences
    None.
    \enddifferences

    \sa QGeoServiceProvider, QGeoRouteRequest, QGeoRouteReply
*/

QGeoRoutingManager::QGeoRoutingManager(QGeoRoutingManagerEngine *engine, QObject *parent)
    : QObject(parent), m_engine(engine) {
    m_engine->setParent(this);
    connect(m_engine, &QGeoRoutingManagerEngine::finished, this, &QGeoRoutingManager::finished);
    connect(m_engine, &QGeoRoutingManagerEngine::errorOccurred, this, &QGeoRoutingManager::errorOccurred);
}

/*!
    Destroys the manager and its engine.
*/
QGeoRoutingManager::~QGeoRoutingManager() = default;

/*!
    Returns the name of the provider.
*/
QString QGeoRoutingManager::managerName() const { return m_engine->managerName(); }

/*!
    Returns the version of the provider.
*/
int QGeoRoutingManager::managerVersion() const { return m_engine->managerVersion(); }

/*!
    Starts calculating routes for \a request and returns the reply, which the caller deletes.
*/
QGeoRouteReply *QGeoRoutingManager::calculateRoute(const QGeoRouteRequest &request) {
    return m_engine->calculateRoute(request);
}

/*!
    Starts updating \a route from the current \a position and returns the reply.
*/
QGeoRouteReply *QGeoRoutingManager::updateRoute(const QGeoRoute &route, const QGeoCoordinate &position) {
    return m_engine->updateRoute(route, position);
}

/*!
    Returns the travel modes that the provider supports.
*/
QGeoRouteRequest::TravelModes QGeoRoutingManager::supportedTravelModes() const {
    return m_engine->supportedTravelModes();
}

/*!
    Returns the feature types that the provider can weight.
*/
QGeoRouteRequest::FeatureTypes QGeoRoutingManager::supportedFeatureTypes() const {
    return m_engine->supportedFeatureTypes();
}

/*!
    Returns the feature weights that the provider supports.
*/
QGeoRouteRequest::FeatureWeights QGeoRoutingManager::supportedFeatureWeights() const {
    return m_engine->supportedFeatureWeights();
}

/*!
    Returns the optimizations that the provider supports.
*/
QGeoRouteRequest::RouteOptimizations QGeoRoutingManager::supportedRouteOptimizations() const {
    return m_engine->supportedRouteOptimizations();
}

/*!
    Returns the segment details that the provider supports.
*/
QGeoRouteRequest::SegmentDetails QGeoRoutingManager::supportedSegmentDetails() const {
    return m_engine->supportedSegmentDetails();
}

/*!
    Returns the maneuver details that the provider supports.
*/
QGeoRouteRequest::ManeuverDetails QGeoRoutingManager::supportedManeuverDetails() const {
    return m_engine->supportedManeuverDetails();
}

/*!
    Sets the language of instructions to that of \a locale.
*/
void QGeoRoutingManager::setLocale(const QLocale &locale) { m_engine->setLocale(locale); }

/*!
    Returns the locale of instructions.
*/
QLocale QGeoRoutingManager::locale() const { return m_engine->locale(); }

/*!
    Sets the units of distances in instructions to those of \a system.
*/
void QGeoRoutingManager::setMeasurementSystem(QLocale::MeasurementSystem system) {
    m_engine->setMeasurementSystem(system);
}

/*!
    Returns the units of distances in instructions.
*/
QLocale::MeasurementSystem QGeoRoutingManager::measurementSystem() const { return m_engine->measurementSystem(); }

/*!
    \fn void QGeoRoutingManager::finished(QGeoRouteReply *reply)

    This signal is emitted when \a reply has finished, together with QGeoRouteReply::finished().
*/

/*!
    \fn void QGeoRoutingManager::errorOccurred(QGeoRouteReply *reply, QGeoRouteReply::Error error, const QString &errorString)

    This signal is emitted when \a reply failed with \a error, described by \a errorString.
*/

#include "moc_qgeocodingmanager.cpp"        // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qgeocodingmanagerengine.cpp"  // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qgeoroutingmanager.cpp"       // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qgeoroutingmanagerengine.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
