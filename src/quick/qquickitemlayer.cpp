// MIT License - see LICENSE
#include "qquickitemlayer_p.h"

#include "qquickitem_p.h"
#include "qquickwindow_p.h"
#include "qsgpainternode_p.h"

#include <QtCore/qdebug.h>
#include <QtGui/qpainter.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>
#include <QtQml/qqmlengine.h>
#include <QtQuick/qquickitem.h>

#include <algorithm>
#include <cmath>

QQuickItemLayer::QQuickItemLayer(QQuickItem *item) : QObject(item), m_item(item) {}

QQuickItemLayer::~QQuickItemLayer() { dropEffectItem(); }

void QQuickItemLayer::changed() {
    QQuickItemPrivate::get(m_item)->dirty(false);
}

void QQuickItemLayer::dropEffectItem() {
    delete m_effectItem.data();
    m_effectItem = nullptr;
    m_effectFailed = false;
}

void QQuickItemLayer::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    if (!enabled)
        dropEffectItem();
    emit enabledChanged(enabled);
    changed();
}

void QQuickItemLayer::setEffect(QQmlComponent *effect) {
    if (m_effect == effect)
        return;
    m_effect = effect;
    dropEffectItem();
    emit effectChanged(effect);
    changed();
}

void QQuickItemLayer::setSamplerName(const QString &name) {
    if (m_samplerName == name)
        return;
    m_samplerName = name;
    dropEffectItem();
    emit samplerNameChanged(name);
    changed();
}

#define NT_LAYER_SETTER(Type, setter, member, signal)                                                                 \
    void QQuickItemLayer::setter(Type value) {                                                                         \
        if (member == value)                                                                                           \
            return;                                                                                                    \
        member = value;                                                                                                \
        emit signal(member);                                                                                           \
        changed();                                                                                                     \
    }

NT_LAYER_SETTER(bool, setSmooth, m_smooth, smoothChanged)
NT_LAYER_SETTER(bool, setMipmap, m_mipmap, mipmapChanged)
NT_LAYER_SETTER(bool, setLive, m_live, liveChanged)
NT_LAYER_SETTER(const QRectF &, setSourceRect, m_sourceRect, sourceRectChanged)
NT_LAYER_SETTER(const QSize &, setTextureSize, m_textureSize, textureSizeChanged)
NT_LAYER_SETTER(int, setFormat, m_format, formatChanged)
NT_LAYER_SETTER(int, setWrapMode, m_wrapMode, wrapModeChanged)
NT_LAYER_SETTER(int, setSamples, m_samples, samplesChanged)
NT_LAYER_SETTER(int, setTextureMirroring, m_textureMirroring, textureMirroringChanged)

#undef NT_LAYER_SETTER

QQuickItem *QQuickItemLayer::effectItem() {
    if (!m_enabled || !m_effect || m_effectFailed)
        return nullptr;
    if (m_effectItem)
        return m_effectItem;
    QQmlContext *context = m_effect->creationContext() ? m_effect->creationContext() : qmlContext(m_item);
    QObject *object = m_effect->beginCreate(context);
    auto *effect = qobject_cast<QQuickItem *>(object);
    if (!effect) {
        if (object)
            qWarning("layer.effect: the effect must be an Item");
        else
            qWarning().noquote() << m_effect->errorString();
        delete object;
        m_effectFailed = true;
        return nullptr;
    }
    effect->setParent(this);
    // The effect sees the layered item where a shader would see its texture: in the property samplerName names.
    if (!effect->setProperty(m_samplerName.toUtf8().constData(), QVariant::fromValue(m_item)))
        qWarning().noquote() << "layer.effect: the effect has no item property" << m_samplerName;
    m_effect->completeCreate();
    m_effectItem = effect;
    // The effect is no child of the item, but lives in its window, so that its changes are painted.
    if (m_item->window())
        QQuickItemPrivate::get(effect)->refWindow(m_item->window());
    connect(m_item, &QQuickItem::windowChanged, effect, [effect](QQuickWindow *window) {
        if (window)
            QQuickItemPrivate::get(effect)->refWindow(window);
        else
            QQuickItemPrivate::get(effect)->derefWindow();
    });
    return effect;
}

namespace QtQuickPrivate {

void paintItemTree(QPainter *painter, QQuickItem *item, bool root) {
    QQuickItemPrivate *d = QQuickItemPrivate::get(item);
    if (!root && (!d->explicitVisible || d->opacity <= 0))
        return;
    painter->save();
    if (!root) {
        painter->setTransform(d->itemToParentTransform(), true);
        painter->setOpacity(painter->opacity() * d->opacity);
        if (d->layer && d->layer->enabled()) {
            if (QQuickItem *effect = d->layer->effectItem()) {
                effect->setSize(item->size());
                paintItemTree(painter, effect, true);
                painter->restore();
                return;
            }
        }
    }
    if (d->clip)
        painter->setClipRect(item->clipRect(), Qt::IntersectClip);
    const QList<QQuickItem *> children = d->paintOrderChildItems();
    qsizetype i = 0;
    for (; i < children.size() && QQuickItemPrivate::get(children[i])->z < 0; ++i)
        paintItemTree(painter, children[i], false);
    if (QSGNode *node = d->ensurePaintNode(d->itemNode))
        renderTree(painter, node);
    for (; i < children.size(); ++i)
        paintItemTree(painter, children[i], false);
    painter->restore();
}

QImage renderItemImage(QQuickItem *item, const QSizeF &size, qreal scale) {
    const QSize pixels(std::max(1, static_cast<int>(std::ceil(size.width() * scale))),
                       std::max(1, static_cast<int>(std::ceil(size.height() * scale))));
    QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    if (!item || item->width() <= 0 || item->height() <= 0)
        return image;
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale * size.width() / item->width(), scale * size.height() / item->height());
    paintItemTree(&p, item, true);
    p.end();
    return image;
}

qreal deviceScale(QPainter *painter) {
    const qreal transform = std::sqrt(std::abs(painter->worldTransform().determinant()));
    const qreal ratio = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
    return std::max<qreal>(1.0, transform * ratio);
}

} // namespace QtQuickPrivate

#include "moc_qquickitemlayer_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
