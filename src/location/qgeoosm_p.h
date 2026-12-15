// MIT License - see LICENSE
//
// The built-in "osm" geoservices provider of Nt Location: geocoding with Nominatim and routing with OSRM (version 5
// of its HTTP API), over Nt Network. Not part of the public API.
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>
#include <QtLocation/qgeoserviceproviderfactory.h>
#include <QtPositioning/qgeocoordinate.h>

namespace QtLocationPrivate {

class OsmFactory : public QGeoServiceProviderFactory {
public:
    QGeoCodingManagerEngine *createGeocodingManagerEngine(const QVariantMap &parameters,
                                                          QGeoServiceProvider::Error *error,
                                                          QString *errorString) const override;
    QGeoRoutingManagerEngine *createRoutingManagerEngine(const QVariantMap &parameters,
                                                         QGeoServiceProvider::Error *error,
                                                         QString *errorString) const override;
};

// Decodes an encoded polyline (the format of Google and OSRM) with `precision` decimal digits (5 or 6).
QList<QGeoCoordinate> decodePolyline(const QByteArray &encoded, int precision);

} // namespace QtLocationPrivate
