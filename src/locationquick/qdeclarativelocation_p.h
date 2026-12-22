// MIT License - see LICENSE
//
// The types of the QtLocation QML module: Plugin, Map, MapView, the map items (MapQuickItem, MapCircle,
// MapRectangle, MapPolyline, MapPolygon, MapRoute), GeocodeModel, RouteModel and RouteQuery. Not part of the public
// API.
#pragma once

#include "qdeclarativepositioning_p.h"

#include <QtCore/qabstractitemmodel.h>
#include <QtCore/qmargins.h>
#include <QtCore/qpointer.h>
#include <QtGui/qcolor.h>
#include <QtGui/qpolygon.h>
#include <QtLocation/qgeocodereply.h>
#include <QtLocation/qgeoroute.h>
#include <QtLocation/qgeoroutereply.h>
#include <QtLocation/qgeorouterequest.h>
#include <QtLocation/qgeoserviceprovider.h>
#include <QtQml/qjsvalue.h>
#include <QtQuick/qquickitem.h>
#include <QtQuick/qquickpainteditem.h>

#include <memory>

namespace QtLocationPrivate {
class TiledMap;
}

class QDeclarativeGeoMap;

// Plugin: a geoservices provider by name ("osm" is built in), with the parameters it is given.
class QDeclarativeGeoServiceProvider : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QStringList availableServiceProviders READ availableServiceProviders CONSTANT)
    Q_PROPERTY(QQmlListProperty<QDeclarativePluginParameter> parameters READ parameters)
    Q_PROPERTY(QStringList preferred READ preferred WRITE setPreferred NOTIFY preferredChanged)
    Q_PROPERTY(bool allowExperimental READ allowExperimental WRITE setAllowExperimental NOTIFY allowExperimentalChanged)
    Q_PROPERTY(QStringList locales READ locales WRITE setLocales NOTIFY localesChanged)
    Q_PROPERTY(bool isAttached READ isAttached NOTIFY attached)
    Q_CLASSINFO("DefaultProperty", "parameters")
public:
    enum RoutingFeature {
        NoRoutingFeatures = 0,
        OnlineRoutingFeature = 1,
        OfflineRoutingFeature = 2,
        LocalizedRoutingFeature = 4,
        RouteUpdatesFeature = 8,
        AlternativeRoutesFeature = 16,
        ExcludeAreasRoutingFeature = 32,
        AnyRoutingFeatures = -1
    };
    Q_ENUM(RoutingFeature)
    enum GeocodingFeature {
        NoGeocodingFeatures = 0,
        OnlineGeocodingFeature = 1,
        OfflineGeocodingFeature = 2,
        ReverseGeocodingFeature = 4,
        LocalizedGeocodingFeature = 8,
        AnyGeocodingFeatures = -1
    };
    Q_ENUM(GeocodingFeature)
    enum MappingFeature {
        NoMappingFeatures = 0,
        OnlineMappingFeature = 1,
        OfflineMappingFeature = 2,
        LocalizedMappingFeature = 4,
        AnyMappingFeatures = -1
    };
    Q_ENUM(MappingFeature)
    enum PlacesFeature { NoPlacesFeatures = 0, AnyPlacesFeatures = -1 };
    Q_ENUM(PlacesFeature)
    enum NavigationFeature { NoNavigationFeatures = 0, AnyNavigationFeatures = -1 };
    Q_ENUM(NavigationFeature)

    explicit QDeclarativeGeoServiceProvider(QObject *parent = nullptr);
    ~QDeclarativeGeoServiceProvider() override;

    QString name() const { return m_name; }
    void setName(const QString &name);
    QStringList availableServiceProviders() const;
    QQmlListProperty<QDeclarativePluginParameter> parameters();
    QStringList preferred() const { return m_preferred; }
    void setPreferred(const QStringList &preferred);
    bool allowExperimental() const { return m_experimental; }
    void setAllowExperimental(bool allow);
    QStringList locales() const { return m_locales; }
    void setLocales(const QStringList &locales);
    bool isAttached() const { return m_provider != nullptr || m_mappingOnly; }

    Q_INVOKABLE bool supportsRouting(int features = AnyRoutingFeatures) const;
    Q_INVOKABLE bool supportsGeocoding(int features = AnyGeocodingFeatures) const;
    Q_INVOKABLE bool supportsMapping(int features = AnyMappingFeatures) const;
    Q_INVOKABLE bool supportsPlaces(int features = AnyPlacesFeatures) const;
    Q_INVOKABLE bool supportsNavigation(int features = AnyNavigationFeatures) const;

    // The provider, once the plugin is attached; nullptr for a plugin that only draws maps.
    QGeoServiceProvider *provider() const { return m_provider.get(); }
    // The parameters, with their values.
    QVariantMap parameterMap() const { return QDeclarativePluginParameter::toMap(m_parameters); }

    void classBegin() override { m_complete = false; }
    void componentComplete() override;

signals:
    void nameChanged(const QString &name) { emitSignal(&QDeclarativeGeoServiceProvider::nameChanged, name); }
    void preferredChanged(const QStringList &preferred) {
        emitSignal(&QDeclarativeGeoServiceProvider::preferredChanged, preferred);
    }
    void allowExperimentalChanged(bool allow) {
        emitSignal(&QDeclarativeGeoServiceProvider::allowExperimentalChanged, allow);
    }
    void localesChanged() { emitSignal(&QDeclarativeGeoServiceProvider::localesChanged); }
    void attached() { emitSignal(&QDeclarativeGeoServiceProvider::attached); }

private:
    void attach();

    QString m_name;
    QStringList m_preferred;
    QStringList m_locales;
    QList<QDeclarativePluginParameter *> m_parameters;
    std::unique_ptr<QGeoServiceProvider> m_provider;
    bool m_experimental = false;
    bool m_complete = true;
    bool m_mappingOnly = false;
};

// The pen of a map item's outline: "border.width", "line.color".
class QDeclarativeMapLineProperties : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal width READ width WRITE setWidth NOTIFY widthChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
public:
    explicit QDeclarativeMapLineProperties(QObject *parent = nullptr);

    qreal width() const { return m_width; }
    void setWidth(qreal width);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);

signals:
    void widthChanged(qreal width) { emitSignal(&QDeclarativeMapLineProperties::widthChanged, width); }
    void colorChanged(const QColor &color) { emitSignal(&QDeclarativeMapLineProperties::colorChanged, color); }

private:
    qreal m_width = 1.0;
    QColor m_color = Qt::black;
};

// What every item on a map shares: the map it is on, and its place on the map, worked out again whenever the map
// moves.
class QDeclarativeGeoMapItemBase : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QDeclarativeGeoMap *map READ quickMap NOTIFY mapChanged)
    Q_PROPERTY(bool autoFadeIn READ autoFadeIn WRITE setAutoFadeIn NOTIFY autoFadeInChanged)
public:
    explicit QDeclarativeGeoMapItemBase(QQuickItem *parent = nullptr);
    ~QDeclarativeGeoMapItemBase() override;

    QDeclarativeGeoMap *quickMap() const { return m_map; }
    // Called by the map when the item is added to it or taken off it.
    void setMap(QDeclarativeGeoMap *map);

    bool autoFadeIn() const { return m_autoFadeIn; }
    void setAutoFadeIn(bool fadeIn);

    // The shape of the item, for fitting the view to it.
    virtual QGeoShape geoShape() const = 0;
    // Places the item for the map's current view.
    virtual void updateGeometry() = 0;

    void paint(QPainter *painter) override;
    bool contains(const QPointF &point) const override;

signals:
    void mapChanged() { emitSignal(&QDeclarativeGeoMapItemBase::mapChanged); }
    void autoFadeInChanged() { emitSignal(&QDeclarativeGeoMapItemBase::autoFadeInChanged); }

protected:
    // The outline on screen, in the map's coordinates, unwrapped across the date line; a polyline when
    // `closed` is false.
    QPolygonF screenPolygon(const QList<QGeoCoordinate> &coordinates) const;
    // Sets the item's geometry to the bounding box of `paths` plus `margin`, and keeps them to draw.
    void setScreenPaths(const QList<QPolygonF> &paths, qreal margin, bool closed);
    virtual void paintShape(QPainter *painter, const QList<QPolygonF> &paths) = 0;
    void relayout();

private:
    QPointer<QDeclarativeGeoMap> m_map;
    QList<QPolygonF> m_paths; // in the item's own coordinates
    bool m_closed = true;
    bool m_autoFadeIn = true;
};

// MapCircle.
class QDeclarativeCircleMapItem : public QDeclarativeGeoMapItemBase {
    Q_OBJECT
    Q_PROPERTY(QGeoCoordinate center READ center WRITE setCenter NOTIFY centerChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QDeclarativeMapLineProperties *border READ border CONSTANT)
public:
    explicit QDeclarativeCircleMapItem(QQuickItem *parent = nullptr);

    QGeoCoordinate center() const { return m_circle.center(); }
    void setCenter(const QGeoCoordinate &center);
    qreal radius() const { return m_circle.radius(); }
    void setRadius(qreal radius);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QDeclarativeMapLineProperties *border() { return &m_border; }

    QGeoShape geoShape() const override { return m_circle; }
    void updateGeometry() override;

signals:
    void centerChanged(const QGeoCoordinate &center) { emitSignal(&QDeclarativeCircleMapItem::centerChanged, center); }
    void radiusChanged(qreal radius) { emitSignal(&QDeclarativeCircleMapItem::radiusChanged, radius); }
    void colorChanged(const QColor &color) { emitSignal(&QDeclarativeCircleMapItem::colorChanged, color); }

protected:
    void paintShape(QPainter *painter, const QList<QPolygonF> &paths) override;

private:
    QGeoCircle m_circle;
    QColor m_color = Qt::transparent;
    QDeclarativeMapLineProperties m_border;
};

// MapRectangle.
class QDeclarativeRectangleMapItem : public QDeclarativeGeoMapItemBase {
    Q_OBJECT
    Q_PROPERTY(QGeoCoordinate topLeft READ topLeft WRITE setTopLeft NOTIFY topLeftChanged)
    Q_PROPERTY(QGeoCoordinate bottomRight READ bottomRight WRITE setBottomRight NOTIFY bottomRightChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QDeclarativeMapLineProperties *border READ border CONSTANT)
public:
    explicit QDeclarativeRectangleMapItem(QQuickItem *parent = nullptr);

    QGeoCoordinate topLeft() const { return m_topLeft; }
    void setTopLeft(const QGeoCoordinate &topLeft);
    QGeoCoordinate bottomRight() const { return m_bottomRight; }
    void setBottomRight(const QGeoCoordinate &bottomRight);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QDeclarativeMapLineProperties *border() { return &m_border; }

    QGeoShape geoShape() const override { return QGeoRectangle(m_topLeft, m_bottomRight); }
    void updateGeometry() override;

signals:
    void topLeftChanged(const QGeoCoordinate &topLeft) {
        emitSignal(&QDeclarativeRectangleMapItem::topLeftChanged, topLeft);
    }
    void bottomRightChanged(const QGeoCoordinate &bottomRight) {
        emitSignal(&QDeclarativeRectangleMapItem::bottomRightChanged, bottomRight);
    }
    void colorChanged(const QColor &color) { emitSignal(&QDeclarativeRectangleMapItem::colorChanged, color); }

protected:
    void paintShape(QPainter *painter, const QList<QPolygonF> &paths) override;

private:
    QGeoCoordinate m_topLeft;
    QGeoCoordinate m_bottomRight;
    QColor m_color = Qt::transparent;
    QDeclarativeMapLineProperties m_border;
};

// MapPolyline.
class QDeclarativePolylineMapItem : public QDeclarativeGeoMapItemBase {
    Q_OBJECT
    Q_PROPERTY(QList<QGeoCoordinate> path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QDeclarativeMapLineProperties *line READ line CONSTANT)
public:
    explicit QDeclarativePolylineMapItem(QQuickItem *parent = nullptr);

    QList<QGeoCoordinate> path() const { return m_path.path(); }
    void setPath(const QList<QGeoCoordinate> &path);
    QDeclarativeMapLineProperties *line() { return &m_line; }

    Q_INVOKABLE int pathLength() const { return static_cast<int>(m_path.size()); }
    Q_INVOKABLE void addCoordinate(const QGeoCoordinate &coordinate);
    Q_INVOKABLE void insertCoordinate(int index, const QGeoCoordinate &coordinate);
    Q_INVOKABLE void replaceCoordinate(int index, const QGeoCoordinate &coordinate);
    Q_INVOKABLE QGeoCoordinate coordinateAt(int index) const;
    Q_INVOKABLE bool containsCoordinate(const QGeoCoordinate &coordinate);
    Q_INVOKABLE void removeCoordinate(const QGeoCoordinate &coordinate);
    Q_INVOKABLE void removeCoordinate(int index);
    Q_INVOKABLE void setPath(const QGeoPath &path);

    QGeoShape geoShape() const override { return m_path; }
    void updateGeometry() override;

signals:
    void pathChanged() { emitSignal(&QDeclarativePolylineMapItem::pathChanged); }

protected:
    void paintShape(QPainter *painter, const QList<QPolygonF> &paths) override;
    void changePath(const QGeoPath &path);

    QGeoPath m_path;
    QDeclarativeMapLineProperties m_line;
};

// MapRoute: the path of a route, drawn as a polyline.
class QDeclarativeRouteMapItem : public QDeclarativePolylineMapItem {
    Q_OBJECT
    Q_PROPERTY(QGeoRoute route READ route WRITE setRoute NOTIFY routeChanged)
public:
    explicit QDeclarativeRouteMapItem(QQuickItem *parent = nullptr);

    QGeoRoute route() const { return m_route; }
    void setRoute(const QGeoRoute &route);

signals:
    void routeChanged() { emitSignal(&QDeclarativeRouteMapItem::routeChanged); }

private:
    QGeoRoute m_route;
};

// MapPolygon.
class QDeclarativePolygonMapItem : public QDeclarativeGeoMapItemBase {
    Q_OBJECT
    Q_PROPERTY(QList<QGeoCoordinate> path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QDeclarativeMapLineProperties *border READ border CONSTANT)
public:
    explicit QDeclarativePolygonMapItem(QQuickItem *parent = nullptr);

    QList<QGeoCoordinate> path() const { return m_polygon.perimeter(); }
    void setPath(const QList<QGeoCoordinate> &path);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    QDeclarativeMapLineProperties *border() { return &m_border; }

    Q_INVOKABLE void addCoordinate(const QGeoCoordinate &coordinate);
    Q_INVOKABLE void removeCoordinate(const QGeoCoordinate &coordinate);
    Q_INVOKABLE void setPath(const QGeoPolygon &polygon);

    QGeoShape geoShape() const override { return m_polygon; }
    void updateGeometry() override;

signals:
    void pathChanged() { emitSignal(&QDeclarativePolygonMapItem::pathChanged); }
    void colorChanged(const QColor &color) { emitSignal(&QDeclarativePolygonMapItem::colorChanged, color); }

protected:
    void paintShape(QPainter *painter, const QList<QPolygonF> &paths) override;

private:
    void changePolygon(const QGeoPolygon &polygon);

    QGeoPolygon m_polygon;
    QColor m_color = Qt::transparent;
    QDeclarativeMapLineProperties m_border;
};

// MapQuickItem: any item, placed on the map at a coordinate.
class QDeclarativeGeoMapQuickItem : public QDeclarativeGeoMapItemBase {
    Q_OBJECT
    Q_PROPERTY(QGeoCoordinate coordinate READ coordinate WRITE setCoordinate NOTIFY coordinateChanged)
    Q_PROPERTY(QPointF anchorPoint READ anchorPoint WRITE setAnchorPoint NOTIFY anchorPointChanged)
    Q_PROPERTY(qreal zoomLevel READ zoomLevel WRITE setZoomLevel NOTIFY zoomLevelChanged)
    Q_PROPERTY(QQuickItem *sourceItem READ sourceItem WRITE setSourceItem NOTIFY sourceItemChanged)
public:
    explicit QDeclarativeGeoMapQuickItem(QQuickItem *parent = nullptr);

    QGeoCoordinate coordinate() const { return m_coordinate; }
    void setCoordinate(const QGeoCoordinate &coordinate);
    QPointF anchorPoint() const { return m_anchor; }
    void setAnchorPoint(const QPointF &anchor);
    qreal zoomLevel() const { return m_zoomLevel; }
    void setZoomLevel(qreal zoomLevel);
    QQuickItem *sourceItem() const { return m_source; }
    void setSourceItem(QQuickItem *item);

    QGeoShape geoShape() const override;
    void updateGeometry() override;

signals:
    void coordinateChanged() { emitSignal(&QDeclarativeGeoMapQuickItem::coordinateChanged); }
    void anchorPointChanged() { emitSignal(&QDeclarativeGeoMapQuickItem::anchorPointChanged); }
    void zoomLevelChanged() { emitSignal(&QDeclarativeGeoMapQuickItem::zoomLevelChanged); }
    void sourceItemChanged() { emitSignal(&QDeclarativeGeoMapQuickItem::sourceItemChanged); }

protected:
    void paintShape(QPainter *, const QList<QPolygonF> &) override {}

private:
    QGeoCoordinate m_coordinate;
    QPointF m_anchor;
    qreal m_zoomLevel = 0.0;
    QPointer<QQuickItem> m_source;
};

// Map: a tiled map of the Web Mercator projection, with the map items that are its children drawn on it.
class QDeclarativeGeoMap : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QDeclarativeGeoServiceProvider *plugin READ plugin WRITE setPlugin NOTIFY pluginChanged)
    Q_PROPERTY(QGeoCoordinate center READ center WRITE setCenter NOTIFY centerChanged)
    Q_PROPERTY(qreal zoomLevel READ zoomLevel WRITE setZoomLevel NOTIFY zoomLevelChanged)
    Q_PROPERTY(qreal minimumZoomLevel READ minimumZoomLevel WRITE setMinimumZoomLevel NOTIFY minimumZoomLevelChanged)
    Q_PROPERTY(qreal maximumZoomLevel READ maximumZoomLevel WRITE setMaximumZoomLevel NOTIFY maximumZoomLevelChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(bool copyrightsVisible READ copyrightsVisible WRITE setCopyrightsVisible NOTIFY copyrightsVisibleChanged)
    Q_PROPERTY(QGeoShape visibleRegion READ visibleRegion WRITE setVisibleRegion NOTIFY visibleRegionChanged)
    Q_PROPERTY(bool mapReady READ mapReady NOTIFY mapReadyChanged)
    Q_PROPERTY(QVariantList mapItems READ mapItems NOTIFY mapItemsChanged)
    Q_PROPERTY(QGeoServiceProvider::Error error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(int pendingTiles READ pendingTiles NOTIFY tilesLoaded)
public:
    explicit QDeclarativeGeoMap(QQuickItem *parent = nullptr);
    ~QDeclarativeGeoMap() override;

    QDeclarativeGeoServiceProvider *plugin() const { return m_plugin; }
    void setPlugin(QDeclarativeGeoServiceProvider *plugin);
    QGeoCoordinate center() const { return m_center; }
    void setCenter(const QGeoCoordinate &center);
    qreal zoomLevel() const { return m_zoom; }
    void setZoomLevel(qreal level);
    qreal minimumZoomLevel() const { return m_minimumZoom; }
    void setMinimumZoomLevel(qreal level);
    qreal maximumZoomLevel() const { return m_maximumZoom; }
    void setMaximumZoomLevel(qreal level);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    bool copyrightsVisible() const { return m_copyrightsVisible; }
    void setCopyrightsVisible(bool visible);
    QGeoShape visibleRegion() const;
    void setVisibleRegion(const QGeoShape &shape);
    bool mapReady() const { return m_ready; }
    QVariantList mapItems() const;
    QGeoServiceProvider::Error error() const { return m_error; }
    QString errorString() const { return m_errorString; }
    int pendingTiles() const;

    Q_INVOKABLE QPointF fromCoordinate(const QGeoCoordinate &coordinate, bool clipToViewPort = true) const;
    Q_INVOKABLE QGeoCoordinate toCoordinate(const QPointF &position, bool clipToViewPort = true) const;
    Q_INVOKABLE void pan(int dx, int dy);
    Q_INVOKABLE void fitViewportToGeoShape(const QGeoShape &shape, const QVariant &margins = QVariant());
    Q_INVOKABLE void fitViewportToMapItems(const QVariantList &items = QVariantList());
    Q_INVOKABLE void fitViewportToVisibleMapItems();
    Q_INVOKABLE void alignCoordinateToPoint(const QGeoCoordinate &coordinate, const QPointF &point);
    Q_INVOKABLE void addMapItem(QDeclarativeGeoMapItemBase *item);
    Q_INVOKABLE void removeMapItem(QDeclarativeGeoMapItemBase *item);
    Q_INVOKABLE void clearMapItems();
    Q_INVOKABLE void clearData();
    Q_INVOKABLE void prefetchData() {}

    // Zooms to `level` keeping the coordinate under `anchor` where it is; for MapView.
    void zoomAround(qreal level, const QPointF &anchor);
    void paint(QPainter *painter) override;

signals:
    void pluginChanged(QDeclarativeGeoServiceProvider *plugin) {
        emitSignal(&QDeclarativeGeoMap::pluginChanged, plugin);
    }
    void centerChanged(const QGeoCoordinate &coordinate) { emitSignal(&QDeclarativeGeoMap::centerChanged, coordinate); }
    void zoomLevelChanged(qreal zoomLevel) { emitSignal(&QDeclarativeGeoMap::zoomLevelChanged, zoomLevel); }
    void minimumZoomLevelChanged(qreal zoomLevel) {
        emitSignal(&QDeclarativeGeoMap::minimumZoomLevelChanged, zoomLevel);
    }
    void maximumZoomLevelChanged(qreal zoomLevel) {
        emitSignal(&QDeclarativeGeoMap::maximumZoomLevelChanged, zoomLevel);
    }
    void colorChanged(const QColor &color) { emitSignal(&QDeclarativeGeoMap::colorChanged, color); }
    void copyrightsVisibleChanged(bool visible) { emitSignal(&QDeclarativeGeoMap::copyrightsVisibleChanged, visible); }
    void visibleRegionChanged() { emitSignal(&QDeclarativeGeoMap::visibleRegionChanged); }
    void mapReadyChanged(bool ready) { emitSignal(&QDeclarativeGeoMap::mapReadyChanged, ready); }
    void mapItemsChanged() { emitSignal(&QDeclarativeGeoMap::mapItemsChanged); }
    void errorChanged() { emitSignal(&QDeclarativeGeoMap::errorChanged); }
    void copyrightLinkActivated(const QString &link) { emitSignal(&QDeclarativeGeoMap::copyrightLinkActivated, link); }
    void tilesLoaded() { emitSignal(&QDeclarativeGeoMap::tilesLoaded); }

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void componentComplete() override;

private:
    void setupTiles();
    void viewChanged();
    void setReady(bool ready);

    QPointer<QDeclarativeGeoServiceProvider> m_plugin;
    std::unique_ptr<QtLocationPrivate::TiledMap> m_tiles;
    QList<QPointer<QDeclarativeGeoMapItemBase>> m_items;
    QGeoCoordinate m_center = QGeoCoordinate(51.5, -0.12); // as Qt, until set
    QString m_copyright;
    QString m_errorString;
    QColor m_color = QColor(229, 227, 223);
    qreal m_zoom = 8.0;
    qreal m_minimumZoom = 0.0;
    qreal m_maximumZoom = 21.0;
    QGeoServiceProvider::Error m_error = QGeoServiceProvider::NoError;
    bool m_copyrightsVisible = true;
    bool m_ready = false;
    bool m_drawTiles = true;
};

// MapView: a Map that the user pans by dragging and zooms with the wheel or a double click.
class QDeclarativeGeoMapView : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QDeclarativeGeoMap *map READ map CONSTANT)
    Q_PROPERTY(qreal minimumZoomLevel READ minimumZoomLevel WRITE setMinimumZoomLevel NOTIFY minimumZoomLevelChanged)
    Q_PROPERTY(qreal maximumZoomLevel READ maximumZoomLevel WRITE setMaximumZoomLevel NOTIFY maximumZoomLevelChanged)
    Q_PROPERTY(bool interactive READ isInteractive WRITE setInteractive NOTIFY interactiveChanged)
public:
    explicit QDeclarativeGeoMapView(QQuickItem *parent = nullptr);

    QDeclarativeGeoMap *map() const { return m_map; }
    qreal minimumZoomLevel() const;
    void setMinimumZoomLevel(qreal level);
    qreal maximumZoomLevel() const;
    void setMaximumZoomLevel(qreal level);
    bool isInteractive() const { return m_interactive; }
    void setInteractive(bool interactive);

signals:
    void minimumZoomLevelChanged() { emitSignal(&QDeclarativeGeoMapView::minimumZoomLevelChanged); }
    void maximumZoomLevelChanged() { emitSignal(&QDeclarativeGeoMapView::maximumZoomLevelChanged); }
    void interactiveChanged() { emitSignal(&QDeclarativeGeoMapView::interactiveChanged); }

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QDeclarativeGeoMap *m_map;
    QPointF m_last;
    bool m_pressed = false;
    bool m_interactive = true;
};

// GeocodeModel: the locations that a plugin finds for an address, a text or a coordinate.
class QDeclarativeGeocodeModel : public QAbstractListModel, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QDeclarativeGeoServiceProvider *plugin READ plugin WRITE setPlugin NOTIFY pluginChanged)
    Q_PROPERTY(bool autoUpdate READ autoUpdate WRITE setAutoUpdate NOTIFY autoUpdateChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY limitChanged)
    Q_PROPERTY(int offset READ offset WRITE setOffset NOTIFY offsetChanged)
    Q_PROPERTY(QVariant query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QVariant bounds READ bounds WRITE setBounds NOTIFY boundsChanged)
    Q_PROPERTY(GeocodeError error READ error NOTIFY errorChanged)
public:
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)
    enum GeocodeError {
        NoError = QGeoCodeReply::NoError,
        EngineNotSetError = QGeoCodeReply::EngineNotSetError,
        CommunicationError = QGeoCodeReply::CommunicationError,
        ParseError = QGeoCodeReply::ParseError,
        UnsupportedOptionError = QGeoCodeReply::UnsupportedOptionError,
        CombinationError = QGeoCodeReply::CombinationError,
        UnknownError = QGeoCodeReply::UnknownError,
        UnknownParameterError = 100,
        MissingRequiredParameterError
    };
    Q_ENUM(GeocodeError)
    enum Roles { LocationRole = Qt::UserRole + 1 };

    explicit QDeclarativeGeocodeModel(QObject *parent = nullptr);
    ~QDeclarativeGeocodeModel() override;

    QDeclarativeGeoServiceProvider *plugin() const { return m_plugin; }
    void setPlugin(QDeclarativeGeoServiceProvider *plugin);
    bool autoUpdate() const { return m_autoUpdate; }
    void setAutoUpdate(bool autoUpdate);
    Status status() const { return m_status; }
    QString errorString() const { return m_errorString; }
    GeocodeError error() const { return m_error; }
    int count() const { return static_cast<int>(m_locations.size()); }
    int limit() const { return m_limit; }
    void setLimit(int limit);
    int offset() const { return m_offset; }
    void setOffset(int offset);
    QVariant query() const { return m_query; }
    void setQuery(const QVariant &query);
    QVariant bounds() const;
    void setBounds(const QVariant &bounds);

    Q_INVOKABLE QDeclarativeGeoLocation *get(int index);
    Q_INVOKABLE void update();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void cancel();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override { m_complete = false; }
    void componentComplete() override;

signals:
    void countChanged() { emitSignal(&QDeclarativeGeocodeModel::countChanged); }
    void pluginChanged() { emitSignal(&QDeclarativeGeocodeModel::pluginChanged); }
    void statusChanged() { emitSignal(&QDeclarativeGeocodeModel::statusChanged); }
    void errorChanged() { emitSignal(&QDeclarativeGeocodeModel::errorChanged); }
    void locationsChanged() { emitSignal(&QDeclarativeGeocodeModel::locationsChanged); }
    void autoUpdateChanged() { emitSignal(&QDeclarativeGeocodeModel::autoUpdateChanged); }
    void boundsChanged() { emitSignal(&QDeclarativeGeocodeModel::boundsChanged); }
    void queryChanged() { emitSignal(&QDeclarativeGeocodeModel::queryChanged); }
    void limitChanged() { emitSignal(&QDeclarativeGeocodeModel::limitChanged); }
    void offsetChanged() { emitSignal(&QDeclarativeGeocodeModel::offsetChanged); }

private:
    void queryContentChanged();
    void setStatus(Status status);
    void setError(GeocodeError error, const QString &errorString);
    void finished(QGeoCodeReply *reply);
    void abortRequest();

    QPointer<QDeclarativeGeoServiceProvider> m_plugin;
    QPointer<QGeoCodeReply> m_reply;
    QPointer<QObject> m_queryObject;
    QList<QDeclarativeGeoLocation *> m_locations;
    QVariant m_query;
    QGeoShape m_bounds;
    QString m_errorString;
    Status m_status = Null;
    GeocodeError m_error = NoError;
    int m_limit = -1;
    int m_offset = 0;
    bool m_autoUpdate = false;
    bool m_complete = true;
};

// RouteQuery: what a RouteModel asks the plugin for.
class QDeclarativeGeoRouteQuery : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(int numberAlternativeRoutes READ numberAlternativeRoutes WRITE setNumberAlternativeRoutes NOTIFY
                   numberAlternativeRoutesChanged)
    Q_PROPERTY(int travelModes READ travelModes WRITE setTravelModes NOTIFY travelModesChanged)
    Q_PROPERTY(
        int routeOptimizations READ routeOptimizations WRITE setRouteOptimizations NOTIFY routeOptimizationsChanged)
    Q_PROPERTY(SegmentDetail segmentDetail READ segmentDetail WRITE setSegmentDetail NOTIFY segmentDetailChanged)
    Q_PROPERTY(ManeuverDetail maneuverDetail READ maneuverDetail WRITE setManeuverDetail NOTIFY maneuverDetailChanged)
    Q_PROPERTY(QList<QGeoCoordinate> waypoints READ waypoints WRITE setWaypoints NOTIFY waypointsChanged)
    Q_PROPERTY(QList<QGeoRectangle> excludedAreas READ excludedAreas WRITE setExcludedAreas NOTIFY excludedAreasChanged)
    Q_PROPERTY(QList<int> featureTypes READ featureTypes NOTIFY featureTypesChanged)
    Q_PROPERTY(QDateTime departureTime READ departureTime WRITE setDepartureTime NOTIFY departureTimeChanged)
public:
    enum TravelMode {
        CarTravel = QGeoRouteRequest::CarTravel,
        PedestrianTravel = QGeoRouteRequest::PedestrianTravel,
        BicycleTravel = QGeoRouteRequest::BicycleTravel,
        PublicTransitTravel = QGeoRouteRequest::PublicTransitTravel,
        TruckTravel = QGeoRouteRequest::TruckTravel
    };
    Q_ENUM(TravelMode)
    enum FeatureType {
        NoFeature = QGeoRouteRequest::NoFeature,
        TollFeature = QGeoRouteRequest::TollFeature,
        HighwayFeature = QGeoRouteRequest::HighwayFeature,
        PublicTransitFeature = QGeoRouteRequest::PublicTransitFeature,
        FerryFeature = QGeoRouteRequest::FerryFeature,
        TunnelFeature = QGeoRouteRequest::TunnelFeature,
        DirtRoadFeature = QGeoRouteRequest::DirtRoadFeature,
        ParksFeature = QGeoRouteRequest::ParksFeature,
        MotorPoolLaneFeature = QGeoRouteRequest::MotorPoolLaneFeature,
        TrafficFeature = QGeoRouteRequest::TrafficFeature
    };
    Q_ENUM(FeatureType)
    enum FeatureWeight {
        NeutralFeatureWeight = QGeoRouteRequest::NeutralFeatureWeight,
        PreferFeatureWeight = QGeoRouteRequest::PreferFeatureWeight,
        RequireFeatureWeight = QGeoRouteRequest::RequireFeatureWeight,
        AvoidFeatureWeight = QGeoRouteRequest::AvoidFeatureWeight,
        DisallowFeatureWeight = QGeoRouteRequest::DisallowFeatureWeight
    };
    Q_ENUM(FeatureWeight)
    enum RouteOptimization {
        ShortestRoute = QGeoRouteRequest::ShortestRoute,
        FastestRoute = QGeoRouteRequest::FastestRoute,
        MostEconomicRoute = QGeoRouteRequest::MostEconomicRoute,
        MostScenicRoute = QGeoRouteRequest::MostScenicRoute
    };
    Q_ENUM(RouteOptimization)
    enum SegmentDetail { NoSegmentData = 0, BasicSegmentData = 1 };
    Q_ENUM(SegmentDetail)
    enum ManeuverDetail { NoManeuvers = 0, BasicManeuvers = 1 };
    Q_ENUM(ManeuverDetail)

    explicit QDeclarativeGeoRouteQuery(QObject *parent = nullptr);

    int numberAlternativeRoutes() const { return m_request.numberAlternativeRoutes(); }
    void setNumberAlternativeRoutes(int number);
    int travelModes() const { return static_cast<int>(m_request.travelModes().toInt()); }
    void setTravelModes(int modes);
    int routeOptimizations() const { return static_cast<int>(m_request.routeOptimization().toInt()); }
    void setRouteOptimizations(int optimizations);
    SegmentDetail segmentDetail() const { return static_cast<SegmentDetail>(m_request.segmentDetail()); }
    void setSegmentDetail(SegmentDetail detail);
    ManeuverDetail maneuverDetail() const { return static_cast<ManeuverDetail>(m_request.maneuverDetail()); }
    void setManeuverDetail(ManeuverDetail detail);
    QList<QGeoCoordinate> waypoints() const { return m_request.waypoints(); }
    void setWaypoints(const QList<QGeoCoordinate> &waypoints);
    QList<QGeoRectangle> excludedAreas() const { return m_request.excludeAreas(); }
    void setExcludedAreas(const QList<QGeoRectangle> &areas);
    QList<int> featureTypes() const;
    QDateTime departureTime() const { return m_request.departureTime(); }
    void setDepartureTime(const QDateTime &time);

    Q_INVOKABLE void addWaypoint(const QGeoCoordinate &waypoint);
    Q_INVOKABLE void removeWaypoint(const QGeoCoordinate &waypoint);
    Q_INVOKABLE void clearWaypoints();
    Q_INVOKABLE void addExcludedArea(const QGeoRectangle &area);
    Q_INVOKABLE void removeExcludedArea(const QGeoRectangle &area);
    Q_INVOKABLE void clearExcludedAreas();
    Q_INVOKABLE void setFeatureWeight(int featureType, int featureWeight);
    Q_INVOKABLE int featureWeight(int featureType);
    Q_INVOKABLE void resetFeatureWeights();

    QGeoRouteRequest routeRequest() const { return m_request; }

    void classBegin() override { m_complete = false; }
    void componentComplete() override { m_complete = true; }

signals:
    void numberAlternativeRoutesChanged() { emitSignal(&QDeclarativeGeoRouteQuery::numberAlternativeRoutesChanged); }
    void travelModesChanged() { emitSignal(&QDeclarativeGeoRouteQuery::travelModesChanged); }
    void routeOptimizationsChanged() { emitSignal(&QDeclarativeGeoRouteQuery::routeOptimizationsChanged); }
    void segmentDetailChanged() { emitSignal(&QDeclarativeGeoRouteQuery::segmentDetailChanged); }
    void maneuverDetailChanged() { emitSignal(&QDeclarativeGeoRouteQuery::maneuverDetailChanged); }
    void waypointsChanged() { emitSignal(&QDeclarativeGeoRouteQuery::waypointsChanged); }
    void excludedAreasChanged() { emitSignal(&QDeclarativeGeoRouteQuery::excludedAreasChanged); }
    void featureTypesChanged() { emitSignal(&QDeclarativeGeoRouteQuery::featureTypesChanged); }
    void departureTimeChanged() { emitSignal(&QDeclarativeGeoRouteQuery::departureTimeChanged); }
    void queryDetailsChanged() { emitSignal(&QDeclarativeGeoRouteQuery::queryDetailsChanged); }

private:
    void changed();

    QGeoRouteRequest m_request;
    bool m_complete = true;
};

// RouteModel: the routes that a plugin finds for a RouteQuery.
class QDeclarativeGeoRouteModel : public QAbstractListModel, public QQmlParserStatus {
    Q_OBJECT
    Q_PROPERTY(QDeclarativeGeoServiceProvider *plugin READ plugin WRITE setPlugin NOTIFY pluginChanged)
    Q_PROPERTY(QDeclarativeGeoRouteQuery *query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool autoUpdate READ autoUpdate WRITE setAutoUpdate NOTIFY autoUpdateChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(RouteError error READ error NOTIFY errorChanged)
public:
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)
    enum RouteError {
        NoError = QGeoRouteReply::NoError,
        EngineNotSetError = QGeoRouteReply::EngineNotSetError,
        CommunicationError = QGeoRouteReply::CommunicationError,
        ParseError = QGeoRouteReply::ParseError,
        UnsupportedOptionError = QGeoRouteReply::UnsupportedOptionError,
        UnknownError = QGeoRouteReply::UnknownError,
        UnknownParameterError = 100,
        MissingRequiredParameterError
    };
    Q_ENUM(RouteError)
    enum Roles { RouteRole = Qt::UserRole + 500 };

    explicit QDeclarativeGeoRouteModel(QObject *parent = nullptr);
    ~QDeclarativeGeoRouteModel() override;

    QDeclarativeGeoServiceProvider *plugin() const { return m_plugin; }
    void setPlugin(QDeclarativeGeoServiceProvider *plugin);
    QDeclarativeGeoRouteQuery *query() const { return m_query; }
    void setQuery(QDeclarativeGeoRouteQuery *query);
    int count() const { return static_cast<int>(m_routes.size()); }
    bool autoUpdate() const { return m_autoUpdate; }
    void setAutoUpdate(bool autoUpdate);
    Status status() const { return m_status; }
    QString errorString() const { return m_errorString; }
    RouteError error() const { return m_error; }

    Q_INVOKABLE QGeoRoute get(int index);
    Q_INVOKABLE void update();
    Q_INVOKABLE void reset();
    Q_INVOKABLE void cancel();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override { m_complete = false; }
    void componentComplete() override;

signals:
    void countChanged() { emitSignal(&QDeclarativeGeoRouteModel::countChanged); }
    void pluginChanged() { emitSignal(&QDeclarativeGeoRouteModel::pluginChanged); }
    void queryChanged() { emitSignal(&QDeclarativeGeoRouteModel::queryChanged); }
    void autoUpdateChanged() { emitSignal(&QDeclarativeGeoRouteModel::autoUpdateChanged); }
    void statusChanged() { emitSignal(&QDeclarativeGeoRouteModel::statusChanged); }
    void errorChanged() { emitSignal(&QDeclarativeGeoRouteModel::errorChanged); }
    void routesChanged() { emitSignal(&QDeclarativeGeoRouteModel::routesChanged); }

private:
    void setStatus(Status status);
    void setError(RouteError error, const QString &errorString);
    void finished(QGeoRouteReply *reply);
    void abortRequest();
    void queryDetailsChanged();

    QPointer<QDeclarativeGeoServiceProvider> m_plugin;
    QPointer<QDeclarativeGeoRouteQuery> m_query;
    QPointer<QGeoRouteReply> m_reply;
    QList<QGeoRoute> m_routes;
    QString m_errorString;
    Status m_status = Null;
    RouteError m_error = NoError;
    bool m_autoUpdate = false;
    bool m_complete = true;
};
