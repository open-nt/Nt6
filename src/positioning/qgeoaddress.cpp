// MIT License - see LICENSE
#include "qgeoaddress.h"

#include "qgeolocation.h"

#include <QtCore/qstringlist.h>

struct QGeoAddress::Data {
    QString text;
    QString country;
    QString countryCode;
    QString state;
    QString county;
    QString city;
    QString district;
    QString postalCode;
    QString street;
    QString streetNumber;
};

/*!
    \class QGeoAddress
    \inmodule NtPositioning
    \brief The QGeoAddress class represents an address of a QGeoLocation.

    The fields of an address go from the country down to the street number. text() is the address
    as one formatted text: the one that was set with setText(), or else one made from the fields.

    \code
    QGeoAddress address;
    address.setStreet("Queen Street");
    address.setCity("Brisbane");
    address.setState("QLD");
    address.setCountry("Australia");
    geocodingManager->geocode(address);
    \endcode

    \differences
    The text made from the fields uses one format for every country: the street with its number,
    the district, the postal code and city, the state and the country, one per line, separated by
    \c{<br/>}.
    \enddifferences

    \sa QGeoLocation
*/

/*!
    Constructs an empty address.
*/
QGeoAddress::QGeoAddress() : d(std::make_shared<Data>()) {}

/*!
    Constructs a copy of \a other.
*/
QGeoAddress::QGeoAddress(const QGeoAddress &other) = default;

/*!
    Constructs an address by moving \a other.
*/
QGeoAddress::QGeoAddress(QGeoAddress &&other) noexcept : d(std::move(other.d)) { other.d = std::make_shared<Data>(); }

/*!
    Destroys the address.
*/
QGeoAddress::~QGeoAddress() = default;

/*!
    Assigns \a other to this address and returns a reference to it.
*/
QGeoAddress &QGeoAddress::operator=(const QGeoAddress &other) = default;

/*!
    Moves \a other into this address and returns a reference to it.
*/
QGeoAddress &QGeoAddress::operator=(QGeoAddress &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    \fn void QGeoAddress::swap(QGeoAddress &other)

    Swaps this address with \a other.
*/

QGeoAddress::Data &QGeoAddress::detach() {
    if (d.use_count() > 1)
        d = std::make_shared<Data>(*d);
    return *d;
}

bool QGeoAddress::equals(const QGeoAddress &o) const {
    const Data &a = *d;
    const Data &b = *o.d;
    return a.country == b.country && a.countryCode == b.countryCode && a.state == b.state && a.county == b.county &&
           a.city == b.city && a.district == b.district && a.postalCode == b.postalCode && a.street == b.street &&
           a.streetNumber == b.streetNumber && text() == o.text();
}

/*!
    Returns the address as formatted text: the text set with setText(), or else text made from the
    fields.

    \sa isTextGenerated()
*/
QString QGeoAddress::text() const {
    if (!d->text.isEmpty())
        return d->text;
    QStringList lines;
    const auto add = [&lines](const QString &line) {
        if (!line.trimmed().isEmpty())
            lines << line.trimmed();
    };
    add(d->streetNumber.isEmpty() ? d->street : d->streetNumber + QLatin1Char(' ') + d->street);
    add(d->district);
    add(d->postalCode.isEmpty() ? d->city : d->postalCode + QLatin1Char(' ') + d->city);
    add(d->state);
    add(d->country);
    return lines.join(QStringLiteral("<br/>"));
}

/*!
    Sets the formatted text of the address to \a text. An empty text makes text() generated again.
*/
void QGeoAddress::setText(const QString &text) { detach().text = text; }

/*!
    Returns the name of the country.
*/
QString QGeoAddress::country() const { return d->country; }

/*!
    Sets the name of the country to \a country.
*/
void QGeoAddress::setCountry(const QString &country) { detach().country = country; }

/*!
    Returns the code of the country, usually ISO 3166-1 alpha-3.
*/
QString QGeoAddress::countryCode() const { return d->countryCode; }

/*!
    Sets the code of the country to \a countryCode.
*/
void QGeoAddress::setCountryCode(const QString &countryCode) { detach().countryCode = countryCode; }

/*!
    Returns the state or province.
*/
QString QGeoAddress::state() const { return d->state; }

/*!
    Sets the state or province to \a state.
*/
void QGeoAddress::setState(const QString &state) { detach().state = state; }

/*!
    Returns the county.
*/
QString QGeoAddress::county() const { return d->county; }

/*!
    Sets the county to \a county.
*/
void QGeoAddress::setCounty(const QString &county) { detach().county = county; }

/*!
    Returns the city.
*/
QString QGeoAddress::city() const { return d->city; }

/*!
    Sets the city to \a city.
*/
void QGeoAddress::setCity(const QString &city) { detach().city = city; }

/*!
    Returns the district or suburb.
*/
QString QGeoAddress::district() const { return d->district; }

/*!
    Sets the district or suburb to \a district.
*/
void QGeoAddress::setDistrict(const QString &district) { detach().district = district; }

/*!
    Returns the postal code.
*/
QString QGeoAddress::postalCode() const { return d->postalCode; }

/*!
    Sets the postal code to \a postalCode.
*/
void QGeoAddress::setPostalCode(const QString &postalCode) { detach().postalCode = postalCode; }

/*!
    Returns the street, without the number.
*/
QString QGeoAddress::street() const { return d->street; }

/*!
    Sets the street to \a street.
*/
void QGeoAddress::setStreet(const QString &street) { detach().street = street; }

/*!
    Returns the number in the street.
*/
QString QGeoAddress::streetNumber() const { return d->streetNumber; }

/*!
    Sets the number in the street to \a streetNumber.
*/
void QGeoAddress::setStreetNumber(const QString &streetNumber) { detach().streetNumber = streetNumber; }

/*!
    Returns \c true if no field and no text is set.
*/
bool QGeoAddress::isEmpty() const {
    const Data &a = *d;
    return a.text.isEmpty() && a.country.isEmpty() && a.countryCode.isEmpty() && a.state.isEmpty() &&
           a.county.isEmpty() && a.city.isEmpty() && a.district.isEmpty() && a.postalCode.isEmpty() &&
           a.street.isEmpty() && a.streetNumber.isEmpty();
}

/*!
    Clears every field and the text.
*/
void QGeoAddress::clear() { d = std::make_shared<Data>(); }

/*!
    Returns \c true if text() is made from the fields because no text was set.
*/
bool QGeoAddress::isTextGenerated() const { return d->text.isEmpty(); }

// ---------------------------------------------------------------------------------------------------------------

struct QGeoLocation::Data {
    QGeoAddress address;
    QGeoCoordinate coordinate;
    QGeoShape boundingShape;
    QVariantMap extendedAttributes;
};

/*!
    \class QGeoLocation
    \inmodule NtPositioning
    \brief The QGeoLocation class represents a place: a coordinate, an address and a bounding shape.

    Geocoding (QGeoCodingManager) returns locations: the coordinate of an address, or the address
    of a coordinate, with the area that the result covers in boundingShape().

    \differences
    None.
    \enddifferences

    \sa QGeoAddress, QGeoCoordinate
*/

/*!
    Constructs an empty location.
*/
QGeoLocation::QGeoLocation() : d(std::make_shared<Data>()) {}

/*!
    Constructs a copy of \a other.
*/
QGeoLocation::QGeoLocation(const QGeoLocation &other) = default;

/*!
    Constructs a location by moving \a other.
*/
QGeoLocation::QGeoLocation(QGeoLocation &&other) noexcept : d(std::move(other.d)) {
    other.d = std::make_shared<Data>();
}

/*!
    Destroys the location.
*/
QGeoLocation::~QGeoLocation() = default;

/*!
    Assigns \a other to this location and returns a reference to it.
*/
QGeoLocation &QGeoLocation::operator=(const QGeoLocation &other) = default;

/*!
    Moves \a other into this location and returns a reference to it.
*/
QGeoLocation &QGeoLocation::operator=(QGeoLocation &&other) noexcept {
    d.swap(other.d);
    return *this;
}

/*!
    \fn void QGeoLocation::swap(QGeoLocation &other)

    Swaps this location with \a other.
*/

QGeoLocation::Data &QGeoLocation::detach() {
    if (d.use_count() > 1)
        d = std::make_shared<Data>(*d);
    return *d;
}

bool QGeoLocation::equals(const QGeoLocation &o) const {
    return d->address == o.d->address && d->coordinate == o.d->coordinate && d->boundingShape == o.d->boundingShape &&
           d->extendedAttributes == o.d->extendedAttributes;
}

/*!
    Returns the address of the location.
*/
QGeoAddress QGeoLocation::address() const { return d->address; }

/*!
    Sets the address of the location to \a address.
*/
void QGeoLocation::setAddress(const QGeoAddress &address) { detach().address = address; }

/*!
    Returns the coordinate of the location.
*/
QGeoCoordinate QGeoLocation::coordinate() const { return d->coordinate; }

/*!
    Sets the coordinate of the location to \a position.
*/
void QGeoLocation::setCoordinate(const QGeoCoordinate &position) { detach().coordinate = position; }

/*!
    Returns the area that the location covers, such as the bounds of a city.
*/
QGeoShape QGeoLocation::boundingShape() const { return d->boundingShape; }

/*!
    Sets the area that the location covers to \a shape.
*/
void QGeoLocation::setBoundingShape(const QGeoShape &shape) { detach().boundingShape = shape; }

/*!
    Returns attributes that the provider adds, such as its identifier of the place.
*/
QVariantMap QGeoLocation::extendedAttributes() const { return d->extendedAttributes; }

/*!
    Sets the attributes that the provider adds to \a data.
*/
void QGeoLocation::setExtendedAttributes(const QVariantMap &data) { detach().extendedAttributes = data; }

/*!
    Returns \c true if the location has no address, coordinate, bounding shape or attributes.
*/
bool QGeoLocation::isEmpty() const {
    return d->address.isEmpty() && !d->coordinate.isValid() && !d->boundingShape.isValid() &&
           d->extendedAttributes.isEmpty();
}
