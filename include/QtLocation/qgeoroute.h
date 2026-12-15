// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qmetatype.h>
#include <QtCore/qobjectdefs.h>
#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtLocation/qgeorouterequest.h>
#include <QtLocation/qgeoroutesegment.h>
#include <QtPositioning/qgeocoordinate.h>
#include <QtPositioning/qgeorectangle.h>

#include <memory>

class QGeoRoute {
    Q_GADGET
    Q_PROPERTY(QString routeId READ routeId)
    Q_PROPERTY(QGeoRectangle bounds READ bounds)
    Q_PROPERTY(int travelTime READ travelTime)
    Q_PROPERTY(qreal distance READ distance)
    Q_PROPERTY(QList<QGeoCoordinate> path READ path WRITE setPath)
    Q_PROPERTY(QVariantMap extendedAttributes READ extendedAttributes)
    Q_PROPERTY(int legIndex READ legIndex)

public:
    QGeoRoute();
    QGeoRoute(const QGeoRoute &other) noexcept;
    QGeoRoute(QGeoRoute &&other) noexcept;
    ~QGeoRoute();
    QGeoRoute &operator=(const QGeoRoute &other);
    QGeoRoute &operator=(QGeoRoute &&other) noexcept;
    void swap(QGeoRoute &other) noexcept { d.swap(other.d); }

    /*! Returns \c true if \a lhs and \a rhs describe the same route. */
    friend bool operator==(const QGeoRoute &lhs, const QGeoRoute &rhs) { return lhs.equals(rhs); }
    /*! Returns \c true if \a lhs and \a rhs differ. */
    friend bool operator!=(const QGeoRoute &lhs, const QGeoRoute &rhs) { return !lhs.equals(rhs); }

    void setRouteId(const QString &id);
    QString routeId() const;
    void setRequest(const QGeoRouteRequest &request);
    QGeoRouteRequest request() const;
    void setBounds(const QGeoRectangle &bounds);
    QGeoRectangle bounds() const;
    void setFirstRouteSegment(const QGeoRouteSegment &routeSegment);
    QGeoRouteSegment firstRouteSegment() const;
    qsizetype segmentsCount() const;
    QList<QGeoRouteSegment> segments() const;
    void setTravelTime(int secs);
    int travelTime() const;
    void setDistance(qreal distance);
    qreal distance() const;
    void setTravelMode(QGeoRouteRequest::TravelMode mode);
    QGeoRouteRequest::TravelMode travelMode() const;
    void setPath(const QList<QGeoCoordinate> &path);
    QList<QGeoCoordinate> path() const;
    void setRouteLegs(const QList<QGeoRoute> &legs);
    QList<QGeoRoute> routeLegs() const;
    void setExtendedAttributes(const QVariantMap &extendedAttributes);
    QVariantMap extendedAttributes() const;
    void setLegIndex(int idx);
    int legIndex() const;
    void setOverallRoute(const QGeoRoute &route);
    QGeoRoute overallRoute() const;

    struct Data;

private:
    bool equals(const QGeoRoute &other) const;
    explicit QGeoRoute(std::shared_ptr<Data> data);
    std::shared_ptr<Data> d;
};

Q_DECLARE_METATYPE(QGeoRoute)
