// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qvariant.h>
#include <QtPositioning/qgeoaddress.h>
#include <QtPositioning/qgeocoordinate.h>
#include <QtPositioning/qgeoshape.h>

#include <memory>

class QGeoLocation {
public:
    QGeoLocation();
    QGeoLocation(const QGeoLocation &other);
    QGeoLocation(QGeoLocation &&other) noexcept;
    ~QGeoLocation();
    QGeoLocation &operator=(const QGeoLocation &other);
    QGeoLocation &operator=(QGeoLocation &&other) noexcept;
    void swap(QGeoLocation &other) noexcept { d.swap(other.d); }

    /*! Returns \c true if \a lhs and \a rhs have the same address, coordinate, bounding shape and extended attributes. */
    friend bool operator==(const QGeoLocation &lhs, const QGeoLocation &rhs) { return lhs.equals(rhs); }
    /*! Returns \c true if \a lhs and \a rhs differ. */
    friend bool operator!=(const QGeoLocation &lhs, const QGeoLocation &rhs) { return !lhs.equals(rhs); }

    QGeoAddress address() const;
    void setAddress(const QGeoAddress &address);
    QGeoCoordinate coordinate() const;
    void setCoordinate(const QGeoCoordinate &position);
    QGeoShape boundingShape() const;
    void setBoundingShape(const QGeoShape &shape);
    QVariantMap extendedAttributes() const;
    void setExtendedAttributes(const QVariantMap &data);
    bool isEmpty() const;

private:
    bool equals(const QGeoLocation &other) const;
    struct Data;
    std::shared_ptr<Data> d;
    Data &detach();
};

Q_DECLARE_METATYPE(QGeoLocation)
