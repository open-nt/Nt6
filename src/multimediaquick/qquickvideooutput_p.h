// MIT License - see LICENSE
#pragma once

#include <QtCore/qrect.h>
#include <QtGui/qimage.h>
#include <QtMultimedia/qvideoframe.h>
#include <QtMultimedia/qvideosink.h>
#include <QtQuick/qquickitem.h>

// The VideoOutput type of the QtMultimedia QML module: an item that shows the frames of its QVideoSink. A
// MediaPlayer or CaptureSession whose videoOutput is the item finds the sink, a direct child of the item.
class QQuickVideoOutput : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(FillMode fillMode READ fillMode WRITE setFillMode NOTIFY fillModeChanged)
    Q_PROPERTY(int orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY mirroredChanged)
    Q_PROPERTY(QRectF sourceRect READ sourceRect NOTIFY sourceRectChanged)
    Q_PROPERTY(QRectF contentRect READ contentRect NOTIFY contentRectChanged)
    Q_PROPERTY(QVideoSink *videoSink READ videoSink CONSTANT)
    Q_PROPERTY(EndOfStreamPolicy endOfStreamPolicy READ endOfStreamPolicy WRITE setEndOfStreamPolicy NOTIFY
                   endOfStreamPolicyChanged)
public:
    enum FillMode {
        Stretch = Qt::IgnoreAspectRatio,
        PreserveAspectFit = Qt::KeepAspectRatio,
        PreserveAspectCrop = Qt::KeepAspectRatioByExpanding
    };
    Q_ENUM(FillMode)

    enum EndOfStreamPolicy { ClearOutput, KeepLastFrame };
    Q_ENUM(EndOfStreamPolicy)

    explicit QQuickVideoOutput(QQuickItem *parent = nullptr);
    ~QQuickVideoOutput() override;

    FillMode fillMode() const { return m_fillMode; }
    void setFillMode(FillMode mode);

    int orientation() const { return m_orientation; }
    void setOrientation(int orientation);

    bool mirrored() const { return m_mirrored; }
    void setMirrored(bool mirrored);

    QRectF sourceRect() const;
    QRectF contentRect() const { return m_contentRect; }

    QVideoSink *videoSink() const { return m_sink; }

    EndOfStreamPolicy endOfStreamPolicy() const { return m_endOfStreamPolicy; }
    void setEndOfStreamPolicy(EndOfStreamPolicy policy);

    Q_INVOKABLE void clearOutput();

    // The frame on show, converted to an image, and the turn and mirroring it is drawn with.
    QImage image() const { return m_image; }
    int effectiveRotation() const;
    bool effectiveMirror() const;

signals:
    void fillModeChanged(QQuickVideoOutput::FillMode fillMode) {
        emitSignal(&QQuickVideoOutput::fillModeChanged, fillMode);
    }
    void orientationChanged() { emitSignal(&QQuickVideoOutput::orientationChanged); }
    void mirroredChanged() { emitSignal(&QQuickVideoOutput::mirroredChanged); }
    void sourceRectChanged() { emitSignal(&QQuickVideoOutput::sourceRectChanged); }
    void contentRectChanged() { emitSignal(&QQuickVideoOutput::contentRectChanged); }
    void endOfStreamPolicyChanged(QQuickVideoOutput::EndOfStreamPolicy policy) {
        emitSignal(&QQuickVideoOutput::endOfStreamPolicyChanged, policy);
    }

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void frameChanged(const QVideoFrame &frame);
    void updateGeometry();
    QSizeF orientedSize() const;

    QVideoSink *m_sink = nullptr;
    QVideoFrame m_frame;
    QImage m_image;
    QRectF m_contentRect;
    QSize m_frameSize;
    FillMode m_fillMode = PreserveAspectFit;
    EndOfStreamPolicy m_endOfStreamPolicy = ClearOutput;
    int m_orientation = 0;
    bool m_mirrored = false;
};
