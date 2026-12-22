// MIT License - see LICENSE
#include "qdeclarativelocation_p.h"

#include "qgeotiledmap_p.h"

#include <QtCore/qtimer.h>
#include <QtGui/qevent.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtLocation/qgeocodingmanager.h>
#include <QtLocation/qgeoroutingmanager.h>

#include <algorithm>
#include <cmath>
#include <limits>

using QtLocationPrivate::kMaxLatitude;
using QtLocationPrivate::project;
using QtLocationPrivate::unproject;
using QtLocationPrivate::worldSize;

namespace {

const QString kOsm = QStringLiteral("osm");
const QString kItemsOverlay = QStringLiteral("itemsoverlay");

// A tile server address as the osm plugin takes it: a template with %z, %x and %y (or {z}, {x} and {y}), or the
// address of a server whose tiles are at <address>/<z>/<x>/<y>.png.
QString tileTemplate(QString host) {
    host.replace(QStringLiteral("%z"), QStringLiteral("{z}"));
    host.replace(QStringLiteral("%x"), QStringLiteral("{x}"));
    host.replace(QStringLiteral("%y"), QStringLiteral("{y}"));
    if (host.contains(QStringLiteral("{z}")))
        return host;
    if (!host.endsWith(QLatin1Char('/')))
        host += QLatin1Char('/');
    return host + QStringLiteral("{z}/{x}/{y}.png");
}

bool supports(int provided, int wanted) {
    if (wanted == -1)
        return provided != 0;
    return (provided & wanted) == wanted;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// Plugin

QDeclarativeGeoServiceProvider::QDeclarativeGeoServiceProvider(QObject *parent) : QObject(parent) {}

QDeclarativeGeoServiceProvider::~QDeclarativeGeoServiceProvider() = default;

void QDeclarativeGeoServiceProvider::componentComplete() {
    m_complete = true;
    attach();
}

void QDeclarativeGeoServiceProvider::setName(const QString &name) {
    if (name == m_name)
        return;
    m_name = name;
    emit nameChanged(name);
    if (m_complete)
        attach();
}

void QDeclarativeGeoServiceProvider::setPreferred(const QStringList &preferred) {
    if (preferred == m_preferred)
        return;
    m_preferred = preferred;
    emit preferredChanged(preferred);
    if (m_complete && m_name.isEmpty())
        attach();
}

void QDeclarativeGeoServiceProvider::setAllowExperimental(bool allow) {
    if (allow == m_experimental)
        return;
    m_experimental = allow;
    emit allowExperimentalChanged(allow);
    if (m_complete)
        attach();
}

void QDeclarativeGeoServiceProvider::setLocales(const QStringList &locales) {
    if (locales == m_locales)
        return;
    m_locales = locales;
    if (m_provider && !locales.isEmpty())
        m_provider->setLocale(QLocale(locales.first()));
    emit localesChanged();
}

QStringList QDeclarativeGeoServiceProvider::availableServiceProviders() const {
    QStringList names = QGeoServiceProvider::availableServiceProviders();
    if (!names.contains(kItemsOverlay))
        names.append(kItemsOverlay);
    return names;
}

QQmlListProperty<QDeclarativePluginParameter> QDeclarativeGeoServiceProvider::parameters() {
    return QQmlListProperty<QDeclarativePluginParameter>(this, &m_parameters);
}

void QDeclarativeGeoServiceProvider::attach() {
    m_provider.reset();
    m_mappingOnly = false;
    QString name = m_name;
    if (name.isEmpty()) {
        const QStringList available = availableServiceProviders();
        for (const QString &p : m_preferred) {
            if (available.contains(p)) {
                name = p;
                break;
            }
        }
        if (name.isEmpty())
            return;
        m_name = name;
        emit nameChanged(name);
    }
    if (name == kItemsOverlay) {
        m_mappingOnly = true;
    } else {
        m_provider = std::make_unique<QGeoServiceProvider>(name, parameterMap(), m_experimental);
        if (!m_locales.isEmpty())
            m_provider->setLocale(QLocale(m_locales.first()));
    }
    emit attached();
}

bool QDeclarativeGeoServiceProvider::supportsRouting(int features) const {
    return m_provider && supports(static_cast<int>(m_provider->routingFeatures().toInt()), features);
}

bool QDeclarativeGeoServiceProvider::supportsGeocoding(int features) const {
    return m_provider && supports(static_cast<int>(m_provider->geocodingFeatures().toInt()), features);
}

bool QDeclarativeGeoServiceProvider::supportsMapping(int features) const {
    // Nt draws the tiles of the osm plugin, from the network or from disk, and the items of itemsoverlay.
    int provided = 0;
    if (m_name == kOsm)
        provided = OnlineMappingFeature | OfflineMappingFeature;
    else if (m_name == kItemsOverlay)
        provided = OfflineMappingFeature;
    return isAttached() && supports(provided, features);
}

bool QDeclarativeGeoServiceProvider::supportsPlaces(int features) const {
    return m_provider && supports(static_cast<int>(m_provider->placesFeatures().toInt()), features);
}

bool QDeclarativeGeoServiceProvider::supportsNavigation(int features) const {
    return m_provider && supports(static_cast<int>(m_provider->navigationFeatures().toInt()), features);
}

// ---------------------------------------------------------------------------------------------------------------
// Line properties

QDeclarativeMapLineProperties::QDeclarativeMapLineProperties(QObject *parent) : QObject(parent) {}

void QDeclarativeMapLineProperties::setWidth(qreal width) {
    if (qFuzzyCompare(width + 1, m_width + 1))
        return;
    m_width = width;
    emit widthChanged(width);
}

void QDeclarativeMapLineProperties::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    emit colorChanged(color);
}

// ---------------------------------------------------------------------------------------------------------------
// Map items

QDeclarativeGeoMapItemBase::QDeclarativeGeoMapItemBase(QQuickItem *parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
}

QDeclarativeGeoMapItemBase::~QDeclarativeGeoMapItemBase() = default;

void QDeclarativeGeoMapItemBase::setMap(QDeclarativeGeoMap *map) {
    if (map == m_map)
        return;
    m_map = map;
    emit mapChanged();
    relayout();
}

void QDeclarativeGeoMapItemBase::setAutoFadeIn(bool fadeIn) {
    if (fadeIn == m_autoFadeIn)
        return;
    m_autoFadeIn = fadeIn;
    emit autoFadeInChanged();
}

void QDeclarativeGeoMapItemBase::relayout() {
    if (m_map)
        updateGeometry();
}

QPolygonF QDeclarativeGeoMapItemBase::screenPolygon(const QList<QGeoCoordinate> &coordinates) const {
    QPolygonF out;
    if (!m_map)
        return out;
    const double size = worldSize(m_map->zoomLevel());
    for (const QGeoCoordinate &c : coordinates) {
        QPointF p = m_map->fromCoordinate(c, false);
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
            continue;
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

void QDeclarativeGeoMapItemBase::setScreenPaths(const QList<QPolygonF> &paths, qreal margin, bool closed) {
    m_closed = closed;
    QRectF box;
    for (const QPolygonF &p : paths)
        box = box.isNull() ? p.boundingRect() : box.united(p.boundingRect());
    if (paths.isEmpty() || box.isNull()) {
        m_paths.clear();
        setSize(QSizeF(0, 0));
        update();
        return;
    }
    box.adjust(-margin, -margin, margin, margin);
    m_paths.clear();
    for (const QPolygonF &p : paths)
        m_paths.append(p.translated(-box.topLeft()));
    setPosition(box.topLeft());
    setSize(box.size());
    update();
}

void QDeclarativeGeoMapItemBase::paint(QPainter *painter) {
    painter->setRenderHint(QPainter::Antialiasing);
    paintShape(painter, m_paths);
}

bool QDeclarativeGeoMapItemBase::contains(const QPointF &point) const {
    if (m_paths.isEmpty())
        return QQuickPaintedItem::contains(point);
    if (m_closed) {
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        for (const QPolygonF &p : m_paths) {
            path.addPolygon(p);
            path.closeSubpath();
        }
        return path.contains(point);
    }
    // Within a few pixels of a line.
    for (const QPolygonF &line : m_paths) {
        for (qsizetype i = 0; i + 1 < line.size(); ++i) {
            const QPointF a = line.at(i), b = line.at(i + 1);
            const QPointF ab = b - a;
            const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
            double t = len2 > 0 ? ((point.x() - a.x()) * ab.x() + (point.y() - a.y()) * ab.y()) / len2 : 0.0;
            t = qBound(0.0, t, 1.0);
            const QPointF q = a + ab * t;
            if (std::hypot(point.x() - q.x(), point.y() - q.y()) <= 4.0)
                return true;
        }
    }
    return false;
}

// MapCircle

QDeclarativeCircleMapItem::QDeclarativeCircleMapItem(QQuickItem *parent) : QDeclarativeGeoMapItemBase(parent) {
    connect(&m_border, &QDeclarativeMapLineProperties::widthChanged, this, [this] { relayout(); });
    connect(&m_border, &QDeclarativeMapLineProperties::colorChanged, this, [this] { update(); });
}

void QDeclarativeCircleMapItem::setCenter(const QGeoCoordinate &center) {
    if (center == m_circle.center())
        return;
    m_circle.setCenter(center);
    relayout();
    emit centerChanged(center);
}

void QDeclarativeCircleMapItem::setRadius(qreal radius) {
    if (qFuzzyCompare(radius + 1, m_circle.radius() + 1))
        return;
    m_circle.setRadius(radius);
    relayout();
    emit radiusChanged(radius);
}

void QDeclarativeCircleMapItem::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged(color);
}

void QDeclarativeCircleMapItem::updateGeometry() {
    QList<QPolygonF> paths;
    if (m_circle.center().isValid() && m_circle.radius() > 0) {
        QList<QGeoCoordinate> points;
        for (int i = 0; i < 128; ++i)
            points.append(m_circle.center().atDistanceAndAzimuth(m_circle.radius(), i * 360.0 / 128.0));
        paths.append(screenPolygon(points));
    }
    setScreenPaths(paths, m_border.width() / 2.0 + 1.0, true);
}

void QDeclarativeCircleMapItem::paintShape(QPainter *painter, const QList<QPolygonF> &paths) {
    painter->setPen(m_border.width() > 0 ? QPen(m_border.color(), m_border.width()) : QPen(Qt::NoPen));
    painter->setBrush(m_color);
    for (const QPolygonF &p : paths)
        painter->drawPolygon(p);
}

// MapRectangle

QDeclarativeRectangleMapItem::QDeclarativeRectangleMapItem(QQuickItem *parent) : QDeclarativeGeoMapItemBase(parent) {
    connect(&m_border, &QDeclarativeMapLineProperties::widthChanged, this, [this] { relayout(); });
    connect(&m_border, &QDeclarativeMapLineProperties::colorChanged, this, [this] { update(); });
}

void QDeclarativeRectangleMapItem::setTopLeft(const QGeoCoordinate &topLeft) {
    if (topLeft == m_topLeft)
        return;
    m_topLeft = topLeft;
    relayout();
    emit topLeftChanged(topLeft);
}

void QDeclarativeRectangleMapItem::setBottomRight(const QGeoCoordinate &bottomRight) {
    if (bottomRight == m_bottomRight)
        return;
    m_bottomRight = bottomRight;
    relayout();
    emit bottomRightChanged(bottomRight);
}

void QDeclarativeRectangleMapItem::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged(color);
}

void QDeclarativeRectangleMapItem::updateGeometry() {
    QList<QPolygonF> paths;
    if (m_topLeft.isValid() && m_bottomRight.isValid()) {
        // The edges of a rectangle of latitudes and longitudes are straight in Web Mercator.
        const QPolygonF corners = screenPolygon({m_topLeft, m_bottomRight});
        if (corners.size() == 2) {
            QPointF br = corners.at(1);
            if (br.x() < corners.at(0).x()) // across the date line, eastwards
                br.rx() += worldSize(quickMap()->zoomLevel());
            paths.append(QPolygonF(QRectF(corners.at(0), br)));
        }
    }
    setScreenPaths(paths, m_border.width() / 2.0 + 1.0, true);
}

void QDeclarativeRectangleMapItem::paintShape(QPainter *painter, const QList<QPolygonF> &paths) {
    painter->setPen(m_border.width() > 0 ? QPen(m_border.color(), m_border.width()) : QPen(Qt::NoPen));
    painter->setBrush(m_color);
    for (const QPolygonF &p : paths)
        painter->drawPolygon(p);
}

// MapPolyline

QDeclarativePolylineMapItem::QDeclarativePolylineMapItem(QQuickItem *parent) : QDeclarativeGeoMapItemBase(parent) {
    connect(&m_line, &QDeclarativeMapLineProperties::widthChanged, this, [this] { relayout(); });
    connect(&m_line, &QDeclarativeMapLineProperties::colorChanged, this, [this] { update(); });
}

void QDeclarativePolylineMapItem::changePath(const QGeoPath &path) {
    if (path.path() == m_path.path())
        return;
    m_path.setPath(path.path());
    relayout();
    emit pathChanged();
}

void QDeclarativePolylineMapItem::setPath(const QList<QGeoCoordinate> &path) { changePath(QGeoPath(path)); }

void QDeclarativePolylineMapItem::setPath(const QGeoPath &path) { changePath(path); }

void QDeclarativePolylineMapItem::addCoordinate(const QGeoCoordinate &coordinate) {
    QGeoPath p = m_path;
    p.addCoordinate(coordinate);
    changePath(p);
}

void QDeclarativePolylineMapItem::insertCoordinate(int index, const QGeoCoordinate &coordinate) {
    if (index < 0 || index > m_path.size())
        return;
    QGeoPath p = m_path;
    p.insertCoordinate(index, coordinate);
    changePath(p);
}

void QDeclarativePolylineMapItem::replaceCoordinate(int index, const QGeoCoordinate &coordinate) {
    if (index < 0 || index >= m_path.size())
        return;
    QGeoPath p = m_path;
    p.replaceCoordinate(index, coordinate);
    changePath(p);
}

QGeoCoordinate QDeclarativePolylineMapItem::coordinateAt(int index) const {
    return index >= 0 && index < m_path.size() ? m_path.coordinateAt(index) : QGeoCoordinate();
}

bool QDeclarativePolylineMapItem::containsCoordinate(const QGeoCoordinate &coordinate) {
    return m_path.containsCoordinate(coordinate);
}

void QDeclarativePolylineMapItem::removeCoordinate(const QGeoCoordinate &coordinate) {
    QGeoPath p = m_path;
    p.removeCoordinate(coordinate);
    changePath(p);
}

void QDeclarativePolylineMapItem::removeCoordinate(int index) {
    if (index < 0 || index >= m_path.size())
        return;
    QGeoPath p = m_path;
    p.removeCoordinate(static_cast<qsizetype>(index));
    changePath(p);
}

void QDeclarativePolylineMapItem::updateGeometry() {
    QList<QPolygonF> paths;
    const QPolygonF line = screenPolygon(m_path.path());
    if (line.size() >= 2)
        paths.append(line);
    setScreenPaths(paths, m_line.width() / 2.0 + 1.0, false);
}

void QDeclarativePolylineMapItem::paintShape(QPainter *painter, const QList<QPolygonF> &paths) {
    if (m_line.width() <= 0)
        return;
    QPen pen(m_line.color(), m_line.width());
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    for (const QPolygonF &p : paths)
        painter->drawPolyline(p);
}

// MapRoute

QDeclarativeRouteMapItem::QDeclarativeRouteMapItem(QQuickItem *parent) : QDeclarativePolylineMapItem(parent) {}

void QDeclarativeRouteMapItem::setRoute(const QGeoRoute &route) {
    if (route == m_route)
        return;
    m_route = route;
    changePath(QGeoPath(route.path()));
    emit routeChanged();
}

// MapPolygon

QDeclarativePolygonMapItem::QDeclarativePolygonMapItem(QQuickItem *parent) : QDeclarativeGeoMapItemBase(parent) {
    connect(&m_border, &QDeclarativeMapLineProperties::widthChanged, this, [this] { relayout(); });
    connect(&m_border, &QDeclarativeMapLineProperties::colorChanged, this, [this] { update(); });
}

void QDeclarativePolygonMapItem::changePolygon(const QGeoPolygon &polygon) {
    m_polygon = polygon;
    relayout();
    emit pathChanged();
}

void QDeclarativePolygonMapItem::setPath(const QList<QGeoCoordinate> &path) {
    if (path == m_polygon.perimeter() && m_polygon.holesCount() == 0)
        return;
    changePolygon(QGeoPolygon(path));
}

void QDeclarativePolygonMapItem::setPath(const QGeoPolygon &polygon) { changePolygon(polygon); }

void QDeclarativePolygonMapItem::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged(color);
}

void QDeclarativePolygonMapItem::addCoordinate(const QGeoCoordinate &coordinate) {
    QGeoPolygon p = m_polygon;
    p.addCoordinate(coordinate);
    changePolygon(p);
}

void QDeclarativePolygonMapItem::removeCoordinate(const QGeoCoordinate &coordinate) {
    QGeoPolygon p = m_polygon;
    const qsizetype before = p.size();
    p.removeCoordinate(coordinate);
    if (p.size() != before)
        changePolygon(p);
}

void QDeclarativePolygonMapItem::updateGeometry() {
    QList<QPolygonF> paths;
    const QPolygonF outline = screenPolygon(m_polygon.perimeter());
    if (outline.size() >= 3) {
        paths.append(outline);
        for (qsizetype h = 0; h < m_polygon.holesCount(); ++h) {
            const QPolygonF hole = screenPolygon(m_polygon.holePath(h));
            if (hole.size() >= 3)
                paths.append(hole);
        }
    }
    setScreenPaths(paths, m_border.width() / 2.0 + 1.0, true);
}

void QDeclarativePolygonMapItem::paintShape(QPainter *painter, const QList<QPolygonF> &paths) {
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);
    for (const QPolygonF &p : paths) {
        path.addPolygon(p);
        path.closeSubpath();
    }
    painter->setPen(m_border.width() > 0 ? QPen(m_border.color(), m_border.width()) : QPen(Qt::NoPen));
    painter->setBrush(m_color);
    painter->drawPath(path);
}

// MapQuickItem

QDeclarativeGeoMapQuickItem::QDeclarativeGeoMapQuickItem(QQuickItem *parent) : QDeclarativeGeoMapItemBase(parent) {
    setTransformOrigin(QQuickItem::TopLeft);
}

void QDeclarativeGeoMapQuickItem::setCoordinate(const QGeoCoordinate &coordinate) {
    if (coordinate == m_coordinate)
        return;
    m_coordinate = coordinate;
    relayout();
    emit coordinateChanged();
}

void QDeclarativeGeoMapQuickItem::setAnchorPoint(const QPointF &anchor) {
    if (anchor == m_anchor)
        return;
    m_anchor = anchor;
    relayout();
    emit anchorPointChanged();
}

void QDeclarativeGeoMapQuickItem::setZoomLevel(qreal zoomLevel) {
    if (qFuzzyCompare(zoomLevel + 1, m_zoomLevel + 1))
        return;
    m_zoomLevel = zoomLevel;
    relayout();
    emit zoomLevelChanged();
}

void QDeclarativeGeoMapQuickItem::setSourceItem(QQuickItem *item) {
    if (item == m_source)
        return;
    if (m_source) {
        m_source->disconnect(this);
        m_source->setParentItem(nullptr);
    }
    m_source = item;
    if (item) {
        item->setParentItem(this);
        item->setPosition(QPointF(0, 0));
        connect(item, &QQuickItem::widthChanged, this, [this] { relayout(); });
        connect(item, &QQuickItem::heightChanged, this, [this] { relayout(); });
    }
    relayout();
    emit sourceItemChanged();
}

QGeoShape QDeclarativeGeoMapQuickItem::geoShape() const {
    if (!quickMap() || width() <= 0 || height() <= 0)
        return QGeoRectangle(m_coordinate, m_coordinate);
    const QGeoCoordinate tl = quickMap()->toCoordinate(position(), false);
    const QGeoCoordinate br =
        quickMap()->toCoordinate(position() + QPointF(width() * scale(), height() * scale()), false);
    return QGeoRectangle(tl, br);
}

void QDeclarativeGeoMapQuickItem::updateGeometry() {
    const QSizeF size = m_source ? QSizeF(m_source->width(), m_source->height()) : QSizeF(0, 0);
    const qreal s = m_zoomLevel > 0 && quickMap() ? std::pow(2.0, quickMap()->zoomLevel() - m_zoomLevel) : 1.0;
    setScale(s);
    setSize(size);
    const QPointF p = quickMap() ? quickMap()->fromCoordinate(m_coordinate, false) : QPointF(qQNaN(), qQNaN());
    if (!std::isfinite(p.x()) || !std::isfinite(p.y())) {
        setPosition(QPointF(-size.width() * s - 10000, -size.height() * s - 10000));
        return;
    }
    setPosition(p - m_anchor * s);
}

// ---------------------------------------------------------------------------------------------------------------
// Map

QDeclarativeGeoMap::QDeclarativeGeoMap(QQuickItem *parent)
    : QQuickPaintedItem(parent), m_tiles(std::make_unique<QtLocationPrivate::TiledMap>(this)) {
    setClip(true);
    setAntialiasing(true);
    m_tiles->changed = [this] { update(); };
    m_tiles->loaded = [this] { emit tilesLoaded(); };
    m_tiles->fetcher.urlTemplate.clear();
}

QDeclarativeGeoMap::~QDeclarativeGeoMap() {
    // The plugin may be a child, destroyed after this part of the map.
    if (m_plugin)
        m_plugin->disconnect(this);
    m_tiles->fetcher.abortAll();
}

void QDeclarativeGeoMap::componentComplete() {
    QQuickPaintedItem::componentComplete();
    setupTiles();
}

void QDeclarativeGeoMap::setPlugin(QDeclarativeGeoServiceProvider *plugin) {
    if (plugin == m_plugin)
        return;
    if (m_plugin)
        m_plugin->disconnect(this);
    m_plugin = plugin;
    if (plugin) {
        connect(plugin, &QDeclarativeGeoServiceProvider::attached, this, [this] { setupTiles(); });
        connect(plugin, &QObject::destroyed, this, [this] {
            m_plugin = nullptr;
            setupTiles();
        });
    }
    setupTiles();
    emit pluginChanged(plugin);
}

void QDeclarativeGeoMap::setupTiles() {
    QtLocationPrivate::TileFetcher &f = m_tiles->fetcher;
    f.abortAll();
    m_tiles->clear();
    QGeoServiceProvider::Error error = QGeoServiceProvider::NoError;
    QString errorString;
    bool ready = false;
    m_drawTiles = false;
    f.urlTemplate.clear();
    f.offlineDirectory.clear();
    f.cacheDirectory.clear();
    m_copyright.clear();
    if (m_plugin && m_plugin->isAttached()) {
        const QString name = m_plugin->name();
        const QVariantMap p = m_plugin->parameterMap();
        const auto param = [&p](const char *key) { return p.value(QString::fromLatin1(key)).toString(); };
        QString host = param("osm.mapping.custom.host");
        if (host.isEmpty())
            host = param("osm.mapping.host");
        if (name == kItemsOverlay) {
            ready = true;
        } else if (name == kOsm || !host.isEmpty()) {
            ready = true;
            m_drawTiles = true;
            f.urlTemplate =
                host.isEmpty() ? QStringLiteral("https://tile.openstreetmap.org/{z}/{x}/{y}.png") : tileTemplate(host);
            f.offlineDirectory = param("osm.mapping.offline.directory");
            f.cacheDirectory = param("osm.mapping.cache.directory");
            const QString agent = param("osm.useragent");
            f.userAgent = agent.isEmpty() ? QStringLiteral("Nt Location based application") : agent;
            const QVariant network = p.value(QStringLiteral("nt.mapping.network"));
            f.networkEnabled = !network.isValid() || network.toBool();
            m_copyright = p.contains(QStringLiteral("osm.mapping.copyright"))
                              ? param("osm.mapping.copyright")
                              : QStringLiteral("© OpenStreetMap contributors");
        } else {
            error = QGeoServiceProvider::NotSupportedError;
            errorString = QStringLiteral("The plugin %1 does not draw maps in Nt").arg(name);
        }
    }
    if (error != m_error || errorString != m_errorString) {
        m_error = error;
        m_errorString = errorString;
        emit errorChanged();
    }
    setReady(ready);
    viewChanged();
}

void QDeclarativeGeoMap::setReady(bool ready) {
    if (ready == m_ready)
        return;
    m_ready = ready;
    emit mapReadyChanged(ready);
}

void QDeclarativeGeoMap::setCenter(const QGeoCoordinate &center) {
    if (!center.isValid())
        return;
    double lon = std::fmod(center.longitude() + 180.0, 360.0);
    if (lon < 0)
        lon += 360.0;
    const QGeoCoordinate c(qBound(-kMaxLatitude, center.latitude(), kMaxLatitude), lon - 180.0);
    if (c == m_center)
        return;
    m_center = c;
    viewChanged();
    emit centerChanged(c);
}

void QDeclarativeGeoMap::setZoomLevel(qreal level) {
    level = qBound(m_minimumZoom, level, m_maximumZoom);
    if (qFuzzyCompare(level + 1, m_zoom + 1))
        return;
    m_zoom = level;
    viewChanged();
    emit zoomLevelChanged(level);
}

void QDeclarativeGeoMap::setMinimumZoomLevel(qreal level) {
    level = qBound(0.0, level, m_maximumZoom);
    if (qFuzzyCompare(level + 1, m_minimumZoom + 1))
        return;
    m_minimumZoom = level;
    emit minimumZoomLevelChanged(level);
    setZoomLevel(m_zoom);
}

void QDeclarativeGeoMap::setMaximumZoomLevel(qreal level) {
    level = qBound(m_minimumZoom, level, 30.0);
    if (qFuzzyCompare(level + 1, m_maximumZoom + 1))
        return;
    m_maximumZoom = level;
    emit maximumZoomLevelChanged(level);
    setZoomLevel(m_zoom);
}

void QDeclarativeGeoMap::setColor(const QColor &color) {
    if (color == m_color)
        return;
    m_color = color;
    update();
    emit colorChanged(color);
}

void QDeclarativeGeoMap::setCopyrightsVisible(bool visible) {
    if (visible == m_copyrightsVisible)
        return;
    m_copyrightsVisible = visible;
    update();
    emit copyrightsVisibleChanged(visible);
}

QGeoShape QDeclarativeGeoMap::visibleRegion() const {
    const QGeoCoordinate topLeft = toCoordinate(QPointF(0, 0), false);
    const QGeoCoordinate bottomRight = toCoordinate(QPointF(width(), height()), false);
    if (width() >= worldSize(m_zoom))
        return QGeoRectangle(QGeoCoordinate(topLeft.latitude(), -180.0), QGeoCoordinate(bottomRight.latitude(), 180.0));
    return QGeoRectangle(topLeft, bottomRight);
}

void QDeclarativeGeoMap::setVisibleRegion(const QGeoShape &shape) { fitViewportToGeoShape(shape, 0); }

QVariantList QDeclarativeGeoMap::mapItems() const {
    QVariantList out;
    for (const auto &item : m_items) {
        if (item)
            out.append(QVariant::fromValue(static_cast<QObject *>(item.data())));
    }
    return out;
}

int QDeclarativeGeoMap::pendingTiles() const { return m_tiles->fetcher.pendingCount(); }

QPointF QDeclarativeGeoMap::fromCoordinate(const QGeoCoordinate &coordinate, bool clipToViewPort) const {
    if (!coordinate.isValid())
        return QPointF(qQNaN(), qQNaN());
    const QPointF c = project(m_center, m_zoom);
    QPointF p = project(coordinate, m_zoom);
    const double size = worldSize(m_zoom);
    // The copy of the world nearest to the centre.
    while (p.x() - c.x() > size / 2.0)
        p.rx() -= size;
    while (c.x() - p.x() > size / 2.0)
        p.rx() += size;
    const QPointF screen = p - c + QPointF(width() / 2.0, height() / 2.0);
    if (clipToViewPort && !QRectF(0, 0, width(), height()).contains(screen))
        return QPointF(qQNaN(), qQNaN());
    return screen;
}

QGeoCoordinate QDeclarativeGeoMap::toCoordinate(const QPointF &position, bool clipToViewPort) const {
    if (clipToViewPort && !QRectF(0, 0, width(), height()).contains(position))
        return QGeoCoordinate();
    const QPointF c = project(m_center, m_zoom);
    return unproject(c + position - QPointF(width() / 2.0, height() / 2.0), m_zoom);
}

void QDeclarativeGeoMap::pan(int dx, int dy) {
    const QPointF c = project(m_center, m_zoom) + QPointF(dx, dy);
    setCenter(unproject(c, m_zoom));
}

void QDeclarativeGeoMap::alignCoordinateToPoint(const QGeoCoordinate &coordinate, const QPointF &point) {
    if (!coordinate.isValid())
        return;
    const QPointF c = project(coordinate, m_zoom) - (point - QPointF(width() / 2.0, height() / 2.0));
    setCenter(unproject(c, m_zoom));
}

void QDeclarativeGeoMap::zoomAround(qreal level, const QPointF &anchor) {
    const QGeoCoordinate under = toCoordinate(anchor, false);
    setZoomLevel(level);
    alignCoordinateToPoint(under, anchor);
}

void QDeclarativeGeoMap::fitViewportToGeoShape(const QGeoShape &shape, const QVariant &margins) {
    if (!shape.isValid())
        return;
    QMarginsF m(10, 10, 10, 10);
    if (margins.isValid()) {
        if (margins.canConvert<double>() && margins.metaType().id() != QMetaType::QVariantMap) {
            const double v = margins.toDouble();
            m = QMarginsF(v, v, v, v);
        } else {
            const QVariantMap map = margins.toMap();
            m = QMarginsF(
                map.value(QStringLiteral("left"), 10).toDouble(), map.value(QStringLiteral("top"), 10).toDouble(),
                map.value(QStringLiteral("right"), 10).toDouble(), map.value(QStringLiteral("bottom"), 10).toDouble());
        }
    }
    const QGeoRectangle box = shape.boundingGeoRectangle();
    const QPointF tl = project(box.topLeft(), 0);
    const QPointF br = project(box.bottomRight(), 0);
    double w = br.x() - tl.x();
    if (w < 0)
        w += worldSize(0);
    const double h = br.y() - tl.y();
    const double availableWidth = std::max(1.0, width() - m.left() - m.right());
    const double availableHeight = std::max(1.0, height() - m.top() - m.bottom());
    double level = m_zoom;
    if (w > 1e-9 || h > 1e-9) {
        const double sx = w > 1e-9 ? availableWidth / w : std::numeric_limits<double>::infinity();
        const double sy = h > 1e-9 ? availableHeight / h : std::numeric_limits<double>::infinity();
        level = std::log2(std::min(sx, sy));
    }
    setZoomLevel(level);
    QPointF middle((tl.x() + tl.x() + w) / 2.0, (tl.y() + br.y()) / 2.0);
    middle *= std::pow(2.0, m_zoom);
    middle += QPointF((m.right() - m.left()) / 2.0, (m.bottom() - m.top()) / 2.0);
    setCenter(unproject(middle, m_zoom));
}

void QDeclarativeGeoMap::fitViewportToMapItems(const QVariantList &items) {
    QList<QDeclarativeGeoMapItemBase *> chosen;
    if (items.isEmpty()) {
        for (const auto &item : m_items)
            if (item)
                chosen.append(item);
    } else {
        for (const QVariant &v : items)
            if (auto *item = qobject_cast<QDeclarativeGeoMapItemBase *>(v.value<QObject *>()))
                chosen.append(item);
    }
    QGeoRectangle box;
    bool any = false;
    for (QDeclarativeGeoMapItemBase *item : chosen) {
        if (!item)
            continue;
        // An item placed at a coordinate counts as that point: its size on screen depends on the zoom being chosen.
        const auto *quickItem = qobject_cast<QDeclarativeGeoMapQuickItem *>(item);
        const QGeoShape s =
            quickItem ? QGeoRectangle(quickItem->coordinate(), quickItem->coordinate()) : item->geoShape();
        if (!s.isValid())
            continue;
        const QGeoRectangle r = s.boundingGeoRectangle();
        box = any ? box.united(r) : r;
        any = true;
    }
    if (any)
        fitViewportToGeoShape(box, QVariant());
}

void QDeclarativeGeoMap::fitViewportToVisibleMapItems() {
    QVariantList items;
    for (const auto &item : m_items)
        if (item && item->isVisible())
            items.append(QVariant::fromValue(static_cast<QObject *>(item.data())));
    if (!items.isEmpty())
        fitViewportToMapItems(items);
}

void QDeclarativeGeoMap::addMapItem(QDeclarativeGeoMapItemBase *item) {
    if (!item)
        return;
    if (item->parentItem() != this)
        item->setParentItem(this); // itemChange() adds it
    else if (!m_items.contains(item)) {
        m_items.append(item);
        item->setMap(this);
        emit mapItemsChanged();
    }
}

void QDeclarativeGeoMap::removeMapItem(QDeclarativeGeoMapItemBase *item) {
    if (!item || !m_items.contains(item))
        return;
    item->setParentItem(nullptr); // itemChange() removes it
}

void QDeclarativeGeoMap::clearMapItems() {
    const QList<QPointer<QDeclarativeGeoMapItemBase>> items = m_items;
    for (const auto &item : items)
        if (item)
            item->setParentItem(nullptr);
    m_items.clear();
}

void QDeclarativeGeoMap::clearData() {
    m_tiles->clear();
    update();
}

void QDeclarativeGeoMap::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickPaintedItem::itemChange(change, value);
    auto *item = qobject_cast<QDeclarativeGeoMapItemBase *>(value.item);
    if (!item)
        return;
    if (change == ItemChildAddedChange && !m_items.contains(item)) {
        m_items.append(item);
        item->setMap(this);
        emit mapItemsChanged();
    } else if (change == ItemChildRemovedChange && m_items.contains(item)) {
        m_items.removeAll(item);
        item->setMap(nullptr);
        emit mapItemsChanged();
    }
}

void QDeclarativeGeoMap::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        viewChanged();
}

void QDeclarativeGeoMap::viewChanged() {
    for (const auto &item : std::as_const(m_items))
        if (item)
            item->updateGeometry();
    update();
    emit visibleRegionChanged();
}

void QDeclarativeGeoMap::paint(QPainter *painter) {
    const QSizeF size(width(), height());
    painter->fillRect(QRectF(QPointF(0, 0), size), m_color);
    if (m_drawTiles) {
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        m_tiles->requestVisible(m_center, m_zoom, size);
        m_tiles->draw(*painter, m_center, m_zoom, size);
    }
    if (m_copyrightsVisible && !m_copyright.isEmpty()) {
        const QFontMetrics metrics(painter->font());
        const int w = metrics.horizontalAdvance(m_copyright) + 8;
        const QRectF box(size.width() - w, size.height() - metrics.height() - 4, w, metrics.height() + 4);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(255, 255, 255, 200));
        painter->drawRect(box);
        painter->setPen(QColor(50, 50, 50));
        painter->drawText(box, Qt::AlignCenter, m_copyright);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// MapView

QDeclarativeGeoMapView::QDeclarativeGeoMapView(QQuickItem *parent)
    : QQuickItem(parent), m_map(new QDeclarativeGeoMap(this)) {
    setAcceptedMouseButtons(Qt::LeftButton);
    setClip(true);
    connect(m_map, &QDeclarativeGeoMap::minimumZoomLevelChanged, this, [this] { emit minimumZoomLevelChanged(); });
    connect(m_map, &QDeclarativeGeoMap::maximumZoomLevelChanged, this, [this] { emit maximumZoomLevelChanged(); });
}

qreal QDeclarativeGeoMapView::minimumZoomLevel() const { return m_map->minimumZoomLevel(); }

void QDeclarativeGeoMapView::setMinimumZoomLevel(qreal level) { m_map->setMinimumZoomLevel(level); }

qreal QDeclarativeGeoMapView::maximumZoomLevel() const { return m_map->maximumZoomLevel(); }

void QDeclarativeGeoMapView::setMaximumZoomLevel(qreal level) { m_map->setMaximumZoomLevel(level); }

void QDeclarativeGeoMapView::setInteractive(bool interactive) {
    if (interactive == m_interactive)
        return;
    m_interactive = interactive;
    setAcceptedMouseButtons(interactive ? Qt::LeftButton : Qt::NoButton);
    emit interactiveChanged();
}

void QDeclarativeGeoMapView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    m_map->setSize(newGeometry.size());
}

void QDeclarativeGeoMapView::mousePressEvent(QMouseEvent *event) {
    if (!m_interactive || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    m_pressed = true;
    m_last = event->position();
    event->accept();
}

void QDeclarativeGeoMapView::mouseMoveEvent(QMouseEvent *event) {
    if (!m_pressed) {
        event->ignore();
        return;
    }
    const QPointF delta = event->position() - m_last;
    m_last = event->position();
    m_map->pan(static_cast<int>(std::lround(-delta.x())), static_cast<int>(std::lround(-delta.y())));
    event->accept();
}

void QDeclarativeGeoMapView::mouseReleaseEvent(QMouseEvent *event) {
    m_pressed = false;
    event->accept();
}

void QDeclarativeGeoMapView::mouseDoubleClickEvent(QMouseEvent *event) {
    if (!m_interactive) {
        event->ignore();
        return;
    }
    m_map->zoomAround(std::floor(m_map->zoomLevel() + 1.0), event->position());
    event->accept();
}

void QDeclarativeGeoMapView::wheelEvent(QWheelEvent *event) {
    if (!m_interactive) {
        event->ignore();
        return;
    }
    const double steps = event->angleDelta().y() / 120.0;
    if (steps != 0.0)
        m_map->zoomAround(m_map->zoomLevel() + steps * 0.5, event->position());
    event->accept();
}

// ---------------------------------------------------------------------------------------------------------------
// GeocodeModel

QDeclarativeGeocodeModel::QDeclarativeGeocodeModel(QObject *parent) : QAbstractListModel(parent) {}

QDeclarativeGeocodeModel::~QDeclarativeGeocodeModel() {
    abortRequest();
    qDeleteAll(m_locations);
}

void QDeclarativeGeocodeModel::componentComplete() {
    m_complete = true;
    if (m_autoUpdate)
        update();
}

void QDeclarativeGeocodeModel::setPlugin(QDeclarativeGeoServiceProvider *plugin) {
    if (plugin == m_plugin)
        return;
    if (m_plugin)
        m_plugin->disconnect(this);
    m_plugin = plugin;
    if (plugin)
        connect(plugin, &QDeclarativeGeoServiceProvider::attached, this, [this] {
            if (m_autoUpdate && m_complete)
                update();
        });
    emit pluginChanged();
    if (m_autoUpdate && m_complete)
        update();
}

void QDeclarativeGeocodeModel::setAutoUpdate(bool autoUpdate) {
    if (autoUpdate == m_autoUpdate)
        return;
    m_autoUpdate = autoUpdate;
    emit autoUpdateChanged();
}

void QDeclarativeGeocodeModel::setLimit(int limit) {
    if (limit == m_limit)
        return;
    m_limit = limit;
    emit limitChanged();
    queryContentChanged();
}

void QDeclarativeGeocodeModel::setOffset(int offset) {
    if (offset == m_offset)
        return;
    m_offset = offset;
    emit offsetChanged();
    queryContentChanged();
}

void QDeclarativeGeocodeModel::setQuery(const QVariant &query) {
    if (query == m_query)
        return;
    if (m_queryObject)
        m_queryObject->disconnect(this);
    m_query = query;
    m_queryObject = query.value<QObject *>();
    if (auto *address = qobject_cast<QDeclarativeGeoAddress *>(m_queryObject.data())) {
        for (const auto signal :
             {&QDeclarativeGeoAddress::textChanged, &QDeclarativeGeoAddress::countryChanged,
              &QDeclarativeGeoAddress::countryCodeChanged, &QDeclarativeGeoAddress::stateChanged,
              &QDeclarativeGeoAddress::countyChanged, &QDeclarativeGeoAddress::cityChanged,
              &QDeclarativeGeoAddress::districtChanged, &QDeclarativeGeoAddress::streetChanged,
              &QDeclarativeGeoAddress::streetNumberChanged, &QDeclarativeGeoAddress::postalCodeChanged})
            connect(address, signal, this, [this] { queryContentChanged(); });
    }
    emit queryChanged();
    queryContentChanged();
}

QVariant QDeclarativeGeocodeModel::bounds() const {
    return m_bounds.isValid() ? QVariant::fromValue(m_bounds) : QVariant();
}

void QDeclarativeGeocodeModel::setBounds(const QVariant &bounds) {
    QGeoShape shape;
    const QMetaType type = bounds.metaType();
    if (type == QMetaType::fromType<QGeoShape>())
        shape = bounds.value<QGeoShape>();
    else if (type == QMetaType::fromType<QGeoRectangle>())
        shape = bounds.value<QGeoRectangle>();
    else if (type == QMetaType::fromType<QGeoCircle>())
        shape = bounds.value<QGeoCircle>();
    else if (type == QMetaType::fromType<QGeoPolygon>())
        shape = bounds.value<QGeoPolygon>();
    else if (type == QMetaType::fromType<QGeoPath>())
        shape = bounds.value<QGeoPath>();
    if (shape.type() == m_bounds.type() && shape.toString() == m_bounds.toString())
        return;
    m_bounds = shape;
    emit boundsChanged();
    queryContentChanged();
}

void QDeclarativeGeocodeModel::queryContentChanged() {
    if (m_autoUpdate && m_complete)
        update();
}

void QDeclarativeGeocodeModel::setStatus(Status status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void QDeclarativeGeocodeModel::setError(GeocodeError error, const QString &errorString) {
    if (error == m_error && errorString == m_errorString)
        return;
    m_error = error;
    m_errorString = errorString;
    emit errorChanged();
}

void QDeclarativeGeocodeModel::abortRequest() {
    if (!m_reply)
        return;
    QGeoCodeReply *reply = m_reply;
    m_reply = nullptr;
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void QDeclarativeGeocodeModel::update() {
    if (!m_complete)
        return;
    if (!m_plugin) {
        setError(EngineNotSetError, QStringLiteral("Cannot geocode, plugin not set."));
        setStatus(Error);
        return;
    }
    QGeoServiceProvider *provider = m_plugin->provider();
    QGeoCodingManager *manager = provider ? provider->geocodingManager() : nullptr;
    if (!manager) {
        setError(EngineNotSetError, provider ? provider->geocodingErrorString()
                                             : QStringLiteral("Cannot geocode, the plugin is not attached."));
        setStatus(Error);
        return;
    }
    abortRequest();
    QGeoCodeReply *reply = nullptr;
    const QMetaType type = m_query.metaType();
    if (auto *address = qobject_cast<QDeclarativeGeoAddress *>(m_queryObject.data())) {
        reply = manager->geocode(address->address(), m_bounds);
    } else if (type == QMetaType::fromType<QGeoCoordinate>()) {
        reply = manager->reverseGeocode(m_query.value<QGeoCoordinate>(), m_bounds);
    } else if (type.id() == QMetaType::QVariantMap) {
        const QList<QGeoCoordinate> c = qtPositioningCoordinates({m_query});
        if (!c.isEmpty())
            reply = manager->reverseGeocode(c.first(), m_bounds);
    } else if (type.id() == QMetaType::QString) {
        reply = manager->geocode(m_query.toString(), m_limit, m_offset, m_bounds);
    } else if (type == QMetaType::fromType<QGeoAddress>()) {
        reply = manager->geocode(m_query.value<QGeoAddress>(), m_bounds);
    }
    if (!reply) {
        setError(UnsupportedOptionError, QStringLiteral("Cannot geocode, the query is not an address, a text or a "
                                                        "coordinate."));
        setStatus(Error);
        return;
    }
    m_reply = reply;
    setStatus(Loading);
    if (reply->isFinished()) {
        finished(reply);
        return;
    }
    connect(reply, &QGeoCodeReply::finished, this, [this, reply] { finished(reply); });
}

void QDeclarativeGeocodeModel::finished(QGeoCodeReply *reply) {
    if (reply != m_reply)
        return;
    m_reply = nullptr;
    reply->disconnect(this);
    reply->deleteLater();
    if (reply->error() != QGeoCodeReply::NoError) {
        setError(static_cast<GeocodeError>(reply->error()), reply->errorString());
        setStatus(Error);
        return;
    }
    const int oldCount = count();
    beginResetModel();
    qDeleteAll(m_locations);
    m_locations.clear();
    for (const QGeoLocation &location : reply->locations())
        m_locations.append(new QDeclarativeGeoLocation(location, this));
    endResetModel();
    setError(NoError, QString());
    setStatus(Ready);
    if (count() != oldCount)
        emit countChanged();
    emit locationsChanged();
}

QDeclarativeGeoLocation *QDeclarativeGeocodeModel::get(int index) {
    return index >= 0 && index < count() ? m_locations.at(index) : nullptr;
}

void QDeclarativeGeocodeModel::reset() {
    abortRequest();
    const int oldCount = count();
    beginResetModel();
    qDeleteAll(m_locations);
    m_locations.clear();
    endResetModel();
    setError(NoError, QString());
    setStatus(Null);
    if (oldCount != 0) {
        emit countChanged();
        emit locationsChanged();
    }
}

void QDeclarativeGeocodeModel::cancel() {
    abortRequest();
    setStatus(m_locations.isEmpty() ? Null : Ready);
}

int QDeclarativeGeocodeModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QVariant QDeclarativeGeocodeModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count() || role != LocationRole)
        return QVariant();
    return QVariant::fromValue(static_cast<QObject *>(m_locations.at(index.row())));
}

QHash<int, QByteArray> QDeclarativeGeocodeModel::roleNames() const { return {{LocationRole, "locationData"}}; }

// ---------------------------------------------------------------------------------------------------------------
// RouteQuery

QDeclarativeGeoRouteQuery::QDeclarativeGeoRouteQuery(QObject *parent) : QObject(parent) {}

void QDeclarativeGeoRouteQuery::changed() {
    if (m_complete)
        emit queryDetailsChanged();
}

void QDeclarativeGeoRouteQuery::setNumberAlternativeRoutes(int number) {
    if (number == m_request.numberAlternativeRoutes())
        return;
    m_request.setNumberAlternativeRoutes(number);
    emit numberAlternativeRoutesChanged();
    changed();
}

void QDeclarativeGeoRouteQuery::setTravelModes(int modes) {
    if (modes == travelModes())
        return;
    m_request.setTravelModes(QGeoRouteRequest::TravelModes(static_cast<QGeoRouteRequest::TravelMode>(modes)));
    emit travelModesChanged();
    changed();
}

void QDeclarativeGeoRouteQuery::setRouteOptimizations(int optimizations) {
    if (optimizations == routeOptimizations())
        return;
    m_request.setRouteOptimization(
        QGeoRouteRequest::RouteOptimizations(static_cast<QGeoRouteRequest::RouteOptimization>(optimizations)));
    emit routeOptimizationsChanged();
    changed();
}

void QDeclarativeGeoRouteQuery::setSegmentDetail(SegmentDetail detail) {
    if (detail == segmentDetail())
        return;
    m_request.setSegmentDetail(static_cast<QGeoRouteRequest::SegmentDetail>(detail));
    emit segmentDetailChanged();
    changed();
}

void QDeclarativeGeoRouteQuery::setManeuverDetail(ManeuverDetail detail) {
    if (detail == maneuverDetail())
        return;
    m_request.setManeuverDetail(static_cast<QGeoRouteRequest::ManeuverDetail>(detail));
    emit maneuverDetailChanged();
    changed();
}

void QDeclarativeGeoRouteQuery::setWaypoints(const QList<QGeoCoordinate> &waypoints) {
    if (waypoints == m_request.waypoints())
        return;
    m_request.setWaypoints(waypoints);
    emit waypointsChanged();
    changed();
}

void QDeclarativeGeoRouteQuery::setExcludedAreas(const QList<QGeoRectangle> &areas) {
    if (areas == m_request.excludeAreas())
        return;
    m_request.setExcludeAreas(areas);
    emit excludedAreasChanged();
    changed();
}

QList<int> QDeclarativeGeoRouteQuery::featureTypes() const {
    QList<int> out;
    for (const QGeoRouteRequest::FeatureType type : m_request.featureTypes())
        out.append(static_cast<int>(type));
    return out;
}

void QDeclarativeGeoRouteQuery::setDepartureTime(const QDateTime &time) {
    if (time == m_request.departureTime())
        return;
    m_request.setDepartureTime(time);
    emit departureTimeChanged();
    changed();
}

void QDeclarativeGeoRouteQuery::addWaypoint(const QGeoCoordinate &waypoint) {
    QList<QGeoCoordinate> w = m_request.waypoints();
    w.append(waypoint);
    setWaypoints(w);
}

void QDeclarativeGeoRouteQuery::removeWaypoint(const QGeoCoordinate &waypoint) {
    QList<QGeoCoordinate> w = m_request.waypoints();
    const qsizetype i = w.lastIndexOf(waypoint);
    if (i < 0)
        return;
    w.removeAt(i);
    setWaypoints(w);
}

void QDeclarativeGeoRouteQuery::clearWaypoints() { setWaypoints({}); }

void QDeclarativeGeoRouteQuery::addExcludedArea(const QGeoRectangle &area) {
    QList<QGeoRectangle> a = m_request.excludeAreas();
    if (a.contains(area))
        return;
    a.append(area);
    setExcludedAreas(a);
}

void QDeclarativeGeoRouteQuery::removeExcludedArea(const QGeoRectangle &area) {
    QList<QGeoRectangle> a = m_request.excludeAreas();
    if (a.removeAll(area) > 0)
        setExcludedAreas(a);
}

void QDeclarativeGeoRouteQuery::clearExcludedAreas() { setExcludedAreas({}); }

void QDeclarativeGeoRouteQuery::setFeatureWeight(int featureType, int featureWeight) {
    const auto type = static_cast<QGeoRouteRequest::FeatureType>(featureType);
    const auto weight = static_cast<QGeoRouteRequest::FeatureWeight>(featureWeight);
    if (type == QGeoRouteRequest::NoFeature || m_request.featureWeight(type) == weight)
        return;
    m_request.setFeatureWeight(type, weight);
    emit featureTypesChanged();
    changed();
}

int QDeclarativeGeoRouteQuery::featureWeight(int featureType) {
    return static_cast<int>(m_request.featureWeight(static_cast<QGeoRouteRequest::FeatureType>(featureType)));
}

void QDeclarativeGeoRouteQuery::resetFeatureWeights() {
    const QList<QGeoRouteRequest::FeatureType> types = m_request.featureTypes();
    if (types.isEmpty())
        return;
    for (const QGeoRouteRequest::FeatureType type : types)
        m_request.setFeatureWeight(type, QGeoRouteRequest::NeutralFeatureWeight);
    emit featureTypesChanged();
    changed();
}

// ---------------------------------------------------------------------------------------------------------------
// RouteModel

QDeclarativeGeoRouteModel::QDeclarativeGeoRouteModel(QObject *parent) : QAbstractListModel(parent) {}

QDeclarativeGeoRouteModel::~QDeclarativeGeoRouteModel() { abortRequest(); }

void QDeclarativeGeoRouteModel::componentComplete() {
    m_complete = true;
    if (m_autoUpdate)
        update();
}

void QDeclarativeGeoRouteModel::setPlugin(QDeclarativeGeoServiceProvider *plugin) {
    if (plugin == m_plugin)
        return;
    if (m_plugin)
        m_plugin->disconnect(this);
    m_plugin = plugin;
    if (plugin)
        connect(plugin, &QDeclarativeGeoServiceProvider::attached, this, [this] { queryDetailsChanged(); });
    emit pluginChanged();
    queryDetailsChanged();
}

void QDeclarativeGeoRouteModel::setQuery(QDeclarativeGeoRouteQuery *query) {
    if (query == m_query)
        return;
    if (m_query)
        m_query->disconnect(this);
    m_query = query;
    if (query)
        connect(query, &QDeclarativeGeoRouteQuery::queryDetailsChanged, this, [this] { queryDetailsChanged(); });
    emit queryChanged();
    queryDetailsChanged();
}

void QDeclarativeGeoRouteModel::queryDetailsChanged() {
    if (m_autoUpdate && m_complete)
        update();
}

void QDeclarativeGeoRouteModel::setAutoUpdate(bool autoUpdate) {
    if (autoUpdate == m_autoUpdate)
        return;
    m_autoUpdate = autoUpdate;
    emit autoUpdateChanged();
}

void QDeclarativeGeoRouteModel::setStatus(Status status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void QDeclarativeGeoRouteModel::setError(RouteError error, const QString &errorString) {
    if (error == m_error && errorString == m_errorString)
        return;
    m_error = error;
    m_errorString = errorString;
    emit errorChanged();
}

void QDeclarativeGeoRouteModel::abortRequest() {
    if (!m_reply)
        return;
    QGeoRouteReply *reply = m_reply;
    m_reply = nullptr;
    reply->disconnect(this);
    reply->abort();
    reply->deleteLater();
}

void QDeclarativeGeoRouteModel::update() {
    if (!m_complete)
        return;
    if (!m_plugin) {
        setError(EngineNotSetError, QStringLiteral("Cannot route, plugin not set."));
        setStatus(Error);
        return;
    }
    QGeoServiceProvider *provider = m_plugin->provider();
    QGeoRoutingManager *manager = provider ? provider->routingManager() : nullptr;
    if (!manager) {
        setError(EngineNotSetError, provider ? provider->routingErrorString()
                                             : QStringLiteral("Cannot route, the plugin is not attached."));
        setStatus(Error);
        return;
    }
    if (!m_query) {
        setError(UnsupportedOptionError, QStringLiteral("Cannot route, query not set."));
        setStatus(Error);
        return;
    }
    const QGeoRouteRequest request = m_query->routeRequest();
    if (request.waypoints().size() < 2) {
        setError(UnsupportedOptionError, QStringLiteral("Cannot route, a route needs at least two waypoints."));
        setStatus(Error);
        return;
    }
    abortRequest();
    QGeoRouteReply *reply = manager->calculateRoute(request);
    if (!reply) {
        setError(UnknownError, QStringLiteral("Cannot route, the plugin gave no reply."));
        setStatus(Error);
        return;
    }
    m_reply = reply;
    setStatus(Loading);
    if (reply->isFinished()) {
        finished(reply);
        return;
    }
    connect(reply, &QGeoRouteReply::finished, this, [this, reply] { finished(reply); });
}

void QDeclarativeGeoRouteModel::finished(QGeoRouteReply *reply) {
    if (reply != m_reply)
        return;
    m_reply = nullptr;
    reply->disconnect(this);
    reply->deleteLater();
    if (reply->error() != QGeoRouteReply::NoError) {
        setError(static_cast<RouteError>(reply->error()), reply->errorString());
        setStatus(Error);
        return;
    }
    const int oldCount = count();
    beginResetModel();
    m_routes = reply->routes();
    endResetModel();
    setError(NoError, QString());
    setStatus(Ready);
    if (count() != oldCount)
        emit countChanged();
    emit routesChanged();
}

QGeoRoute QDeclarativeGeoRouteModel::get(int index) {
    return index >= 0 && index < count() ? m_routes.at(index) : QGeoRoute();
}

void QDeclarativeGeoRouteModel::reset() {
    abortRequest();
    const int oldCount = count();
    beginResetModel();
    m_routes.clear();
    endResetModel();
    setError(NoError, QString());
    setStatus(Null);
    if (oldCount != 0) {
        emit countChanged();
        emit routesChanged();
    }
}

void QDeclarativeGeoRouteModel::cancel() {
    abortRequest();
    setStatus(m_routes.isEmpty() ? Null : Ready);
}

int QDeclarativeGeoRouteModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : count(); }

QVariant QDeclarativeGeoRouteModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count() || role != RouteRole)
        return QVariant();
    return QVariant::fromValue(m_routes.at(index.row()));
}

QHash<int, QByteArray> QDeclarativeGeoRouteModel::roleNames() const { return {{RouteRole, "routeData"}}; }

#include "moc_qdeclarativelocation_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
