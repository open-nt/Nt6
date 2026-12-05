// MIT License - see LICENSE
#pragma once

#include <QtCore/qstring.h>
#include <QtCore/qvariant.h>
#include <QtLocation/qgeoserviceprovider.h>

class QGeoCodingManagerEngine;
class QGeoRoutingManagerEngine;

class QGeoServiceProviderFactory {
public:
    virtual ~QGeoServiceProviderFactory();

    virtual QGeoCodingManagerEngine *createGeocodingManagerEngine(const QVariantMap &parameters,
                                                                  QGeoServiceProvider::Error *error,
                                                                  QString *errorString) const;
    virtual QGeoRoutingManagerEngine *createRoutingManagerEngine(const QVariantMap &parameters,
                                                                 QGeoServiceProvider::Error *error,
                                                                 QString *errorString) const;
};
