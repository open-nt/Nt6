// MIT License - see LICENSE
#pragma once

// Item.layer: the grouped property that renders an item, with its children, as one image, and can draw that image
// through an effect such as MultiEffect. Nt draws with QPainter, so a layer is an image made when the item is
// painted, not a texture.

#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtCore/qsize.h>
#include <QtCore/qstring.h>
#include <QtGui/qimage.h>
#include <QtQml/qqmlcomponent.h>

class QPainter;
class QQuickItem;

class QQuickItemLayer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QQmlComponent *effect READ effect WRITE setEffect NOTIFY effectChanged)
    Q_PROPERTY(QString samplerName READ samplerName WRITE setSamplerName NOTIFY samplerNameChanged)
    Q_PROPERTY(bool smooth READ smooth WRITE setSmooth NOTIFY smoothChanged)
    Q_PROPERTY(bool mipmap READ mipmap WRITE setMipmap NOTIFY mipmapChanged)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(QRectF sourceRect READ sourceRect WRITE setSourceRect NOTIFY sourceRectChanged)
    Q_PROPERTY(QSize textureSize READ textureSize WRITE setTextureSize NOTIFY textureSizeChanged)
    Q_PROPERTY(int format READ format WRITE setFormat NOTIFY formatChanged)
    Q_PROPERTY(int wrapMode READ wrapMode WRITE setWrapMode NOTIFY wrapModeChanged)
    Q_PROPERTY(int samples READ samples WRITE setSamples NOTIFY samplesChanged)
    Q_PROPERTY(int textureMirroring READ textureMirroring WRITE setTextureMirroring NOTIFY textureMirroringChanged)

public:
    explicit QQuickItemLayer(QQuickItem *item);
    ~QQuickItemLayer() override;

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    QQmlComponent *effect() const { return m_effect; }
    void setEffect(QQmlComponent *effect);
    QString samplerName() const { return m_samplerName; }
    void setSamplerName(const QString &name);
    bool smooth() const { return m_smooth; }
    void setSmooth(bool smooth);
    bool mipmap() const { return m_mipmap; }
    void setMipmap(bool mipmap);
    bool live() const { return m_live; }
    void setLive(bool live);
    QRectF sourceRect() const { return m_sourceRect; }
    void setSourceRect(const QRectF &rect);
    QSize textureSize() const { return m_textureSize; }
    void setTextureSize(const QSize &size);
    int format() const { return m_format; }
    void setFormat(int format);
    int wrapMode() const { return m_wrapMode; }
    void setWrapMode(int mode);
    int samples() const { return m_samples; }
    void setSamples(int samples);
    int textureMirroring() const { return m_textureMirroring; }
    void setTextureMirroring(int mirroring);

    // The item that the effect component made, with the layered item as its source; null without an effect.
    QQuickItem *effectItem();

signals:
    void enabledChanged(bool enabled) { emitSignal(&QQuickItemLayer::enabledChanged, enabled); }
    void effectChanged(QQmlComponent *component) { emitSignal(&QQuickItemLayer::effectChanged, component); }
    void samplerNameChanged(const QString &name) { emitSignal(&QQuickItemLayer::samplerNameChanged, name); }
    void smoothChanged(bool smooth) { emitSignal(&QQuickItemLayer::smoothChanged, smooth); }
    void mipmapChanged(bool mipmap) { emitSignal(&QQuickItemLayer::mipmapChanged, mipmap); }
    void liveChanged(bool live) { emitSignal(&QQuickItemLayer::liveChanged, live); }
    void sourceRectChanged(const QRectF &rect) { emitSignal(&QQuickItemLayer::sourceRectChanged, rect); }
    void textureSizeChanged(const QSize &size) { emitSignal(&QQuickItemLayer::textureSizeChanged, size); }
    void formatChanged(int format) { emitSignal(&QQuickItemLayer::formatChanged, format); }
    void wrapModeChanged(int mode) { emitSignal(&QQuickItemLayer::wrapModeChanged, mode); }
    void samplesChanged(int samples) { emitSignal(&QQuickItemLayer::samplesChanged, samples); }
    void textureMirroringChanged(int mirroring) {
        emitSignal(&QQuickItemLayer::textureMirroringChanged, mirroring);
    }

private:
    void dropEffectItem();
    void changed();

    QQuickItem *m_item;
    bool m_enabled = false;
    QPointer<QQmlComponent> m_effect;
    QString m_samplerName = QStringLiteral("source");
    bool m_smooth = false;
    bool m_mipmap = false;
    bool m_live = true;
    QRectF m_sourceRect;
    QSize m_textureSize;
    int m_format = 0;
    int m_wrapMode = 0;
    int m_samples = 0;
    int m_textureMirroring = 1;
    QPointer<QQuickItem> m_effectItem;
    bool m_effectFailed = false;
};

namespace QtQuickPrivate {

// Paints `item` and its children with `painter`, in the coordinates of `item`. The root is painted whatever its
// own visibility, position and opacity (a source of an effect is usually hidden); its children only if they are
// visible. A child with a layer effect is painted through its effect.
void paintItemTree(QPainter *painter, QQuickItem *item, bool root = true);
// `item` drawn stretched over `size` units at `scale` pixels per unit, in premultiplied ARGB.
QImage renderItemImage(QQuickItem *item, const QSizeF &size, qreal scale);
// Device pixels per unit for what `painter` paints now: its transformation and the pixel ratio of its device.
qreal deviceScale(QPainter *painter);

} // namespace QtQuickPrivate
