// MIT License - see LICENSE
#pragma once

#include <QtCore/qobject.h>

#include <memory>

class QFeedbackActuator;
class QFeedbackHapticsEffectPrivate;

class QFeedbackEffect : public QObject {
    Q_OBJECT
    Q_PROPERTY(int duration READ duration)
    Q_PROPERTY(QFeedbackEffect::State state READ state NOTIFY stateChanged)
public:
    enum Effect {
        Undefined = -1,
        Press,
        Release,
        PressWeak,
        ReleaseWeak,
        PressStrong,
        ReleaseStrong,
        DragStart,
        DragDropInZone,
        DragDropOutOfZone,
        DragCrossBoundary,
        Appear,
        Disappear,
        Move,
        NumberOfEffects,
        UserEffect = 65535
    };
    Q_ENUM(Effect)

    enum Duration { Infinite = -1 };
    Q_ENUM(Duration)

    enum State { Stopped, Paused, Running, Loading };
    Q_ENUM(State)

    enum ErrorType { UnknownError, DeviceBusy };
    Q_ENUM(ErrorType)

    explicit QFeedbackEffect(QObject *parent = nullptr);
    ~QFeedbackEffect() override;

    virtual int duration() const = 0;
    virtual State state() const = 0;

    static bool supportsThemeEffect(Effect effect);
    static bool playThemeEffect(Effect effect);

public Q_SLOTS:
    void start();
    void stop();
    void pause();

Q_SIGNALS:
    void error(QFeedbackEffect::ErrorType error);
    void stateChanged();

protected:
    virtual void setState(State state) = 0;
};

class QFeedbackHapticsEffect : public QFeedbackEffect {
    Q_OBJECT
    Q_PROPERTY(int duration READ duration WRITE setDuration)
    Q_PROPERTY(double intensity READ intensity WRITE setIntensity)
    Q_PROPERTY(int period READ period WRITE setPeriod)
    Q_PROPERTY(QFeedbackActuator *actuator READ actuator WRITE setActuator)
public:
    explicit QFeedbackHapticsEffect(QObject *parent = nullptr);
    ~QFeedbackHapticsEffect() override;

    void setDuration(int msecs);
    int duration() const override;

    void setIntensity(double intensity);
    double intensity() const;

    void setPeriod(int msecs);
    int period() const;

    void setActuator(QFeedbackActuator *actuator);
    QFeedbackActuator *actuator() const;

    State state() const override;

protected:
    void setState(State state) override;

private:
    friend class QFeedbackHapticsEffectPrivate;
    std::unique_ptr<QFeedbackHapticsEffectPrivate> d;
};
