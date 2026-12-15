// MIT License - see LICENSE
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qmargins.h>
#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtPositioning/qgeocircle.h>
#include <QtPositioning/qgeocoordinate.h>
#include <QtPositioning/qgeopath.h>
#include <QtPositioning/qgeopolygon.h>
#include <QtPositioning/qgeorectangle.h>
#include <QtPositioning/qgeoshape.h>
#include <QtWidgets/qwidget.h>

#include <memory>

class QGeoRoute;

class QGeoMapWidget : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QGeoCoordinate center READ center WRITE setCenter NOTIFY centerChanged)
    Q_PROPERTY(qreal zoomLevel READ zoomLevel WRITE setZoomLevel NOTIFY zoomLevelChanged)
    Q_PROPERTY(qreal minimumZoomLevel READ minimumZoomLevel WRITE setMinimumZoomLevel)
    Q_PROPERTY(qreal maximumZoomLevel READ maximumZoomLevel WRITE setMaximumZoomLevel)
    Q_PROPERTY(QString tileUrlTemplate READ tileUrlTemplate WRITE setTileUrlTemplate NOTIFY tileSourceChanged)
    Q_PROPERTY(QString offlineDirectory READ offlineDirectory WRITE setOfflineDirectory NOTIFY tileSourceChanged)
    Q_PROPERTY(QString cacheDirectory READ cacheDirectory WRITE setCacheDirectory)
    Q_PROPERTY(QString userAgent READ userAgent WRITE setUserAgent)
    Q_PROPERTY(QString copyrightText READ copyrightText WRITE setCopyrightText)
    Q_PROPERTY(bool networkEnabled READ isNetworkEnabled WRITE setNetworkEnabled)
    Q_PROPERTY(bool scaleBarVisible READ isScaleBarVisible WRITE setScaleBarVisible)
    Q_PROPERTY(bool interactive READ isInteractive WRITE setInteractive)

public:
    explicit QGeoMapWidget(QWidget *parent = nullptr);
    ~QGeoMapWidget() override;

    QGeoCoordinate center() const;
    qreal zoomLevel() const;
    qreal minimumZoomLevel() const;
    void setMinimumZoomLevel(qreal level);
    qreal maximumZoomLevel() const;
    void setMaximumZoomLevel(qreal level);
    QGeoRectangle visibleRegion() const;
    void fitViewportToGeoShape(const QGeoShape &shape, const QMargins &margins = QMargins(16, 16, 16, 16));
    QPointF fromCoordinate(const QGeoCoordinate &coordinate, bool clipToViewPort = true) const;
    QGeoCoordinate toCoordinate(const QPointF &position, bool clipToViewPort = true) const;
    void pan(int dx, int dy);

    QString tileUrlTemplate() const;
    void setTileUrlTemplate(const QString &urlTemplate);
    QString offlineDirectory() const;
    void setOfflineDirectory(const QString &directory);
    QString cacheDirectory() const;
    void setCacheDirectory(const QString &directory);
    QString userAgent() const;
    void setUserAgent(const QString &userAgent);
    QString copyrightText() const;
    void setCopyrightText(const QString &text);
    bool isNetworkEnabled() const;
    void setNetworkEnabled(bool enabled);
    bool isScaleBarVisible() const;
    void setScaleBarVisible(bool visible);
    bool isInteractive() const;
    void setInteractive(bool interactive);
    int pendingTileCount() const;
    void clearTileCache();

    int addMarker(const QGeoCoordinate &coordinate, const QColor &color = QColor(220, 40, 40),
                  const QString &label = QString());
    int addMarker(const QGeoCoordinate &coordinate, const QImage &icon, const QPointF &anchor,
                  const QString &label = QString());
    int addPolyline(const QGeoPath &path, const QColor &color = QColor(30, 110, 230), qreal width = 3);
    int addPolygon(const QGeoPolygon &polygon, const QColor &borderColor = QColor(30, 110, 230),
                   const QColor &fillColor = QColor(30, 110, 230, 60), qreal borderWidth = 2);
    int addCircle(const QGeoCircle &circle, const QColor &borderColor = QColor(30, 110, 230),
                  const QColor &fillColor = QColor(30, 110, 230, 60), qreal borderWidth = 2);
    int addRoute(const QGeoRoute &route, const QColor &color = QColor(30, 110, 230), qreal width = 5);
    bool setItemCoordinate(int id, const QGeoCoordinate &coordinate);
    bool setItemShape(int id, const QGeoShape &shape);
    bool setItemVisible(int id, bool visible);
    bool setItemLabel(int id, const QString &label);
    bool removeItem(int id);
    void clearItems();
    QList<int> items() const;
    int itemAt(const QPointF &position) const;

public slots:
    void setCenter(const QGeoCoordinate &center);
    void setZoomLevel(qreal level);

signals:
    void centerChanged(const QGeoCoordinate &center);
    void zoomLevelChanged(qreal zoomLevel);
    void clicked(const QGeoCoordinate &coordinate);
    void itemClicked(int id);
    void tileSourceChanged();
    void tilesLoaded();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void zoomAround(qreal level, const QPointF &anchor);
    void requestTiles();
    struct Data;
    std::unique_ptr<Data> d;
};
