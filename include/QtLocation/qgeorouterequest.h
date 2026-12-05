// MIT License - see LICENSE
#pragma once

#include <QtCore/qdatetime.h>
#include <QtCore/qflags.h>
#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtPositioning/qgeocoordinate.h>
#include <QtPositioning/qgeorectangle.h>

#include <memory>

class QGeoRouteRequest {
public:
    enum TravelMode {
        CarTravel = 0x0001,
        PedestrianTravel = 0x0002,
        BicycleTravel = 0x0004,
        PublicTransitTravel = 0x0008,
        TruckTravel = 0x0010
    };
    Q_DECLARE_FLAGS(TravelModes, TravelMode)

    enum FeatureType {
        NoFeature = 0x00000000,
        TollFeature = 0x00000001,
        HighwayFeature = 0x00000002,
        PublicTransitFeature = 0x00000004,
        FerryFeature = 0x00000008,
        TunnelFeature = 0x00000010,
        DirtRoadFeature = 0x00000020,
        ParksFeature = 0x00000040,
        MotorPoolLaneFeature = 0x00000080,
        TrafficFeature = 0x00000100
    };
    Q_DECLARE_FLAGS(FeatureTypes, FeatureType)

    enum FeatureWeight {
        NeutralFeatureWeight = 0x00000000,
        PreferFeatureWeight = 0x00000001,
        RequireFeatureWeight = 0x00000002,
        AvoidFeatureWeight = 0x00000004,
        DisallowFeatureWeight = 0x00000008
    };
    Q_DECLARE_FLAGS(FeatureWeights, FeatureWeight)

    enum RouteOptimization {
        ShortestRoute = 0x0001,
        FastestRoute = 0x0002,
        MostEconomicRoute = 0x0004,
        MostScenicRoute = 0x0008
    };
    Q_DECLARE_FLAGS(RouteOptimizations, RouteOptimization)

    enum SegmentDetail { NoSegmentData = 0x0000, BasicSegmentData = 0x0001 };
    Q_DECLARE_FLAGS(SegmentDetails, SegmentDetail)

    enum ManeuverDetail { NoManeuvers = 0x0000, BasicManeuvers = 0x0001 };
    Q_DECLARE_FLAGS(ManeuverDetails, ManeuverDetail)

    explicit QGeoRouteRequest(const QList<QGeoCoordinate> &waypoints = QList<QGeoCoordinate>());
    QGeoRouteRequest(const QGeoCoordinate &origin, const QGeoCoordinate &destination);
    QGeoRouteRequest(const QGeoRouteRequest &other) noexcept;
    QGeoRouteRequest(QGeoRouteRequest &&other) noexcept;
    ~QGeoRouteRequest();
    QGeoRouteRequest &operator=(const QGeoRouteRequest &other);
    QGeoRouteRequest &operator=(QGeoRouteRequest &&other) noexcept;
    void swap(QGeoRouteRequest &other) noexcept { d.swap(other.d); }

    /*! Returns \c true if \a lhs and \a rhs ask for the same route. */
    friend bool operator==(const QGeoRouteRequest &lhs, const QGeoRouteRequest &rhs) { return lhs.equals(rhs); }
    /*! Returns \c true if \a lhs and \a rhs differ. */
    friend bool operator!=(const QGeoRouteRequest &lhs, const QGeoRouteRequest &rhs) { return !lhs.equals(rhs); }

    void setWaypoints(const QList<QGeoCoordinate> &waypoints);
    QList<QGeoCoordinate> waypoints() const;
    void setExcludeAreas(const QList<QGeoRectangle> &areas);
    QList<QGeoRectangle> excludeAreas() const;
    void setNumberAlternativeRoutes(int alternatives);
    int numberAlternativeRoutes() const;
    void setTravelModes(TravelModes travelModes);
    TravelModes travelModes() const;
    void setFeatureWeight(FeatureType featureType, FeatureWeight featureWeight);
    FeatureWeight featureWeight(FeatureType featureType) const;
    QList<FeatureType> featureTypes() const;
    void setRouteOptimization(RouteOptimizations optimization);
    RouteOptimizations routeOptimization() const;
    void setSegmentDetail(SegmentDetail segmentDetail);
    SegmentDetail segmentDetail() const;
    void setManeuverDetail(ManeuverDetail maneuverDetail);
    ManeuverDetail maneuverDetail() const;
    void setDepartureTime(const QDateTime &departureTime);
    QDateTime departureTime() const;

private:
    bool equals(const QGeoRouteRequest &other) const;
    struct Data;
    std::shared_ptr<Data> d;
    Data &detach();
};

Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoRouteRequest::TravelModes)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoRouteRequest::FeatureTypes)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoRouteRequest::FeatureWeights)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoRouteRequest::RouteOptimizations)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoRouteRequest::SegmentDetails)
Q_DECLARE_OPERATORS_FOR_FLAGS(QGeoRouteRequest::ManeuverDetails)
Q_DECLARE_METATYPE(QGeoRouteRequest)
