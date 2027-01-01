// MIT License - see LICENSE
//
// The Android backend: the vibrator of the device (android.os.Vibrator), driven through JNI alone. Effects are
// android.os.VibrationEffect (Android 8); the predefined ones that theme effects use came with Android 10, and
// before that a theme effect is a short vibration. Theme effects are played as touch feedback
// (USAGE_ASSISTANCE_SONIFICATION), so that the system applies the user's setting for it. Without the permission
// android.permission.VIBRATE the calls throw a SecurityException, which is cleared and reported as a failure.

#include "qfeedback_p.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qcoreapplication_platform.h>
#include <QtCore/qjnienvironment.h>
#include <QtCore/qjniobject.h>

#include <jni.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace {

using QtFeedbackPrivate::ActuatorInfo;

constexpr int kVibrator = 0;           // the id of the one actuator
constexpr jint kDefaultAmplitude = -1; // VibrationEffect.DEFAULT_AMPLITUDE
constexpr int kPredefinedSdk = 29;

// VibrationEffect.EFFECT_*.
enum Predefined : jint { Click = 0, DoubleClick = 1, Tick = 2, HeavyClick = 5 };

struct ThemeEffect {
    jint predefined;
    jlong msecs; // before Android 10
};

// Indexed by QFeedbackEffect::Effect, Press to Move.
constexpr ThemeEffect kThemeEffects[] = {
    {Click, 20},       // Press
    {Tick, 10},        // Release
    {Tick, 10},        // PressWeak
    {Tick, 5},         // ReleaseWeak
    {HeavyClick, 40},  // PressStrong
    {Click, 20},       // ReleaseStrong
    {Click, 20},       // DragStart
    {DoubleClick, 30}, // DragDropInZone
    {Tick, 10},        // DragDropOutOfZone
    {Tick, 10},        // DragCrossBoundary
    {Tick, 10},        // Appear
    {Tick, 10},        // Disappear
    {Tick, 5},         // Move
};
constexpr int kThemeEffectCount = static_cast<int>(sizeof(kThemeEffects) / sizeof(kThemeEffects[0]));

bool failed() {
    QJniEnvironment env;
    return env.checkAndClearExceptions();
}

class AndroidBackend final : public QtFeedbackPrivate::Backend {
public:
    AndroidBackend() {
        const QJniObject context(QNativeInterface::QAndroidApplication::context());
        if (context.isValid()) {
            m_vibrator = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                                  QJniObject::fromString(QStringLiteral("vibrator")).object<jstring>());
        }
        if (failed() || !m_vibrator.isValid() || !m_vibrator.callMethod<jboolean>("hasVibrator", "()Z")) {
            m_vibrator = QJniObject();
            failed();
            return;
        }
        m_amplitudeControl = m_vibrator.callMethod<jboolean>("hasAmplitudeControl", "()Z");
        failed();
    }

    QList<ActuatorInfo> actuators() override {
        if (!m_vibrator.isValid())
            return {};
        return {ActuatorInfo{kVibrator, QCoreApplication::translate("QFeedbackActuator", "Vibrator"),
                             m_amplitudeControl, true}};
    }

    bool vibrate(int actuator, int msecs, double intensity, int period) override {
        if (actuator != kVibrator || !m_vibrator.isValid())
            return false;
        if (intensity <= 0.0) {
            cancel(actuator);
            return true;
        }
        const jint amplitude = m_amplitudeControl
                                   ? static_cast<jint>(std::clamp(std::lround(intensity * 255.0), 1L, 255L))
                                   : kDefaultAmplitude;
        QJniObject effect;
        if (period > 0) {
            // Pulses until cancel(): on for the first half of the period, off for the second.
            const jlong on = std::max(1, period / 2);
            effect = waveform({on, std::max<jlong>(1, period - on)}, {amplitude, 0});
        } else if (msecs < 0) {
            // Until cancel(): one second that repeats.
            effect = waveform({1000}, {amplitude});
        } else {
            effect = QJniObject::callStaticObjectMethod("android/os/VibrationEffect", "createOneShot",
                                                        "(JI)Landroid/os/VibrationEffect;", jlong(msecs), amplitude);
        }
        if (failed() || !effect.isValid())
            return false;
        m_vibrator.callMethod<void>("vibrate", "(Landroid/os/VibrationEffect;)V", effect.object());
        return !failed();
    }

    void cancel(int actuator) override {
        if (actuator != kVibrator || !m_vibrator.isValid())
            return;
        m_vibrator.callMethod<void>("cancel", "()V");
        failed();
    }

    bool supportsThemeEffect(int effect) override {
        return m_vibrator.isValid() && effect >= 0 && effect < kThemeEffectCount;
    }

    bool playThemeEffect(int effect) override {
        if (!supportsThemeEffect(effect))
            return false;
        const ThemeEffect &theme = kThemeEffects[effect];
        QJniObject vibration;
        if (QNativeInterface::QAndroidApplication::sdkVersion() >= kPredefinedSdk) {
            vibration = QJniObject::callStaticObjectMethod("android/os/VibrationEffect", "createPredefined",
                                                           "(I)Landroid/os/VibrationEffect;", theme.predefined);
        } else {
            vibration =
                QJniObject::callStaticObjectMethod("android/os/VibrationEffect", "createOneShot",
                                                   "(JI)Landroid/os/VibrationEffect;", theme.msecs, kDefaultAmplitude);
        }
        if (failed() || !vibration.isValid())
            return false;
        const QJniObject attributes = touchAttributes();
        if (attributes.isValid()) {
            m_vibrator.callMethod<void>("vibrate", "(Landroid/os/VibrationEffect;Landroid/media/AudioAttributes;)V",
                                        vibration.object(), attributes.object());
        } else {
            m_vibrator.callMethod<void>("vibrate", "(Landroid/os/VibrationEffect;)V", vibration.object());
        }
        return !failed();
    }

private:
    // A VibrationEffect of these segments (milliseconds and amplitudes) that repeats from its start.
    static QJniObject waveform(std::initializer_list<jlong> timings, std::initializer_list<jint> amplitudes) {
        QJniEnvironment env;
        const auto count = static_cast<jsize>(timings.size());
        jlongArray times = env->NewLongArray(count);
        jintArray levels = env->NewIntArray(count);
        QJniObject effect;
        if (times && levels) {
            env->SetLongArrayRegion(times, 0, count, timings.begin());
            env->SetIntArrayRegion(levels, 0, count, amplitudes.begin());
            effect = QJniObject::callStaticObjectMethod("android/os/VibrationEffect", "createWaveform",
                                                        "([J[II)Landroid/os/VibrationEffect;", times, levels, jint(0));
        }
        if (times)
            env->DeleteLocalRef(times);
        if (levels)
            env->DeleteLocalRef(levels);
        return effect;
    }

    // AudioAttributes that say "touch feedback": USAGE_ASSISTANCE_SONIFICATION, CONTENT_TYPE_SONIFICATION.
    const QJniObject &touchAttributes() {
        if (!m_touchAttributes.isValid()) {
            constexpr jint usageAssistanceSonification = 13;
            constexpr jint contentTypeSonification = 4;
            const QJniObject builder("android/media/AudioAttributes$Builder");
            if (builder.isValid()) {
                builder.callObjectMethod("setUsage", "(I)Landroid/media/AudioAttributes$Builder;",
                                         usageAssistanceSonification);
                builder.callObjectMethod("setContentType", "(I)Landroid/media/AudioAttributes$Builder;",
                                         contentTypeSonification);
                m_touchAttributes = builder.callObjectMethod("build", "()Landroid/media/AudioAttributes;");
            }
            failed();
        }
        return m_touchAttributes;
    }

    QJniObject m_vibrator;
    QJniObject m_touchAttributes;
    bool m_amplitudeControl = false;
};

} // namespace

std::unique_ptr<QtFeedbackPrivate::Backend> QtFeedbackPrivate::createPlatformBackend() {
    return std::make_unique<AndroidBackend>();
}
