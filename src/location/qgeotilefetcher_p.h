// MIT License - see LICENSE
//
// The tiles of a slippy map of square Web Mercator tiles (the scheme of OpenStreetMap): the projection, and
// TileFetcher, which finds the bytes of each tile in an offline directory, a disk cache or on a tile server. It is
// shared by QGeoMapWidget and the Map type of the QtLocation QML module, which decode and draw the tiles
// (qgeotiledmap_p.h). Not part of the public API.
#pragma once

#include <QtCore/qbytearray.h>
#include <QtCore/qmath.h>
#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qpointer.h>
#include <QtCore/qstring.h>
#include <QtPositioning/qgeocoordinate.h>

#include <cmath>
#include <functional>
#include <map>
#include <set>

class QNetworkAccessManager;
class QNetworkReply;

namespace QtLocationPrivate {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxLatitude = 85.0511287798066;
constexpr double kEarthRadius = 6378137.0; // the sphere of Web Mercator
constexpr int kTileSize = 256;
constexpr int kMaxTileZoom = 19;

// World pixels at a fractional zoom level: 256 * 2^zoom across.
inline double worldSize(double zoom) { return kTileSize * std::pow(2.0, zoom); }

inline QPointF project(const QGeoCoordinate &c, double zoom) {
    const double size = worldSize(zoom);
    const double lat = qBound(-kMaxLatitude, c.latitude(), kMaxLatitude) * kPi / 180.0;
    const double x = (c.longitude() + 180.0) / 360.0 * size;
    const double y = (1.0 - std::log(std::tan(lat) + 1.0 / std::cos(lat)) / kPi) / 2.0 * size;
    return QPointF(x, y);
}

inline QGeoCoordinate unproject(const QPointF &p, double zoom) {
    const double size = worldSize(zoom);
    double lon = p.x() / size * 360.0 - 180.0;
    lon = std::fmod(lon + 180.0, 360.0);
    if (lon < 0)
        lon += 360.0;
    lon -= 180.0;
    const double n = kPi - 2.0 * kPi * p.y() / size;
    const double lat = 180.0 / kPi * std::atan(0.5 * (std::exp(n) - std::exp(-n)));
    return QGeoCoordinate(qBound(-kMaxLatitude, lat, kMaxLatitude), lon);
}

inline int wrapIndex(int x, int n) {
    const int r = x % n;
    return r < 0 ? r + n : r;
}

// Metres on the ground per pixel at `latitude` and `zoom`.
inline double metresPerPixel(double latitude, double zoom) {
    return std::cos(latitude * kPi / 180.0) * 2.0 * kPi * kEarthRadius / worldSize(zoom);
}

struct TileKey {
    int z = 0, x = 0, y = 0;
    bool operator<(const TileKey &o) const {
        if (z != o.z)
            return z < o.z;
        if (x != o.x)
            return x < o.x;
        return y < o.y;
    }
    bool operator==(const TileKey &o) const { return z == o.z && x == o.x && y == o.y; }
};

class TileFetcher {
public:
    // Downloads are made with a QNetworkAccessManager that is a child of `owner`.
    explicit TileFetcher(QObject *owner);
    ~TileFetcher();
    TileFetcher(const TileFetcher &) = delete;
    TileFetcher &operator=(const TileFetcher &) = delete;

    // A URL with {z}, {x}, {y} and optionally {s} for the subdomains a, b and c.
    QString urlTemplate = QStringLiteral("https://tile.openstreetmap.org/{z}/{x}/{y}.png");
    QString offlineDirectory; // tiles at <dir>/<z>/<x>/<y>.png (or .jpg), read first
    QString cacheDirectory;   // tiles from the server are kept there, in the same layout
    QString userAgent = QStringLiteral("Nt Location based application");
    bool networkEnabled = true;
    int maxRequests = 6;

    // Called with the bytes of a downloaded tile; returns true if they are an image, which is then cached on disk.
    // A tile that fails to download or decode is not asked for again until clearFailed().
    std::function<bool(const TileKey &key, const QByteArray &data)> arrived;
    // Called after a download ends, whether it succeeded or not.
    std::function<void()> finished;

    // The bytes of the tile in the offline or cache directory, or nothing.
    QByteArray readFromDisk(const TileKey &key) const;
    // Starts downloading the tile unless it is being downloaded, has failed, the network is off, the template is
    // empty or too many downloads run. Returns true if it started.
    bool download(const TileKey &key);
    bool isPending(const TileKey &key) const { return m_pending.count(key) != 0; }
    bool hasFailed(const TileKey &key) const { return m_failed.count(key) != 0; }
    void markFailed(const TileKey &key) { m_failed.insert(key); }
    void clearFailed() { m_failed.clear(); }
    int pendingCount() const { return static_cast<int>(m_pending.size()); }
    void abortAll();

    // The URL of a tile from a template.
    static QString tileUrl(const QString &urlTemplate, const TileKey &key);

private:
    void replyFinished(const TileKey &key, QNetworkReply *reply);

    QObject *m_owner;
    QNetworkAccessManager *m_manager = nullptr;
    std::map<TileKey, QPointer<QNetworkReply>> m_pending;
    std::set<TileKey> m_failed;
};

} // namespace QtLocationPrivate
