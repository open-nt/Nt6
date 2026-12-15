// MIT License - see LICENSE
//
// QGeoPath and QGeoPolygon keep their coordinates in QGeoShape (m_path, and m_holes for polygons),
// like the other shapes, so a QGeoShape copy keeps everything.
#include "qgeopath.h"

#include "qgeopolygon.h"
#include "qgeorectangle.h"
#include "qpositioningmath_p.h"

#include <QtCore/qstringlist.h>

namespace {

double pathLength(const QList<QGeoCoordinate> &path, qsizetype from, qsizetype to, bool closed) {
    if (path.size() < 2)
        return 0.0;
    if (to < 0 || to >= path.size())
        to = path.size() - 1;
    from = qBound<qsizetype>(0, from, path.size() - 1);
    double total = 0.0;
    for (qsizetype i = from; i < to; ++i)
        total += path.at(i).distanceTo(path.at(i + 1));
    // The perimeter of a polygon closes back to its first point.
    if (closed && from == 0 && to == path.size() - 1)
        total += path.last().distanceTo(path.first());
    return total;
}

void translateAll(QList<QGeoCoordinate> &list, double degreesLatitude, double degreesLongitude) {
    using namespace QtPositioningPrivate;
    // Like QGeoRectangle::translate(): latitudes are clamped to the poles, longitudes wrap.
    double dLat = degreesLatitude;
    for (const QGeoCoordinate &c : list) {
        if (c.latitude() + dLat > 90.0)
            dLat = 90.0 - c.latitude();
        if (c.latitude() + dLat < -90.0)
            dLat = -90.0 - c.latitude();
    }
    for (QGeoCoordinate &c : list) {
        c.setLatitude(c.latitude() + dLat);
        c.setLongitude(normalizeLongitude(c.longitude() + degreesLongitude));
    }
}

QString coordinates(const QList<QGeoCoordinate> &list) {
    QStringList parts;
    for (const QGeoCoordinate &c : list)
        parts << QStringLiteral("[%1, %2]").arg(c.latitude()).arg(c.longitude());
    return parts.join(QStringLiteral(", "));
}

} // namespace

/*!
    \class QGeoPath
    \inmodule NtPositioning
    \brief The QGeoPath class defines a geographic path: a list of coordinates joined by lines,
    with a width.

    A path is valid when it has at least one coordinate and they are all valid. contains() is
    \c true for points within width() / 2 metres of the path:

    \code
    QGeoPath route({QGeoCoordinate(-27.47, 153.02), QGeoCoordinate(-27.50, 153.00)}, 200);
    qDebug() << route.length() << route.contains(QGeoCoordinate(-27.485, 153.01));
    \endcode

    \differences
    Distances to the path are measured in a flat projection around the point, which is accurate
    for widths much smaller than the Earth.
    \enddifferences

    \sa QGeoPolygon, QGeoShape
*/

/*!
    Constructs an empty path.
*/
QGeoPath::QGeoPath() : QGeoShape(PathType) { m_radius = 0.0; }

/*!
    Constructs a path through \a path, \a width metres wide.
*/
QGeoPath::QGeoPath(const QList<QGeoCoordinate> &path, const qreal &width) : QGeoShape(PathType) {
    m_path = path;
    m_radius = width;
}

/*!
    Constructs a path from \a other. If \a other is not a path, the path is empty.
*/
QGeoPath::QGeoPath(const QGeoShape &other) : QGeoShape(PathType) {
    m_radius = 0.0;
    if (other.type() == PathType) {
        m_path = other.m_path;
        m_radius = other.m_radius;
    }
}

/*!
    Sets the coordinates of the path to \a path.
*/
void QGeoPath::setPath(const QList<QGeoCoordinate> &path) { m_path = path; }

/*!
    Returns the coordinates of the path.
*/
const QList<QGeoCoordinate> &QGeoPath::path() const { return m_path; }

/*!
    Removes all coordinates from the path.
*/
void QGeoPath::clearPath() { m_path.clear(); }

/*!
    Sets the coordinates of the path to the QGeoCoordinate values of \a path.
*/
void QGeoPath::setVariantPath(const QVariantList &path) {
    m_path.clear();
    for (const QVariant &v : path)
        m_path.append(v.value<QGeoCoordinate>());
}

/*!
    Returns the coordinates of the path as a list of QVariant values.
*/
QVariantList QGeoPath::variantPath() const {
    QVariantList out;
    for (const QGeoCoordinate &c : m_path)
        out.append(QVariant::fromValue(c));
    return out;
}

/*!
    Sets the width of the path to \a width metres.
*/
void QGeoPath::setWidth(const qreal &width) { m_radius = width; }

/*!
    Returns the width of the path in metres.
*/
qreal QGeoPath::width() const { return m_radius; }

/*!
    Moves the path by \a degreesLatitude northwards and \a degreesLongitude eastwards. No point
    moves past a pole; longitudes wrap.
*/
void QGeoPath::translate(double degreesLatitude, double degreesLongitude) {
    translateAll(m_path, degreesLatitude, degreesLongitude);
}

/*!
    Returns a copy of the path moved by \a degreesLatitude and \a degreesLongitude.

    \sa translate()
*/
QGeoPath QGeoPath::translated(double degreesLatitude, double degreesLongitude) const {
    QGeoPath out(*this);
    out.translate(degreesLatitude, degreesLongitude);
    return out;
}

/*!
    Returns the length in metres of the path from the coordinate at \a indexFrom to the one at
    \a indexTo, or to the end if \a indexTo is -1.
*/
double QGeoPath::length(qsizetype indexFrom, qsizetype indexTo) const {
    return pathLength(m_path, indexFrom, indexTo, false);
}

/*!
    Returns the number of coordinates of the path.
*/
qsizetype QGeoPath::size() const { return m_path.size(); }

/*!
    Appends \a coordinate to the path. An invalid coordinate is ignored.
*/
void QGeoPath::addCoordinate(const QGeoCoordinate &coordinate) {
    if (coordinate.isValid())
        m_path.append(coordinate);
}

/*!
    Inserts \a coordinate at \a index.
*/
void QGeoPath::insertCoordinate(qsizetype index, const QGeoCoordinate &coordinate) {
    if (index >= 0 && index <= m_path.size() && coordinate.isValid())
        m_path.insert(index, coordinate);
}

/*!
    Replaces the coordinate at \a index with \a coordinate.
*/
void QGeoPath::replaceCoordinate(qsizetype index, const QGeoCoordinate &coordinate) {
    if (index >= 0 && index < m_path.size() && coordinate.isValid())
        m_path[index] = coordinate;
}

/*!
    Returns the coordinate at \a index, or an invalid coordinate.
*/
QGeoCoordinate QGeoPath::coordinateAt(qsizetype index) const {
    return index >= 0 && index < m_path.size() ? m_path.at(index) : QGeoCoordinate();
}

/*!
    Returns \c true if \a coordinate is one of the coordinates of the path.
*/
bool QGeoPath::containsCoordinate(const QGeoCoordinate &coordinate) const { return m_path.contains(coordinate); }

/*!
    Removes the last occurrence of \a coordinate from the path.
*/
void QGeoPath::removeCoordinate(const QGeoCoordinate &coordinate) {
    const qsizetype index = m_path.lastIndexOf(coordinate);
    if (index >= 0)
        m_path.removeAt(index);
}

/*!
    \overload

    Removes the coordinate at \a index.
*/
void QGeoPath::removeCoordinate(qsizetype index) {
    if (index >= 0 && index < m_path.size())
        m_path.removeAt(index);
}

/*!
    Returns the path as text, such as \c{QGeoPath([-27.47, 153.02], [-27.5, 153])}.
*/
QString QGeoPath::toString() const { return QStringLiteral("QGeoPath(%1)").arg(coordinates(m_path)); }

/*!
    \class QGeoPolygon
    \inmodule NtPositioning
    \brief The QGeoPolygon class defines a geographic area bounded by a closed path, which may have
    holes.

    The perimeter is closed implicitly from its last coordinate to its first. A polygon is valid
    with at least three valid coordinates. contains() is \c true inside the perimeter and outside
    every hole:

    \code
    QGeoPolygon base({QGeoCoordinate(-27.0, 153.0), QGeoCoordinate(-27.0, 153.2),
                      QGeoCoordinate(-27.2, 153.2), QGeoCoordinate(-27.2, 153.0)});
    base.addHole({QGeoCoordinate(-27.05, 153.05), QGeoCoordinate(-27.05, 153.1),
                  QGeoCoordinate(-27.1, 153.1)});
    qDebug() << base.contains(QGeoCoordinate(-27.15, 153.1));
    \endcode

    \differences
    contains() treats latitude and longitude as plane coordinates (with longitudes taken relative
    to the point, so polygons across the antimeridian work); edges are not great circles.
    \enddifferences

    \sa QGeoPath, QGeoShape
*/

/*!
    Constructs an empty polygon.
*/
QGeoPolygon::QGeoPolygon() : QGeoShape(PolygonType) {}

/*!
    Constructs a polygon with the perimeter \a path.
*/
QGeoPolygon::QGeoPolygon(const QList<QGeoCoordinate> &path) : QGeoShape(PolygonType) { m_path = path; }

/*!
    Constructs a polygon from \a other. If \a other is not a polygon, the polygon is empty.
*/
QGeoPolygon::QGeoPolygon(const QGeoShape &other) : QGeoShape(PolygonType) {
    if (other.type() == PolygonType) {
        m_path = other.m_path;
        m_holes = other.m_holes;
    }
}

/*!
    Sets the perimeter of the polygon to \a path.
*/
void QGeoPolygon::setPerimeter(const QList<QGeoCoordinate> &path) { m_path = path; }

/*!
    Returns the perimeter of the polygon.
*/
const QList<QGeoCoordinate> &QGeoPolygon::perimeter() const { return m_path; }

/*!
    Adds a hole whose outline is \a holePath, a list of QGeoCoordinate or a QVariantList of them.
*/
void QGeoPolygon::addHole(const QVariant &holePath) {
    QList<QGeoCoordinate> hole;
    if (holePath.canConvert<QList<QGeoCoordinate>>()) {
        hole = holePath.value<QList<QGeoCoordinate>>();
    } else {
        for (const QVariant &v : holePath.toList())
            hole.append(v.value<QGeoCoordinate>());
    }
    addHole(hole);
}

/*!
    \overload

    Adds a hole whose outline is \a holePath.
*/
void QGeoPolygon::addHole(const QList<QGeoCoordinate> &holePath) {
    if (!holePath.isEmpty())
        m_holes.append(holePath);
}

/*!
    Returns the outline of the hole at \a index as a list of QVariant values.
*/
QVariantList QGeoPolygon::hole(qsizetype index) const {
    QVariantList out;
    for (const QGeoCoordinate &c : holePath(index))
        out.append(QVariant::fromValue(c));
    return out;
}

/*!
    Returns the outline of the hole at \a index, or an empty list.
*/
const QList<QGeoCoordinate> QGeoPolygon::holePath(qsizetype index) const {
    return index >= 0 && index < m_holes.size() ? m_holes.at(index) : QList<QGeoCoordinate>();
}

/*!
    Removes the hole at \a index.
*/
void QGeoPolygon::removeHole(qsizetype index) {
    if (index >= 0 && index < m_holes.size())
        m_holes.removeAt(index);
}

/*!
    Returns the number of holes.
*/
qsizetype QGeoPolygon::holesCount() const { return m_holes.size(); }

/*!
    Moves the polygon and its holes by \a degreesLatitude northwards and \a degreesLongitude
    eastwards.
*/
void QGeoPolygon::translate(double degreesLatitude, double degreesLongitude) {
    translateAll(m_path, degreesLatitude, degreesLongitude);
    for (QList<QGeoCoordinate> &hole : m_holes)
        translateAll(hole, degreesLatitude, degreesLongitude);
}

/*!
    Returns a copy of the polygon moved by \a degreesLatitude and \a degreesLongitude.
*/
QGeoPolygon QGeoPolygon::translated(double degreesLatitude, double degreesLongitude) const {
    QGeoPolygon out(*this);
    out.translate(degreesLatitude, degreesLongitude);
    return out;
}

/*!
    Returns the length in metres of the perimeter from the coordinate at \a indexFrom to the one at
    \a indexTo (-1 for the last). The whole perimeter, from 0 to -1, includes the closing edge.
*/
double QGeoPolygon::length(qsizetype indexFrom, qsizetype indexTo) const {
    return pathLength(m_path, indexFrom, indexTo, true);
}

/*!
    Returns the number of coordinates of the perimeter.
*/
qsizetype QGeoPolygon::size() const { return m_path.size(); }

/*!
    Appends \a coordinate to the perimeter. An invalid coordinate is ignored.
*/
void QGeoPolygon::addCoordinate(const QGeoCoordinate &coordinate) {
    if (coordinate.isValid())
        m_path.append(coordinate);
}

/*!
    Inserts \a coordinate into the perimeter at \a index.
*/
void QGeoPolygon::insertCoordinate(qsizetype index, const QGeoCoordinate &coordinate) {
    if (index >= 0 && index <= m_path.size() && coordinate.isValid())
        m_path.insert(index, coordinate);
}

/*!
    Replaces the coordinate of the perimeter at \a index with \a coordinate.
*/
void QGeoPolygon::replaceCoordinate(qsizetype index, const QGeoCoordinate &coordinate) {
    if (index >= 0 && index < m_path.size() && coordinate.isValid())
        m_path[index] = coordinate;
}

/*!
    Returns the coordinate of the perimeter at \a index, or an invalid coordinate.
*/
QGeoCoordinate QGeoPolygon::coordinateAt(qsizetype index) const {
    return index >= 0 && index < m_path.size() ? m_path.at(index) : QGeoCoordinate();
}

/*!
    Returns \c true if \a coordinate is one of the coordinates of the perimeter.
*/
bool QGeoPolygon::containsCoordinate(const QGeoCoordinate &coordinate) const { return m_path.contains(coordinate); }

/*!
    Removes the last occurrence of \a coordinate from the perimeter.
*/
void QGeoPolygon::removeCoordinate(const QGeoCoordinate &coordinate) {
    const qsizetype index = m_path.lastIndexOf(coordinate);
    if (index >= 0)
        m_path.removeAt(index);
}

/*!
    \overload

    Removes the coordinate of the perimeter at \a index.
*/
void QGeoPolygon::removeCoordinate(qsizetype index) {
    if (index >= 0 && index < m_path.size())
        m_path.removeAt(index);
}

/*!
    Returns the polygon as text, such as \c{QGeoPolygon([-27, 153], [-27, 153.2], [-27.2, 153.2])}.
*/
QString QGeoPolygon::toString() const { return QStringLiteral("QGeoPolygon(%1)").arg(coordinates(m_path)); }

#include "moc_qgeopath.cpp"    // NOLINT(bugprone-suspicious-include): generated by ntmoc
#include "moc_qgeopolygon.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
