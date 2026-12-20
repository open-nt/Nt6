// MIT License - see LICENSE
#include "qquickparticles_p.h"

#include "qsgpainternode_p.h"

#include <QtCore/qdebug.h>
#include <QtGui/qpainter.h>
#include <QtQml/qqml.h>
#include <QtQml/qqmlcontext.h>

#include "../qml/qqmlengine_p.h"

#include <algorithm>
#include <cmath>

using QtQuickPrivate::ParticleData;

namespace {

// Each channel between its value and a random one, by \a variation: Qt's spread of particle colours.
float mixRandom(qreal value, qreal variation, QRandomGenerator *random) {
    if (variation <= 0)
        return float(value);
    return float(qBound(0.0, value * (1 - variation) + random->generateDouble() * variation, 1.0));
}

// The pixel of a one-dimensional table at a fraction of a particle's life.
QColor tableAt(const QImage &table, double fraction) {
    if (table.isNull())
        return QColor(255, 255, 255, 255);
    const int x = qBound(0, int(std::lround(fraction * (table.width() - 1))), table.width() - 1);
    return QColor::fromRgba(table.pixel(x, table.height() / 2));
}

QQuickParticleSystem *painterSystemOfParent(QObject *object) {
    if (auto *item = qobject_cast<QQuickItem *>(object)) {
        if (auto *system = qobject_cast<QQuickParticleSystem *>(item->parentItem()))
            return system;
    }
    for (QObject *parent = object ? object->parent() : nullptr; parent; parent = parent->parent()) {
        if (auto *system = qobject_cast<QQuickParticleSystem *>(parent))
            return system;
        if (auto *group = qobject_cast<QQuickParticleGroup *>(parent)) {
            if (group->system())
                return group->system();
            continue;
        }
        break;
    }
    return nullptr;
}

} // namespace

// --- ParticlePainter -----------------------------------------------------------------------------------------------

QQuickParticlePainter::QQuickParticlePainter(QQuickItem *parent) : QQuickItem(parent) {}

QQuickParticlePainter::~QQuickParticlePainter() {
    if (m_system)
        m_system->unregisterPainter(this);
}

void QQuickParticlePainter::componentComplete() {
    QQuickItem::componentComplete();
    findSystem();
}

void QQuickParticlePainter::itemChange(ItemChange change, const ItemChangeData &value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemParentHasChanged && isComponentComplete())
        findSystem();
}

void QQuickParticlePainter::findSystem() {
    if (!m_system) {
        if (QQuickParticleSystem *system = painterSystemOfParent(this))
            setSystem(system);
    }
}

void QQuickParticlePainter::setSystem(QQuickParticleSystem *system) {
    if (m_system == system)
        return;
    if (m_system)
        m_system->unregisterPainter(this);
    reset();
    m_system = system;
    m_groupsResolved = false;
    if (system)
        system->registerPainter(this);
    update();
    emit systemChanged(system);
}

void QQuickParticlePainter::setGroups(const QStringList &groups) {
    if (m_groups == groups)
        return;
    m_groups = groups;
    m_groupsResolved = false;
    update();
    emit groupsChanged(groups);
}

bool QQuickParticlePainter::paintsGroup(int group) {
    if (m_groups.isEmpty())
        return group == 0;
    if (!m_groupsResolved && m_system) {
        m_groupIndexes = m_system->groupIndexes(m_groups);
        m_groupsResolved = true;
    }
    return m_groupIndexes.contains(group);
}

void QQuickParticlePainter::initialize(ParticleData &) {}

void QQuickParticlePainter::sync() { update(); }

void QQuickParticlePainter::particleDied(const ParticleData &) {}

void QQuickParticlePainter::reset() {}

// --- ImageParticle -------------------------------------------------------------------------------------------------

QQuickImageParticle::QQuickImageParticle(QQuickItem *parent) : QQuickParticlePainter(parent) {
    setFlag(ItemHasContents);
}

QQuickImageParticle::~QQuickImageParticle() = default;

void QQuickImageParticle::setImage(const QUrl &source) {
    if (m_source == source)
        return;
    m_source = source;
    m_tintCache.clear();
    updateStatus();
    update();
    emit imageChanged();
}

void QQuickImageParticle::updateStatus() {
    Status status = Null;
    if (!m_sprites.isEmpty()) {
        status = Ready;
        for (QQuickSprite *sprite : std::as_const(m_sprites)) {
            if (sprite->image().isNull())
                status = Error;
        }
    } else if (!m_source.isEmpty()) {
        status = QtQuickPrivate::loadSharedImage(m_source).isNull() ? Error : Ready;
    }
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged(status);
}

QQmlListProperty<QQuickSprite> QQuickImageParticle::sprites() {
    return QQmlListProperty<QQuickSprite>(this, nullptr, appendSprite, spriteCount, spriteAt, clearSprites);
}

void QQuickImageParticle::appendSprite(QQmlListProperty<QQuickSprite> *list, QQuickSprite *sprite) {
    auto *self = static_cast<QQuickImageParticle *>(list->object);
    if (!sprite)
        return;
    self->m_sprites.append(sprite);
    connect(sprite, &QQuickSprite::changed, self, [self] {
        self->m_tintCache.clear();
        self->updateStatus();
        self->update();
    });
    self->updateStatus();
}

qsizetype QQuickImageParticle::spriteCount(QQmlListProperty<QQuickSprite> *list) {
    return static_cast<QQuickImageParticle *>(list->object)->m_sprites.size();
}

QQuickSprite *QQuickImageParticle::spriteAt(QQmlListProperty<QQuickSprite> *list, qsizetype index) {
    return static_cast<QQuickImageParticle *>(list->object)->m_sprites.value(index);
}

void QQuickImageParticle::clearSprites(QQmlListProperty<QQuickSprite> *list) {
    auto *self = static_cast<QQuickImageParticle *>(list->object);
    self->m_sprites.clear();
    self->updateStatus();
}

void QQuickImageParticle::setColortable(const QUrl &table) {
    if (m_colorTableUrl == table)
        return;
    m_colorTableUrl = table;
    m_colorTable = QtQuickPrivate::loadSharedImage(table);
    update();
    emit colortableChanged();
}

void QQuickImageParticle::setSizetable(const QUrl &table) {
    if (m_sizeTableUrl == table)
        return;
    m_sizeTableUrl = table;
    m_sizeTable = QtQuickPrivate::loadSharedImage(table);
    update();
    emit sizetableChanged();
}

void QQuickImageParticle::setOpacitytable(const QUrl &table) {
    if (m_opacityTableUrl == table)
        return;
    m_opacityTableUrl = table;
    m_opacityTable = QtQuickPrivate::loadSharedImage(table);
    update();
    emit opacitytableChanged();
}

void QQuickImageParticle::setColor(const QColor &color) {
    if (m_color == color && m_colorSet)
        return;
    m_color = color;
    m_colorSet = true;
    emit colorChanged();
}

void QQuickImageParticle::setColorVariation(qreal variation) {
    if (m_colorVariation == variation)
        return;
    m_colorVariation = variation;
    setRedVariation(variation);
    setGreenVariation(variation);
    setBlueVariation(variation);
    emit colorVariationChanged();
}

#define NT_IMAGE_SETTER(Setter, member, signal, flag)                                                               \
    void QQuickImageParticle::Setter(qreal value) {                                                                 \
        flag = true;                                                                                                \
        if (member == value)                                                                                        \
            return;                                                                                                 \
        member = value;                                                                                             \
        emit signal(value);                                                                                         \
    }

NT_IMAGE_SETTER(setRedVariation, m_redVariation, redVariationChanged, m_colorSet)
NT_IMAGE_SETTER(setGreenVariation, m_greenVariation, greenVariationChanged, m_colorSet)
NT_IMAGE_SETTER(setBlueVariation, m_blueVariation, blueVariationChanged, m_colorSet)
NT_IMAGE_SETTER(setAlpha, m_alpha, alphaChanged, m_alphaSet)
NT_IMAGE_SETTER(setAlphaVariation, m_alphaVariation, alphaVariationChanged, m_alphaSet)
NT_IMAGE_SETTER(setRotation, m_rotation, rotationChanged, m_rotationSet)
NT_IMAGE_SETTER(setRotationVariation, m_rotationVariation, rotationVariationChanged, m_rotationSet)
NT_IMAGE_SETTER(setRotationVelocity, m_rotationVelocity, rotationVelocityChanged, m_rotationSet)
NT_IMAGE_SETTER(setRotationVelocityVariation, m_rotationVelocityVariation, rotationVelocityVariationChanged,
                m_rotationSet)

#undef NT_IMAGE_SETTER

void QQuickImageParticle::setAutoRotation(bool autoRotation) {
    m_rotationSet = true;
    if (m_autoRotation == autoRotation)
        return;
    m_autoRotation = autoRotation;
    emit autoRotationChanged(autoRotation);
}

void QQuickImageParticle::setXVector(QQuickDirection *direction) {
    if (m_xVector == direction)
        return;
    m_xVector = direction;
    emit xVectorChanged(direction);
}

void QQuickImageParticle::setYVector(QQuickDirection *direction) {
    if (m_yVector == direction)
        return;
    m_yVector = direction;
    emit yVectorChanged(direction);
}

void QQuickImageParticle::setSpritesInterpolate(bool interpolate) {
    if (m_spritesInterpolate == interpolate)
        return;
    m_spritesInterpolate = interpolate;
    emit spritesInterpolateChanged(interpolate);
}

void QQuickImageParticle::setEntryEffect(EntryEffect effect) {
    if (m_entryEffect == effect)
        return;
    m_entryEffect = effect;
    update();
    emit entryEffectChanged(effect);
}

void QQuickImageParticle::resetColor() {
    m_colorSet = false;
    m_alphaSet = false;
    m_color = Qt::white;
    m_colorVariation = m_redVariation = m_greenVariation = m_blueVariation = 0;
    m_alpha = 1;
    m_alphaVariation = 0;
    emit colorChanged();
}

void QQuickImageParticle::resetRotation() {
    m_rotationSet = false;
    m_rotation = m_rotationVariation = m_rotationVelocity = m_rotationVelocityVariation = 0;
    m_autoRotation = false;
    emit rotationChanged(0);
}

void QQuickImageParticle::resetDeformation() {
    m_xVector = nullptr;
    m_yVector = nullptr;
    emit xVectorChanged(nullptr);
    emit yVectorChanged(nullptr);
}

void QQuickImageParticle::initialize(ParticleData &particle) {
    QRandomGenerator *random = m_system->random();
    if (m_colorSet || m_alphaSet) {
        particle.red = mixRandom(double(m_color.redF()), m_redVariation, random);
        particle.green = mixRandom(double(m_color.greenF()), m_greenVariation, random);
        particle.blue = mixRandom(double(m_color.blueF()), m_blueVariation, random);
        particle.alpha = mixRandom(double(m_color.alphaF()) * m_alpha, m_alphaVariation, random);
    }
    if (m_rotationSet) {
        auto spreadOf = [random](qreal variation) {
            return variation > 0 ? random->bounded(-variation, variation) : 0.0;
        };
        particle.rotation = float(m_rotation + spreadOf(m_rotationVariation));
        particle.rotationVelocity = float(m_rotationVelocity + spreadOf(m_rotationVelocityVariation));
        particle.autoRotate = m_autoRotation;
    }
    if (m_xVector || m_yVector) {
        const QPointF position(particle.x, particle.y);
        const QPointF xv = m_xVector ? m_xVector->sample(position, this, m_system) : QPointF(1, 0);
        const QPointF yv = m_yVector ? m_yVector->sample(position, this, m_system) : QPointF(0, 1);
        particle.xVectorX = float(xv.x());
        particle.xVectorY = float(xv.y());
        particle.yVectorX = float(yv.x());
        particle.yVectorY = float(yv.y());
        particle.deformed = true;
    }
    if (!m_sprites.isEmpty())
        enterSprite(particle, 0, particle.t);
}

void QQuickImageParticle::enterSprite(ParticleData &particle, int sprite, double now) {
    const QQuickSprite *s = m_sprites.at(sprite);
    particle.sprite = sprite;
    particle.spriteStart = now;
    particle.frameDuration = float(s->sampleFrameDuration(m_system->random()));
    particle.frameOffset = s->randomStart() ? m_system->random()->bounded(s->frameCount()) : 0;
    if (particle.spriteGoal == sprite)
        particle.spriteGoal = -1;
}

namespace {

int spriteStepTowards(const QList<QQuickSprite *> &sprites, int from, int goal) {
    if (from < 0 || goal < 0 || from == goal)
        return -1;
    QList<int> previous(sprites.size(), -1);
    QList<int> queue{from};
    previous[from] = from;
    for (qsizetype head = 0; head < queue.size(); ++head) {
        const int at = queue.at(head);
        const QVariantMap to = sprites.at(at)->to();
        for (auto it = to.cbegin(); it != to.cend(); ++it) {
            const int next = QQuickSprite::indexOf(sprites, it.key());
            if (next < 0 || previous.at(next) >= 0)
                continue;
            previous[next] = at;
            if (next == goal) {
                int step = next;
                while (previous.at(step) != from)
                    step = previous.at(step);
                return step;
            }
            queue.append(next);
        }
    }
    return goal; // no way along the links: go straight there
}

} // namespace

void QQuickImageParticle::advanceSprite(ParticleData &particle, double now) {
    for (int guard = 0; guard < 64 && particle.sprite >= 0 && particle.sprite < m_sprites.size(); ++guard) {
        const QQuickSprite *s = m_sprites.at(particle.sprite);
        const double length = s->frameCount() * double(particle.frameDuration) / 1000.0;
        if (now - particle.spriteStart < length)
            return;
        const double end = particle.spriteStart + length;
        int next = spriteStepTowards(m_sprites, particle.sprite, particle.spriteGoal);
        if (next < 0)
            next = QQuickSprite::pickNext(m_sprites, particle.sprite, m_system->random());
        if (next < 0) {
            particle.spriteStart = end; // loops the same sprite
            continue;
        }
        enterSprite(particle, next, end);
    }
}

void QQuickImageParticle::sync() {
    if (m_system && !m_sprites.isEmpty()) {
        const double now = m_system->time();
        for (ParticleData &p : m_system->particles()) {
            if (!p.dead && paintsGroup(p.group))
                advanceSprite(p, now);
        }
    }
    update();
}

QImage QQuickImageParticle::tinted(const QImage &sheet, const QRect &frame, const QColor &color) {
    // Colours are kept at five bits a channel, so that particles of nearly the same colour share an image.
    const int r = color.red() >> 3, g = color.green() >> 3, b = color.blue() >> 3;
    const QString key = QStringLiteral("%1/%2,%3,%4,%5/%6,%7,%8")
                            .arg(sheet.cacheKey())
                            .arg(frame.x())
                            .arg(frame.y())
                            .arg(frame.width())
                            .arg(frame.height())
                            .arg(r)
                            .arg(g)
                            .arg(b);
    if (auto it = m_tintCache.constFind(key); it != m_tintCache.cend())
        return it.value();
    if (m_tintCache.size() > 1024)
        m_tintCache.clear();
    QImage image = sheet.copy(frame).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int fr = (r << 3) | (r >> 2), fg = (g << 3) | (g >> 2), fb = (b << 3) | (b >> 2);
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb p = line[x];
            line[x] = qRgba(qRed(p) * fr / 255, qGreen(p) * fg / 255, qBlue(p) * fb / 255, qAlpha(p));
        }
    }
    m_tintCache.insert(key, image);
    return image;
}

void QQuickImageParticle::paintParticles(QPainter *painter) {
    if (!m_system)
        return;
    const double now = m_system->time();
    const QImage plain = m_sprites.isEmpty() ? QtQuickPrivate::loadSharedImage(m_source) : QImage();
    if (m_sprites.isEmpty() && plain.isNull())
        return;
    const QTransform toPainter = QtQuickPrivate::itemTransform(m_system, this);
    const QTransform base = painter->worldTransform();
    const qreal baseOpacity = painter->opacity();
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    for (const ParticleData &p : m_system->particles()) {
        if (p.dead || p.t > now || !paintsGroup(p.group))
            continue;
        const bool finite = std::isfinite(p.lifeSpan);
        const double f = finite ? qBound(0.0, p.lifeFraction(now), 1.0) : 0.0;
        const double effect = finite && m_entryEffect != None ? QtQuickPrivate::entryFactor(f) : 1.0;
        double size = p.size(now);
        if (!m_sizeTable.isNull())
            size *= double(tableAt(m_sizeTable, f).alphaF());
        if (m_entryEffect == Scale)
            size *= effect;
        if (size <= 0)
            continue;
        const double fade = m_entryEffect == Fade ? effect : 1.0;
        const QColor table = tableAt(m_colorTable, f);
        double alpha = double(p.alpha) * double(table.alphaF());
        if (!m_opacityTable.isNull())
            alpha *= double(tableAt(m_opacityTable, f).alphaF());
        const QColor color = QColor::fromRgbF(double(p.red) * double(table.redF()),
                                              double(p.green) * double(table.greenF()),
                                              double(p.blue) * double(table.blueF()));

        QImage sheet = plain;
        QRect frame = plain.rect();
        if (p.sprite >= 0 && p.sprite < m_sprites.size()) {
            const QQuickSprite *sprite = m_sprites.at(p.sprite);
            sheet = sprite->image();
            const double clock = sprite->frameSync() ? now : now - p.spriteStart;
            int index = int(std::floor(clock * 1000.0 / double(p.frameDuration))) + p.frameOffset;
            index = index % sprite->frameCount();
            if (sprite->reverse())
                index = sprite->frameCount() - 1 - index;
            frame = sprite->frameRect(index);
        }
        if (sheet.isNull() || frame.isEmpty())
            continue;

        const QPointF at = toPainter.map(QPointF(p.posX(now), p.posY(now)));
        double angle = double(p.rotation) + double(p.rotationVelocity) * p.age(now);
        if (p.autoRotate)
            angle += std::atan2(p.velY(now), p.velX(now)) * 180.0 / M_PI;
        QTransform local;
        if (p.deformed)
            local = QTransform(double(p.xVectorX), double(p.xVectorY), double(p.yVectorX), double(p.yVectorY), 0, 0);
        local *= QTransform().rotate(angle);
        local *= QTransform::fromTranslate(at.x(), at.y());
        painter->setWorldTransform(local * base);
        const QRectF target(-size / 2, -size / 2, size, size);

        const bool white = color.red() == 255 && color.green() == 255 && color.blue() == 255;
        const QImage image = white ? sheet : tinted(sheet, frame, color);
        const QRectF source = white ? QRectF(frame) : QRectF(image.rect());
        if (alpha >= 0.999) {
            painter->setOpacity(baseOpacity * fade);
            painter->drawImage(target, image, source);
        } else {
            // Qt keeps the colour whole and lets alpha only decide how much shows through: take that much of
            // what is behind, then add the colour.
            painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
            painter->setOpacity(baseOpacity * fade * std::max(0.0, alpha));
            painter->drawImage(target, image, source);
            painter->setCompositionMode(QPainter::CompositionMode_Plus);
            painter->setOpacity(baseOpacity * fade);
            painter->drawImage(target, image, source);
            painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
        }
    }
    painter->setWorldTransform(base);
    painter->setOpacity(baseOpacity);
}

QSGNode *QQuickImageParticle::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) {
    if (oldNode)
        return oldNode;
    return new QtQuickPrivate::FunctionNode([this](QPainter *painter) { paintParticles(painter); });
}

// --- ItemParticle --------------------------------------------------------------------------------------------------

QQuickItemParticle::QQuickItemParticle(QQuickItem *parent) : QQuickParticlePainter(parent) {}

QQuickItemParticle::~QQuickItemParticle() = default;

void QQuickItemParticle::setFade(bool fade) {
    if (m_fade == fade)
        return;
    m_fade = fade;
    emit fadeChanged();
}

void QQuickItemParticle::setDelegate(QQmlComponent *delegate) {
    if (m_delegate == delegate)
        return;
    m_delegate = delegate;
    emit delegateChanged(delegate);
}

QQuickItem *QQuickItemParticle::createItem() {
    if (!m_delegate)
        return nullptr;
    QQmlContext *context = m_delegate->creationContext() ? m_delegate->creationContext() : qmlContext(this);
    if (!context)
        return nullptr;
    QObject *object = m_delegate->beginCreate(context);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (!item) {
        if (object)
            qWarning() << "ItemParticle: the delegate must make an Item";
        delete object;
        return nullptr;
    }
    item->setParent(this);
    item->setParentItem(this);
    m_delegate->completeCreate();
    item->setProperty("_ntItemParticleOwned", true);
    return item;
}

void QQuickItemParticle::release(QQuickItem *item) {
    if (!item)
        return;
    if (item->property("_ntItemParticleOwned").toBool()) {
        item->setVisible(false);
        item->deleteLater();
    } else {
        item->setVisible(false);
    }
}

void QQuickItemParticle::freeze(QQuickItem *item) {
    if (item && !m_frozen.contains(item))
        m_frozen.append(item);
}

void QQuickItemParticle::unfreeze(QQuickItem *item) {
    m_frozen.removeAll(item);
    // A frozen item whose particle died while it was frozen goes now.
    bool alive = false;
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it) {
        if (it.value() == item)
            alive = true;
    }
    if (item && !alive && !m_given.contains(item))
        release(item);
}

void QQuickItemParticle::take(QQuickItem *item, bool prioritize) {
    if (!item)
        return;
    item->setParentItem(this);
    item->setVisible(true);
    if (prioritize)
        m_pending.prepend(item);
    else
        m_pending.append(item);
}

void QQuickItemParticle::give(QQuickItem *item) {
    if (!item)
        return;
    for (auto it = m_items.begin(); it != m_items.end(); ++it) {
        if (it.value() != item)
            continue;
        const quint64 id = it.key();
        m_items.erase(it);
        m_given.append(item);
        if (m_system) {
            if (ParticleData *p = m_system->findParticle(id))
                m_system->kill(*p);
        }
        break;
    }
}

void QQuickItemParticle::particleDied(const ParticleData &particle) {
    QPointer<QQuickItem> item = m_items.take(particle.id);
    if (!item || m_frozen.contains(item) || m_given.contains(item))
        return;
    release(item);
}

void QQuickItemParticle::reset() {
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it)
        release(it.value());
    m_items.clear();
}

void QQuickItemParticle::sync() {
    if (!m_system)
        return;
    const double now = m_system->time();
    const QTransform toPainter = QtQuickPrivate::itemTransform(m_system, this);
    m_given.removeAll(nullptr);
    m_frozen.removeAll(nullptr);
    for (const ParticleData &p : m_system->particles()) {
        if (p.dead || p.t > now || !paintsGroup(p.group))
            continue;
        QPointer<QQuickItem> &slot = m_items[p.id];
        if (!slot) {
            while (!m_pending.isEmpty() && !slot)
                slot = m_pending.takeFirst();
            if (!slot)
                slot = createItem();
            if (!slot) {
                m_items.remove(p.id);
                continue;
            }
        }
        QQuickItem *item = slot;
        if (m_frozen.contains(item))
            continue;
        const QPointF at = toPainter.map(QPointF(p.posX(now), p.posY(now)));
        item->setPosition(at - QPointF(item->width() / 2, item->height() / 2));
        const bool finite = std::isfinite(p.lifeSpan);
        item->setOpacity(m_fade && finite ? QtQuickPrivate::entryFactor(qBound(0.0, p.lifeFraction(now), 1.0)) : 1.0);
    }
}

// --- Registration --------------------------------------------------------------------------------------------------

namespace {

struct Installer {
    Installer() {
        QtQmlPrivate::addEngineInitializer([](QtQmlPrivate::EngineData *) {
            static const bool registered = [] {
                const char *uri = "QtQuick.Particles";
                qmlRegisterModule(uri, 6, 10);
                for (int major : {2, 6}) {
                    qmlRegisterType<QQuickParticleSystem>(uri, major, 0, "ParticleSystem");
                    qmlRegisterType<QQuickParticleGroup>(uri, major, 0, "ParticleGroup");
                    qmlRegisterType<QQuickImageParticle>(uri, major, 0, "ImageParticle");
                    qmlRegisterType<QQuickItemParticle>(uri, major, 0, "ItemParticle");
                    qmlRegisterType<QQuickParticleEmitter>(uri, major, 0, "Emitter");
                    qmlRegisterType<QQuickTrailEmitter>(uri, major, 0, "TrailEmitter");
                    qmlRegisterType<QQuickEllipseExtruder>(uri, major, 0, "EllipseShape");
                    qmlRegisterType<QQuickLineExtruder>(uri, major, 0, "LineShape");
                    qmlRegisterType<QQuickMaskExtruder>(uri, major, 0, "MaskShape");
                    qmlRegisterType<QQuickPointDirection>(uri, major, 0, "PointDirection");
                    qmlRegisterType<QQuickAngleDirection>(uri, major, 0, "AngleDirection");
                    qmlRegisterType<QQuickTargetDirection>(uri, major, 0, "TargetDirection");
                    qmlRegisterType<QQuickCumulativeDirection>(uri, major, 0, "CumulativeDirection");
                    qmlRegisterType<QQuickParticleAffector>(uri, major, 0, "Affector");
                    qmlRegisterType<QQuickWanderAffector>(uri, major, 0, "Wander");
                    qmlRegisterType<QQuickFrictionAffector>(uri, major, 0, "Friction");
                    qmlRegisterType<QQuickAttractorAffector>(uri, major, 0, "Attractor");
                    qmlRegisterType<QQuickGravityAffector>(uri, major, 0, "Gravity");
                    qmlRegisterType<QQuickAgeAffector>(uri, major, 0, "Age");
                    qmlRegisterType<QQuickSpriteGoalAffector>(uri, major, 0, "SpriteGoal");
                    qmlRegisterType<QQuickGroupGoalAffector>(uri, major, 0, "GroupGoal");
                    qmlRegisterType<QQuickTurbulenceAffector>(uri, major, 0, "Turbulence");
                    qmlRegisterUncreatableType<QQuickParticlePainter>(
                        uri, major, 0, "ParticlePainter", QStringLiteral("ParticlePainter is an abstract type"));
                    qmlRegisterUncreatableType<QQuickDirection>(uri, major, 0, "NullVector",
                                                                QStringLiteral("Direction is an abstract type"));
                    qmlRegisterType<QQuickParticleExtruder>(uri, major, 0, "ParticleExtruder");
                    qmlRegisterAnonymousType<QQuickParticleHandle>(uri, major);
                }
                return true;
            }();
            (void)registered;
        });
    }
};

const Installer installer;

} // namespace

// The symbol that makes the linker keep this file, and with it the installer, in a static link.
extern "C" int nt_quick_particles_qml_types; // NOLINT(readability-identifier-naming)
int nt_quick_particles_qml_types = 1;        // NOLINT(readability-identifier-naming)

#include "moc_qquickparticles_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
