// MIT License - see LICENSE
#pragma once

#include <platforminterface/rect.h>
#include <platforminterface/screen.h>

namespace Qul {
namespace PlatformInterface {

/*!
    \class Qul::PlatformInterface::LayerEngine
    \brief The hardware layers of a platform.

    A platform with layers can return a LayerEngine from Platform::PlatformContext::layerEngine().

    \differences
    Nt Quick Ultralite draws every screen into one layer, which the platform receives as a null \c ItemLayer, and
    does not use a LayerEngine.
    \enddifferences
*/
struct LayerEngine {
    struct ItemLayer;
    struct ImageLayer;
    struct SpriteLayer;

    /*! Destroys the layer engine. */
    virtual ~LayerEngine() = default;
};

} // namespace PlatformInterface
} // namespace Qul
