// MIT License - see LICENSE
#pragma once

#include <qul/global.h>

namespace Qul {
namespace PlatformInterface {

/*!
    Runs one update of the engine at \a timestamp, in milliseconds of the platform's clock: the queued events, the
    timers and animations, and a frame if anything changed. At the end it asks for the next update with
    Platform::PlatformContext::scheduleEngineUpdate(), if one is needed. Platform::PlatformContext::update()
    calls it.
*/
void updateEngine(uint64_t timestamp);

} // namespace PlatformInterface
} // namespace Qul
