// MIT License - see LICENSE
#pragma once

#include <QtCore/qflags.h>
#include <QtCore/qlocale.h>
#include <QtCore/qobject.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>

#include <memory>

class QGeoCodingManager;
class QGeoCodingManagerEngine;
class QGeoRoutingManager;
class QGeoRoutingManagerEngine;
class QGeoServiceProviderFactory;
class QPlaceManager;

class QGeoServiceProvider : public QObject {
    Q_OBJECT

public:
    enum Error {
        NoError,
        NotSupportedError,
        UnknownParameterError,
        MissingRequiredParameterError,
        ConnectionError,
        LoaderError
    };
    Q_ENUM(Error)

    enum RoutingFeature {
        NoRoutingFeatures = 0,
        OnlineRoutingFeature = (1 << 0),
        OfflineRoutingFeature = (1 << 1),
        LocalizedRoutingFeature = (1 << 2),
        RouteUpdatesFeature = (1 << 3),
        AlternativeRoutesFeature = (1 << 4),
        ExcludeAreasRoutingFeature = (1 << 5),
        AnyRoutingFeatures = ~(0)
    };
    Q_ENUM(RoutingFeature)
    Q_DECLARE_FLAGS(RoutingFeatures, RoutingFeature)

    enum GeocodingFeature {
        NoGeocodingFeatures = 0,
        OnlineGeocodingFeature = (1 << 0),
        OfflineGeocodingFeature = (1 << 1),
        ReverseGeocodingFeature = (1 << 2),
        LocalizedGeocodingFeature = (1 << 3),
        AnyGeocodingFeatures = ~(0)
    };
    Q_ENUM(GeocodingFeature)
    Q_DECLARE_FLAGS(GeocodingFeatures, GeocodingFeature)

    enum MappingFeature {
        NoMappingFeatures = 0,
        OnlineMappingFeature = (1 << 0),
        OfflineMappingFeature = (1 << 1),
        LocalizedMappingFeature = (1 << 2),
        AnyMappingFeatures = ~(0)
    };
    Q_ENUM(MappingFeature)
    Q_DECLARE_FLAGS(MappingFeatures, MappingFeature)

    enum PlacesFeature {
        NoPlacesFeatures = 0,
        OnlinePlacesFeature = (1 << 0),
        OfflinePlacesFeature = (1 << 1),
        SavePlaceFeature = (1 << 2),
        RemovePlaceFeature = (1 << 3),
        SaveCategoryFeature = (1 << 4),
        RemoveCategoryFeature = (1 << 5),
        PlaceRecommendationsFeature = (1 << 6),
        SearchSuggestionsFeature = (1 << 7),
        LocalizedPlacesFeature = (1 << 8),
        NotificationsFeature = (1 << 9),
        PlaceMatchingFeature = (1 << 10),
        AnyPlacesFeatures = ~(0)
    };
    Q_ENUM(PlacesFeature)
    Q_DECLARE_FLAGS(PlacesFeatures, PlacesFeature)

    enum NavigationFeature {
        NoNavigationFeatures = 0,
        OnlineNavigationFeature = (1 << 0),
        OfflineNavigationFeature = (1 << 1),
        AnyNavigationFeatures = ~(0)
    };
    Q_ENUM(NavigationFeature)
    Q_DECLARE_FLAGS(NavigationFeatures, NavigationFeature)

    explicit QGeoServiceProvider(const QString &providerName, const QVariantMap &parameters = QVariantMap(),
                                 bool allowExperimental = false);
    ~QGeoServiceProvider() override;

    static QStringList availableServiceProviders();
    static void registerServiceProvider(const QString &providerName,
                                        std::shared_ptr<QGeoServiceProviderFactory> factory,
                                        GeocodingFeatures geocodingFeatures, RoutingFeatures routingFeatures);

    RoutingFeatures routingFeatures() const;
    GeocodingFeatures geocodingFeatures() const;
    MappingFeatures mappingFeatures() const;
    PlacesFeatures placesFeatures() const;
    NavigationFeatures navigationFeatures() const;

    QGeoCodingManager *geocodingManager() const;
    QGeoRoutingManager *routingManager() const;
    QPlaceManager *placeManager() const;

    Error error() const;
    QString errorString() const;
    Error mappingError() const;
    QString mappingErrorString() const;
    Error geocodingError() const;
    QString geocodingErrorString() const;
    Error routingError() const;
    QString routingErrorString() const;
    Error placesError() const;
    QString placesErrorString() const;
    Error navigationError() const;
    QString navigationErrorString() const;

    void setParameters(const QVariantMap &parameters);
    void setLocale(const QLocale &locale);
    void setAllowExperimental(bool allow);

private:
    struct Data;
    std::unique_ptr<Data> d;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoServiceProvider::RoutingFeatures)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoServiceProvider::GeocodingFeatures)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoServiceProvider::MappingFeatures)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoServiceProvider::PlacesFeatures)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoServiceProvider::NavigationFeatures)
