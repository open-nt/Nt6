// MIT License - see LICENSE
//
// The backend of a platform that has no actuators Nt can drive.
#include "qfeedback_p.h"

namespace {

class NullBackend final : public QtFeedbackPrivate::Backend {
public:
    QList<QtFeedbackPrivate::ActuatorInfo> actuators() override { return {}; }
    bool vibrate(int, int, double, int) override { return false; }
    void cancel(int) override {}
    bool supportsThemeEffect(int) override { return false; }
    bool playThemeEffect(int) override { return false; }
};

} // namespace

std::unique_ptr<QtFeedbackPrivate::Backend> QtFeedbackPrivate::createPlatformBackend() {
    return std::make_unique<NullBackend>();
}
