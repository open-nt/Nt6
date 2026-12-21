// MIT License - see LICENSE
#pragma once

// Sprites of QtQuick: Sprite (one animation in a sprite sheet), AnimatedSprite (one animation drawn as an item)
// and SpriteSequence (a state machine of sprites drawn as an item), with the frame clock that drives them and
// the particle system. ImageParticle draws particles with Sprites too.

#include <QtCore/qelapsedtimer.h>
#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qurl.h>
#include <QtCore/qvariant.h>
#include <QtGui/qimage.h>
#include <QtQml/qqmllist.h>
#include <QtQuick/qquickitem.h>

#include <functional>

class QRandomGenerator;

namespace QtQuickPrivate {

// A clock that calls a function about sixty times a second with the milliseconds it has run, not counting the
// time it was paused. Tests make every clock manual and move them on by hand.
class FrameClock {
public:
    explicit FrameClock(std::function<void(qint64)> tick);
    ~FrameClock();
    FrameClock(const FrameClock &) = delete;
    FrameClock &operator=(const FrameClock &) = delete;

    void start();
    void stop();
    void setPaused(bool paused);
    bool isActive() const { return m_active; }
    bool isPaused() const { return m_paused; }
    qint64 time() const;

    // In manual mode the clocks do not run by themselves: advanceForTesting() moves all of them on.
    static void setManualForTesting(bool manual);
    static void advanceForTesting(int msecs);
    static qint64 now();

    void fire();

private:
    std::function<void(qint64)> m_tick;
    bool m_active = false;
    bool m_paused = false;
    qint64 m_base = 0;
    qint64 m_pausedAt = 0;
};

// The image of a URL, loaded once and shared; the particle resources of Qt (qrc:///particleresources/*.png)
// are drawn by Nt.
QImage loadSharedImage(const QUrl &url);

} // namespace QtQuickPrivate

// Sprite { source: "sheet.png"; frameCount: 4; frameDuration: 100; to: { "next": 1 } }
class QQuickSprite : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool reverse READ reverse WRITE setReverse NOTIFY reverseChanged)
    Q_PROPERTY(bool frameSync READ frameSync WRITE setFrameSync NOTIFY frameSyncChanged)
    Q_PROPERTY(int frames READ frameCount WRITE setFrameCount NOTIFY frameCountChanged)
    Q_PROPERTY(int frameCount READ frameCount WRITE setFrameCount NOTIFY frameCountChanged)
    Q_PROPERTY(int frameHeight READ frameHeight WRITE setFrameHeight NOTIFY frameHeightChanged)
    Q_PROPERTY(int frameWidth READ frameWidth WRITE setFrameWidth NOTIFY frameWidthChanged)
    Q_PROPERTY(int frameX READ frameX WRITE setFrameX NOTIFY frameXChanged)
    Q_PROPERTY(int frameY READ frameY WRITE setFrameY NOTIFY frameYChanged)
    Q_PROPERTY(qreal frameRate READ frameRate WRITE setFrameRate RESET resetFrameRate NOTIFY frameRateChanged)
    Q_PROPERTY(qreal frameRateVariation READ frameRateVariation WRITE setFrameRateVariation NOTIFY
                   frameRateVariationChanged)
    Q_PROPERTY(int frameDuration READ frameDuration WRITE setFrameDuration RESET resetFrameDuration NOTIFY
                   frameDurationChanged)
    Q_PROPERTY(int frameDurationVariation READ frameDurationVariation WRITE setFrameDurationVariation NOTIFY
                   frameDurationVariationChanged)
    Q_PROPERTY(bool randomStart READ randomStart WRITE setRandomStart NOTIFY randomStartChanged)
    Q_PROPERTY(QVariantMap to READ to WRITE setTo NOTIFY toChanged)
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY durationChanged)
    Q_PROPERTY(int durationVariation READ durationVariation WRITE setDurationVariation NOTIFY
                   durationVariationChanged)

public:
    explicit QQuickSprite(QObject *parent = nullptr);
    ~QQuickSprite() override;

    QString name() const { return m_name; }
    void setName(const QString &name);
    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);
    bool reverse() const { return m_reverse; }
    void setReverse(bool reverse);
    bool frameSync() const { return m_frameSync; }
    void setFrameSync(bool sync);
    int frameCount() const { return m_frameCount; }
    void setFrameCount(int count);
    int frameHeight() const { return m_frameHeight; }
    void setFrameHeight(int height);
    int frameWidth() const { return m_frameWidth; }
    void setFrameWidth(int width);
    int frameX() const { return m_frameX; }
    void setFrameX(int x);
    int frameY() const { return m_frameY; }
    void setFrameY(int y);
    qreal frameRate() const { return m_frameRate; }
    void setFrameRate(qreal rate);
    void resetFrameRate();
    qreal frameRateVariation() const { return m_frameRateVariation; }
    void setFrameRateVariation(qreal variation);
    int frameDuration() const { return m_frameDuration; }
    void setFrameDuration(int duration);
    void resetFrameDuration();
    int frameDurationVariation() const { return m_frameDurationVariation; }
    void setFrameDurationVariation(int variation);
    bool randomStart() const { return m_randomStart; }
    void setRandomStart(bool random);
    QVariantMap to() const { return m_to; }
    void setTo(const QVariantMap &to);
    int duration() const { return m_duration; }
    void setDuration(int duration);
    int durationVariation() const { return m_durationVariation; }
    void setDurationVariation(int variation);

    // The image of the sprite, the rectangle of a frame in it, and the milliseconds a frame lasts (one sample,
    // with the variation, drawn from random when it is given).
    QImage image() const;
    QRect frameRect(int frame) const;
    qreal sampleFrameDuration(QRandomGenerator *random) const;
    // The sprite that follows this one in \a sprites, by the weights of to(), or -1 to stay.
    static int pickNext(const QList<QQuickSprite *> &sprites, int current, QRandomGenerator *random);
    static int indexOf(const QList<QQuickSprite *> &sprites, const QString &name);

signals:
    void nameChanged() { emitSignal(&QQuickSprite::nameChanged); }
    void sourceChanged() { emitSignal(&QQuickSprite::sourceChanged); }
    void reverseChanged() { emitSignal(&QQuickSprite::reverseChanged); }
    void frameSyncChanged() { emitSignal(&QQuickSprite::frameSyncChanged); }
    void frameCountChanged() { emitSignal(&QQuickSprite::frameCountChanged); }
    void frameHeightChanged() { emitSignal(&QQuickSprite::frameHeightChanged); }
    void frameWidthChanged() { emitSignal(&QQuickSprite::frameWidthChanged); }
    void frameXChanged() { emitSignal(&QQuickSprite::frameXChanged); }
    void frameYChanged() { emitSignal(&QQuickSprite::frameYChanged); }
    void frameRateChanged() { emitSignal(&QQuickSprite::frameRateChanged); }
    void frameRateVariationChanged() { emitSignal(&QQuickSprite::frameRateVariationChanged); }
    void frameDurationChanged() { emitSignal(&QQuickSprite::frameDurationChanged); }
    void frameDurationVariationChanged() { emitSignal(&QQuickSprite::frameDurationVariationChanged); }
    void randomStartChanged() { emitSignal(&QQuickSprite::randomStartChanged); }
    void toChanged() { emitSignal(&QQuickSprite::toChanged); }
    void durationChanged() { emitSignal(&QQuickSprite::durationChanged); }
    void durationVariationChanged() { emitSignal(&QQuickSprite::durationVariationChanged); }
    // Emitted when anything that changes how the sprite is drawn changes.
    void changed() { emitSignal(&QQuickSprite::changed); }

private:
    QString m_name;
    QUrl m_source;
    bool m_reverse = false;
    bool m_frameSync = false;
    int m_frameCount = 1;
    int m_frameHeight = 0;
    int m_frameWidth = 0;
    int m_frameX = 0;
    int m_frameY = 0;
    qreal m_frameRate = -1;
    qreal m_frameRateVariation = 0;
    int m_frameDuration = -1;
    int m_frameDurationVariation = 0;
    bool m_randomStart = false;
    QVariantMap m_to;
    int m_duration = -1;
    int m_durationVariation = 0;
};

// AnimatedSprite { source: "sheet.png"; frameCount: 8; frameDuration: 80 }
class QQuickAnimatedSprite : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool interpolate READ interpolate WRITE setInterpolate NOTIFY interpolateChanged)
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool reverse READ reverse WRITE setReverse NOTIFY reverseChanged)
    Q_PROPERTY(bool frameSync READ frameSync WRITE setFrameSync NOTIFY frameSyncChanged)
    Q_PROPERTY(int frameCount READ frameCount WRITE setFrameCount NOTIFY frameCountChanged)
    Q_PROPERTY(int frameHeight READ frameHeight WRITE setFrameHeight NOTIFY frameHeightChanged)
    Q_PROPERTY(int frameWidth READ frameWidth WRITE setFrameWidth NOTIFY frameWidthChanged)
    Q_PROPERTY(int frameX READ frameX WRITE setFrameX NOTIFY frameXChanged)
    Q_PROPERTY(int frameY READ frameY WRITE setFrameY NOTIFY frameYChanged)
    Q_PROPERTY(qreal frameRate READ frameRate WRITE setFrameRate RESET resetFrameRate NOTIFY frameRateChanged)
    Q_PROPERTY(int frameDuration READ frameDuration WRITE setFrameDuration RESET resetFrameDuration NOTIFY
                   frameDurationChanged)
    Q_PROPERTY(int loops READ loops WRITE setLoops NOTIFY loopsChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(int currentFrame READ currentFrame WRITE setCurrentFrame NOTIFY currentFrameChanged)
    Q_PROPERTY(FinishBehavior finishBehavior READ finishBehavior WRITE setFinishBehavior NOTIFY
                   finishBehaviorChanged)

public:
    enum Loops { Infinite = -1 };
    Q_ENUM(Loops)
    enum FinishBehavior { FinishAtInitialFrame, FinishAtFinalFrame };
    Q_ENUM(FinishBehavior)

    explicit QQuickAnimatedSprite(QQuickItem *parent = nullptr);
    ~QQuickAnimatedSprite() override;

    bool running() const { return m_running; }
    void setRunning(bool running);
    bool interpolate() const { return m_interpolate; }
    void setInterpolate(bool interpolate);
    QUrl source() const { return m_sprite->source(); }
    void setSource(const QUrl &source);
    bool reverse() const { return m_sprite->reverse(); }
    void setReverse(bool reverse);
    bool frameSync() const { return m_sprite->frameSync(); }
    void setFrameSync(bool sync);
    int frameCount() const { return m_sprite->frameCount(); }
    void setFrameCount(int count);
    int frameHeight() const { return m_sprite->frameHeight(); }
    void setFrameHeight(int height);
    int frameWidth() const { return m_sprite->frameWidth(); }
    void setFrameWidth(int width);
    int frameX() const { return m_sprite->frameX(); }
    void setFrameX(int x);
    int frameY() const { return m_sprite->frameY(); }
    void setFrameY(int y);
    qreal frameRate() const { return m_sprite->frameRate(); }
    void setFrameRate(qreal rate);
    void resetFrameRate();
    int frameDuration() const { return m_sprite->frameDuration(); }
    void setFrameDuration(int duration);
    void resetFrameDuration();
    int loops() const { return m_loops; }
    void setLoops(int loops);
    bool paused() const { return m_paused; }
    void setPaused(bool paused);
    int currentFrame() const { return m_currentFrame; }
    void setCurrentFrame(int frame);
    FinishBehavior finishBehavior() const { return m_finishBehavior; }
    void setFinishBehavior(FinishBehavior behavior);

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void advance(int frames = 1);

signals:
    void runningChanged(bool running) { emitSignal(&QQuickAnimatedSprite::runningChanged, running); }
    void interpolateChanged(bool interpolate) {
        emitSignal(&QQuickAnimatedSprite::interpolateChanged, interpolate);
    }
    void sourceChanged(const QUrl &source) { emitSignal(&QQuickAnimatedSprite::sourceChanged, source); }
    void reverseChanged(bool reverse) { emitSignal(&QQuickAnimatedSprite::reverseChanged, reverse); }
    void frameSyncChanged(bool frameSync) { emitSignal(&QQuickAnimatedSprite::frameSyncChanged, frameSync); }
    void frameCountChanged(int frameCount) { emitSignal(&QQuickAnimatedSprite::frameCountChanged, frameCount); }
    void frameHeightChanged(int frameHeight) {
        emitSignal(&QQuickAnimatedSprite::frameHeightChanged, frameHeight);
    }
    void frameWidthChanged(int frameWidth) { emitSignal(&QQuickAnimatedSprite::frameWidthChanged, frameWidth); }
    void frameXChanged(int frameX) { emitSignal(&QQuickAnimatedSprite::frameXChanged, frameX); }
    void frameYChanged(int frameY) { emitSignal(&QQuickAnimatedSprite::frameYChanged, frameY); }
    void frameRateChanged(qreal frameRate) { emitSignal(&QQuickAnimatedSprite::frameRateChanged, frameRate); }
    void frameDurationChanged(int frameDuration) {
        emitSignal(&QQuickAnimatedSprite::frameDurationChanged, frameDuration);
    }
    void loopsChanged(int loops) { emitSignal(&QQuickAnimatedSprite::loopsChanged, loops); }
    void pausedChanged(bool paused) { emitSignal(&QQuickAnimatedSprite::pausedChanged, paused); }
    void currentFrameChanged(int currentFrame) {
        emitSignal(&QQuickAnimatedSprite::currentFrameChanged, currentFrame);
    }
    void finishBehaviorChanged(FinishBehavior behavior) {
        emitSignal(&QQuickAnimatedSprite::finishBehaviorChanged, behavior);
    }
    void finished() { emitSignal(&QQuickAnimatedSprite::finished); }

protected:
    void componentComplete() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    void tick(qint64 msecs);
    void updateImplicitSize();

    QQuickSprite *m_sprite;
    QtQuickPrivate::FrameClock m_clock;
    bool m_running = true;
    bool m_interpolate = true;
    bool m_paused = false;
    int m_loops = Infinite;
    int m_currentFrame = 0;
    int m_framesDone = 0;
    qreal m_progress = 0;
    qint64 m_frameStart = 0;
    FinishBehavior m_finishBehavior = FinishAtInitialFrame;
};

// SpriteSequence { goalSprite: "walk"; Sprite { name: "stand" } Sprite { name: "walk" } }
class QQuickSpriteSequence : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool interpolate READ interpolate WRITE setInterpolate NOTIFY interpolateChanged)
    Q_PROPERTY(QString goalSprite READ goalSprite WRITE setGoalSprite NOTIFY goalSpriteChanged)
    Q_PROPERTY(QString currentSprite READ currentSprite NOTIFY currentSpriteChanged)
    Q_PROPERTY(QQmlListProperty<QQuickSprite> sprites READ sprites)
    Q_CLASSINFO("DefaultProperty", "sprites")

public:
    explicit QQuickSpriteSequence(QQuickItem *parent = nullptr);
    ~QQuickSpriteSequence() override;

    bool running() const { return m_running; }
    void setRunning(bool running);
    bool interpolate() const { return m_interpolate; }
    void setInterpolate(bool interpolate);
    QString goalSprite() const { return m_goal; }
    void setGoalSprite(const QString &sprite);
    QString currentSprite() const;
    QQmlListProperty<QQuickSprite> sprites();

    Q_INVOKABLE void jumpTo(const QString &sprite);

signals:
    void runningChanged(bool running) { emitSignal(&QQuickSpriteSequence::runningChanged, running); }
    void interpolateChanged(bool interpolate) {
        emitSignal(&QQuickSpriteSequence::interpolateChanged, interpolate);
    }
    void goalSpriteChanged(const QString &sprite) { emitSignal(&QQuickSpriteSequence::goalSpriteChanged, sprite); }
    void currentSpriteChanged(const QString &sprite) {
        emitSignal(&QQuickSpriteSequence::currentSpriteChanged, sprite);
    }

protected:
    void componentComplete() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

private:
    static void appendSprite(QQmlListProperty<QQuickSprite> *list, QQuickSprite *sprite);
    static qsizetype spriteCount(QQmlListProperty<QQuickSprite> *list);
    static QQuickSprite *spriteAt(QQmlListProperty<QQuickSprite> *list, qsizetype index);
    static void clearSprites(QQmlListProperty<QQuickSprite> *list);

    void tick(qint64 msecs);
    void enter(int sprite, qint64 msecs);

    QList<QQuickSprite *> m_sprites;
    QtQuickPrivate::FrameClock m_clock;
    QRandomGenerator *m_random;
    bool m_running = true;
    bool m_interpolate = true;
    QString m_goal;
    int m_current = -1;
    int m_frame = 0;
    qreal m_progress = 0;
    qreal m_frameDuration = 100;
    qint64 m_spriteStart = 0;
};
