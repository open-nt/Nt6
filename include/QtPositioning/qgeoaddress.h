// MIT License - see LICENSE
#pragma once

#include <QtCore/qmetatype.h>
#include <QtCore/qstring.h>

#include <memory>

class QGeoAddress {
public:
    QGeoAddress();
    QGeoAddress(const QGeoAddress &other);
    QGeoAddress(QGeoAddress &&other) noexcept;
    ~QGeoAddress();
    QGeoAddress &operator=(const QGeoAddress &other);
    QGeoAddress &operator=(QGeoAddress &&other) noexcept;
    void swap(QGeoAddress &other) noexcept { d.swap(other.d); }

    /*! Returns \c true if \a lhs and \a rhs have the same fields and text. */
    friend bool operator==(const QGeoAddress &lhs, const QGeoAddress &rhs) { return lhs.equals(rhs); }
    /*! Returns \c true if \a lhs and \a rhs differ. */
    friend bool operator!=(const QGeoAddress &lhs, const QGeoAddress &rhs) { return !lhs.equals(rhs); }

    QString text() const;
    void setText(const QString &text);
    QString country() const;
    void setCountry(const QString &country);
    QString countryCode() const;
    void setCountryCode(const QString &countryCode);
    QString state() const;
    void setState(const QString &state);
    QString county() const;
    void setCounty(const QString &county);
    QString city() const;
    void setCity(const QString &city);
    QString district() const;
    void setDistrict(const QString &district);
    QString postalCode() const;
    void setPostalCode(const QString &postalCode);
    QString street() const;
    void setStreet(const QString &street);
    QString streetNumber() const;
    void setStreetNumber(const QString &streetNumber);
    bool isEmpty() const;
    void clear();
    bool isTextGenerated() const;

private:
    bool equals(const QGeoAddress &other) const;
    struct Data;
    std::shared_ptr<Data> d;
    Data &detach();
};

Q_DECLARE_METATYPE(QGeoAddress)
