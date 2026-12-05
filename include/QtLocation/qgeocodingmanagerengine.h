// MIT License - see LICENSE
#pragma once

#include <QtCore/qlocale.h>
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>
#include <QtLocation/qgeocodereply.h>
#include <QtPositioning/qgeoaddress.h>
#include <QtPositioning/qgeocoordinate.h>
#include <QtPositioning/qgeoshape.h>

#include <memory>

class QGeoCodingManagerEngine : public QObject {
    Q_OBJECT

public:
    explicit QGeoCodingManagerEngine(const QVariantMap &parameters, QObject *parent = nullptr);
    ~QGeoCodingManagerEngine() override;

    QString managerName() const;
    int managerVersion() const;

    virtual QGeoCodeReply *geocode(const QGeoAddress &address, const QGeoShape &bounds);
    virtual QGeoCodeReply *geocode(const QString &address, int limit, int offset, const QGeoShape &bounds);
    virtual QGeoCodeReply *reverseGeocode(const QGeoCoordinate &coordinate, const QGeoShape &bounds);

    void setLocale(const QLocale &locale);
    QLocale locale() const;

signals:
    void finished(QGeoCodeReply *reply);
    void errorOccurred(QGeoCodeReply *reply, QGeoCodeReply::Error error, const QString &errorString = QString());

private:
    friend class QGeoServiceProvider;
    void setManagerName(const QString &managerName);
    void setManagerVersion(int managerVersion);
    struct Data;
    std::unique_ptr<Data> d;
};
