// MIT License - see LICENSE
#pragma once

// QtQuick.Effects: MultiEffect and RectangularShadow, computed on the CPU. A MultiEffect renders its source item
// (and its mask item) into images each frame it is painted, applies blur, shadow, colour changes and the mask,
// and keeps the result until the source or a setting changes.

#include <QtCore/qmargins.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrect.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimage.h>
#include <QtGui/qvectornd.h>
#include <QtQuick/qquickitem.h>

class QQuickMultiEffect : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool autoPaddingEnabled READ autoPaddingEnabled WRITE setAutoPaddingEnabled NOTIFY
                   autoPaddingEnabledChanged)
    Q_PROPERTY(QRectF paddingRect READ paddingRect WRITE setPaddingRect NOTIFY paddingRectChanged)
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(qreal contrast READ contrast WRITE setContrast NOTIFY contrastChanged)
    Q_PROPERTY(qreal saturation READ saturation WRITE setSaturation NOTIFY saturationChanged)
    Q_PROPERTY(qreal colorization READ colorization WRITE setColorization NOTIFY colorizationChanged)
    Q_PROPERTY(QColor colorizationColor READ colorizationColor WRITE setColorizationColor NOTIFY
                   colorizationColorChanged)
    Q_PROPERTY(bool blurEnabled READ blurEnabled WRITE setBlurEnabled NOTIFY blurEnabledChanged)
    Q_PROPERTY(qreal blur READ blur WRITE setBlur NOTIFY blurChanged)
    Q_PROPERTY(int blurMax READ blurMax WRITE setBlurMax NOTIFY blurMaxChanged)
    Q_PROPERTY(qreal blurMultiplier READ blurMultiplier WRITE setBlurMultiplier NOTIFY blurMultiplierChanged)
    Q_PROPERTY(bool shadowEnabled READ shadowEnabled WRITE setShadowEnabled NOTIFY shadowEnabledChanged)
    Q_PROPERTY(qreal shadowOpacity READ shadowOpacity WRITE setShadowOpacity NOTIFY shadowOpacityChanged)
    Q_PROPERTY(qreal shadowBlur READ shadowBlur WRITE setShadowBlur NOTIFY shadowBlurChanged)
    Q_PROPERTY(qreal shadowHorizontalOffset READ shadowHorizontalOffset WRITE setShadowHorizontalOffset NOTIFY
                   shadowHorizontalOffsetChanged)
    Q_PROPERTY(qreal shadowVerticalOffset READ shadowVerticalOffset WRITE setShadowVerticalOffset NOTIFY
                   shadowVerticalOffsetChanged)
    Q_PROPERTY(QColor shadowColor READ shadowColor WRITE setShadowColor NOTIFY shadowColorChanged)
    Q_PROPERTY(qreal shadowScale READ shadowScale WRITE setShadowScale NOTIFY shadowScaleChanged)
    Q_PROPERTY(bool maskEnabled READ maskEnabled WRITE setMaskEnabled NOTIFY maskEnabledChanged)
    Q_PROPERTY(QQuickItem *maskSource READ maskSource WRITE setMaskSource NOTIFY maskSourceChanged)
    Q_PROPERTY(qreal maskThresholdMin READ maskThresholdMin WRITE setMaskThresholdMin NOTIFY maskThresholdMinChanged)
    Q_PROPERTY(qreal maskSpreadAtMin READ maskSpreadAtMin WRITE setMaskSpreadAtMin NOTIFY maskSpreadAtMinChanged)
    Q_PROPERTY(qreal maskThresholdMax READ maskThresholdMax WRITE setMaskThresholdMax NOTIFY maskThresholdMaxChanged)
    Q_PROPERTY(qreal maskSpreadAtMax READ maskSpreadAtMax WRITE setMaskSpreadAtMax NOTIFY maskSpreadAtMaxChanged)
    Q_PROPERTY(bool maskInverted READ maskInverted WRITE setMaskInverted NOTIFY maskInvertedChanged)
    Q_PROPERTY(QRectF itemRect READ itemRect NOTIFY itemRectChanged)
    Q_PROPERTY(QString fragmentShader READ fragmentShader NOTIFY fragmentShaderChanged)
    Q_PROPERTY(QString vertexShader READ vertexShader NOTIFY vertexShaderChanged)
    Q_PROPERTY(bool hasProxySource READ hasProxySource NOTIFY hasProxySourceChanged)

public:
    explicit QQuickMultiEffect(QQuickItem *parent = nullptr);
    ~QQuickMultiEffect() override;

    QQuickItem *source() const { return m_source; }
    void setSource(QQuickItem *source);
    bool autoPaddingEnabled() const { return m_autoPadding; }
    void setAutoPaddingEnabled(bool enabled);
    QRectF paddingRect() const { return m_paddingRect; }
    void setPaddingRect(const QRectF &rect);
    qreal brightness() const { return m_brightness; }
    void setBrightness(qreal value);
    qreal contrast() const { return m_contrast; }
    void setContrast(qreal value);
    qreal saturation() const { return m_saturation; }
    void setSaturation(qreal value);
    qreal colorization() const { return m_colorization; }
    void setColorization(qreal value);
    QColor colorizationColor() const { return m_colorizationColor; }
    void setColorizationColor(const QColor &color);
    bool blurEnabled() const { return m_blurEnabled; }
    void setBlurEnabled(bool enabled);
    qreal blur() const { return m_blur; }
    void setBlur(qreal value);
    int blurMax() const { return m_blurMax; }
    void setBlurMax(int value);
    qreal blurMultiplier() const { return m_blurMultiplier; }
    void setBlurMultiplier(qreal value);
    bool shadowEnabled() const { return m_shadowEnabled; }
    void setShadowEnabled(bool enabled);
    qreal shadowOpacity() const { return m_shadowOpacity; }
    void setShadowOpacity(qreal value);
    qreal shadowBlur() const { return m_shadowBlur; }
    void setShadowBlur(qreal value);
    qreal shadowHorizontalOffset() const { return m_shadowHorizontalOffset; }
    void setShadowHorizontalOffset(qreal value);
    qreal shadowVerticalOffset() const { return m_shadowVerticalOffset; }
    void setShadowVerticalOffset(qreal value);
    QColor shadowColor() const { return m_shadowColor; }
    void setShadowColor(const QColor &color);
    qreal shadowScale() const { return m_shadowScale; }
    void setShadowScale(qreal value);
    bool maskEnabled() const { return m_maskEnabled; }
    void setMaskEnabled(bool enabled);
    QQuickItem *maskSource() const { return m_maskSource; }
    void setMaskSource(QQuickItem *source);
    qreal maskThresholdMin() const { return m_maskThresholdMin; }
    void setMaskThresholdMin(qreal value);
    qreal maskSpreadAtMin() const { return m_maskSpreadAtMin; }
    void setMaskSpreadAtMin(qreal value);
    qreal maskThresholdMax() const { return m_maskThresholdMax; }
    void setMaskThresholdMax(qreal value);
    qreal maskSpreadAtMax() const { return m_maskSpreadAtMax; }
    void setMaskSpreadAtMax(qreal value);
    bool maskInverted() const { return m_maskInverted; }
    void setMaskInverted(bool inverted);
    QRectF itemRect() const;
    QString fragmentShader() const { return QString(); }
    QString vertexShader() const { return QString(); }
    bool hasProxySource() const;

    // The effect as it would be painted, at `scale` device pixels per unit, and where its top left lies in item
    // coordinates. Used by the paint node, and by tests.
    QImage renderEffect(qreal scale, QPointF *topLeft);

signals:
    void sourceChanged() { emitSignal(&QQuickMultiEffect::sourceChanged); }
    void autoPaddingEnabledChanged() { emitSignal(&QQuickMultiEffect::autoPaddingEnabledChanged); }
    void paddingRectChanged() { emitSignal(&QQuickMultiEffect::paddingRectChanged); }
    void brightnessChanged() { emitSignal(&QQuickMultiEffect::brightnessChanged); }
    void contrastChanged() { emitSignal(&QQuickMultiEffect::contrastChanged); }
    void saturationChanged() { emitSignal(&QQuickMultiEffect::saturationChanged); }
    void colorizationChanged() { emitSignal(&QQuickMultiEffect::colorizationChanged); }
    void colorizationColorChanged() { emitSignal(&QQuickMultiEffect::colorizationColorChanged); }
    void blurEnabledChanged() { emitSignal(&QQuickMultiEffect::blurEnabledChanged); }
    void blurChanged() { emitSignal(&QQuickMultiEffect::blurChanged); }
    void blurMaxChanged() { emitSignal(&QQuickMultiEffect::blurMaxChanged); }
    void blurMultiplierChanged() { emitSignal(&QQuickMultiEffect::blurMultiplierChanged); }
    void shadowEnabledChanged() { emitSignal(&QQuickMultiEffect::shadowEnabledChanged); }
    void shadowOpacityChanged() { emitSignal(&QQuickMultiEffect::shadowOpacityChanged); }
    void shadowBlurChanged() { emitSignal(&QQuickMultiEffect::shadowBlurChanged); }
    void shadowHorizontalOffsetChanged() { emitSignal(&QQuickMultiEffect::shadowHorizontalOffsetChanged); }
    void shadowVerticalOffsetChanged() { emitSignal(&QQuickMultiEffect::shadowVerticalOffsetChanged); }
    void shadowColorChanged() { emitSignal(&QQuickMultiEffect::shadowColorChanged); }
    void shadowScaleChanged() { emitSignal(&QQuickMultiEffect::shadowScaleChanged); }
    void maskEnabledChanged() { emitSignal(&QQuickMultiEffect::maskEnabledChanged); }
    void maskSourceChanged() { emitSignal(&QQuickMultiEffect::maskSourceChanged); }
    void maskThresholdMinChanged() { emitSignal(&QQuickMultiEffect::maskThresholdMinChanged); }
    void maskSpreadAtMinChanged() { emitSignal(&QQuickMultiEffect::maskSpreadAtMinChanged); }
    void maskThresholdMaxChanged() { emitSignal(&QQuickMultiEffect::maskThresholdMaxChanged); }
    void maskSpreadAtMaxChanged() { emitSignal(&QQuickMultiEffect::maskSpreadAtMaxChanged); }
    void maskInvertedChanged() { emitSignal(&QQuickMultiEffect::maskInvertedChanged); }
    void itemRectChanged() { emitSignal(&QQuickMultiEffect::itemRectChanged); }
    void fragmentShaderChanged() { emitSignal(&QQuickMultiEffect::fragmentShaderChanged); }
    void vertexShaderChanged() { emitSignal(&QQuickMultiEffect::vertexShaderChanged); }
    void hasProxySourceChanged() { emitSignal(&QQuickMultiEffect::hasProxySourceChanged); }
    void shaderChanged() { emitSignal(&QQuickMultiEffect::shaderChanged); }

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    // The padding around the item that the effect draws into: left, top, right and bottom, in item units.
    QMarginsF padding() const;
    void changed();

    QPointer<QQuickItem> m_source;
    QPointer<QQuickItem> m_maskSource;
    bool m_autoPadding = true;
    QRectF m_paddingRect;
    qreal m_brightness = 0;
    qreal m_contrast = 0;
    qreal m_saturation = 0;
    qreal m_colorization = 0;
    QColor m_colorizationColor = QColor(255, 0, 0);
    bool m_blurEnabled = false;
    qreal m_blur = 0;
    int m_blurMax = 32;
    qreal m_blurMultiplier = 0;
    bool m_shadowEnabled = false;
    qreal m_shadowOpacity = 1;
    qreal m_shadowBlur = 1;
    qreal m_shadowHorizontalOffset = 0;
    qreal m_shadowVerticalOffset = 0;
    QColor m_shadowColor = QColor(0, 0, 0);
    qreal m_shadowScale = 1;
    bool m_maskEnabled = false;
    qreal m_maskThresholdMin = 0;
    qreal m_maskSpreadAtMin = 0;
    qreal m_maskThresholdMax = 1;
    qreal m_maskSpreadAtMax = 0;
    bool m_maskInverted = false;
    QRectF m_lastItemRect;

    // The last inputs and result, reused while nothing changes.
    QImage m_cachedSource;
    QImage m_cachedMask;
    QImage m_cachedResult;
    qreal m_cachedScale = 0;
    bool m_settingsChanged = true;
    bool m_rendering = false;
};

class QQuickRectangularShadow : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QVector2D offset READ offset WRITE setOffset NOTIFY offsetChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(qreal blur READ blur WRITE setBlur NOTIFY blurChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY radiusChanged)
    Q_PROPERTY(qreal spread READ spread WRITE setSpread NOTIFY spreadChanged)
    Q_PROPERTY(bool cached READ isCached WRITE setCached NOTIFY cachedChanged)
    Q_PROPERTY(QQuickItem *material READ material WRITE setMaterial NOTIFY materialChanged)

public:
    explicit QQuickRectangularShadow(QQuickItem *parent = nullptr);
    ~QQuickRectangularShadow() override;

    QVector2D offset() const { return m_offset; }
    void setOffset(const QVector2D &offset);
    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    qreal blur() const { return m_blur; }
    void setBlur(qreal blur);
    qreal radius() const { return m_radius; }
    void setRadius(qreal radius);
    qreal spread() const { return m_spread; }
    void setSpread(qreal spread);
    bool isCached() const { return m_cached; }
    void setCached(bool cached);
    QQuickItem *material() const { return m_material; }
    void setMaterial(QQuickItem *material);

    // The shadow as it would be painted, at `scale` device pixels per unit, and where its top left lies.
    QImage renderShadow(qreal scale, QPointF *topLeft);

signals:
    void offsetChanged() { emitSignal(&QQuickRectangularShadow::offsetChanged); }
    void colorChanged() { emitSignal(&QQuickRectangularShadow::colorChanged); }
    void blurChanged() { emitSignal(&QQuickRectangularShadow::blurChanged); }
    void radiusChanged() { emitSignal(&QQuickRectangularShadow::radiusChanged); }
    void spreadChanged() { emitSignal(&QQuickRectangularShadow::spreadChanged); }
    void cachedChanged() { emitSignal(&QQuickRectangularShadow::cachedChanged); }
    void materialChanged() { emitSignal(&QQuickRectangularShadow::materialChanged); }

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QVector2D m_offset;
    QColor m_color = QColor(0, 0, 0);
    qreal m_blur = 10;
    qreal m_radius = 0;
    qreal m_spread = 0;
    bool m_cached = false;
    QPointer<QQuickItem> m_material;
    QImage m_cachedResult;
    qreal m_cachedScale = 0;
    QPointF m_cachedTopLeft;
};
