// MIT License - see LICENSE
#pragma once

#include <QtCore/qlocale.h>
#include <QtCore/qobject.h>
#include <QtLocation/qgeocodereply.h>
#include <QtPositioning/qgeoaddress.h>
#include <QtPositioning/qgeocoordinate.h>
#include <QtPositioning/qgeoshape.h>

class QGeoCodingManagerEngine;

class QGeoCodingManager : public QObject {
    Q_OBJECT

public:
    ~QGeoCodingManager() override;

    QString managerName() const;
    int managerVersion() const;

    QGeoCodeReply *geocode(const QGeoAddress &address, const QGeoShape &bounds = QGeoShape());
    QGeoCodeReply *geocode(const QString &searchString, int limit = -1, int offset = 0,
                           const QGeoShape &bounds = QGeoShape());
    QGeoCodeReply *reverseGeocode(const QGeoCoordinate &coordinate, const QGeoShape &bounds = QGeoShape());

    void setLocale(const QLocale &locale);
    QLocale locale() const;

signals:
    void finished(QGeoCodeReply *reply);
    void errorOccurred(QGeoCodeReply *reply, QGeoCodeReply::Error error, const QString &errorString = QString());

private:
    friend class QGeoServiceProvider;
    explicit QGeoCodingManager(QGeoCodingManagerEngine *engine, QObject *parent = nullptr);
    QGeoCodingManagerEngine *m_engine;
};
