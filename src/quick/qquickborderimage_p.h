// MIT License - see LICENSE
#pragma once

#include <QtCore/qurl.h>
#include <QtGui/qimage.h>
#include <QtQuick/qquickitem.h>

class QPainter;

// BorderImage.border: how far in from each edge of the image its corners and edges reach, in pixels of the image.
class QQuickScaleGrid : public QObject {
    Q_OBJECT
    Q_PROPERTY(int left READ left WRITE setLeft NOTIFY leftBorderChanged)
    Q_PROPERTY(int top READ top WRITE setTop NOTIFY topBorderChanged)
    Q_PROPERTY(int right READ right WRITE setRight NOTIFY rightBorderChanged)
    Q_PROPERTY(int bottom READ bottom WRITE setBottom NOTIFY bottomBorderChanged)

public:
    explicit QQuickScaleGrid(QObject *parent = nullptr);
    ~QQuickScaleGrid() override;

    int left() const { return m_left; }
    void setLeft(int left);
    int top() const { return m_top; }
    void setTop(int top);
    int right() const { return m_right; }
    void setRight(int right);
    int bottom() const { return m_bottom; }
    void setBottom(int bottom);

signals:
    void borderChanged() { emitSignal(&QQuickScaleGrid::borderChanged); }
    void leftBorderChanged() { emitSignal(&QQuickScaleGrid::leftBorderChanged); }
    void topBorderChanged() { emitSignal(&QQuickScaleGrid::topBorderChanged); }
    void rightBorderChanged() { emitSignal(&QQuickScaleGrid::rightBorderChanged); }
    void bottomBorderChanged() { emitSignal(&QQuickScaleGrid::bottomBorderChanged); }

private:
    int m_left = 0;
    int m_top = 0;
    int m_right = 0;
    int m_bottom = 0;
};

// BorderImage: an image cut into nine parts by its border; the corners keep their size, the edges and the middle
// stretch or repeat to fill the item.
class QQuickBorderImage : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QQuickScaleGrid *border READ border CONSTANT)
    Q_PROPERTY(TileMode horizontalTileMode READ horizontalTileMode WRITE setHorizontalTileMode NOTIFY
                   horizontalTileModeChanged)
    Q_PROPERTY(TileMode verticalTileMode READ verticalTileMode WRITE setVerticalTileMode NOTIFY verticalTileModeChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QSize sourceSize READ sourceSize WRITE setSourceSize RESET resetSourceSize NOTIFY sourceSizeChanged)
    Q_PROPERTY(bool asynchronous READ asynchronous WRITE setAsynchronous NOTIFY asynchronousChanged)
    Q_PROPERTY(bool cache READ cache WRITE setCache NOTIFY cacheChanged)
    Q_PROPERTY(bool mirror READ mirror WRITE setMirror NOTIFY mirrorChanged)

public:
    enum TileMode { Stretch, Repeat, Round };
    Q_ENUM(TileMode)
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)

    explicit QQuickBorderImage(QQuickItem *parent = nullptr);
    ~QQuickBorderImage() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    QQuickScaleGrid *border() const { return m_border; }
    TileMode horizontalTileMode() const { return m_horizontalTileMode; }
    void setHorizontalTileMode(TileMode mode);
    TileMode verticalTileMode() const { return m_verticalTileMode; }
    void setVerticalTileMode(TileMode mode);
    Status status() const { return m_status; }
    qreal progress() const { return m_status == Ready ? 1.0 : 0.0; }
    QSize sourceSize() const;
    void setSourceSize(const QSize &size);
    void resetSourceSize();
    bool asynchronous() const { return m_async; }
    void setAsynchronous(bool asynchronous);
    bool cache() const { return m_cache; }
    void setCache(bool cache);
    bool mirror() const { return m_mirror; }
    void setMirror(bool mirror);

    // Paints `image` into `target` cut by `margins` (left, top, right, bottom, in pixels of the image), with the
    // tile modes given.
    static void paintNinePatch(QPainter *painter, const QImage &image, const QRectF &target, const QMargins &margins,
                               TileMode horizontal, TileMode vertical, bool smooth);

signals:
    void sourceChanged(const QUrl &source) { emitSignal(&QQuickBorderImage::sourceChanged, source); }
    void horizontalTileModeChanged() { emitSignal(&QQuickBorderImage::horizontalTileModeChanged); }
    void verticalTileModeChanged() { emitSignal(&QQuickBorderImage::verticalTileModeChanged); }
    void statusChanged(QQuickBorderImage::Status status) { emitSignal(&QQuickBorderImage::statusChanged, status); }
    void progressChanged(qreal progress) { emitSignal(&QQuickBorderImage::progressChanged, progress); }
    void sourceSizeChanged() { emitSignal(&QQuickBorderImage::sourceSizeChanged); }
    void asynchronousChanged() { emitSignal(&QQuickBorderImage::asynchronousChanged); }
    void cacheChanged() { emitSignal(&QQuickBorderImage::cacheChanged); }
    void mirrorChanged() { emitSignal(&QQuickBorderImage::mirrorChanged); }

protected:
    void componentComplete() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    void reload();
    void setStatus(Status status);

    QUrl m_source;
    QImage m_image;
    QSize m_sourceSize;
    QQuickScaleGrid *m_border;
    TileMode m_horizontalTileMode = Stretch;
    TileMode m_verticalTileMode = Stretch;
    Status m_status = Null;
    bool m_async = false;
    bool m_cache = true;
    bool m_mirror = false;
};
