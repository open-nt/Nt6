// MIT License - see LICENSE
//
// Helpers shared by the Nt Positioning sources. Not part of the public API.
#pragma once

#include <QtCore/qlist.h>
#include <QtPositioning/qgeocoordinate.h>

#include <cmath>
#include <limits>

namespace QtPositioningPrivate {

constexpr double kPi = 3.14159265358979323846;
constexpr double kEarthMeanRadius = 6371007.2; // metres, as Qt Positioning

inline double radians(double degrees) { return degrees * kPi / 180.0; }
inline double degrees(double radians) { return radians * 180.0 / kPi; }

// Reduces a longitude to [-180, 180], keeping 180 as 180.
inline double normalizeLongitude(double longitude) {
    if (longitude >= -180.0 && longitude <= 180.0)
        return longitude;
    double r = std::fmod(longitude + 180.0, 360.0);
    if (r < 0.0)
        r += 360.0;
    return r - 180.0;
}

// The eastward angle from a to b in [0, 360).
inline double eastward(double a, double b) {
    double d = std::fmod(b - a, 360.0);
    if (d < 0.0)
        d += 360.0;
    return d;
}

// The distance in metres from `c` to the nearest point of the polyline `path`, measured in a local equirectangular
// projection around `c` (good for distances much smaller than the Earth). Infinite for an empty path.
inline double distanceToPath(const QList<QGeoCoordinate> &path, const QGeoCoordinate &c) {
    if (path.isEmpty())
        return std::numeric_limits<double>::infinity();
    const double k = std::cos(radians(c.latitude()));
    const auto project = [&](const QGeoCoordinate &p) {
        double dLon = p.longitude() - c.longitude();
        if (dLon > 180.0)
            dLon -= 360.0;
        else if (dLon < -180.0)
            dLon += 360.0;
        return std::pair<double, double>(radians(dLon) * k * kEarthMeanRadius,
                                         radians(p.latitude() - c.latitude()) * kEarthMeanRadius);
    };
    if (path.size() == 1) {
        const auto p = project(path.first());
        return std::hypot(p.first, p.second);
    }
    double best = std::numeric_limits<double>::infinity();
    for (qsizetype i = 0; i + 1 < path.size(); ++i) {
        const auto a = project(path.at(i));
        const auto b = project(path.at(i + 1));
        const double dx = b.first - a.first, dy = b.second - a.second;
        const double len2 = dx * dx + dy * dy;
        double t = len2 > 0.0 ? -(a.first * dx + a.second * dy) / len2 : 0.0;
        t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
        best = std::fmin(best, std::hypot(a.first + t * dx, a.second + t * dy));
    }
    return best;
}

// Whether `c` lies inside the closed ring `ring`, with the even-odd rule in the plane of latitude and longitude. The
// longitudes of the ring are unwrapped along it, so that a ring across the antimeridian works.
inline bool insideRing(const QList<QGeoCoordinate> &ring, const QGeoCoordinate &c) {
    if (ring.size() < 3)
        return false;
    const auto wrap = [](double d) {
        while (d > 180.0)
            d -= 360.0;
        while (d < -180.0)
            d += 360.0;
        return d;
    };
    QList<double> xs;
    xs.reserve(ring.size());
    double mean = 0.0;
    for (qsizetype i = 0; i < ring.size(); ++i) {
        const double x =
            i == 0 ? ring.at(0).longitude() : xs.at(i - 1) + wrap(ring.at(i).longitude() - ring.at(i - 1).longitude());
        xs.append(x);
        mean += x;
    }
    mean /= static_cast<double>(ring.size());
    double cx = c.longitude();
    cx += 360.0 * std::round((mean - cx) / 360.0);
    bool inside = false;
    for (qsizetype i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        const double yi = ring.at(i).latitude(), yj = ring.at(j).latitude();
        const double xi = xs.at(i), xj = xs.at(j);
        if ((yi > c.latitude()) != (yj > c.latitude()) && cx < (xj - xi) * (c.latitude() - yi) / (yj - yi) + xi)
            inside = !inside;
    }
    return inside;
}

} // namespace QtPositioningPrivate
