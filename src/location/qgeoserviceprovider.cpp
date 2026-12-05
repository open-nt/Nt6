// MIT License - see LICENSE
//
// QGeoServiceProvider and its registry of providers. Qt finds providers through plugins; Nt keeps a table of
// factories, filled with registerServiceProvider(), which has the built-in "osm" provider from the start.
#include <QtLocation/qgeoserviceprovider.h>

#include "qgeoosm_p.h"

#include <QtLocation/qgeocodingmanager.h>
#include <QtLocation/qgeocodingmanagerengine.h>
#include <QtLocation/qgeoroutingmanager.h>
#include <QtLocation/qgeoroutingmanagerengine.h>
#include <QtLocation/qgeoserviceproviderfactory.h>

#include <QtCore/qmap.h>

#include <mutex>

namespace {

struct Registered {
    std::shared_ptr<QGeoServiceProviderFactory> factory;
    QGeoServiceProvider::GeocodingFeatures geocoding;
    QGeoServiceProvider::RoutingFeatures routing;
    QGeoServiceProvider::MappingFeatures mapping;
};

std::mutex &registryMutex() {
    static std::mutex m;
    return m;
}

QMap<QString, Registered> &registry() {
    static QMap<QString, Registered> map = [] {
        QMap<QString, Registered> m;
        Registered osm;
        osm.factory = std::make_shared<QtLocationPrivate::OsmFactory>();
        osm.geocoding = QGeoServiceProvider::OnlineGeocodingFeature | QGeoServiceProvider::ReverseGeocodingFeature |
                        QGeoServiceProvider::LocalizedGeocodingFeature;
        osm.routing = QGeoServiceProvider::OnlineRoutingFeature | QGeoServiceProvider::AlternativeRoutesFeature;
        // The map widget of Nt Location Widgets draws OpenStreetMap tiles.
        osm.mapping = QGeoServiceProvider::OnlineMappingFeature | QGeoServiceProvider::OfflineMappingFeature;
        m.insert(QStringLiteral("osm"), osm);
        return m;
    }();
    return map;
}

QString unsupported(const QString &provider, const char *what) {
    return QStringLiteral("The geoservices provider %1 does not support %2.").arg(provider, QLatin1String(what));
}

} // namespace

struct QGeoServiceProvider::Data {
    QString name;
    QVariantMap parameters;
    QLocale locale;
    bool allowExperimental = false;
    bool found = false;
    Registered entry;
    mutable QGeoCodingManager *geocoding = nullptr;
    mutable QGeoRoutingManager *routing = nullptr;
    mutable Error geocodingError = NoError;
    mutable QString geocodingErrorString;
    mutable Error routingError = NoError;
    mutable QString routingErrorString;
    Error error = NoError;
    QString errorString;
};

/*!
    \module NtLocation
    \title Nt Location C++ Classes
    \brief Geocoding, reverse geocoding and routing through service providers such as OpenStreetMap.
    \cmaketarget Nt::Location

    Nt Location is the C++ part of Qt Location: QGeoServiceProvider gives a QGeoCodingManager,
    which turns addresses into coordinates and back, and a QGeoRoutingManager, which calculates
    QGeoRoute objects with their segments and maneuvers. The built-in \c osm provider uses
    Nominatim and OSRM, on the public servers or your own. It depends on Nt Positioning and
    Nt Network. Maps are drawn by QGeoMapWidget of Nt Location Widgets. See \l{Using Nt Location}.
*/

/*!
    \class QGeoServiceProvider
    \inmodule NtLocation
    \brief The QGeoServiceProvider class gives access to the geocoding and routing services of a
    provider, such as OpenStreetMap.

    Create a provider by name, with the parameters it takes, and ask it for its managers:

    \code
    QGeoServiceProvider provider(QStringLiteral("osm"), {
        {QStringLiteral("osm.useragent"), QStringLiteral("AstuteMission/2.1")},
        {QStringLiteral("osm.geocoding.host"), QStringLiteral("https://nominatim.example.mil")},
        {QStringLiteral("osm.routing.host"), QStringLiteral("https://osrm.example.mil/route/v1/driving/")},
    });
    if (provider.error() != QGeoServiceProvider::NoError)
        qWarning() << provider.errorString();
    QGeoCodingManager *geocoder = provider.geocodingManager();
    QGeoRoutingManager *router = provider.routingManager();
    \endcode

    The managers are created when they are first asked for and belong to the provider.

    \section1 The osm Provider

    Nt has one provider built in, \c osm: geocoding with Nominatim and routing with OSRM, the
    servers of OpenStreetMap, or servers of your own. It reads these parameters:

    \table
    \header \li Parameter \li Meaning
    \row \li \c osm.useragent \li The User-Agent of requests. The public servers require one that
         names your application.
    \row \li \c osm.geocoding.host \li The Nominatim server, by default
         \c https://nominatim.openstreetmap.org.
    \row \li \c osm.geocoding.include_extended_data \li Whether locations carry the raw answer of
         Nominatim in their extended attributes.
    \row \li \c osm.routing.host \li The OSRM route service, by default
         \c https://router.project-osrm.org/route/v1/driving/. A path ending in \c /driving/ is
         changed to \c /foot/ or \c /bike/ for those travel modes.
    \endtable

    The public servers of OpenStreetMap have usage policies; heavy or offline use needs servers of
    your own.

    \differences
    Providers are not plugins. \c osm is built in, and libraries add others with
    registerServiceProvider(). There is no place manager: placeManager() returns \c nullptr with
    NotSupportedError. Maps are drawn by QGeoMapWidget of Nt Location Widgets, as Qt Location
    draws them only in QML.
    \enddifferences

    \sa QGeoCodingManager, QGeoRoutingManager
*/

/*!
    \enum QGeoServiceProvider::Error

    This enum describes errors of a provider.

    \value NoError No error.
    \value NotSupportedError The provider does not support the service.
    \value UnknownParameterError A parameter is not known.
    \value MissingRequiredParameterError A required parameter is missing.
    \value ConnectionError The provider could not connect to its service.
    \value LoaderError The provider could not be loaded. Providers of Nt are compiled in, so this is not reported.
*/

/*!
    \enum QGeoServiceProvider::RoutingFeature

    This enum describes the routing features of a provider. RoutingFeatures is a QFlags of them.

    \value NoRoutingFeatures No routing.
    \value OnlineRoutingFeature Routing through an online service.
    \value OfflineRoutingFeature Routing without a network.
    \value LocalizedRoutingFeature Instructions in the language of a locale.
    \value RouteUpdatesFeature Updating a route from a position.
    \value AlternativeRoutesFeature Alternative routes.
    \value ExcludeAreasRoutingFeature Areas to avoid.
    \value AnyRoutingFeatures Any routing feature.
*/

/*!
    \enum QGeoServiceProvider::GeocodingFeature

    This enum describes the geocoding features of a provider. GeocodingFeatures is a QFlags of them.

    \value NoGeocodingFeatures No geocoding.
    \value OnlineGeocodingFeature Geocoding through an online service.
    \value OfflineGeocodingFeature Geocoding without a network.
    \value ReverseGeocodingFeature Addresses of coordinates.
    \value LocalizedGeocodingFeature Results in the language of a locale.
    \value AnyGeocodingFeatures Any geocoding feature.
*/

/*!
    \enum QGeoServiceProvider::MappingFeature

    This enum describes the mapping features of a provider. MappingFeatures is a QFlags of them.

    \value NoMappingFeatures No maps.
    \value OnlineMappingFeature Map tiles from an online service.
    \value OfflineMappingFeature Map tiles without a network.
    \value LocalizedMappingFeature Maps in the language of a locale.
    \value AnyMappingFeatures Any mapping feature.
*/

/*!
    \enum QGeoServiceProvider::PlacesFeature

    This enum describes the places features of a provider. PlacesFeatures is a QFlags of them. Nt
    has no place manager, so providers report NoPlacesFeatures.

    \value NoPlacesFeatures No places.
    \value OnlinePlacesFeature Places through an online service.
    \value OfflinePlacesFeature Places without a network.
    \value SavePlaceFeature Saving places.
    \value RemovePlaceFeature Removing places.
    \value SaveCategoryFeature Saving categories.
    \value RemoveCategoryFeature Removing categories.
    \value PlaceRecommendationsFeature Recommendations.
    \value SearchSuggestionsFeature Search suggestions.
    \value LocalizedPlacesFeature Places in the language of a locale.
    \value NotificationsFeature Notifications of changes.
    \value PlaceMatchingFeature Matching places between providers.
    \value AnyPlacesFeatures Any places feature.
*/

/*!
    \enum QGeoServiceProvider::NavigationFeature

    This enum describes the navigation features of a provider. NavigationFeatures is a QFlags of
    them.

    \value NoNavigationFeatures No navigation.
    \value OnlineNavigationFeature Navigation through an online service.
    \value OfflineNavigationFeature Navigation without a network.
    \value AnyNavigationFeatures Any navigation feature.
*/

/*!
    Constructs the provider \a providerName with \a parameters. \a allowExperimental is kept for
    compatibility. If no provider has that name, error() is NotSupportedError.
*/
QGeoServiceProvider::QGeoServiceProvider(const QString &providerName, const QVariantMap &parameters,
                                         bool allowExperimental)
    : d(std::make_unique<Data>()) {
    d->name = providerName;
    d->parameters = parameters;
    d->allowExperimental = allowExperimental;
    std::lock_guard<std::mutex> lock(registryMutex());
    const auto it = registry().constFind(providerName);
    if (it == registry().constEnd()) {
        d->error = NotSupportedError;
        d->errorString = QStringLiteral("The geoservices provider %1 is not supported.").arg(providerName);
        return;
    }
    d->found = true;
    d->entry = it.value();
}

/*!
    Destroys the provider and its managers.
*/
QGeoServiceProvider::~QGeoServiceProvider() {
    delete d->geocoding;
    delete d->routing;
}

/*!
    Returns the names of the providers that can be created.
*/
QStringList QGeoServiceProvider::availableServiceProviders() {
    std::lock_guard<std::mutex> lock(registryMutex());
    return registry().keys();
}

/*!
    Registers \a factory as the provider \a providerName, with the features \a geocodingFeatures and
    \a routingFeatures. A provider of the same name is replaced. This is how a library or an
    application adds a provider of its own; Qt uses plugins instead.

    \code
    class OfflineRouterFactory : public QGeoServiceProviderFactory {
    public:
        QGeoRoutingManagerEngine *createRoutingManagerEngine(const QVariantMap &parameters,
                                                             QGeoServiceProvider::Error *error,
                                                             QString *errorString) const override {
            return new OfflineRoutingEngine(parameters);
        }
    };
    QGeoServiceProvider::registerServiceProvider(QStringLiteral("offline"),
        std::make_shared<OfflineRouterFactory>(), QGeoServiceProvider::NoGeocodingFeatures,
        QGeoServiceProvider::OfflineRoutingFeature);
    \endcode
*/
void QGeoServiceProvider::registerServiceProvider(const QString &providerName,
                                                  std::shared_ptr<QGeoServiceProviderFactory> factory,
                                                  GeocodingFeatures geocodingFeatures,
                                                  RoutingFeatures routingFeatures) {
    std::lock_guard<std::mutex> lock(registryMutex());
    if (!factory) {
        registry().remove(providerName);
        return;
    }
    Registered entry;
    entry.factory = std::move(factory);
    entry.geocoding = geocodingFeatures;
    entry.routing = routingFeatures;
    registry().insert(providerName, entry);
}

/*!
    Returns the routing features of the provider.
*/
QGeoServiceProvider::RoutingFeatures QGeoServiceProvider::routingFeatures() const { return d->entry.routing; }

/*!
    Returns the geocoding features of the provider.
*/
QGeoServiceProvider::GeocodingFeatures QGeoServiceProvider::geocodingFeatures() const { return d->entry.geocoding; }

/*!
    Returns the mapping features of the provider: those of the map widget for \c osm.
*/
QGeoServiceProvider::MappingFeatures QGeoServiceProvider::mappingFeatures() const { return d->entry.mapping; }

/*!
    Returns the places features of the provider: always NoPlacesFeatures.
*/
QGeoServiceProvider::PlacesFeatures QGeoServiceProvider::placesFeatures() const { return NoPlacesFeatures; }

/*!
    Returns the navigation features of the provider: always NoNavigationFeatures.
*/
QGeoServiceProvider::NavigationFeatures QGeoServiceProvider::navigationFeatures() const { return NoNavigationFeatures; }

/*!
    Returns the geocoding manager of the provider, creating it the first time, or \c nullptr if the
    provider has none; geocodingError() then says why.
*/
QGeoCodingManager *QGeoServiceProvider::geocodingManager() const {
    if (d->geocoding || !d->found)
        return d->geocoding;
    Error error = NoError;
    QString errorString;
    QGeoCodingManagerEngine *engine =
        d->entry.factory->createGeocodingManagerEngine(d->parameters, &error, &errorString);
    if (!engine) {
        d->geocodingError = error == NoError ? NotSupportedError : error;
        d->geocodingErrorString = errorString.isEmpty() ? unsupported(d->name, "geocoding") : errorString;
        return nullptr;
    }
    engine->setManagerName(d->name);
    engine->setManagerVersion(100);
    engine->setLocale(d->locale);
    d->geocoding = new QGeoCodingManager(engine);
    return d->geocoding;
}

/*!
    Returns the routing manager of the provider, creating it the first time, or \c nullptr if the
    provider has none; routingError() then says why.
*/
QGeoRoutingManager *QGeoServiceProvider::routingManager() const {
    if (d->routing || !d->found)
        return d->routing;
    Error error = NoError;
    QString errorString;
    QGeoRoutingManagerEngine *engine =
        d->entry.factory->createRoutingManagerEngine(d->parameters, &error, &errorString);
    if (!engine) {
        d->routingError = error == NoError ? NotSupportedError : error;
        d->routingErrorString = errorString.isEmpty() ? unsupported(d->name, "routing") : errorString;
        return nullptr;
    }
    engine->setManagerName(d->name);
    engine->setManagerVersion(100);
    engine->setLocale(d->locale);
    d->routing = new QGeoRoutingManager(engine);
    return d->routing;
}

/*!
    Returns \c nullptr: Nt has no place manager.
*/
QPlaceManager *QGeoServiceProvider::placeManager() const { return nullptr; }

/*!
    Returns the error of creating the provider.
*/
QGeoServiceProvider::Error QGeoServiceProvider::error() const { return d->error; }

/*!
    Returns a description of error().
*/
QString QGeoServiceProvider::errorString() const { return d->errorString; }

/*!
    Returns the error of mapping: NotSupportedError, as maps are drawn by QGeoMapWidget.
*/
QGeoServiceProvider::Error QGeoServiceProvider::mappingError() const { return d->found ? NotSupportedError : d->error; }

/*!
    Returns a description of mappingError().
*/
QString QGeoServiceProvider::mappingErrorString() const {
    return d->found ? unsupported(d->name, "a mapping manager") : d->errorString;
}

/*!
    Returns the error of the last attempt to create the geocoding manager.
*/
QGeoServiceProvider::Error QGeoServiceProvider::geocodingError() const {
    return d->found ? d->geocodingError : d->error;
}

/*!
    Returns a description of geocodingError().
*/
QString QGeoServiceProvider::geocodingErrorString() const {
    return d->found ? d->geocodingErrorString : d->errorString;
}

/*!
    Returns the error of the last attempt to create the routing manager.
*/
QGeoServiceProvider::Error QGeoServiceProvider::routingError() const { return d->found ? d->routingError : d->error; }

/*!
    Returns a description of routingError().
*/
QString QGeoServiceProvider::routingErrorString() const { return d->found ? d->routingErrorString : d->errorString; }

/*!
    Returns NotSupportedError: Nt has no place manager.
*/
QGeoServiceProvider::Error QGeoServiceProvider::placesError() const { return d->found ? NotSupportedError : d->error; }

/*!
    Returns a description of placesError().
*/
QString QGeoServiceProvider::placesErrorString() const {
    return d->found ? unsupported(d->name, "places") : d->errorString;
}

/*!
    Returns NotSupportedError: Nt has no navigation manager.
*/
QGeoServiceProvider::Error QGeoServiceProvider::navigationError() const {
    return d->found ? NotSupportedError : d->error;
}

/*!
    Returns a description of navigationError().
*/
QString QGeoServiceProvider::navigationErrorString() const {
    return d->found ? unsupported(d->name, "navigation") : d->errorString;
}

/*!
    Sets the parameters of the provider to \a parameters. Managers that exist are recreated with
    them when they are next asked for.
*/
void QGeoServiceProvider::setParameters(const QVariantMap &parameters) {
    d->parameters = parameters;
    delete d->geocoding;
    d->geocoding = nullptr;
    delete d->routing;
    d->routing = nullptr;
}

/*!
    Sets the locale of the managers to \a locale.
*/
void QGeoServiceProvider::setLocale(const QLocale &locale) {
    d->locale = locale;
    if (d->geocoding)
        d->geocoding->setLocale(locale);
    if (d->routing)
        d->routing->setLocale(locale);
}

/*!
    Sets whether experimental providers may be used to \a allow; kept for compatibility.
*/
void QGeoServiceProvider::setAllowExperimental(bool allow) { d->allowExperimental = allow; }

// ---------------------------------------------------------------------------------------------------------------

/*!
    \class QGeoServiceProviderFactory
    \inmodule NtLocation
    \brief The QGeoServiceProviderFactory class creates the engines of a service provider.

    Implement the functions for the services that the provider has, and register the factory with
    QGeoServiceProvider::registerServiceProvider(). The default implementations return \c nullptr,
    which means the provider does not have the service.

    \differences
    The factory is not a plugin interface, and there is no mapping or place engine to create.
    \enddifferences
*/

/*!
    Destroys the factory.
*/
QGeoServiceProviderFactory::~QGeoServiceProviderFactory() = default;

/*!
    Returns a new geocoding engine for \a parameters, or \c nullptr with \a error and \a errorString
    set.
*/
QGeoCodingManagerEngine *QGeoServiceProviderFactory::createGeocodingManagerEngine(const QVariantMap &parameters,
                                                                                  QGeoServiceProvider::Error *error,
                                                                                  QString *errorString) const {
    Q_UNUSED(parameters);
    if (error)
        *error = QGeoServiceProvider::NotSupportedError;
    if (errorString)
        errorString->clear();
    return nullptr;
}

/*!
    Returns a new routing engine for \a parameters, or \c nullptr with \a error and \a errorString
    set.
*/
QGeoRoutingManagerEngine *QGeoServiceProviderFactory::createRoutingManagerEngine(const QVariantMap &parameters,
                                                                                 QGeoServiceProvider::Error *error,
                                                                                 QString *errorString) const {
    Q_UNUSED(parameters);
    if (error)
        *error = QGeoServiceProvider::NotSupportedError;
    if (errorString)
        errorString->clear();
    return nullptr;
}

#include "moc_qgeoserviceprovider.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
