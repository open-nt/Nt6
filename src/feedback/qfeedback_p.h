// MIT License - see LICENSE
//
// What Nt Feedback asks of a platform: the actuators of the device, a vibration of one of them, and the effects of
// the system's theme. The Android backend is qfeedbackbackend_android.cpp; elsewhere there are no actuators. Tests
// install a backend of their own with setBackend().
#pragma once

#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

#include <memory>

namespace QtFeedbackPrivate {

struct ActuatorInfo {
    int id = -1;
    QString name;
    bool amplitudeControl = false; // false: the actuator is on or off, the intensity is ignored
    bool period = false;           // vibrate() can pulse with a period
};

class Backend {
public:
    Backend() = default;
    virtual ~Backend() = default;
    Backend(const Backend &) = delete;
    Backend &operator=(const Backend &) = delete;

    virtual QList<ActuatorInfo> actuators() = 0;
    // Vibrates for msecs (-1: until cancel()) at an intensity of 0 to 1, replacing what the actuator was doing.
    // With a period above 0 the actuator pulses instead: on for the first half of each period and off for the
    // second, until cancel(), which the caller calls when msecs are over.
    virtual bool vibrate(int actuator, int msecs, double intensity, int period) = 0;
    virtual void cancel(int actuator) = 0;
    // The values of QFeedbackEffect::Effect.
    virtual bool supportsThemeEffect(int effect) = 0;
    virtual bool playThemeEffect(int effect) = 0;
};

// The backend of the platform, made at the first call.
Backend *backend();
// Replaces the backend (null: back to the platform's) and forgets the actuators that were listed.
void setBackend(std::unique_ptr<Backend> backend);
std::unique_ptr<Backend> createPlatformBackend();

// The actuator with this id, or null; and whether effects may use it (QFeedbackActuator::setEnabled()).
const ActuatorInfo *actuatorInfo(int id);
bool actuatorEnabled(int id);

} // namespace QtFeedbackPrivate
