// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtLocation/qgeomaneuver.h>
#include <QtPositioning/qgeocoordinate.h>

#include <memory>

class QGeoRouteSegment {
    Q_GADGET
    Q_PROPERTY(int travelTime READ travelTime)
    Q_PROPERTY(qreal distance READ distance)
    Q_PROPERTY(QList<QGeoCoordinate> path READ path)
    Q_PROPERTY(QGeoManeuver maneuver READ maneuver)

public:
    QGeoRouteSegment();
    QGeoRouteSegment(const QGeoRouteSegment &other) noexcept;
    QGeoRouteSegment(QGeoRouteSegment &&other) noexcept;
    ~QGeoRouteSegment();
    QGeoRouteSegment &operator=(const QGeoRouteSegment &other);
    QGeoRouteSegment &operator=(QGeoRouteSegment &&other) noexcept;
    void swap(QGeoRouteSegment &other) noexcept { d.swap(other.d); }

    /*! Returns \c true if \a lhs and \a rhs have the same time, distance, path and maneuver. */
    friend bool operator==(const QGeoRouteSegment &lhs, const QGeoRouteSegment &rhs) { return lhs.equals(rhs); }
    /*! Returns \c true if \a lhs and \a rhs differ. */
    friend bool operator!=(const QGeoRouteSegment &lhs, const QGeoRouteSegment &rhs) { return !lhs.equals(rhs); }

    bool isValid() const;
    bool isLegLastSegment() const;
    void setLegLastSegment(bool lastSegment);
    void setNextRouteSegment(const QGeoRouteSegment &routeSegment);
    QGeoRouteSegment nextRouteSegment() const;
    void setTravelTime(int secs);
    int travelTime() const;
    void setDistance(qreal distance);
    qreal distance() const;
    void setPath(const QList<QGeoCoordinate> &path);
    QList<QGeoCoordinate> path() const;
    void setManeuver(const QGeoManeuver &maneuver);
    QGeoManeuver maneuver() const;

    struct Data;

private:
    bool equals(const QGeoRouteSegment &other) const;
    explicit QGeoRouteSegment(std::shared_ptr<Data> data);
    std::shared_ptr<Data> d;
};

Q_DECLARE_METATYPE(QGeoRouteSegment)
