// MIT License - see LICENSE
#pragma once

#include <QtCore/qpointer.h>
#include <QtCore/qurl.h>
#include <QtGui/qimage.h>
#include <QtQuick/qquickimageprovider.h>
#include <QtQuick/qquickitem.h>

// Image: a picture read from a file or a resource, fitted to the item as its fill mode says.
class QQuickImage : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(FillMode fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QSize sourceSize READ sourceSize WRITE setSourceSize RESET resetSourceSize NOTIFY sourceSizeChanged)
    Q_PROPERTY(qreal paintedWidth READ paintedWidth NOTIFY paintedGeometryChanged)
    Q_PROPERTY(qreal paintedHeight READ paintedHeight NOTIFY paintedGeometryChanged)
    Q_PROPERTY(HAlignment horizontalAlignment READ horizontalAlignment WRITE setHorizontalAlignment NOTIFY
                   horizontalAlignmentChanged)
    Q_PROPERTY(
        VAlignment verticalAlignment READ verticalAlignment WRITE setVerticalAlignment NOTIFY verticalAlignmentChanged)
    Q_PROPERTY(bool asynchronous READ asynchronous WRITE setAsynchronous NOTIFY asynchronousChanged)
    Q_PROPERTY(bool cache READ cache WRITE setCache NOTIFY cacheChanged)
    Q_PROPERTY(bool mirror READ mirror WRITE setMirror NOTIFY mirrorChanged)
    Q_PROPERTY(bool mipmap READ mipmap WRITE setMipmap NOTIFY mipmapChanged)

public:
    enum Status { Null, Ready, Loading, Error };
    Q_ENUM(Status)
    enum FillMode { Stretch, PreserveAspectFit, PreserveAspectCrop, Tile, TileVertically, TileHorizontally, Pad };
    Q_ENUM(FillMode)
    enum HAlignment { AlignLeft = Qt::AlignLeft, AlignRight = Qt::AlignRight, AlignHCenter = Qt::AlignHCenter };
    Q_ENUM(HAlignment)
    enum VAlignment { AlignTop = Qt::AlignTop, AlignBottom = Qt::AlignBottom, AlignVCenter = Qt::AlignVCenter };
    Q_ENUM(VAlignment)

    explicit QQuickImage(QQuickItem *parent = nullptr);
    ~QQuickImage() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    FillMode fillMode() const { return m_fillMode; }
    void setFillMode(FillMode mode);
    Status status() const { return m_status; }
    qreal progress() const { return m_status == Ready ? 1.0 : 0.0; }
    QSize sourceSize() const;
    void setSourceSize(const QSize &size);
    void resetSourceSize();
    qreal paintedWidth() const { return m_painted.width(); }
    qreal paintedHeight() const { return m_painted.height(); }
    HAlignment horizontalAlignment() const { return m_hAlign; }
    void setHorizontalAlignment(HAlignment alignment);
    VAlignment verticalAlignment() const { return m_vAlign; }
    void setVerticalAlignment(VAlignment alignment);
    bool asynchronous() const { return m_async; }
    void setAsynchronous(bool asynchronous);
    bool cache() const { return m_cache; }
    void setCache(bool cache);
    bool mirror() const { return m_mirror; }
    void setMirror(bool mirror);
    bool mipmap() const { return m_mipmap; }
    void setMipmap(bool mipmap);

    // The image as read, for tests and for items that build on Image.
    QImage image() const { return m_image; }

    // Reads the image that `url` names: a local file, a "qrc:" resource, a "data:" URL, the "itemgrabber:" URL of a
    // live QQuickItemGrabResult or a path relative to the current directory. Returns a null image and sets `error`
    // when it cannot. "image://" URLs need the engine of an item, so only an Image reads them.
    static QImage load(const QUrl &url, const QSize &requestedSize, QString *error);

signals:
    void sourceChanged(const QUrl &source) { emitSignal(&QQuickImage::sourceChanged, source); }
    void fillModeChanged() { emitSignal(&QQuickImage::fillModeChanged); }
    void statusChanged(QQuickImage::Status status) { emitSignal(&QQuickImage::statusChanged, status); }
    void progressChanged(qreal progress) { emitSignal(&QQuickImage::progressChanged, progress); }
    void sourceSizeChanged() { emitSignal(&QQuickImage::sourceSizeChanged); }
    void paintedGeometryChanged() { emitSignal(&QQuickImage::paintedGeometryChanged); }
    void horizontalAlignmentChanged(QQuickImage::HAlignment alignment) {
        emitSignal(&QQuickImage::horizontalAlignmentChanged, alignment);
    }
    void verticalAlignmentChanged(QQuickImage::VAlignment alignment) {
        emitSignal(&QQuickImage::verticalAlignmentChanged, alignment);
    }
    void asynchronousChanged() { emitSignal(&QQuickImage::asynchronousChanged); }
    void cacheChanged() { emitSignal(&QQuickImage::cacheChanged); }
    void mirrorChanged() { emitSignal(&QQuickImage::mirrorChanged); }
    void mipmapChanged(bool mipmap) { emitSignal(&QQuickImage::mipmapChanged, mipmap); }

protected:
    void componentComplete() override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    // Shows `image` in place of the one read, as AnimatedImage does with each frame.
    void setCurrentImage(const QImage &image);
    // Reads the image again, when the source or the source size changes.
    virtual void reload();
    // The size sourceSize was set to; invalid when it was not.
    QSize requestedSourceSize() const { return m_sourceSize; }

private:
    // Loading from the image provider of the engine, for "image://<provider>/<id>" sources.
    void requestFromProvider();
    // Forgets the load in progress: a request on a thread is ignored when it ends, a response is cancelled.
    void cancelPending();
    // Shows `image`, or the Error status with `error` when it is null (the Null status without a source).
    void finishLoad(const QImage &image, const QString &error, const QSize &reportedSize = QSize());
    void updatePaintedGeometry();
    void setStatus(Status status);

    QUrl m_source;
    QImage m_image;
    QSize m_sourceSize;
    QSizeF m_painted;
    FillMode m_fillMode = Stretch;
    Status m_status = Null;
    HAlignment m_hAlign = AlignHCenter;
    VAlignment m_vAlign = AlignVCenter;
    bool m_async = false;
    bool m_cache = true;
    bool m_mirror = false;
    bool m_mipmap = false;
    QSize m_reportedSize;                     // the size of the original image, as an image provider reported it
    quint64 m_loadSerial = 0;                 // counts the loads, so that the end of a forgotten one is ignored
    QPointer<QQuickImageResponse> m_response; // the response of an asynchronous image provider, while it works
};
