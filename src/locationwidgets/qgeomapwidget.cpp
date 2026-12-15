// MIT License - see LICENSE
//
// QGeoMapWidget: a slippy map of square Web Mercator tiles (the scheme of OpenStreetMap), drawn with QPainter, with
// tiles from a folder, a disk cache or a tile server, and markers, lines, polygons, circles and routes on top.
#include <QtLocationWidgets/qgeomapwidget.h>

#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpolygon.h>
#include <QtLocation/qgeoroute.h>
#include <QtNetwork/qnetworkaccessmanager.h>
#include <QtNetwork/qnetworkreply.h>
#include <QtNetwork/qnetworkrequest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <vector>

/*!
    \module NtLocationWidgets
    \title Nt Location Widgets C++ Classes
    \brief A map widget for Widgets applications.
    \cmaketarget Nt::LocationWidgets

    QGeoMapWidget shows a tiled map with markers, lines, polygons, circles and routes. It is an
    addition of Nt: Qt Location draws maps only in QML. See \l{Using Nt Location}.
*/

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxLatitude = 85.0511287798066;
constexpr double kEarthRadius = 6378137.0; // the sphere of Web Mercator
constexpr int kTileSize = 256;
constexpr int kMaxTileZoom = 19;
constexpr std::size_t kMaxCachedTiles = 768;
constexpr int kMaxRequests = 6;

struct TileKey {
    int z = 0, x = 0, y = 0;
    bool operator<(const TileKey &o) const {
        if (z != o.z)
            return z < o.z;
        if (x != o.x)
            return x < o.x;
        return y < o.y;
    }
};

struct Tile {
    QImage image;
    quint64 used = 0;
};

enum class ItemKind { Marker, Icon, Polyline, Polygon, Circle };

struct Item {
    ItemKind kind = ItemKind::Marker;
    QGeoCoordinate coordinate;
    QGeoShape shape;
    QColor color;
    QColor fill;
    qreal width = 2;
    QString label;
    QImage icon;
    QPointF anchor;
    bool visible = true;
};

// World pixels at a fractional zoom level: 256 * 2^zoom across.
double worldSize(double zoom) { return kTileSize * std::pow(2.0, zoom); }

QPointF project(const QGeoCoordinate &c, double zoom) {
    const double size = worldSize(zoom);
    const double lat = qBound(-kMaxLatitude, c.latitude(), kMaxLatitude) * kPi / 180.0;
    const double x = (c.longitude() + 180.0) / 360.0 * size;
    const double y = (1.0 - std::log(std::tan(lat) + 1.0 / std::cos(lat)) / kPi) / 2.0 * size;
    return QPointF(x, y);
}

QGeoCoordinate unproject(const QPointF &p, double zoom) {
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

int wrapIndex(int x, int n) {
    const int r = x % n;
    return r < 0 ? r + n : r;
}

} // namespace

struct QGeoMapWidget::Data {
    QGeoCoordinate center = QGeoCoordinate(0, 0);
    qreal zoom = 2.0;
    qreal minimumZoom = 0.0;
    qreal maximumZoom = 21.0;
    QString urlTemplate = QStringLiteral("https://tile.openstreetmap.org/{z}/{x}/{y}.png");
    QString offlineDirectory;
    QString cacheDirectory;
    QString userAgent = QStringLiteral("Nt Location based application");
    QString copyright = QStringLiteral("© OpenStreetMap contributors");
    bool network = true;
    bool scaleBar = true;
    bool interactive = true;

    QNetworkAccessManager *manager = nullptr;
    std::map<TileKey, Tile> tiles;
    std::map<TileKey, QPointer<QNetworkReply>> pending;
    std::set<TileKey> failed;
    quint64 clock = 0;

    std::map<int, Item> items;
    int nextId = 1;

    bool pressed = false;
    bool dragged = false;
    QPointF pressPosition;
    QPointF lastPosition;

    // The integer zoom of the tiles drawn at the current zoom level.
    int tileZoom() const { return qBound(0, static_cast<int>(std::lround(zoom)), kMaxTileZoom); }
};

/*!
    \class QGeoMapWidget
    \inmodule NtLocationWidgets
    \brief The QGeoMapWidget class is a widget that shows a tiled map, with markers, lines, polygons,
    circles and routes on it.

    The map is made of square tiles in the Web Mercator projection, the scheme of OpenStreetMap and
    most tile servers, numbered \c{{z}/{x}/{y}}. The widget looks for each tile in the offline
    directory first, then in the cache directory, and only then asks the tile server, so it works
    without a network from tiles that were prepared or seen before:

    \code
    auto *map = new QGeoMapWidget(this);
    map->setUserAgent(QStringLiteral("AstuteMission/2.1"));
    map->setOfflineDirectory(QStringLiteral("/opt/maps/brisbane"));   // {z}/{x}/{y}.png
    map->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/tiles");
    map->setCenter(QGeoCoordinate(-27.4698, 153.0251));
    map->setZoomLevel(13);
    const int vehicle = map->addMarker(QGeoCoordinate(-27.47, 153.02), Qt::red, QStringLiteral("Callsign 1"));
    connect(gps, &QGeoPositionInfoSource::positionUpdated, map, [map, vehicle](const QGeoPositionInfo &info) {
        map->setItemCoordinate(vehicle, info.coordinate());
    });
    \endcode

    The user pans by dragging, zooms with the wheel or a double click (about the pointer), and with the
    arrow, plus and minus keys. clicked() gives the coordinate of a click and itemClicked() the item
    under it. fromCoordinate() and toCoordinate() convert between the widget and the map.

    Items are drawn in the order they were added, with markers on top. They are referred to by the
    numbers that the add functions return.

    The default tile server is that of OpenStreetMap, whose tile usage policy requires a User-Agent
    that names the application and forbids heavy use; set tileUrlTemplate() to a server of your own
    for anything more, or use setNetworkEnabled(false) to show only tiles on disk. The copyright text
    of the tiles is drawn in the bottom right corner.

    This class is an addition of Nt: Qt Location draws maps only in QML, with the Map type.

    \sa QGeoServiceProvider, QGeoRoute
*/

/*!
    Constructs a map with the given \a parent, showing the whole world.
*/
QGeoMapWidget::QGeoMapWidget(QWidget *parent) : QWidget(parent), d(std::make_unique<Data>()) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(false);
    setMinimumSize(64, 64);
}

/*!
    Destroys the map. Tile requests in progress are cancelled.
*/
QGeoMapWidget::~QGeoMapWidget() {
    for (auto &entry : d->pending) {
        if (entry.second)
            entry.second->abort();
    }
}

/*!
    Returns the coordinate at the centre of the widget.
*/
QGeoCoordinate QGeoMapWidget::center() const { return d->center; }

/*!
    Moves the map so that \a center is at the centre of the widget. Latitudes are limited to those of
    Web Mercator, about 85 degrees north and south.
*/
void QGeoMapWidget::setCenter(const QGeoCoordinate &center) {
    if (!center.isValid())
        return;
    double lon = std::fmod(center.longitude() + 180.0, 360.0);
    if (lon < 0)
        lon += 360.0;
    const QGeoCoordinate c(qBound(-kMaxLatitude, center.latitude(), kMaxLatitude), lon - 180.0);
    if (c == d->center)
        return;
    d->center = c;
    update();
    emit centerChanged(c);
}

/*!
    Returns the zoom level: 0 shows the whole world in one tile, and each level doubles the scale.
*/
qreal QGeoMapWidget::zoomLevel() const { return d->zoom; }

/*!
    Sets the zoom level to \a level, between minimumZoomLevel() and maximumZoomLevel(). Fractional
    levels are drawn by scaling the tiles of the nearest level.
*/
void QGeoMapWidget::setZoomLevel(qreal level) {
    level = qBound(d->minimumZoom, level, d->maximumZoom);
    if (qFuzzyCompare(level + 1, d->zoom + 1))
        return;
    d->zoom = level;
    update();
    emit zoomLevelChanged(level);
}

/*!
    Returns the lowest zoom level, 0 by default.
*/
qreal QGeoMapWidget::minimumZoomLevel() const { return d->minimumZoom; }

/*!
    Sets the lowest zoom level to \a level.
*/
void QGeoMapWidget::setMinimumZoomLevel(qreal level) {
    d->minimumZoom = qBound(0.0, level, d->maximumZoom);
    setZoomLevel(d->zoom);
}

/*!
    Returns the highest zoom level, 21 by default. Tiles go up to level 19; beyond it they are
    scaled.
*/
qreal QGeoMapWidget::maximumZoomLevel() const { return d->maximumZoom; }

/*!
    Sets the highest zoom level to \a level.
*/
void QGeoMapWidget::setMaximumZoomLevel(qreal level) {
    d->maximumZoom = qBound(d->minimumZoom, level, 30.0);
    setZoomLevel(d->zoom);
}

/*!
    Returns the area of the map that the widget shows.
*/
QGeoRectangle QGeoMapWidget::visibleRegion() const {
    const QGeoCoordinate topLeft = toCoordinate(QPointF(0, 0), false);
    const QGeoCoordinate bottomRight = toCoordinate(QPointF(width(), height()), false);
    if (width() >= worldSize(d->zoom))
        return QGeoRectangle(QGeoCoordinate(topLeft.latitude(), -180.0), QGeoCoordinate(bottomRight.latitude(), 180.0));
    return QGeoRectangle(topLeft, bottomRight);
}

/*!
    Centres the map on \a shape and zooms so that it fills the widget less \a margins.
*/
void QGeoMapWidget::fitViewportToGeoShape(const QGeoShape &shape, const QMargins &margins) {
    if (!shape.isValid())
        return;
    const QGeoRectangle box = shape.boundingGeoRectangle();
    const QPointF tl = project(box.topLeft(), 0);
    const QPointF br = project(box.bottomRight(), 0);
    double w = br.x() - tl.x();
    if (w < 0)
        w += worldSize(0);
    const double h = br.y() - tl.y();
    const double availableWidth = std::max(1, width() - margins.left() - margins.right());
    const double availableHeight = std::max(1, height() - margins.top() - margins.bottom());
    double level = d->zoom;
    if (w > 1e-9 || h > 1e-9) {
        const double sx = w > 1e-9 ? availableWidth / w : std::numeric_limits<double>::infinity();
        const double sy = h > 1e-9 ? availableHeight / h : std::numeric_limits<double>::infinity();
        level = std::log2(std::min(sx, sy));
    }
    setZoomLevel(level);
    // The centre in pixels, so that it is the centre of the projected box, shifted by uneven margins.
    QPointF middle((tl.x() + tl.x() + w) / 2.0, (tl.y() + br.y()) / 2.0);
    const double scale = std::pow(2.0, d->zoom);
    middle *= scale;
    middle += QPointF((margins.right() - margins.left()) / 2.0, (margins.bottom() - margins.top()) / 2.0);
    setCenter(unproject(middle, d->zoom));
}

/*!
    Returns the position in the widget of \a coordinate. With \a clipToViewPort, a coordinate outside
    the widget gives a point whose coordinates are NaN.
*/
QPointF QGeoMapWidget::fromCoordinate(const QGeoCoordinate &coordinate, bool clipToViewPort) const {
    if (!coordinate.isValid())
        return QPointF(qQNaN(), qQNaN());
    const QPointF c = project(d->center, d->zoom);
    QPointF p = project(coordinate, d->zoom);
    const double size = worldSize(d->zoom);
    // The copy of the world nearest to the centre.
    while (p.x() - c.x() > size / 2.0)
        p.rx() -= size;
    while (c.x() - p.x() > size / 2.0)
        p.rx() += size;
    const QPointF screen = p - c + QPointF(width() / 2.0, height() / 2.0);
    if (clipToViewPort && !QRectF(rect()).contains(screen))
        return QPointF(qQNaN(), qQNaN());
    return screen;
}

/*!
    Returns the coordinate at \a position in the widget. With \a clipToViewPort, a position outside
    the widget gives an invalid coordinate.
*/
QGeoCoordinate QGeoMapWidget::toCoordinate(const QPointF &position, bool clipToViewPort) const {
    if (clipToViewPort && !QRectF(rect()).contains(position))
        return QGeoCoordinate();
    const QPointF c = project(d->center, d->zoom);
    return unproject(c + position - QPointF(width() / 2.0, height() / 2.0), d->zoom);
}

/*!
    Moves the view \a dx pixels to the right and \a dy pixels down, so that the map moves the other
    way.
*/
void QGeoMapWidget::pan(int dx, int dy) {
    const QPointF c = project(d->center, d->zoom) + QPointF(dx, dy);
    setCenter(unproject(c, d->zoom));
}

/*!
    Returns the address of tiles: a URL with \c{{z}}, \c{{x}} and \c{{y}}, and optionally \c{{s}} for
    the subdomains a, b and c.
*/
QString QGeoMapWidget::tileUrlTemplate() const { return d->urlTemplate; }

/*!
    Sets the address of tiles to \a urlTemplate, such as
    \c{https://tiles.example.mil/topo/{z}/{x}/{y}.png}. The tiles in memory are dropped. An empty
    template takes tiles only from the offline and cache directories.
*/
void QGeoMapWidget::setTileUrlTemplate(const QString &urlTemplate) {
    if (d->urlTemplate == urlTemplate)
        return;
    d->urlTemplate = urlTemplate;
    clearTileCache();
    emit tileSourceChanged();
}

/*!
    Returns the directory of tiles prepared for use without a network.
*/
QString QGeoMapWidget::offlineDirectory() const { return d->offlineDirectory; }

/*!
    Sets the directory of tiles prepared for use without a network to \a directory. Tiles are read
    from \c{<directory>/<z>/<x>/<y>.png} (or \c .jpg), the layout of most tile download tools,
    before the cache and the server.
*/
void QGeoMapWidget::setOfflineDirectory(const QString &directory) {
    if (d->offlineDirectory == directory)
        return;
    d->offlineDirectory = directory;
    clearTileCache();
    emit tileSourceChanged();
}

/*!
    Returns the directory where tiles from the server are kept.
*/
QString QGeoMapWidget::cacheDirectory() const { return d->cacheDirectory; }

/*!
    Sets the directory where tiles from the server are kept to \a directory, in the same layout as
    the offline directory. Empty, the default, keeps them in memory only.
*/
void QGeoMapWidget::setCacheDirectory(const QString &directory) { d->cacheDirectory = directory; }

/*!
    Returns the User-Agent of tile requests.
*/
QString QGeoMapWidget::userAgent() const { return d->userAgent; }

/*!
    Sets the User-Agent of tile requests to \a userAgent. The tile servers of OpenStreetMap require
    one that names the application.
*/
void QGeoMapWidget::setUserAgent(const QString &userAgent) { d->userAgent = userAgent; }

/*!
    Returns the copyright text drawn in the bottom right corner.
*/
QString QGeoMapWidget::copyrightText() const { return d->copyright; }

/*!
    Sets the copyright text of the tiles to \a text. Empty, nothing is drawn; most tile licences
    require one.
*/
void QGeoMapWidget::setCopyrightText(const QString &text) {
    d->copyright = text;
    update();
}

/*!
    Returns \c true if tiles may be requested from the server.
*/
bool QGeoMapWidget::isNetworkEnabled() const { return d->network; }

/*!
    Sets whether tiles may be requested from the server to \a enabled. Without the network, only the
    offline and cache directories are used.
*/
void QGeoMapWidget::setNetworkEnabled(bool enabled) {
    d->network = enabled;
    if (enabled)
        d->failed.clear();
    update();
}

/*!
    Returns \c true if a scale bar is drawn in the bottom left corner.
*/
bool QGeoMapWidget::isScaleBarVisible() const { return d->scaleBar; }

/*!
    Sets whether a scale bar is drawn to \a visible.
*/
void QGeoMapWidget::setScaleBarVisible(bool visible) {
    d->scaleBar = visible;
    update();
}

/*!
    Returns \c true if the user can pan and zoom with the mouse and the keyboard.
*/
bool QGeoMapWidget::isInteractive() const { return d->interactive; }

/*!
    Sets whether the user can pan and zoom to \a interactive. clicked() and itemClicked() are emitted
    either way.
*/
void QGeoMapWidget::setInteractive(bool interactive) { d->interactive = interactive; }

/*!
    Returns the number of tiles being downloaded.
*/
int QGeoMapWidget::pendingTileCount() const { return static_cast<int>(d->pending.size()); }

/*!
    Drops the tiles in memory; they are read again from disk or the server when they are next shown.
*/
void QGeoMapWidget::clearTileCache() {
    d->tiles.clear();
    d->failed.clear();
    update();
}

// ---------------------------------------------------------------------------------------------------------------
// Items

/*!
    Adds a round marker of \a color at \a coordinate, with an optional \a label beside it, and
    returns its number.
*/
int QGeoMapWidget::addMarker(const QGeoCoordinate &coordinate, const QColor &color, const QString &label) {
    Item item;
    item.kind = ItemKind::Marker;
    item.coordinate = coordinate;
    item.color = color;
    item.label = label;
    const int id = d->nextId++;
    d->items[id] = item;
    update();
    return id;
}

/*!
    \overload

    Adds a marker drawn with \a icon at \a coordinate, with the point \a anchor of the icon (in its
    pixels) on the coordinate, and an optional \a label.
*/
int QGeoMapWidget::addMarker(const QGeoCoordinate &coordinate, const QImage &icon, const QPointF &anchor,
                             const QString &label) {
    Item item;
    item.kind = ItemKind::Icon;
    item.coordinate = coordinate;
    item.icon = icon;
    item.anchor = anchor;
    item.label = label;
    const int id = d->nextId++;
    d->items[id] = item;
    update();
    return id;
}

/*!
    Adds a line along \a path, \a width pixels wide in \a color, and returns its number.
*/
int QGeoMapWidget::addPolyline(const QGeoPath &path, const QColor &color, qreal width) {
    Item item;
    item.kind = ItemKind::Polyline;
    item.shape = path;
    item.color = color;
    item.width = width;
    const int id = d->nextId++;
    d->items[id] = item;
    update();
    return id;
}

/*!
    Adds \a polygon, filled with \a fillColor and outlined \a borderWidth pixels wide in
    \a borderColor, and returns its number. Holes are left unfilled.
*/
int QGeoMapWidget::addPolygon(const QGeoPolygon &polygon, const QColor &borderColor, const QColor &fillColor,
                              qreal borderWidth) {
    Item item;
    item.kind = ItemKind::Polygon;
    item.shape = polygon;
    item.color = borderColor;
    item.fill = fillColor;
    item.width = borderWidth;
    const int id = d->nextId++;
    d->items[id] = item;
    update();
    return id;
}

/*!
    Adds \a circle, whose radius is in metres on the ground, filled with \a fillColor and outlined
    \a borderWidth pixels wide in \a borderColor, and returns its number.
*/
int QGeoMapWidget::addCircle(const QGeoCircle &circle, const QColor &borderColor, const QColor &fillColor,
                             qreal borderWidth) {
    Item item;
    item.kind = ItemKind::Circle;
    item.shape = circle;
    item.color = borderColor;
    item.fill = fillColor;
    item.width = borderWidth;
    const int id = d->nextId++;
    d->items[id] = item;
    update();
    return id;
}

/*!
    Adds the path of \a route as a line \a width pixels wide in \a color, and returns its number.
*/
int QGeoMapWidget::addRoute(const QGeoRoute &route, const QColor &color, qreal width) {
    return addPolyline(QGeoPath(route.path()), color, width);
}

/*!
    Moves the marker \a id to \a coordinate. Returns \c false if there is no such marker.
*/
bool QGeoMapWidget::setItemCoordinate(int id, const QGeoCoordinate &coordinate) {
    const auto it = d->items.find(id);
    if (it == d->items.end() || (it->second.kind != ItemKind::Marker && it->second.kind != ItemKind::Icon))
        return false;
    it->second.coordinate = coordinate;
    update();
    return true;
}

/*!
    Replaces the shape of the line, polygon or circle \a id with \a shape, which must be of the same
    kind. Returns \c false if there is no such item.
*/
bool QGeoMapWidget::setItemShape(int id, const QGeoShape &shape) {
    const auto it = d->items.find(id);
    if (it == d->items.end() || it->second.shape.type() != shape.type())
        return false;
    it->second.shape = shape;
    update();
    return true;
}

/*!
    Shows or hides the item \a id, as \a visible says. Returns \c false if there is no such item.
*/
bool QGeoMapWidget::setItemVisible(int id, bool visible) {
    const auto it = d->items.find(id);
    if (it == d->items.end())
        return false;
    it->second.visible = visible;
    update();
    return true;
}

/*!
    Sets the label of the marker \a id to \a label. Returns \c false if there is no such item.
*/
bool QGeoMapWidget::setItemLabel(int id, const QString &label) {
    const auto it = d->items.find(id);
    if (it == d->items.end())
        return false;
    it->second.label = label;
    update();
    return true;
}

/*!
    Removes the item \a id. Returns \c false if there is no such item.
*/
bool QGeoMapWidget::removeItem(int id) {
    if (!d->items.erase(id))
        return false;
    update();
    return true;
}

/*!
    Removes every item.
*/
void QGeoMapWidget::clearItems() {
    d->items.clear();
    update();
}

/*!
    Returns the numbers of the items, in the order they were added.
*/
QList<int> QGeoMapWidget::items() const {
    QList<int> out;
    for (const auto &entry : d->items)
        out.append(entry.first);
    return out;
}

namespace {

// The points of a list of coordinates in the widget, unwrapped so that each is within half a world of the last.
QPolygonF screenPoints(const QGeoMapWidget *map, const QList<QGeoCoordinate> &coordinates, double size) {
    QPolygonF out;
    for (const QGeoCoordinate &c : coordinates) {
        QPointF p = map->fromCoordinate(c, false);
        if (!out.isEmpty()) {
            while (p.x() - out.last().x() > size / 2.0)
                p.rx() -= size;
            while (out.last().x() - p.x() > size / 2.0)
                p.rx() += size;
        }
        out.append(p);
    }
    return out;
}

QList<QGeoCoordinate> circlePoints(const QGeoCircle &circle) {
    QList<QGeoCoordinate> out;
    for (int i = 0; i < 72; ++i)
        out.append(circle.center().atDistanceAndAzimuth(circle.radius(), i * 5.0));
    return out;
}

double distanceToPolyline(const QPolygonF &line, const QPointF &p) {
    double best = std::numeric_limits<double>::infinity();
    for (qsizetype i = 0; i + 1 < line.size(); ++i) {
        const QPointF a = line.at(i), b = line.at(i + 1);
        const QPointF ab = b - a;
        const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
        double t = len2 > 0 ? ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2 : 0.0;
        t = qBound(0.0, t, 1.0);
        const QPointF q = a + ab * t;
        best = std::min(best, std::hypot(p.x() - q.x(), p.y() - q.y()));
    }
    return best;
}

} // namespace

/*!
    Returns the number of the topmost visible item at \a position in the widget, or 0 if there is
    none. Markers come before the shapes under them.
*/
int QGeoMapWidget::itemAt(const QPointF &position) const {
    const double size = worldSize(d->zoom);
    for (auto it = d->items.rbegin(); it != d->items.rend(); ++it) {
        const Item &item = it->second;
        if (!item.visible)
            continue;
        if (item.kind == ItemKind::Marker) {
            const QPointF p = fromCoordinate(item.coordinate, false);
            if (std::hypot(position.x() - p.x(), position.y() - p.y()) <= 10.0)
                return it->first;
        } else if (item.kind == ItemKind::Icon) {
            const QPointF p = fromCoordinate(item.coordinate, false) - item.anchor;
            if (QRectF(p, QSizeF(item.icon.size())).contains(position))
                return it->first;
        }
    }
    for (auto it = d->items.rbegin(); it != d->items.rend(); ++it) {
        const Item &item = it->second;
        if (!item.visible)
            continue;
        if (item.kind == ItemKind::Polyline) {
            const QPolygonF line = screenPoints(this, QGeoPath(item.shape).path(), size);
            if (distanceToPolyline(line, position) <= item.width / 2.0 + 4.0)
                return it->first;
        } else if (item.kind == ItemKind::Polygon || item.kind == ItemKind::Circle) {
            const QGeoCoordinate c = toCoordinate(position, false);
            if (item.shape.contains(c))
                return it->first;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------------------------
// Tiles

void QGeoMapWidget::requestTiles() {
    if (width() <= 0 || height() <= 0)
        return;
    const int z = d->tileZoom();
    const int n = 1 << z;
    const double scale = std::pow(2.0, d->zoom - z);
    const QPointF topLeft = (project(d->center, d->zoom) - QPointF(width() / 2.0, height() / 2.0)) / scale;
    const int x0 = static_cast<int>(std::floor(topLeft.x() / kTileSize));
    const int x1 = static_cast<int>(std::floor((topLeft.x() + width() / scale) / kTileSize));
    const int y0 = std::max(0, static_cast<int>(std::floor(topLeft.y() / kTileSize)));
    const int y1 = std::min(n - 1, static_cast<int>(std::floor((topLeft.y() + height() / scale) / kTileSize)));
    std::set<TileKey> visible;
    for (int x = x0; x <= x1 && x - x0 <= n; ++x)
        for (int y = y0; y <= y1; ++y)
            visible.insert(TileKey{z, wrapIndex(x, n), y});
    for (const TileKey &key : visible) {
        auto cached = d->tiles.find(key);
        if (cached != d->tiles.end()) {
            cached->second.used = ++d->clock;
            continue;
        }
        if (d->pending.count(key) || d->failed.count(key))
            continue;
        const QString relative = QStringLiteral("/%1/%2/%3").arg(key.z).arg(key.x).arg(key.y);
        QImage image;
        for (const QString &directory : {d->offlineDirectory, d->cacheDirectory}) {
            if (directory.isEmpty() || !image.isNull())
                continue;
            for (const char *extension : {".png", ".jpg", ".jpeg"}) {
                const QString path = directory + relative + QLatin1String(extension);
                if (QFileInfo::exists(path) && image.load(path))
                    break;
            }
        }
        if (!image.isNull()) {
            d->tiles[key] = Tile{image, ++d->clock};
            continue;
        }
        if (!d->network || d->urlTemplate.isEmpty() || static_cast<int>(d->pending.size()) >= kMaxRequests)
            continue;
        QString url = d->urlTemplate;
        url.replace(QStringLiteral("{z}"), QString::number(key.z));
        url.replace(QStringLiteral("{x}"), QString::number(key.x));
        url.replace(QStringLiteral("{y}"), QString::number(key.y));
        url.replace(QStringLiteral("{s}"), QString(QChar(static_cast<char16_t>(u'a' + (key.x + key.y) % 3))));
        if (!d->manager)
            d->manager = new QNetworkAccessManager(this);
        QNetworkRequest request{QUrl(url)};
        request.setRawHeader("User-Agent", d->userAgent.toUtf8());
        QNetworkReply *reply = d->manager->get(request);
        d->pending[key] = reply;
        connect(reply, &QNetworkReply::finished, this, [this, key, reply] {
            reply->deleteLater();
            d->pending.erase(key);
            const QByteArray data = reply->readAll();
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            QImage tile;
            if (reply->error() == QNetworkReply::NoError && status < 400)
                tile = QImage::fromData(data);
            if (tile.isNull()) {
                d->failed.insert(key);
            } else {
                d->tiles[key] = Tile{tile, ++d->clock};
                if (!d->cacheDirectory.isEmpty()) {
                    const QString folder = d->cacheDirectory + QStringLiteral("/%1/%2").arg(key.z).arg(key.x);
                    QDir().mkpath(folder);
                    const bool jpeg = data.startsWith("\xff\xd8");
                    QFile file(folder + QStringLiteral("/%1").arg(key.y) +
                               (jpeg ? QStringLiteral(".jpg") : QStringLiteral(".png")));
                    if (file.open(QIODevice::WriteOnly))
                        file.write(data);
                }
            }
            update();
            if (d->pending.empty())
                emit tilesLoaded();
        });
    }
    // Keep memory bounded: drop the tiles used longest ago that are not on screen.
    if (d->tiles.size() > kMaxCachedTiles) {
        std::vector<std::pair<quint64, TileKey>> order;
        for (const auto &entry : d->tiles) {
            if (!visible.count(entry.first))
                order.emplace_back(entry.second.used, entry.first);
        }
        std::sort(order.begin(), order.end(),
                  [](const std::pair<quint64, TileKey> &a, const std::pair<quint64, TileKey> &b) {
                      return a.first < b.first;
                  });
        for (std::size_t i = 0; i < order.size() && d->tiles.size() > kMaxCachedTiles; ++i)
            d->tiles.erase(order[i].second);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Drawing

/*!
    \reimp
*/
void QGeoMapWidget::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    requestTiles();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.fillRect(rect(), QColor(229, 227, 223));
    const int z = d->tileZoom();
    const int n = 1 << z;
    const double scale = std::pow(2.0, d->zoom - z);
    const double tileOnScreen = kTileSize * scale;
    const QPointF topLeft = project(d->center, d->zoom) - QPointF(width() / 2.0, height() / 2.0);
    const int x0 = static_cast<int>(std::floor(topLeft.x() / tileOnScreen));
    const int x1 = static_cast<int>(std::floor((topLeft.x() + width()) / tileOnScreen));
    const int y0 = std::max(0, static_cast<int>(std::floor(topLeft.y() / tileOnScreen)));
    const int y1 = std::min(n - 1, static_cast<int>(std::floor((topLeft.y() + height()) / tileOnScreen)));
    for (int x = x0; x <= x1 && x - x0 <= n; ++x) {
        for (int y = y0; y <= y1; ++y) {
            const QRectF target(x * tileOnScreen - topLeft.x(), y * tileOnScreen - topLeft.y(), tileOnScreen,
                                tileOnScreen);
            const int wx = wrapIndex(x, n);
            const auto it = d->tiles.find(TileKey{z, wx, y});
            if (it != d->tiles.end()) {
                painter.drawImage(target, it->second.image);
                continue;
            }
            // Until the tile arrives, a part of a tile of a lower level that is in memory stands in for it.
            for (int k = 1; k <= 6 && k <= z; ++k) {
                const auto parent = d->tiles.find(TileKey{z - k, wx >> k, y >> k});
                if (parent == d->tiles.end())
                    continue;
                const QImage &image = parent->second.image;
                const double part = static_cast<double>(image.width()) / (1 << k);
                const QRectF source((wx & ((1 << k) - 1)) * part, (y & ((1 << k) - 1)) * part, part, part);
                painter.drawImage(target, image, source);
                break;
            }
        }
    }

    // Shapes first, then markers.
    const double size = worldSize(d->zoom);
    for (const auto &entry : d->items) {
        const Item &item = entry.second;
        if (!item.visible)
            continue;
        if (item.kind == ItemKind::Polyline) {
            const QPolygonF line = screenPoints(this, QGeoPath(item.shape).path(), size);
            QPen pen(item.color, item.width);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(pen);
            painter.setBrush(Qt::NoBrush);
            painter.drawPolyline(line);
        } else if (item.kind == ItemKind::Polygon || item.kind == ItemKind::Circle) {
            QPainterPath path;
            path.setFillRule(Qt::OddEvenFill);
            const QList<QGeoCoordinate> outline = item.kind == ItemKind::Circle ? circlePoints(QGeoCircle(item.shape))
                                                                                : QGeoPolygon(item.shape).perimeter();
            path.addPolygon(screenPoints(this, outline, size));
            path.closeSubpath();
            if (item.kind == ItemKind::Polygon) {
                const QGeoPolygon polygon(item.shape);
                for (qsizetype h = 0; h < polygon.holesCount(); ++h) {
                    path.addPolygon(screenPoints(this, polygon.holePath(h), size));
                    path.closeSubpath();
                }
            }
            painter.setPen(item.width > 0 ? QPen(item.color, item.width) : QPen(Qt::NoPen));
            painter.setBrush(item.fill);
            painter.drawPath(path);
        }
    }
    const QFontMetrics metrics(font());
    for (const auto &entry : d->items) {
        const Item &item = entry.second;
        if (!item.visible || (item.kind != ItemKind::Marker && item.kind != ItemKind::Icon))
            continue;
        const QPointF p = fromCoordinate(item.coordinate, false);
        if (!std::isfinite(p.x()) || p.x() < -100 || p.y() < -100 || p.x() > width() + 100 || p.y() > height() + 100)
            continue;
        double labelX = p.x() + 10;
        if (item.kind == ItemKind::Marker) {
            painter.setPen(QPen(Qt::white, 2));
            painter.setBrush(item.color);
            painter.drawEllipse(p, 7, 7);
        } else {
            const QPointF origin = p - item.anchor;
            painter.drawImage(origin, item.icon);
            labelX = origin.x() + item.icon.width() + 3;
        }
        if (!item.label.isEmpty()) {
            const QRectF box(labelX, p.y() - metrics.height() / 2.0 - 2, metrics.horizontalAdvance(item.label) + 8,
                             metrics.height() + 4);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 220));
            painter.drawRoundedRect(box, 3, 3);
            painter.setPen(Qt::black);
            painter.drawText(box, Qt::AlignCenter, item.label);
        }
    }

    // The copyright of the tiles and the scale.
    if (!d->copyright.isEmpty()) {
        const int w = metrics.horizontalAdvance(d->copyright) + 8;
        const QRectF box(width() - w, height() - metrics.height() - 4, w, metrics.height() + 4);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 200));
        painter.drawRect(box);
        painter.setPen(QColor(50, 50, 50));
        painter.drawText(box, Qt::AlignCenter, d->copyright);
    }
    if (d->scaleBar) {
        const double metresPerPixel =
            std::cos(d->center.latitude() * kPi / 180.0) * 2.0 * kPi * kEarthRadius / worldSize(d->zoom);
        const double target = metresPerPixel * 100.0;
        const double magnitude = std::pow(10.0, std::floor(std::log10(target)));
        double nice = magnitude;
        for (double f : {2.0, 5.0, 10.0}) {
            if (f * magnitude <= target)
                nice = f * magnitude;
        }
        const double pixels = nice / metresPerPixel;
        const QString text =
            nice >= 1000.0 ? QStringLiteral("%1 km").arg(nice / 1000.0) : QStringLiteral("%1 m").arg(nice);
        const QPointF origin(10, height() - 12);
        painter.setPen(QPen(QColor(40, 40, 40), 2));
        painter.drawLine(origin, origin + QPointF(pixels, 0));
        painter.drawLine(origin, origin + QPointF(0, -6));
        painter.drawLine(origin + QPointF(pixels, 0), origin + QPointF(pixels, -6));
        painter.drawText(origin + QPointF(4, -6), text);
    }
}

/*!
    \reimp
*/
void QGeoMapWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    update();
}

// ---------------------------------------------------------------------------------------------------------------
// Interaction

void QGeoMapWidget::zoomAround(qreal level, const QPointF &anchor) {
    const QGeoCoordinate under = toCoordinate(anchor, false);
    setZoomLevel(level);
    const QPointF c = project(under, d->zoom) - (anchor - QPointF(width() / 2.0, height() / 2.0));
    setCenter(unproject(c, d->zoom));
}

/*!
    \reimp
*/
void QGeoMapWidget::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    d->pressed = true;
    d->dragged = false;
    d->pressPosition = event->position();
    d->lastPosition = event->position();
    event->accept();
}

/*!
    \reimp
*/
void QGeoMapWidget::mouseMoveEvent(QMouseEvent *event) {
    if (!d->pressed) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    const QPointF delta = event->position() - d->lastPosition;
    d->lastPosition = event->position();
    if ((event->position() - d->pressPosition).manhattanLength() > 3)
        d->dragged = true;
    if (d->dragged && d->interactive)
        pan(static_cast<int>(std::lround(-delta.x())), static_cast<int>(std::lround(-delta.y())));
    event->accept();
}

/*!
    \reimp
*/
void QGeoMapWidget::mouseReleaseEvent(QMouseEvent *event) {
    if (!d->pressed || event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    d->pressed = false;
    if (!d->dragged) {
        const int id = itemAt(event->position());
        if (id)
            emit itemClicked(id);
        const QGeoCoordinate coordinate = toCoordinate(event->position());
        if (coordinate.isValid())
            emit clicked(coordinate);
    }
    event->accept();
}

/*!
    \reimp
*/
void QGeoMapWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (d->interactive && event->button() == Qt::LeftButton)
        zoomAround(std::floor(d->zoom + 1.0), event->position());
    event->accept();
}

/*!
    \reimp
*/
void QGeoMapWidget::wheelEvent(QWheelEvent *event) {
    if (!d->interactive) {
        event->ignore();
        return;
    }
    const double steps = event->angleDelta().y() / 120.0;
    if (steps != 0.0)
        zoomAround(d->zoom + steps * 0.5, event->position());
    event->accept();
}

/*!
    \reimp
*/
void QGeoMapWidget::keyPressEvent(QKeyEvent *event) {
    if (!d->interactive) {
        QWidget::keyPressEvent(event);
        return;
    }
    switch (event->key()) {
    case Qt::Key_Left:
        pan(-64, 0);
        break;
    case Qt::Key_Right:
        pan(64, 0);
        break;
    case Qt::Key_Up:
        pan(0, -64);
        break;
    case Qt::Key_Down:
        pan(0, 64);
        break;
    case Qt::Key_Plus:
    case Qt::Key_Equal:
        setZoomLevel(std::floor(d->zoom + 1.0));
        break;
    case Qt::Key_Minus:
        setZoomLevel(std::ceil(d->zoom - 1.0));
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

/*!
    \fn void QGeoMapWidget::centerChanged(const QGeoCoordinate &center)

    This signal is emitted when the centre of the map changes to \a center.
*/

/*!
    \fn void QGeoMapWidget::zoomLevelChanged(qreal zoomLevel)

    This signal is emitted when the zoom level changes to \a zoomLevel.
*/

/*!
    \fn void QGeoMapWidget::clicked(const QGeoCoordinate &coordinate)

    This signal is emitted when the user clicks the map without dragging it, at \a coordinate.
*/

/*!
    \fn void QGeoMapWidget::itemClicked(int id)

    This signal is emitted when the user clicks the item \a id, before clicked().
*/

/*!
    \fn void QGeoMapWidget::tileSourceChanged()

    This signal is emitted when the tile URL template or the offline directory changes.
*/

/*!
    \fn void QGeoMapWidget::tilesLoaded()

    This signal is emitted when the last tile being downloaded has arrived or failed.
*/

#include "moc_qgeomapwidget.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
