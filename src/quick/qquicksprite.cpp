// MIT License - see LICENSE
#include "qquicksprite_p.h"

#include "qquickimage_p.h"
#include "qsgpainternode_p.h"

#include <QtCore/qdebug.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qhash.h>
#include <QtCore/qpointer.h>
#include <QtCore/qrandom.h>
#include <QtCore/qtimer.h>
#include <QtGui/qpainter.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace QtQuickPrivate {

// --- The frame clock ---------------------------------------------------------------------------------------------

namespace {

class ClockDriver {
public:
    ClockDriver() {
        m_elapsed.start();
        m_timer.setInterval(16);
        QObject::connect(&m_timer, &QTimer::timeout, [this] { fireAll(); });
    }

    qint64 now() const { return m_manual ? m_manualNow : m_elapsed.elapsed(); }

    void add(FrameClock *clock) {
        if (std::find(m_clocks.begin(), m_clocks.end(), clock) == m_clocks.end())
            m_clocks.push_back(clock);
        if (!m_manual && !m_timer.isActive())
            m_timer.start();
    }

    void remove(FrameClock *clock) {
        m_clocks.erase(std::remove(m_clocks.begin(), m_clocks.end(), clock), m_clocks.end());
        if (m_clocks.empty())
            m_timer.stop();
    }

    void fireAll() {
        // A clock can stop itself, or another, while it ticks.
        const std::vector<FrameClock *> clocks = m_clocks;
        for (FrameClock *clock : clocks) {
            if (std::find(m_clocks.begin(), m_clocks.end(), clock) != m_clocks.end())
                clock->fire();
        }
    }

    void setManual(bool manual) {
        if (manual && !m_manual)
            m_manualNow = m_elapsed.elapsed();
        m_manual = manual;
        if (m_manual)
            m_timer.stop();
        else if (!m_clocks.empty())
            m_timer.start();
    }

    void advance(int msecs) {
        m_manualNow += msecs;
        fireAll();
    }

private:
    QTimer m_timer;
    QElapsedTimer m_elapsed;
    std::vector<FrameClock *> m_clocks;
    bool m_manual = false;
    qint64 m_manualNow = 0;
};

ClockDriver &driver() {
    static auto *instance = new ClockDriver; // lives as long as the process; a timer outlives no event loop here
    return *instance;
}

} // namespace

FrameClock::FrameClock(std::function<void(qint64)> tick) : m_tick(std::move(tick)) {}

FrameClock::~FrameClock() {
    if (m_active)
        driver().remove(this);
}

qint64 FrameClock::now() { return driver().now(); }

void FrameClock::start() {
    if (m_active)
        return;
    m_active = true;
    m_paused = false;
    m_base = now();
    driver().add(this);
}

void FrameClock::stop() {
    if (!m_active)
        return;
    m_active = false;
    m_paused = false;
    driver().remove(this);
}

void FrameClock::setPaused(bool paused) {
    if (!m_active || m_paused == paused)
        return;
    m_paused = paused;
    if (paused) {
        m_pausedAt = now();
        driver().remove(this);
    } else {
        m_base += now() - m_pausedAt;
        driver().add(this);
    }
}

qint64 FrameClock::time() const {
    if (!m_active)
        return 0;
    return (m_paused ? m_pausedAt : now()) - m_base;
}

void FrameClock::fire() {
    if (m_tick)
        m_tick(time());
}

void FrameClock::setManualForTesting(bool manual) { driver().setManual(manual); }

void FrameClock::advanceForTesting(int msecs) { driver().advance(msecs); }

// --- Shared images -----------------------------------------------------------------------------------------------

namespace {

// A white image whose alpha at each point is \a alpha of the distance from the centre, where the edge of the
// image is 1, and of the offsets along and across the nearest diagonal.
template <typename Alpha> QImage radialImage(int size, Alpha alpha) {
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    const qreal c = size / 2.0;
    for (int y = 0; y < size; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < size; ++x) {
            const qreal dx = (x + 0.5 - c) / c;
            const qreal dy = (y + 0.5 - c) / c;
            const qreal along = (std::abs(dx) + std::abs(dy)) / M_SQRT2;
            const qreal across = std::abs(std::abs(dx) - std::abs(dy)) / M_SQRT2;
            const int v = qBound(0, qRound(alpha(std::hypot(dx, dy), along, across) * 255), 255);
            line[x] = qRgba(v, v, v, v);
        }
    }
    return image;
}

// The shapes follow what Qt draws for its images of the same names, measured from its pixels.
QImage fuzzyDotImage() {
    return radialImage(64, [](qreal r, qreal, qreal) {
        const auto edge = [](qreal d) { return 1 / (1 + std::exp((d - 0.73) / 0.06)); };
        return edge(r) / edge(0);
    });
}

QImage glowDotImage() {
    return radialImage(64, [](qreal r, qreal, qreal) {
        const qreal core = 0.42 * std::max<qreal>(0, 1 - (r / 0.31) * (r / 0.31));
        const qreal halo = 0.157 * (r <= 0.55 ? 1.0 : std::max<qreal>(0, 1 - (r - 0.55) / 0.45));
        return core + halo;
    });
}

QImage starImage() {
    return radialImage(64, [](qreal r, qreal along, qreal across) {
        const qreal core = 0.82 * std::exp(-std::pow(r / 0.09, 4));
        const qreal glow = r > 0.05 ? 0.026 / r * std::max<qreal>(0, 1.1 - r) : 0.5;
        const qreal ray = along < 1 ? std::max<qreal>(0, 0.15 - 0.114 * along) : 0;
        return std::min<qreal>(1, core + glow + ray * std::exp(-(across * across) / (2 * 0.025 * 0.025)));
    });
}

QImage noiseImage(int size) {
    // Smooth value noise in three octaves: random values on coarse grids, blended with smoothstep.
    QRandomGenerator random(1234);
    struct Octave {
        int grid;
        qreal weight;
        std::vector<qreal> values;
    };
    std::vector<Octave> octaves = {{4, 0.55, {}}, {8, 0.3, {}}, {16, 0.15, {}}};
    for (Octave &octave : octaves) {
        octave.values.resize(static_cast<std::size_t>(octave.grid) * static_cast<std::size_t>(octave.grid));
        for (qreal &v : octave.values)
            v = random.generateDouble();
    }
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < size; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < size; ++x) {
            qreal sum = 0;
            for (const Octave &o : octaves) {
                auto at = [&o](int gx, int gy) {
                    return o.values[static_cast<std::size_t>(gy % o.grid) * static_cast<std::size_t>(o.grid) +
                                    static_cast<std::size_t>(gx % o.grid)];
                };
                const qreal fx = qreal(x) * o.grid / size;
                const qreal fy = qreal(y) * o.grid / size;
                const int gx = int(fx);
                const int gy = int(fy);
                qreal tx = fx - gx;
                qreal ty = fy - gy;
                tx = tx * tx * (3 - 2 * tx);
                ty = ty * ty * (3 - 2 * ty);
                const qreal top = at(gx, gy) + (at(gx + 1, gy) - at(gx, gy)) * tx;
                const qreal bottom = at(gx, gy + 1) + (at(gx + 1, gy + 1) - at(gx, gy + 1)) * tx;
                sum += (top + (bottom - top) * ty) * o.weight;
            }
            const int v = qBound(0, qRound((sum - 0.5) * 1.6 * 255 + 150), 255);
            line[x] = qRgba(v, v, v, 255);
        }
    }
    return image;
}

QImage particleResource(const QString &name) {
    if (name == QLatin1String("fuzzydot"))
        return fuzzyDotImage();
    if (name == QLatin1String("glowdot"))
        return glowDotImage();
    if (name == QLatin1String("star"))
        return starImage();
    if (name == QLatin1String("noise"))
        return noiseImage(256);
    return QImage();
}

} // namespace

QImage loadSharedImage(const QUrl &url) {
    if (url.isEmpty())
        return QImage();
    static QHash<QString, QImage> cache;
    const QString key = url.toString();
    if (auto it = cache.constFind(key); it != cache.cend())
        return it.value();
    QImage image;
    const QString path = url.path();
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    const QString folder = path.left(std::max<qsizetype>(slash, 0));
    if (folder.endsWith(QLatin1String("particleresources")) && path.endsWith(QLatin1String(".png"))) {
        const QString local = url.isLocalFile() ? url.toLocalFile() : QString();
        if (local.isEmpty() || !QFileInfo::exists(local))
            image = particleResource(path.mid(slash + 1).chopped(4));
    }
    if (image.isNull()) {
        QString error;
        image = QQuickImage::load(url, QSize(), &error);
        if (image.isNull())
            qWarning().noquote() << "QtQuick:" << error;
    }
    if (!image.isNull())
        image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    cache.insert(key, image);
    return image;
}

} // namespace QtQuickPrivate

// --- Sprite ------------------------------------------------------------------------------------------------------

QQuickSprite::QQuickSprite(QObject *parent) : QObject(parent) {}

QQuickSprite::~QQuickSprite() = default;

#define NT_SPRITE_SETTER(Setter, Type, member, signal)                                                              \
    void QQuickSprite::Setter(Type value) {                                                                         \
        if (member == value)                                                                                        \
            return;                                                                                                 \
        member = value;                                                                                             \
        emit signal();                                                                                              \
        emit changed();                                                                                             \
    }

NT_SPRITE_SETTER(setName, const QString &, m_name, nameChanged)
NT_SPRITE_SETTER(setSource, const QUrl &, m_source, sourceChanged)
NT_SPRITE_SETTER(setReverse, bool, m_reverse, reverseChanged)
NT_SPRITE_SETTER(setFrameSync, bool, m_frameSync, frameSyncChanged)
NT_SPRITE_SETTER(setFrameHeight, int, m_frameHeight, frameHeightChanged)
NT_SPRITE_SETTER(setFrameWidth, int, m_frameWidth, frameWidthChanged)
NT_SPRITE_SETTER(setFrameX, int, m_frameX, frameXChanged)
NT_SPRITE_SETTER(setFrameY, int, m_frameY, frameYChanged)
NT_SPRITE_SETTER(setFrameRate, qreal, m_frameRate, frameRateChanged)
NT_SPRITE_SETTER(setFrameRateVariation, qreal, m_frameRateVariation, frameRateVariationChanged)
NT_SPRITE_SETTER(setFrameDuration, int, m_frameDuration, frameDurationChanged)
NT_SPRITE_SETTER(setFrameDurationVariation, int, m_frameDurationVariation, frameDurationVariationChanged)
NT_SPRITE_SETTER(setRandomStart, bool, m_randomStart, randomStartChanged)
NT_SPRITE_SETTER(setTo, const QVariantMap &, m_to, toChanged)
NT_SPRITE_SETTER(setDuration, int, m_duration, durationChanged)
NT_SPRITE_SETTER(setDurationVariation, int, m_durationVariation, durationVariationChanged)

#undef NT_SPRITE_SETTER

void QQuickSprite::setFrameCount(int count) {
    count = std::max(1, count);
    if (m_frameCount == count)
        return;
    m_frameCount = count;
    emit frameCountChanged();
    emit changed();
}

void QQuickSprite::resetFrameRate() { setFrameRate(-1); }

void QQuickSprite::resetFrameDuration() { setFrameDuration(-1); }

QImage QQuickSprite::image() const { return QtQuickPrivate::loadSharedImage(m_source); }

QRect QQuickSprite::frameRect(int frame) const {
    const QImage sheet = image();
    if (sheet.isNull())
        return QRect();
    const int fw = m_frameWidth > 0 ? m_frameWidth : std::max(1, (sheet.width() - m_frameX) / m_frameCount);
    const int fh = m_frameHeight > 0 ? m_frameHeight : std::max(1, sheet.height() - m_frameY);
    frame = qBound(0, frame, m_frameCount - 1);
    const int onFirstRow = std::max(1, (sheet.width() - m_frameX) / fw);
    if (frame < onFirstRow)
        return QRect(m_frameX + frame * fw, m_frameY, fw, fh);
    // Frames that do not fit on the first row go on in the rows below it, from the left edge.
    const int perRow = std::max(1, sheet.width() / fw);
    const int rest = frame - onFirstRow;
    return QRect((rest % perRow) * fw, m_frameY + fh * (1 + rest / perRow), fw, fh);
}

qreal QQuickSprite::sampleFrameDuration(QRandomGenerator *random) const {
    auto spread = [random](qreal variation) {
        return random && variation > 0 ? random->bounded(-variation, variation) : 0.0;
    };
    if (m_frameRate > 0) {
        const qreal rate = m_frameRate + spread(m_frameRateVariation);
        return rate > 0 ? 1000.0 / rate : 1000.0;
    }
    if (m_frameDuration > 0)
        return std::max<qreal>(1, m_frameDuration + spread(m_frameDurationVariation));
    return 1000.0;
}

int QQuickSprite::indexOf(const QList<QQuickSprite *> &sprites, const QString &name) {
    for (qsizetype i = 0; i < sprites.size(); ++i) {
        if (sprites.at(i) && sprites.at(i)->name() == name)
            return int(i);
    }
    return -1;
}

int QQuickSprite::pickNext(const QList<QQuickSprite *> &sprites, int current, QRandomGenerator *random) {
    if (current < 0 || current >= sprites.size())
        return -1;
    const QVariantMap to = sprites.at(current)->to();
    qreal total = 0;
    for (auto it = to.cbegin(); it != to.cend(); ++it) {
        if (indexOf(sprites, it.key()) >= 0)
            total += std::max<qreal>(0, it.value().toDouble());
    }
    if (total <= 0)
        return -1;
    qreal pick = random ? random->bounded(total) : 0;
    for (auto it = to.cbegin(); it != to.cend(); ++it) {
        const int index = indexOf(sprites, it.key());
        if (index < 0)
            continue;
        pick -= std::max<qreal>(0, it.value().toDouble());
        if (pick < 0)
            return index;
    }
    return indexOf(sprites, to.lastKey());
}

namespace {

// The next sprite on the shortest way from \a from to \a goal along the to() links, or -1.
int stepTowards(const QList<QQuickSprite *> &sprites, int from, int goal) {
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
    return -1;
}

// Draws frame \a frame of \a sprite into \a target, and the next frame over it by \a blend when it is above 0.
void drawSpriteFrame(QPainter *painter, const QRectF &target, const QQuickSprite *sprite, int frame, int next,
                     qreal blend) {
    const QImage sheet = sprite->image();
    if (sheet.isNull())
        return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(target, sheet, QRectF(sprite->frameRect(frame)));
    if (blend > 0 && next >= 0 && next != frame) {
        const qreal opacity = painter->opacity();
        painter->setOpacity(opacity * blend);
        painter->drawImage(target, sheet, QRectF(sprite->frameRect(next)));
        painter->setOpacity(opacity);
    }
}

} // namespace

// --- AnimatedSprite ----------------------------------------------------------------------------------------------

QQuickAnimatedSprite::QQuickAnimatedSprite(QQuickItem *parent)
    : QQuickItem(parent), m_sprite(new QQuickSprite(this)), m_clock([this](qint64 msecs) { tick(msecs); }) {
    setFlag(ItemHasContents);
    connect(m_sprite, &QQuickSprite::changed, this, [this] {
        updateImplicitSize();
        update();
    });
}

QQuickAnimatedSprite::~QQuickAnimatedSprite() = default;

void QQuickAnimatedSprite::componentComplete() {
    QQuickItem::componentComplete();
    updateImplicitSize();
    if (m_running) {
        m_clock.start();
        m_clock.setPaused(m_paused);
    }
}

void QQuickAnimatedSprite::updateImplicitSize() {
    const QRect frame = m_sprite->frameRect(0);
    if (frame.isValid())
        setImplicitSize(frame.width(), frame.height());
}

void QQuickAnimatedSprite::setRunning(bool running) {
    if (m_running == running)
        return;
    m_running = running;
    if (isComponentComplete()) {
        if (running) {
            m_framesDone = 0;
            m_frameStart = 0;
            m_clock.start();
            m_clock.setPaused(m_paused);
        } else {
            m_clock.stop();
        }
    }
    emit runningChanged(running);
}

void QQuickAnimatedSprite::setInterpolate(bool interpolate) {
    if (m_interpolate == interpolate)
        return;
    m_interpolate = interpolate;
    update();
    emit interpolateChanged(interpolate);
}

void QQuickAnimatedSprite::setSource(const QUrl &source) {
    if (m_sprite->source() == source)
        return;
    m_sprite->setSource(source);
    emit sourceChanged(source);
}

void QQuickAnimatedSprite::setReverse(bool reverse) {
    if (m_sprite->reverse() == reverse)
        return;
    m_sprite->setReverse(reverse);
    emit reverseChanged(reverse);
}

void QQuickAnimatedSprite::setFrameSync(bool sync) {
    if (m_sprite->frameSync() == sync)
        return;
    m_sprite->setFrameSync(sync);
    emit frameSyncChanged(sync);
}

void QQuickAnimatedSprite::setFrameCount(int count) {
    if (m_sprite->frameCount() == count)
        return;
    m_sprite->setFrameCount(count);
    emit frameCountChanged(m_sprite->frameCount());
}

void QQuickAnimatedSprite::setFrameHeight(int height) {
    if (m_sprite->frameHeight() == height)
        return;
    m_sprite->setFrameHeight(height);
    emit frameHeightChanged(height);
}

void QQuickAnimatedSprite::setFrameWidth(int width) {
    if (m_sprite->frameWidth() == width)
        return;
    m_sprite->setFrameWidth(width);
    emit frameWidthChanged(width);
}

void QQuickAnimatedSprite::setFrameX(int x) {
    if (m_sprite->frameX() == x)
        return;
    m_sprite->setFrameX(x);
    emit frameXChanged(x);
}

void QQuickAnimatedSprite::setFrameY(int y) {
    if (m_sprite->frameY() == y)
        return;
    m_sprite->setFrameY(y);
    emit frameYChanged(y);
}

void QQuickAnimatedSprite::setFrameRate(qreal rate) {
    if (m_sprite->frameRate() == rate)
        return;
    m_sprite->setFrameRate(rate);
    emit frameRateChanged(rate);
}

void QQuickAnimatedSprite::resetFrameRate() { setFrameRate(-1); }

void QQuickAnimatedSprite::setFrameDuration(int duration) {
    if (m_sprite->frameDuration() == duration)
        return;
    m_sprite->setFrameDuration(duration);
    emit frameDurationChanged(duration);
}

void QQuickAnimatedSprite::resetFrameDuration() { setFrameDuration(-1); }

void QQuickAnimatedSprite::setLoops(int loops) {
    if (m_loops == loops)
        return;
    m_loops = loops;
    emit loopsChanged(loops);
}

void QQuickAnimatedSprite::setPaused(bool paused) {
    if (m_paused == paused)
        return;
    m_paused = paused;
    m_clock.setPaused(paused);
    emit pausedChanged(paused);
}

void QQuickAnimatedSprite::setCurrentFrame(int frame) {
    frame = qBound(0, frame, frameCount() - 1);
    m_frameStart = m_clock.time();
    m_progress = 0;
    if (m_currentFrame == frame)
        return;
    m_currentFrame = frame;
    update();
    emit currentFrameChanged(frame);
}

void QQuickAnimatedSprite::setFinishBehavior(FinishBehavior behavior) {
    if (m_finishBehavior == behavior)
        return;
    m_finishBehavior = behavior;
    emit finishBehaviorChanged(behavior);
}

void QQuickAnimatedSprite::start() {
    if (m_running)
        return;
    setRunning(true);
}

void QQuickAnimatedSprite::stop() { setRunning(false); }

void QQuickAnimatedSprite::restart() {
    setRunning(false);
    m_currentFrame = -1;
    setCurrentFrame(0);
    setRunning(true);
}

void QQuickAnimatedSprite::pause() { setPaused(true); }

void QQuickAnimatedSprite::resume() { setPaused(false); }

void QQuickAnimatedSprite::advance(int frames) {
    const int count = frameCount();
    setCurrentFrame(((m_currentFrame + frames) % count + count) % count);
}

void QQuickAnimatedSprite::tick(qint64 msecs) {
    const int count = frameCount();
    int steps = 0;
    if (m_sprite->frameSync()) {
        steps = 1;
        m_frameStart = msecs;
        m_progress = 0;
    } else {
        const qreal duration = m_sprite->sampleFrameDuration(nullptr);
        const qreal elapsed = qreal(msecs - m_frameStart) / duration;
        steps = int(std::floor(elapsed));
        m_progress = elapsed - steps;
        m_frameStart += qint64(std::llround(steps * duration));
    }
    if (steps <= 0) {
        if (m_interpolate)
            update();
        return;
    }
    m_framesDone += steps;
    if (m_loops > 0 && m_framesDone >= m_loops * count) {
        m_clock.stop();
        m_running = false;
        m_progress = 0;
        const int last = reverse() ? 0 : count - 1;
        const int first = reverse() ? count - 1 : 0;
        const int frame = m_finishBehavior == FinishAtFinalFrame ? last : first;
        if (frame != m_currentFrame) {
            m_currentFrame = frame;
            emit currentFrameChanged(frame);
        }
        update();
        emit runningChanged(false);
        emit finished();
        return;
    }
    const int step = reverse() ? -steps : steps;
    m_currentFrame = ((m_currentFrame + step) % count + count) % count;
    update();
    emit currentFrameChanged(m_currentFrame);
}

QSGNode *QQuickAnimatedSprite::updatePaintNode(QSGNode *, UpdatePaintNodeData *) {
    // A new node each time: the window deletes the old one when a different node comes back.
    const int count = frameCount();
    const int next = ((m_currentFrame + (reverse() ? -1 : 1)) % count + count) % count;
    const qreal blend = m_interpolate && m_running ? m_progress : 0;
    const QRectF target = boundingRect();
    return new QtQuickPrivate::FunctionNode([this, target, next, blend](QPainter *painter) {
        drawSpriteFrame(painter, target, m_sprite, m_currentFrame, next, blend);
    });
}

// --- SpriteSequence ----------------------------------------------------------------------------------------------

QQuickSpriteSequence::QQuickSpriteSequence(QQuickItem *parent)
    : QQuickItem(parent), m_clock([this](qint64 msecs) { tick(msecs); }),
      m_random(new QRandomGenerator(QRandomGenerator::global()->generate())) {
    setFlag(ItemHasContents);
}

QQuickSpriteSequence::~QQuickSpriteSequence() { delete m_random; }

QQmlListProperty<QQuickSprite> QQuickSpriteSequence::sprites() {
    return QQmlListProperty<QQuickSprite>(this, nullptr, appendSprite, spriteCount, spriteAt, clearSprites);
}

void QQuickSpriteSequence::appendSprite(QQmlListProperty<QQuickSprite> *list, QQuickSprite *sprite) {
    auto *self = static_cast<QQuickSpriteSequence *>(list->object);
    if (!sprite)
        return;
    self->m_sprites.append(sprite);
    connect(sprite, &QQuickSprite::changed, self, [self] { self->update(); });
}

qsizetype QQuickSpriteSequence::spriteCount(QQmlListProperty<QQuickSprite> *list) {
    return static_cast<QQuickSpriteSequence *>(list->object)->m_sprites.size();
}

QQuickSprite *QQuickSpriteSequence::spriteAt(QQmlListProperty<QQuickSprite> *list, qsizetype index) {
    return static_cast<QQuickSpriteSequence *>(list->object)->m_sprites.value(index);
}

void QQuickSpriteSequence::clearSprites(QQmlListProperty<QQuickSprite> *list) {
    static_cast<QQuickSpriteSequence *>(list->object)->m_sprites.clear();
}

void QQuickSpriteSequence::componentComplete() {
    QQuickItem::componentComplete();
    if (!m_sprites.isEmpty())
        enter(0, 0);
    if (m_running)
        m_clock.start();
}

void QQuickSpriteSequence::setRunning(bool running) {
    if (m_running == running)
        return;
    m_running = running;
    if (isComponentComplete()) {
        if (running) {
            m_clock.start();
            m_spriteStart = 0;
        } else {
            m_clock.stop();
        }
    }
    emit runningChanged(running);
}

void QQuickSpriteSequence::setInterpolate(bool interpolate) {
    if (m_interpolate == interpolate)
        return;
    m_interpolate = interpolate;
    update();
    emit interpolateChanged(interpolate);
}

void QQuickSpriteSequence::setGoalSprite(const QString &sprite) {
    if (m_goal == sprite)
        return;
    m_goal = sprite;
    emit goalSpriteChanged(sprite);
}

QString QQuickSpriteSequence::currentSprite() const {
    return m_current >= 0 && m_current < m_sprites.size() ? m_sprites.at(m_current)->name() : QString();
}

void QQuickSpriteSequence::jumpTo(const QString &sprite) {
    const int index = QQuickSprite::indexOf(m_sprites, sprite);
    if (index >= 0)
        enter(index, m_clock.time());
}

void QQuickSpriteSequence::enter(int sprite, qint64 msecs) {
    const bool changed = sprite != m_current;
    m_current = sprite;
    const QQuickSprite *s = m_sprites.at(sprite);
    m_frameDuration = s->sampleFrameDuration(m_random);
    m_frame = s->randomStart() ? m_random->bounded(s->frameCount()) : 0;
    m_progress = 0;
    m_spriteStart = msecs;
    const QRect frame = s->frameRect(0);
    if (frame.isValid())
        setImplicitSize(frame.width(), frame.height());
    update();
    if (changed)
        emit currentSpriteChanged(s->name());
}

void QQuickSpriteSequence::tick(qint64 msecs) {
    if (m_current < 0)
        return;
    const QQuickSprite *s = m_sprites.at(m_current);
    const qreal elapsed = s->frameSync() ? qreal(m_frame + 1) : qreal(msecs - m_spriteStart) / m_frameDuration;
    const int frame = int(std::floor(elapsed));
    if (frame >= s->frameCount()) {
        int next = stepTowards(m_sprites, m_current, QQuickSprite::indexOf(m_sprites, m_goal));
        if (next < 0)
            next = QQuickSprite::pickNext(m_sprites, m_current, m_random);
        enter(next < 0 ? m_current : next, msecs);
        return;
    }
    m_progress = elapsed - frame;
    if (frame != m_frame || m_interpolate) {
        m_frame = frame;
        if (s->frameSync())
            m_spriteStart = msecs - qint64(m_frame * m_frameDuration);
        update();
    }
}

QSGNode *QQuickSpriteSequence::updatePaintNode(QSGNode *, UpdatePaintNodeData *) {
    // A new node each time: the window deletes the old one when a different node comes back.
    if (m_current < 0)
        return nullptr;
    QQuickSprite *s = m_sprites.at(m_current);
    const int shown = s->reverse() ? s->frameCount() - 1 - m_frame : m_frame;
    const int next = s->reverse() ? shown - 1 : shown + 1;
    const qreal blend = m_interpolate && next >= 0 && next < s->frameCount() ? m_progress : 0;
    const QRectF target = boundingRect();
    QPointer<QQuickSprite> sprite(s);
    return new QtQuickPrivate::FunctionNode([sprite, target, shown, next, blend](QPainter *painter) {
        if (sprite)
            drawSpriteFrame(painter, target, sprite, shown, next, blend);
    });
}

#include "moc_qquicksprite_p.cpp" // NOLINT(bugprone-suspicious-include): generated by ntmoc
